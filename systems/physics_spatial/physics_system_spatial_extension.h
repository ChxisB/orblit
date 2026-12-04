/**************************************************************************/
/*  physics_system_spatial_extension.h                                         */

#pragma once

#include "core/native_extension/ext_wrappers.gen.h"
#include "core/object/script_language.h"
#include "core/variant/native_ptr.h"
#include "core/variant/typed_array.h"
#include "systems/physics_spatial/physics_system_spatial.h"

class PhysicsDirectBodyState3DExtension : public PhysicsDirectBodyState3D {
	ORBLIT_CLASS(PhysicsDirectBodyState3DExtension, PhysicsDirectBodyState3D);

protected:
	static void register_members();

public:
	// The warning is valid, but unavoidable. If the function is not overridden it will error anyway.

	EXBIND0RC(Vector3, get_total_gravity)
	EXBIND0RC(real_t, get_total_angular_damp)
	EXBIND0RC(real_t, get_total_linear_damp)

	EXBIND0RC(Vector3, get_center_of_mass)
	EXBIND0RC(Vector3, get_center_of_mass_local)
	EXBIND0RC(Basis, get_principal_inertia_axes)
	EXBIND0RC(real_t, get_inverse_mass)
	EXBIND0RC(Vector3, get_inverse_inertia)
	EXBIND0RC(Basis, get_inverse_inertia_tensor)

	EXBIND1(set_linear_velocity, const Vector3 &)
	EXBIND0RC(Vector3, get_linear_velocity)

	EXBIND1(set_angular_velocity, const Vector3 &)
	EXBIND0RC(Vector3, get_angular_velocity)

	EXBIND1(set_transform, const Transform3D &)
	EXBIND0RC(Transform3D, get_transform)

	EXBIND1RC(Vector3, get_velocity_at_local_position, const Vector3 &)

	EXBIND1(apply_central_impulse, const Vector3 &)
	EXBIND2(apply_impulse, const Vector3 &, const Vector3 &)
	EXBIND1(apply_torque_impulse, const Vector3 &)

	EXBIND1(apply_central_force, const Vector3 &)
	EXBIND2(apply_force, const Vector3 &, const Vector3 &)
	EXBIND1(apply_torque, const Vector3 &)

	EXBIND1(add_constant_central_force, const Vector3 &)
	EXBIND2(add_constant_force, const Vector3 &, const Vector3 &)
	EXBIND1(add_constant_torque, const Vector3 &)

	EXBIND1(set_constant_force, const Vector3 &)
	EXBIND0RC(Vector3, get_constant_force)

	EXBIND1(set_constant_torque, const Vector3 &)
	EXBIND0RC(Vector3, get_constant_torque)

	EXBIND1(set_sleep_state, bool)
	EXBIND0RC(bool, is_sleeping)

	EXBIND1(set_collision_layer, uint32_t);
	EXBIND0RC(uint32_t, get_collision_layer);

	EXBIND1(set_collision_mask, uint32_t);
	EXBIND0RC(uint32_t, get_collision_mask);

	EXBIND0RC(int, get_contact_count)

	EXBIND1RC(Vector3, get_contact_local_position, int)
	EXBIND1RC(Vector3, get_contact_local_normal, int)
	EXBIND1RC(Vector3, get_contact_impulse, int)
	EXBIND1RC(int, get_contact_local_shape, int)
	EXBIND1RC(Vector3, get_contact_local_velocity_at_position, int)
	EXBIND1RC(RID, get_contact_collider, int)
	EXBIND1RC(Vector3, get_contact_collider_position, int)
	EXBIND1RC(ObjectID, get_contact_collider_id, int)
	EXBIND1RC(Object *, get_contact_collider_object, int)
	EXBIND1RC(int, get_contact_collider_shape, int)
	EXBIND1RC(Vector3, get_contact_collider_velocity_at_position, int)

	EXBIND0RC(real_t, get_step)

	EXBIND0(integrate_forces)
	EXBIND0R(RequiredResult<PhysicsDirectSpaceState3D>, get_space_state)

	PhysicsDirectBodyState3DExtension();
};

typedef PS3DT::RayResult PhysicsSystem3DExtensionRayResult;
typedef PS3DT::ShapeResult PhysicsSystem3DExtensionShapeResult;
typedef PS3DT::ShapeRestInfo PhysicsSystem3DExtensionShapeRestInfo;

ORBLIT_VIRTUAL_NATIVE_PTR(PhysicsSystem3DExtensionRayResult)
ORBLIT_VIRTUAL_NATIVE_PTR(PhysicsSystem3DExtensionShapeResult)
ORBLIT_VIRTUAL_NATIVE_PTR(PhysicsSystem3DExtensionShapeRestInfo)

class PhysicsDirectSpaceState3DExtension : public PhysicsDirectSpaceState3D {
	ORBLIT_CLASS(PhysicsDirectSpaceState3DExtension, PhysicsDirectSpaceState3D);

	thread_local static const HashSet<RID> *exclude;

protected:
	static void register_members();
	bool is_body_excluded_from_query(const RID &in_body) const;

	ORBLIT_VIRTUAL9R_REQUIRED(bool, _intersect_ray, const Vector3 &, const Vector3 &, uint32_t, bool, bool, bool, bool, bool, NativeExtensionPtr<PhysicsSystem3DExtensionRayResult>)
	ORBLIT_VIRTUAL6R_REQUIRED(int, _intersect_point, const Vector3 &, uint32_t, bool, bool, NativeExtensionPtr<PhysicsSystem3DExtensionShapeResult>, int)
	ORBLIT_VIRTUAL9R_REQUIRED(int, _intersect_shape, RID, const Transform3D &, const Vector3 &, real_t, uint32_t, bool, bool, NativeExtensionPtr<PhysicsSystem3DExtensionShapeResult>, int)
	ORBLIT_VIRTUAL10R_REQUIRED(bool, _cast_motion, RID, const Transform3D &, const Vector3 &, real_t, uint32_t, bool, bool, NativeExtensionPtr<real_t>, NativeExtensionPtr<real_t>, NativeExtensionPtr<PhysicsSystem3DExtensionShapeRestInfo>)
	ORBLIT_VIRTUAL10R_REQUIRED(bool, _collide_shape, RID, const Transform3D &, const Vector3 &, real_t, uint32_t, bool, bool, NativeExtensionPtr<Vector3>, int, NativeExtensionPtr<int>)
	ORBLIT_VIRTUAL8R_REQUIRED(bool, _rest_info, RID, const Transform3D &, const Vector3 &, real_t, uint32_t, bool, bool, NativeExtensionPtr<PhysicsSystem3DExtensionShapeRestInfo>)
	ORBLIT_VIRTUAL2RC_REQUIRED(Vector3, _get_closest_point_to_object_volume, RID, const Vector3 &)

public:
	virtual bool intersect_ray(const PS3DT::RayParameters &in_parameters, PS3DT::RayResult &out_result) override {
		exclude = &in_parameters.exclude;
		bool ret = false;
		ORBLIT_VIRTUAL_CALL(_intersect_ray, in_parameters.from, in_parameters.to, in_parameters.collision_mask, in_parameters.collide_with_bodies, in_parameters.collide_with_areas, in_parameters.hit_from_inside, in_parameters.hit_back_faces, in_parameters.pick_ray, &out_result, ret);
		exclude = nullptr;
		return ret;
	}
	virtual int intersect_point(const PS3DT::PointParameters &in_parameters, PS3DT::ShapeResult *out_results, int in_result_max) override {
		exclude = &in_parameters.exclude;
		int ret = false;
		ORBLIT_VIRTUAL_CALL(_intersect_point, in_parameters.position, in_parameters.collision_mask, in_parameters.collide_with_bodies, in_parameters.collide_with_areas, out_results, in_result_max, ret);
		exclude = nullptr;
		return ret;
	}
	virtual int intersect_shape(const PS3DT::ShapeParameters &in_parameters, PS3DT::ShapeResult *out_results, int in_result_max) override {
		exclude = &in_parameters.exclude;
		int ret = 0;
		ORBLIT_VIRTUAL_CALL(_intersect_shape, in_parameters.shape_rid, in_parameters.transform, in_parameters.motion, in_parameters.margin, in_parameters.collision_mask, in_parameters.collide_with_bodies, in_parameters.collide_with_areas, out_results, in_result_max, ret);
		exclude = nullptr;
		return ret;
	}
	virtual bool cast_motion(const PS3DT::ShapeParameters &in_parameters, real_t &in_closest_safe, real_t &in_closest_unsafe, PS3DT::ShapeRestInfo *out_info_arg = nullptr) override {
		exclude = &in_parameters.exclude;
		bool ret = false;
		ORBLIT_VIRTUAL_CALL(_cast_motion, in_parameters.shape_rid, in_parameters.transform, in_parameters.motion, in_parameters.margin, in_parameters.collision_mask, in_parameters.collide_with_bodies, in_parameters.collide_with_areas, &in_closest_safe, &in_closest_unsafe, out_info_arg, ret);
		exclude = nullptr;
		return ret;
	}
	virtual bool collide_shape(const PS3DT::ShapeParameters &in_parameters, Vector3 *out_results, int in_result_max, int &out_result_count) override {
		exclude = &in_parameters.exclude;
		bool ret = false;
		ORBLIT_VIRTUAL_CALL(_collide_shape, in_parameters.shape_rid, in_parameters.transform, in_parameters.motion, in_parameters.margin, in_parameters.collision_mask, in_parameters.collide_with_bodies, in_parameters.collide_with_areas, out_results, in_result_max, &out_result_count, ret);
		exclude = nullptr;
		return ret;
	}
	virtual bool rest_info(const PS3DT::ShapeParameters &in_parameters, PS3DT::ShapeRestInfo *out_info_arg) override {
		exclude = &in_parameters.exclude;
		bool ret = false;
		ORBLIT_VIRTUAL_CALL(_rest_info, in_parameters.shape_rid, in_parameters.transform, in_parameters.motion, in_parameters.margin, in_parameters.collision_mask, in_parameters.collide_with_bodies, in_parameters.collide_with_areas, out_info_arg, ret);
		exclude = nullptr;
		return ret;
	}

	virtual Vector3 get_closest_point_to_object_volume(RID in_object, const Vector3 in_point) const override {
		Vector3 ret;
		ORBLIT_VIRTUAL_CALL(_get_closest_point_to_object_volume, in_object, in_point, ret);
		return ret;
	}

	PhysicsDirectSpaceState3DExtension();
};

typedef PS3DT::MotionCollision PhysicsSystem3DExtensionMotionCollision;
typedef PS3DT::MotionResult PhysicsSystem3DExtensionMotionResult;

ORBLIT_VIRTUAL_NATIVE_PTR(PhysicsSystem3DExtensionMotionCollision)
ORBLIT_VIRTUAL_NATIVE_PTR(PhysicsSystem3DExtensionMotionResult)

class PhysicsSystem3DExtension : public PhysicsSystem3D {
	ORBLIT_CLASS(PhysicsSystem3DExtension, PhysicsSystem3D);

protected:
	static void register_members();

public:
	// The warning is valid, but unavoidable. If the function is not overridden it will error anyway.

	/* SHAPE API */

	EXBIND0R(RID, world_boundary_shape_create)
	EXBIND0R(RID, separation_ray_shape_create)
	EXBIND0R(RID, sphere_shape_create)
	EXBIND0R(RID, box_shape_create)
	EXBIND0R(RID, capsule_shape_create)
	EXBIND0R(RID, cylinder_shape_create)
	EXBIND0R(RID, convex_polygon_shape_create)
	EXBIND0R(RID, concave_polygon_shape_create)
	EXBIND0R(RID, heightmap_shape_create)
	EXBIND0R(RID, custom_shape_create)

	EXBIND2(shape_set_data, RID, const Variant &)
	EXBIND2(shape_set_custom_solver_bias, RID, real_t)

	EXBIND2(shape_set_margin, RID, real_t)
	EXBIND1RC(real_t, shape_get_margin, RID)

	EXBIND1RC(PS3DE::ShapeType, shape_get_type, RID)
	EXBIND1RC(Variant, shape_get_data, RID)
	EXBIND1RC(real_t, shape_get_custom_solver_bias, RID)

	/* SPACE API */

	EXBIND0R(RID, space_create)
	EXBIND2(space_set_active, RID, bool)
	EXBIND1RC(bool, space_is_active, RID)

	EXBIND3(space_set_param, RID, PS3DE::SpaceParameter, real_t)
	EXBIND2RC(real_t, space_get_param, RID, PS3DE::SpaceParameter)

	EXBIND1R(PhysicsDirectSpaceState3D *, space_get_direct_state, RID)

	EXBIND2(space_set_debug_contacts, RID, int)
	EXBIND1RC(Vector<Vector3>, space_get_contacts, RID)
	EXBIND1RC(int, space_get_contact_count, RID)

	/* AREA API */

	//EXBIND0RID(area);
	EXBIND0R(RID, area_create)

	EXBIND2(area_set_space, RID, RID)
	EXBIND1RC(RID, area_get_space, RID)

	EXBIND4(area_add_shape, RID, RID, const Transform3D &, bool)
	EXBIND3(area_set_shape, RID, int, RID)
	EXBIND3(area_set_shape_transform, RID, int, const Transform3D &)
	EXBIND3(area_set_shape_disabled, RID, int, bool)

	EXBIND1RC(int, area_get_shape_count, RID)
	EXBIND2RC(RID, area_get_shape, RID, int)
	EXBIND2RC(Transform3D, area_get_shape_transform, RID, int)

	EXBIND2(area_remove_shape, RID, int)
	EXBIND1(area_clear_shapes, RID)

	EXBIND2(area_attach_object_instance_id, RID, ObjectID)
	EXBIND1RC(ObjectID, area_get_object_instance_id, RID)

	EXBIND3(area_set_param, RID, PS3DE::AreaParameter, const Variant &)
	EXBIND2(area_set_transform, RID, const Transform3D &)

	EXBIND2RC(Variant, area_get_param, RID, PS3DE::AreaParameter)
	EXBIND1RC(Transform3D, area_get_transform, RID)

	EXBIND2(area_set_collision_layer, RID, uint32_t)
	EXBIND1RC(uint32_t, area_get_collision_layer, RID)

	EXBIND2(area_set_collision_mask, RID, uint32_t)
	EXBIND1RC(uint32_t, area_get_collision_mask, RID)

	EXBIND2(area_set_monitorable, RID, bool)
	EXBIND2(area_set_ray_pickable, RID, bool)

	EXBIND2(area_set_monitor_callback, RID, const Callable &)
	EXBIND2(area_set_area_monitor_callback, RID, const Callable &)

	/* BODY API */

	//EXBIND2RID(body,BodyMode,bool);
	EXBIND0R(RID, body_create)

	EXBIND2(body_set_space, RID, RID)
	EXBIND1RC(RID, body_get_space, RID)

	EXBIND2(body_set_mode, RID, PS3DE::BodyMode)
	EXBIND1RC(PS3DE::BodyMode, body_get_mode, RID)

	EXBIND4(body_add_shape, RID, RID, const Transform3D &, bool)
	EXBIND3(body_set_shape, RID, int, RID)
	EXBIND3(body_set_shape_transform, RID, int, const Transform3D &)
	EXBIND3(body_set_shape_disabled, RID, int, bool)

	EXBIND1RC(int, body_get_shape_count, RID)
	EXBIND2RC(RID, body_get_shape, RID, int)
	EXBIND2RC(Transform3D, body_get_shape_transform, RID, int)

	EXBIND2(body_remove_shape, RID, int)
	EXBIND1(body_clear_shapes, RID)

	EXBIND2(body_attach_object_instance_id, RID, ObjectID)
	EXBIND1RC(ObjectID, body_get_object_instance_id, RID)

	EXBIND2(body_set_enable_continuous_collision_detection, RID, bool)
	EXBIND1RC(bool, body_is_continuous_collision_detection_enabled, RID)

	EXBIND2(body_set_collision_layer, RID, uint32_t)
	EXBIND1RC(uint32_t, body_get_collision_layer, RID)

	EXBIND2(body_set_collision_mask, RID, uint32_t)
	EXBIND1RC(uint32_t, body_get_collision_mask, RID)

	EXBIND2(body_set_collision_priority, RID, real_t)
	EXBIND1RC(real_t, body_get_collision_priority, RID)

	EXBIND2(body_set_user_flags, RID, uint32_t)
	EXBIND1RC(uint32_t, body_get_user_flags, RID)

	EXBIND3(body_set_param, RID, PS3DE::BodyParameter, const Variant &)
	EXBIND2RC(Variant, body_get_param, RID, PS3DE::BodyParameter)

	EXBIND1(body_reset_mass_properties, RID)

	EXBIND3(body_set_state, RID, PS3DE::BodyState, const Variant &)
	EXBIND2RC(Variant, body_get_state, RID, PS3DE::BodyState)

	EXBIND2(body_apply_central_impulse, RID, const Vector3 &)
	EXBIND3(body_apply_impulse, RID, const Vector3 &, const Vector3 &)
	EXBIND2(body_apply_torque_impulse, RID, const Vector3 &)

	EXBIND2(body_apply_central_force, RID, const Vector3 &)
	EXBIND3(body_apply_force, RID, const Vector3 &, const Vector3 &)
	EXBIND2(body_apply_torque, RID, const Vector3 &)

	EXBIND2(body_add_constant_central_force, RID, const Vector3 &)
	EXBIND3(body_add_constant_force, RID, const Vector3 &, const Vector3 &)
	EXBIND2(body_add_constant_torque, RID, const Vector3 &)

	EXBIND2(body_set_constant_force, RID, const Vector3 &)
	EXBIND1RC(Vector3, body_get_constant_force, RID)

	EXBIND2(body_set_constant_torque, RID, const Vector3 &)
	EXBIND1RC(Vector3, body_get_constant_torque, RID)

	EXBIND2(body_set_axis_velocity, RID, const Vector3 &)

	EXBIND3(body_set_axis_lock, RID, PS3DE::BodyAxis, bool)
	EXBIND2RC(bool, body_is_axis_locked, RID, PS3DE::BodyAxis)

	EXBIND2(body_add_collision_exception, RID, RID)
	EXBIND2(body_remove_collision_exception, RID, RID)

	ORBLIT_VIRTUAL1RC_REQUIRED(TypedArray<RID>, _body_get_collision_exceptions, RID)

	void body_get_collision_exceptions(RID in_body, List<RID> *in_exceptions) override {
		TypedArray<RID> ret;
		ORBLIT_VIRTUAL_CALL(_body_get_collision_exceptions, in_body, ret);
		for (int i = 0; i < ret.size(); i++) {
			in_exceptions->push_back(ret[i]);
		}
	}

	EXBIND2(body_set_max_contacts_reported, RID, int)
	EXBIND1RC(int, body_get_max_contacts_reported, RID)

	EXBIND2(body_set_contacts_reported_depth_threshold, RID, real_t)
	EXBIND1RC(real_t, body_get_contacts_reported_depth_threshold, RID)

	EXBIND2(body_set_omit_force_integration, RID, bool)
	EXBIND1RC(bool, body_is_omitting_force_integration, RID)

	EXBIND2(body_set_state_sync_callback, RID, const Callable &)
	EXBIND3(body_set_force_integration_callback, RID, const Callable &, const Variant &)

	EXBIND2(body_set_ray_pickable, RID, bool)

	ORBLIT_VIRTUAL8RC_REQUIRED(bool, _body_test_motion, RID, const Transform3D &, const Vector3 &, real_t, int, bool, bool, NativeExtensionPtr<PhysicsSystem3DExtensionMotionResult>)

	thread_local static const HashSet<RID> *exclude_bodies;
	thread_local static const HashSet<ObjectID> *exclude_objects;

	bool body_test_motion_is_excluding_body(RID in_body) const;
	bool body_test_motion_is_excluding_object(ObjectID in_object) const;

	bool body_test_motion(RID in_body, const PS3DT::MotionParameters &in_parameters, PS3DT::MotionResult *out_result = nullptr) override {
		bool ret = false;
		exclude_bodies = &in_parameters.exclude_bodies;
		exclude_objects = &in_parameters.exclude_objects;
		ORBLIT_VIRTUAL_CALL(_body_test_motion, in_body, in_parameters.from, in_parameters.motion, in_parameters.margin, in_parameters.max_collisions, in_parameters.collide_separation_ray, in_parameters.recovery_as_collision, out_result, ret);
		exclude_bodies = nullptr;
		exclude_objects = nullptr;
		return ret;
	}

	EXBIND1R(PhysicsDirectBodyState3D *, body_get_direct_state, RID)

	/* SOFT BODY API */

	EXBIND0R(RID, soft_body_create)

	EXBIND2(soft_body_update_rendering_system, RID, RequiredParam<PhysicsSystem3DRenderingSystemHandler>)

	EXBIND2(soft_body_set_space, RID, RID)
	EXBIND1RC(RID, soft_body_get_space, RID)

	EXBIND2(soft_body_set_ray_pickable, RID, bool)

	EXBIND2(soft_body_set_collision_layer, RID, uint32_t)
	EXBIND1RC(uint32_t, soft_body_get_collision_layer, RID)

	EXBIND2(soft_body_set_collision_mask, RID, uint32_t)
	EXBIND1RC(uint32_t, soft_body_get_collision_mask, RID)

	EXBIND2(soft_body_add_collision_exception, RID, RID)
	EXBIND2(soft_body_remove_collision_exception, RID, RID)

	ORBLIT_VIRTUAL1RC_REQUIRED(TypedArray<RID>, _soft_body_get_collision_exceptions, RID)

	void soft_body_get_collision_exceptions(RID in_soft_body, List<RID> *in_exceptions) override {
		TypedArray<RID> ret;
		ORBLIT_VIRTUAL_CALL(_soft_body_get_collision_exceptions, in_soft_body, ret);
		for (int i = 0; i < ret.size(); i++) {
			in_exceptions->push_back(ret[i]);
		}
	}

	EXBIND3(soft_body_set_state, RID, PS3DE::BodyState, const Variant &)
	EXBIND2RC(Variant, soft_body_get_state, RID, PS3DE::BodyState)

	EXBIND2(soft_body_set_transform, RID, const Transform3D &)

	EXBIND2(soft_body_set_simulation_precision, RID, int)
	EXBIND1RC(int, soft_body_get_simulation_precision, RID)

	EXBIND2(soft_body_set_total_mass, RID, real_t)
	EXBIND1RC(real_t, soft_body_get_total_mass, RID)

	EXBIND2(soft_body_set_linear_stiffness, RID, real_t)
	EXBIND1RC(real_t, soft_body_get_linear_stiffness, RID)

	EXBIND2(soft_body_set_shrinking_factor, RID, real_t)
	EXBIND1RC(real_t, soft_body_get_shrinking_factor, RID)

	EXBIND2(soft_body_set_pressure_coefficient, RID, real_t)
	EXBIND1RC(real_t, soft_body_get_pressure_coefficient, RID)

	EXBIND2(soft_body_set_damping_coefficient, RID, real_t)
	EXBIND1RC(real_t, soft_body_get_damping_coefficient, RID)

	EXBIND2(soft_body_set_drag_coefficient, RID, real_t)
	EXBIND1RC(real_t, soft_body_get_drag_coefficient, RID)

	EXBIND2(soft_body_set_mesh, RID, RID)

	EXBIND1RC(AABB, soft_body_get_bounds, RID)

	EXBIND3(soft_body_move_point, RID, int, const Vector3 &)
	EXBIND2RC(Vector3, soft_body_get_point_global_position, RID, int)

	EXBIND1(soft_body_remove_all_pinned_points, RID)
	EXBIND3(soft_body_pin_point, RID, int, bool)
	EXBIND2RC(bool, soft_body_is_point_pinned, RID, int)

	EXBIND3(soft_body_apply_point_impulse, RID, int, const Vector3 &)
	EXBIND3(soft_body_apply_point_force, RID, int, const Vector3 &)
	EXBIND2(soft_body_apply_central_impulse, RID, const Vector3 &)
	EXBIND2(soft_body_apply_central_force, RID, const Vector3 &)

	/* JOINT API */

	EXBIND0R(RID, joint_create)
	EXBIND1(joint_clear, RID)

	EXBIND5(joint_make_pin, RID, RID, const Vector3 &, RID, const Vector3 &)

	EXBIND3(pin_joint_set_param, RID, PS3DE::PinJointParam, real_t)
	EXBIND2RC(real_t, pin_joint_get_param, RID, PS3DE::PinJointParam)

	EXBIND2(pin_joint_set_local_a, RID, const Vector3 &)
	EXBIND1RC(Vector3, pin_joint_get_local_a, RID)

	EXBIND2(pin_joint_set_local_b, RID, const Vector3 &)
	EXBIND1RC(Vector3, pin_joint_get_local_b, RID)

	EXBIND5(joint_make_hinge, RID, RID, const Transform3D &, RID, const Transform3D &)
	EXBIND7(joint_make_hinge_simple, RID, RID, const Vector3 &, const Vector3 &, RID, const Vector3 &, const Vector3 &)

	EXBIND3(hinge_joint_set_param, RID, PS3DE::HingeJointParam, real_t)
	EXBIND2RC(real_t, hinge_joint_get_param, RID, PS3DE::HingeJointParam)

	EXBIND3(hinge_joint_set_flag, RID, PS3DE::HingeJointFlag, bool)
	EXBIND2RC(bool, hinge_joint_get_flag, RID, PS3DE::HingeJointFlag)

	EXBIND5(joint_make_slider, RID, RID, const Transform3D &, RID, const Transform3D &)

	EXBIND3(slider_joint_set_param, RID, PS3DE::SliderJointParam, real_t)
	EXBIND2RC(real_t, slider_joint_get_param, RID, PS3DE::SliderJointParam)

	EXBIND5(joint_make_cone_twist, RID, RID, const Transform3D &, RID, const Transform3D &)

	EXBIND3(cone_twist_joint_set_param, RID, PS3DE::ConeTwistJointParam, real_t)
	EXBIND2RC(real_t, cone_twist_joint_get_param, RID, PS3DE::ConeTwistJointParam)

	EXBIND5(joint_make_generic_6dof, RID, RID, const Transform3D &, RID, const Transform3D &)

	EXBIND4(generic_6dof_joint_set_param, RID, Vector3::Axis, PS3DE::G6DOFJointAxisParam, real_t)
	EXBIND3RC(real_t, generic_6dof_joint_get_param, RID, Vector3::Axis, PS3DE::G6DOFJointAxisParam)

	EXBIND4(generic_6dof_joint_set_flag, RID, Vector3::Axis, PS3DE::G6DOFJointAxisFlag, bool)
	EXBIND3RC(bool, generic_6dof_joint_get_flag, RID, Vector3::Axis, PS3DE::G6DOFJointAxisFlag)

	EXBIND2(generic_6dof_joint_set_angular_target_rotation, RID, const Quaternion &)
	EXBIND1RC(Quaternion, generic_6dof_joint_get_angular_target_rotation, RID)

	EXBIND1RC(PS3DE::JointType, joint_get_type, RID)

	EXBIND2(joint_set_solver_priority, RID, int)
	EXBIND1RC(int, joint_get_solver_priority, RID)

	EXBIND2(joint_disable_collisions_between_bodies, RID, bool)
	EXBIND1RC(bool, joint_is_disabled_collisions_between_bodies, RID)

	/* MISC */

	ORBLIT_VIRTUAL1_REQUIRED(_free_rid, RID)
	virtual void free_rid(RID in_rid) override {
		ORBLIT_VIRTUAL_CALL(_free_rid, in_rid);
	}

	EXBIND1(set_active, bool)

	EXBIND0(init)
	EXBIND1(step, real_t)
	EXBIND0(sync)
	EXBIND0(flush_queries)
	EXBIND0(end_sync)
	EXBIND0(finish)

	EXBIND0RC(bool, is_flushing_queries)
	EXBIND1R(int, get_process_info, PS3DE::ProcessInfo)

	PhysicsSystem3DExtension();
	~PhysicsSystem3DExtension();
};
