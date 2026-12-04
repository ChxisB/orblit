/**************************************************************************/
/*  skeleton_modifier_spatial.cpp                                              */

#include "skeleton_modifier_spatial.h"

#include "core/config/project_settings.h"
#include "core/object/class_registry.h"

PackedStringArray SkeletonModifier3D::get_configuration_warnings() const {
	PackedStringArray warnings = Entity3D::get_configuration_warnings();
	if (skeleton_id.is_null()) {
		warnings.push_back(RTR("Skeleton3D node not set! SkeletonModifier3D must be child of Skeleton3D."));
	}
	return warnings;
}

/* Skeleton3D */

Skeleton3D *SkeletonModifier3D::get_skeleton() const {
	return ObjectRegistry::get_instance<Skeleton3D>(skeleton_id);
}

void SkeletonModifier3D::_update_skeleton_path() {
	skeleton_id = ObjectID();

	// Make sure parent is a Skeleton3D.
	Skeleton3D *sk = Object::cast_to<Skeleton3D>(get_parent());
	if (sk) {
		skeleton_id = sk->get_instance_id();
	}
}

void SkeletonModifier3D::_update_skeleton() {
	if (!is_inside_stage()) {
		return;
	}
	Skeleton3D *old_sk = get_skeleton();
	_update_skeleton_path();
	Skeleton3D *new_sk = get_skeleton();
	if (old_sk != new_sk) {
		_skeleton_changed(old_sk, new_sk);
	}
	if (new_sk) {
		_validate_bone_names();
	}
	update_configuration_warnings();
}

void SkeletonModifier3D::_skeleton_changed(Skeleton3D *in_old, Skeleton3D *in_new) {
	ORBLIT_VIRTUAL_CALL(_skeleton_changed, in_old, in_new);
}

void SkeletonModifier3D::_validate_bone_names() {
	ORBLIT_VIRTUAL_CALL(_validate_bone_names);
}

void SkeletonModifier3D::_force_update_skeleton_skin() {
	if (!is_inside_stage()) {
		return;
	}
	Skeleton3D *skeleton = get_skeleton();
	if (!skeleton) {
		return;
	}
	skeleton->force_update_deferred();
}

bool SkeletonModifier3D::should_check_node_path() {
	return (bool)GET_PROJECT_SETTING_CACHED(bool, "animation/warnings/check_invalid_skeleton_modifier_node_paths") && is_inside_stage();
}

/* Process */

void SkeletonModifier3D::set_active(bool in_active) {
	if (active == in_active) {
		return;
	}
	active = in_active;
	_set_active(active);
	_force_update_skeleton_skin();
}

bool SkeletonModifier3D::is_active() const {
	return active;
}

void SkeletonModifier3D::_set_active(bool in_active) {
	//
}

void SkeletonModifier3D::set_influence(real_t in_influence) {
	influence = in_influence;
}

real_t SkeletonModifier3D::get_influence() const {
	return influence;
}

void SkeletonModifier3D::process_modification(double in_delta_arg) {
	if (!is_inside_stage() || !active) {
		return;
	}
	_process_modification(in_delta_arg);
	emit_signal(CACHED_NAME("modification_processed"));
}

void SkeletonModifier3D::_process_modification(double in_delta_arg) {
	if (ORBLIT_VIRTUAL_CALL(_process_modification_with_delta, in_delta_arg)) {
		return;
	}
}

void SkeletonModifier3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE:
		case NOTIFICATION_PARENTED: {
			_update_skeleton();
		} break;
		case NOTIFICATION_EXIT_STAGE:
		case NOTIFICATION_UNPARENTED: {
			_force_update_skeleton_skin();
		} break;
	}
}

void SkeletonModifier3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_skeleton"), &SkeletonModifier3D::get_skeleton);

	ClassRegistry::bind_method(D_METHOD("set_active", "active"), &SkeletonModifier3D::set_active);
	ClassRegistry::bind_method(D_METHOD("is_active"), &SkeletonModifier3D::is_active);

	ClassRegistry::bind_method(D_METHOD("set_influence", "influence"), &SkeletonModifier3D::set_influence);
	ClassRegistry::bind_method(D_METHOD("get_influence"), &SkeletonModifier3D::get_influence);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "active"), "set_active", "is_active");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "influence", PROPERTY_HINT_RANGE, "0,1,0.001"), "set_influence", "get_influence");

	ADD_SIGNAL(MethodInfo("modification_processed"));
	ORBLIT_VIRTUAL_BIND(_process_modification_with_delta, "delta");

	ORBLIT_VIRTUAL_BIND(_skeleton_changed, "old_skeleton", "new_skeleton");
	ORBLIT_VIRTUAL_BIND(_validate_bone_names);

	BIND_ENUM_VALUE(BONE_AXIS_PLUS_X);
	BIND_ENUM_VALUE(BONE_AXIS_MINUS_X);
	BIND_ENUM_VALUE(BONE_AXIS_PLUS_Y);
	BIND_ENUM_VALUE(BONE_AXIS_MINUS_Y);
	BIND_ENUM_VALUE(BONE_AXIS_PLUS_Z);
	BIND_ENUM_VALUE(BONE_AXIS_MINUS_Z);

	BIND_ENUM_VALUE(BONE_DIRECTION_PLUS_X);
	BIND_ENUM_VALUE(BONE_DIRECTION_MINUS_X);
	BIND_ENUM_VALUE(BONE_DIRECTION_PLUS_Y);
	BIND_ENUM_VALUE(BONE_DIRECTION_MINUS_Y);
	BIND_ENUM_VALUE(BONE_DIRECTION_PLUS_Z);
	BIND_ENUM_VALUE(BONE_DIRECTION_MINUS_Z);
	BIND_ENUM_VALUE(BONE_DIRECTION_FROM_PARENT);

	BIND_ENUM_VALUE(SECONDARY_DIRECTION_NONE);
	BIND_ENUM_VALUE(SECONDARY_DIRECTION_PLUS_X);
	BIND_ENUM_VALUE(SECONDARY_DIRECTION_MINUS_X);
	BIND_ENUM_VALUE(SECONDARY_DIRECTION_PLUS_Y);
	BIND_ENUM_VALUE(SECONDARY_DIRECTION_MINUS_Y);
	BIND_ENUM_VALUE(SECONDARY_DIRECTION_PLUS_Z);
	BIND_ENUM_VALUE(SECONDARY_DIRECTION_MINUS_Z);
	BIND_ENUM_VALUE(SECONDARY_DIRECTION_CUSTOM);

	BIND_ENUM_VALUE(ROTATION_AXIS_X);
	BIND_ENUM_VALUE(ROTATION_AXIS_Y);
	BIND_ENUM_VALUE(ROTATION_AXIS_Z);
	BIND_ENUM_VALUE(ROTATION_AXIS_ALL);
	BIND_ENUM_VALUE(ROTATION_AXIS_CUSTOM);
}

Vector3 SkeletonModifier3D::get_vector_from_bone_axis(BoneAxis in_axis) {
	Vector3 ret;
	switch (in_axis) {
		case BONE_AXIS_PLUS_X: {
			ret = Vector3(1, 0, 0);
		} break;
		case BONE_AXIS_MINUS_X: {
			ret = Vector3(-1, 0, 0);
		} break;
		case BONE_AXIS_PLUS_Y: {
			ret = Vector3(0, 1, 0);
		} break;
		case BONE_AXIS_MINUS_Y: {
			ret = Vector3(0, -1, 0);
		} break;
		case BONE_AXIS_PLUS_Z: {
			ret = Vector3(0, 0, 1);
		} break;
		case BONE_AXIS_MINUS_Z: {
			ret = Vector3(0, 0, -1);
		} break;
	}
	return ret;
}

Vector3 SkeletonModifier3D::get_vector_from_axis(Vector3::Axis in_axis) {
	Vector3 ret;
	switch (in_axis) {
		case Vector3::AXIS_X: {
			ret = Vector3(1, 0, 0);
		} break;
		case Vector3::AXIS_Y: {
			ret = Vector3(0, 1, 0);
		} break;
		case Vector3::AXIS_Z: {
			ret = Vector3(0, 0, 1);
		} break;
	}
	return ret;
}

Vector3::Axis SkeletonModifier3D::get_axis_from_bone_axis(BoneAxis in_axis) {
	Vector3::Axis ret = Vector3::AXIS_X;
	switch (in_axis) {
		case BONE_AXIS_PLUS_X:
		case BONE_AXIS_MINUS_X: {
			ret = Vector3::AXIS_X;
		} break;
		case BONE_AXIS_PLUS_Y:
		case BONE_AXIS_MINUS_Y: {
			ret = Vector3::AXIS_Y;
		} break;
		case BONE_AXIS_PLUS_Z:
		case BONE_AXIS_MINUS_Z: {
			ret = Vector3::AXIS_Z;
		} break;
	}
	return ret;
}

Vector3 SkeletonModifier3D::limit_length(const Vector3 &in_origin, const Vector3 &in_destination, float in_length_arg) {
	return in_origin + (in_destination - in_origin).normalized() * in_length_arg;
}

Quaternion SkeletonModifier3D::get_local_pose_rotation(Skeleton3D *in_skeleton, int in_bone, const Quaternion &in_global_pose_rotation) {
	int parent = in_skeleton->get_bone_parent(in_bone);
	if (parent < 0) {
		return in_global_pose_rotation;
	}
	return (in_skeleton->get_bone_global_pose(parent).basis.get_rotation_quaternion().inverse() * in_global_pose_rotation).normalized();
}

Quaternion SkeletonModifier3D::get_from_to_rotation(const Vector3 &in_from, const Vector3 &in_to, const Quaternion &in_prev_rot) {
	if (Math::is_equal_approx((float)in_from.dot(in_to), -1.0f)) {
		return in_prev_rot; // For preventing to glitch, checking dot for detecting flip is more accurate than checking cross.
	}
	Vector3 axis = in_from.cross(in_to);
	if (axis.is_zero_approx()) {
		return in_prev_rot;
	}
	float angle = in_from.angle_to(in_to);
	if (Math::is_zero_approx(angle)) {
		angle = 0.0;
	}
	return Quaternion(axis.normalized(), angle);
}

Quaternion SkeletonModifier3D::get_from_to_rotation_by_axis(const Vector3 &in_from, const Vector3 &in_to, const Vector3 &in_axis) {
	const double ALMOST_ONE = 1.0 - CMP_EPSILON;
	double dot = in_from.dot(in_to);
	if (dot > ALMOST_ONE) {
		return Quaternion();
	}
	if (dot < -ALMOST_ONE) {
		return Quaternion(in_axis, Math::PI);
	}
	double angle = in_from.angle_to(in_to);
	Vector3 cross = in_from.cross(in_to);
	if (std::signbit(cross.dot(in_axis))) {
		angle = -angle;
	}
	return Quaternion(in_axis, angle);
}

Quaternion SkeletonModifier3D::get_swing(const Quaternion &in_rotation, const Vector3 &in_axis) {
	if (in_axis.is_zero_approx()) {
		return in_rotation;
	}
	Quaternion rot = in_rotation;
	if (!rot.is_normalized()) {
		rot.normalize();
	}
	Vector3 axis = in_axis.normalized();
	const Vector3 v(rot.x, rot.y, rot.z);
	const real_t proj_len = v.dot(axis);
	const Vector3 twist_vec = axis * proj_len;
	Quaternion twist(twist_vec.x, twist_vec.y, twist_vec.z, rot.w);
	if (!twist.is_normalized()) {
		if (Math::is_zero_approx(twist.length_squared())) {
			return rot;
		}
		twist.normalize();
	}
	Quaternion swing = rot * twist.inverse();
	swing.normalize();
	return swing;
}

Vector3 SkeletonModifier3D::snap_vector_to_plane(const Vector3 &in_plane_normal, const Vector3 &in_vector) {
	if (Math::is_zero_approx(in_plane_normal.length_squared())) {
		return in_vector;
	}
	double length = in_vector.length();
	Vector3 normalized_vec = in_vector.normalized();
	Vector3 normal = in_plane_normal.normalized();
	return normalized_vec.slide(normal) * length;
}

double SkeletonModifier3D::symmetrize_angle(double in_angle) {
	double angle = Math::fposmod(in_angle, Math::TAU);
	return angle > Math::PI ? angle - Math::TAU : angle;
}

double SkeletonModifier3D::get_roll_angle(const Quaternion &in_rotation, const Vector3 &in_roll_axis) {
	// Ensure roll axis is normalized.
	Vector3 roll_axis = in_roll_axis.normalized();

	// Project the quaternion rotation onto the roll axis.
	// This gives us the component of rotation around that axis.
	double dot = in_rotation.x * roll_axis.x +
			in_rotation.y * roll_axis.y +
			in_rotation.z * roll_axis.z;

	// Create a quaternion representing just the roll component.
	Quaternion roll_component;
	roll_component.x = roll_axis.x * dot;
	roll_component.y = roll_axis.y * dot;
	roll_component.z = roll_axis.z * dot;
	roll_component.w = in_rotation.w;

	// Normalize this component.
	double length = roll_component.length();
	if (length > CMP_EPSILON) {
		roll_component = roll_component / length;
	} else {
		return 0.0;
	}

	// Extract the angle.
	double angle = 2.0 * Math::acos(CLAMP(roll_component.w, -1.0, 1.0));

	// Determine the sign.
	double direction = (roll_component.x * roll_axis.x + roll_component.y * roll_axis.y + roll_component.z * roll_axis.z > 0) ? 1.0 : -1.0;

	return symmetrize_angle(angle * direction);
}

Vector3 SkeletonModifier3D::get_projected_normal(const Vector3 &in_a_arg, const Vector3 &in_b_arg, const Vector3 &in_point) {
	// Get nearest normal vector to in_point from the infinite line in_a_arg to in_b_arg.
	const Vector3 dir = in_b_arg - in_a_arg;
	const real_t denom = dir.length_squared();
	if (Math::is_zero_approx(denom)) {
		return Vector3();
	}
	const Vector3 w = in_point - in_a_arg;
	const real_t t = w.dot(dir) / denom;
	const Vector3 h = in_a_arg + dir * t;
	return (in_point - h).normalized();
}

SkeletonModifier3D::SkeletonModifier3D() {
}
