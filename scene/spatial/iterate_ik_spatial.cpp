/**************************************************************************/
/*  iterate_ik_spatial.cpp                                                     */

#include "iterate_ik_spatial.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"

bool IterateIK3D::_set(const StringName &in_path, const Variant &in_value) {
	String path = in_path;

	if (path.begins_with("settings/")) {
		int which = path.get_slicec('/', 1).to_int();
		String what = path.get_slicec('/', 2);
		RETURN_VALUE_IF_BAD_INDEX(which, (int)settings.size(), false);

		if (what == "target_node") {
			set_target_node(which, in_value);
		} else if (what == "joints") {
			int idx = path.get_slicec('/', 3).to_int();
			String prop = path.get_slicec('/', 4);
			if (prop == "rotation_axis") {
				set_joint_rotation_axis(which, idx, static_cast<RotationAxis>((int)in_value));
			} else if (prop == "rotation_axis_vector") {
				set_joint_rotation_axis_vector(which, idx, in_value);
			} else if (prop == "limitation") {
				String opt = path.get_slicec('/', 5);
				if (opt.is_empty()) {
					set_joint_limitation(which, idx, in_value);
				} else if (opt == "right_axis") {
					set_joint_limitation_right_axis(which, idx, in_value);
				} else if (opt == "right_axis_vector") {
					set_joint_limitation_right_axis_vector(which, idx, in_value);
				} else if (opt == "rotation_offset") {
					set_joint_limitation_rotation_offset(which, idx, in_value);
				} else {
					return false;
				}
			} else if (prop == "use_rest_for_limitation") {
				set_joint_use_rest_for_limitation(which, idx, in_value);
			} else {
				return false;
			}
		} else {
			return false;
		}
	}
	return true;
}

bool IterateIK3D::_get(const StringName &in_path, Variant &out_ret) const {
	String path = in_path;

	if (path.begins_with("settings/")) {
		int which = path.get_slicec('/', 1).to_int();
		String what = path.get_slicec('/', 2);
		RETURN_VALUE_IF_BAD_INDEX(which, (int)settings.size(), false);

		if (what == "target_node") {
			out_ret = get_target_node(which);
		} else if (what == "joints") {
			int idx = path.get_slicec('/', 3).to_int();
			String prop = path.get_slicec('/', 4);
			if (prop == "rotation_axis") {
				out_ret = (int)get_joint_rotation_axis(which, idx);
			} else if (prop == "rotation_axis_vector") {
				out_ret = get_joint_rotation_axis_vector(which, idx);
			} else if (prop == "limitation") {
				String opt = path.get_slicec('/', 5);
				if (opt.is_empty()) {
					out_ret = get_joint_limitation(which, idx);
				} else if (opt == "right_axis") {
					out_ret = get_joint_limitation_right_axis(which, idx);
				} else if (opt == "right_axis_vector") {
					out_ret = get_joint_limitation_right_axis_vector(which, idx);
				} else if (opt == "rotation_offset") {
					out_ret = get_joint_limitation_rotation_offset(which, idx);
				} else {
					return false;
				}
			} else if (prop == "use_rest_for_limitation") {
				out_ret = is_joint_using_rest_for_limitation(which, idx);
			} else {
				return false;
			}
		} else {
			return false;
		}
	}
	return true;
}

void IterateIK3D::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	LocalVector<PropertyInfo> props;
	for (uint32_t i = 0; i < settings.size(); i++) {
		String path = "settings/" + itos(i) + "/";
		in_list_arg->push_back(PropertyInfo(Variant::ENTITY_PATH, path + "target_node"));
		for (uint32_t j = 0; j < iterate_settings[i]->joints.size(); j++) {
			String joint_path = path + "joints/" + itos(j) + "/";
			props.push_back(PropertyInfo(Variant::INT, joint_path + "rotation_axis", PROPERTY_HINT_ENUM, SkeletonModifier3D::get_hint_rotation_axis()));
			props.push_back(PropertyInfo(Variant::VECTOR3, joint_path + "rotation_axis_vector"));
			props.push_back(PropertyInfo(Variant::OBJECT, joint_path + "limitation", PROPERTY_HINT_RESOURCE_TYPE, JointLimitation3D::get_static_class_name()));
			props.push_back(PropertyInfo(Variant::INT, joint_path + "limitation/right_axis", PROPERTY_HINT_ENUM, SkeletonModifier3D::get_hint_secondary_direction()));
			props.push_back(PropertyInfo(Variant::VECTOR3, joint_path + "limitation/right_axis_vector"));
			props.push_back(PropertyInfo(Variant::QUATERNION, joint_path + "limitation/rotation_offset"));
			props.push_back(PropertyInfo(Variant::BOOL, joint_path + "use_rest_for_limitation"));
		}
	}

	ChainIK3D::get_property_list(in_list_arg);

	for (PropertyInfo &p : props) {
		_validate_dynamic_prop(p);
		in_list_arg->push_back(p);
	}
}

void IterateIK3D::_validate_dynamic_prop(PropertyInfo &in_property) const {
	PackedStringArray split = in_property.name.split("/");
	if (split.size() > 3 && split[0] == "settings") {
		int which = split[1].to_int();
		int joint = split[3].to_int();
		// Joints option.
		if (split[2] == "joints" && split.size() > 4) {
			if (split[4] == "rotation_axis_vector" && get_joint_rotation_axis(which, joint) != ROTATION_AXIS_CUSTOM) {
				in_property.usage = PROPERTY_USAGE_NONE;
			}
			if (split[4] == "use_rest_for_limitation" && get_joint_limitation(which, joint).is_null() && get_joint_rotation_axis(which, joint) == ROTATION_AXIS_ALL) {
				in_property.usage = PROPERTY_USAGE_NONE;
			}
			if (split[4] == "limitation" && split.size() > 5) {
				if (get_joint_limitation(which, joint).is_null()) {
					in_property.usage = PROPERTY_USAGE_NONE;
				} else if (split[5] == "right_axis_vector" && get_joint_limitation_right_axis(which, joint) != SECONDARY_DIRECTION_CUSTOM) {
					in_property.usage = PROPERTY_USAGE_NONE;
				}
			}
		}
	}
}

PackedStringArray IterateIK3D::get_configuration_warnings() const {
	PackedStringArray warnings = SkeletonModifier3D::get_configuration_warnings();
	for (uint32_t i = 0; i < iterate_settings.size(); i++) {
		if (iterate_settings[i]->target_node.is_empty()) {
			warnings.push_back(RTR("Detecting settings with no target set! IterateIK3D must have a target to work."));
			break;
		}
	}
	return warnings;
}

void IterateIK3D::set_max_iterations(int in_max_iterations) {
	max_iterations = in_max_iterations;
}

int IterateIK3D::get_max_iterations() const {
	return max_iterations;
}

void IterateIK3D::set_min_distance(double in_min_distance) {
	min_distance = in_min_distance;
}

double IterateIK3D::get_min_distance() const {
	return min_distance;
}

void IterateIK3D::set_angular_delta_limit(double in_angular_delta_limit) {
	angular_delta_limit = in_angular_delta_limit;
}

double IterateIK3D::get_angular_delta_limit() const {
	return angular_delta_limit;
}

void IterateIK3D::set_deterministic(bool in_deterministic) {
	deterministic = in_deterministic;
}

bool IterateIK3D::is_deterministic() const {
	return deterministic;
}

// Setting.

void IterateIK3D::set_target_node(int in_index, const EntityPath &in_node_path) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	iterate_settings[in_index]->target_node = in_node_path;
	if (should_check_node_path() && !in_node_path.is_empty() && !Object::cast_to<Entity3D>(get_entity_or_null(in_node_path))) {
		PRINT_EDITOR_WARNING("Setting: " + itos(in_index) + ": Target node '" + String(in_node_path) + "' not found.");
	}
	update_configuration_warnings();
}

EntityPath IterateIK3D::get_target_node(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), EntityPath());
	return iterate_settings[in_index]->target_node;
}

// Individual joints.

void IterateIK3D::set_joint_rotation_axis(int in_index, int in_joint, RotationAxis in_axis) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	const LocalVector<IterateIK3DJointSetting *> &joint_settings = iterate_settings[in_index]->joint_settings;
	RETURN_IF_BAD_INDEX(in_joint, (int)joint_settings.size());
	joint_settings[in_joint]->rotation_axis = in_axis;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		_validate_axis(sk, in_index, in_joint);
	}
	notify_property_list_changed();
	_make_simulation_dirty(in_index); // Snapping to planes is needed in the initialization, so need to restructure.
}

SkeletonModifier3D::RotationAxis IterateIK3D::get_joint_rotation_axis(int in_index, int in_joint) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), ROTATION_AXIS_ALL);
	const LocalVector<IterateIK3DJointSetting *> &joint_settings = iterate_settings[in_index]->joint_settings;
	RETURN_VALUE_IF_BAD_INDEX(in_joint, (int)joint_settings.size(), ROTATION_AXIS_ALL);
	return joint_settings[in_joint]->rotation_axis;
}

void IterateIK3D::set_joint_rotation_axis_vector(int in_index, int in_joint, const Vector3 &in_vector) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	const LocalVector<IterateIK3DJointSetting *> &joint_settings = iterate_settings[in_index]->joint_settings;
	RETURN_IF_BAD_INDEX(in_joint, (int)joint_settings.size());
	joint_settings[in_joint]->rotation_axis_vector = in_vector;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		_validate_axis(sk, in_index, in_joint);
	}
	_make_simulation_dirty(in_index); // Snapping to planes is needed in the initialization, so need to restructure.
}

Vector3 IterateIK3D::get_joint_rotation_axis_vector(int in_index, int in_joint) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), Vector3());
	const LocalVector<IterateIK3DJointSetting *> &joint_settings = iterate_settings[in_index]->joint_settings;
	RETURN_VALUE_IF_BAD_INDEX(in_joint, (int)joint_settings.size(), Vector3());
	return joint_settings[in_joint]->get_rotation_axis_vector();
}

#ifdef TOOLS_ENABLED
Quaternion IterateIK3D::get_joint_limitation_space(int in_index, int in_joint, const Vector3 &in_forward) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), Quaternion());
	const LocalVector<IterateIK3DJointSetting *> &joint_settings = iterate_settings[in_index]->joint_settings;
	RETURN_VALUE_IF_BAD_INDEX(in_joint, (int)joint_settings.size(), Quaternion());
	return joint_settings[in_joint]->get_limitation_space(in_forward);
}
#endif // TOOLS_ENABLED

void IterateIK3D::set_joint_limitation(int in_index, int in_joint, const Ref<JointLimitation3D> &in_limitation) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	const LocalVector<IterateIK3DJointSetting *> &joint_settings = iterate_settings[in_index]->joint_settings;
	RETURN_IF_BAD_INDEX(in_joint, (int)joint_settings.size());
	_unbind_joint_limitation(in_index, in_joint);
	joint_settings[in_joint]->limitation = in_limitation;
	_bind_joint_limitation(in_index, in_joint);
	notify_property_list_changed();
	_update_joint_limitation(in_index, in_joint);
}

Ref<JointLimitation3D> IterateIK3D::get_joint_limitation(int in_index, int in_joint) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), Ref<JointLimitation3D>());
	const LocalVector<IterateIK3DJointSetting *> &joint_settings = iterate_settings[in_index]->joint_settings;
	RETURN_VALUE_IF_BAD_INDEX(in_joint, (int)joint_settings.size(), Ref<JointLimitation3D>());
	return joint_settings[in_joint]->limitation;
}

void IterateIK3D::set_joint_limitation_right_axis(int in_index, int in_joint, SecondaryDirection in_direction) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	const LocalVector<IterateIK3DJointSetting *> &joint_settings = iterate_settings[in_index]->joint_settings;
	RETURN_IF_BAD_INDEX(in_joint, (int)joint_settings.size());
	joint_settings[in_joint]->limitation_right_axis = in_direction;
	notify_property_list_changed();
	_update_joint_limitation(in_index, in_joint);
}

IKModifier3D::SecondaryDirection IterateIK3D::get_joint_limitation_right_axis(int in_index, int in_joint) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), SECONDARY_DIRECTION_NONE);
	const LocalVector<IterateIK3DJointSetting *> &joint_settings = iterate_settings[in_index]->joint_settings;
	RETURN_VALUE_IF_BAD_INDEX(in_joint, (int)joint_settings.size(), SECONDARY_DIRECTION_NONE);
	return joint_settings[in_joint]->limitation_right_axis;
}

void IterateIK3D::set_joint_limitation_right_axis_vector(int in_index, int in_joint, const Vector3 &in_vector) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	const LocalVector<IterateIK3DJointSetting *> &joint_settings = iterate_settings[in_index]->joint_settings;
	RETURN_IF_BAD_INDEX(in_joint, (int)joint_settings.size());
	joint_settings[in_joint]->limitation_right_axis_vector = in_vector;
	_update_joint_limitation(in_index, in_joint);
}

Vector3 IterateIK3D::get_joint_limitation_right_axis_vector(int in_index, int in_joint) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), Vector3());
	const LocalVector<IterateIK3DJointSetting *> &joint_settings = iterate_settings[in_index]->joint_settings;
	RETURN_VALUE_IF_BAD_INDEX(in_joint, (int)joint_settings.size(), Vector3());
	return joint_settings[in_joint]->get_limitation_right_axis_vector();
}

void IterateIK3D::set_joint_limitation_rotation_offset(int in_index, int in_joint, const Quaternion &in_offset_arg) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	const LocalVector<IterateIK3DJointSetting *> &joint_settings = iterate_settings[in_index]->joint_settings;
	RETURN_IF_BAD_INDEX(in_joint, (int)joint_settings.size());
	joint_settings[in_joint]->limitation_rotation_offset = in_offset_arg;
	_update_joint_limitation(in_index, in_joint);
}

Quaternion IterateIK3D::get_joint_limitation_rotation_offset(int in_index, int in_joint) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), Quaternion());
	const LocalVector<IterateIK3DJointSetting *> &joint_settings = iterate_settings[in_index]->joint_settings;
	RETURN_VALUE_IF_BAD_INDEX(in_joint, (int)joint_settings.size(), Quaternion());
	return joint_settings[in_joint]->limitation_rotation_offset;
}

void IterateIK3D::set_joint_use_rest_for_limitation(int in_index, int in_joint, bool in_enabled) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	const LocalVector<IterateIK3DJointSetting *> &joint_settings = iterate_settings[in_index]->joint_settings;
	RETURN_IF_BAD_INDEX(in_joint, (int)joint_settings.size());
	joint_settings[in_joint]->use_rest_for_limitation = in_enabled;
	_update_joint_limitation(in_index, in_joint);
}

bool IterateIK3D::is_joint_using_rest_for_limitation(int in_index, int in_joint) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), false);
	const LocalVector<IterateIK3DJointSetting *> &joint_settings = iterate_settings[in_index]->joint_settings;
	RETURN_VALUE_IF_BAD_INDEX(in_joint, (int)joint_settings.size(), false);
	return joint_settings[in_joint]->use_rest_for_limitation;
}

void IterateIK3D::_set_joint_count(int in_index, int in_count) {
	_unbind_joint_limitations(in_index);
	LocalVector<IterateIK3DJointSetting *> &joint_settings = iterate_settings[in_index]->joint_settings;
	int delta = in_count - joint_settings.size();
	if (delta < 0) {
		for (int i = delta; i < 0; i++) {
			heap_delete(joint_settings[joint_settings.size() + i]);
			joint_settings[joint_settings.size() + i] = nullptr;
		}
	}
	joint_settings.resize(in_count);
	delta++;
	if (delta > 1) {
		for (int i = 1; i < delta; i++) {
			joint_settings[in_count - i] = heap_new(IterateIK3DJointSetting);
		}
	}
}

void IterateIK3D::_validate_axis(Skeleton3D *in_skeleton, int in_index, int in_joint) const {
	RotationAxis axis = iterate_settings[in_index]->joint_settings[in_joint]->rotation_axis;
	if (axis == ROTATION_AXIS_ALL) {
		return;
	}
	Vector3 rot = get_joint_rotation_axis_vector(in_index, in_joint).normalized();
	Vector3 fwd;
	if (in_joint < (int)iterate_settings[in_index]->joints.size() - 1) {
		fwd = in_skeleton->get_bone_rest(iterate_settings[in_index]->joints[in_joint + 1].bone).origin;
	} else if (iterate_settings[in_index]->extend_end_bone) {
		fwd = IKModifier3D::get_bone_axis(in_skeleton, iterate_settings[in_index]->end_bone.bone, iterate_settings[in_index]->end_bone_direction, mutable_bone_axes);
		if (fwd.is_zero_approx()) {
			return;
		}
	}
	fwd.normalize();
	if (Math::is_equal_approx(Math::abs(rot.dot(fwd)), 1)) {
		PRINT_EDITOR_WARNING("Setting: " + itos(in_index) + " Joint: " + itos(in_joint) + ": Rotation axis and forward vector are colinear. This is not advised as it may cause unwanted rotation.");
	}
}

void IterateIK3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_max_iterations", "max_iterations"), &IterateIK3D::set_max_iterations);
	ClassRegistry::bind_method(D_METHOD("get_max_iterations"), &IterateIK3D::get_max_iterations);
	ClassRegistry::bind_method(D_METHOD("set_min_distance", "min_distance"), &IterateIK3D::set_min_distance);
	ClassRegistry::bind_method(D_METHOD("get_min_distance"), &IterateIK3D::get_min_distance);
	ClassRegistry::bind_method(D_METHOD("set_angular_delta_limit", "angular_delta_limit"), &IterateIK3D::set_angular_delta_limit);
	ClassRegistry::bind_method(D_METHOD("get_angular_delta_limit"), &IterateIK3D::get_angular_delta_limit);
	ClassRegistry::bind_method(D_METHOD("set_deterministic", "deterministic"), &IterateIK3D::set_deterministic);
	ClassRegistry::bind_method(D_METHOD("is_deterministic"), &IterateIK3D::is_deterministic);

	// Setting.
	ClassRegistry::bind_method(D_METHOD("set_target_node", "index", "target_node"), &IterateIK3D::set_target_node);
	ClassRegistry::bind_method(D_METHOD("get_target_node", "index"), &IterateIK3D::get_target_node);

	// Individual joints.
	ClassRegistry::bind_method(D_METHOD("set_joint_rotation_axis", "index", "joint", "axis"), &IterateIK3D::set_joint_rotation_axis);
	ClassRegistry::bind_method(D_METHOD("get_joint_rotation_axis", "index", "joint"), &IterateIK3D::get_joint_rotation_axis);
	ClassRegistry::bind_method(D_METHOD("set_joint_rotation_axis_vector", "index", "joint", "axis_vector"), &IterateIK3D::set_joint_rotation_axis_vector);
	ClassRegistry::bind_method(D_METHOD("get_joint_rotation_axis_vector", "index", "joint"), &IterateIK3D::get_joint_rotation_axis_vector);
	ClassRegistry::bind_method(D_METHOD("set_joint_limitation", "index", "joint", "limitation"), &IterateIK3D::set_joint_limitation);
	ClassRegistry::bind_method(D_METHOD("get_joint_limitation", "index", "joint"), &IterateIK3D::get_joint_limitation);
	ClassRegistry::bind_method(D_METHOD("set_joint_limitation_right_axis", "index", "joint", "direction"), &IterateIK3D::set_joint_limitation_right_axis);
	ClassRegistry::bind_method(D_METHOD("get_joint_limitation_right_axis", "index", "joint"), &IterateIK3D::get_joint_limitation_right_axis);
	ClassRegistry::bind_method(D_METHOD("set_joint_limitation_right_axis_vector", "index", "joint", "vector"), &IterateIK3D::set_joint_limitation_right_axis_vector);
	ClassRegistry::bind_method(D_METHOD("get_joint_limitation_right_axis_vector", "index", "joint"), &IterateIK3D::get_joint_limitation_right_axis_vector);
	ClassRegistry::bind_method(D_METHOD("set_joint_limitation_rotation_offset", "index", "joint", "offset"), &IterateIK3D::set_joint_limitation_rotation_offset);
	ClassRegistry::bind_method(D_METHOD("get_joint_limitation_rotation_offset", "index", "joint"), &IterateIK3D::get_joint_limitation_rotation_offset);
	ClassRegistry::bind_method(D_METHOD("set_joint_use_rest_for_limitation", "index", "joint", "enabled"), &IterateIK3D::set_joint_use_rest_for_limitation);
	ClassRegistry::bind_method(D_METHOD("is_joint_using_rest_for_limitation", "index", "joint"), &IterateIK3D::is_joint_using_rest_for_limitation);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_iterations", PROPERTY_HINT_RANGE, "0,100,or_greater"), "set_max_iterations", "get_max_iterations");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "min_distance", PROPERTY_HINT_RANGE, "0,1,0.001,or_greater"), "set_min_distance", "get_min_distance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "angular_delta_limit", PROPERTY_HINT_RANGE, "0,180,0.001,radians_as_degrees"), "set_angular_delta_limit", "get_angular_delta_limit");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "deterministic"), "set_deterministic", "is_deterministic");
	ADD_ARRAY_COUNT("Settings", "setting_count", "set_setting_count", "get_setting_count", "settings/");
}

void IterateIK3D::_clear_joints(int in_index) {
	IterateIK3DSetting *setting = iterate_settings[in_index];
	if (!setting) {
		return;
	}
	_unbind_joint_limitations(in_index);
	for (uint32_t i = 0; i < setting->solver_info_list.size(); i++) {
		if (setting->solver_info_list[i]) {
			heap_delete(setting->solver_info_list[i]);
			setting->solver_info_list[i] = nullptr;
		}
	}
	setting->solver_info_list.clear();
	setting->solver_info_list.resize_initialized(setting->joints.size());
	_bind_joint_limitations(in_index);
}

void IterateIK3D::_init_joints(Skeleton3D *in_skeleton, int in_index) {
	IterateIK3DSetting *setting = iterate_settings[in_index];
	if (!setting) {
		return;
	}
	cached_space = in_skeleton->get_global_transform_interpolated();
	if (setting->simulation_dirty) {
		_clear_joints(in_index);
		setting->init_joints(in_skeleton, mutable_bone_axes);
		setting->simulation_dirty = false;
	} else if (deterministic) {
		setting->init_joints(in_skeleton, mutable_bone_axes);
	}

	if (mutable_bone_axes) {
#ifdef TOOLS_ENABLED
		_update_mutable_info();
#endif // TOOLS_ENABLED
		_update_bone_axis(in_skeleton, in_index);
	}
	setting->simulated = false;
}

void IterateIK3D::_make_simulation_dirty(int in_index) {
	IterateIK3DSetting *setting = iterate_settings[in_index];
	if (!setting) {
		return;
	}
	setting->simulation_dirty = true;
#ifdef TOOLS_ENABLED
	if (!mutable_bone_axes) {
		_make_gizmo_dirty();
	}
#endif // TOOLS_ENABLED
}

void IterateIK3D::_update_bone_axis(Skeleton3D *in_skeleton, int in_index) {
#ifdef TOOLS_ENABLED
	bool changed = false;
#endif // TOOLS_ENABLED
	IterateIK3DSetting *setting = iterate_settings[in_index];
	const LocalVector<BoneJoint> &joints = setting->joints;
	const LocalVector<IKModifier3DSolverInfo *> &solver_info_list = setting->solver_info_list;
	int len = (int)solver_info_list.size() - 1;
	for (int j = 0; j < len; j++) {
		IterateIK3DJointSetting *joint_setting = setting->joint_settings[j];
		if (!joint_setting || !solver_info_list[j]) {
			continue;
		}
		Vector3 axis = in_skeleton->get_bone_pose(joints[j + 1].bone).origin;
		if (axis.is_zero_approx()) {
			continue;
		}
		// Less computing.
#ifdef TOOLS_ENABLED
		if (!changed) {
			Vector3 old_v = solver_info_list[j]->forward_vector;
			solver_info_list[j]->forward_vector = snap_vector_to_plane(joint_setting->get_rotation_axis_vector(), axis.normalized());
			changed = changed || !old_v.is_equal_approx(solver_info_list[j]->forward_vector);
			float old_l = solver_info_list[j]->length;
			solver_info_list[j]->length = axis.length();
			changed = changed || !Math::is_equal_approx(old_l, solver_info_list[j]->length);
		} else {
			solver_info_list[j]->forward_vector = snap_vector_to_plane(joint_setting->get_rotation_axis_vector(), axis.normalized());
			solver_info_list[j]->length = axis.length();
		}
#else
		solver_info_list[j]->forward_vector = snap_vector_to_plane(joint_setting->get_rotation_axis_vector(), axis.normalized());
		solver_info_list[j]->length = axis.length();
#endif // TOOLS_ENABLED
	}
	if (setting->extend_end_bone && len >= 0) {
		IterateIK3DJointSetting *joint_setting = setting->joint_settings[len];
		if (joint_setting && solver_info_list[len]) {
			Vector3 axis = IKModifier3D::get_bone_axis(in_skeleton, setting->end_bone.bone, setting->end_bone_direction, mutable_bone_axes);
			if (!axis.is_zero_approx()) {
				solver_info_list[len]->forward_vector = snap_vector_to_plane(joint_setting->get_rotation_axis_vector(), axis.normalized());
				solver_info_list[len]->length = setting->end_bone_length;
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
void IterateIK3D::_update_limitation_gizmo(Skeleton3D *in_skeleton, int in_index) {
	IterateIK3DSetting *setting = iterate_settings[in_index];
	bool changed = false;
	for (uint32_t j = 0; j < setting->joints.size(); j++) {
		IterateIK3DJointSetting *joint_setting = setting->joint_settings[j];
		IKModifier3DSolverInfo *solver_info = setting->solver_info_list[j];
		if (!joint_setting || joint_setting->limitation.is_null() || !solver_info) {
			continue;
		}
		Quaternion offset;
		if (!joint_setting->use_rest_for_limitation) {
			int bone = setting->joints[j].bone;
			if (bone >= 0 && bone < in_skeleton->get_bone_count()) {
				offset = in_skeleton->get_bone_rest(bone).basis.get_rotation_quaternion().inverse() * solver_info->current_lrest;
			}
		}
		if (!joint_setting->limitation_gizmo_offset.is_equal_approx(offset)) {
			joint_setting->limitation_gizmo_offset = offset;
			changed = true;
		}
	}
	if (changed) {
		_make_gizmo_dirty();
	}
}
#endif // TOOLS_ENABLED

void IterateIK3D::_process_ik(Skeleton3D *in_skeleton, double in_delta_arg) {
	min_distance_squared = min_distance * min_distance;
	for (uint32_t i = 0; i < settings.size(); i++) {
		_init_joints(in_skeleton, i);
		Entity3D *target = Object::cast_to<Entity3D>(get_entity_or_null(iterate_settings[i]->target_node));
		if (!target || iterate_settings[i]->chain.is_empty()) {
			continue; // Abort.
		}
		iterate_settings[i]->cache_current_joint_rotations(in_skeleton); // Iterate over first to detect parent (outside of the chain) bone pose changes.

#ifdef TOOLS_ENABLED
		_update_limitation_gizmo(in_skeleton, i);
#endif // TOOLS_ENABLED

		Vector3 destination = cached_space.affine_inverse().xform(target->get_global_transform_interpolated().origin);
		_process_joints(in_delta_arg, in_skeleton, iterate_settings[i], destination);
	}
}

void IterateIK3D::_process_joints(double in_delta_arg, Skeleton3D *in_skeleton, IterateIK3DSetting *in_setting, const Vector3 &in_destination) {
	double distance_to_target_sq = INFINITY;
	int iteration_count = 0;

	// To prevent oscillation, if it has been processed at least once and target was reached, abort iterating.
	if (in_setting->simulated) {
		distance_to_target_sq = in_setting->chain[in_setting->chain.size() - 1].distance_squared_to(in_destination);
	}

	while (distance_to_target_sq > min_distance_squared && iteration_count < max_iterations) {
		// Solve the IK for this iteration.
		_solve_iteration(in_delta_arg, in_skeleton, in_setting, in_destination);

		// Update virtual bone rest/poses.
		in_setting->cache_current_joint_rotations(in_skeleton, angular_delta_limit);
		distance_to_target_sq = in_setting->chain[in_setting->chain.size() - 1].distance_squared_to(in_destination);
		iteration_count++;
	}

	// Apply the virtual bone rest/poses to the actual bones.
	for (uint32_t i = 0; i < in_setting->solver_info_list.size(); i++) {
		IKModifier3DSolverInfo *solver_info = in_setting->solver_info_list[i];
		if (!solver_info || Math::is_zero_approx(solver_info->length)) {
			continue;
		}
		in_skeleton->set_bone_pose_rotation(in_setting->joints[i].bone, solver_info->current_lpose);
	}

	in_setting->simulated = true;
}

void IterateIK3D::_solve_iteration(double in_delta_arg, Skeleton3D *in_skeleton, IterateIK3DSetting *in_setting, const Vector3 &in_destination) {
	//
}

void IterateIK3D::_update_joint_limitation(int in_index, int in_joint) {
	RETURN_IF_BAD_INDEX(in_index, (int)iterate_settings.size());
	iterate_settings[in_index]->simulated = false;
	const LocalVector<IterateIK3DJointSetting *> &joint_settings = iterate_settings[in_index]->joint_settings;
	RETURN_IF_BAD_INDEX(in_joint, (int)joint_settings.size()); // in_joint is unused directly, but need to identify bound index.
#ifdef TOOLS_ENABLED
	update_gizmos();
#endif // TOOLS_ENABLED
}

void IterateIK3D::_bind_joint_limitation(int in_index, int in_joint) {
	RETURN_IF_BAD_INDEX(in_index, (int)iterate_settings.size());
	const LocalVector<IterateIK3DJointSetting *> &joint_settings = iterate_settings[in_index]->joint_settings;
	RETURN_IF_BAD_INDEX(in_joint, (int)joint_settings.size());
	if (joint_settings[in_joint]->limitation.is_valid()) {
		joint_settings[in_joint]->limitation->connect_changed(member_callable(this, &IterateIK3D::_update_joint_limitation).bind(in_index, in_joint));
	}
}

void IterateIK3D::_unbind_joint_limitation(int in_index, int in_joint) {
	RETURN_IF_BAD_INDEX(in_index, (int)iterate_settings.size());
	const LocalVector<IterateIK3DJointSetting *> &joint_settings = iterate_settings[in_index]->joint_settings;
	RETURN_IF_BAD_INDEX(in_joint, (int)joint_settings.size());
	if (joint_settings[in_joint]->limitation.is_valid()) {
		joint_settings[in_joint]->limitation->disconnect_changed(member_callable(this, &IterateIK3D::_update_joint_limitation).bind(in_index, in_joint));
	}
}

void IterateIK3D::_bind_joint_limitations(int in_index) {
	for (uint32_t i = 0; i < iterate_settings[in_index]->joints.size(); i++) {
		if (iterate_settings[in_index]->joint_settings[i]->limitation.is_valid()) {
			iterate_settings[in_index]->joint_settings[i]->limitation->connect_changed(member_callable(this, &IterateIK3D::_update_joint_limitation).bind(in_index, i));
		}
	}
}

void IterateIK3D::_unbind_joint_limitations(int in_index) {
	for (uint32_t i = 0; i < iterate_settings[in_index]->joint_settings.size(); i++) {
		if (iterate_settings[in_index]->joint_settings[i]->limitation.is_valid()) {
			iterate_settings[in_index]->joint_settings[i]->limitation->disconnect_changed(member_callable(this, &IterateIK3D::_update_joint_limitation).bind(in_index, i));
		}
	}
}

#ifdef TOOLS_ENABLED
Vector3 IterateIK3D::get_bone_vector(int in_index, int in_joint) const {
	Skeleton3D *skeleton = get_skeleton();
	if (!skeleton) {
		return Vector3();
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), Vector3());
	IterateIK3DSetting *setting = iterate_settings[in_index];
	if (!setting) {
		return Vector3();
	}
	const LocalVector<BoneJoint> &joints = setting->joints;
	RETURN_VALUE_IF_BAD_INDEX(in_joint, (int)joints.size(), Vector3());
	const LocalVector<IKModifier3DSolverInfo *> &solver_info_list = setting->solver_info_list;
	if (in_joint >= (int)solver_info_list.size() || !solver_info_list[in_joint]) {
		if (in_joint == (int)joints.size() - 1) {
			return IKModifier3D::get_bone_axis(skeleton, setting->end_bone.bone, setting->end_bone_direction, mutable_bone_axes) * setting->end_bone_length;
		}
		return mutable_bone_axes ? skeleton->get_bone_pose(joints[in_joint + 1].bone).origin : skeleton->get_bone_rest(joints[in_joint + 1].bone).origin;
	}
	return solver_info_list[in_joint]->forward_vector * solver_info_list[in_joint]->length;
}
#endif // TOOLS_ENABLED

IterateIK3D::~IterateIK3D() {
	for (uint32_t i = 0; i < iterate_settings.size(); i++) {
		_unbind_joint_limitations(i);
	}
	clear_settings();
}
