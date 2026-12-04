/**************************************************************************/
/*  physics_system_planar.h                                                   */

#pragma once

#include "core/object/ref_counted.h"
#include "systems/physics_planar/direct_states/physics_direct_body_state_planar.h"
#include "systems/physics_planar/direct_states/physics_direct_space_state_planar.h"
#include "systems/physics_planar/physics_system_planar_enums.h"
#include "systems/physics_planar/physics_system_planar_types.h"
#include "systems/physics_planar/queries/physics_shape_query_parameters_planar.h"
#include "systems/physics_planar/queries/physics_testmotion_query_parameters_planar.h"
#include "systems/physics_planar/queries/physics_testmotion_query_result_planar.h"

class PhysicsSystem2D : public Object {
	ORBLIT_CLASS(PhysicsSystem2D, Object);

	static PhysicsSystem2D *singleton;

	virtual bool _body_test_motion(RID in_body, RequiredParam<PhysicsTestMotionParameters2D> in_parameters, const Ref<PhysicsTestMotionResult2D> &in_result = Ref<PhysicsTestMotionResult2D>());

protected:
	static void register_members();

#ifdef DEBUG_ENABLED
	bool debug_enabled = false;
#endif

public:
	static PhysicsSystem2D *get_singleton();

	void debug_set_enabled(bool in_enabled);
	bool debug_is_enabled() const;

	virtual RID world_boundary_shape_create() = 0;
	virtual RID separation_ray_shape_create() = 0;
	virtual RID segment_shape_create() = 0;
	virtual RID circle_shape_create() = 0;
	virtual RID rectangle_shape_create() = 0;
	virtual RID capsule_shape_create() = 0;
	virtual RID convex_polygon_shape_create() = 0;
	virtual RID concave_polygon_shape_create() = 0;

	virtual void shape_set_data(RID in_shape, const Variant &in_data_arg) = 0;
	virtual void shape_set_custom_solver_bias(RID in_shape, real_t in_bias) = 0;

	virtual PS2DE::ShapeType shape_get_type(RID in_shape) const = 0;
	virtual Variant shape_get_data(RID in_shape) const = 0;
	virtual real_t shape_get_custom_solver_bias(RID in_shape) const = 0;

	//these work well, but should be used from the main thread only
	virtual bool shape_collide(RID in_shape_A, const Transform2D &in_xform_A, const Vector2 &in_motion_A, RID in_shape_B, const Transform2D &in_xform_B, const Vector2 &in_motion_B, Vector2 *out_results, int in_result_max, int &out_result_count) = 0;

	/* SPACE API */

	virtual RID space_create() = 0;
	virtual void space_set_active(RID in_space, bool in_active) = 0;
	virtual bool space_is_active(RID in_space) const = 0;

	virtual void space_set_param(RID in_space, PS2DE::SpaceParameter in_param, real_t in_value) = 0;
	virtual real_t space_get_param(RID in_space, PS2DE::SpaceParameter in_param) const = 0;

	// this function only works on physics process, errors and returns null otherwise
	virtual PhysicsDirectSpaceState2D *space_get_direct_state(RID in_space) = 0;

	virtual void space_set_debug_contacts(RID in_space, int in_max_contacts) = 0;
	virtual Vector<Vector2> space_get_contacts(RID in_space) const = 0;
	virtual int space_get_contact_count(RID in_space) const = 0;

	//missing space parameters

	/* AREA API */

	//missing attenuation? missing better override?

	virtual RID area_create() = 0;

	virtual void area_set_space(RID in_area, RID in_space) = 0;
	virtual RID area_get_space(RID in_area) const = 0;

	virtual void area_add_shape(RID in_area, RID in_shape, const Transform2D &in_transform = Transform2D(), bool in_disabled = false) = 0;
	virtual void area_set_shape(RID in_area, int in_shape_idx, RID in_shape) = 0;
	virtual void area_set_shape_transform(RID in_area, int in_shape_idx, const Transform2D &in_transform) = 0;

	virtual int area_get_shape_count(RID in_area) const = 0;
	virtual RID area_get_shape(RID in_area, int in_shape_idx) const = 0;
	virtual Transform2D area_get_shape_transform(RID in_area, int in_shape_idx) const = 0;

	virtual void area_remove_shape(RID in_area, int in_shape_idx) = 0;
	virtual void area_clear_shapes(RID in_area) = 0;

	virtual void area_set_shape_disabled(RID in_area, int in_shape, bool in_disabled) = 0;

	virtual void area_attach_object_instance_id(RID in_area, ObjectID in_id_arg) = 0;
	virtual ObjectID area_get_object_instance_id(RID in_area) const = 0;

	virtual void area_attach_canvas_instance_id(RID in_area, ObjectID in_id_arg) = 0;
	virtual ObjectID area_get_canvas_instance_id(RID in_area) const = 0;

	virtual void area_set_param(RID in_area, PS2DE::AreaParameter in_param, const Variant &in_value) = 0;
	virtual void area_set_transform(RID in_area, const Transform2D &in_transform) = 0;

	virtual Variant area_get_param(RID in_parea, PS2DE::AreaParameter in_param) const = 0;
	virtual Transform2D area_get_transform(RID in_area) const = 0;

	virtual void area_set_collision_layer(RID in_area, uint32_t in_layer) = 0;
	virtual uint32_t area_get_collision_layer(RID in_area) const = 0;

	virtual void area_set_collision_mask(RID in_area, uint32_t in_mask_arg) = 0;
	virtual uint32_t area_get_collision_mask(RID in_area) const = 0;

	virtual void area_set_monitorable(RID in_area, bool in_monitorable) = 0;
	virtual void area_set_pickable(RID in_area, bool in_pickable) = 0;

	virtual void area_set_monitor_callback(RID in_area, const Callable &in_callback) = 0;
	virtual void area_set_area_monitor_callback(RID in_area, const Callable &in_callback) = 0;

	/* BODY API */

	//missing ccd?

	virtual RID body_create() = 0;

	virtual void body_set_space(RID in_body, RID in_space) = 0;
	virtual RID body_get_space(RID in_body) const = 0;

	virtual void body_set_mode(RID in_body, PS2DE::BodyMode in_mode) = 0;
	virtual PS2DE::BodyMode body_get_mode(RID in_body) const = 0;

	virtual void body_add_shape(RID in_body, RID in_shape, const Transform2D &in_transform = Transform2D(), bool in_disabled = false) = 0;
	virtual void body_set_shape(RID in_body, int in_shape_idx, RID in_shape) = 0;
	virtual void body_set_shape_transform(RID in_body, int in_shape_idx, const Transform2D &in_transform) = 0;

	virtual int body_get_shape_count(RID in_body) const = 0;
	virtual RID body_get_shape(RID in_body, int in_shape_idx) const = 0;
	virtual Transform2D body_get_shape_transform(RID in_body, int in_shape_idx) const = 0;

	virtual void body_set_shape_disabled(RID in_body, int in_shape, bool in_disabled) = 0;
	virtual void body_set_shape_as_one_way_collision(RID in_body, int in_shape, bool in_enabled, real_t in_margin = 0, const Vector2 &in_direction = Vector2(0, 1)) = 0;

	virtual void body_remove_shape(RID in_body, int in_shape_idx) = 0;
	virtual void body_clear_shapes(RID in_body) = 0;

	virtual void body_attach_object_instance_id(RID in_body, ObjectID in_id_arg) = 0;
	virtual ObjectID body_get_object_instance_id(RID in_body) const = 0;

	virtual void body_attach_canvas_instance_id(RID in_body, ObjectID in_id_arg) = 0;
	virtual ObjectID body_get_canvas_instance_id(RID in_body) const = 0;

	virtual void body_set_continuous_collision_detection_mode(RID in_body, PS2DE::CCDMode in_mode) = 0;
	virtual PS2DE::CCDMode body_get_continuous_collision_detection_mode(RID in_body) const = 0;

	virtual void body_set_collision_layer(RID in_body, uint32_t in_layer) = 0;
	virtual uint32_t body_get_collision_layer(RID in_body) const = 0;

	virtual void body_set_collision_mask(RID in_body, uint32_t in_mask_arg) = 0;
	virtual uint32_t body_get_collision_mask(RID in_body) const = 0;

	virtual void body_set_collision_priority(RID in_body, real_t in_priority) = 0;
	virtual real_t body_get_collision_priority(RID in_body) const = 0;

	virtual void body_set_param(RID in_body, PS2DE::BodyParameter in_param, const Variant &in_value) = 0;
	virtual Variant body_get_param(RID in_body, PS2DE::BodyParameter in_param) const = 0;

	virtual void body_reset_mass_properties(RID in_body) = 0;

	//state

	virtual void body_set_state(RID in_body, PS2DE::BodyState in_state_arg, const Variant &in_variant) = 0;
	virtual Variant body_get_state(RID in_body, PS2DE::BodyState in_state_arg) const = 0;

	virtual void body_apply_central_impulse(RID in_body, const Vector2 &in_impulse) = 0;
	virtual void body_apply_torque_impulse(RID in_body, real_t in_torque) = 0;
	virtual void body_apply_impulse(RID in_body, const Vector2 &in_impulse, const Vector2 &in_position = Vector2()) = 0;

	virtual void body_apply_central_force(RID in_body, const Vector2 &in_force) = 0;
	virtual void body_apply_force(RID in_body, const Vector2 &in_force, const Vector2 &in_position = Vector2()) = 0;
	virtual void body_apply_torque(RID in_body, real_t in_torque) = 0;

	virtual void body_add_constant_central_force(RID in_body, const Vector2 &in_force) = 0;
	virtual void body_add_constant_force(RID in_body, const Vector2 &in_force, const Vector2 &in_position = Vector2()) = 0;
	virtual void body_add_constant_torque(RID in_body, real_t in_torque) = 0;

	virtual void body_set_constant_force(RID in_body, const Vector2 &in_force) = 0;
	virtual Vector2 body_get_constant_force(RID in_body) const = 0;

	virtual void body_set_constant_torque(RID in_body, real_t in_torque) = 0;
	virtual real_t body_get_constant_torque(RID in_body) const = 0;

	virtual void body_set_axis_velocity(RID in_body, const Vector2 &in_axis_velocity) = 0;

	//fix
	virtual void body_add_collision_exception(RID in_body, RID in_body_b) = 0;
	virtual void body_remove_collision_exception(RID in_body, RID in_body_b) = 0;
	virtual void body_get_collision_exceptions(RID in_body, List<RID> *in_exceptions) = 0;

	virtual void body_set_max_contacts_reported(RID in_body, int in_contacts) = 0;
	virtual int body_get_max_contacts_reported(RID in_body) const = 0;

	//missing remove
	virtual void body_set_contacts_reported_depth_threshold(RID in_body, real_t in_threshold) = 0;
	virtual real_t body_get_contacts_reported_depth_threshold(RID in_body) const = 0;

	virtual void body_set_omit_force_integration(RID in_body, bool in_omit) = 0;
	virtual bool body_is_omitting_force_integration(RID in_body) const = 0;

	virtual void body_set_state_sync_callback(RID in_body, const Callable &in_callable) = 0;
	virtual void body_set_force_integration_callback(RID in_body, const Callable &in_callable, const Variant &in_udata = Variant()) = 0;

	virtual bool body_collide_shape(RID in_body, int in_body_shape, RID in_shape, const Transform2D &in_shape_xform, const Vector2 &in_motion, Vector2 *out_results, int in_result_max, int &out_result_count) = 0;

	virtual void body_set_pickable(RID in_body, bool in_pickable) = 0;

	// this function only works on physics process, errors and returns null otherwise
	virtual PhysicsDirectBodyState2D *body_get_direct_state(RID in_body) = 0;

	virtual bool body_test_motion(RID in_body, const PS2DT::MotionParameters &in_parameters, PS2DT::MotionResult *out_result = nullptr) = 0;

	/* JOINT API */

	virtual RID joint_create() = 0;

	virtual void joint_clear(RID in_joint) = 0;

	virtual void joint_set_param(RID in_joint, PS2DE::JointParam in_param, real_t in_value) = 0;
	virtual real_t joint_get_param(RID in_joint, PS2DE::JointParam in_param) const = 0;

	virtual void joint_disable_collisions_between_bodies(RID in_joint, const bool in_disable) = 0;
	virtual bool joint_is_disabled_collisions_between_bodies(RID in_joint) const = 0;

	virtual void joint_make_pin(RID in_joint, const Vector2 &in_anchor, RID in_body_a, RID in_body_b = RID()) = 0;
	virtual void joint_make_groove(RID in_joint, const Vector2 &in_a_groove1, const Vector2 &in_a_groove2, const Vector2 &in_b_anchor, RID in_body_a, RID in_body_b) = 0;
	virtual void joint_make_damped_spring(RID in_joint, const Vector2 &in_anchor_a, const Vector2 &in_anchor_b, RID in_body_a, RID in_body_b = RID()) = 0;

	virtual void pin_joint_set_param(RID in_joint, PS2DE::PinJointParam in_param, real_t in_value) = 0;
	virtual real_t pin_joint_get_param(RID in_joint, PS2DE::PinJointParam in_param) const = 0;

	virtual void pin_joint_set_flag(RID in_joint, PS2DE::PinJointFlag p_flag, bool in_enabled) = 0;
	virtual bool pin_joint_get_flag(RID in_joint, PS2DE::PinJointFlag p_flag) const = 0;

	virtual void damped_spring_joint_set_param(RID in_joint, PS2DE::DampedSpringParam in_param, real_t in_value) = 0;
	virtual real_t damped_spring_joint_get_param(RID in_joint, PS2DE::DampedSpringParam in_param) const = 0;

	virtual PS2DE::JointType joint_get_type(RID in_joint) const = 0;

	/* MISC */

	virtual void free_rid(RID in_rid) = 0;

	virtual void set_active(bool in_active) = 0;
	virtual void init() = 0;
	virtual void step(real_t in_step_arg) = 0;
	virtual void sync() = 0;
	virtual void flush_queries() = 0;
	virtual void end_sync() = 0;
	virtual void finish() = 0;

	virtual bool is_flushing_queries() const = 0;

	virtual int get_process_info(PS2DE::ProcessInfo in_info) = 0;

	PhysicsSystem2D();
	~PhysicsSystem2D();
};

VARIANT_ENUM_CAST_EXT(PS2DE::ShapeType, PhysicsSystem2D::ShapeType);
VARIANT_ENUM_CAST_EXT(PS2DE::SpaceParameter, PhysicsSystem2D::SpaceParameter);
VARIANT_ENUM_CAST_EXT(PS2DE::AreaParameter, PhysicsSystem2D::AreaParameter);
VARIANT_ENUM_CAST_EXT(PS2DE::AreaSpaceOverrideMode, PhysicsSystem2D::AreaSpaceOverrideMode);
VARIANT_ENUM_CAST_EXT(PS2DE::BodyMode, PhysicsSystem2D::BodyMode);
VARIANT_ENUM_CAST_EXT(PS2DE::BodyParameter, PhysicsSystem2D::BodyParameter);
VARIANT_ENUM_CAST_EXT(PS2DE::BodyDampMode, PhysicsSystem2D::BodyDampMode);
VARIANT_ENUM_CAST_EXT(PS2DE::BodyState, PhysicsSystem2D::BodyState);
VARIANT_ENUM_CAST_EXT(PS2DE::CCDMode, PhysicsSystem2D::CCDMode);
VARIANT_ENUM_CAST_EXT(PS2DE::JointParam, PhysicsSystem2D::JointParam);
VARIANT_ENUM_CAST_EXT(PS2DE::JointType, PhysicsSystem2D::JointType);
VARIANT_ENUM_CAST_EXT(PS2DE::PinJointParam, PhysicsSystem2D::PinJointParam);
VARIANT_ENUM_CAST_EXT(PS2DE::PinJointFlag, PhysicsSystem2D::PinJointFlag);
VARIANT_ENUM_CAST_EXT(PS2DE::DampedSpringParam, PhysicsSystem2D::DampedSpringParam);
VARIANT_ENUM_CAST_EXT(PS2DE::AreaBodyStatus, PhysicsSystem2D::AreaBodyStatus);
VARIANT_ENUM_CAST_EXT(PS2DE::ProcessInfo, PhysicsSystem2D::ProcessInfo);
