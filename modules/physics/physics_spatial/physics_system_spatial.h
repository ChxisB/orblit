/**************************************************************************/
/*  physics_system_spatial.h                                                   */

#pragma once

#include "joint_spatial.h"
#include "shape_spatial.h"
#include "space_spatial.h"
#include "step_spatial.h"

#include "core/containers/rid_owner.h"
#include "systems/physics_spatial/physics_system_spatial.h"

class OrblitPhysicsSystem3D : public PhysicsSystem3D {
	ORBLIT_CLASS(OrblitPhysicsSystem3D, PhysicsSystem3D);

	friend class OrblitPhysicsDirectSpaceState3D;
	bool active = true;

	int island_count = 0;
	int active_objects = 0;
	int collision_pairs = 0;

	bool using_threads = false;
	bool doing_sync = false;
	bool flushing_queries = false;

	OrblitStep3D *stepper = nullptr;
	HashSet<OrblitSpace3D *> active_spaces;

	mutable RID_PtrOwner<OrblitShape3D, true> shape_owner;
	mutable RID_PtrOwner<OrblitSpace3D, true> space_owner;
	mutable RID_PtrOwner<OrblitArea3D, true> area_owner;
	mutable RID_PtrOwner<OrblitBody3D, true> body_owner{ 65536, 1048576 };
	mutable RID_PtrOwner<OrblitSoftBody3D, true> soft_body_owner;
	mutable RID_PtrOwner<OrblitJoint3D, true> joint_owner;

	//void _clear_query(QuerySW *in_query);
	friend class OrblitCollisionObject3D;
	SelfList<OrblitCollisionObject3D>::List pending_shape_update_list;
	void _update_shapes();

	static OrblitPhysicsSystem3D *orblit_singleton;
	// The system that was current when this one was made. A test builds a second system next to the global one.
	OrblitPhysicsSystem3D *previous_singleton = nullptr;

public:
	struct CollCbkData {
		int max;
		int amount;
		Vector3 *ptr = nullptr;
	};

	static void _shape_col_cbk(const Vector3 &in_point_A, int in_index_A, const Vector3 &in_point_B, int in_index_B, const Vector3 &normal, void *in_userdata);

	virtual RID world_boundary_shape_create() override;
	virtual RID separation_ray_shape_create() override;
	virtual RID sphere_shape_create() override;
	virtual RID box_shape_create() override;
	virtual RID capsule_shape_create() override;
	virtual RID cylinder_shape_create() override;
	virtual RID convex_polygon_shape_create() override;
	virtual RID concave_polygon_shape_create() override;
	virtual RID heightmap_shape_create() override;
	virtual RID custom_shape_create() override;

	virtual void shape_set_data(RID in_shape, const Variant &in_data_arg) override;
	virtual void shape_set_custom_solver_bias(RID in_shape, real_t in_bias) override;

	virtual PS3DE::ShapeType shape_get_type(RID in_shape) const override;
	virtual Variant shape_get_data(RID in_shape) const override;

	virtual void shape_set_margin(RID in_shape, real_t in_margin) override;
	virtual real_t shape_get_margin(RID in_shape) const override;

	virtual real_t shape_get_custom_solver_bias(RID in_shape) const override;

	/* SPACE API */

	virtual RID space_create() override;
	virtual void space_set_active(RID in_space, bool in_active) override;
	virtual bool space_is_active(RID in_space) const override;

	virtual void space_set_param(RID in_space, PS3DE::SpaceParameter in_param, real_t in_value) override;
	virtual real_t space_get_param(RID in_space, PS3DE::SpaceParameter in_param) const override;

	// this function only works on physics process, errors and returns null otherwise
	virtual PhysicsDirectSpaceState3D *space_get_direct_state(RID in_space) override;

	virtual void space_set_debug_contacts(RID in_space, int in_max_contacts) override;
	virtual Vector<Vector3> space_get_contacts(RID in_space) const override;
	virtual int space_get_contact_count(RID in_space) const override;

	/* AREA API */

	virtual RID area_create() override;

	virtual void area_set_space(RID in_area, RID in_space) override;
	virtual RID area_get_space(RID in_area) const override;

	virtual void area_add_shape(RID in_area, RID in_shape, const Transform3D &in_transform = Transform3D(), bool in_disabled = false) override;
	virtual void area_set_shape(RID in_area, int in_shape_idx, RID in_shape) override;
	virtual void area_set_shape_transform(RID in_area, int in_shape_idx, const Transform3D &in_transform) override;

	virtual int area_get_shape_count(RID in_area) const override;
	virtual RID area_get_shape(RID in_area, int in_shape_idx) const override;
	virtual Transform3D area_get_shape_transform(RID in_area, int in_shape_idx) const override;

	virtual void area_remove_shape(RID in_area, int in_shape_idx) override;
	virtual void area_clear_shapes(RID in_area) override;

	virtual void area_set_shape_disabled(RID in_area, int in_shape_idx, bool in_disabled) override;

	virtual void area_attach_object_instance_id(RID in_area, ObjectID in_id_arg) override;
	virtual ObjectID area_get_object_instance_id(RID in_area) const override;

	virtual void area_set_param(RID in_area, PS3DE::AreaParameter in_param, const Variant &in_value) override;
	virtual void area_set_transform(RID in_area, const Transform3D &in_transform) override;

	virtual Variant area_get_param(RID in_area, PS3DE::AreaParameter in_param) const override;
	virtual Transform3D area_get_transform(RID in_area) const override;

	virtual void area_set_ray_pickable(RID in_area, bool in_enable) override;

	virtual void area_set_collision_layer(RID in_area, uint32_t in_layer) override;
	virtual uint32_t area_get_collision_layer(RID in_area) const override;

	virtual void area_set_collision_mask(RID in_area, uint32_t in_mask_arg) override;
	virtual uint32_t area_get_collision_mask(RID in_area) const override;

	virtual void area_set_monitorable(RID in_area, bool in_monitorable) override;

	virtual void area_set_monitor_callback(RID in_area, const Callable &in_callback) override;
	virtual void area_set_area_monitor_callback(RID in_area, const Callable &in_callback) override;

	/* BODY API */

	// create a body of a given type
	virtual RID body_create() override;

	virtual void body_set_space(RID in_body, RID in_space) override;
	virtual RID body_get_space(RID in_body) const override;

	virtual void body_set_mode(RID in_body, PS3DE::BodyMode in_mode) override;
	virtual PS3DE::BodyMode body_get_mode(RID in_body) const override;

	virtual void body_add_shape(RID in_body, RID in_shape, const Transform3D &in_transform = Transform3D(), bool in_disabled = false) override;
	virtual void body_set_shape(RID in_body, int in_shape_idx, RID in_shape) override;
	virtual void body_set_shape_transform(RID in_body, int in_shape_idx, const Transform3D &in_transform) override;

	virtual int body_get_shape_count(RID in_body) const override;
	virtual RID body_get_shape(RID in_body, int in_shape_idx) const override;
	virtual Transform3D body_get_shape_transform(RID in_body, int in_shape_idx) const override;

	virtual void body_set_shape_disabled(RID in_body, int in_shape_idx, bool in_disabled) override;

	virtual void body_remove_shape(RID in_body, int in_shape_idx) override;
	virtual void body_clear_shapes(RID in_body) override;

	virtual void body_attach_object_instance_id(RID in_body, ObjectID in_id_arg) override;
	virtual ObjectID body_get_object_instance_id(RID in_body) const override;

	virtual void body_set_enable_continuous_collision_detection(RID in_body, bool in_enable) override;
	virtual bool body_is_continuous_collision_detection_enabled(RID in_body) const override;

	virtual void body_set_collision_layer(RID in_body, uint32_t in_layer) override;
	virtual uint32_t body_get_collision_layer(RID in_body) const override;

	virtual void body_set_collision_mask(RID in_body, uint32_t in_mask_arg) override;
	virtual uint32_t body_get_collision_mask(RID in_body) const override;

	virtual void body_set_collision_priority(RID in_body, real_t in_priority) override;
	virtual real_t body_get_collision_priority(RID in_body) const override;

	virtual void body_set_user_flags(RID in_body, uint32_t in_flags_arg) override;
	virtual uint32_t body_get_user_flags(RID in_body) const override;

	virtual void body_set_param(RID in_body, PS3DE::BodyParameter in_param, const Variant &in_value) override;
	virtual Variant body_get_param(RID in_body, PS3DE::BodyParameter in_param) const override;

	virtual void body_reset_mass_properties(RID in_body) override;

	virtual void body_set_state(RID in_body, PS3DE::BodyState in_state_arg, const Variant &in_variant) override;
	virtual Variant body_get_state(RID in_body, PS3DE::BodyState in_state_arg) const override;

	virtual void body_apply_central_impulse(RID in_body, const Vector3 &in_impulse) override;
	virtual void body_apply_impulse(RID in_body, const Vector3 &in_impulse, const Vector3 &in_position = Vector3()) override;
	virtual void body_apply_torque_impulse(RID in_body, const Vector3 &in_impulse) override;

	virtual void soft_body_apply_point_impulse(RID in_body, int in_point_index, const Vector3 &in_impulse) override;
	virtual void soft_body_apply_point_force(RID in_body, int in_point_index, const Vector3 &in_force) override;
	virtual void soft_body_apply_central_impulse(RID in_body, const Vector3 &in_impulse) override;
	virtual void soft_body_apply_central_force(RID in_body, const Vector3 &in_force) override;

	virtual void body_apply_central_force(RID in_body, const Vector3 &in_force) override;
	virtual void body_apply_force(RID in_body, const Vector3 &in_force, const Vector3 &in_position = Vector3()) override;
	virtual void body_apply_torque(RID in_body, const Vector3 &in_torque) override;

	virtual void body_add_constant_central_force(RID in_body, const Vector3 &in_force) override;
	virtual void body_add_constant_force(RID in_body, const Vector3 &in_force, const Vector3 &in_position = Vector3()) override;
	virtual void body_add_constant_torque(RID in_body, const Vector3 &in_torque) override;

	virtual void body_set_constant_force(RID in_body, const Vector3 &in_force) override;
	virtual Vector3 body_get_constant_force(RID in_body) const override;

	virtual void body_set_constant_torque(RID in_body, const Vector3 &in_torque) override;
	virtual Vector3 body_get_constant_torque(RID in_body) const override;

	virtual void body_set_axis_velocity(RID in_body, const Vector3 &in_axis_velocity) override;

	virtual void body_set_axis_lock(RID in_body, PS3DE::BodyAxis in_axis, bool in_lock) override;
	virtual bool body_is_axis_locked(RID in_body, PS3DE::BodyAxis in_axis) const override;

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

	virtual void body_set_ray_pickable(RID in_body, bool in_enable) override;

	virtual bool body_test_motion(RID in_body, const PS3DT::MotionParameters &in_parameters, PS3DT::MotionResult *out_result = nullptr) override;

	// this function only works on physics process, errors and returns null otherwise
	virtual PhysicsDirectBodyState3D *body_get_direct_state(RID in_body) override;

	/* SOFT BODY */

	virtual RID soft_body_create() override;

	virtual void soft_body_update_rendering_system(RID in_body, RequiredParam<PhysicsSystem3DRenderingSystemHandler> in_rendering_system_handler) override;

	virtual void soft_body_set_space(RID in_body, RID in_space) override;
	virtual RID soft_body_get_space(RID in_body) const override;

	virtual void soft_body_set_collision_layer(RID in_body, uint32_t in_layer) override;
	virtual uint32_t soft_body_get_collision_layer(RID in_body) const override;

	virtual void soft_body_set_collision_mask(RID in_body, uint32_t in_mask_arg) override;
	virtual uint32_t soft_body_get_collision_mask(RID in_body) const override;

	virtual void soft_body_add_collision_exception(RID in_body, RID in_body_b) override;
	virtual void soft_body_remove_collision_exception(RID in_body, RID in_body_b) override;
	virtual void soft_body_get_collision_exceptions(RID in_body, List<RID> *in_exceptions) override;

	virtual void soft_body_set_state(RID in_body, PS3DE::BodyState in_state_arg, const Variant &in_variant) override;
	virtual Variant soft_body_get_state(RID in_body, PS3DE::BodyState in_state_arg) const override;

	virtual void soft_body_set_transform(RID in_body, const Transform3D &in_transform) override;

	virtual void soft_body_set_ray_pickable(RID in_body, bool in_enable) override;

	virtual void soft_body_set_simulation_precision(RID in_body, int in_simulation_precision) override;
	virtual int soft_body_get_simulation_precision(RID in_body) const override;

	virtual void soft_body_set_total_mass(RID in_body, real_t in_total_mass) override;
	virtual real_t soft_body_get_total_mass(RID in_body) const override;

	virtual void soft_body_set_linear_stiffness(RID in_body, real_t in_stiffness) override;
	virtual real_t soft_body_get_linear_stiffness(RID in_body) const override;

	virtual void soft_body_set_shrinking_factor(RID in_body, real_t in_shrinking_factor) override;
	virtual real_t soft_body_get_shrinking_factor(RID in_body) const override;

	virtual void soft_body_set_pressure_coefficient(RID in_body, real_t in_pressure_coefficient) override;
	virtual real_t soft_body_get_pressure_coefficient(RID in_body) const override;

	virtual void soft_body_set_damping_coefficient(RID in_body, real_t in_damping_coefficient) override;
	virtual real_t soft_body_get_damping_coefficient(RID in_body) const override;

	virtual void soft_body_set_drag_coefficient(RID in_body, real_t in_drag_coefficient) override;
	virtual real_t soft_body_get_drag_coefficient(RID in_body) const override;

	virtual void soft_body_set_mesh(RID in_body, RID in_mesh) override;
	// Not part of PhysicsSystem3D, because a game gives a mesh and only tests give triangles.
	void soft_body_set_trimesh(RID in_body, const Vector<int> &in_indices_arg, const Vector<Vector3> &in_vertices);

	virtual AABB soft_body_get_bounds(RID in_body) const override;

	virtual void soft_body_move_point(RID in_body, int in_point_index, const Vector3 &in_global_position) override;
	virtual Vector3 soft_body_get_point_global_position(RID in_body, int in_point_index) const override;

	virtual void soft_body_remove_all_pinned_points(RID in_body) override;
	virtual void soft_body_pin_point(RID in_body, int in_point_index, bool in_pin) override;
	virtual bool soft_body_is_point_pinned(RID in_body, int in_point_index) const override;

	/* JOINT API */

	virtual RID joint_create() override;

	virtual void joint_clear(RID in_joint) override; //resets type

	virtual void joint_make_pin(RID in_joint, RID in_body_A, const Vector3 &in_local_A, RID in_body_B, const Vector3 &in_local_B) override;

	virtual void pin_joint_set_param(RID in_joint, PS3DE::PinJointParam in_param, real_t in_value) override;
	virtual real_t pin_joint_get_param(RID in_joint, PS3DE::PinJointParam in_param) const override;

	virtual void pin_joint_set_local_a(RID in_joint, const Vector3 &in_A) override;
	virtual Vector3 pin_joint_get_local_a(RID in_joint) const override;

	virtual void pin_joint_set_local_b(RID in_joint, const Vector3 &in_B) override;
	virtual Vector3 pin_joint_get_local_b(RID in_joint) const override;

	virtual void joint_make_hinge(RID in_joint, RID in_body_A, const Transform3D &in_frame_A, RID in_body_B, const Transform3D &in_frame_B) override;
	virtual void joint_make_hinge_simple(RID in_joint, RID in_body_A, const Vector3 &in_pivot_A, const Vector3 &in_axis_A, RID in_body_B, const Vector3 &in_pivot_B, const Vector3 &in_axis_B) override;

	virtual void hinge_joint_set_param(RID in_joint, PS3DE::HingeJointParam in_param, real_t in_value) override;
	virtual real_t hinge_joint_get_param(RID in_joint, PS3DE::HingeJointParam in_param) const override;

	virtual void hinge_joint_set_flag(RID in_joint, PS3DE::HingeJointFlag p_flag, bool in_value) override;
	virtual bool hinge_joint_get_flag(RID in_joint, PS3DE::HingeJointFlag p_flag) const override;

	virtual void joint_make_slider(RID in_joint, RID in_body_A, const Transform3D &in_local_frame_A, RID in_body_B, const Transform3D &in_local_frame_B) override; //reference frame is A

	virtual void slider_joint_set_param(RID in_joint, PS3DE::SliderJointParam in_param, real_t in_value) override;
	virtual real_t slider_joint_get_param(RID in_joint, PS3DE::SliderJointParam in_param) const override;

	virtual void joint_make_cone_twist(RID in_joint, RID in_body_A, const Transform3D &in_local_frame_A, RID in_body_B, const Transform3D &in_local_frame_B) override; //reference frame is A

	virtual void cone_twist_joint_set_param(RID in_joint, PS3DE::ConeTwistJointParam in_param, real_t in_value) override;
	virtual real_t cone_twist_joint_get_param(RID in_joint, PS3DE::ConeTwistJointParam in_param) const override;

	virtual void joint_make_generic_6dof(RID in_joint, RID in_body_A, const Transform3D &in_local_frame_A, RID in_body_B, const Transform3D &in_local_frame_B) override; //reference frame is A

	virtual void generic_6dof_joint_set_param(RID in_joint, Vector3::Axis, PS3DE::G6DOFJointAxisParam in_param, real_t in_value) override;
	virtual real_t generic_6dof_joint_get_param(RID in_joint, Vector3::Axis, PS3DE::G6DOFJointAxisParam in_param) const override;

	virtual void generic_6dof_joint_set_flag(RID in_joint, Vector3::Axis, PS3DE::G6DOFJointAxisFlag p_flag, bool in_enable) override;
	virtual bool generic_6dof_joint_get_flag(RID in_joint, Vector3::Axis, PS3DE::G6DOFJointAxisFlag p_flag) const override;

	virtual void generic_6dof_joint_set_angular_target_rotation(RID in_joint, const Quaternion &in_target_rotation) override;
	virtual Quaternion generic_6dof_joint_get_angular_target_rotation(RID in_joint) const override;

	virtual PS3DE::JointType joint_get_type(RID in_joint) const override;

	virtual void joint_set_solver_priority(RID in_joint, int in_priority) override;
	virtual int joint_get_solver_priority(RID in_joint) const override;

	virtual void joint_disable_collisions_between_bodies(RID in_joint, bool in_disable) override;
	virtual bool joint_is_disabled_collisions_between_bodies(RID in_joint) const override;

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

	int get_process_info(PS3DE::ProcessInfo in_info) override;

	OrblitPhysicsSystem3D(bool in_using_threads = false);
	~OrblitPhysicsSystem3D();
};
