/**************************************************************************/
/*  collada_import_animation.cpp                                          */

#include "editor/import/spatial/collada_import.h"
#include "scene/spatial/skeleton_spatial.h"

// The tracks one animation is made of: a clip's own, or for the default every track no clip lists.
struct ColladaImport::TrackChoice {
	HashSet<int> listed;
	bool clip = false;

	bool has(int in_track) const { return listed.has(in_track) == clip; }
};

struct ColladaImport::NodeTracks {
	int position = -1;
	int rotation = -1;
	int scale = -1;
};

namespace {

// Imported tracks are marked so that a later import can merge into them.
int add_track(Animation &r_animation, Animation::TrackType in_type, const String &in_path) {
	const int track = r_animation.get_track_count();
	r_animation.add_track(in_type);
	r_animation.track_set_path(track, in_path);
	r_animation.track_set_imported(track, true);
	return track;
}

// Key times at the bake rate, ending exactly on the length.
Vector<real_t> bake_times(float in_length, float in_interval) {
	Vector<real_t> times;
	float time = 0;
	while (time < in_length) {
		times.push_back(time);
		time += in_interval;
		if (time >= in_length) {
			times.push_back(in_length);
		}
	}
	return times;
}

// A node with a single track was most likely baked on export, so its own key times are used.
Vector<real_t> key_times(const Collada &in_collada, const List<int> &in_tracks, const Vector<real_t> &in_baked) {
	if (in_tracks.size() != 1) {
		return in_baked;
	}
	Vector<real_t> times;
	for (const Collada::AnimationTrack::Key &key : in_collada.state.animation_tracks[in_tracks.front()->get()].keys) {
		times.push_back(key.time);
	}
	return times;
}

int find_xform(const Collada::Node &in_node, const String &in_id) {
	for (int i = 0; i < in_node.xform_list.size(); i++) {
		if (in_node.xform_list[i].id == in_id) {
			return i;
		}
	}
	return -1;
}

// Whether any of the node's transform operations is of this kind. A matrix is every kind.
bool can_change(const Collada::Node &in_node, Collada::Node::XForm::Op in_op) {
	for (const Collada::Node::XForm &xform : in_node.xform_list) {
		if (xform.op == in_op || xform.op == Collada::Node::XForm::OP_MATRIX) {
			return true;
		}
	}
	return false;
}

Variant blend_value(const Vector<float> &in_data) {
	if (in_data.size() == 1) {
		return in_data[0];
	}
	if (in_data.size() == 16) {
		PRINT_WARNING("Collada: Value keys for matrices not supported.");
	} else {
		PRINT_WARNING("Collada: Unexpected amount of value keys: " + itos(in_data.size()));
	}
	return Variant();
}

} // namespace

// Follows a chain of controllers to the next morph, leaving `r_source` past it.
// `r_seen` holds the ids already followed, so a chain that loops ends.
const Collada::MorphControllerData *ColladaImport::_next_morph(String &r_source, HashSet<String> &r_seen) const {
	while (!r_source.is_empty() && !r_seen.has(r_source)) {
		r_seen.insert(r_source);
		if (const Collada::SkinControllerData *skin = collada.state.skin_controller_data_map.getptr(r_source)) {
			r_source = skin->base;
			continue;
		}
		const Collada::MorphControllerData *morph = collada.state.morph_controller_data_map.getptr(r_source);
		r_source = morph ? morph->mesh : String();
		if (morph) {
			return morph;
		}
	}
	return nullptr;
}

void ColladaImport::_retarget_tracks(const String &in_track_name, const String &in_mesh_name, const String &in_node_id) {
	if (!collada.state.mesh_name_map.has(in_mesh_name) || !collada.state.referenced_tracks.has(in_track_name)) {
		return;
	}
	for (const int index : collada.state.referenced_tracks[in_track_name]) {
		Collada::AnimationTrack &track = collada.state.animation_tracks.write[index];
		track.target = in_node_id;
		track.param = "morph/" + collada.state.mesh_name_map[in_mesh_name];
		track.property = true;
	}
}

// Morph weights are animated on the controller. This points those tracks at the node that shows it.
void ColladaImport::_fix_param_animation_tracks() {
	for (const KeyValue<String, Collada::Node *> &E : collada.state.scene_map) {
		if (E.value->type != Collada::Node::TYPE_GEOMETRY) {
			continue;
		}
		String source = static_cast<const Collada::NodeGeometry *>(E.value)->source;
		HashSet<String> seen;
		while (const Collada::MorphControllerData *morph = _next_morph(source, seen)) {
			if (!morph->targets.has("MORPH_WEIGHT") || !morph->targets.has("MORPH_TARGET")) {
				continue;
			}
			const String weights = morph->targets["MORPH_WEIGHT"];
			const String targets = morph->targets["MORPH_TARGET"];
			if (!morph->sources.has(weights) || !morph->sources.has(targets)) {
				continue;
			}
			const Collada::MorphControllerData::Source &weight_src = morph->sources[weights];
			const Collada::MorphControllerData::Source &target_src = morph->sources[targets];
			RETURN_IF(weight_src.array.size() != target_src.sarray.size());
			for (int i = 0; i < weight_src.array.size(); i++) {
				_retarget_tracks(weights + "(" + itos(i) + ")", target_src.sarray[i], E.key);
			}
		}
	}
}

// Files a track under the node it moves. Property tracks are kept apart.
void ColladaImport::_file_track(int in_track) {
	const Collada::AnimationTrack &at = collada.state.animation_tracks[in_track];
	String node = at.target;
	if (!node_map.has(node)) {
		if (!node_name_map.has(node)) {
			PRINT_WARNING("Collada: Couldn't find node: " + at.target);
			return;
		}
		node = node_name_map[node];
	}
	if (at.property) {
		valid_animated_properties.push_back(in_track);
		return;
	}
	node_map[node].anim_tracks.push_back(in_track);
	valid_animated_nodes.insert(node);
}

void ColladaImport::create_animations(bool in_import_value_tracks) {
	_fix_param_animation_tracks();
	for (int i = 0; i < collada.state.animation_tracks.size(); i++) {
		_file_track(i);
	}
	// -1 is the default animation.
	for (int clip = -1; clip < collada.state.animation_clips.size(); clip++) {
		create_animation(clip, in_import_value_tracks);
	}
}

ColladaImport::TrackChoice ColladaImport::_choose_tracks(int in_clip) const {
	TrackChoice choice;
	choice.clip = in_clip >= 0;
	const int first = choice.clip ? in_clip : 0;
	const int end = choice.clip ? in_clip + 1 : collada.state.animation_clips.size();
	for (int i = first; i < end; i++) {
		for (const String &id : collada.state.animation_clips[i].tracks) {
			const Vector<int> *tracks = collada.state.by_id_tracks.getptr(id);
			for (int j = 0; tracks && j < tracks->size(); j++) {
				choice.listed.insert((*tracks)[j]);
			}
		}
	}
	return choice;
}

// Sets the node's transform operations to where the tracks have them at this time.
// The values stay, so a later time or clip starts from them.
// Long by one guard per way a file can misfit. Each prints its own line and skips that track.
void ColladaImport::_pose_node(Collada::Node &r_node, const Vector<int> &in_tracks, real_t in_time) {
	for (const int track_id : in_tracks) {
		const Collada::AnimationTrack &at = collada.state.animation_tracks[track_id];
		const int xform_idx = find_xform(r_node, at.param);
		if (xform_idx == -1) {
			PRINT_WARNING("Collada: Couldn't find matching node " + at.target + " xform for track " + at.param + ".");
			continue;
		}

		const Vector<float> data = at.get_value_at_time(in_time);
		CONTINUE_IF(data.is_empty());
		Collada::Node::XForm &xf = r_node.xform_list.write[xform_idx];

		if (at.component == "ANGLE") {
			CONTINUE_IF(data.size() != 1);
			CONTINUE_IF(xf.op != Collada::Node::XForm::OP_ROTATE);
			CONTINUE_IF(xf.data.size() < 4);
			xf.data.write[3] = data[0];
		} else if (at.component == "X" || at.component == "Y" || at.component == "Z") {
			const int cn2 = at.component[0] - 'X';
			CONTINUE_IF(cn2 >= xf.data.size());
			CONTINUE_IF(data.size() > 1);
			xf.data.write[cn2] = data[0];
		} else if (data.size() == xf.data.size()) {
			xf.data = data;
		} else {
			CONTINUE_IF_MSG(data.size() != xf.data.size(), "Component " + at.component + " has datasize " + itos(data.size()) + ", xfdatasize " + itos(xf.data.size()) + ".");
		}
	}
}

void ColladaImport::_insert_pose_keys(Animation &r_animation, const NodeTracks &in_tracks, const Collada::Node &in_node, real_t in_time) {
	const Transform3D xform = collada.fix_transform(in_node.compute_transform(collada)) * in_node.post_transform;
	const Vector3 scale = xform.basis.get_scale();
	// A flattened basis has no rotation to take.
	const bool singular = Math::is_zero_approx(scale.x) || Math::is_zero_approx(scale.y) || Math::is_zero_approx(scale.z);
	const Quaternion rotation = singular ? Quaternion() : xform.basis.get_rotation_quaternion();

	if (in_tracks.position >= 0) {
		r_animation.position_track_insert_key(in_tracks.position, in_time, xform.origin);
	}
	if (in_tracks.rotation >= 0) {
		r_animation.rotation_track_insert_key(in_tracks.rotation, in_time, rotation);
	}
	if (in_tracks.scale >= 0) {
		r_animation.scale_track_insert_key(in_tracks.scale, in_time, scale);
	}
}

// Bakes a node's tracks into position, rotation and scale keys. Returns whether any applied.
bool ColladaImport::_animate_node(Animation &r_animation, const String &in_node_id, const TrackChoice &in_choice, const Vector<real_t> &in_times) {
	if (!collada.state.scene_map.has(in_node_id)) {
		return false;
	}
	const NodeMap &nm = node_map[in_node_id];
	String path = String(scene->get_path_to(nm.node));
	if (nm.bone >= 0) {
		path += ":" + static_cast<Skeleton3D *>(nm.node)->get_bone_name(nm.bone);
	}
	Collada::Node &node = *collada.state.scene_map[in_node_id];
	if (node.ignore_anim) {
		return false;
	}

	Vector<int> chosen;
	for (const int track : nm.anim_tracks) {
		if (in_choice.has(track)) {
			chosen.push_back(track);
		}
	}
	const Vector<real_t> times = key_times(collada, nm.anim_tracks, in_times);

	const int base_track = r_animation.get_track_count();
	NodeTracks tracks;
	if (can_change(node, Collada::Node::XForm::OP_TRANSLATE)) {
		tracks.position = add_track(r_animation, Animation::TYPE_POSITION_3D, path);
	}
	if (can_change(node, Collada::Node::XForm::OP_ROTATE)) {
		tracks.rotation = add_track(r_animation, Animation::TYPE_ROTATION_3D, path);
	}
	if (can_change(node, Collada::Node::XForm::OP_SCALE)) {
		tracks.scale = add_track(r_animation, Animation::TYPE_SCALE_3D, path);
	}

	for (const real_t time : times) {
		_pose_node(node, chosen, time);
		_insert_pose_keys(r_animation, tracks, node, time);
	}

	const bool animated = !chosen.is_empty() && !times.is_empty();
	while (!animated && r_animation.get_track_count() > base_track) {
		r_animation.remove_track(base_track);
	}
	return animated;
}

bool ColladaImport::_animate_property(Animation &r_animation, const Collada::AnimationTrack &in_track) {
	if (!collada.state.scene_map.has(in_track.target)) {
		return false;
	}
	const String path = String(scene->get_path_to(node_map[in_track.target].node)) + ":" + in_track.param;
	const int track = add_track(r_animation, Animation::TYPE_BLEND_SHAPE, path);
	for (const Collada::AnimationTrack::Key &key : in_track.keys) {
		r_animation.blend_shape_track_insert_key(track, key.time, blend_value(key.data));
	}
	return true;
}

void ColladaImport::create_animation(int in_clip, bool in_import_value_tracks) {
	Ref<Animation> animation;
	animation.instantiate();
	float length = collada.state.animation_length;
	if (in_clip == -1) {
		animation->set_name("default");
	} else {
		const Collada::AnimationClip &clip = collada.state.animation_clips[in_clip];
		animation->set_name(clip.name);
		length = clip.end ? clip.end : length;
	}
	const float interval = 1.0 / bake_fps;
	animation->set_length(length);
	animation->set_step(interval);

	const TrackChoice choice = _choose_tracks(in_clip);
	const Vector<real_t> times = bake_times(length, interval);
	bool animated = false;
	for (const String &node_id : valid_animated_nodes) {
		animated = _animate_node(**animation, node_id, choice, times) || animated;
	}
	for (int i = 0; in_import_value_tracks && i < valid_animated_properties.size(); i++) {
		const int track = valid_animated_properties[i];
		if (choice.has(track)) {
			animated = _animate_property(**animation, collada.state.animation_tracks[track]) || animated;
		}
	}
	if (animated) {
		animations.push_back(animation);
	}
}
