/**************************************************************************/
/*  fbx_animation_reader.cpp                                              */

// FBXDocument: animation clips, baked to keys at the import frame rate.

#include "fbx_convert.h"
#include "fbx_document.h"
#include "fbx_names.h"

#include "modules/model_formats/gltf/structures/gltf_animation.h"

namespace {

template <typename Keys, typename Channel, typename Convert>
void append_keys(const Keys &in_keys, Channel &r_channel, Convert in_convert) {
	for (const auto &key : in_keys) {
		r_channel.times.push_back(float(key.time));
		r_channel.values.push_back(in_convert(key.value));
	}
}

void add_node_tracks(const ufbx_baked_anim &in_baked, Ref<GLTFAnimation> in_animation) {
	for (const ufbx_baked_node &node : in_baked.nodes) {
		GLTFAnimation::NodeTrack &track = in_animation->get_node_tracks()[node.typed_id];
		append_keys(node.translation_keys, track.position_track, FBXConvert::to_vector3);
		append_keys(node.rotation_keys, track.rotation_track, FBXConvert::to_quaternion);
		append_keys(node.scale_keys, track.scale_track, FBXConvert::to_vector3);
	}
}

// The file gives a shape's weight as a percentage.
Dictionary weight_track(const ufbx_baked_prop &in_prop) {
	Vector<real_t> times;
	Vector<real_t> weights;
	for (const ufbx_baked_vec3 &key : in_prop.keys) {
		times.push_back(float(key.time));
		weights.push_back(real_t(key.value.x / 100.0));
	}
	Dictionary track;
	track["times"] = times;
	track["values"] = weights;
	return track;
}

// Blend shape weight tracks, by the index of the blend channel they drive.
Dictionary blend_tracks_of(const ufbx_scene &in_scene, const ufbx_baked_anim &in_baked) {
	Dictionary tracks;
	for (const ufbx_baked_element &animated : in_baked.elements) {
		const ufbx_element *element = in_scene.elements[animated.element_id];
		if (element->type != UFBX_ELEMENT_BLEND_CHANNEL) {
			continue;
		}
		for (const ufbx_baked_prop &prop : animated.props) {
			if (FBXConvert::to_string(prop.name) == UFBX_DeformPercent) {
				tracks[int(ufbx_as_blend_channel(element)->typed_id)] = weight_track(prop);
			}
		}
	}
	return tracks;
}

} // namespace

Ref<GLTFAnimation> FBXDocument::_new_clip(Ref<FBXState> in_state_arg, const ufbx_anim_stack &in_stack) {
	Ref<GLTFAnimation> animation;
	animation.instantiate();
	if (in_stack.name.length > 0) {
		const String clip_name = FBXConvert::to_string(in_stack.name);
		if (FBXNames::is_looping_clip_name(clip_name)) {
			animation->set_loop(true);
		}
		animation->set_original_name(clip_name);
		animation->set_name(FBXNames::claim_animation_name(in_state_arg->unique_animation_names, clip_name));
	}
	// The span of the clip, which a trimmed import cuts to.
	Dictionary span;
	span["time_begin"] = in_stack.time_begin;
	span["time_end"] = in_stack.time_end;
	animation->set_additional_data("ORBLIT_animation_time_begin_time_end", span);
	return animation;
}

Error FBXDocument::_parse_animations(Ref<FBXState> in_state_arg) {
	const ufbx_scene &scene = *in_state_arg->scene.get();
	ufbx_bake_opts opts = {};
	opts.resample_rate = in_state_arg->get_bake_fps();
	opts.minimum_sample_rate = in_state_arg->get_bake_fps();
	opts.max_keyframe_segments = 1024;

	for (const ufbx_anim_stack *stack : scene.anim_stacks) {
		Ref<GLTFAnimation> animation = _new_clip(in_state_arg, *stack);
		ufbx_error error;
		ufbx_unique_ptr<ufbx_baked_anim> baked{ ufbx_bake_anim(&scene, stack->anim, &opts, &error) };
		if (!baked) {
			char err_buf[512];
			ufbx_format_error(err_buf, sizeof(err_buf), &error);
			RETURN_VALUE_AFTER_ERROR_MSG(FAILED, err_buf);
		}
		add_node_tracks(*baked, animation);
		animation->set_additional_data("ORBLIT_blend_shape_animations", blend_tracks_of(scene, *baked));
		in_state_arg->animations.push_back(animation);
	}
	print_verbose("FBX: Total animations '" + itos(in_state_arg->animations.size()) + "'.");
	return OK;
}
