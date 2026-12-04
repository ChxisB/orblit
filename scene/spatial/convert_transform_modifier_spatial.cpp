/**************************************************************************/
/*  convert_transform_modifier_spatial.cpp                                     */

#include "convert_transform_modifier_spatial.h"

#include "core/object/class_registry.h"

constexpr const char *HINT_POSITION = "-10,10,0.01,or_greater,or_less,suffix:m";
constexpr const char *HINT_ROTATION = "-180,180,0.01,radians_as_degrees";
constexpr const char *HINT_SCALE = "0,10,0.01,or_greater";

bool ConvertTransformModifier3D::_set(const StringName &in_path, const Variant &in_value) {
	String path = in_path;

	if (path.begins_with("settings/")) {
		int which = path.get_slicec('/', 1).to_int();
		String where = path.get_slicec('/', 2);
		RETURN_VALUE_IF_BAD_INDEX(which, (int)settings.size(), false);
		String what = path.get_slicec('/', 3);

		if (where == "apply") {
			if (what == "transform_mode") {
				set_apply_transform_mode(which, static_cast<TransformMode>((int)in_value));
			} else if (what == "axis") {
				set_apply_axis(which, static_cast<Vector3::Axis>((int)in_value));
			} else if (what == "range_min") {
				set_apply_range_min(which, in_value);
			} else if (what == "range_max") {
				set_apply_range_max(which, in_value);
			} else {
				return false;
			}
		} else if (where == "reference") {
			if (what == "transform_mode") {
				set_reference_transform_mode(which, static_cast<TransformMode>((int)in_value));
			} else if (what == "axis") {
				set_reference_axis(which, static_cast<Vector3::Axis>((int)in_value));
			} else if (what == "range_min") {
				set_reference_range_min(which, in_value);
			} else if (what == "range_max") {
				set_reference_range_max(which, in_value);
			} else {
				return false;
			}
		} else if (where == "global") {
			set_global(which, in_value);
		} else if (where == "relative") {
			set_relative(which, in_value);
		} else if (where == "additive") {
			set_additive(which, in_value);
		} else {
			return false;
		}
	}
	return true;
}

bool ConvertTransformModifier3D::_get(const StringName &in_path, Variant &out_ret) const {
	String path = in_path;

	if (path.begins_with("settings/")) {
		int which = path.get_slicec('/', 1).to_int();
		String where = path.get_slicec('/', 2);
		RETURN_VALUE_IF_BAD_INDEX(which, (int)settings.size(), false);
		String what = path.get_slicec('/', 3);

		if (where == "apply") {
			if (what == "transform_mode") {
				out_ret = (int)get_apply_transform_mode(which);
			} else if (what == "axis") {
				out_ret = (int)get_apply_axis(which);
			} else if (what == "range_min") {
				out_ret = get_apply_range_min(which);
			} else if (what == "range_max") {
				out_ret = get_apply_range_max(which);
			} else {
				return false;
			}
		} else if (where == "reference") {
			if (what == "transform_mode") {
				out_ret = (int)get_reference_transform_mode(which);
			} else if (what == "axis") {
				out_ret = (int)get_reference_axis(which);
			} else if (what == "range_min") {
				out_ret = get_reference_range_min(which);
			} else if (what == "range_max") {
				out_ret = get_reference_range_max(which);
			} else {
				return false;
			}
		} else if (where == "global") {
			out_ret = is_global(which);
		} else if (where == "relative") {
			out_ret = is_relative(which);
		} else if (where == "additive") {
			out_ret = is_additive(which);
		} else {
			return false;
		}
	}
	return true;
}

void ConvertTransformModifier3D::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	BoneConstraint3D::get_property_list(in_list_arg);

	LocalVector<PropertyInfo> props;

	for (uint32_t i = 0; i < settings.size(); i++) {
		String path = "settings/" + itos(i) + "/";

		String hint_apply_range;
		if (get_apply_transform_mode(i) == TRANSFORM_MODE_POSITION) {
			hint_apply_range = HINT_POSITION;
		} else if (get_apply_transform_mode(i) == TRANSFORM_MODE_ROTATION) {
			hint_apply_range = HINT_ROTATION;
		} else {
			hint_apply_range = HINT_SCALE;
		}
		props.push_back(PropertyInfo(Variant::INT, path + "apply/transform_mode", PROPERTY_HINT_ENUM, "Position,Rotation,Scale"));
		props.push_back(PropertyInfo(Variant::INT, path + "apply/axis", PROPERTY_HINT_ENUM, "X,Y,Z"));
		props.push_back(PropertyInfo(Variant::FLOAT, path + "apply/range_min", PROPERTY_HINT_RANGE, hint_apply_range));
		props.push_back(PropertyInfo(Variant::FLOAT, path + "apply/range_max", PROPERTY_HINT_RANGE, hint_apply_range));

		String hint_reference_range;
		if (get_reference_transform_mode(i) == TRANSFORM_MODE_POSITION) {
			hint_reference_range = HINT_POSITION;
		} else if (get_reference_transform_mode(i) == TRANSFORM_MODE_ROTATION) {
			hint_reference_range = HINT_ROTATION;
		} else {
			hint_reference_range = HINT_SCALE;
		}
		props.push_back(PropertyInfo(Variant::INT, path + "reference/transform_mode", PROPERTY_HINT_ENUM, "Position,Rotation,Scale"));
		props.push_back(PropertyInfo(Variant::INT, path + "reference/axis", PROPERTY_HINT_ENUM, "X,Y,Z"));
		props.push_back(PropertyInfo(Variant::FLOAT, path + "reference/range_min", PROPERTY_HINT_RANGE, hint_reference_range));
		props.push_back(PropertyInfo(Variant::FLOAT, path + "reference/range_max", PROPERTY_HINT_RANGE, hint_reference_range));

		props.push_back(PropertyInfo(Variant::BOOL, path + "global"));
		props.push_back(PropertyInfo(Variant::BOOL, path + "relative"));
		props.push_back(PropertyInfo(Variant::BOOL, path + "additive"));
	}

	for (PropertyInfo &p : props) {
		_validate_dynamic_prop(p);
		in_list_arg->push_back(p);
	}
}

void ConvertTransformModifier3D::_validate_dynamic_prop(PropertyInfo &in_property) const {
	PackedStringArray split = in_property.name.split("/");
	if (split.size() > 2 && split[0] == "settings") {
		int which = split[1].to_int();
		if (get_reference_type(which) != REFERENCE_TYPE_BONE) {
			if (split[2].begins_with("global") || split[2].begins_with("relative")) {
				in_property.usage = PROPERTY_USAGE_NONE;
			}
		}
	}
}

void ConvertTransformModifier3D::_validate_setting(int in_index) {
	settings[in_index] = heap_new(ConvertTransform3DSetting);
}

void ConvertTransformModifier3D::set_apply_transform_mode(int in_index, TransformMode in_transform_mode) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	ConvertTransform3DSetting *setting = static_cast<ConvertTransform3DSetting *>(settings[in_index]);
	setting->apply_transform_mode = in_transform_mode;
	notify_property_list_changed();
}

ConvertTransformModifier3D::TransformMode ConvertTransformModifier3D::get_apply_transform_mode(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), TRANSFORM_MODE_POSITION);
	ConvertTransform3DSetting *setting = static_cast<ConvertTransform3DSetting *>(settings[in_index]);
	return setting->apply_transform_mode;
}

void ConvertTransformModifier3D::set_apply_axis(int in_index, Vector3::Axis in_axis) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	ConvertTransform3DSetting *setting = static_cast<ConvertTransform3DSetting *>(settings[in_index]);
	setting->apply_axis = in_axis;
}

Vector3::Axis ConvertTransformModifier3D::get_apply_axis(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), Vector3::AXIS_X);
	ConvertTransform3DSetting *setting = static_cast<ConvertTransform3DSetting *>(settings[in_index]);
	return setting->apply_axis;
}

void ConvertTransformModifier3D::set_apply_range_min(int in_index, float in_range_min) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	ConvertTransform3DSetting *setting = static_cast<ConvertTransform3DSetting *>(settings[in_index]);
	setting->apply_range_min = in_range_min;
}

float ConvertTransformModifier3D::get_apply_range_min(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), 0);
	ConvertTransform3DSetting *setting = static_cast<ConvertTransform3DSetting *>(settings[in_index]);
	return setting->apply_range_min;
}

void ConvertTransformModifier3D::set_apply_range_max(int in_index, float in_range_max) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	ConvertTransform3DSetting *setting = static_cast<ConvertTransform3DSetting *>(settings[in_index]);
	setting->apply_range_max = in_range_max;
}

float ConvertTransformModifier3D::get_apply_range_max(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), 0);
	ConvertTransform3DSetting *setting = static_cast<ConvertTransform3DSetting *>(settings[in_index]);
	return setting->apply_range_max;
}

void ConvertTransformModifier3D::set_reference_transform_mode(int in_index, TransformMode in_transform_mode) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	ConvertTransform3DSetting *setting = static_cast<ConvertTransform3DSetting *>(settings[in_index]);
	setting->reference_transform_mode = in_transform_mode;
	notify_property_list_changed();
}

ConvertTransformModifier3D::TransformMode ConvertTransformModifier3D::get_reference_transform_mode(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), TRANSFORM_MODE_POSITION);
	ConvertTransform3DSetting *setting = static_cast<ConvertTransform3DSetting *>(settings[in_index]);
	return setting->reference_transform_mode;
}

void ConvertTransformModifier3D::set_reference_axis(int in_index, Vector3::Axis in_axis) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	ConvertTransform3DSetting *setting = static_cast<ConvertTransform3DSetting *>(settings[in_index]);
	setting->reference_axis = in_axis;
}

Vector3::Axis ConvertTransformModifier3D::get_reference_axis(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), Vector3::AXIS_X);
	ConvertTransform3DSetting *setting = static_cast<ConvertTransform3DSetting *>(settings[in_index]);
	return setting->reference_axis;
}

void ConvertTransformModifier3D::set_reference_range_min(int in_index, float in_range_min) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	ConvertTransform3DSetting *setting = static_cast<ConvertTransform3DSetting *>(settings[in_index]);
	setting->reference_range_min = in_range_min;
}

float ConvertTransformModifier3D::get_reference_range_min(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), 0);
	ConvertTransform3DSetting *setting = static_cast<ConvertTransform3DSetting *>(settings[in_index]);
	return setting->reference_range_min;
}

void ConvertTransformModifier3D::set_reference_range_max(int in_index, float in_range_max) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	ConvertTransform3DSetting *setting = static_cast<ConvertTransform3DSetting *>(settings[in_index]);
	setting->reference_range_max = in_range_max;
}

float ConvertTransformModifier3D::get_reference_range_max(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), 0);
	ConvertTransform3DSetting *setting = static_cast<ConvertTransform3DSetting *>(settings[in_index]);
	return setting->reference_range_max;
}

void ConvertTransformModifier3D::set_global(int in_index, bool in_enabled) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	ConvertTransform3DSetting *setting = static_cast<ConvertTransform3DSetting *>(settings[in_index]);
	setting->global = in_enabled;
}

bool ConvertTransformModifier3D::is_global(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), false);
	ConvertTransform3DSetting *setting = static_cast<ConvertTransform3DSetting *>(settings[in_index]);
	return setting->is_global();
}

void ConvertTransformModifier3D::set_relative(int in_index, bool in_enabled) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	ConvertTransform3DSetting *setting = static_cast<ConvertTransform3DSetting *>(settings[in_index]);
	setting->relative = in_enabled;
}

bool ConvertTransformModifier3D::is_relative(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), false);
	ConvertTransform3DSetting *setting = static_cast<ConvertTransform3DSetting *>(settings[in_index]);
	return setting->is_relative();
}

void ConvertTransformModifier3D::set_additive(int in_index, bool in_enabled) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	ConvertTransform3DSetting *setting = static_cast<ConvertTransform3DSetting *>(settings[in_index]);
	setting->additive = in_enabled;
}

bool ConvertTransformModifier3D::is_additive(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), false);
	ConvertTransform3DSetting *setting = static_cast<ConvertTransform3DSetting *>(settings[in_index]);
	return setting->additive;
}

void ConvertTransformModifier3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_apply_transform_mode", "index", "transform_mode"), &ConvertTransformModifier3D::set_apply_transform_mode);
	ClassRegistry::bind_method(D_METHOD("get_apply_transform_mode", "index"), &ConvertTransformModifier3D::get_apply_transform_mode);
	ClassRegistry::bind_method(D_METHOD("set_apply_axis", "index", "axis"), &ConvertTransformModifier3D::set_apply_axis);
	ClassRegistry::bind_method(D_METHOD("get_apply_axis", "index"), &ConvertTransformModifier3D::get_apply_axis);
	ClassRegistry::bind_method(D_METHOD("set_apply_range_min", "index", "range_min"), &ConvertTransformModifier3D::set_apply_range_min);
	ClassRegistry::bind_method(D_METHOD("get_apply_range_min", "index"), &ConvertTransformModifier3D::get_apply_range_min);
	ClassRegistry::bind_method(D_METHOD("set_apply_range_max", "index", "range_max"), &ConvertTransformModifier3D::set_apply_range_max);
	ClassRegistry::bind_method(D_METHOD("get_apply_range_max", "index"), &ConvertTransformModifier3D::get_apply_range_max);

	ClassRegistry::bind_method(D_METHOD("set_reference_transform_mode", "index", "transform_mode"), &ConvertTransformModifier3D::set_reference_transform_mode);
	ClassRegistry::bind_method(D_METHOD("get_reference_transform_mode", "index"), &ConvertTransformModifier3D::get_reference_transform_mode);
	ClassRegistry::bind_method(D_METHOD("set_reference_axis", "index", "axis"), &ConvertTransformModifier3D::set_reference_axis);
	ClassRegistry::bind_method(D_METHOD("get_reference_axis", "index"), &ConvertTransformModifier3D::get_reference_axis);
	ClassRegistry::bind_method(D_METHOD("set_reference_range_min", "index", "range_min"), &ConvertTransformModifier3D::set_reference_range_min);
	ClassRegistry::bind_method(D_METHOD("get_reference_range_min", "index"), &ConvertTransformModifier3D::get_reference_range_min);
	ClassRegistry::bind_method(D_METHOD("set_reference_range_max", "index", "range_max"), &ConvertTransformModifier3D::set_reference_range_max);
	ClassRegistry::bind_method(D_METHOD("get_reference_range_max", "index"), &ConvertTransformModifier3D::get_reference_range_max);

	ClassRegistry::bind_method(D_METHOD("set_global", "index", "enabled"), &ConvertTransformModifier3D::set_global);
	ClassRegistry::bind_method(D_METHOD("is_global", "index"), &ConvertTransformModifier3D::is_global);
	ClassRegistry::bind_method(D_METHOD("set_relative", "index", "enabled"), &ConvertTransformModifier3D::set_relative);
	ClassRegistry::bind_method(D_METHOD("is_relative", "index"), &ConvertTransformModifier3D::is_relative);
	ClassRegistry::bind_method(D_METHOD("set_additive", "index", "enabled"), &ConvertTransformModifier3D::set_additive);
	ClassRegistry::bind_method(D_METHOD("is_additive", "index"), &ConvertTransformModifier3D::is_additive);

	ADD_ARRAY_COUNT("Settings", "setting_count", "set_setting_count", "get_setting_count", "settings/");

	BIND_ENUM_VALUE(TRANSFORM_MODE_POSITION);
	BIND_ENUM_VALUE(TRANSFORM_MODE_ROTATION);
	BIND_ENUM_VALUE(TRANSFORM_MODE_SCALE);
}

void ConvertTransformModifier3D::_process_constraint_by_bone(int in_index, Skeleton3D *in_skeleton, int in_apply_bone, int in_reference_bone, float in_amount) {
	ConvertTransform3DSetting *setting = static_cast<ConvertTransform3DSetting *>(settings[in_index]);
	Transform3D destination;
	Transform3D to_apply_space;
	bool is_global = setting->is_global();
	if (is_global) {
		Transform3D apply_parent_global_pose;
		int apply_parent = in_skeleton->get_bone_parent(in_apply_bone);
		if (apply_parent >= 0) {
			apply_parent_global_pose = in_skeleton->get_bone_global_pose(apply_parent);
		}
		to_apply_space = apply_parent_global_pose.affine_inverse();
		destination = to_apply_space * in_skeleton->get_bone_global_pose(in_reference_bone);
	} else {
		destination = in_skeleton->get_bone_pose(in_reference_bone);
	}
	if (setting->is_relative()) {
		Transform3D reference_rest;
		if (is_global) {
			reference_rest = to_apply_space * in_skeleton->get_bone_global_rest(in_reference_bone);
		} else {
			reference_rest = in_skeleton->get_bone_rest(in_reference_bone);
		}
		Vector3 scl_relative = destination.basis.get_scale() / reference_rest.basis.get_scale();
		destination.basis = reference_rest.basis.get_rotation_quaternion().inverse() * destination.basis.get_rotation_quaternion();
		destination.basis.scale_local(scl_relative);
		destination.origin = destination.origin - reference_rest.origin;
	}
	_process_convert(in_index, in_skeleton, in_apply_bone, destination, in_amount);
}

void ConvertTransformModifier3D::_process_constraint_by_node(int in_index, Skeleton3D *in_skeleton, int in_apply_bone, const EntityPath &in_reference_node, float in_amount) {
	Entity3D *nd = Object::cast_to<Entity3D>(get_entity_or_null(in_reference_node));
	if (!nd) {
		return;
	}
	Transform3D skel_tr = in_skeleton->get_global_transform_interpolated();
	int parent = in_skeleton->get_bone_parent(in_apply_bone);
	if (parent >= 0) {
		skel_tr = skel_tr * in_skeleton->get_bone_global_pose(parent);
	}
	Transform3D dest_tr = nd->get_global_transform_interpolated();
	Transform3D reference_dest = skel_tr.affine_inverse() * dest_tr;
	_process_convert(in_index, in_skeleton, in_apply_bone, reference_dest, in_amount);
}

void ConvertTransformModifier3D::_process_convert(int in_index, Skeleton3D *in_skeleton, int in_apply_bone, const Transform3D &in_destination, float in_amount) {
	ConvertTransform3DSetting *setting = static_cast<ConvertTransform3DSetting *>(settings[in_index]);

	Transform3D destination = in_destination;

	// Retrieve point from reference.
	double point = 0.0;
	int axis = (int)setting->reference_axis;
	switch (setting->reference_transform_mode) {
		case TRANSFORM_MODE_POSITION: {
			point = destination.origin[axis];
		} break;
		case TRANSFORM_MODE_ROTATION: {
			Quaternion tgt_rot = destination.basis.get_rotation_quaternion();
			point = get_roll_angle(tgt_rot, get_vector_from_axis(setting->reference_axis));
		} break;
		case TRANSFORM_MODE_SCALE: {
			point = destination.basis.get_scale()[axis];
		} break;
	}
	// Convert point to apply.
	destination = in_skeleton->get_bone_pose(in_apply_bone);
	if (Math::is_equal_approx(setting->reference_range_min, setting->reference_range_max)) {
		point = point <= (double)setting->reference_range_min ? 0 : 1;
	} else {
		point = Math::inverse_lerp((double)setting->reference_range_min, (double)setting->reference_range_max, point);
	}
	point = Math::lerp((double)setting->apply_range_min, (double)setting->apply_range_max, CLAMP(point, 0, 1));
	axis = (int)setting->apply_axis;
	switch (setting->apply_transform_mode) {
		case TRANSFORM_MODE_POSITION: {
			if (setting->additive) {
				point = in_skeleton->get_bone_pose(in_apply_bone).origin[axis] + point;
			} else if (setting->is_relative()) {
				point = in_skeleton->get_bone_rest(in_apply_bone).origin[axis] + point;
			}
			destination.origin[axis] = point;
		} break;
		case TRANSFORM_MODE_ROTATION: {
			Vector3 rot_axis = get_vector_from_axis(setting->apply_axis);
			Vector3 dest_scl = destination.basis.get_scale();
			if (influence < 1.0 || in_amount < 1.0) {
				point = CLAMP(point, CMP_EPSILON - Math::PI, Math::PI - CMP_EPSILON); // Hack to consistent slerp (interpolate_with) orientation since -180/180 deg rot is mixed in slerp.
			}
			Quaternion rot = Quaternion(rot_axis, point);
			if (setting->additive) {
				destination.basis = in_skeleton->get_bone_pose(in_apply_bone).basis.get_rotation_quaternion() * rot;
			} else if (setting->is_relative()) {
				destination.basis = in_skeleton->get_bone_rest(in_apply_bone).basis.get_rotation_quaternion() * rot;
			} else {
				destination.basis = rot;
			}
			// Scale may not have meaning, but it might affect when it is negative.
			destination.basis.scale_local(dest_scl);
		} break;
		case TRANSFORM_MODE_SCALE: {
			Vector3 dest_scl = Vector3(1, 1, 1);
			if (setting->additive) {
				dest_scl = in_skeleton->get_bone_pose(in_apply_bone).basis.get_scale();
				dest_scl[axis] = dest_scl[axis] * point;
			} else if (setting->is_relative()) {
				dest_scl = in_skeleton->get_bone_rest(in_apply_bone).basis.get_scale();
				dest_scl[axis] = dest_scl[axis] * point;
			} else {
				dest_scl = in_skeleton->get_bone_pose(in_apply_bone).basis.get_scale();
				dest_scl[axis] = point;
			}
			destination.basis = destination.basis.orthonormalized().scaled_local(dest_scl);
		} break;
	}
	// Process interpolation depends on the amount.
	destination = in_skeleton->get_bone_pose(in_apply_bone).interpolate_with(destination, in_amount);
	// Apply transform depends on the mode.
	switch (setting->apply_transform_mode) {
		case TRANSFORM_MODE_POSITION: {
			in_skeleton->set_bone_pose_position(in_apply_bone, destination.origin);
		} break;
		case TRANSFORM_MODE_ROTATION: {
			in_skeleton->set_bone_pose_rotation(in_apply_bone, destination.basis.get_rotation_quaternion());
		} break;
		case TRANSFORM_MODE_SCALE: {
			in_skeleton->set_bone_pose_scale(in_apply_bone, destination.basis.get_scale());
		} break;
	}
}

ConvertTransformModifier3D::~ConvertTransformModifier3D() {
	clear_settings();
}
