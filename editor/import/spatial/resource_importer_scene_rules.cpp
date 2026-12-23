/**************************************************************************/
/*  resource_importer_scene_rules.cpp                                     */

#include "resource_importer_scene_rules.h"

#include "core/string/char_utils.h"

namespace SceneImportRules {

namespace {

// Blender and other tools add ".001" style copy numbers, and the dot becomes an underscore.
int significant_length(const String &in_name) {
	int length = in_name.length();
	while (length > 0) {
		const char32_t last = in_name[length - 1];
		const bool is_copy_mark = is_digit(last) || last <= 32 || last == '_';
		if (!is_copy_mark) {
			break;
		}
		length--;
	}
	return length;
}

bool ends_with_marked_hint(const String &in_lowered, const String &in_hint) {
	return in_lowered.ends_with("-" + in_hint) || in_lowered.ends_with("_" + in_hint);
}

} //namespace

bool has_name_hint(const String &in_name, const String &in_hint) {
	const String body = in_name.substr(0, significant_length(in_name));
	if (body.containsn("$" + in_hint)) {
		return true;
	}
	return ends_with_marked_hint(body.to_lower(), in_hint);
}

String strip_name_hint(const String &in_name, const String &in_hint) {
	const int length = significant_length(in_name);
	const String body = in_name.substr(0, length);
	const String tail = in_name.substr(length);

	if (body.containsn("$" + in_hint)) {
		return body.replace("$" + in_hint, "") + tail;
	}
	if (ends_with_marked_hint(body.to_lower(), in_hint)) {
		return body.substr(0, length - (in_hint.length() + 1)) + tail;
	}
	// The copy marks go as well when nothing was found to strip.
	return body;
}

NodeRole get_node_role(const String &in_name, bool in_is_mesh) {
	if (has_name_hint(in_name, "occ") || has_name_hint(in_name, "occonly")) {
		return NodeRole::OCCLUDER;
	}
	if (in_is_mesh && has_name_hint(in_name, "navmesh")) {
		return NodeRole::NAVMESH;
	}
	if (has_name_hint(in_name, "colonly") || has_name_hint(in_name, "convcolonly")) {
		return NodeRole::COLLISION_ONLY;
	}
	if (in_is_mesh && has_name_hint(in_name, "rigid")) {
		return NodeRole::RIGID_BODY;
	}
	if (in_is_mesh && (has_name_hint(in_name, "col") || has_name_hint(in_name, "convcol"))) {
		return NodeRole::COLLISION;
	}
	if (has_name_hint(in_name, "vehicle")) {
		return NodeRole::VEHICLE;
	}
	if (has_name_hint(in_name, "wheel")) {
		return NodeRole::WHEEL;
	}
	return in_is_mesh ? NodeRole::MESH_DATA : NodeRole::PLAIN;
}

Visibility get_type_visibility(const String &in_import_type, const String &in_option) {
	if (in_option.begins_with("mesh_library/")) {
		return in_import_type == "MeshLibrary" ? Visibility::SHOWN : Visibility::HIDDEN;
	}
	if (in_option.begins_with("array_mesh/")) {
		return in_import_type == "ArrayMesh" ? Visibility::SHOWN : Visibility::HIDDEN;
	}

	if (in_import_type == "AnimationLibrary") {
		// Animations are always imported here, and there is no scene to name or mesh to tune.
		const bool is_scene_only = in_option.begins_with("meshes/") || in_option.begins_with("skins/") || in_option == "nodes/root_type" || in_option == "nodes/root_name" || in_option == "nodes/root_script";
		return (in_option == "animation/import" || is_scene_only) ? Visibility::HIDDEN : Visibility::UNDECIDED;
	}

	if (in_import_type == "MeshLibrary" || in_import_type == "ArrayMesh") {
		if (in_option.begins_with("animation/") || in_option.begins_with("skins/") || in_option.begins_with("import_script/")) {
			return Visibility::HIDDEN;
		}
		// Only the scale of the root is left of the node options.
		if (in_option.begins_with("nodes/")) {
			return in_option == "nodes/root_scale" ? Visibility::SHOWN : Visibility::HIDDEN;
		}
	}
	return Visibility::UNDECIDED;
}

ShapeKind resolve_shape_kind(const int *in_shape, const int *in_body) {
	ShapeKind kind = in_shape ? ShapeKind(*in_shape) : ShapeKind::AUTOMATIC;
	if (kind != ShapeKind::AUTOMATIC) {
		return kind;
	}
	const BodyKind body = in_body ? BodyKind(*in_body) : BodyKind::STATIC;
	return body == BodyKind::DYNAMIC ? ShapeKind::DECOMPOSE_CONVEX : ShapeKind::TRIMESH;
}

PhysicsMode get_physics_mode(bool in_generate, const int *in_body) {
	if (!in_generate) {
		return PhysicsMode::NONE;
	}
	if (!in_body) {
		return PhysicsMode::MESH_AND_STATIC;
	}
	switch (BodyKind(*in_body)) {
		case BodyKind::DYNAMIC:
			return PhysicsMode::RIGID_AND_MESH;
		case BodyKind::AREA:
			return PhysicsMode::AREA_ONLY;
		default:
			return PhysicsMode::MESH_AND_STATIC;
	}
}

RestWarning get_rest_warning(bool in_has_animation, bool in_has_unique_names, int in_found_bones, bool in_bones_left) {
	if (!in_has_animation) {
		return RestWarning::NO_ANIMATION;
	}
	if (in_has_unique_names) {
		return RestWarning::RETARGETED;
	}
	// A rest animation that moves fewer than 15 bones is probably not a full pose.
	const bool too_few = in_found_bones < 15 || in_bones_left;
	return too_few ? RestWarning::FEW_BONES : RestWarning::NONE;
}

int get_cache_slot(const Vector<String> &in_sorted_sums, const String &in_new_sum) {
	for (int i = 0; i < in_sorted_sums.size(); i++) {
		if (in_new_sum == in_sorted_sums[i]) {
			return CACHE_KNOWN;
		}
		if (in_new_sum < in_sorted_sums[i]) {
			return i;
		}
	}
	return in_sorted_sums.size();
}

String get_slice_key(int in_slice, const String &in_suffix) {
	return vformat("slice_%d/%s", in_slice + 1, in_suffix);
}

Array get_animation_slices(Dictionary in_settings, float in_fps) {
	Array slices;
	const int count = in_settings.get("slices/amount", 0);
	for (int i = 0; i < count; i++) {
		// `get` leaves a missing key missing. Indexing would add it to the saved import options.
		const String name = in_settings.get(get_slice_key(i, "name"), String());
		const int first_frame = in_settings.get(get_slice_key(i, "start_frame"), 0);
		const int last_frame = in_settings.get(get_slice_key(i, "end_frame"), 0);
		const int loop_mode = in_settings.get(get_slice_key(i, "loop_mode"), 0);
		const bool save_enabled = in_settings.get(get_slice_key(i, "save_to_file/enabled"), false);
		const String save_path = in_settings.get(get_slice_key(i, "save_to_file/path"), String());
		const bool keep_custom = in_settings.get(get_slice_key(i, "save_to_file/keep_custom_tracks"), false);

		slices.push_back(name);
		slices.push_back(first_frame / in_fps);
		slices.push_back(last_frame / in_fps);
		slices.push_back(Animation::LoopMode(loop_mode));
		slices.push_back(save_enabled);
		slices.push_back(save_path);
		slices.push_back(keep_custom);
	}
	return slices;
}

int get_trim_channel(Animation::TrackType in_type) {
	switch (in_type) {
		case Animation::TYPE_POSITION_3D:
			return CHANNEL_POSITION;
		case Animation::TYPE_ROTATION_3D:
			return CHANNEL_ROTATION;
		case Animation::TYPE_SCALE_3D:
			return CHANNEL_SCALE;
		default:
			return -1;
	}
}

int get_track_insert_position(const Animation &in_animation, const EntityPath &in_path, Animation::TrackType in_type) {
	int position = -1;
	for (int i = 0; i < in_animation.get_track_count(); i++) {
		if (in_animation.track_get_path(i) != in_path) {
			if (position >= 0) {
				break;
			}
			continue;
		}
		const Animation::TrackType found = in_animation.track_get_type(i);
		if (position == -1) {
			// The first track of this node decides whether the new one goes before or after it.
			if (in_type < found) {
				return i;
			}
			position = i + 1;
		} else if (found < in_type) {
			position = i + 1;
		}
	}
	return position;
}

void keep_tracks(Animation &out_animation, const LocalVector<int> &in_kept) {
	const int total = out_animation.get_track_count();
	for (int to = 0; to < (int)in_kept.size(); to++) {
		if (in_kept[to] != to) {
			out_animation.track_swap(in_kept[to], to);
		}
	}
	for (int i = total - 1; i >= (int)in_kept.size(); i--) {
		out_animation.remove_track(i);
	}
}

} //namespace SceneImportRules
