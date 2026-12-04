/**************************************************************************/
/*  physics_system_spatial_dummy.h                                             */

#pragma once

#include "systems/physics_spatial/physics_system_spatial.h"

class PhysicsDirectBodyState3DDummy : public PhysicsDirectBodyState3D {
	ORBLIT_CLASS(PhysicsDirectBodyState3DDummy, PhysicsDirectBodyState3D);

	PhysicsDirectSpaceState3D *space_state_dummy = nullptr;

public:
	virtual Vector3 get_total_gravity() const override { return Vector3(); }
	virtual real_t get_total_angular_damp() const override { return 0; }
	virtual real_t get_total_linear_damp() const override { return 0; }

	virtual Vector3 get_center_of_mass() const override { return Vector3(); }
	virtual Vector3 get_center_of_mass_local() const override { return Vector3(); }
	virtual Basis get_principal_inertia_axes() const override { return Basis(); }
	virtual real_t get_inverse_mass() const override { return 0; }
	virtual Vector3 get_inverse_inertia() const override { return Vector3(); }
	virtual Basis get_inverse_inertia_tensor() const override { return Basis(); }

	virtual void set_linear_velocity(const Vector3 &in_velocity) override {}
	virtual Vector3 get_linear_velocity() const override { return Vector3(); }

	virtual void set_angular_velocity(const Vector3 &in_velocity) override {}
	virtual Vector3 get_angular_velocity() const override { return Vector3(); }

	virtual void set_transform(const Transform3D &in_transform) override {}
	virtual Transform3D get_transform() const override { return Transform3D(); }

	virtual Vector3 get_velocity_at_local_position(const Vector3 &in_position) const override { return Vector3(); }

	virtual void apply_central_impulse(const Vector3 &in_impulse) override {}
	virtual void apply_impulse(const Vector3 &in_impulse, const Vector3 &in_position = Vector3()) override {}
	virtual void apply_torque_impulse(const Vector3 &in_impulse) override {}

	virtual void apply_central_force(const Vector3 &in_force) override {}
	virtual void apply_force(const Vector3 &in_force, const Vector3 &in_position = Vector3()) override {}
	virtual void apply_torque(const Vector3 &in_torque) override {}

	virtual void add_constant_central_force(const Vector3 &in_force) override {}
	virtual void add_constant_force(const Vector3 &in_force, const Vector3 &in_position = Vector3()) override {}
	virtual void add_constant_torque(const Vector3 &in_torque) override {}

	virtual void set_constant_force(const Vector3 &in_force) override {}
	virtual Vector3 get_constant_force() const override { return Vector3(); }

	virtual void set_constant_torque(const Vector3 &in_torque) override {}
	virtual Vector3 get_constant_torque() const override { return Vector3(); }

	virtual void set_sleep_state(bool in_sleep) override {}
	virtual bool is_sleeping() const override { return false; }

	virtual void set_collision_layer(uint32_t in_layer) override {}
	virtual uint32_t get_collision_layer() const override { return 0; }

	virtual void set_collision_mask(uint32_t in_mask_arg) override {}
	virtual uint32_t get_collision_mask() const override { return 0; }

	virtual int get_contact_count() const override { return 0; }

	virtual Vector3 get_contact_local_position(int in_contact_idx) const override { return Vector3(); }
	virtual Vector3 get_contact_local_normal(int in_contact_idx) const override { return Vector3(); }
	virtual Vector3 get_contact_impulse(int in_contact_idx) const override { return Vector3(); }
	virtual int get_contact_local_shape(int in_contact_idx) const override { return 0; }
	virtual Vector3 get_contact_local_velocity_at_position(int in_contact_idx) const override { return Vector3(); }

	virtual RID get_contact_collider(int in_contact_idx) const override { return RID(); }
	virtual Vector3 get_contact_collider_position(int in_contact_idx) const override { return Vector3(); }
	virtual ObjectID get_contact_collider_id(int in_contact_idx) const override { return ObjectID(); }
	virtual Object *get_contact_collider_object(int in_contact_idx) const override { return nullptr; }
	virtual int get_contact_collider_shape(int in_contact_idx) const override { return 0; }
	virtual Vector3 get_contact_collider_velocity_at_position(int in_contact_idx) const override { return Vector3(); }

	virtual real_t get_step() const override { return 0; }
	virtual void integrate_forces() override {}

	virtual RequiredResult<PhysicsDirectSpaceState3D> get_space_state() override { return space_state_dummy; }

	PhysicsDirectBodyState3DDummy(PhysicsDirectSpaceState3D *in_space_state_dummy) {
		space_state_dummy = in_space_state_dummy;
	}
};

class PhysicsDirectSpaceState3DDummy : public PhysicsDirectSpaceState3D {
	ORBLIT_CLASS(PhysicsDirectSpaceState3DDummy, PhysicsDirectSpaceState3D);

public:
	virtual bool intersect_ray(const PS3DT::RayParameters &in_parameters, PS3DT::RayResult &out_result) override { return false; }

	virtual int intersect_point(const PS3DT::PointParameters &in_parameters, PS3DT::ShapeResult *out_results, int in_result_max) override { return 0; }

	virtual int intersect_shape(const PS3DT::ShapeParameters &in_parameters, PS3DT::ShapeResult *out_results, int in_result_max) override { return 0; }
	virtual bool cast_motion(const PS3DT::ShapeParameters &in_parameters, real_t &in_closest_safe, real_t &in_closest_unsafe, PS3DT::ShapeRestInfo *out_info_arg = nullptr) override { return false; }
	virtual bool collide_shape(const PS3DT::ShapeParameters &in_parameters, Vector3 *out_results, int in_result_max, int &out_result_count) override { return false; }
	virtual bool rest_info(const PS3DT::ShapeParameters &in_parameters, PS3DT::ShapeRestInfo *out_info_arg) override { return false; }

	virtual Vector3 get_closest_point_to_object_volume(RID in_object, const Vector3 in_point) const override { return Vector3(); }
};

class PhysicsSystem3DDummy : public PhysicsSystem3D {
	ORBLIT_CLASS(PhysicsSystem3DDummy, PhysicsSystem3D);

	PhysicsDirectBodyState3DDummy *body_state_dummy = nullptr;
	PhysicsDirectSpaceState3DDummy *space_state_dummy = nullptr;

public:
	virtual RID world_boundary_shape_create() override { return RID(); }
	virtual RID separation_ray_shape_create() override { return RID(); }
	virtual RID sphere_shape_create() override { return RID(); }
	virtual RID box_shape_create() override { return RID(); }
	virtual RID capsule_shape_create() override { return RID(); }
	virtual RID cylinder_shape_create() override { return RID(); }
	virtual RID convex_polygon_shape_create() override { return RID(); }
	virtual RID concave_polygon_shape_create() override { return RID(); }
	virtual RID heightmap_shape_create() override { return RID(); }
	virtual RID custom_shape_create() override { return RID(); }

	virtual void shape_set_data(RID in_shape, const Variant &in_data_arg) override {}
	virtual void shape_set_custom_solver_bias(RID in_shape, real_t in_bias) override {}

	virtual PS3DE::ShapeType shape_get_type(RID in_shape) const override { return PS3DE::SHAPE_SPHERE; }
	virtual Variant shape_get_data(RID in_shape) const override { return Variant(); }

	virtual void shape_set_margin(RID in_shape, real_t in_margin) override {}
	virtual real_t shape_get_margin(RID in_shape) const override { return 0; }

	virtual real_t shape_get_custom_solver_bias(RID in_shape) const override { return 0; }

	/* SPACE API */

	virtual RID space_create() override { return RID(); }
	virtual void space_set_active(RID in_space, bool in_active) override {}
	virtual bool space_is_active(RID in_space) const override { return false; }

	virtual void space_set_param(RID in_space, PS3DE::SpaceParameter in_param, real_t in_value) override {}
	virtual real_t space_get_param(RID in_space, PS3DE::SpaceParameter in_param) const override { return 0; }

	virtual PhysicsDirectSpaceState3D *space_get_direct_state(RID in_space) override { return space_state_dummy; }

	virtual void space_set_debug_contacts(RID in_space, int in_max_contacts) override {}
	virtual Vector<Vector3> space_get_contacts(RID in_space) const override { return Vector<Vector3>(); }
	virtual int space_get_contact_count(RID in_space) const override { return 0; }

	/* AREA API */

	virtual RID area_create() override { return RID(); }

	virtual void area_set_space(RID in_area, RID in_space) override {}
	virtual RID area_get_space(RID in_area) const override { return RID(); }

	virtual void area_add_shape(RID in_area, RID in_shape, const Transform3D &in_transform = Transform3D(), bool in_disabled = false) override {}
	virtual void area_set_shape(RID in_area, int in_shape_idx, RID in_shape) override {}
	virtual void area_set_shape_transform(RID in_area, int in_shape_idx, const Transform3D &in_transform) override {}

	virtual int area_get_shape_count(RID in_area) const override { return 0; }
	virtual RID area_get_shape(RID in_area, int in_shape_idx) const override { return RID(); }
	virtual Transform3D area_get_shape_transform(RID in_area, int in_shape_idx) const override { return Transform3D(); }

	virtual void area_remove_shape(RID in_area, int in_shape_idx) override {}
	virtual void area_clear_shapes(RID in_area) override {}

	virtual void area_set_shape_disabled(RID in_area, int in_shape_idx, bool in_disabled) override {}

	virtual void area_attach_object_instance_id(RID in_area, ObjectID in_id_arg) override {}
	virtual ObjectID area_get_object_instance_id(RID in_area) const override { return ObjectID(); }

	virtual void area_set_param(RID in_area, PS3DE::AreaParameter in_param, const Variant &in_value) override {}
	virtual void area_set_transform(RID in_area, const Transform3D &in_transform) override {}

	virtual Variant area_get_param(RID in_parea, PS3DE::AreaParameter in_param) const override { return Variant(); }
	virtual Transform3D area_get_transform(RID in_area) const override { return Transform3D(); }

	virtual void area_set_collision_layer(RID in_area, uint32_t in_layer) override {}
	virtual uint32_t area_get_collision_layer(RID in_area) const override { return 0; }

	virtual void area_set_collision_mask(RID in_area, uint32_t in_mask_arg) override {}
	virtual uint32_t area_get_collision_mask(RID in_area) const override { return 0; }

	virtual void area_set_monitorable(RID in_area, bool in_monitorable) override {}

	virtual void area_set_monitor_callback(RID in_area, const Callable &in_callback) override {}
	virtual void area_set_area_monitor_callback(RID in_area, const Callable &in_callback) override {}

	virtual void area_set_ray_pickable(RID in_area, bool in_enable) override {}

	/* BODY API */

	virtual RID body_create() override { return RID(); }

	virtual void body_set_space(RID in_body, RID in_space) override {}
	virtual RID body_get_space(RID in_body) const override { return RID(); }

	virtual void body_set_mode(RID in_body, PS3DE::BodyMode in_mode) override {}
	virtual PS3DE::BodyMode body_get_mode(RID in_body) const override { return PS3DE::BodyMode::BODY_MODE_STATIC; }

	virtual void body_add_shape(RID in_body, RID in_shape, const Transform3D &in_transform = Transform3D(), bool in_disabled = false) override {}
	virtual void body_set_shape(RID in_body, int in_shape_idx, RID in_shape) override {}
	virtual void body_set_shape_transform(RID in_body, int in_shape_idx, const Transform3D &in_transform) override {}

	virtual int body_get_shape_count(RID in_body) const override { return 0; }
	virtual RID body_get_shape(RID in_body, int in_shape_idx) const override { return RID(); }
	virtual Transform3D body_get_shape_transform(RID in_body, int in_shape_idx) const override { return Transform3D(); }

	virtual void body_remove_shape(RID in_body, int in_shape_idx) override {}
	virtual void body_clear_shapes(RID in_body) override {}

	virtual void body_set_shape_disabled(RID in_body, int in_shape_idx, bool in_disabled) override {}

	virtual void body_attach_object_instance_id(RID in_body, ObjectID in_id_arg) override {}
	virtual ObjectID body_get_object_instance_id(RID in_body) const override { return ObjectID(); }

	virtual void body_set_enable_continuous_collision_detection(RID in_body, bool in_enable) override {}
	virtual bool body_is_continuous_collision_detection_enabled(RID in_body) const override { return false; }

	virtual void body_set_collision_layer(RID in_body, uint32_t in_layer) override {}
	virtual uint32_t body_get_collision_layer(RID in_body) const override { return 0; }

	virtual void body_set_collision_mask(RID in_body, uint32_t in_mask_arg) override {}
	virtual uint32_t body_get_collision_mask(RID in_body) const override { return 0; }

	virtual void body_set_collision_priority(RID in_body, real_t in_priority) override {}
	virtual real_t body_get_collision_priority(RID in_body) const override { return 0; }

	virtual void body_set_user_flags(RID in_body, uint32_t in_flags_arg) override {}
	virtual uint32_t body_get_user_flags(RID in_body) const override { return 0; }

	virtual void body_set_param(RID in_body, PS3DE::BodyParameter in_param, const Variant &in_value) override {}
	virtual Variant body_get_param(RID in_body, PS3DE::BodyParameter in_param) const override { return Variant(); }

	virtual void body_reset_mass_properties(RID in_body) override {}

	virtual void body_set_state(RID in_body, PS3DE::BodyState in_state_arg, const Variant &in_variant) override {}
	virtual Variant body_get_state(RID in_body, PS3DE::BodyState in_state_arg) const override { return Variant(); }

	virtual void body_apply_central_impulse(RID in_body, const Vector3 &in_impulse) override {}
	virtual void body_apply_impulse(RID in_body, const Vector3 &in_impulse, const Vector3 &in_position = Vector3()) override {}
	virtual void body_apply_torque_impulse(RID in_body, const Vector3 &in_impulse) override {}

	virtual void body_apply_central_force(RID in_body, const Vector3 &in_force) override {}
	virtual void body_apply_force(RID in_body, const Vector3 &in_force, const Vector3 &in_position = Vector3()) override {}
	virtual void body_apply_torque(RID in_body, const Vector3 &in_torque) override {}

	virtual void body_add_constant_central_force(RID in_body, const Vector3 &in_force) override {}
	virtual void body_add_constant_force(RID in_body, const Vector3 &in_force, const Vector3 &in_position = Vector3()) override {}
	virtual void body_add_constant_torque(RID in_body, const Vector3 &in_torque) override {}

	virtual void body_set_constant_force(RID in_body, const Vector3 &in_force) override {}
	virtual Vector3 body_get_constant_force(RID in_body) const override { return Vector3(); }

	virtual void body_set_constant_torque(RID in_body, const Vector3 &in_torque) override {}
	virtual Vector3 body_get_constant_torque(RID in_body) const override { return Vector3(); }

	virtual void body_set_axis_velocity(RID in_body, const Vector3 &in_axis_velocity) override {}

	virtual void body_set_axis_lock(RID in_body, PS3DE::BodyAxis in_axis, bool in_lock) override {}
	virtual bool body_is_axis_locked(RID in_body, PS3DE::BodyAxis in_axis) const override { return false; }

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

	virtual void body_set_ray_pickable(RID in_body, bool in_enable) override {}

	virtual PhysicsDirectBodyState3D *body_get_direct_state(RID in_body) override { return body_state_dummy; }

	virtual bool body_test_motion(RID in_body, const PS3DT::MotionParameters &in_parameters, PS3DT::MotionResult *out_result = nullptr) override { return false; }

	/* SOFT BODY */

	virtual RID soft_body_create() override { return RID(); }

	virtual void soft_body_update_rendering_system(RID in_body, RequiredParam<PhysicsSystem3DRenderingSystemHandler> in_rendering_system_handler) override {}

	virtual void soft_body_set_space(RID in_body, RID in_space) override {}
	virtual RID soft_body_get_space(RID in_body) const override { return RID(); }

	virtual void soft_body_set_mesh(RID in_body, RID in_mesh) override {}

	virtual AABB soft_body_get_bounds(RID in_body) const override { return AABB(); }

	virtual void soft_body_set_collision_layer(RID in_body, uint32_t in_layer) override {}
	virtual uint32_t soft_body_get_collision_layer(RID in_body) const override { return 0; }

	virtual void soft_body_set_collision_mask(RID in_body, uint32_t in_mask_arg) override {}
	virtual uint32_t soft_body_get_collision_mask(RID in_body) const override { return 0; }

	virtual void soft_body_add_collision_exception(RID in_body, RID in_body_b) override {}
	virtual void soft_body_remove_collision_exception(RID in_body, RID in_body_b) override {}
	virtual void soft_body_get_collision_exceptions(RID in_body, List<RID> *in_exceptions) override {}

	virtual void soft_body_set_state(RID in_body, PS3DE::BodyState in_state_arg, const Variant &in_variant) override {}
	virtual Variant soft_body_get_state(RID in_body, PS3DE::BodyState in_state_arg) const override { return Variant(); }

	virtual void soft_body_set_transform(RID in_body, const Transform3D &in_transform) override {}

	virtual void soft_body_set_ray_pickable(RID in_body, bool in_enable) override {}

	virtual void soft_body_set_simulation_precision(RID in_body, int in_simulation_precision) override {}
	virtual int soft_body_get_simulation_precision(RID in_body) const override { return 0; }

	virtual void soft_body_set_total_mass(RID in_body, real_t in_total_mass) override {}
	virtual real_t soft_body_get_total_mass(RID in_body) const override { return 0; }

	virtual void soft_body_set_linear_stiffness(RID in_body, real_t in_stiffness) override {}
	virtual real_t soft_body_get_linear_stiffness(RID in_body) const override { return 0; }

	virtual void soft_body_set_shrinking_factor(RID in_body, real_t in_shrinking_factor) override {}
	virtual real_t soft_body_get_shrinking_factor(RID in_body) const override { return 0; }

	virtual void soft_body_set_pressure_coefficient(RID in_body, real_t in_pressure_coefficient) override {}
	virtual real_t soft_body_get_pressure_coefficient(RID in_body) const override { return 0; }

	virtual void soft_body_set_damping_coefficient(RID in_body, real_t in_damping_coefficient) override {}
	virtual real_t soft_body_get_damping_coefficient(RID in_body) const override { return 0; }

	virtual void soft_body_set_drag_coefficient(RID in_body, real_t in_drag_coefficient) override {}
	virtual real_t soft_body_get_drag_coefficient(RID in_body) const override { return 0; }

	virtual void soft_body_move_point(RID in_body, int in_point_index, const Vector3 &in_global_position) override {}
	virtual Vector3 soft_body_get_point_global_position(RID in_body, int in_point_index) const override { return Vector3(); }

	virtual void soft_body_remove_all_pinned_points(RID in_body) override {}
	virtual void soft_body_pin_point(RID in_body, int in_point_index, bool in_pin) override {}
	virtual bool soft_body_is_point_pinned(RID in_body, int in_point_index) const override { return false; }

	virtual void soft_body_apply_point_impulse(RID in_body, int in_point_index, const Vector3 &in_impulse) override {}
	virtual void soft_body_apply_point_force(RID in_body, int in_point_index, const Vector3 &in_force) override {}
	virtual void soft_body_apply_central_impulse(RID in_body, const Vector3 &in_impulse) override {}
	virtual void soft_body_apply_central_force(RID in_body, const Vector3 &in_force) override {}

	/* JOINT API */

	virtual RID joint_create() override { return RID(); }

	virtual void joint_clear(RID in_joint) override {}

	virtual PS3DE::JointType joint_get_type(RID in_joint) const override { return PS3DE::JointType::JOINT_TYPE_PIN; }

	virtual void joint_set_solver_priority(RID in_joint, int in_priority) override {}
	virtual int joint_get_solver_priority(RID in_joint) const override { return 0; }

	virtual void joint_disable_collisions_between_bodies(RID in_joint, bool in_disable) override {}
	virtual bool joint_is_disabled_collisions_between_bodies(RID in_joint) const override { return false; }

	virtual void joint_make_pin(RID in_joint, RID in_body_A, const Vector3 &in_local_A, RID in_body_B, const Vector3 &in_local_B) override {}

	virtual void pin_joint_set_param(RID in_joint, PS3DE::PinJointParam in_param, real_t in_value) override {}
	virtual real_t pin_joint_get_param(RID in_joint, PS3DE::PinJointParam in_param) const override { return 0; }

	virtual void pin_joint_set_local_a(RID in_joint, const Vector3 &in_A) override {}
	virtual Vector3 pin_joint_get_local_a(RID in_joint) const override { return Vector3(); }

	virtual void pin_joint_set_local_b(RID in_joint, const Vector3 &in_B) override {}
	virtual Vector3 pin_joint_get_local_b(RID in_joint) const override { return Vector3(); }

	virtual void joint_make_hinge(RID in_joint, RID in_body_A, const Transform3D &in_hinge_A, RID in_body_B, const Transform3D &in_hinge_B) override {}
	virtual void joint_make_hinge_simple(RID in_joint, RID in_body_A, const Vector3 &in_pivot_A, const Vector3 &in_axis_A, RID in_body_B, const Vector3 &in_pivot_B, const Vector3 &in_axis_B) override {}

	virtual void hinge_joint_set_param(RID in_joint, PS3DE::HingeJointParam in_param, real_t in_value) override {}
	virtual real_t hinge_joint_get_param(RID in_joint, PS3DE::HingeJointParam in_param) const override { return 0; }

	virtual void hinge_joint_set_flag(RID in_joint, PS3DE::HingeJointFlag p_flag, bool in_enabled) override {}
	virtual bool hinge_joint_get_flag(RID in_joint, PS3DE::HingeJointFlag p_flag) const override { return false; }

	virtual void joint_make_slider(RID in_joint, RID in_body_A, const Transform3D &in_local_frame_A, RID in_body_B, const Transform3D &in_local_frame_B) override {}

	virtual void slider_joint_set_param(RID in_joint, PS3DE::SliderJointParam in_param, real_t in_value) override {}
	virtual real_t slider_joint_get_param(RID in_joint, PS3DE::SliderJointParam in_param) const override { return 0; }

	virtual void joint_make_cone_twist(RID in_joint, RID in_body_A, const Transform3D &in_local_frame_A, RID in_body_B, const Transform3D &in_local_frame_B) override {}

	virtual void cone_twist_joint_set_param(RID in_joint, PS3DE::ConeTwistJointParam in_param, real_t in_value) override {}
	virtual real_t cone_twist_joint_get_param(RID in_joint, PS3DE::ConeTwistJointParam in_param) const override { return 0; }

	virtual void joint_make_generic_6dof(RID in_joint, RID in_body_A, const Transform3D &in_local_frame_A, RID in_body_B, const Transform3D &in_local_frame_B) override {}

	virtual void generic_6dof_joint_set_param(RID in_joint, Vector3::Axis, PS3DE::G6DOFJointAxisParam in_param, real_t in_value) override {}
	virtual real_t generic_6dof_joint_get_param(RID in_joint, Vector3::Axis, PS3DE::G6DOFJointAxisParam in_param) const override { return 0; }

	virtual void generic_6dof_joint_set_flag(RID in_joint, Vector3::Axis, PS3DE::G6DOFJointAxisFlag p_flag, bool in_enable) override {}
	virtual bool generic_6dof_joint_get_flag(RID in_joint, Vector3::Axis, PS3DE::G6DOFJointAxisFlag p_flag) const override { return false; }

	virtual void generic_6dof_joint_set_angular_target_rotation(RID in_joint, const Quaternion &in_target_rotation) override {}
	virtual Quaternion generic_6dof_joint_get_angular_target_rotation(RID in_joint) const override { return Quaternion(); }

	/* MISC */

	virtual void free_rid(RID in_rid) override {}

	virtual void set_active(bool in_active) override {}
	virtual void init() override {
		space_state_dummy = heap_new(PhysicsDirectSpaceState3DDummy);
		body_state_dummy = heap_new(PhysicsDirectBodyState3DDummy(space_state_dummy));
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

	virtual int get_process_info(PS3DE::ProcessInfo in_info) override { return 0; }
};
