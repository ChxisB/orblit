/**************************************************************************/
/*  physics_system_planar.h                                                   */

#pragma once

#include "joints_planar.h"
#include "shape_planar.h"
#include "space_planar.h"
#include "step_planar.h"

#include "core/containers/rid_owner.h"
#include "systems/physics_planar/physics_system_planar.h"

class OrblitPhysicsSystem2D : public PhysicsSystem2D {
	ORBLIT_CLASS(OrblitPhysicsSystem2D, PhysicsSystem2D);

	friend class OrblitPhysicsDirectSpaceState2D;
	friend class OrblitPhysicsDirectBodyState2D;
	bool active = true;
	bool doing_sync = false;

	int island_count = 0;
	int active_objects = 0;
	int collision_pairs = 0;

	bool using_threads = false;

	bool flushing_queries = false;

	OrblitStep2D *stepper = nullptr;
	HashSet<OrblitSpace2D *> active_spaces;

	mutable RID_PtrOwner<OrblitShape2D, true> shape_owner;
	mutable RID_PtrOwner<OrblitSpace2D, true> space_owner;
	mutable RID_PtrOwner<OrblitArea2D, true> area_owner;
	mutable RID_PtrOwner<OrblitBody2D, true> body_owner{ 65536, 1048576 };
	mutable RID_PtrOwner<OrblitJoint2D, true> joint_owner;

	static OrblitPhysicsSystem2D *orblit_singleton;

	friend class OrblitCollisionObject2D;
	SelfList<OrblitCollisionObject2D>::List pending_shape_update_list;
	void _update_shapes();

	RID _shape_create(PS2DE::ShapeType in_shape);

public:
	struct CollCbkData {
		Vector2 valid_dir;
		real_t valid_depth = 0.0;
		int max = 0;
		int amount = 0;
		int passed = 0;
		int invalid_by_dir = 0;
		Vector2 *ptr = nullptr;
	};

	virtual RID world_boundary_shape_create() override;
	virtual RID separation_ray_shape_create() override;
	virtual RID segment_shape_create() override;
	virtual RID circle_shape_create() override;
	virtual RID rectangle_shape_create() override;
	virtual RID capsule_shape_create() override;
	virtual RID convex_polygon_shape_create() override;
	virtual RID concave_polygon_shape_create() override;

	static void _shape_col_cbk(const Vector2 &in_point_A, const Vector2 &in_point_B, void *in_userdata);

	virtual void shape_set_data(RID in_shape, const Variant &in_data_arg) override;
	virtual void shape_set_custom_solver_bias(RID in_shape, real_t in_bias) override;

	virtual PS2DE::ShapeType shape_get_type(RID in_shape) const override;
	virtual Variant shape_get_data(RID in_shape) const override;
	virtual real_t shape_get_custom_solver_bias(RID in_shape) const override;

	virtual bool shape_collide(RID in_shape_A, const Transform2D &in_xform_A, const Vector2 &in_motion_A, RID in_shape_B, const Transform2D &in_xform_B, const Vector2 &in_motion_B, Vector2 *out_results, int in_result_max, int &out_result_count) override;

	/* SPACE API */

	virtual RID space_create() override;
	virtual void space_set_active(RID in_space, bool in_active) override;
	virtual bool space_is_active(RID in_space) const override;

	virtual void space_set_param(RID in_space, PS2DE::SpaceParameter in_param, real_t in_value) override;
	virtual real_t space_get_param(RID in_space, PS2DE::SpaceParameter in_param) const override;

	virtual void space_set_debug_contacts(RID in_space, int in_max_contacts) override;
	virtual Vector<Vector2> space_get_contacts(RID in_space) const override;
	virtual int space_get_contact_count(RID in_space) const override;

	// this function only works on physics process, errors and returns null otherwise
	virtual PhysicsDirectSpaceState2D *space_get_direct_state(RID in_space) override;

	/* AREA API */

	virtual RID area_create() override;

	virtual void area_set_space(RID in_area, RID in_space) override;
	virtual RID area_get_space(RID in_area) const override;

	virtual void area_add_shape(RID in_area, RID in_shape, const Transform2D &in_transform = Transform2D(), bool in_disabled = false) override;
	virtual void area_set_shape(RID in_area, int in_shape_idx, RID in_shape) override;
	virtual void area_set_shape_transform(RID in_area, int in_shape_idx, const Transform2D &in_transform) override;

	virtual int area_get_shape_count(RID in_area) const override;
	virtual RID area_get_shape(RID in_area, int in_shape_idx) const override;
	virtual Transform2D area_get_shape_transform(RID in_area, int in_shape_idx) const override;

	virtual void area_set_shape_disabled(RID in_area, int in_shape, bool in_disabled) override;

	virtual void area_remove_shape(RID in_area, int in_shape_idx) override;
	virtual void area_clear_shapes(RID in_area) override;

	virtual void area_attach_object_instance_id(RID in_area, ObjectID in_id_arg) override;
	virtual ObjectID area_get_object_instance_id(RID in_area) const override;

	virtual void area_attach_canvas_instance_id(RID in_area, ObjectID in_id_arg) override;
	virtual ObjectID area_get_canvas_instance_id(RID in_area) const override;

	virtual void area_set_param(RID in_area, PS2DE::AreaParameter in_param, const Variant &in_value) override;
	virtual void area_set_transform(RID in_area, const Transform2D &in_transform) override;

	virtual Variant area_get_param(RID in_area, PS2DE::AreaParameter in_param) const override;
	virtual Transform2D area_get_transform(RID in_area) const override;
	virtual void area_set_monitorable(RID in_area, bool in_monitorable) override;

	virtual void area_set_collision_layer(RID in_area, uint32_t in_layer) override;
	virtual uint32_t area_get_collision_layer(RID in_area) const override;

	virtual void area_set_collision_mask(RID in_area, uint32_t in_mask_arg) override;
	virtual uint32_t area_get_collision_mask(RID in_area) const override;

	virtual void area_set_monitor_callback(RID in_area, const Callable &in_callback) override;
	virtual void area_set_area_monitor_callback(RID in_area, const Callable &in_callback) override;

	virtual void area_set_pickable(RID in_area, bool in_pickable) override;

	/* BODY API */

	// create a body of a given type
	virtual RID body_create() override;

	virtual void body_set_space(RID in_body, RID in_space) override;
	virtual RID body_get_space(RID in_body) const override;

	virtual void body_set_mode(RID in_body, PS2DE::BodyMode in_mode) override;
	virtual PS2DE::BodyMode body_get_mode(RID in_body) const override;

	virtual void body_add_shape(RID in_body, RID in_shape, const Transform2D &in_transform = Transform2D(), bool in_disabled = false) override;
	virtual void body_set_shape(RID in_body, int in_shape_idx, RID in_shape) override;
	virtual void body_set_shape_transform(RID in_body, int in_shape_idx, const Transform2D &in_transform) override;

	virtual int body_get_shape_count(RID in_body) const override;
	virtual RID body_get_shape(RID in_body, int in_shape_idx) const override;
	virtual Transform2D body_get_shape_transform(RID in_body, int in_shape_idx) const override;

	virtual void body_remove_shape(RID in_body, int in_shape_idx) override;
	virtual void body_clear_shapes(RID in_body) override;

	virtual void body_set_shape_disabled(RID in_body, int in_shape_idx, bool in_disabled) override;
	virtual void body_set_shape_as_one_way_collision(RID in_body, int in_shape_idx, bool in_enable, real_t in_margin, const Vector2 &in_direction) override;

	virtual void body_attach_object_instance_id(RID in_body, ObjectID in_id_arg) override;
	virtual ObjectID body_get_object_instance_id(RID in_body) const override;

	virtual void body_attach_canvas_instance_id(RID in_body, ObjectID in_id_arg) override;
	virtual ObjectID body_get_canvas_instance_id(RID in_body) const override;

	virtual void body_set_continuous_collision_detection_mode(RID in_body, PS2DE::CCDMode in_mode) override;
	virtual PS2DE::CCDMode body_get_continuous_collision_detection_mode(RID in_body) const override;

	virtual void body_set_collision_layer(RID in_body, uint32_t in_layer) override;
	virtual uint32_t body_get_collision_layer(RID in_body) const override;

	virtual void body_set_collision_mask(RID in_body, uint32_t in_mask_arg) override;
	virtual uint32_t body_get_collision_mask(RID in_body) const override;

	virtual void body_set_collision_priority(RID in_body, real_t in_priority) override;
	virtual real_t body_get_collision_priority(RID in_body) const override;

	virtual void body_set_param(RID in_body, PS2DE::BodyParameter in_param, const Variant &in_value) override;
	virtual Variant body_get_param(RID in_body, PS2DE::BodyParameter in_param) const override;

	virtual void body_reset_mass_properties(RID in_body) override;

	virtual void body_set_state(RID in_body, PS2DE::BodyState in_state_arg, const Variant &in_variant) override;
	virtual Variant body_get_state(RID in_body, PS2DE::BodyState in_state_arg) const override;

	virtual void body_apply_central_impulse(RID in_body, const Vector2 &in_impulse) override;
	virtual void body_apply_torque_impulse(RID in_body, real_t in_torque) override;
	virtual void body_apply_impulse(RID in_body, const Vector2 &in_impulse, const Vector2 &in_position = Vector2()) override;

	virtual void body_apply_central_force(RID in_body, const Vector2 &in_force) override;
	virtual void body_apply_force(RID in_body, const Vector2 &in_force, const Vector2 &in_position = Vector2()) override;
	virtual void body_apply_torque(RID in_body, real_t in_torque) override;

	virtual void body_add_constant_central_force(RID in_body, const Vector2 &in_force) override;
	virtual void body_add_constant_force(RID in_body, const Vector2 &in_force, const Vector2 &in_position = Vector2()) override;
	virtual void body_add_constant_torque(RID in_body, real_t in_torque) override;

	virtual void body_set_constant_force(RID in_body, const Vector2 &in_force) override;
	virtual Vector2 body_get_constant_force(RID in_body) const override;

	virtual void body_set_constant_torque(RID in_body, real_t in_torque) override;
	virtual real_t body_get_constant_torque(RID in_body) const override;

	virtual void body_set_axis_velocity(RID in_body, const Vector2 &in_axis_velocity) override;

	virtual void body_add_collision_exception(RID in_body, RID in_body_b) override;
	virtual void body_remove_collision_exception(RID in_body, RID in_body_b) override;
	virtual void body_get_collision_exceptions(RID in_body, List<RID> *in_exceptions) override;

	virtual void body_set_contacts_reported_depth_threshold(RID in_body, real_t in_threshold) override;
	virtual real_t body_get_contacts_reported_depth_threshold(RID in_body) const override;

	virtual void body_set_omit_force_integration(RID in_body, bool in_omit) override;
	virtual bool body_is_omitting_force_integration(RID in_body) const override;

	virtual void body_set_max_contacts_reported(RID in_body, int in_contacts) override;
	virtual int body_get_max_contacts_reported(RID in_body) const override;

	virtual void body_set_state_sync_callback(RID in_body, const Callable &in_callable) override;
	virtual void body_set_force_integration_callback(RID in_body, const Callable &in_callable, const Variant &in_udata = Variant()) override;

	virtual bool body_collide_shape(RID in_body, int in_body_shape, RID in_shape, const Transform2D &in_shape_xform, const Vector2 &in_motion, Vector2 *out_results, int in_result_max, int &out_result_count) override;

	virtual void body_set_pickable(RID in_body, bool in_pickable) override;

	virtual bool body_test_motion(RID in_body, const PS2DT::MotionParameters &in_parameters, PS2DT::MotionResult *out_result = nullptr) override;

	// this function only works on physics process, errors and returns null otherwise
	virtual PhysicsDirectBodyState2D *body_get_direct_state(RID in_body) override;

	/* JOINT API */

	virtual RID joint_create() override;

	virtual void joint_clear(RID in_joint) override;

	virtual void joint_set_param(RID in_joint, PS2DE::JointParam in_param, real_t in_value) override;
	virtual real_t joint_get_param(RID in_joint, PS2DE::JointParam in_param) const override;

	virtual void joint_disable_collisions_between_bodies(RID in_joint, const bool in_disabled) override;
	virtual bool joint_is_disabled_collisions_between_bodies(RID in_joint) const override;

	virtual void joint_make_pin(RID in_joint, const Vector2 &in_anchor, RID in_body_a, RID in_body_b = RID()) override;
	virtual void joint_make_groove(RID in_joint, const Vector2 &in_a_groove1, const Vector2 &in_a_groove2, const Vector2 &in_b_anchor, RID in_body_a, RID in_body_b) override;
	virtual void joint_make_damped_spring(RID in_joint, const Vector2 &in_anchor_a, const Vector2 &in_anchor_b, RID in_body_a, RID in_body_b = RID()) override;

	virtual void pin_joint_set_flag(RID in_joint, PS2DE::PinJointFlag p_flag, bool in_enabled) override;
	virtual bool pin_joint_get_flag(RID in_joint, PS2DE::PinJointFlag p_flag) const override;
	virtual void pin_joint_set_param(RID in_joint, PS2DE::PinJointParam in_param, real_t in_value) override;
	virtual real_t pin_joint_get_param(RID in_joint, PS2DE::PinJointParam in_param) const override;
	virtual void damped_spring_joint_set_param(RID in_joint, PS2DE::DampedSpringParam in_param, real_t in_value) override;
	virtual real_t damped_spring_joint_get_param(RID in_joint, PS2DE::DampedSpringParam in_param) const override;

	virtual PS2DE::JointType joint_get_type(RID in_joint) const override;

	/* MISC */

	virtual void free_rid(RID in_rid) override;

	virtual void set_active(bool in_active) override;
	virtual void init() override;
	virtual void step(real_t in_step_arg) override;
	virtual void sync() override;
	virtual void flush_queries() override;
	virtual void end_sync() override;
	virtual void finish() override;

	virtual bool is_flushing_queries() const override { return flushing_queries; }

	int get_process_info(PS2DE::ProcessInfo in_info) override;

	OrblitPhysicsSystem2D(bool in_using_threads = false);
	~OrblitPhysicsSystem2D() {}
};
