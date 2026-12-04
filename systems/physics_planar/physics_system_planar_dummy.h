/**************************************************************************/
/*  physics_system_planar_dummy.h                                             */

#pragma once

#include "systems/physics_planar/direct_states/physics_direct_body_state_planar.h"
#include "systems/physics_planar/direct_states/physics_direct_space_state_planar.h"
#include "systems/physics_planar/physics_system_planar.h"

class PhysicsDirectBodyState2DDummy : public PhysicsDirectBodyState2D {
	ORBLIT_CLASS(PhysicsDirectBodyState2DDummy, PhysicsDirectBodyState2D);

	PhysicsDirectSpaceState2D *space_state_dummy = nullptr;

public:
	virtual Vector2 get_total_gravity() const override { return Vector2(); }
	virtual real_t get_total_linear_damp() const override { return 0; }
	virtual real_t get_total_angular_damp() const override { return 0; }

	virtual Vector2 get_center_of_mass() const override { return Vector2(); }
	virtual Vector2 get_center_of_mass_local() const override { return Vector2(); }
	virtual real_t get_inverse_mass() const override { return 0; }
	virtual real_t get_inverse_inertia() const override { return 0; }

	virtual void set_linear_velocity(const Vector2 &in_velocity) override {}
	virtual Vector2 get_linear_velocity() const override { return Vector2(); }

	virtual void set_angular_velocity(real_t in_velocity) override {}
	virtual real_t get_angular_velocity() const override { return 0; }

	virtual void set_transform(const Transform2D &in_transform) override {}
	virtual Transform2D get_transform() const override { return Transform2D(); }

	virtual Vector2 get_velocity_at_local_position(const Vector2 &in_position) const override { return Vector2(); }

	virtual void apply_central_impulse(const Vector2 &in_impulse) override {}
	virtual void apply_torque_impulse(real_t in_torque) override {}
	virtual void apply_impulse(const Vector2 &in_impulse, const Vector2 &in_position = Vector2()) override {}

	virtual void apply_central_force(const Vector2 &in_force) override {}
	virtual void apply_force(const Vector2 &in_force, const Vector2 &in_position = Vector2()) override {}
	virtual void apply_torque(real_t in_torque) override {}

	virtual void add_constant_central_force(const Vector2 &in_force) override {}
	virtual void add_constant_force(const Vector2 &in_force, const Vector2 &in_position = Vector2()) override {}
	virtual void add_constant_torque(real_t in_torque) override {}

	virtual void set_constant_force(const Vector2 &in_force) override {}
	virtual Vector2 get_constant_force() const override { return Vector2(); }

	virtual void set_constant_torque(real_t in_torque) override {}
	virtual real_t get_constant_torque() const override { return 0; }

	virtual void set_sleep_state(bool in_enable) override {}
	virtual bool is_sleeping() const override { return false; }

	virtual void set_collision_layer(uint32_t in_layer) override {}
	virtual uint32_t get_collision_layer() const override { return 0; }

	virtual void set_collision_mask(uint32_t in_mask_arg) override {}
	virtual uint32_t get_collision_mask() const override { return 0; }

	virtual int get_contact_count() const override { return 0; }

	virtual Vector2 get_contact_local_position(int in_contact_idx) const override { return Vector2(); }
	virtual Vector2 get_contact_local_normal(int in_contact_idx) const override { return Vector2(); }
	virtual int get_contact_local_shape(int in_contact_idx) const override { return 0; }
	virtual Vector2 get_contact_local_velocity_at_position(int in_contact_idx) const override { return Vector2(); }

	virtual RID get_contact_collider(int in_contact_idx) const override { return RID(); }
	virtual Vector2 get_contact_collider_position(int in_contact_idx) const override { return Vector2(); }
	virtual ObjectID get_contact_collider_id(int in_contact_idx) const override { return ObjectID(); }
	virtual Object *get_contact_collider_object(int in_contact_idx) const override { return nullptr; }
	virtual int get_contact_collider_shape(int in_contact_idx) const override { return 0; }
	virtual Vector2 get_contact_collider_velocity_at_position(int in_contact_idx) const override { return Vector2(); }
	virtual Vector2 get_contact_impulse(int in_contact_idx) const override { return Vector2(); }

	virtual real_t get_step() const override { return 0; }
	virtual void integrate_forces() override {}

	virtual RequiredResult<PhysicsDirectSpaceState2D> get_space_state() override { return space_state_dummy; }

	PhysicsDirectBodyState2DDummy(PhysicsDirectSpaceState2D *in_space_state_dummy) {
		space_state_dummy = in_space_state_dummy;
	}
};

class PhysicsDirectSpaceState2DDummy : public PhysicsDirectSpaceState2D {
	ORBLIT_CLASS(PhysicsDirectSpaceState2DDummy, PhysicsDirectSpaceState2D);

public:
	virtual bool intersect_ray(const PS2DT::RayParameters &in_parameters, PS2DT::RayResult &out_result) override { return false; }

	virtual int intersect_point(const PS2DT::PointParameters &in_parameters, PS2DT::ShapeResult *out_results, int in_result_max) override { return 0; }

	virtual int intersect_shape(const PS2DT::ShapeParameters &in_parameters, PS2DT::ShapeResult *out_results, int in_result_max) override { return 0; }
	virtual bool cast_motion(const PS2DT::ShapeParameters &in_parameters, real_t &in_closest_safe, real_t &in_closest_unsafe) override { return false; }
	virtual bool collide_shape(const PS2DT::ShapeParameters &in_parameters, Vector2 *out_results, int in_result_max, int &out_result_count) override { return false; }
	virtual bool rest_info(const PS2DT::ShapeParameters &in_parameters, PS2DT::ShapeRestInfo *out_info_arg) override { return false; }
};

class PhysicsSystem2DDummy : public PhysicsSystem2D {
	ORBLIT_CLASS(PhysicsSystem2DDummy, PhysicsSystem2D);

	PhysicsDirectSpaceState2DDummy *space_state_dummy = nullptr;
	PhysicsDirectBodyState2DDummy *body_state_dummy = nullptr;

public:
	virtual RID world_boundary_shape_create() override { return RID(); }
	virtual RID separation_ray_shape_create() override { return RID(); }
	virtual RID segment_shape_create() override { return RID(); }
	virtual RID circle_shape_create() override { return RID(); }
	virtual RID rectangle_shape_create() override { return RID(); }
	virtual RID capsule_shape_create() override { return RID(); }
	virtual RID convex_polygon_shape_create() override { return RID(); }
	virtual RID concave_polygon_shape_create() override { return RID(); }

	virtual void shape_set_data(RID in_shape, const Variant &in_data_arg) override {}
	virtual void shape_set_custom_solver_bias(RID in_shape, real_t in_bias) override {}

	virtual PS2DE::ShapeType shape_get_type(RID in_shape) const override { return PS2DE::ShapeType::SHAPE_CIRCLE; }
	virtual Variant shape_get_data(RID in_shape) const override { return Variant(); }
	virtual real_t shape_get_custom_solver_bias(RID in_shape) const override { return 0; }

	virtual bool shape_collide(RID in_shape_A, const Transform2D &in_xform_A, const Vector2 &in_motion_A, RID in_shape_B, const Transform2D &in_xform_B, const Vector2 &in_motion_B, Vector2 *out_results, int in_result_max, int &out_result_count) override { return false; }

	/* SPACE API */

	virtual RID space_create() override { return RID(); }
	virtual void space_set_active(RID in_space, bool in_active) override {}
	virtual bool space_is_active(RID in_space) const override { return false; }

	virtual void space_set_param(RID in_space, PS2DE::SpaceParameter in_param, real_t in_value) override {}
	virtual real_t space_get_param(RID in_space, PS2DE::SpaceParameter in_param) const override { return 0; }

	virtual PhysicsDirectSpaceState2D *space_get_direct_state(RID in_space) override { return space_state_dummy; }

	virtual void space_set_debug_contacts(RID in_space, int in_max_contacts) override {}
	virtual Vector<Vector2> space_get_contacts(RID in_space) const override { return Vector<Vector2>(); }
	virtual int space_get_contact_count(RID in_space) const override { return 0; }

	/* AREA API */

	virtual RID area_create() override { return RID(); }

	virtual void area_set_space(RID in_area, RID in_space) override {}
	virtual RID area_get_space(RID in_area) const override { return RID(); }

	virtual void area_add_shape(RID in_area, RID in_shape, const Transform2D &in_transform = Transform2D(), bool in_disabled = false) override {}
	virtual void area_set_shape(RID in_area, int in_shape_idx, RID in_shape) override {}
	virtual void area_set_shape_transform(RID in_area, int in_shape_idx, const Transform2D &in_transform) override {}

	virtual int area_get_shape_count(RID in_area) const override { return 0; }
	virtual RID area_get_shape(RID in_area, int in_shape_idx) const override { return RID(); }
	virtual Transform2D area_get_shape_transform(RID in_area, int in_shape_idx) const override { return Transform2D(); }

	virtual void area_remove_shape(RID in_area, int in_shape_idx) override {}
	virtual void area_clear_shapes(RID in_area) override {}

	virtual void area_set_shape_disabled(RID in_area, int in_shape, bool in_disabled) override {}

	virtual void area_attach_object_instance_id(RID in_area, ObjectID in_id_arg) override {}
	virtual ObjectID area_get_object_instance_id(RID in_area) const override { return ObjectID(); }

	virtual void area_attach_canvas_instance_id(RID in_area, ObjectID in_id_arg) override {}
	virtual ObjectID area_get_canvas_instance_id(RID in_area) const override { return ObjectID(); }

	virtual void area_set_param(RID in_area, PS2DE::AreaParameter in_param, const Variant &in_value) override {}
	virtual void area_set_transform(RID in_area, const Transform2D &in_transform) override {}

	virtual Variant area_get_param(RID in_parea, PS2DE::AreaParameter in_param) const override { return Variant(); }
	virtual Transform2D area_get_transform(RID in_area) const override { return Transform2D(); }

	virtual void area_set_collision_layer(RID in_area, uint32_t in_layer) override {}
	virtual uint32_t area_get_collision_layer(RID in_area) const override { return 0; }

	virtual void area_set_collision_mask(RID in_area, uint32_t in_mask_arg) override {}
	virtual uint32_t area_get_collision_mask(RID in_area) const override { return 0; }

	virtual void area_set_monitorable(RID in_area, bool in_monitorable) override {}
	virtual void area_set_pickable(RID in_area, bool in_pickable) override {}

	virtual void area_set_monitor_callback(RID in_area, const Callable &in_callback) override {}
	virtual void area_set_area_monitor_callback(RID in_area, const Callable &in_callback) override {}

	/* BODY API */

	virtual RID body_create() override { return RID(); }

	virtual void body_set_space(RID in_body, RID in_space) override {}
	virtual RID body_get_space(RID in_body) const override { return RID(); }

	virtual void body_set_mode(RID in_body, PS2DE::BodyMode in_mode) override {}
	virtual PS2DE::BodyMode body_get_mode(RID in_body) const override { return PS2DE::BodyMode::BODY_MODE_STATIC; }

	virtual void body_add_shape(RID in_body, RID in_shape, const Transform2D &in_transform = Transform2D(), bool in_disabled = false) override {}
	virtual void body_set_shape(RID in_body, int in_shape_idx, RID in_shape) override {}
	virtual void body_set_shape_transform(RID in_body, int in_shape_idx, const Transform2D &in_transform) override {}

	virtual int body_get_shape_count(RID in_body) const override { return 0; }
	virtual RID body_get_shape(RID in_body, int in_shape_idx) const override { return RID(); }
	virtual Transform2D body_get_shape_transform(RID in_body, int in_shape_idx) const override { return Transform2D(); }

	virtual void body_set_shape_disabled(RID in_body, int in_shape, bool in_disabled) override {}
	virtual void body_set_shape_as_one_way_collision(RID in_body, int in_shape, bool in_enabled, real_t in_margin = 0, const Vector2 &in_direction = Vector2(0, 1)) override {}

	virtual void body_remove_shape(RID in_body, int in_shape_idx) override {}
	virtual void body_clear_shapes(RID in_body) override {}

	virtual void body_attach_object_instance_id(RID in_body, ObjectID in_id_arg) override {}
	virtual ObjectID body_get_object_instance_id(RID in_body) const override { return ObjectID(); }

	virtual void body_attach_canvas_instance_id(RID in_body, ObjectID in_id_arg) override {}
	virtual ObjectID body_get_canvas_instance_id(RID in_body) const override { return ObjectID(); }

	virtual void body_set_continuous_collision_detection_mode(RID in_body, PS2DE::CCDMode in_mode) override {}
	virtual PS2DE::CCDMode body_get_continuous_collision_detection_mode(RID in_body) const override { return PS2DE::CCDMode::CCD_MODE_DISABLED; }

	virtual void body_set_collision_layer(RID in_body, uint32_t in_layer) override {}
	virtual uint32_t body_get_collision_layer(RID in_body) const override { return 0; }

	virtual void body_set_collision_mask(RID in_body, uint32_t in_mask_arg) override {}
	virtual uint32_t body_get_collision_mask(RID in_body) const override { return 0; }

	virtual void body_set_collision_priority(RID in_body, real_t in_priority) override {}
	virtual real_t body_get_collision_priority(RID in_body) const override { return 0; }

	virtual void body_set_param(RID in_body, PS2DE::BodyParameter in_param, const Variant &in_value) override {}
	virtual Variant body_get_param(RID in_body, PS2DE::BodyParameter in_param) const override { return Variant(); }

	virtual void body_reset_mass_properties(RID in_body) override {}

	virtual void body_set_state(RID in_body, PS2DE::BodyState in_state_arg, const Variant &in_variant) override {}
	virtual Variant body_get_state(RID in_body, PS2DE::BodyState in_state_arg) const override { return Variant(); }

	virtual void body_apply_central_impulse(RID in_body, const Vector2 &in_impulse) override {}
	virtual void body_apply_torque_impulse(RID in_body, real_t in_torque) override {}
	virtual void body_apply_impulse(RID in_body, const Vector2 &in_impulse, const Vector2 &in_position = Vector2()) override {}

	virtual void body_apply_central_force(RID in_body, const Vector2 &in_force) override {}
	virtual void body_apply_force(RID in_body, const Vector2 &in_force, const Vector2 &in_position = Vector2()) override {}
	virtual void body_apply_torque(RID in_body, real_t in_torque) override {}

	virtual void body_add_constant_central_force(RID in_body, const Vector2 &in_force) override {}
	virtual void body_add_constant_force(RID in_body, const Vector2 &in_force, const Vector2 &in_position = Vector2()) override {}
	virtual void body_add_constant_torque(RID in_body, real_t in_torque) override {}

	virtual void body_set_constant_force(RID in_body, const Vector2 &in_force) override {}
	virtual Vector2 body_get_constant_force(RID in_body) const override { return Vector2(); }

	virtual void body_set_constant_torque(RID in_body, real_t in_torque) override {}
	virtual real_t body_get_constant_torque(RID in_body) const override { return 0; }

	virtual void body_set_axis_velocity(RID in_body, const Vector2 &in_axis_velocity) override {}

	virtual void body_add_collision_exception(RID in_body, RID in_body_b) override {}
	virtual void body_remove_collision_exception(RID in_body, RID in_body_b) override {}
	virtual void body_get_collision_exceptions(RID in_body, List<RID> *in_exceptions) override {}

	virtual void body_set_max_contacts_reported(RID in_body, int in_contacts) override {}
	virtual int body_get_max_contacts_reported(RID in_body) const override { return 0; }

	virtual void body_set_contacts_reported_depth_threshold(RID in_body, real_t in_threshold) override {}
	virtual real_t body_get_contacts_reported_depth_threshold(RID in_body) const override { return 0; }

	virtual void body_set_omit_force_integration(RID in_body, bool in_omit) override {}
	virtual bool body_is_omitting_force_integration(RID in_body) const override { return false; }

	virtual void body_set_state_sync_callback(RID in_body, const Callable &in_callable) override {}
	virtual void body_set_force_integration_callback(RID in_body, const Callable &in_callable, const Variant &in_udata = Variant()) override {}

	virtual bool body_collide_shape(RID in_body, int in_body_shape, RID in_shape, const Transform2D &in_shape_xform, const Vector2 &in_motion, Vector2 *out_results, int in_result_max, int &out_result_count) override { return false; }

	virtual void body_set_pickable(RID in_body, bool in_pickable) override {}

	virtual PhysicsDirectBodyState2D *body_get_direct_state(RID in_body) override { return body_state_dummy; }

	virtual bool body_test_motion(RID in_body, const PS2DT::MotionParameters &in_parameters, PS2DT::MotionResult *out_result = nullptr) override { return false; }

	/* JOINT API */

	virtual RID joint_create() override { return RID(); }

	virtual void joint_clear(RID in_joint) override {}

	virtual void joint_set_param(RID in_joint, PS2DE::JointParam in_param, real_t in_value) override {}
	virtual real_t joint_get_param(RID in_joint, PS2DE::JointParam in_param) const override { return 0; }

	virtual void joint_disable_collisions_between_bodies(RID in_joint, const bool in_disable) override {}
	virtual bool joint_is_disabled_collisions_between_bodies(RID in_joint) const override { return false; }

	virtual void joint_make_pin(RID in_joint, const Vector2 &in_anchor, RID in_body_a, RID in_body_b = RID()) override {}
	virtual void joint_make_groove(RID in_joint, const Vector2 &in_a_groove1, const Vector2 &in_a_groove2, const Vector2 &in_b_anchor, RID in_body_a, RID in_body_b) override {}
	virtual void joint_make_damped_spring(RID in_joint, const Vector2 &in_anchor_a, const Vector2 &in_anchor_b, RID in_body_a, RID in_body_b = RID()) override {}

	virtual void pin_joint_set_param(RID in_joint, PS2DE::PinJointParam in_param, real_t in_value) override {}
	virtual real_t pin_joint_get_param(RID in_joint, PS2DE::PinJointParam in_param) const override { return 0; }

	virtual void pin_joint_set_flag(RID in_joint, PS2DE::PinJointFlag p_flag, bool in_enabled) override {}
	virtual bool pin_joint_get_flag(RID in_joint, PS2DE::PinJointFlag p_flag) const override { return false; }

	virtual void damped_spring_joint_set_param(RID in_joint, PS2DE::DampedSpringParam in_param, real_t in_value) override {}
	virtual real_t damped_spring_joint_get_param(RID in_joint, PS2DE::DampedSpringParam in_param) const override { return 0; }

	virtual PS2DE::JointType joint_get_type(RID in_joint) const override { return PS2DE::JointType::JOINT_TYPE_PIN; }

	/* MISC */

	virtual void free_rid(RID in_rid) override {}

	virtual void set_active(bool in_active) override {}
	virtual void init() override {
		space_state_dummy = heap_new(PhysicsDirectSpaceState2DDummy);
		body_state_dummy = heap_new(PhysicsDirectBodyState2DDummy(space_state_dummy));
	}
	virtual void step(real_t in_step_arg) override {}
	virtual void sync() override {}
	virtual void flush_queries() override {}
	virtual void end_sync() override {}
	virtual void finish() override {
		heap_delete(body_state_dummy);
		heap_delete(space_state_dummy);
	}

	virtual bool is_flushing_queries() const override { return false; }

	virtual int get_process_info(PS2DE::ProcessInfo in_info) override { return 0; }
};
