/**************************************************************************/
/*  ik_modifier_spatial.cpp                                                    */

#include "ik_modifier_spatial.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"

void IKModifier3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
#ifdef TOOLS_ENABLED
			if (Engine::get_singleton()->is_editor_hint()) {
				set_notify_local_transform(true); // Used for updating gizmo in editor.
			}
			_update_mutable_info();
			_make_gizmo_dirty();
#endif // TOOLS_ENABLED
			_make_all_joints_dirty();
		} break;
#ifdef TOOLS_ENABLED
		case NOTIFICATION_LOCAL_TRANSFORM_CHANGED: {
			_make_gizmo_dirty();
		} break;
#endif // TOOLS_ENABLED
	}
}

void IKModifier3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_setting_count", "count"), &IKModifier3D::set_setting_count);
	ClassRegistry::bind_method(D_METHOD("get_setting_count"), &IKModifier3D::get_setting_count);
	ClassRegistry::bind_method(D_METHOD("clear_settings"), &IKModifier3D::clear_settings);

	ClassRegistry::bind_method(D_METHOD("set_mutable_bone_axes", "enabled"), &IKModifier3D::set_mutable_bone_axes);
	ClassRegistry::bind_method(D_METHOD("are_bone_axes_mutable"), &IKModifier3D::are_bone_axes_mutable);

	// To process manually.
	ClassRegistry::bind_method(D_METHOD("reset"), &IKModifier3D::reset);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "mutable_bone_axes"), "set_mutable_bone_axes", "are_bone_axes_mutable");
}

void IKModifier3D::_set_active(bool in_active) {
	if (in_active) {
		reset();
	}
}

void IKModifier3D::_skeleton_changed(Skeleton3D *in_old, Skeleton3D *in_new) {
	if (in_old && in_old->is_connected(CACHED_NAME("rest_updated"), member_callable(this, &IKModifier3D::_rest_updated))) {
		in_old->disconnect(CACHED_NAME("rest_updated"), member_callable(this, &IKModifier3D::_rest_updated));
	}
	if (in_new && !in_new->is_connected(CACHED_NAME("rest_updated"), member_callable(this, &IKModifier3D::_rest_updated))) {
		in_new->connect(CACHED_NAME("rest_updated"), member_callable(this, &IKModifier3D::_rest_updated));
	}
	_make_all_joints_dirty();
}

void IKModifier3D::_validate_bone_names() {
	//
}

void IKModifier3D::_rest_updated() {
	_make_all_joints_dirty();
	if (is_inside_stage()) {
		Skeleton3D *skeleton = get_skeleton();
		if (skeleton) {
			for (uint32_t i = 0; i < settings.size(); i++) {
				_init_joints(skeleton, i);
			}
		}
	}
#ifdef TOOLS_ENABLED
	_update_mutable_info();
	_make_gizmo_dirty();
#endif // TOOLS_ENABLED
}

void IKModifier3D::_make_all_joints_dirty() {
	//
}

void IKModifier3D::_init_joints(Skeleton3D *in_skeleton, int in_index) {
	//
}

void IKModifier3D::_update_joints(int in_index) {
	//
}

void IKModifier3D::_make_simulation_dirty(int in_index) {
	//
}

void IKModifier3D::_process_modification(double in_delta_arg) {
	Skeleton3D *skeleton = get_skeleton();
	if (!skeleton) {
		return;
	}

	_process_ik(skeleton, in_delta_arg);
}

void IKModifier3D::_process_ik(Skeleton3D *in_skeleton, double in_delta_arg) {
	//
}

void IKModifier3D::_update_bone_axis(Skeleton3D *in_skeleton, int in_index) {
	//
}

#ifdef TOOLS_ENABLED
void IKModifier3D::_make_gizmo_dirty() {
	if (gizmo_dirty) {
		return;
	}
	gizmo_dirty = true;

	member_callable(this, &IKModifier3D::_redraw_gizmo).call_deferred();
}

void IKModifier3D::_update_mutable_info() {
	//
}

void IKModifier3D::_redraw_gizmo() {
	update_gizmos();
	gizmo_dirty = false;
}
#endif // TOOLS_ENABLED

void IKModifier3D::set_mutable_bone_axes(bool in_enabled) {
	mutable_bone_axes = in_enabled;
	for (uint32_t i = 0; i < settings.size(); i++) {
		_make_simulation_dirty(i);
	}
#ifdef TOOLS_ENABLED
	_update_mutable_info();
#endif // TOOLS_ENABLED
}

bool IKModifier3D::are_bone_axes_mutable() const {
	return mutable_bone_axes;
}

Quaternion IKModifier3D::get_local_pose_rotation(Skeleton3D *in_skeleton, int in_bone, const Quaternion &in_global_pose_rotation) {
	int parent = in_skeleton->get_bone_parent(in_bone);
	if (parent < 0) {
		return in_global_pose_rotation;
	}
	return in_skeleton->get_bone_global_pose(parent).basis.get_rotation_quaternion().inverse() * in_global_pose_rotation;
}

Vector3 IKModifier3D::get_bone_axis(Skeleton3D *in_skeleton, int in_end_bone, BoneDirection in_direction, bool in_mutable_bone_axes) {
	if (!in_skeleton || !in_skeleton->is_inside_stage()) {
		return Vector3();
	}
	Vector3 axis;
	if (in_direction == BONE_DIRECTION_FROM_PARENT) {
		if (in_skeleton) {
			axis = in_skeleton->get_bone_rest(in_end_bone).basis.xform_inv(in_mutable_bone_axes ? in_skeleton->get_bone_pose(in_end_bone).origin : in_skeleton->get_bone_rest(in_end_bone).origin);
			axis.normalize();
		}
	} else {
		axis = get_vector_from_bone_axis(static_cast<BoneAxis>((int)in_direction));
	}
	return axis;
}

int IKModifier3D::get_setting_count() const {
	return settings.size();
}

void IKModifier3D::reset() {
	Skeleton3D *skeleton = get_skeleton();
	if (!skeleton) {
		return;
	}
	for (uint32_t i = 0; i < settings.size(); i++) {
		_make_simulation_dirty(i);
		_init_joints(skeleton, i);
	}
}

IKModifier3D::~IKModifier3D() {
	clear_settings();
}
