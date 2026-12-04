/**************************************************************************/
/*  aim_modifier_spatial.cpp                                                   */

#include "aim_modifier_spatial.h"

#include "core/object/class_registry.h"
#include "scene/spatial/look_at_modifier_spatial.h"

bool AimModifier3D::_set(const StringName &in_path, const Variant &in_value) {
	String path = in_path;

	if (path.begins_with("settings/")) {
		int which = path.get_slicec('/', 1).to_int();
		String what = path.get_slicec('/', 2);
		RETURN_VALUE_IF_BAD_INDEX(which, (int)settings.size(), false);

		if (what == "forward_axis") {
			set_forward_axis(which, static_cast<BoneAxis>((int)in_value));
		} else if (what == "use_euler") {
			set_use_euler(which, in_value);
		} else if (what == "primary_rotation_axis") {
			set_primary_rotation_axis(which, static_cast<Vector3::Axis>((int)in_value));
		} else if (what == "use_secondary_rotation") {
			set_use_secondary_rotation(which, in_value);
		} else if (what == "relative") {
			set_relative(which, in_value);
		} else {
			return false;
		}
	}
	return true;
}

bool AimModifier3D::_get(const StringName &in_path, Variant &out_ret) const {
	String path = in_path;

	if (path.begins_with("settings/")) {
		int which = path.get_slicec('/', 1).to_int();
		String what = path.get_slicec('/', 2);
		RETURN_VALUE_IF_BAD_INDEX(which, (int)settings.size(), false);

		if (what == "forward_axis") {
			out_ret = (int)get_forward_axis(which);
		} else if (what == "use_euler") {
			out_ret = is_using_euler(which);
		} else if (what == "primary_rotation_axis") {
			out_ret = (int)get_primary_rotation_axis(which);
		} else if (what == "use_secondary_rotation") {
			out_ret = is_using_secondary_rotation(which);
		} else if (what == "relative") {
			out_ret = is_relative(which);
		} else {
			return false;
		}
	}
	return true;
}

void AimModifier3D::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	BoneConstraint3D::get_property_list(in_list_arg);

	for (uint32_t i = 0; i < settings.size(); i++) {
		String path = "settings/" + itos(i) + "/";
		int rotation_usage = is_using_euler(i) ? PROPERTY_USAGE_DEFAULT : PROPERTY_USAGE_NONE;

		in_list_arg->push_back(PropertyInfo(Variant::INT, path + "forward_axis", PROPERTY_HINT_ENUM, SkeletonModifier3D::get_hint_bone_axis()));
		in_list_arg->push_back(PropertyInfo(Variant::BOOL, path + "use_euler"));
		in_list_arg->push_back(PropertyInfo(Variant::INT, path + "primary_rotation_axis", PROPERTY_HINT_ENUM, "X,Y,Z", rotation_usage));
		in_list_arg->push_back(PropertyInfo(Variant::BOOL, path + "use_secondary_rotation", PROPERTY_HINT_NONE, "", rotation_usage));
		in_list_arg->push_back(PropertyInfo(Variant::BOOL, path + "relative"));
	}
}

PackedStringArray AimModifier3D::get_configuration_warnings() const {
	PackedStringArray warnings = BoneConstraint3D::get_configuration_warnings();
	for (uint32_t i = 0; i < settings.size(); i++) {
		if (is_using_euler(i) && get_axis_from_bone_axis(get_forward_axis(i)) == get_primary_rotation_axis(i)) {
			warnings.push_back(vformat(RTR("Forward axis and primary rotation axis must not be parallel in setting %s."), itos(i)));
		}
	}

	return warnings;
}

void AimModifier3D::_validate_setting(int in_index) {
	settings[in_index] = heap_new(AimModifier3DSetting);
}

void AimModifier3D::set_forward_axis(int in_index, BoneAxis in_axis) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	AimModifier3DSetting *setting = static_cast<AimModifier3DSetting *>(settings[in_index]);
	setting->forward_axis = in_axis;
	update_configuration_warnings();
}

SkeletonModifier3D::BoneAxis AimModifier3D::get_forward_axis(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), BONE_AXIS_PLUS_Y);
	AimModifier3DSetting *setting = static_cast<AimModifier3DSetting *>(settings[in_index]);
	return setting->forward_axis;
}

void AimModifier3D::set_use_euler(int in_index, bool in_enabled) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	AimModifier3DSetting *setting = static_cast<AimModifier3DSetting *>(settings[in_index]);
	setting->use_euler = in_enabled;
	notify_property_list_changed();
	update_configuration_warnings();
}

bool AimModifier3D::is_using_euler(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), false);
	AimModifier3DSetting *setting = static_cast<AimModifier3DSetting *>(settings[in_index]);
	return setting->use_euler;
}

void AimModifier3D::set_primary_rotation_axis(int in_index, Vector3::Axis in_axis) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	AimModifier3DSetting *setting = static_cast<AimModifier3DSetting *>(settings[in_index]);
	setting->primary_rotation_axis = in_axis;
	update_configuration_warnings();
}

Vector3::Axis AimModifier3D::get_primary_rotation_axis(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), Vector3::AXIS_X);
	AimModifier3DSetting *setting = static_cast<AimModifier3DSetting *>(settings[in_index]);
	return setting->primary_rotation_axis;
}

void AimModifier3D::set_use_secondary_rotation(int in_index, bool in_enabled) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	AimModifier3DSetting *setting = static_cast<AimModifier3DSetting *>(settings[in_index]);
	setting->use_secondary_rotation = in_enabled;
}

bool AimModifier3D::is_using_secondary_rotation(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), false);
	AimModifier3DSetting *setting = static_cast<AimModifier3DSetting *>(settings[in_index]);
	return setting->use_secondary_rotation;
}

void AimModifier3D::set_relative(int in_index, bool in_enabled) {
	RETURN_IF_BAD_INDEX(in_index, (int)settings.size());
	AimModifier3DSetting *setting = static_cast<AimModifier3DSetting *>(settings[in_index]);
	setting->relative = in_enabled;
}

bool AimModifier3D::is_relative(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)settings.size(), false);
	AimModifier3DSetting *setting = static_cast<AimModifier3DSetting *>(settings[in_index]);
	return setting->relative;
}

void AimModifier3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_forward_axis", "index", "axis"), &AimModifier3D::set_forward_axis);
	ClassRegistry::bind_method(D_METHOD("get_forward_axis", "index"), &AimModifier3D::get_forward_axis);
	ClassRegistry::bind_method(D_METHOD("set_use_euler", "index", "enabled"), &AimModifier3D::set_use_euler);
	ClassRegistry::bind_method(D_METHOD("is_using_euler", "index"), &AimModifier3D::is_using_euler);
	ClassRegistry::bind_method(D_METHOD("set_primary_rotation_axis", "index", "axis"), &AimModifier3D::set_primary_rotation_axis);
	ClassRegistry::bind_method(D_METHOD("get_primary_rotation_axis", "index"), &AimModifier3D::get_primary_rotation_axis);
	ClassRegistry::bind_method(D_METHOD("set_use_secondary_rotation", "index", "enabled"), &AimModifier3D::set_use_secondary_rotation);
	ClassRegistry::bind_method(D_METHOD("is_using_secondary_rotation", "index"), &AimModifier3D::is_using_secondary_rotation);
	ClassRegistry::bind_method(D_METHOD("set_relative", "index", "enabled"), &AimModifier3D::set_relative);
	ClassRegistry::bind_method(D_METHOD("is_relative", "index"), &AimModifier3D::is_relative);

	ADD_ARRAY_COUNT("Settings", "setting_count", "set_setting_count", "get_setting_count", "settings/");
}

void AimModifier3D::_process_constraint_by_bone(int in_index, Skeleton3D *in_skeleton, int in_apply_bone, int in_reference_bone, float in_amount) {
	if (in_apply_bone == in_reference_bone) {
		PRINT_EDITOR_ERROR_ONCE(vformat("In setting %s, the reference bone must not be same with the apply bone.", itos(in_index)));
		return;
	}
	Vector3 reference_origin = in_skeleton->get_bone_global_pose(in_reference_bone).origin;
	_process_aim(in_index, in_skeleton, in_apply_bone, reference_origin, in_amount);
}

void AimModifier3D::_process_constraint_by_node(int in_index, Skeleton3D *in_skeleton, int in_apply_bone, const EntityPath &in_reference_node, float in_amount) {
	Entity3D *nd = Object::cast_to<Entity3D>(get_entity_or_null(in_reference_node));
	if (!nd) {
		return;
	}
	Transform3D skel_tr = in_skeleton->get_global_transform_interpolated();
	Vector3 reference_origin = nd->get_global_transform_interpolated().origin - skel_tr.origin;
	_process_aim(in_index, in_skeleton, in_apply_bone, skel_tr.basis.get_rotation_quaternion().xform_inv(reference_origin), in_amount);
}

void AimModifier3D::_process_aim(int in_index, Skeleton3D *in_skeleton, int in_apply_bone, Vector3 in_target, float in_amount) {
	AimModifier3DSetting *setting = static_cast<AimModifier3DSetting *>(settings[in_index]);

	// Prepare forward_vector and rest.
	Transform3D src_bone_rest = setting->relative ? in_skeleton->get_bone_pose(in_apply_bone) : in_skeleton->get_bone_rest(in_apply_bone);
	Transform3D bone_rest_space;
	int parent_bone = in_skeleton->get_bone_parent(in_apply_bone);
	if (parent_bone < 0) {
		bone_rest_space.translate_local(src_bone_rest.origin);
	} else {
		bone_rest_space = in_skeleton->get_bone_global_pose(parent_bone);
		bone_rest_space.translate_local(src_bone_rest.origin);
	}
	Vector3 forward_vector = bone_rest_space.basis.get_rotation_quaternion().xform_inv(in_target - bone_rest_space.origin);
	if (forward_vector.is_zero_approx()) {
		return;
	}
	forward_vector.normalize();

	// Calculate look at rotation.
	Quaternion destination;
	if (setting->use_euler) {
		Vector3 current_vector = LookAtModifier3D::get_basis_vector_from_bone_axis(src_bone_rest.basis, setting->forward_axis).normalized();
		Vector2 src_vec2 = LookAtModifier3D::get_projection_vector(src_bone_rest.basis.xform_inv(forward_vector), setting->primary_rotation_axis).normalized();
		Vector2 dst_vec2 = LookAtModifier3D::get_projection_vector(src_bone_rest.basis.xform_inv(current_vector), setting->primary_rotation_axis).normalized();
		real_t calculated_angle = src_vec2.angle_to(dst_vec2);
		Transform3D primary_result = src_bone_rest.rotated_local(get_vector_from_axis(setting->primary_rotation_axis), calculated_angle);
		Transform3D current_result = primary_result;
		if (setting->use_secondary_rotation) {
			Vector3::Axis secondary_rotation_axis = LookAtModifier3D::get_secondary_rotation_axis(setting->forward_axis, setting->primary_rotation_axis);
			current_vector = LookAtModifier3D::get_basis_vector_from_bone_axis(primary_result.basis, setting->forward_axis).normalized();
			src_vec2 = LookAtModifier3D::get_projection_vector(primary_result.basis.xform_inv(forward_vector), secondary_rotation_axis).normalized();
			dst_vec2 = LookAtModifier3D::get_projection_vector(primary_result.basis.xform_inv(current_vector), secondary_rotation_axis).normalized();
			calculated_angle = src_vec2.angle_to(dst_vec2);
			current_result = primary_result.rotated_local(get_vector_from_axis(secondary_rotation_axis), calculated_angle);
		}
		destination = current_result.basis.get_rotation_quaternion();
	} else {
		Vector3 current_vector = LookAtModifier3D::get_basis_vector_from_bone_axis(src_bone_rest.basis, setting->forward_axis).normalized();
		destination = Quaternion(current_vector, forward_vector) * src_bone_rest.basis.get_rotation_quaternion();
	}

	in_skeleton->set_bone_pose_rotation(in_apply_bone, in_skeleton->get_bone_pose_rotation(in_apply_bone).slerp(destination, in_amount));
}

AimModifier3D::~AimModifier3D() {
	clear_settings();
}
