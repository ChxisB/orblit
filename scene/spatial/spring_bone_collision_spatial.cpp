/**************************************************************************/
/*  spring_bone_collision_spatial.cpp                                          */

#include "spring_bone_collision_spatial.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "scene/spatial/spring_bone_simulator_spatial.h"
#include "scene/stage/stage.h"

PackedStringArray SpringBoneCollision3D::get_configuration_warnings() const {
	PackedStringArray warnings = Entity3D::get_configuration_warnings();

	SpringBoneSimulator3D *parent = Object::cast_to<SpringBoneSimulator3D>(get_parent());
	if (!parent) {
		warnings.push_back(RTR("Parent node should be a SpringBoneSimulator3D node."));
	}

	if (Stage::is_fti_enabled_in_project() && is_physics_interpolated()) {
		warnings.push_back(RTR("SpringBoneCollision3D should have physics_interpolation_mode set to OFF in order to avoid jitter."));
	}

	return warnings;
}

void SpringBoneCollision3D::_validate_property(PropertyInfo &in_property) const {
	if (Engine::get_singleton()->is_editor_hint() && in_property.name == "bone_name") {
		Skeleton3D *sk = get_skeleton();
		if (sk) {
			in_property.hint = PROPERTY_HINT_ENUM_SUGGESTION;
			in_property.hint_string = sk->get_concatenated_bone_names();
		} else {
			in_property.hint = PROPERTY_HINT_NONE;
			in_property.hint_string = "";
		}
	} else if (bone < 0 && (in_property.name == "position_offset" || in_property.name == "rotation_offset")) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

void SpringBoneCollision3D::_validate_bone_name() {
	// Prior bone name.
	if (!bone_name.is_empty()) {
		set_bone_name(bone_name);
	} else if (bone != -1) {
		set_bone(bone);
	}
}

Skeleton3D *SpringBoneCollision3D::get_skeleton() const {
	SpringBoneSimulator3D *parent = Object::cast_to<SpringBoneSimulator3D>(get_parent());
	if (!parent) {
		return nullptr;
	}
	return parent->get_skeleton();
}

void SpringBoneCollision3D::set_bone_name(const String &in_name_arg) {
	bone_name = in_name_arg;
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		set_bone(sk->find_bone(bone_name));
	}
}

String SpringBoneCollision3D::get_bone_name() const {
	return bone_name;
}

void SpringBoneCollision3D::set_bone(int in_bone) {
	bone = in_bone;

	Skeleton3D *sk = get_skeleton();
	if (sk) {
		if (bone <= -1 || bone >= sk->get_bone_count()) {
			PRINT_WARNING("Bone index '" + itos(in_bone) + "' is out of range! Cannot connect BoneAttachment to node!");
			bone = -1;
		} else {
			bone_name = sk->get_bone_name(bone);
		}
	}

	notify_property_list_changed();
}

int SpringBoneCollision3D::get_bone() const {
	return bone;
}

void SpringBoneCollision3D::set_position_offset(const Vector3 &in_offset_arg) {
	if (position_offset == in_offset_arg) {
		return;
	}
	position_offset = in_offset_arg;
	sync_pose();
#ifdef TOOLS_ENABLED
	update_gizmos();
#endif // TOOLS_ENABLED
}

Vector3 SpringBoneCollision3D::get_position_offset() const {
	return position_offset;
}

void SpringBoneCollision3D::set_rotation_offset(const Quaternion &in_offset_arg) {
	if (rotation_offset == in_offset_arg) {
		return;
	}
	rotation_offset = in_offset_arg;
	sync_pose();
#ifdef TOOLS_ENABLED
	update_gizmos();
#endif // TOOLS_ENABLED
}

Quaternion SpringBoneCollision3D::get_rotation_offset() const {
	return rotation_offset;
}

void SpringBoneCollision3D::sync_pose() {
	if (bone >= 0) {
		Skeleton3D *sk = get_skeleton();
		if (sk) {
			Transform3D tr = sk->get_global_transform() * sk->get_bone_global_pose(bone);
			tr.origin += tr.basis.get_rotation_quaternion().xform(position_offset);
			tr.basis *= Basis(rotation_offset);
			set_global_transform(tr);
		}
	}
}

Transform3D SpringBoneCollision3D::get_transform_from_skeleton(const Transform3D &in_center) const {
	Transform3D gtr = get_global_transform_interpolated();
	Skeleton3D *sk = get_skeleton();
	if (sk) {
		// The center maps skeleton space to its own space, so it is applied after the skeleton inverse.
		// The simulator builds the center from the interpolated skeleton, so both sides match it here.
		gtr = in_center * sk->get_global_transform_interpolated().affine_inverse() * gtr;
	}
	return gtr;
}

void SpringBoneCollision3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_skeleton"), &SpringBoneCollision3D::get_skeleton);

	ClassRegistry::bind_method(D_METHOD("set_bone_name", "bone_name"), &SpringBoneCollision3D::set_bone_name);
	ClassRegistry::bind_method(D_METHOD("get_bone_name"), &SpringBoneCollision3D::get_bone_name);

	ClassRegistry::bind_method(D_METHOD("set_bone", "bone"), &SpringBoneCollision3D::set_bone);
	ClassRegistry::bind_method(D_METHOD("get_bone"), &SpringBoneCollision3D::get_bone);

	ClassRegistry::bind_method(D_METHOD("set_position_offset", "offset"), &SpringBoneCollision3D::set_position_offset);
	ClassRegistry::bind_method(D_METHOD("get_position_offset"), &SpringBoneCollision3D::get_position_offset);

	ClassRegistry::bind_method(D_METHOD("set_rotation_offset", "offset"), &SpringBoneCollision3D::set_rotation_offset);
	ClassRegistry::bind_method(D_METHOD("get_rotation_offset"), &SpringBoneCollision3D::get_rotation_offset);

	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "bone_name"), "set_bone_name", "get_bone_name");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "bone", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "set_bone", "get_bone");

	ADD_GROUP("Offset", "");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "position_offset"), "set_position_offset", "get_position_offset");
	ADD_PROPERTY(PropertyInfo(Variant::QUATERNION, "rotation_offset"), "set_rotation_offset", "get_rotation_offset");
}

void SpringBoneCollision3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE:
		case NOTIFICATION_PARENTED: {
			_validate_bone_name();
		} break;
	}
}

Vector3 SpringBoneCollision3D::collide(const Transform3D &in_center, float in_bone_radius, float in_bone_length, const Vector3 &in_current) const {
	return _collide(in_center, in_bone_radius, in_bone_length, in_current);
}

Vector3 SpringBoneCollision3D::_collide(const Transform3D &in_center, float in_bone_radius, float in_bone_length, const Vector3 &in_current) const {
	return Vector3(0, 0, 0);
}

SpringBoneCollision3D::SpringBoneCollision3D() {
	set_physics_interpolation_mode(PHYSICS_INTERPOLATION_MODE_OFF);
}
