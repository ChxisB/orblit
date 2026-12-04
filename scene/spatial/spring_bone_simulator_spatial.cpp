/**************************************************************************/
/*  spring_bone_simulator_spatial.cpp                                          */

#include "spring_bone_simulator_spatial.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/spatial/spring_bone_collision_spatial.h"

// Original VRM Spring Bone movement logic was distributed by (c) VRM Consortium. Licensed under the MIT license.

bool SpringBoneSimulator3D::_set(const StringName &in_path, const Variant &in_value) {
	String path = in_path;

	if (path.begins_with("settings/")) {
		int which = path.get_slicec('/', 1).to_int();
		String what = path.get_slicec('/', 2);
		RETURN_VALUE_IF_BAD_INDEX(which, (int)settings.size(), false);

		if (what == "root_bone_name") {
			set_root_bone_name(which, in_value);
		} else if (what == "root_bone") {
			set_root_bone(which, in_value);
		} else if (what == "end_bone_name") {
			set_end_bone_name(which, in_value);
		} else if (what == "end_bone") {
			String opt = path.get_slicec('/', 3);
			if (opt.is_empty()) {
				set_end_bone(which, in_value);
			} else if (opt == "direction") {
				set_end_bone_direction(which, static_cast<BoneDirection>((int)in_value));
			} else if (opt == "length") {
				set_end_bone_length(which, in_value);
			} else {
				return false;
			}
		} else if (what == "extend_end_bone") {
			set_extend_end_bone(which, in_value);
		} else if (what == "center_from") {
			set_center_from(which, static_cast<CenterFrom>((int)in_value));
		} else if (what == "center_node") {
			set_center_node(which, in_value);
		} else if (what == "center_bone") {
			set_center_bone(which, in_value);
		} else if (what == "center_bone_name") {
			set_center_bone_name(which, in_value);
		} else if (what == "individual_config") {
			set_individual_config(which, in_value);
		} else if (what == "rotation_axis") {
			set_rotation_axis(which, static_cast<RotationAxis>((int)in_value));
		} else if (what == "rotation_axis_vector") {
			set_rotation_axis_vector(which, in_value);
		} else if (what == "radius") {
			String opt = path.get_slicec('/', 3);
			if (opt == "value") {
				set_radius(which, in_value);
			} else if (opt == "damping_curve") {
				set_radius_damping_curve(which, in_value);
			} else {
				return false;
			}
		} else if (what == "stiffness") {
			String opt = path.get_slicec('/', 3);
			if (opt == "value") {
				set_stiffness(which, in_value);
			} else if (opt == "damping_curve") {
				set_stiffness_damping_curve(which, in_value);
			} else {
				return false;
			}
		} else if (what == "drag") {
			String opt = path.get_slicec('/', 3);
			if (opt == "value") {
				set_drag(which, in_value);
			} else if (opt == "damping_curve") {
				set_drag_damping_curve(which, in_value);
			} else {
				return false;
			}
		} else if (what == "gravity") {
			String opt = path.get_slicec('/', 3);
			if (opt == "value") {
				set_gravity(which, in_value);
			} else if (opt == "damping_curve") {
				set_gravity_damping_curve(which, in_value);
			} else if (opt == "direction") {
				set_gravity_direction(which, in_value);
			} else {
				return false;
			}
		} else if (what == "enable_all_child_collisions") {
			set_enable_all_child_collisions(which, in_value);
		} else if (what == "joint_count") {
			set_joint_count(which, in_value);
		} else if (what == "joints") {
			int idx = path.get_slicec('/', 3).to_int();
			String prop = path.get_slicec('/', 4);
			if (prop == "rotation_axis") {
				set_joint_rotation_axis(which, idx, static_cast<RotationAxis>((int)in_value));
			} else if (prop == "rotation_axis_vector") {
				set_joint_rotation_axis_vector(which, idx, in_value);
			} else if (prop == "radius") {
				set_joint_radius(which, idx, in_value);
			} else if (prop == "stiffness") {
				set_joint_stiffness(which, idx, in_value);
			} else if (prop == "drag") {
				set_joint_drag(which, idx, in_value);
			} else if (prop == "gravity") {
				set_joint_gravity(which, idx, in_value);
			} else if (prop == "gravity_direction") {
				set_joint_gravity_direction(which, idx, in_value);
			} else {
				return false;
			}
		} else if (what == "exclude_collision_count") {
			set_exclude_collision_count(which, in_value);
		} else if (what == "exclude_collisions") {
			int idx = path.get_slicec('/', 3).to_int();
			set_exclude_collision_path(which, idx, in_value);
		} else if (what == "collision_count") {
			set_collision_count(which, in_value);
		} else if (what == "collisions") {
			int idx = path.get_slicec('/', 3).to_int();
			set_collision_path(which, idx, in_value);
		} else {
			return false;
		}
	}
	return true;
}

bool SpringBoneSimulator3D::_get(const StringName &in_path, Variant &out_ret) const {
	String path = in_path;

	if (path.begins_with("settings/")) {
		int which = path.get_slicec('/', 1).to_int();
		String what = path.get_slicec('/', 2);
		RETURN_VALUE_IF_BAD_INDEX(which, (int)settings.size(), false);

		if (what == "root_bone_name") {
			out_ret = get_root_bone_name(which);
		} else if (what == "root_bone") {
			out_ret = get_root_bone(which);
		} else if (what == "end_bone_name") {
			out_ret = get_end_bone_name(which);
		} else if (what == "end_bone") {
			String opt = path.get_slicec('/', 3);
			if (opt.is_empty()) {
				out_ret = get_end_bone(which);
			} else if (opt == "direction") {
				out_ret = (int)get_end_bone_direction(which);
			} else if (opt == "length") {
				out_ret = get_end_bone_length(which);
			} else {
				return false;
			}
		} else if (what == "extend_end_bone") {
			out_ret = is_end_bone_extended(which);
		} else if (what == "center_from") {
			out_ret = (int)get_center_from(which);
		} else if (what == "center_node") {
			out_ret = get_center_node(which);
		} else if (what == "center_bone") {
			out_ret = get_center_bone(which);
		} else if (what == "center_bone_name") {
			out_ret = get_center_bone_name(which);
		} else if (what == "individual_config") {
			out_ret = is_config_individual(which);
		} else if (what == "rotation_axis") {
			out_ret = (int)get_rotation_axis(which);
		} else if (what == "rotation_axis_vector") {
			out_ret = get_rotation_axis_vector(which);
		} else if (what == "radius") {
			String opt = path.get_slicec('/', 3);
			if (opt == "value") {
				out_ret = get_radius(which);
			} else if (opt == "damping_curve") {
				out_ret = get_radius_damping_curve(which);
			} else {
				return false;
			}
		} else if (what == "stiffness") {
			String opt = path.get_slicec('/', 3);
			if (opt == "value") {
				out_ret = get_stiffness(which);
			} else if (opt == "damping_curve") {
				out_ret = get_stiffness_damping_curve(which);
			} else {
				return false;
			}
		} else if (what == "drag") {
			String opt = path.get_slicec('/', 3);
			if (opt == "value") {
				out_ret = get_drag(which);
			} else if (opt == "damping_curve") {
				out_ret = get_drag_damping_curve(which);
			} else {
				return false;
			}
		} else if (what == "gravity") {
			String opt = path.get_slicec('/', 3);
			if (opt == "value") {
				out_ret = get_gravity(which);
			} else if (opt == "damping_curve") {
				out_ret = get_gravity_damping_curve(which);
			} else if (opt == "direction") {
				out_ret = get_gravity_direction(which);
			} else {
				return false;
			}
		} else if (what == "enable_all_child_collisions") {
			out_ret = are_all_child_collisions_enabled(which);
		} else if (what == "joint_count") {
			out_ret = get_joint_count(which);
		} else if (what == "joints") {
			int idx = path.get_slicec('/', 3).to_int();
			String prop = path.get_slicec('/', 4);
			if (prop == "bone_name") {
				out_ret = get_joint_bone_name(which, idx);
			} else if (prop == "bone") {
				out_ret = get_joint_bone(which, idx);
			} else if (prop == "rotation_axis") {
				out_ret = (int)get_joint_rotation_axis(which, idx);
			} else if (prop == "rotation_axis_vector") {
				out_ret = get_joint_rotation_axis_vector(which, idx);
			} else if (prop == "radius") {
				out_ret = get_joint_radius(which, idx);
			} else if (prop == "stiffness") {
				out_ret = get_joint_stiffness(which, idx);
			} else if (prop == "drag") {
				out_ret = get_joint_drag(which, idx);
			} else if (prop == "gravity") {
				out_ret = get_joint_gravity(which, idx);
			} else if (prop == "gravity_direction") {
				out_ret = get_joint_gravity_direction(which, idx);
			} else {
				return false;
			}
		} else if (what == "exclude_collision_count") {
			out_ret = get_exclude_collision_count(which);
		} else if (what == "exclude_collisions") {
			int idx = path.get_slicec('/', 3).to_int();
			out_ret = get_exclude_collision_path(which, idx);
		} else if (what == "collision_count") {
			out_ret = get_collision_count(which);
		} else if (what == "collisions") {
			int idx = path.get_slicec('/', 3).to_int();
			out_ret = get_collision_path(which, idx);
		} else {
			return false;
		}
	}
	return true;
}

void SpringBoneSimulator3D::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	String enum_hint;
	Skeleton3D *skeleton = get_skeleton();
	if (skeleton) {
		enum_hint = skeleton->get_concatenated_bone_names();
	}

	LocalVector<PropertyInfo> props;

	for (uint32_t i = 0; i < settings.size(); i++) {
		String path = "settings/" + itos(i) + "/";
		props.push_back(PropertyInfo(Variant::STRING, path + "root_bone_name", PROPERTY_HINT_ENUM_SUGGESTION, enum_hint));
		props.push_back(PropertyInfo(Variant::INT, path + "root_bone", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));
		props.push_back(PropertyInfo(Variant::STRING, path + "end_bone_name", PROPERTY_HINT_ENUM_SUGGESTION, enum_hint));
		props.push_back(PropertyInfo(Variant::INT, path + "end_bone", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));
		props.push_back(PropertyInfo(Variant::BOOL, path + "extend_end_bone"));
		props.push_back(PropertyInfo(Variant::INT, path + "end_bone/direction", PROPERTY_HINT_ENUM, SkeletonModifier3D::get_hint_bone_direction()));
		props.push_back(PropertyInfo(Variant::FLOAT, path + "end_bone/length", PROPERTY_HINT_RANGE, "0,1,0.001,or_greater,suffix:m"));
		props.push_back(PropertyInfo(Variant::INT, path + "center_from", PROPERTY_HINT_ENUM, "WorldOrigin,Entity,Bone"));
		props.push_back(PropertyInfo(Variant::ENTITY_PATH, path + "center_node"));
		props.push_back(PropertyInfo(Variant::STRING, path + "center_bone_name", PROPERTY_HINT_ENUM_SUGGESTION, enum_hint));
		props.push_back(PropertyInfo(Variant::INT, path + "center_bone", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR));
		props.push_back(PropertyInfo(Variant::BOOL, path + "individual_config"));
		props.push_back(PropertyInfo(Variant::INT, path + "rotation_axis", PROPERTY_HINT_ENUM, SkeletonModifier3D::get_hint_rotation_axis()));
		props.push_back(PropertyInfo(Variant::VECTOR3, path + "rotation_axis_vector"));
		props.push_back(PropertyInfo(Variant::FLOAT, path + "radius/value", PROPERTY_HINT_RANGE, "0,1,0.001,or_greater,suffix:m"));
		props.push_back(PropertyInfo(Variant::OBJECT, path + "radius/damping_curve", PROPERTY_HINT_RESOURCE_TYPE, Curve::get_static_class_name()));
		props.push_back(PropertyInfo(Variant::FLOAT, path + "stiffness/value", PROPERTY_HINT_RANGE, "0,4,0.01,or_greater"));
		props.push_back(PropertyInfo(Variant::OBJECT, path + "stiffness/damping_curve", PROPERTY_HINT_RESOURCE_TYPE, Curve::get_static_class_name()));
		props.push_back(PropertyInfo(Variant::FLOAT, path + "drag/value", PROPERTY_HINT_RANGE, "0,1,0.01,or_greater"));
		props.push_back(PropertyInfo(Variant::OBJECT, path + "drag/damping_curve", PROPERTY_HINT_RESOURCE_TYPE, Curve::get_static_class_name()));
		props.push_back(PropertyInfo(Variant::FLOAT, path + "gravity/value", PROPERTY_HINT_RANGE, "0,1,0.01,or_greater,or_less,suffix:m/s"));
		props.push_back(PropertyInfo(Variant::OBJECT, path + "gravity/damping_curve", PROPERTY_HINT_RESOURCE_TYPE, Curve::get_static_class_name()));
		props.push_back(PropertyInfo(Variant::VECTOR3, path + "gravity/direction"));
		props.push_back(PropertyInfo(Variant::INT, path + "joint_count", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_ARRAY, "Joints," + path + "joints/,static,const"));
		for (uint32_t j = 0; j < settings[i]->joints.size(); j++) {
			String joint_path = path + "joints/" + itos(j) + "/";
			props.push_back(PropertyInfo(Variant::STRING, joint_path + "bone_name", PROPERTY_HINT_ENUM_SUGGESTION, enum_hint, PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_READ_ONLY));
			props.push_back(PropertyInfo(Variant::INT, joint_path + "bone", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_READ_ONLY));
			props.push_back(PropertyInfo(Variant::INT, joint_path + "rotation_axis", PROPERTY_HINT_ENUM, SkeletonModifier3D::get_hint_rotation_axis()));
			props.push_back(PropertyInfo(Variant::VECTOR3, joint_path + "rotation_axis_vector"));
			props.push_back(PropertyInfo(Variant::FLOAT, joint_path + "radius", PROPERTY_HINT_RANGE, "0,1,0.001,or_greater,suffix:m"));
			props.push_back(PropertyInfo(Variant::FLOAT, joint_path + "stiffness", PROPERTY_HINT_RANGE, "0,4,0.01,or_greater"));
			props.push_back(PropertyInfo(Variant::FLOAT, joint_path + "drag", PROPERTY_HINT_RANGE, "0,1,0.01,or_greater"));
			props.push_back(PropertyInfo(Variant::FLOAT, joint_path + "gravity", PROPERTY_HINT_RANGE, "0,1,0.01,or_greater,or_less,suffix:m/s"));
			props.push_back(PropertyInfo(Variant::VECTOR3, joint_path + "gravity_direction"));
		}
		props.push_back(PropertyInfo(Variant::BOOL, path + "enable_all_child_collisions"));
		props.push_back(PropertyInfo(Variant::INT, path + "exclude_collision_count", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_ARRAY, "Exclude Collisions," + path + "exclude_collisions/"));
		for (uint32_t j = 0; j < settings[i]->exclude_collisions.size(); j++) {
			String collision_path = path + "exclude_collisions/" + itos(j);
			props.push_back(PropertyInfo(Variant::ENTITY_PATH, collision_path, PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "SpringBoneCollision3D"));
		}
		props.push_back(PropertyInfo(Variant::INT, path + "collision_count", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_ARRAY, "Collisions," + path + "collisions/"));
		for (uint32_t j = 0; j < settings[i]->collisions.size(); j++) {
			String collision_path = path + "collisions/" + itos(j);
			props.push_back(PropertyInfo(Variant::ENTITY_PATH, collision_path, PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "SpringBoneCollision3D"));
		}
	}

	for (PropertyInfo &p : props) {
		_validate_dynamic_prop(p);
		in_list_arg->push_back(p);
	}
}

void SpringBoneSimulator3D::_validate_dynamic_prop(PropertyInfo &in_property) const {
	PackedStringArray split = in_property.name.split("/");
	if (split.size() > 2 && split[0] == "settings") {
		int which = split[1].to_int();

		// Extended end bone option.
		bool force_hide = false;
		if (split[2] == "extend_end_bone" && get_end_bone(which) == -1) {
			in_property.usage = PROPERTY_USAGE_NONE;
			force_hide = true;
		}
		if (force_hide || (split[2] == "end_bone" && !is_end_bone_extended(which) && split.size() > 3)) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}

		// Center option.
		if (get_center_from(which) != CENTER_FROM_BONE && (split[2] == "center_bone" || split[2] == "center_bone_name")) {
			in_property.usage = PROPERTY_USAGE_NONE;
		}
		if (get_center_from(which) != CENTER_FROM_NODE && split[2] == "center_node") {
			in_property.usage = PROPERTY_USAGE_NONE;
		}

		// Joints option.
		if (is_config_individual(which)) {
			if (split[2] == "rotation_axis" || split[2] == "rotation_axis_vector" || split[2] == "radius" || split[2] == "radius_damping_curve" ||
					split[2] == "stiffness" || split[2] == "stiffness_damping_curve" ||
					split[2] == "drag" || split[2] == "drag_damping_curve" ||
					split[2] == "gravity" || split[2] == "gravity_damping_curve" || split[2] == "gravity_direction") {
				in_property.usage = PROPERTY_USAGE_NONE;
			}
		} else {
			if (split[2] == "joints" || split[2] == "joint_count") {
				// Don't storage them since they are overridden by _update_joints().
				in_property.usage ^= PROPERTY_USAGE_STORAGE;
				in_property.usage |= PROPERTY_USAGE_READ_ONLY;
			}
			if (split[2] == "rotation_axis_vector" && get_rotation_axis(which) != ROTATION_AXIS_CUSTOM) {
				in_property.usage = PROPERTY_USAGE_NONE;
			}
		}

		// Collisions option.
		if (are_all_child_collisions_enabled(which)) {
			if (split[2] == "collisions" || split[2] == "collision_count") {
				in_property.usage = PROPERTY_USAGE_NONE;
			}
		} else {
			if (split[2] == "exclude_collisions" || split[2] == "exclude_collision_count") {
				in_property.usage = PROPERTY_USAGE_NONE;
			}
		}
	}
	if (split.size() > 3 && split[0] == "settings") {
		int which = split[1].to_int();
		int joint = split[3].to_int();
		// Joints option.
		if (split[2] == "joints" && split.size() > 4) {
			if (split[4] == "rotation_axis_vector" && get_joint_rotation_axis(which, joint) != ROTATION_AXIS_CUSTOM) {
				in_property.usage = PROPERTY_USAGE_NONE;
			}
		}
	}
}

void SpringBoneSimulator3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
#ifdef TOOLS_ENABLED
			if (Engine::get_singleton()->is_editor_hint()) {
				set_notify_local_transform(true); // Used for updating gizmo in editor.
			}
#endif // TOOLS_ENABLED
			_make_collisions_dirty();
			_make_all_joints_dirty();
		} break;
#ifdef TOOLS_ENABLED
		case NOTIFICATION_LOCAL_TRANSFORM_CHANGED: {
			_make_gizmo_dirty();
		} break;
		case NOTIFICATION_EDITOR_PRE_SAVE: {
			saving = true;
		} break;
		case NOTIFICATION_EDITOR_POST_SAVE: {
			saving = false;
		} break;
#endif // TOOLS_ENABLED
	}
}

// Setting.

void SpringBoneSimulator3D::set_root_bone_name(int in_index, const String &in_bone_name) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	settings[in_index]->root_bone_name = in_bone_name;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		set_root_bone(in_index, sk->find_bone(settings[in_index]->root_bone_name));
	}
}

String SpringBoneSimulator3D::get_root_bone_name(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), String());
	return settings[in_index]->root_bone_name;
}

void SpringBoneSimulator3D::set_root_bone(int in_index, int in_bone) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	bool changed = settings[in_index]->root_bone != in_bone;
	settings[in_index]->root_bone = in_bone;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		if (settings[in_index]->root_bone <= -1 || settings[in_index]->root_bone >= sk->get_bone_count()) {
			PRINT_EDITOR_WARNING("Setting: " + itos(in_index) + ": Root bone index '" + itos(in_bone) + "' is out of range!");
			settings[in_index]->root_bone = -1;
		} else {
			settings[in_index]->root_bone_name = sk->get_bone_name(settings[in_index]->root_bone);
		}
	}
	if (changed) {
		_update_joint_array(in_index);
	}
}

int SpringBoneSimulator3D::get_root_bone(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), -1);
	return settings[in_index]->root_bone;
}

void SpringBoneSimulator3D::set_end_bone_name(int in_index, const String &in_bone_name) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	settings[in_index]->end_bone_name = in_bone_name;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		set_end_bone(in_index, sk->find_bone(settings[in_index]->end_bone_name));
	}
}

String SpringBoneSimulator3D::get_end_bone_name(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), String());
	return settings[in_index]->end_bone_name;
}

void SpringBoneSimulator3D::set_end_bone(int in_index, int in_bone) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	bool changed = settings[in_index]->end_bone != in_bone;
	settings[in_index]->end_bone = in_bone;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		if (settings[in_index]->end_bone <= -1 || settings[in_index]->end_bone >= sk->get_bone_count()) {
			PRINT_EDITOR_WARNING("Setting: " + itos(in_index) + ": End bone index '" + itos(in_bone) + "' is out of range!");
			settings[in_index]->end_bone = -1;
		} else {
			settings[in_index]->end_bone_name = sk->get_bone_name(settings[in_index]->end_bone);
		}
	}
	if (changed) {
		_update_joint_array(in_index);
	}
	notify_property_list_changed();
}

int SpringBoneSimulator3D::get_end_bone(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), -1);
	return settings[in_index]->end_bone;
}

void SpringBoneSimulator3D::set_extend_end_bone(int in_index, bool in_enabled) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	settings[in_index]->extend_end_bone = in_enabled;
	_make_joints_dirty(in_index, true);
	notify_property_list_changed();
}

bool SpringBoneSimulator3D::is_end_bone_extended(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), false);
	return settings[in_index]->extend_end_bone;
}

void SpringBoneSimulator3D::set_end_bone_direction(int in_index, BoneDirection in_bone_direction) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	settings[in_index]->end_bone_direction = in_bone_direction;
#ifdef TOOLS_ENABLED
	_make_gizmo_dirty();
#endif // TOOLS_ENABLED
	if (mutable_bone_axes) {
		return; // Chain dir will be recaluclated in _update_bone_axis().
	}
	_make_joints_dirty(in_index, true);
}

SkeletonModifier3D::BoneDirection SpringBoneSimulator3D::get_end_bone_direction(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), BONE_DIRECTION_FROM_PARENT);
	return settings[in_index]->end_bone_direction;
}

void SpringBoneSimulator3D::set_end_bone_length(int in_index, float in_length_arg) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	float old = settings[in_index]->end_bone_length;
	settings[in_index]->end_bone_length = in_length_arg;
#ifdef TOOLS_ENABLED
	_make_gizmo_dirty();
#endif // TOOLS_ENABLED
	if (mutable_bone_axes && Math::is_zero_approx(old) == Math::is_zero_approx(in_length_arg)) {
		return; // If chain size is not changed, length will be recaluclated in _update_bone_axis().
	}
	_make_joints_dirty(in_index, true);
}

float SpringBoneSimulator3D::get_end_bone_length(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), 0);
	return settings[in_index]->end_bone_length;
}

Vector3 SpringBoneSimulator3D::get_end_bone_axis(int in_end_bone, BoneDirection in_direction) const {
	Vector3 axis;
	if (in_direction == BONE_DIRECTION_FROM_PARENT) {
		Skeleton3D *sk = get_skeleton();
		if (sk) {
			axis = sk->get_bone_rest(in_end_bone).basis.xform_inv(mutable_bone_axes ? sk->get_bone_pose(in_end_bone).origin : sk->get_bone_rest(in_end_bone).origin);
			axis.normalize();
		}
	} else {
		axis = get_vector_from_bone_axis(static_cast<BoneAxis>((int)in_direction));
	}
	return axis;
}

void SpringBoneSimulator3D::set_center_from(int in_index, CenterFrom in_center_from) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	bool center_changed = settings[in_index]->center_from != in_center_from;
	settings[in_index]->center_from = in_center_from;
	if (center_changed) {
		reset();
	}
	notify_property_list_changed();
}

SpringBoneSimulator3D::CenterFrom SpringBoneSimulator3D::get_center_from(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), CENTER_FROM_WORLD_ORIGIN);
	return settings[in_index]->center_from;
}

void SpringBoneSimulator3D::set_center_node(int in_index, const EntityPath &in_node_path) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	bool center_changed = settings[in_index]->center_node != in_node_path;
	if (should_check_node_path() && !in_node_path.is_empty() && !Object::cast_to<Entity3D>(get_entity_or_null(in_node_path))) {
		PRINT_EDITOR_WARNING("Setting: " + itos(in_index) + ": Center node '" + String(in_node_path) + "' not found.");
	}
	settings[in_index]->center_node = in_node_path;
	if (center_changed) {
		reset();
	}
}

EntityPath SpringBoneSimulator3D::get_center_node(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), EntityPath());
	return settings[in_index]->center_node;
}

void SpringBoneSimulator3D::set_center_bone_name(int in_index, const String &in_bone_name) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	settings[in_index]->center_bone_name = in_bone_name;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		set_center_bone(in_index, sk->find_bone(settings[in_index]->center_bone_name));
	}
}

String SpringBoneSimulator3D::get_center_bone_name(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), String());
	return settings[in_index]->center_bone_name;
}

void SpringBoneSimulator3D::set_center_bone(int in_index, int in_bone) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	bool center_changed = settings[in_index]->center_bone != in_bone;
	settings[in_index]->center_bone = in_bone;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		if (settings[in_index]->center_bone <= -1 || settings[in_index]->center_bone >= sk->get_bone_count()) {
			PRINT_EDITOR_WARNING("Setting: " + itos(in_index) + ": Center bone index '" + itos(in_bone) + "' is out of range!");
			settings[in_index]->center_bone = -1;
		} else {
			settings[in_index]->center_bone_name = sk->get_bone_name(settings[in_index]->center_bone);
		}
	}
	if (center_changed) {
		reset();
	}
}

int SpringBoneSimulator3D::get_center_bone(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), -1);
	return settings[in_index]->center_bone;
}

void SpringBoneSimulator3D::set_radius(int in_index, float in_radius) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	if (is_config_individual(in_index)) {
		return; // Joint config is individual mode.
	}
	settings[in_index]->radius = in_radius;
	_make_joints_dirty(in_index);
}

float SpringBoneSimulator3D::get_radius(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), 0);
	return settings[in_index]->radius;
}

void SpringBoneSimulator3D::set_radius_damping_curve(int in_index, const Ref<Curve> &in_damping_curve) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	if (is_config_individual(in_index)) {
		return; // Joint config is individual mode.
	}
	if (settings[in_index]->radius_damping_curve.is_valid()) {
		settings[in_index]->radius_damping_curve->disconnect_changed(member_callable(this, &SpringBoneSimulator3D::_make_joints_dirty));
	}
	settings[in_index]->radius_damping_curve = in_damping_curve;
	if (settings[in_index]->radius_damping_curve.is_valid()) {
		settings[in_index]->radius_damping_curve->connect_changed(member_callable(this, &SpringBoneSimulator3D::_make_joints_dirty).bind(in_index, false));
	}
	_make_joints_dirty(in_index);
}

Ref<Curve> SpringBoneSimulator3D::get_radius_damping_curve(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), Ref<Curve>());
	return settings[in_index]->radius_damping_curve;
}

void SpringBoneSimulator3D::set_stiffness(int in_index, float in_stiffness) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	if (is_config_individual(in_index)) {
		return; // Joint config is individual mode.
	}
	settings[in_index]->stiffness = in_stiffness;
	_make_joints_dirty(in_index);
}

float SpringBoneSimulator3D::get_stiffness(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), 0);
	return settings[in_index]->stiffness;
}

void SpringBoneSimulator3D::set_stiffness_damping_curve(int in_index, const Ref<Curve> &in_damping_curve) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	if (is_config_individual(in_index)) {
		return; // Joint config is individual mode.
	}
	if (settings[in_index]->stiffness_damping_curve.is_valid()) {
		settings[in_index]->stiffness_damping_curve->disconnect_changed(member_callable(this, &SpringBoneSimulator3D::_make_joints_dirty));
	}
	settings[in_index]->stiffness_damping_curve = in_damping_curve;
	if (settings[in_index]->stiffness_damping_curve.is_valid()) {
		settings[in_index]->stiffness_damping_curve->connect_changed(member_callable(this, &SpringBoneSimulator3D::_make_joints_dirty).bind(in_index, false));
	}
	_make_joints_dirty(in_index);
}

Ref<Curve> SpringBoneSimulator3D::get_stiffness_damping_curve(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), Ref<Curve>());
	return settings[in_index]->stiffness_damping_curve;
}

void SpringBoneSimulator3D::set_drag(int in_index, float in_drag) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	if (is_config_individual(in_index)) {
		return; // Joint config is individual mode.
	}
	settings[in_index]->drag = in_drag;
	_make_joints_dirty(in_index);
}

float SpringBoneSimulator3D::get_drag(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), 0);
	return settings[in_index]->drag;
}

void SpringBoneSimulator3D::set_drag_damping_curve(int in_index, const Ref<Curve> &in_damping_curve) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	if (is_config_individual(in_index)) {
		return; // Joint config is individual mode.
	}
	if (settings[in_index]->drag_damping_curve.is_valid()) {
		settings[in_index]->drag_damping_curve->disconnect_changed(member_callable(this, &SpringBoneSimulator3D::_make_joints_dirty));
	}
	settings[in_index]->drag_damping_curve = in_damping_curve;
	if (settings[in_index]->drag_damping_curve.is_valid()) {
		settings[in_index]->drag_damping_curve->connect_changed(member_callable(this, &SpringBoneSimulator3D::_make_joints_dirty).bind(in_index, false));
	}
	_make_joints_dirty(in_index);
}

Ref<Curve> SpringBoneSimulator3D::get_drag_damping_curve(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), Ref<Curve>());
	return settings[in_index]->drag_damping_curve;
}

void SpringBoneSimulator3D::set_gravity(int in_index, float in_gravity) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	if (is_config_individual(in_index)) {
		return; // Joint config is individual mode.
	}
	settings[in_index]->gravity = in_gravity;
	_make_joints_dirty(in_index);
}

float SpringBoneSimulator3D::get_gravity(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), 0);
	return settings[in_index]->gravity;
}

void SpringBoneSimulator3D::set_gravity_damping_curve(int in_index, const Ref<Curve> &in_damping_curve) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	if (is_config_individual(in_index)) {
		return; // Joint config is individual mode.
	}
	if (settings[in_index]->gravity_damping_curve.is_valid()) {
		settings[in_index]->gravity_damping_curve->disconnect_changed(member_callable(this, &SpringBoneSimulator3D::_make_joints_dirty));
	}
	settings[in_index]->gravity_damping_curve = in_damping_curve;
	if (settings[in_index]->gravity_damping_curve.is_valid()) {
		settings[in_index]->gravity_damping_curve->connect_changed(member_callable(this, &SpringBoneSimulator3D::_make_joints_dirty).bind(in_index, false));
	}
	_make_joints_dirty(in_index);
}

Ref<Curve> SpringBoneSimulator3D::get_gravity_damping_curve(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), Ref<Curve>());
	return settings[in_index]->gravity_damping_curve;
}

void SpringBoneSimulator3D::set_gravity_direction(int in_index, const Vector3 &in_gravity_direction) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	RETURN_IF(in_gravity_direction.is_zero_approx());
	if (is_config_individual(in_index)) {
		return; // Joint config is individual mode.
	}
	settings[in_index]->gravity_direction = in_gravity_direction;
	_make_joints_dirty(in_index);
}

Vector3 SpringBoneSimulator3D::get_gravity_direction(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), Vector3(0, -1, 0));
	return settings[in_index]->gravity_direction;
}

void SpringBoneSimulator3D::set_rotation_axis(int in_index, RotationAxis in_axis) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	if (is_config_individual(in_index)) {
		return; // Joint config is individual mode.
	}
	settings[in_index]->rotation_axis = in_axis;
	_make_joints_dirty(in_index);
	notify_property_list_changed();
}

SkeletonModifier3D::RotationAxis SpringBoneSimulator3D::get_rotation_axis(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), ROTATION_AXIS_ALL);
	return settings[in_index]->rotation_axis;
}

void SpringBoneSimulator3D::set_rotation_axis_vector(int in_index, const Vector3 &in_vector) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	if (is_config_individual(in_index) || settings[in_index]->rotation_axis != ROTATION_AXIS_CUSTOM) {
		return; // Joint config is individual mode.
	}
	settings[in_index]->rotation_axis_vector = in_vector;
	_make_joints_dirty(in_index);
}

Vector3 SpringBoneSimulator3D::get_rotation_axis_vector(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), Vector3());
	Vector3 ret;
	switch (settings[in_index]->rotation_axis) {
		case ROTATION_AXIS_X:
			ret = Vector3(1, 0, 0);
			break;
		case ROTATION_AXIS_Y:
			ret = Vector3(0, 1, 0);
			break;
		case ROTATION_AXIS_Z:
			ret = Vector3(0, 0, 1);
			break;
		case ROTATION_AXIS_ALL:
			ret = Vector3(0, 0, 0);
			break;
		case ROTATION_AXIS_CUSTOM:
			ret = settings[in_index]->rotation_axis_vector;
			break;
	}
	return ret;
}

void SpringBoneSimulator3D::set_setting_count(int in_count) {
	RETURN_IF(in_count < 0);

	int delta = in_count - (int)settings.size();
	if (delta < 0) {
		for (int i = delta; i < 0; i++) {
			heap_delete(settings[(int)settings.size() + i]);
			settings[(int)settings.size() + i] = nullptr;
		}
	}
	settings.resize(in_count);
	delta++;
	if (delta > 1) {
		for (int i = 1; i < delta; i++) {
			settings[in_count - i] = heap_new(SpringBone3DSetting);
		}
	}
	notify_property_list_changed();
}

int SpringBoneSimulator3D::get_setting_count() const {
	return settings.size();
}

void SpringBoneSimulator3D::clear_settings() {
	set_setting_count(0);
}

// Individual joints.

void SpringBoneSimulator3D::set_individual_config(int in_index, bool in_enabled) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	settings[in_index]->individual_config = in_enabled;
	_make_joints_dirty(in_index, true);
	notify_property_list_changed();
}

bool SpringBoneSimulator3D::is_config_individual(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), false);
	return settings[in_index]->individual_config;
}

String SpringBoneSimulator3D::get_joint_bone_name(int in_index, int in_joint) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), String());
	const LocalVector<SpringBone3DJointSetting *> &joints = settings[in_index]->joints;
	RETURN_VALUE_IF_BAD_INDEX(in_joint, (int)joints.size(), String());
	return joints[in_joint]->bone_name;
}

void SpringBoneSimulator3D::_set_joint_bone(int in_index, int in_joint, int in_bone) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	const LocalVector<SpringBone3DJointSetting *> &joints = settings[in_index]->joints;
	RETURN_IF_BAD_INDEX(in_joint, (int)joints.size());
	joints[in_joint]->bone = in_bone;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		if (joints[in_joint]->bone <= -1 || joints[in_joint]->bone >= sk->get_bone_count()) {
			PRINT_EDITOR_WARNING("Setting: " + itos(in_index) + " : Joint: " + itos(in_joint) + ": bone index '" + itos(in_bone) + "' is out of range!");
			joints[in_joint]->bone = -1;
		} else {
			joints[in_joint]->bone_name = sk->get_bone_name(joints[in_joint]->bone);
		}
	}
}

int SpringBoneSimulator3D::get_joint_bone(int in_index, int in_joint) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), -1);
	const LocalVector<SpringBone3DJointSetting *> &joints = settings[in_index]->joints;
	RETURN_VALUE_IF_BAD_INDEX(in_joint, (int)joints.size(), -1);
	return joints[in_joint]->bone;
}

void SpringBoneSimulator3D::set_joint_radius(int in_index, int in_joint, float in_radius) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	if (!is_config_individual(in_index)) {
		return; // Joints are read-only.
	}
	const LocalVector<SpringBone3DJointSetting *> &joints = settings[in_index]->joints;
	RETURN_IF_BAD_INDEX(in_joint, (int)joints.size());
	joints[in_joint]->radius = in_radius;
#ifdef TOOLS_ENABLED
	_make_gizmo_dirty();
#endif // TOOLS_ENABLED
}

float SpringBoneSimulator3D::get_joint_radius(int in_index, int in_joint) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), 0);
	const LocalVector<SpringBone3DJointSetting *> &joints = settings[in_index]->joints;
	RETURN_VALUE_IF_BAD_INDEX(in_joint, (int)joints.size(), 0);
	return joints[in_joint]->radius;
}

void SpringBoneSimulator3D::set_joint_stiffness(int in_index, int in_joint, float in_stiffness) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	if (!is_config_individual(in_index)) {
		return; // Joints are read-only.
	}
	const LocalVector<SpringBone3DJointSetting *> &joints = settings[in_index]->joints;
	RETURN_IF_BAD_INDEX(in_joint, (int)joints.size());
	joints[in_joint]->stiffness = in_stiffness;
}

float SpringBoneSimulator3D::get_joint_stiffness(int in_index, int in_joint) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), 0);
	const LocalVector<SpringBone3DJointSetting *> &joints = settings[in_index]->joints;
	RETURN_VALUE_IF_BAD_INDEX(in_joint, (int)joints.size(), 0);
	return joints[in_joint]->stiffness;
}

void SpringBoneSimulator3D::set_joint_drag(int in_index, int in_joint, float in_drag) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	if (!is_config_individual(in_index)) {
		return; // Joints are read-only.
	}
	const LocalVector<SpringBone3DJointSetting *> &joints = settings[in_index]->joints;
	RETURN_IF_BAD_INDEX(in_joint, (int)joints.size());
	joints[in_joint]->drag = in_drag;
}

float SpringBoneSimulator3D::get_joint_drag(int in_index, int in_joint) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), 0);
	const LocalVector<SpringBone3DJointSetting *> &joints = settings[in_index]->joints;
	RETURN_VALUE_IF_BAD_INDEX(in_joint, (int)joints.size(), 0);
	return joints[in_joint]->drag;
}

void SpringBoneSimulator3D::set_joint_gravity(int in_index, int in_joint, float in_gravity) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	if (!is_config_individual(in_index)) {
		return; // Joints are read-only.
	}
	const LocalVector<SpringBone3DJointSetting *> &joints = settings[in_index]->joints;
	RETURN_IF_BAD_INDEX(in_joint, (int)joints.size());
	joints[in_joint]->gravity = in_gravity;
}

float SpringBoneSimulator3D::get_joint_gravity(int in_index, int in_joint) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), 0);
	const LocalVector<SpringBone3DJointSetting *> &joints = settings[in_index]->joints;
	RETURN_VALUE_IF_BAD_INDEX(in_joint, (int)joints.size(), 0);
	return joints[in_joint]->gravity;
}

void SpringBoneSimulator3D::set_joint_gravity_direction(int in_index, int in_joint, const Vector3 &in_gravity_direction) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	RETURN_IF(in_gravity_direction.is_zero_approx());
	if (!is_config_individual(in_index)) {
		return; // Joints are read-only.
	}
	const LocalVector<SpringBone3DJointSetting *> &joints = settings[in_index]->joints;
	RETURN_IF_BAD_INDEX(in_joint, (int)joints.size());
	joints[in_joint]->gravity_direction = in_gravity_direction;
}

Vector3 SpringBoneSimulator3D::get_joint_gravity_direction(int in_index, int in_joint) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), Vector3(0, -1, 0));
	const LocalVector<SpringBone3DJointSetting *> &joints = settings[in_index]->joints;
	RETURN_VALUE_IF_BAD_INDEX(in_joint, (int)joints.size(), Vector3(0, -1, 0));
	return joints[in_joint]->gravity_direction;
}

void SpringBoneSimulator3D::set_joint_rotation_axis(int in_index, int in_joint, RotationAxis in_axis) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	if (!is_config_individual(in_index)) {
		return; // Joints are read-only.
	}
	const LocalVector<SpringBone3DJointSetting *> &joints = settings[in_index]->joints;
	RETURN_IF_BAD_INDEX(in_joint, (int)joints.size());
	joints[in_joint]->rotation_axis = in_axis;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		_validate_rotation_axis(sk, in_index, in_joint);
	}
	notify_property_list_changed();
	settings[in_index]->simulation_dirty = true;
#ifdef TOOLS_ENABLED
	_make_gizmo_dirty();
#endif // TOOLS_ENABLED
}

SkeletonModifier3D::RotationAxis SpringBoneSimulator3D::get_joint_rotation_axis(int in_index, int in_joint) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), ROTATION_AXIS_ALL);
	const LocalVector<SpringBone3DJointSetting *> &joints = settings[in_index]->joints;
	RETURN_VALUE_IF_BAD_INDEX(in_joint, (int)joints.size(), ROTATION_AXIS_ALL);
	return joints[in_joint]->rotation_axis;
}

void SpringBoneSimulator3D::set_joint_rotation_axis_vector(int in_index, int in_joint, const Vector3 &in_vector) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	if (!is_config_individual(in_index) || settings[in_index]->rotation_axis != ROTATION_AXIS_CUSTOM) {
		return; // Joints are read-only.
	}
	const LocalVector<SpringBone3DJointSetting *> &joints = settings[in_index]->joints;
	RETURN_IF_BAD_INDEX(in_joint, (int)joints.size());
	joints[in_joint]->rotation_axis_vector = in_vector;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		_validate_rotation_axis(sk, in_index, in_joint);
	}
	settings[in_index]->simulation_dirty = true;
#ifdef TOOLS_ENABLED
	_make_gizmo_dirty();
#endif // TOOLS_ENABLED
}

Vector3 SpringBoneSimulator3D::get_joint_rotation_axis_vector(int in_index, int in_joint) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), Vector3());
	const LocalVector<SpringBone3DJointSetting *> &joints = settings[in_index]->joints;
	RETURN_VALUE_IF_BAD_INDEX(in_joint, (int)joints.size(), Vector3());
	return joints[in_joint]->get_rotation_axis_vector();
}

void SpringBoneSimulator3D::set_joint_count(int in_index, int in_count) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	RETURN_IF(in_count < 0);
	LocalVector<SpringBone3DJointSetting *> &joints = settings[in_index]->joints;
	int delta = in_count - joints.size();
	if (delta < 0) {
		for (int i = delta; i < 0; i++) {
			heap_delete(joints[joints.size() + i]);
			joints[joints.size() + i] = nullptr;
		}
	}
	joints.resize(in_count);
	delta++;
	if (delta > 1) {
		for (int i = 1; i < delta; i++) {
			joints[in_count - i] = heap_new(SpringBone3DJointSetting);
		}
	}
	notify_property_list_changed();
}

int SpringBoneSimulator3D::get_joint_count(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), 0);
	const LocalVector<SpringBone3DJointSetting *> &joints = settings[in_index]->joints;
	return joints.size();
}

// Individual collisions.

void SpringBoneSimulator3D::set_enable_all_child_collisions(int in_index, bool in_enabled) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	settings[in_index]->enable_all_child_collisions = in_enabled;
	notify_property_list_changed();
}

bool SpringBoneSimulator3D::are_all_child_collisions_enabled(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), false);
	return settings[in_index]->enable_all_child_collisions;
}

void SpringBoneSimulator3D::set_exclude_collision_path(int in_index, int in_collision, const EntityPath &in_node_path) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	if (!are_all_child_collisions_enabled(in_index)) {
		return; // Exclude collision list is disabled.
	}
	LocalVector<EntityPath> &setting_exclude_collisions = settings[in_index]->exclude_collisions;
	RETURN_IF_BAD_INDEX(in_collision, (int)setting_exclude_collisions.size());
	setting_exclude_collisions[in_collision] = EntityPath(); // Reset first.
	if (is_inside_stage()) {
		Entity *node = get_entity_or_null(in_node_path);
		if (!node) {
			_make_collisions_dirty();
			return;
		}
		node = node->get_parent();
		if (!node || node != this) {
			_make_collisions_dirty();
			RETURN_AFTER_ERROR_EDITOR_MSG("Collision must be child of current SpringBoneSimulator3D.");
		}
	}
	setting_exclude_collisions[in_collision] = in_node_path;
	_make_collisions_dirty();
}

EntityPath SpringBoneSimulator3D::get_exclude_collision_path(int in_index, int in_collision) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), EntityPath());
	const LocalVector<EntityPath> &setting_exclude_collisions = settings[in_index]->exclude_collisions;
	RETURN_VALUE_IF_BAD_INDEX(in_collision, (int)setting_exclude_collisions.size(), EntityPath());
	return setting_exclude_collisions[in_collision];
}

void SpringBoneSimulator3D::set_exclude_collision_count(int in_index, int in_count) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	if (!are_all_child_collisions_enabled(in_index)) {
		return; // Exclude collision list is disabled.
	}
	LocalVector<EntityPath> &setting_exclude_collisions = settings[in_index]->exclude_collisions;
	setting_exclude_collisions.resize(in_count);
	_make_collisions_dirty();
	notify_property_list_changed();
}

int SpringBoneSimulator3D::get_exclude_collision_count(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), 0);
	const LocalVector<EntityPath> &setting_exclude_collisions = settings[in_index]->exclude_collisions;
	return setting_exclude_collisions.size();
}

void SpringBoneSimulator3D::clear_exclude_collisions(int in_index) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	if (!are_all_child_collisions_enabled(in_index)) {
		return; // Exclude collision list is disabled.
	}
	set_exclude_collision_count(in_index, 0);
}

void SpringBoneSimulator3D::set_collision_path(int in_index, int in_collision, const EntityPath &in_node_path) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	if (are_all_child_collisions_enabled(in_index)) {
		return; // Collision list is disabled.
	}
	LocalVector<EntityPath> &setting_collisions = settings[in_index]->collisions;
	RETURN_IF_BAD_INDEX(in_collision, (int)setting_collisions.size());
	setting_collisions[in_collision] = EntityPath(); // Reset first.
	if (is_inside_stage()) {
		Entity *node = get_entity_or_null(in_node_path);
		if (!node) {
			_make_collisions_dirty();
			return;
		}
		node = node->get_parent();
		if (!node || node != this) {
			_make_collisions_dirty();
			RETURN_AFTER_ERROR_EDITOR_MSG("Collision must be child of current SpringBoneSimulator3D.");
		}
	}
	setting_collisions[in_collision] = in_node_path;
	_make_collisions_dirty();
}

EntityPath SpringBoneSimulator3D::get_collision_path(int in_index, int in_collision) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), EntityPath());
	const LocalVector<EntityPath> &setting_collisions = settings[in_index]->collisions;
	RETURN_VALUE_IF_BAD_INDEX(in_collision, (int)setting_collisions.size(), EntityPath());
	return setting_collisions[in_collision];
}

void SpringBoneSimulator3D::set_collision_count(int in_index, int in_count) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	if (are_all_child_collisions_enabled(in_index)) {
		return; // Collision list is disabled.
	}
	LocalVector<EntityPath> &setting_collisions = settings[in_index]->collisions;
	setting_collisions.resize(in_count);
	_make_collisions_dirty();
	notify_property_list_changed();
}

int SpringBoneSimulator3D::get_collision_count(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), 0);
	const LocalVector<EntityPath> &setting_collisions = settings[in_index]->collisions;
	return setting_collisions.size();
}

void SpringBoneSimulator3D::clear_collisions(int in_index) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	if (are_all_child_collisions_enabled(in_index)) {
		return; // Collision list is disabled.
	}
	set_collision_count(in_index, 0);
}

LocalVector<ObjectID> SpringBoneSimulator3D::get_valid_collision_instance_ids(int in_index) {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), LocalVector<ObjectID>());
	if (collisions_dirty) {
		_find_collisions();
	}
	return LocalVector<ObjectID>(settings[in_index]->cached_collisions);
}

void SpringBoneSimulator3D::set_external_force(const Vector3 &in_force) {
	external_force = in_force;
}

Vector3 SpringBoneSimulator3D::get_external_force() const {
	return external_force;
}

void SpringBoneSimulator3D::set_mutable_bone_axes(bool in_enabled) {
	mutable_bone_axes = in_enabled;
	for (SpringBone3DSetting *setting : settings) {
		setting->simulation_dirty = true;
	}
}

bool SpringBoneSimulator3D::are_bone_axes_mutable() const {
	return mutable_bone_axes;
}

void SpringBoneSimulator3D::register_members() {
	// Setting.
	ClassRegistry::bind_method(D_METHOD("set_root_bone_name", "index", "bone_name"), &SpringBoneSimulator3D::set_root_bone_name);
	ClassRegistry::bind_method(D_METHOD("get_root_bone_name", "index"), &SpringBoneSimulator3D::get_root_bone_name);
	ClassRegistry::bind_method(D_METHOD("set_root_bone", "index", "bone"), &SpringBoneSimulator3D::set_root_bone);
	ClassRegistry::bind_method(D_METHOD("get_root_bone", "index"), &SpringBoneSimulator3D::get_root_bone);

	ClassRegistry::bind_method(D_METHOD("set_end_bone_name", "index", "bone_name"), &SpringBoneSimulator3D::set_end_bone_name);
	ClassRegistry::bind_method(D_METHOD("get_end_bone_name", "index"), &SpringBoneSimulator3D::get_end_bone_name);
	ClassRegistry::bind_method(D_METHOD("set_end_bone", "index", "bone"), &SpringBoneSimulator3D::set_end_bone);
	ClassRegistry::bind_method(D_METHOD("get_end_bone", "index"), &SpringBoneSimulator3D::get_end_bone);

	ClassRegistry::bind_method(D_METHOD("set_extend_end_bone", "index", "enabled"), &SpringBoneSimulator3D::set_extend_end_bone);
	ClassRegistry::bind_method(D_METHOD("is_end_bone_extended", "index"), &SpringBoneSimulator3D::is_end_bone_extended);
	ClassRegistry::bind_method(D_METHOD("set_end_bone_direction", "index", "bone_direction"), &SpringBoneSimulator3D::set_end_bone_direction);
	ClassRegistry::bind_method(D_METHOD("get_end_bone_direction", "index"), &SpringBoneSimulator3D::get_end_bone_direction);
	ClassRegistry::bind_method(D_METHOD("set_end_bone_length", "index", "length"), &SpringBoneSimulator3D::set_end_bone_length);
	ClassRegistry::bind_method(D_METHOD("get_end_bone_length", "index"), &SpringBoneSimulator3D::get_end_bone_length);

	ClassRegistry::bind_method(D_METHOD("set_center_from", "index", "center_from"), &SpringBoneSimulator3D::set_center_from);
	ClassRegistry::bind_method(D_METHOD("get_center_from", "index"), &SpringBoneSimulator3D::get_center_from);
	ClassRegistry::bind_method(D_METHOD("set_center_node", "index", "node_path"), &SpringBoneSimulator3D::set_center_node);
	ClassRegistry::bind_method(D_METHOD("get_center_node", "index"), &SpringBoneSimulator3D::get_center_node);
	ClassRegistry::bind_method(D_METHOD("set_center_bone_name", "index", "bone_name"), &SpringBoneSimulator3D::set_center_bone_name);
	ClassRegistry::bind_method(D_METHOD("get_center_bone_name", "index"), &SpringBoneSimulator3D::get_center_bone_name);
	ClassRegistry::bind_method(D_METHOD("set_center_bone", "index", "bone"), &SpringBoneSimulator3D::set_center_bone);
	ClassRegistry::bind_method(D_METHOD("get_center_bone", "index"), &SpringBoneSimulator3D::get_center_bone);

	ClassRegistry::bind_method(D_METHOD("set_radius", "index", "radius"), &SpringBoneSimulator3D::set_radius);
	ClassRegistry::bind_method(D_METHOD("get_radius", "index"), &SpringBoneSimulator3D::get_radius);
	ClassRegistry::bind_method(D_METHOD("set_rotation_axis", "index", "axis"), &SpringBoneSimulator3D::set_rotation_axis);
	ClassRegistry::bind_method(D_METHOD("get_rotation_axis", "index"), &SpringBoneSimulator3D::get_rotation_axis);
	ClassRegistry::bind_method(D_METHOD("set_rotation_axis_vector", "index", "vector"), &SpringBoneSimulator3D::set_rotation_axis_vector);
	ClassRegistry::bind_method(D_METHOD("get_rotation_axis_vector", "index"), &SpringBoneSimulator3D::get_rotation_axis_vector);
	ClassRegistry::bind_method(D_METHOD("set_radius_damping_curve", "index", "curve"), &SpringBoneSimulator3D::set_radius_damping_curve);
	ClassRegistry::bind_method(D_METHOD("get_radius_damping_curve", "index"), &SpringBoneSimulator3D::get_radius_damping_curve);
	ClassRegistry::bind_method(D_METHOD("set_stiffness", "index", "stiffness"), &SpringBoneSimulator3D::set_stiffness);
	ClassRegistry::bind_method(D_METHOD("get_stiffness", "index"), &SpringBoneSimulator3D::get_stiffness);
	ClassRegistry::bind_method(D_METHOD("set_stiffness_damping_curve", "index", "curve"), &SpringBoneSimulator3D::set_stiffness_damping_curve);
	ClassRegistry::bind_method(D_METHOD("get_stiffness_damping_curve", "index"), &SpringBoneSimulator3D::get_stiffness_damping_curve);
	ClassRegistry::bind_method(D_METHOD("set_drag", "index", "drag"), &SpringBoneSimulator3D::set_drag);
	ClassRegistry::bind_method(D_METHOD("get_drag", "index"), &SpringBoneSimulator3D::get_drag);
	ClassRegistry::bind_method(D_METHOD("set_drag_damping_curve", "index", "curve"), &SpringBoneSimulator3D::set_drag_damping_curve);
	ClassRegistry::bind_method(D_METHOD("get_drag_damping_curve", "index"), &SpringBoneSimulator3D::get_drag_damping_curve);
	ClassRegistry::bind_method(D_METHOD("set_gravity", "index", "gravity"), &SpringBoneSimulator3D::set_gravity);
	ClassRegistry::bind_method(D_METHOD("get_gravity", "index"), &SpringBoneSimulator3D::get_gravity);
	ClassRegistry::bind_method(D_METHOD("set_gravity_damping_curve", "index", "curve"), &SpringBoneSimulator3D::set_gravity_damping_curve);
	ClassRegistry::bind_method(D_METHOD("get_gravity_damping_curve", "index"), &SpringBoneSimulator3D::get_gravity_damping_curve);
	ClassRegistry::bind_method(D_METHOD("set_gravity_direction", "index", "gravity_direction"), &SpringBoneSimulator3D::set_gravity_direction);
	ClassRegistry::bind_method(D_METHOD("get_gravity_direction", "index"), &SpringBoneSimulator3D::get_gravity_direction);

	ClassRegistry::bind_method(D_METHOD("set_setting_count", "count"), &SpringBoneSimulator3D::set_setting_count);
	ClassRegistry::bind_method(D_METHOD("get_setting_count"), &SpringBoneSimulator3D::get_setting_count);
	ClassRegistry::bind_method(D_METHOD("clear_settings"), &SpringBoneSimulator3D::clear_settings);

	// Individual joints.
	ClassRegistry::bind_method(D_METHOD("set_individual_config", "index", "enabled"), &SpringBoneSimulator3D::set_individual_config);
	ClassRegistry::bind_method(D_METHOD("is_config_individual", "index"), &SpringBoneSimulator3D::is_config_individual);

	ClassRegistry::bind_method(D_METHOD("get_joint_bone_name", "index", "joint"), &SpringBoneSimulator3D::get_joint_bone_name);
	ClassRegistry::bind_method(D_METHOD("get_joint_bone", "index", "joint"), &SpringBoneSimulator3D::get_joint_bone);
	ClassRegistry::bind_method(D_METHOD("set_joint_rotation_axis", "index", "joint", "axis"), &SpringBoneSimulator3D::set_joint_rotation_axis);
	ClassRegistry::bind_method(D_METHOD("get_joint_rotation_axis", "index", "joint"), &SpringBoneSimulator3D::get_joint_rotation_axis);
	ClassRegistry::bind_method(D_METHOD("set_joint_rotation_axis_vector", "index", "joint", "vector"), &SpringBoneSimulator3D::set_joint_rotation_axis_vector);
	ClassRegistry::bind_method(D_METHOD("get_joint_rotation_axis_vector", "index", "joint"), &SpringBoneSimulator3D::get_joint_rotation_axis_vector);
	ClassRegistry::bind_method(D_METHOD("set_joint_radius", "index", "joint", "radius"), &SpringBoneSimulator3D::set_joint_radius);
	ClassRegistry::bind_method(D_METHOD("get_joint_radius", "index", "joint"), &SpringBoneSimulator3D::get_joint_radius);
	ClassRegistry::bind_method(D_METHOD("set_joint_stiffness", "index", "joint", "stiffness"), &SpringBoneSimulator3D::set_joint_stiffness);
	ClassRegistry::bind_method(D_METHOD("get_joint_stiffness", "index", "joint"), &SpringBoneSimulator3D::get_joint_stiffness);
	ClassRegistry::bind_method(D_METHOD("set_joint_drag", "index", "joint", "drag"), &SpringBoneSimulator3D::set_joint_drag);
	ClassRegistry::bind_method(D_METHOD("get_joint_drag", "index", "joint"), &SpringBoneSimulator3D::get_joint_drag);
	ClassRegistry::bind_method(D_METHOD("set_joint_gravity", "index", "joint", "gravity"), &SpringBoneSimulator3D::set_joint_gravity);
	ClassRegistry::bind_method(D_METHOD("get_joint_gravity", "index", "joint"), &SpringBoneSimulator3D::get_joint_gravity);
	ClassRegistry::bind_method(D_METHOD("set_joint_gravity_direction", "index", "joint", "gravity_direction"), &SpringBoneSimulator3D::set_joint_gravity_direction);
	ClassRegistry::bind_method(D_METHOD("get_joint_gravity_direction", "index", "joint"), &SpringBoneSimulator3D::get_joint_gravity_direction);

	ClassRegistry::bind_method(D_METHOD("get_joint_count", "index"), &SpringBoneSimulator3D::get_joint_count);

	// Individual collisions.
	ClassRegistry::bind_method(D_METHOD("set_enable_all_child_collisions", "index", "enabled"), &SpringBoneSimulator3D::set_enable_all_child_collisions);
	ClassRegistry::bind_method(D_METHOD("are_all_child_collisions_enabled", "index"), &SpringBoneSimulator3D::are_all_child_collisions_enabled);

	ClassRegistry::bind_method(D_METHOD("set_exclude_collision_path", "index", "collision", "node_path"), &SpringBoneSimulator3D::set_exclude_collision_path);
	ClassRegistry::bind_method(D_METHOD("get_exclude_collision_path", "index", "collision"), &SpringBoneSimulator3D::get_exclude_collision_path);

	ClassRegistry::bind_method(D_METHOD("set_exclude_collision_count", "index", "count"), &SpringBoneSimulator3D::set_exclude_collision_count);
	ClassRegistry::bind_method(D_METHOD("get_exclude_collision_count", "index"), &SpringBoneSimulator3D::get_exclude_collision_count);
	ClassRegistry::bind_method(D_METHOD("clear_exclude_collisions", "index"), &SpringBoneSimulator3D::clear_exclude_collisions);

	ClassRegistry::bind_method(D_METHOD("set_collision_path", "index", "collision", "node_path"), &SpringBoneSimulator3D::set_collision_path);
	ClassRegistry::bind_method(D_METHOD("get_collision_path", "index", "collision"), &SpringBoneSimulator3D::get_collision_path);

	ClassRegistry::bind_method(D_METHOD("set_collision_count", "index", "count"), &SpringBoneSimulator3D::set_collision_count);
	ClassRegistry::bind_method(D_METHOD("get_collision_count", "index"), &SpringBoneSimulator3D::get_collision_count);
	ClassRegistry::bind_method(D_METHOD("clear_collisions", "index"), &SpringBoneSimulator3D::clear_collisions);

	ClassRegistry::bind_method(D_METHOD("set_external_force", "force"), &SpringBoneSimulator3D::set_external_force);
	ClassRegistry::bind_method(D_METHOD("get_external_force"), &SpringBoneSimulator3D::get_external_force);

	ClassRegistry::bind_method(D_METHOD("set_mutable_bone_axes", "enabled"), &SpringBoneSimulator3D::set_mutable_bone_axes);
	ClassRegistry::bind_method(D_METHOD("are_bone_axes_mutable"), &SpringBoneSimulator3D::are_bone_axes_mutable);

	// To process manually.
	ClassRegistry::bind_method(D_METHOD("reset"), &SpringBoneSimulator3D::reset);

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "external_force", PROPERTY_HINT_RANGE, "-99999,99999,or_greater,or_less,hide_control,suffix:m/s"), "set_external_force", "get_external_force");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "mutable_bone_axes"), "set_mutable_bone_axes", "are_bone_axes_mutable");
	ADD_ARRAY_COUNT("Settings", "setting_count", "set_setting_count", "get_setting_count", "settings/");

	BIND_ENUM_VALUE(CENTER_FROM_WORLD_ORIGIN);
	BIND_ENUM_VALUE(CENTER_FROM_NODE);
	BIND_ENUM_VALUE(CENTER_FROM_BONE);
}

void SpringBoneSimulator3D::_skeleton_changed(Skeleton3D *in_old, Skeleton3D *in_new) {
	if (in_old && in_old->is_connected(CACHED_NAME("rest_updated"), member_callable(this, &SpringBoneSimulator3D::_make_all_joints_dirty))) {
		in_old->disconnect(CACHED_NAME("rest_updated"), member_callable(this, &SpringBoneSimulator3D::_make_all_joints_dirty));
	}
	if (in_new && !in_new->is_connected(CACHED_NAME("rest_updated"), member_callable(this, &SpringBoneSimulator3D::_make_all_joints_dirty))) {
		in_new->connect(CACHED_NAME("rest_updated"), member_callable(this, &SpringBoneSimulator3D::_make_all_joints_dirty));
	}
	_make_all_joints_dirty();
}

void SpringBoneSimulator3D::_validate_bone_names() {
	for (uint32_t i = 0; i < settings.size(); i++) {
		// Prior bone name.
		if (!settings[i]->root_bone_name.is_empty()) {
			set_root_bone_name(i, settings[i]->root_bone_name);
		} else if (settings[i]->root_bone != -1) {
			set_root_bone(i, settings[i]->root_bone);
		}
		// Prior bone name.
		if (!settings[i]->end_bone_name.is_empty()) {
			set_end_bone_name(i, settings[i]->end_bone_name);
		} else if (settings[i]->end_bone != -1) {
			set_end_bone(i, settings[i]->end_bone);
		}
	}
}

void SpringBoneSimulator3D::_make_joints_dirty(int in_index, bool in_reset) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	settings[in_index]->joints_dirty = true;
	if (joints_dirty) {
		return;
	}
	joints_dirty = true;
	member_callable(this, &SpringBoneSimulator3D::_update_joints).call_deferred(in_reset);
}

void SpringBoneSimulator3D::_make_all_joints_dirty() {
	for (uint32_t i = 0; i < settings.size(); i++) {
		_update_joint_array(i);
	}
}

void SpringBoneSimulator3D::add_child_notify(Entity *in_child) {
	if (Object::cast_to<SpringBoneCollision3D>(in_child)) {
		_make_collisions_dirty();
	}
}

void SpringBoneSimulator3D::move_child_notify(Entity *in_child) {
	if (Object::cast_to<SpringBoneCollision3D>(in_child)) {
		_make_collisions_dirty();
	}
}

void SpringBoneSimulator3D::remove_child_notify(Entity *in_child) {
	if (Object::cast_to<SpringBoneCollision3D>(in_child)) {
		_make_collisions_dirty();
	}
}

void SpringBoneSimulator3D::_validate_rotation_axes(Skeleton3D *in_skeleton) const {
	for (uint32_t i = 0; i < settings.size(); i++) {
		for (uint32_t j = 0; j < settings[i]->joints.size(); j++) {
			_validate_rotation_axis(in_skeleton, i, j);
		}
	}
}

void SpringBoneSimulator3D::_validate_rotation_axis(Skeleton3D *in_skeleton, int in_index, int in_joint) const {
	RotationAxis axis = settings[in_index]->joints[in_joint]->rotation_axis;
	if (axis == ROTATION_AXIS_ALL) {
		return;
	}
	Vector3 rot = get_joint_rotation_axis_vector(in_index, in_joint).normalized();
	Vector3 fwd;
	if (in_joint < (int)settings[in_index]->joints.size() - 1) {
		fwd = in_skeleton->get_bone_rest(settings[in_index]->joints[in_joint + 1]->bone).origin;
	} else if (settings[in_index]->extend_end_bone) {
		fwd = get_end_bone_axis(settings[in_index]->end_bone, settings[in_index]->end_bone_direction);
		if (fwd.is_zero_approx()) {
			return;
		}
	}
	fwd.normalize();
	if (Math::is_equal_approx(Math::abs(rot.dot(fwd)), 1)) {
		PRINT_EDITOR_WARNING("Setting: " + itos(in_index) + " Joint: " + itos(in_joint) + ": Rotation axis and forward vector are colinear. This is not advised as it may cause unwanted rotation.");
	}
}

void SpringBoneSimulator3D::_find_collisions() {
	if (!collisions_dirty) {
		return;
	}
	collisions.clear();
	for (int i = 0; i < get_child_count(); i++) {
		SpringBoneCollision3D *c = Object::cast_to<SpringBoneCollision3D>(get_child(i));
		if (c) {
			collisions.push_back(c->get_instance_id());
		}
	}

	bool setting_updated = false;

	for (uint32_t i = 0; i < settings.size(); i++) {
		LocalVector<ObjectID> &cache = settings[i]->cached_collisions;
		cache.clear();
		if (!settings[i]->enable_all_child_collisions) {
			// Allow list.
			LocalVector<EntityPath> &setting_collisions = settings[i]->collisions;
			for (uint32_t j = 0; j < setting_collisions.size(); j++) {
				Entity *n = get_entity_or_null(setting_collisions[j]);
				if (!n) {
					continue;
				}
				ObjectID id = n->get_instance_id();
				if (!collisions.has(id)) {
					setting_collisions[j] = EntityPath(); // Clear path if not found.
				} else {
					cache.push_back(id);
				}
			}
		} else {
			// Deny list.
			LocalVector<uint32_t> masks;
			LocalVector<EntityPath> &setting_exclude_collisions = settings[i]->exclude_collisions;
			for (uint32_t j = 0; j < setting_exclude_collisions.size(); j++) {
				Entity *n = get_entity_or_null(setting_exclude_collisions[j]);
				if (!n) {
					continue;
				}
				ObjectID id = n->get_instance_id();
				int find = collisions.find(id);
				if (find < 0) {
					setting_exclude_collisions[j] = EntityPath(); // Clear path if not found.
				} else {
					masks.push_back((uint32_t)find);
				}
			}
			uint32_t mask_index = 0;
			for (uint32_t j = 0; j < collisions.size(); j++) {
				if (mask_index < masks.size() && j == masks[mask_index]) {
					mask_index++;
					continue;
				}
				cache.push_back(collisions[j]);
			}
		}
	}

	collisions_dirty = false;

	if (setting_updated) {
		notify_property_list_changed();
	}
}

void SpringBoneSimulator3D::_process_collisions() {
	for (const ObjectID &oid : collisions) {
		Object *t_obj = ObjectRegistry::get_instance(oid);
		if (!t_obj) {
			continue;
		}
		SpringBoneCollision3D *col = Object::cast_to<SpringBoneCollision3D>(t_obj);
		if (!col) {
			continue;
		}
		col->sync_pose();
	}
}

void SpringBoneSimulator3D::_make_collisions_dirty() {
	collisions_dirty = true;
}

void SpringBoneSimulator3D::_update_joint_array(int in_index) {
	_make_joints_dirty(in_index, true);

	Skeleton3D *sk = get_skeleton();
	int current_bone = settings[in_index]->end_bone;
	int root_bone = settings[in_index]->root_bone;
	if (!sk || current_bone < 0 || root_bone < 0) {
		set_joint_count(in_index, 0);
		return;
	}

	// Validation.
	bool valid = false;
	while (current_bone >= 0) {
		if (current_bone == root_bone) {
			valid = true;
			break;
		}
		current_bone = sk->get_bone_parent(current_bone);
	}

	if (!valid) {
		set_joint_count(in_index, 0);
		RETURN_AFTER_ERROR_EDITOR_MSG("End bone must be the same as or a child of the root bone.");
	}

	LocalVector<int> new_joints;
	current_bone = settings[in_index]->end_bone;
	while (current_bone != root_bone) {
		new_joints.push_back(current_bone);
		current_bone = sk->get_bone_parent(current_bone);
	}
	new_joints.push_back(current_bone);
	new_joints.reverse();

	set_joint_count(in_index, new_joints.size());
	for (uint32_t i = 0; i < new_joints.size(); i++) {
		_set_joint_bone(in_index, i, new_joints[i]);
	}
}

void SpringBoneSimulator3D::_update_joints(bool in_reset) {
	if (!joints_dirty) {
		return;
	}
	for (uint32_t i = 0; i < settings.size(); i++) {
		if (!settings[i]->joints_dirty) {
			continue;
		}
		if (settings[i]->individual_config) {
			settings[i]->simulation_dirty = in_reset;
			settings[i]->joints_dirty = false;
			continue; // Abort.
		}
		LocalVector<SpringBone3DJointSetting *> &joints = settings[i]->joints;
		float unit = joints.size() > 0 ? (1.0 / float(joints.size() - 1)) : 0.0;
		for (uint32_t j = 0; j < joints.size(); j++) {
			float offset = j * unit;

			if (settings[i]->radius_damping_curve.is_valid()) {
				joints[j]->radius = settings[i]->radius * settings[i]->radius_damping_curve->sample_baked(offset);
			} else {
				joints[j]->radius = settings[i]->radius;
			}

			if (settings[i]->stiffness_damping_curve.is_valid()) {
				joints[j]->stiffness = settings[i]->stiffness * settings[i]->stiffness_damping_curve->sample_baked(offset);
			} else {
				joints[j]->stiffness = settings[i]->stiffness;
			}

			if (settings[i]->drag_damping_curve.is_valid()) {
				joints[j]->drag = settings[i]->drag * settings[i]->drag_damping_curve->sample_baked(offset);
			} else {
				joints[j]->drag = settings[i]->drag;
			}

			if (settings[i]->gravity_damping_curve.is_valid()) {
				joints[j]->gravity = settings[i]->gravity * settings[i]->gravity_damping_curve->sample_baked(offset);
			} else {
				joints[j]->gravity = settings[i]->gravity;
			}

			joints[j]->gravity_direction = settings[i]->gravity_direction;
			joints[j]->rotation_axis = settings[i]->rotation_axis;
			joints[j]->rotation_axis_vector = settings[i]->rotation_axis_vector;
		}
		settings[i]->simulation_dirty = in_reset;
		settings[i]->joints_dirty = false;
	}
	joints_dirty = false;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		_validate_rotation_axes(sk);
	}
#ifdef TOOLS_ENABLED
	_make_gizmo_dirty();
#endif // TOOLS_ENABLED
}

void SpringBoneSimulator3D::_update_bone_axis(Skeleton3D *in_skeleton, SpringBone3DSetting *in_setting) {
#ifdef TOOLS_ENABLED
	bool changed = false;
#endif // TOOLS_ENABLED
	const LocalVector<SpringBone3DJointSetting *> &joints = in_setting->joints;
	int len = (int)joints.size() - 1;
	for (int j = 0; j < len; j++) {
		if (!joints[j]->verlet) {
			continue;
		}
		Vector3 axis = in_skeleton->get_bone_pose(joints[j + 1]->bone).origin;
		if (axis.is_zero_approx()) {
			continue;
		}
		// Less computing.
#ifdef TOOLS_ENABLED
		if (!changed) {
			Vector3 old_v = joints[j]->verlet->forward_vector;
			joints[j]->verlet->forward_vector = snap_vector_to_plane(joints[j]->get_rotation_axis_vector(), axis.normalized());
			changed = changed || !old_v.is_equal_approx(joints[j]->verlet->forward_vector);
			float old_l = joints[j]->verlet->length;
			joints[j]->verlet->length = axis.length();
			changed = changed || !Math::is_equal_approx(old_l, joints[j]->verlet->length);
		} else {
			joints[j]->verlet->forward_vector = snap_vector_to_plane(joints[j]->get_rotation_axis_vector(), axis.normalized());
			joints[j]->verlet->length = axis.length();
		}
#else
		joints[j]->verlet->forward_vector = snap_vector_to_plane(joints[j]->get_rotation_axis_vector(), axis.normalized());
		joints[j]->verlet->length = axis.length();
#endif // TOOLS_ENABLED
	}
	if (in_setting->extend_end_bone && len >= 0) {
		if (joints[len]->verlet) {
			Vector3 axis = get_end_bone_axis(in_setting->end_bone, in_setting->end_bone_direction);
			if (!axis.is_zero_approx()) {
				joints[len]->verlet->forward_vector = snap_vector_to_plane(joints[len]->get_rotation_axis_vector(), axis.normalized());
				joints[len]->verlet->length = in_setting->end_bone_length;
			}
		}
	}
#ifdef TOOLS_ENABLED
	if (changed) {
		_make_gizmo_dirty();
	}
#endif // TOOLS_ENABLED
}

#ifdef TOOLS_ENABLED
Vector3 SpringBoneSimulator3D::get_bone_vector(int in_index, int in_joint) const {
	Skeleton3D *skeleton = get_skeleton();
	if (!skeleton) {
		return Vector3();
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), Vector3());
	SpringBone3DSetting *setting = settings[in_index];
	if (!setting) {
		return Vector3();
	}
	const LocalVector<SpringBone3DJointSetting *> &joints = setting->joints;
	RETURN_VALUE_IF_BAD_INDEX(in_joint, (int)joints.size(), Vector3());
	if (!joints[in_joint]->verlet) {
		if (in_joint == (int)joints.size() - 1) {
			return get_end_bone_axis(setting->end_bone, setting->end_bone_direction) * setting->end_bone_length;
		}
		return mutable_bone_axes ? skeleton->get_bone_pose(joints[in_joint + 1]->bone).origin : skeleton->get_bone_rest(joints[in_joint + 1]->bone).origin;
	}
	return joints[in_joint]->verlet->forward_vector * joints[in_joint]->verlet->length;
}

void SpringBoneSimulator3D::_make_gizmo_dirty() {
	if (gizmo_dirty) {
		return;
	}
	gizmo_dirty = true;
	member_callable(this, &SpringBoneSimulator3D::_redraw_gizmo).call_deferred();
}

void SpringBoneSimulator3D::_redraw_gizmo() {
	update_gizmos();
	gizmo_dirty = false;
}
#endif

void SpringBoneSimulator3D::_set_active(bool in_active) {
	if (in_active) {
		reset();
	}
}

void SpringBoneSimulator3D::_process_modification(double in_delta_arg) {
	Skeleton3D *skeleton = get_skeleton();
	if (!skeleton) {
		return;
	}
	_find_collisions();
	_process_collisions();

#ifdef TOOLS_ENABLED
	if (saving) {
		return; // Collision position has been reset but we don't want to process simulating on saving. Abort.
	}
#endif // TOOLS_ENABLED

	for (uint32_t i = 0; i < settings.size(); i++) {
		_init_joints(skeleton, settings[i]);
		_process_joints(in_delta_arg, skeleton, settings[i]->joints, get_valid_collision_instance_ids(i), settings[i]->cached_center, settings[i]->cached_inverted_center, settings[i]->cached_inverted_center.basis.get_rotation_quaternion());
	}
}

void SpringBoneSimulator3D::reset() {
	if (!is_inside_stage()) {
		return;
	}
	Skeleton3D *skeleton = get_skeleton();
	if (!skeleton) {
		return;
	}
	_find_collisions();
	_process_collisions();
	for (uint32_t i = 0; i < settings.size(); i++) {
		_make_joints_dirty(i, true);
		_init_joints(skeleton, settings[i]);
	}
}

void SpringBoneSimulator3D::_init_joints(Skeleton3D *in_skeleton, SpringBone3DSetting *setting) {
	if (setting->center_from == CENTER_FROM_WORLD_ORIGIN) {
		setting->cached_center = in_skeleton->get_global_transform_interpolated();
	} else if (setting->center_from == CENTER_FROM_NODE) {
		if (setting->center_node == EntityPath()) {
			setting->cached_center = Transform3D();
		} else {
			Entity3D *nd = Object::cast_to<Entity3D>(get_entity_or_null(setting->center_node));
			if (!nd) {
				setting->cached_center = Transform3D();
			} else {
				setting->cached_center = nd->get_global_transform_interpolated().affine_inverse() * in_skeleton->get_global_transform_interpolated();
			}
		}
	} else {
		if (setting->center_bone >= 0) {
			setting->cached_center = in_skeleton->get_bone_global_pose(setting->center_bone);
		} else {
			setting->cached_center = Transform3D();
		}
	}
	setting->cached_inverted_center = setting->cached_center.affine_inverse();

	if (!setting->simulation_dirty) {
		if (mutable_bone_axes) {
			_update_bone_axis(in_skeleton, setting);
		}
		return;
	}
	for (uint32_t i = 0; i < setting->joints.size(); i++) {
		if (setting->joints[i]->verlet) {
			heap_delete(setting->joints[i]->verlet);
			setting->joints[i]->verlet = nullptr;
		}
		if (i < setting->joints.size() - 1) {
			Vector3 axis = in_skeleton->get_bone_rest(setting->joints[i + 1]->bone).origin;
			if (axis.is_zero_approx()) {
				continue;
			}
			setting->joints[i]->verlet = heap_new(SpringBone3DVerletInfo);
			setting->joints[i]->verlet->current_tail = setting->cached_center.xform(in_skeleton->get_bone_global_pose(setting->joints[i]->bone).xform(axis));
			setting->joints[i]->verlet->prev_tail = setting->joints[i]->verlet->current_tail;
			setting->joints[i]->verlet->forward_vector = snap_vector_to_plane(setting->joints[i]->get_rotation_axis_vector(), axis.normalized());
			setting->joints[i]->verlet->length = axis.length();
			setting->joints[i]->verlet->current_rot = Quaternion(0, 0, 0, 1);
		} else if (setting->extend_end_bone && setting->end_bone_length > 0) {
			Vector3 axis = get_end_bone_axis(setting->end_bone, setting->end_bone_direction);
			if (axis.is_zero_approx()) {
				continue;
			}
			setting->joints[i]->verlet = heap_new(SpringBone3DVerletInfo);
			setting->joints[i]->verlet->forward_vector = snap_vector_to_plane(setting->joints[i]->get_rotation_axis_vector(), axis.normalized());
			setting->joints[i]->verlet->length = setting->end_bone_length;
			setting->joints[i]->verlet->current_tail = setting->cached_center.xform(in_skeleton->get_bone_global_pose(setting->joints[i]->bone).xform(axis * setting->end_bone_length));
			setting->joints[i]->verlet->prev_tail = setting->joints[i]->verlet->current_tail;
			setting->joints[i]->verlet->current_rot = Quaternion(0, 0, 0, 1);
		}
	}
	if (mutable_bone_axes) {
		_update_bone_axis(in_skeleton, setting);
#ifdef TOOLS_ENABLED
	} else {
		_make_gizmo_dirty();
#endif // TOOLS_ENABLED
	}
	setting->simulation_dirty = false;
}

void SpringBoneSimulator3D::_process_joints(double in_delta_arg, Skeleton3D *in_skeleton, LocalVector<SpringBone3DJointSetting *> &in_joints, const LocalVector<ObjectID> &in_collisions, const Transform3D &in_center_transform, const Transform3D &in_inverted_center_transform, const Quaternion &in_inverted_center_rotation) {
	for (uint32_t i = 0; i < in_joints.size(); i++) {
		SpringBone3DVerletInfo *verlet = in_joints[i]->verlet;
		if (!verlet) {
			continue; // Means not extended end bone.
		}
		Transform3D current_global_pose = in_skeleton->get_bone_global_pose(in_joints[i]->bone);
		Transform3D current_world_pose = in_center_transform * current_global_pose;
		Quaternion current_rot = current_global_pose.basis.get_rotation_quaternion();
		Vector3 current_origin = in_center_transform.xform(current_global_pose.origin);
		Vector3 external = in_inverted_center_rotation.xform((external_force + in_joints[i]->gravity_direction * in_joints[i]->gravity) * in_delta_arg);

		// Integration of velocity by verlet.
		Vector3 next_tail = verlet->current_tail +
				(verlet->current_tail - verlet->prev_tail) * (1.0 - in_joints[i]->drag) +
				in_center_transform.basis.get_rotation_quaternion().xform(current_rot.xform(verlet->forward_vector * (in_joints[i]->stiffness * in_delta_arg)) + external);
		// Snap to plane if axis locked.
		if (in_joints[i]->rotation_axis != ROTATION_AXIS_ALL) {
			next_tail = current_world_pose.origin + current_world_pose.basis.get_rotation_quaternion().xform(snap_vector_to_plane(in_joints[i]->get_rotation_axis_vector(), current_world_pose.basis.get_rotation_quaternion().xform_inv(next_tail - current_world_pose.origin)));
		}
		// Limit bone length.
		next_tail = limit_length(current_origin, next_tail, verlet->length);

		// Collision movement.
		for (uint32_t j = 0; j < in_collisions.size(); j++) {
			Object *obj = ObjectRegistry::get_instance(in_collisions[j]);
			if (!obj) {
				continue;
			}
			SpringBoneCollision3D *col = Object::cast_to<SpringBoneCollision3D>(obj);
			if (col) {
				// Collider movement should separate from the effect of the center.
				next_tail = col->collide(in_center_transform, in_joints[i]->radius, verlet->length, next_tail);
				// Snap to plane if axis locked.
				if (in_joints[i]->rotation_axis != ROTATION_AXIS_ALL) {
					next_tail = current_world_pose.origin + current_world_pose.basis.get_rotation_quaternion().xform(snap_vector_to_plane(in_joints[i]->get_rotation_axis_vector(), current_world_pose.basis.get_rotation_quaternion().xform_inv(next_tail - current_world_pose.origin)));
				}
				// Limit bone length.
				next_tail = limit_length(current_origin, next_tail, verlet->length);
			}
		}

		// Store current tails for next process.
		verlet->prev_tail = verlet->current_tail;
		verlet->current_tail = next_tail;

		// Convert position to rotation.
		Vector3 from = current_rot.xform(verlet->forward_vector);
		Vector3 to = in_inverted_center_transform.basis.xform(next_tail - current_origin);
		from.normalize();
		to.normalize();
		Quaternion from_to = get_from_to_rotation(from, to, verlet->current_rot);
		verlet->current_rot = from_to;

		// Apply rotation.
		from_to *= current_rot;
		from_to = get_local_pose_rotation(in_skeleton, in_joints[i]->bone, from_to);
		in_skeleton->set_bone_pose_rotation(in_joints[i]->bone, from_to);
	}
}

SpringBoneSimulator3D::~SpringBoneSimulator3D() {
	clear_settings();
}
