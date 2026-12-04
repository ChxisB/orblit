/**************************************************************************/
/*  physics_system_spatial.h                                                   */

#pragma once

#include "systems/physics_spatial/direct_states/physics_direct_body_state_spatial.h"
#include "systems/physics_spatial/direct_states/physics_direct_space_state_spatial.h"
#include "systems/physics_spatial/physics_system_spatial_enums.h"
#include "systems/physics_spatial/physics_system_spatial_rendering_system_handler.h"
#include "systems/physics_spatial/physics_system_spatial_types.h"
#include "systems/physics_spatial/queries/physics_testmotion_query_parameters_spatial.h"
#include "systems/physics_spatial/queries/physics_testmotion_query_result_spatial.h"

class PhysicsDirectSpaceState3D;
template <typename T>
class TypedArray;

template <typename T>
class Ref;

class PhysicsTestMotionParameters3D;
class PhysicsTestMotionResult3D;

class PhysicsSystem3D : public Object {
	ORBLIT_CLASS(PhysicsSystem3D, Object);

	static PhysicsSystem3D *singleton;

	virtual bool _body_test_motion(RID in_body, RequiredParam<PhysicsTestMotionParameters3D> in_parameters, const Ref<PhysicsTestMotionResult3D> &in_result = Ref<PhysicsTestMotionResult3D>());

#ifdef DEBUG_ENABLED
	bool debug_enabled = false;
#endif

protected:
	static void register_members();

public:
	static PhysicsSystem3D *get_singleton();

	void debug_set_enabled(bool in_enabled);
	bool debug_is_enabled() const;

	RID shape_create(PS3DE::ShapeType in_shape);

	virtual RID world_boundary_shape_create() = 0;
	virtual RID separation_ray_shape_create() = 0;
	virtual RID sphere_shape_create() = 0;
	virtual RID box_shape_create() = 0;
	virtual RID capsule_shape_create() = 0;
	virtual RID cylinder_shape_create() = 0;
	virtual RID convex_polygon_shape_create() = 0;
	virtual RID concave_polygon_shape_create() = 0;
	virtual RID heightmap_shape_create() = 0;
	virtual RID custom_shape_create() = 0;

	virtual void shape_set_data(RID in_shape, const Variant &in_data_arg) = 0;
	virtual void shape_set_custom_solver_bias(RID in_shape, real_t in_bias) = 0;

	virtual PS3DE::ShapeType shape_get_type(RID in_shape) const = 0;
	virtual Variant shape_get_data(RID in_shape) const = 0;

	virtual void shape_set_margin(RID in_shape, real_t in_margin) = 0;
	virtual real_t shape_get_margin(RID in_shape) const = 0;

	virtual real_t shape_get_custom_solver_bias(RID in_shape) const = 0;

	/* SPACE API */

	virtual RID space_create() = 0;
	virtual void space_set_active(RID in_space, bool in_active) = 0;
	virtual bool space_is_active(RID in_space) const = 0;

	virtual void space_set_param(RID in_space, PS3DE::SpaceParameter in_param, real_t in_value) = 0;
	virtual real_t space_get_param(RID in_space, PS3DE::SpaceParameter in_param) const = 0;

	// this function only works on physics process, errors and returns null otherwise
	virtual PhysicsDirectSpaceState3D *space_get_direct_state(RID in_space) = 0;

	virtual void space_set_debug_contacts(RID in_space, int in_max_contacts) = 0;
	virtual Vector<Vector3> space_get_contacts(RID in_space) const = 0;
	virtual int space_get_contact_count(RID in_space) const = 0;

	//missing space parameters

	/* AREA API */

	//missing attenuation? missing better override?

	virtual RID area_create() = 0;

	virtual void area_set_space(RID in_area, RID in_space) = 0;
	virtual RID area_get_space(RID in_area) const = 0;

	virtual void area_add_shape(RID in_area, RID in_shape, const Transform3D &in_transform = Transform3D(), bool in_disabled = false) = 0;
	virtual void area_set_shape(RID in_area, int in_shape_idx, RID in_shape) = 0;
	virtual void area_set_shape_transform(RID in_area, int in_shape_idx, const Transform3D &in_transform) = 0;

	virtual int area_get_shape_count(RID in_area) const = 0;
	virtual RID area_get_shape(RID in_area, int in_shape_idx) const = 0;
	virtual Transform3D area_get_shape_transform(RID in_area, int in_shape_idx) const = 0;

	virtual void area_remove_shape(RID in_area, int in_shape_idx) = 0;
	virtual void area_clear_shapes(RID in_area) = 0;

	virtual void area_set_shape_disabled(RID in_area, int in_shape_idx, bool in_disabled) = 0;

	virtual void area_attach_object_instance_id(RID in_area, ObjectID in_id_arg) = 0;
	virtual ObjectID area_get_object_instance_id(RID in_area) const = 0;

	virtual void area_set_param(RID in_area, PS3DE::AreaParameter in_param, const Variant &in_value) = 0;
	virtual void area_set_transform(RID in_area, const Transform3D &in_transform) = 0;

	virtual Variant area_get_param(RID in_parea, PS3DE::AreaParameter in_param) const = 0;
	virtual Transform3D area_get_transform(RID in_area) const = 0;

	virtual void area_set_collision_layer(RID in_area, uint32_t in_layer) = 0;
	virtual uint32_t area_get_collision_layer(RID in_area) const = 0;

	virtual void area_set_collision_mask(RID in_area, uint32_t in_mask_arg) = 0;
	virtual uint32_t area_get_collision_mask(RID in_area) const = 0;

	virtual void area_set_monitorable(RID in_area, bool in_monitorable) = 0;

	virtual void area_set_monitor_callback(RID in_area, const Callable &in_callback) = 0;
	virtual void area_set_area_monitor_callback(RID in_area, const Callable &in_callback) = 0;

	virtual void area_set_ray_pickable(RID in_area, bool in_enable) = 0;

	/* BODY API */

	//missing ccd?

	virtual RID body_create() = 0;

	virtual void body_set_space(RID in_body, RID in_space) = 0;
	virtual RID body_get_space(RID in_body) const = 0;

	virtual void body_set_mode(RID in_body, PS3DE::BodyMode in_mode) = 0;
	virtual PS3DE::BodyMode body_get_mode(RID in_body) const = 0;

	virtual void body_add_shape(RID in_body, RID in_shape, const Transform3D &in_transform = Transform3D(), bool in_disabled = false) = 0;
	virtual void body_set_shape(RID in_body, int in_shape_idx, RID in_shape) = 0;
	virtual void body_set_shape_transform(RID in_body, int in_shape_idx, const Transform3D &in_transform) = 0;

	virtual int body_get_shape_count(RID in_body) const = 0;
	virtual RID body_get_shape(RID in_body, int in_shape_idx) const = 0;
	virtual Transform3D body_get_shape_transform(RID in_body, int in_shape_idx) const = 0;

	virtual void body_remove_shape(RID in_body, int in_shape_idx) = 0;
	virtual void body_clear_shapes(RID in_body) = 0;

	virtual void body_set_shape_disabled(RID in_body, int in_shape_idx, bool in_disabled) = 0;

	virtual void body_attach_object_instance_id(RID in_body, ObjectID in_id_arg) = 0;
	virtual ObjectID body_get_object_instance_id(RID in_body) const = 0;

	virtual void body_set_enable_continuous_collision_detection(RID in_body, bool in_enable) = 0;
	virtual bool body_is_continuous_collision_detection_enabled(RID in_body) const = 0;

	virtual void body_set_collision_layer(RID in_body, uint32_t in_layer) = 0;
	virtual uint32_t body_get_collision_layer(RID in_body) const = 0;

	virtual void body_set_collision_mask(RID in_body, uint32_t in_mask_arg) = 0;
	virtual uint32_t body_get_collision_mask(RID in_body) const = 0;

	virtual void body_set_collision_priority(RID in_body, real_t in_priority) = 0;
	virtual real_t body_get_collision_priority(RID in_body) const = 0;

	virtual void body_set_user_flags(RID in_body, uint32_t in_flags_arg) = 0;
	virtual uint32_t body_get_user_flags(RID in_body) const = 0;

	// common body variables

	virtual void body_set_param(RID in_body, PS3DE::BodyParameter in_param, const Variant &in_value) = 0;
	virtual Variant body_get_param(RID in_body, PS3DE::BodyParameter in_param) const = 0;

	virtual void body_reset_mass_properties(RID in_body) = 0;

	//state

	virtual void body_set_state(RID in_body, PS3DE::BodyState in_state_arg, const Variant &in_variant) = 0;
	virtual Variant body_get_state(RID in_body, PS3DE::BodyState in_state_arg) const = 0;

	virtual void body_apply_central_impulse(RID in_body, const Vector3 &in_impulse) = 0;
	virtual void body_apply_impulse(RID in_body, const Vector3 &in_impulse, const Vector3 &in_position = Vector3()) = 0;
	virtual void body_apply_torque_impulse(RID in_body, const Vector3 &in_impulse) = 0;

	virtual void body_apply_central_force(RID in_body, const Vector3 &in_force) = 0;
	virtual void body_apply_force(RID in_body, const Vector3 &in_force, const Vector3 &in_position = Vector3()) = 0;
	virtual void body_apply_torque(RID in_body, const Vector3 &in_torque) = 0;

	virtual void body_add_constant_central_force(RID in_body, const Vector3 &in_force) = 0;
	virtual void body_add_constant_force(RID in_body, const Vector3 &in_force, const Vector3 &in_position = Vector3()) = 0;
	virtual void body_add_constant_torque(RID in_body, const Vector3 &in_torque) = 0;

	virtual void body_set_constant_force(RID in_body, const Vector3 &in_force) = 0;
	virtual Vector3 body_get_constant_force(RID in_body) const = 0;

	virtual void body_set_constant_torque(RID in_body, const Vector3 &in_torque) = 0;
	virtual Vector3 body_get_constant_torque(RID in_body) const = 0;

	virtual void body_set_axis_velocity(RID in_body, const Vector3 &in_axis_velocity) = 0;

	virtual void body_set_axis_lock(RID in_body, PS3DE::BodyAxis in_axis, bool in_lock) = 0;
	virtual bool body_is_axis_locked(RID in_body, PS3DE::BodyAxis in_axis) const = 0;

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

	virtual void body_set_ray_pickable(RID in_body, bool in_enable) = 0;

	// this function only works on physics process, errors and returns null otherwise
	virtual PhysicsDirectBodyState3D *body_get_direct_state(RID in_body) = 0;

	virtual bool body_test_motion(RID in_body, const PS3DT::MotionParameters &in_parameters, PS3DT::MotionResult *out_result = nullptr) = 0;

	/* SOFT BODY */

	virtual RID soft_body_create() = 0;

	virtual void soft_body_update_rendering_system(RID in_body, RequiredParam<PhysicsSystem3DRenderingSystemHandler> in_rendering_system_handler) = 0;

	virtual void soft_body_set_space(RID in_body, RID in_space) = 0;
	virtual RID soft_body_get_space(RID in_body) const = 0;

	virtual void soft_body_set_mesh(RID in_body, RID in_mesh) = 0;

	virtual AABB soft_body_get_bounds(RID in_body) const = 0;

	virtual void soft_body_set_collision_layer(RID in_body, uint32_t in_layer) = 0;
	virtual uint32_t soft_body_get_collision_layer(RID in_body) const = 0;

	virtual void soft_body_set_collision_mask(RID in_body, uint32_t in_mask_arg) = 0;
	virtual uint32_t soft_body_get_collision_mask(RID in_body) const = 0;

	virtual void soft_body_add_collision_exception(RID in_body, RID in_body_b) = 0;
	virtual void soft_body_remove_collision_exception(RID in_body, RID in_body_b) = 0;
	virtual void soft_body_get_collision_exceptions(RID in_body, List<RID> *in_exceptions) = 0;

	virtual void soft_body_set_state(RID in_body, PS3DE::BodyState in_state_arg, const Variant &in_variant) = 0;
	virtual Variant soft_body_get_state(RID in_body, PS3DE::BodyState in_state_arg) const = 0;

	virtual void soft_body_set_transform(RID in_body, const Transform3D &in_transform) = 0;

	virtual void soft_body_set_ray_pickable(RID in_body, bool in_enable) = 0;

	virtual void soft_body_set_simulation_precision(RID in_body, int in_simulation_precision) = 0;
	virtual int soft_body_get_simulation_precision(RID in_body) const = 0;

	virtual void soft_body_set_total_mass(RID in_body, real_t in_total_mass) = 0;
	virtual real_t soft_body_get_total_mass(RID in_body) const = 0;

	virtual void soft_body_set_linear_stiffness(RID in_body, real_t in_stiffness) = 0;
	virtual real_t soft_body_get_linear_stiffness(RID in_body) const = 0;

	virtual void soft_body_set_shrinking_factor(RID in_body, real_t in_shrinking_factor) = 0;
	virtual real_t soft_body_get_shrinking_factor(RID in_body) const = 0;

	virtual void soft_body_set_pressure_coefficient(RID in_body, real_t in_pressure_coefficient) = 0;
	virtual real_t soft_body_get_pressure_coefficient(RID in_body) const = 0;

	virtual void soft_body_set_damping_coefficient(RID in_body, real_t in_damping_coefficient) = 0;
	virtual real_t soft_body_get_damping_coefficient(RID in_body) const = 0;

	virtual void soft_body_set_drag_coefficient(RID in_body, real_t in_drag_coefficient) = 0;
	virtual real_t soft_body_get_drag_coefficient(RID in_body) const = 0;

	virtual void soft_body_move_point(RID in_body, int in_point_index, const Vector3 &in_global_position) = 0;
	virtual Vector3 soft_body_get_point_global_position(RID in_body, int in_point_index) const = 0;

	virtual void soft_body_apply_point_impulse(RID in_body, int in_point_index, const Vector3 &in_impulse) = 0;
	virtual void soft_body_apply_point_force(RID in_body, int in_point_index, const Vector3 &in_force) = 0;
	virtual void soft_body_apply_central_impulse(RID in_body, const Vector3 &in_impulse) = 0;
	virtual void soft_body_apply_central_force(RID in_body, const Vector3 &in_force) = 0;

	virtual void soft_body_remove_all_pinned_points(RID in_body) = 0;
	virtual void soft_body_pin_point(RID in_body, int in_point_index, bool in_pin) = 0;
	virtual bool soft_body_is_point_pinned(RID in_body, int in_point_index) const = 0;

	/* JOINT API */

	virtual RID joint_create() = 0;

	virtual void joint_clear(RID in_joint) = 0;

	virtual PS3DE::JointType joint_get_type(RID in_joint) const = 0;

	virtual void joint_set_solver_priority(RID in_joint, int in_priority) = 0;
	virtual int joint_get_solver_priority(RID in_joint) const = 0;

	virtual void joint_disable_collisions_between_bodies(RID in_joint, bool in_disable) = 0;
	virtual bool joint_is_disabled_collisions_between_bodies(RID in_joint) const = 0;

	virtual void joint_make_pin(RID in_joint, RID in_body_A, const Vector3 &in_local_A, RID in_body_B, const Vector3 &in_local_B) = 0;

	virtual void pin_joint_set_param(RID in_joint, PS3DE::PinJointParam in_param, real_t in_value) = 0;
	virtual real_t pin_joint_get_param(RID in_joint, PS3DE::PinJointParam in_param) const = 0;

	virtual void pin_joint_set_local_a(RID in_joint, const Vector3 &in_A) = 0;
	virtual Vector3 pin_joint_get_local_a(RID in_joint) const = 0;

	virtual void pin_joint_set_local_b(RID in_joint, const Vector3 &in_B) = 0;
	virtual Vector3 pin_joint_get_local_b(RID in_joint) const = 0;

	virtual void joint_make_hinge(RID in_joint, RID in_body_A, const Transform3D &in_hinge_A, RID in_body_B, const Transform3D &in_hinge_B) = 0;
	virtual void joint_make_hinge_simple(RID in_joint, RID in_body_A, const Vector3 &in_pivot_A, const Vector3 &in_axis_A, RID in_body_B, const Vector3 &in_pivot_B, const Vector3 &in_axis_B) = 0;

	virtual void hinge_joint_set_param(RID in_joint, PS3DE::HingeJointParam in_param, real_t in_value) = 0;
	virtual real_t hinge_joint_get_param(RID in_joint, PS3DE::HingeJointParam in_param) const = 0;

	virtual void hinge_joint_set_flag(RID in_joint, PS3DE::HingeJointFlag p_flag, bool in_enabled) = 0;
	virtual bool hinge_joint_get_flag(RID in_joint, PS3DE::HingeJointFlag p_flag) const = 0;

	virtual void joint_make_slider(RID in_joint, RID in_body_A, const Transform3D &in_local_frame_A, RID in_body_B, const Transform3D &in_local_frame_B) = 0; //reference frame is A

	virtual void slider_joint_set_param(RID in_joint, PS3DE::SliderJointParam in_param, real_t in_value) = 0;
	virtual real_t slider_joint_get_param(RID in_joint, PS3DE::SliderJointParam in_param) const = 0;

	virtual void joint_make_cone_twist(RID in_joint, RID in_body_A, const Transform3D &in_local_frame_A, RID in_body_B, const Transform3D &in_local_frame_B) = 0; //reference frame is A

	virtual void cone_twist_joint_set_param(RID in_joint, PS3DE::ConeTwistJointParam in_param, real_t in_value) = 0;
	virtual real_t cone_twist_joint_get_param(RID in_joint, PS3DE::ConeTwistJointParam in_param) const = 0;

	virtual void joint_make_generic_6dof(RID in_joint, RID in_body_A, const Transform3D &in_local_frame_A, RID in_body_B, const Transform3D &in_local_frame_B) = 0; //reference frame is A

	virtual void generic_6dof_joint_set_param(RID in_joint, Vector3::Axis, PS3DE::G6DOFJointAxisParam in_param, real_t in_value) = 0;
	virtual real_t generic_6dof_joint_get_param(RID in_joint, Vector3::Axis, PS3DE::G6DOFJointAxisParam in_param) const = 0;

	virtual void generic_6dof_joint_set_flag(RID in_joint, Vector3::Axis, PS3DE::G6DOFJointAxisFlag p_flag, bool in_enable) = 0;
	virtual bool generic_6dof_joint_get_flag(RID in_joint, Vector3::Axis, PS3DE::G6DOFJointAxisFlag p_flag) const = 0;

	virtual void generic_6dof_joint_set_angular_target_rotation(RID in_joint, const Quaternion &in_target_rotation) = 0;
	virtual Quaternion generic_6dof_joint_get_angular_target_rotation(RID in_joint) const = 0;

	/* QUERY API */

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

	virtual int get_process_info(PS3DE::ProcessInfo in_info) = 0;

	PhysicsSystem3D();
	~PhysicsSystem3D();
};

VARIANT_ENUM_CAST_EXT(PS3DE::ShapeType, PhysicsSystem3D::ShapeType);
VARIANT_ENUM_CAST_EXT(PS3DE::SpaceParameter, PhysicsSystem3D::SpaceParameter);
VARIANT_ENUM_CAST_EXT(PS3DE::AreaParameter, PhysicsSystem3D::AreaParameter);
VARIANT_ENUM_CAST_EXT(PS3DE::AreaSpaceOverrideMode, PhysicsSystem3D::AreaSpaceOverrideMode);
VARIANT_ENUM_CAST_EXT(PS3DE::BodyMode, PhysicsSystem3D::BodyMode);
VARIANT_ENUM_CAST_EXT(PS3DE::BodyParameter, PhysicsSystem3D::BodyParameter);
VARIANT_ENUM_CAST_EXT(PS3DE::BodyDampMode, PhysicsSystem3D::BodyDampMode);
VARIANT_ENUM_CAST_EXT(PS3DE::BodyState, PhysicsSystem3D::BodyState);
VARIANT_ENUM_CAST_EXT(PS3DE::BodyAxis, PhysicsSystem3D::BodyAxis);
VARIANT_ENUM_CAST_EXT(PS3DE::PinJointParam, PhysicsSystem3D::PinJointParam);
VARIANT_ENUM_CAST_EXT(PS3DE::JointType, PhysicsSystem3D::JointType);
VARIANT_ENUM_CAST_EXT(PS3DE::HingeJointParam, PhysicsSystem3D::HingeJointParam);
VARIANT_ENUM_CAST_EXT(PS3DE::HingeJointFlag, PhysicsSystem3D::HingeJointFlag);
VARIANT_ENUM_CAST_EXT(PS3DE::SliderJointParam, PhysicsSystem3D::SliderJointParam);
VARIANT_ENUM_CAST_EXT(PS3DE::ConeTwistJointParam, PhysicsSystem3D::ConeTwistJointParam);
VARIANT_ENUM_CAST_EXT(PS3DE::G6DOFJointAxisParam, PhysicsSystem3D::G6DOFJointAxisParam);
VARIANT_ENUM_CAST_EXT(PS3DE::G6DOFJointAxisFlag, PhysicsSystem3D::G6DOFJointAxisFlag);
VARIANT_ENUM_CAST_EXT(PS3DE::AreaBodyStatus, PhysicsSystem3D::AreaBodyStatus);
VARIANT_ENUM_CAST_EXT(PS3DE::ProcessInfo, PhysicsSystem3D::ProcessInfo);
