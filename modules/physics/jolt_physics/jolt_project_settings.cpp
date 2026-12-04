/**************************************************************************/
/*  jolt_project_settings.cpp                                             */

#include "jolt_project_settings.h"

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"

void JoltProjectSettings::register_settings() {
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "physics/jolt_physics_spatial/simulation/velocity_steps", PROPERTY_HINT_RANGE, U"2,16,or_greater"), 10);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "physics/jolt_physics_spatial/simulation/position_steps", PROPERTY_HINT_RANGE, U"1,16,or_greater"), 2);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::BOOL, "physics/jolt_physics_spatial/simulation/use_enhanced_internal_edge_removal"), true);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::BOOL, "physics/jolt_physics_spatial/simulation/generate_all_kinematic_contacts"), false);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "physics/jolt_physics_spatial/simulation/penetration_slop", PROPERTY_HINT_RANGE, U"0,1,0.00001,or_greater,suffix:m"), 0.02f);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "physics/jolt_physics_spatial/simulation/speculative_contact_distance", PROPERTY_HINT_RANGE, U"0,1,0.00001,or_greater,suffix:m"), 0.02f);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "physics/jolt_physics_spatial/simulation/baumgarte_stabilization_factor", PROPERTY_HINT_RANGE, U"0,1,0.01"), 0.2f);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "physics/jolt_physics_spatial/simulation/soft_body_point_radius", PROPERTY_HINT_RANGE, U"0,1,0.001,or_greater,suffix:m"), 0.01f);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "physics/jolt_physics_spatial/simulation/bounce_velocity_threshold", PROPERTY_HINT_RANGE, U"0,1,0.001,or_greater,suffix:m/s"), 1.0f);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::BOOL, "physics/jolt_physics_spatial/simulation/allow_sleep"), true);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "physics/jolt_physics_spatial/simulation/sleep_velocity_threshold", PROPERTY_HINT_RANGE, U"0,1,0.001,or_greater,suffix:m/s"), 0.03f);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "physics/jolt_physics_spatial/simulation/sleep_time_threshold", PROPERTY_HINT_RANGE, U"0,5,0.01,or_greater,suffix:s"), 0.5f);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "physics/jolt_physics_spatial/simulation/continuous_cd_movement_threshold", PROPERTY_HINT_RANGE, U"0,1,0.01"), 0.75f);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "physics/jolt_physics_spatial/simulation/continuous_cd_max_penetration", PROPERTY_HINT_RANGE, U"0,1,0.01"), 0.25f);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::BOOL, "physics/jolt_physics_spatial/simulation/body_pair_contact_cache_enabled"), true);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "physics/jolt_physics_spatial/simulation/body_pair_contact_cache_distance_threshold", PROPERTY_HINT_RANGE, U"0,0.01,0.00001,or_greater,suffix:m"), 0.001f);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "physics/jolt_physics_spatial/simulation/body_pair_contact_cache_angle_threshold", PROPERTY_HINT_RANGE, U"0,180,0.01,radians_as_degrees"), Math::deg_to_rad(2.0f));

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::BOOL, "physics/jolt_physics_spatial/queries/use_enhanced_internal_edge_removal"), false);
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::BOOL, "physics/jolt_physics_spatial/queries/enable_ray_cast_face_index"), false);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::BOOL, "physics/jolt_physics_spatial/motion_queries/use_enhanced_internal_edge_removal"), true);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "physics/jolt_physics_spatial/motion_queries/recovery_iterations", PROPERTY_HINT_RANGE, U"1,8,or_greater"), 4);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "physics/jolt_physics_spatial/motion_queries/recovery_amount", PROPERTY_HINT_RANGE, U"0,1,0.01"), 0.4f);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "physics/jolt_physics_spatial/collisions/collision_margin_fraction", PROPERTY_HINT_RANGE, U"0,1,0.00001"), 0.08f);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "physics/jolt_physics_spatial/collisions/active_edge_threshold", PROPERTY_HINT_RANGE, U"0,90,0.01,radians_as_degrees"), Math::deg_to_rad(50.0f));

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "physics/jolt_physics_spatial/joints/world_node", PROPERTY_HINT_ENUM, U"Entity A,Entity B"), JOLT_JOINT_WORLD_NODE_A);

	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "physics/jolt_physics_spatial/limits/temporary_memory_buffer_size", PROPERTY_HINT_RANGE, U"1,32,or_greater,suffix:MiB"), 32);
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::FLOAT, "physics/jolt_physics_spatial/limits/world_boundary_shape_size", PROPERTY_HINT_RANGE, U"2,2000,0.1,or_greater,suffix:m"), 2000.0f);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "physics/jolt_physics_spatial/limits/max_linear_velocity", PROPERTY_HINT_RANGE, U"0,500,0.01,or_greater,suffix:m/s"), 500.0f);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::FLOAT, "physics/jolt_physics_spatial/limits/max_angular_velocity", PROPERTY_HINT_RANGE, U"0,2700,0.01,or_greater,radians_as_degrees,suffix:°/s"), Math::deg_to_rad(2700.0f));
	DEFINE_PROJECT_SETTING_RESTART(PropertyInfo(Variant::INT, "physics/jolt_physics_spatial/limits/max_bodies", PROPERTY_HINT_RANGE, U"1,10240,or_greater"), 10240);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "physics/jolt_physics_spatial/limits/max_body_pairs", PROPERTY_HINT_RANGE, U"8,65536,or_greater"), 65536);
	DEFINE_PROJECT_SETTING(PropertyInfo(Variant::INT, "physics/jolt_physics_spatial/limits/max_contact_constraints", PROPERTY_HINT_RANGE, U"8,20480,or_greater"), 20480);

	read_settings();

	ProjectSettings::get_singleton()->connect("settings_changed", static_callable(JoltProjectSettings::read_settings));
}

void JoltProjectSettings::read_settings() {
	simulation_velocity_steps = GET_PROJECT_SETTING("physics/jolt_physics_spatial/simulation/velocity_steps");
	simulation_position_steps = GET_PROJECT_SETTING("physics/jolt_physics_spatial/simulation/position_steps");
	use_enhanced_internal_edge_removal_for_bodies = GET_PROJECT_SETTING("physics/jolt_physics_spatial/simulation/use_enhanced_internal_edge_removal");
	generate_all_kinematic_contacts = GET_PROJECT_SETTING("physics/jolt_physics_spatial/simulation/generate_all_kinematic_contacts");
	penetration_slop = GET_PROJECT_SETTING("physics/jolt_physics_spatial/simulation/penetration_slop");
	speculative_contact_distance = GET_PROJECT_SETTING("physics/jolt_physics_spatial/simulation/speculative_contact_distance");
	baumgarte_stabilization_factor = GET_PROJECT_SETTING("physics/jolt_physics_spatial/simulation/baumgarte_stabilization_factor");
	soft_body_point_radius = GET_PROJECT_SETTING("physics/jolt_physics_spatial/simulation/soft_body_point_radius");
	bounce_velocity_threshold = GET_PROJECT_SETTING("physics/jolt_physics_spatial/simulation/bounce_velocity_threshold");
	sleep_allowed = GET_PROJECT_SETTING("physics/jolt_physics_spatial/simulation/allow_sleep");
	sleep_velocity_threshold = GET_PROJECT_SETTING("physics/jolt_physics_spatial/simulation/sleep_velocity_threshold");
	sleep_time_threshold = GET_PROJECT_SETTING("physics/jolt_physics_spatial/simulation/sleep_time_threshold");
	ccd_movement_threshold = GET_PROJECT_SETTING("physics/jolt_physics_spatial/simulation/continuous_cd_movement_threshold");
	ccd_max_penetration = GET_PROJECT_SETTING("physics/jolt_physics_spatial/simulation/continuous_cd_max_penetration");
	body_pair_contact_cache_enabled = GET_PROJECT_SETTING("physics/jolt_physics_spatial/simulation/body_pair_contact_cache_enabled");
	float body_pair_cache_distance = GET_PROJECT_SETTING("physics/jolt_physics_spatial/simulation/body_pair_contact_cache_distance_threshold");
	body_pair_cache_distance_sq = body_pair_cache_distance * body_pair_cache_distance;
	float body_pair_cache_angle = GET_PROJECT_SETTING("physics/jolt_physics_spatial/simulation/body_pair_contact_cache_angle_threshold");
	body_pair_cache_angle_cos_div2 = Math::cos(body_pair_cache_angle / 2.0f);

	use_enhanced_internal_edge_removal_for_queries = GET_PROJECT_SETTING("physics/jolt_physics_spatial/queries/use_enhanced_internal_edge_removal");
	enable_ray_cast_face_index = GET_PROJECT_SETTING("physics/jolt_physics_spatial/queries/enable_ray_cast_face_index");

	use_enhanced_internal_edge_removal_for_motion_queries = GET_PROJECT_SETTING("physics/jolt_physics_spatial/motion_queries/use_enhanced_internal_edge_removal");
	motion_query_recovery_iterations = GET_PROJECT_SETTING("physics/jolt_physics_spatial/motion_queries/recovery_iterations");
	motion_query_recovery_amount = GET_PROJECT_SETTING("physics/jolt_physics_spatial/motion_queries/recovery_amount");

	collision_margin_fraction = GET_PROJECT_SETTING("physics/jolt_physics_spatial/collisions/collision_margin_fraction");
	float active_edge_threshold = GET_PROJECT_SETTING("physics/jolt_physics_spatial/collisions/active_edge_threshold");
	active_edge_threshold_cos = Math::cos(active_edge_threshold);

	joint_world_node = (JoltJointWorldNode)(int)GET_PROJECT_SETTING("physics/jolt_physics_spatial/joints/world_node");

	temp_memory_mib = GET_PROJECT_SETTING("physics/jolt_physics_spatial/limits/temporary_memory_buffer_size");
	temp_memory_b = (int64_t)temp_memory_mib * 1024 * 1024;
	world_boundary_shape_size = GET_PROJECT_SETTING("physics/jolt_physics_spatial/limits/world_boundary_shape_size");
	max_linear_velocity = GET_PROJECT_SETTING("physics/jolt_physics_spatial/limits/max_linear_velocity");
	max_angular_velocity = GET_PROJECT_SETTING("physics/jolt_physics_spatial/limits/max_angular_velocity");
	max_bodies = GET_PROJECT_SETTING("physics/jolt_physics_spatial/limits/max_bodies");
	max_body_pairs = GET_PROJECT_SETTING("physics/jolt_physics_spatial/limits/max_body_pairs");
	max_contact_constraints = GET_PROJECT_SETTING("physics/jolt_physics_spatial/limits/max_contact_constraints");
}
