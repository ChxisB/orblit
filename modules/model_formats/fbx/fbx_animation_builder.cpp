/**************************************************************************/
/*  fbx_animation_builder.cpp                                             */

#include "fbx_document.h"
#include "fbx_names.h"

#include "scene/animation/animation_player.h"
#include "scene/resources/animation_library.h"
#include "scene/spatial/importer_mesh_instance_spatial.h"
#include "scene/spatial/skeleton_spatial.h"

#include "modules/model_formats/gltf/structures/gltf_animation.h"
#include "modules/model_formats/gltf/structures/gltf_mesh.h"
#include "modules/model_formats/gltf/structures/gltf_skeleton.h"

namespace {

// Where one node's transform tracks go.
struct TransformTarget {
	Ref<Animation> animation;
	EntityPath path;
	Transform3D rest;
	// Key times count from here.
	double start = 0.0;
	bool drop_resting = false;
};

// What sets position, rotation and scale tracks apart.
template <typename T>
struct TransformKind {
	Animation::TrackType type;
	T (*rest_of)(const Transform3D &);
	int (Animation::*insert)(int, double, const T &);
};

const TransformKind<Vector3> POSITION_TRACK = {
	Animation::TYPE_POSITION_3D,
	[](const Transform3D &in_rest) { return in_rest.origin; },
	&Animation::position_track_insert_key,
};

const TransformKind<Quaternion> ROTATION_TRACK = {
	Animation::TYPE_ROTATION_3D,
	[](const Transform3D &in_rest) { return in_rest.basis.get_rotation_quaternion(); },
	&Animation::rotation_track_insert_key,
};

const TransformKind<Vector3> SCALE_TRACK = {
	Animation::TYPE_SCALE_3D,
	[](const Transform3D &in_rest) { return in_rest.basis.get_scale(); },
	&Animation::scale_track_insert_key,
};

Vector3 comparable(const Vector3 &in_value) {
	return in_value;
}

Quaternion comparable(const Quaternion &in_value) {
	return in_value.normalized();
}

// Whether no key moves the node from where it rests. A cubic spline stores a
// tangent either side of each value.
template <typename T>
bool stays_at_rest(const GLTFAnimation::Channel<T> &in_channel, const T &in_rest) {
	const bool cubic = in_channel.interpolation == GLTFAnimation::INTERP_CUBIC_SPLINE;
	for (int i = 0; i < in_channel.times.size(); i++) {
		if (!comparable(in_channel.values[cubic ? (1 + i * 3) : i]).is_equal_approx(in_rest)) {
			return false;
		}
	}
	return true;
}

template <typename T>
void add_transform_track(const TransformTarget &in_target, const TransformKind<T> &in_kind, const GLTFAnimation::Channel<T> &in_channel) {
	if (in_channel.values.is_empty() || (in_target.drop_resting && stays_at_rest(in_channel, in_kind.rest_of(in_target.rest)))) {
		return;
	}
	const Ref<Animation> &animation = in_target.animation;
	const int track = animation->get_track_count();
	animation->add_track(in_kind.type);
	animation->track_set_path(track, in_target.path);
	// Imported tracks can be merged when the scene is imported again.
	animation->track_set_imported(track, true);
	animation->track_set_interpolation_type(track, Animation::INTERPOLATION_LINEAR);
	for (int i = 0; i < in_channel.times.size(); i++) {
		const float time = in_channel.times[i] - in_target.start;
		(animation.ptr()->*in_kind.insert)(track, time, in_channel.values[i]);
	}
}

// What one mesh instance's blend shape tracks are made from.
struct BlendTarget {
	Ref<Animation> animation;
	EntityPath path;
	// Keyed by the file's blend channel.
	Dictionary clip;
	double start = 0.0;
};

void add_blend_tracks(const BlendTarget &in_target, const Ref<GLTFMesh> &in_mesh) {
	const Dictionary mesh_data = in_mesh->get_additional_data("ORBLIT_mesh_blend_channels");
	const Vector<int> blend_channels = mesh_data["blend_channels"];
	const Ref<Animation> &animation = in_target.animation;

	for (int i = 0; i < blend_channels.size(); i++) {
		const int channel = blend_channels[i];
		if (!in_target.clip.has(channel)) {
			continue;
		}
		const Dictionary keys = in_target.clip[channel];
		const Vector<double> times = keys["times"];
		const Vector<real_t> weights = keys["values"];
		const int track = animation->get_track_count();
		animation->add_track(Animation::TYPE_BLEND_SHAPE);
		animation->track_set_path(track, String(in_target.path) + ":" + String(in_mesh->get_mesh()->get_blend_shape_name(i)));
		animation->track_set_imported(track, true);
		animation->track_set_interpolation_type(track, Animation::INTERPOLATION_LINEAR);
		for (int j = 0; j < times.size(); j++) {
			animation->blend_shape_track_insert_key(track, times[j] - in_target.start, weights[j]);
		}
	}
}

void add_to_player(AnimationPlayer *in_player, const String &in_name, const Ref<Animation> &in_animation) {
	Ref<AnimationLibrary> library;
	if (in_player->has_animation_library("")) {
		library = in_player->get_animation_library("");
	} else {
		library.instantiate();
		in_player->add_animation_library("", library);
	}
	library->add_animation(in_name, in_animation);
}

} // namespace

void FBXDocument::_import_animation(Ref<FBXState> in_state_arg, AnimationPlayer *in_animation_player, const GLTFAnimationIndex in_index, const bool in_trimming, const bool in_remove_immutable_tracks) {
	const Ref<GLTFAnimation> anim = in_state_arg->animations[in_index];
	String anim_name = anim->get_name();
	if (anim_name.is_empty()) {
		anim_name = FBXNames::claim_entity_name(in_state_arg->unique_names, "Animation");
	}

	Ref<Animation> animation;
	animation.instantiate();
	animation->set_name(anim_name);
	animation->set_step(1.0 / in_state_arg->get_bake_fps());
	if (anim->get_loop()) {
		animation->set_loop_mode(Animation::LOOP_LINEAR);
	}

	const Dictionary time_range = anim->get_additional_data("ORBLIT_animation_time_begin_time_end");
	const double start = in_trimming ? double(time_range["time_begin"]) : 0.0;

	for (const KeyValue<int, GLTFAnimation::NodeTrack> &track_i : anim->get_node_tracks()) {
		const GLTFNodeIndex node_index = track_i.key;
		Entity *root = in_animation_player->get_parent();
		RETURN_IF_NULL(root);
		const auto node_element = in_state_arg->scene_nodes.find(node_index);
		CONTINUE_IF_MSG(!node_element, vformat("Unable to find node %d for animation.", node_index));
		EntityPath transform_path = root->get_path_to(node_element->value);

		// A bone's tracks move the bone, not the node that stands for it.
		const Ref<GLTFNode> fbx_node = in_state_arg->nodes[node_index];
		if (fbx_node->skeleton >= 0) {
			const Skeleton3D *sk = in_state_arg->skeletons[fbx_node->skeleton]->orblit_skeleton;
			RETURN_IF_NULL(sk);
			transform_path = String(root->get_path_to(sk)) + ":" + fbx_node->get_name();
		} else if (fbx_node->skin >= 0) {
			// A skinned mesh is moved by its skeleton only.
			continue;
		}

		const TransformTarget target = { animation, transform_path, fbx_node->transform, start, in_remove_immutable_tracks };
		add_transform_track(target, POSITION_TRACK, track_i.value.position_track);
		add_transform_track(target, ROTATION_TRACK, track_i.value.rotation_track);
		add_transform_track(target, SCALE_TRACK, track_i.value.scale_track);
	}

	const Dictionary blend_clip = anim->get_additional_data("ORBLIT_blend_shape_animations");
	for (GLTFNodeIndex node_index = 0; node_index < in_state_arg->nodes.size(); node_index++) {
		const Ref<GLTFNode> node = in_state_arg->nodes[node_index];
		if (node->mesh < 0) {
			continue;
		}
		Entity *root = in_animation_player->get_parent();
		RETURN_IF_NULL(root);
		const auto node_element = in_state_arg->scene_nodes.find(node_index);
		CONTINUE_IF_MSG(!node_element, vformat("Unable to find node %d for animation.", node_index));
		// A skinned mesh with children sits in a node of its own.
		const auto mesh_instance_element = in_state_arg->scene_mesh_instances.find(node_index);
		Entity *shown = mesh_instance_element ? mesh_instance_element->value : node_element->value;

		const Ref<GLTFMesh> mesh = in_state_arg->meshes[node->mesh];
		CONTINUE_IF(mesh.is_null());
		CONTINUE_IF(mesh->get_mesh().is_null());
		CONTINUE_IF(mesh->get_mesh()->get_mesh().is_null());
		add_blend_tracks({ animation, root->get_path_to(shown), blend_clip, start }, mesh);
	}

	const double time_begin = time_range["time_begin"];
	const double time_end = time_range["time_end"];
	animation->set_length(in_trimming ? time_end - time_begin : time_end);
	add_to_player(in_animation_player, anim_name, animation);
}
