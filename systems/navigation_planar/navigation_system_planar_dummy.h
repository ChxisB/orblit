/**************************************************************************/
/*  navigation_system_planar_dummy.h                                          */

#pragma once

#include "core/variant/typed_array.h"
#include "systems/navigation_planar/navigation_system_planar.h"

class NavigationSystem2DDummy : public NavigationSystem2D {
	ORBLIT_CLASS(NavigationSystem2DDummy, NavigationSystem2D);

public:
	TypedArray<RID> get_maps() const override { return TypedArray<RID>(); }

	RID map_create() override { return RID(); }
	void map_set_active(RID in_map, bool in_active) override {}
	bool map_is_active(RID in_map) const override { return false; }
	void map_set_cell_size(RID in_map, real_t in_cell_size) override {}
	real_t map_get_cell_size(RID in_map) const override { return 0; }
	void map_set_merge_rasterizer_cell_scale(RID in_map, float in_value) override {}
	float map_get_merge_rasterizer_cell_scale(RID in_map) const override { return 1.0; }
	void map_set_use_edge_connections(RID in_map, bool in_enabled) override {}
	bool map_get_use_edge_connections(RID in_map) const override { return false; }
	void map_set_edge_connection_margin(RID in_map, real_t in_connection_margin) override {}
	real_t map_get_edge_connection_margin(RID in_map) const override { return 0; }
	void map_set_link_connection_radius(RID in_map, real_t in_connection_radius) override {}
	real_t map_get_link_connection_radius(RID in_map) const override { return 0; }
	Vector<Vector2> map_get_path(RID in_map, Vector2 in_origin, Vector2 in_destination, bool in_optimize, uint32_t in_navigation_layers = 1) override { return Vector<Vector2>(); }
	Vector2 map_get_closest_point(RID in_map, const Vector2 &in_point) const override { return Vector2(); }
	RID map_get_closest_point_owner(RID in_map, const Vector2 &in_point) const override { return RID(); }
	TypedArray<RID> map_get_links(RID in_map) const override { return TypedArray<RID>(); }
	TypedArray<RID> map_get_regions(RID in_map) const override { return TypedArray<RID>(); }
	TypedArray<RID> map_get_agents(RID in_map) const override { return TypedArray<RID>(); }
	TypedArray<RID> map_get_obstacles(RID in_map) const override { return TypedArray<RID>(); }
	Vector2 map_get_random_point(RID in_map, uint32_t in_naviation_layers, bool in_uniformly) const override { return Vector2(); }
	uint32_t map_get_iteration_id(RID in_map) const override { return 0; }
	void map_set_use_async_iterations(RID in_map, bool in_enabled) override {}
	bool map_get_use_async_iterations(RID in_map) const override { return false; }

	RID region_create() override { return RID(); }
	uint32_t region_get_iteration_id(RID in_region_arg) const override { return 0; }
	void region_set_use_async_iterations(RID in_region_arg, bool in_enabled) override {}
	bool region_get_use_async_iterations(RID in_region_arg) const override { return false; }
	void region_set_enabled(RID in_region_arg, bool in_enabled) override {}
	bool region_get_enabled(RID in_region_arg) const override { return false; }
	void region_set_use_edge_connections(RID in_region_arg, bool in_enabled) override {}
	bool region_get_use_edge_connections(RID in_region_arg) const override { return false; }
	void region_set_enter_cost(RID in_region_arg, real_t in_enter_cost) override {}
	real_t region_get_enter_cost(RID in_region_arg) const override { return 0; }
	void region_set_travel_cost(RID in_region_arg, real_t in_travel_cost) override {}
	real_t region_get_travel_cost(RID in_region_arg) const override { return 0; }
	void region_set_owner_id(RID in_region_arg, ObjectID in_owner_id) override {}
	ObjectID region_get_owner_id(RID in_region_arg) const override { return ObjectID(); }
	bool region_owns_point(RID in_region_arg, const Vector2 &in_point) const override { return false; }
	void region_set_map(RID in_region_arg, RID in_map) override {}
	RID region_get_map(RID in_region_arg) const override { return RID(); }
	void region_set_navigation_layers(RID in_region_arg, uint32_t in_navigation_layers) override {}
	uint32_t region_get_navigation_layers(RID in_region_arg) const override { return 0; }
	void region_set_transform(RID in_region_arg, Transform2D in_transform) override {}
	Transform2D region_get_transform(RID in_region_arg) const override { return Transform2D(); }
	void region_set_navigation_polygon(RID in_region_arg, Ref<NavigationPolygon> in_navigation_polygon) override {}
	int region_get_connections_count(RID in_region_arg) const override { return 0; }
	Vector2 region_get_connection_pathway_start(RID in_region_arg, int in_connection_id) const override { return Vector2(); }
	Vector2 region_get_connection_pathway_end(RID in_region_arg, int in_connection_id) const override { return Vector2(); }
	Vector2 region_get_closest_point(RID in_region_arg, const Vector2 &in_point) const override { return Vector2(); }
	Vector2 region_get_random_point(RID in_region_arg, uint32_t in_navigation_layers, bool in_uniformly) const override { return Vector2(); }
	Rect2 region_get_bounds(RID in_region_arg) const override { return Rect2(); }

	RID link_create() override { return RID(); }
	uint32_t link_get_iteration_id(RID in_link) const override { return 0; }
	void link_set_map(RID in_link, RID in_map) override {}
	RID link_get_map(RID in_link) const override { return RID(); }
	void link_set_enabled(RID in_link, bool in_enabled) override {}
	bool link_get_enabled(RID in_link) const override { return false; }
	void link_set_bidirectional(RID in_link, bool in_bidirectional) override {}
	bool link_is_bidirectional(RID in_link) const override { return false; }
	void link_set_navigation_layers(RID in_link, uint32_t in_navigation_layers) override {}
	uint32_t link_get_navigation_layers(RID in_link) const override { return 0; }
	void link_set_start_position(RID in_link, Vector2 in_position) override {}
	Vector2 link_get_start_position(RID in_link) const override { return Vector2(); }
	void link_set_end_position(RID in_link, Vector2 in_position) override {}
	Vector2 link_get_end_position(RID in_link) const override { return Vector2(); }
	void link_set_enter_cost(RID in_link, real_t in_enter_cost) override {}
	real_t link_get_enter_cost(RID in_link) const override { return 0; }
	void link_set_travel_cost(RID in_link, real_t in_travel_cost) override {}
	real_t link_get_travel_cost(RID in_link) const override { return 0; }
	void link_set_owner_id(RID in_link, ObjectID in_owner_id) override {}
	ObjectID link_get_owner_id(RID in_link) const override { return ObjectID(); }

	RID agent_create() override { return RID(); }
	void agent_set_map(RID in_agent, RID in_map) override {}
	RID agent_get_map(RID in_agent) const override { return RID(); }
	void agent_set_paused(RID in_agent, bool in_paused) override {}
	bool agent_get_paused(RID in_agent) const override { return false; }
	void agent_set_avoidance_enabled(RID in_agent, bool in_enabled) override {}
	bool agent_get_avoidance_enabled(RID in_agent) const override { return false; }
	void agent_set_neighbor_distance(RID in_agent, real_t in_distance) override {}
	real_t agent_get_neighbor_distance(RID in_agent) const override { return 0; }
	void agent_set_max_neighbors(RID in_agent, int in_count) override {}
	int agent_get_max_neighbors(RID in_agent) const override { return 0; }
	void agent_set_time_horizon_agents(RID in_agent, real_t in_time_horizon) override {}
	real_t agent_get_time_horizon_agents(RID in_agent) const override { return 0; }
	void agent_set_time_horizon_obstacles(RID in_agent, real_t in_time_horizon) override {}
	real_t agent_get_time_horizon_obstacles(RID in_agent) const override { return 0; }
	void agent_set_radius(RID in_agent, real_t in_radius) override {}
	real_t agent_get_radius(RID in_agent) const override { return 0; }
	void agent_set_max_speed(RID in_agent, real_t in_max_speed) override {}
	real_t agent_get_max_speed(RID in_agent) const override { return 0; }
	void agent_set_velocity_forced(RID in_agent, Vector2 in_velocity) override {}
	void agent_set_velocity(RID in_agent, Vector2 in_velocity) override {}
	Vector2 agent_get_velocity(RID in_agent) const override { return Vector2(); }
	void agent_set_position(RID in_agent, Vector2 in_position) override {}
	Vector2 agent_get_position(RID in_agent) const override { return Vector2(); }
	bool agent_is_map_changed(RID in_agent) const override { return false; }
	void agent_set_avoidance_callback(RID in_agent, Callable in_callback) override {}
	bool agent_has_avoidance_callback(RID in_agent) const override { return false; }
	void agent_set_avoidance_layers(RID in_agent, uint32_t in_layers) override {}
	uint32_t agent_get_avoidance_layers(RID in_agent) const override { return 0; }
	void agent_set_avoidance_mask(RID in_agent, uint32_t in_mask_arg) override {}
	uint32_t agent_get_avoidance_mask(RID in_agent) const override { return 0; }
	void agent_set_avoidance_priority(RID in_agent, real_t in_priority) override {}
	real_t agent_get_avoidance_priority(RID in_agent) const override { return 0; }

	RID obstacle_create() override { return RID(); }
	void obstacle_set_avoidance_enabled(RID in_obstacle, bool in_enabled) override {}
	bool obstacle_get_avoidance_enabled(RID in_obstacle) const override { return false; }
	void obstacle_set_map(RID in_obstacle, RID in_map) override {}
	RID obstacle_get_map(RID in_obstacle) const override { return RID(); }
	void obstacle_set_paused(RID in_obstacle, bool in_paused) override {}
	bool obstacle_get_paused(RID in_obstacle) const override { return false; }
	void obstacle_set_radius(RID in_obstacle, real_t in_radius) override {}
	real_t obstacle_get_radius(RID in_agent) const override { return 0; }
	void obstacle_set_velocity(RID in_obstacle, Vector2 in_velocity) override {}
	Vector2 obstacle_get_velocity(RID in_agent) const override { return Vector2(); }
	void obstacle_set_position(RID in_obstacle, Vector2 in_position) override {}
	Vector2 obstacle_get_position(RID in_agent) const override { return Vector2(); }
	void obstacle_set_vertices(RID in_obstacle, const Vector<Vector2> &in_vertices) override {}
	Vector<Vector2> obstacle_get_vertices(RID in_agent) const override { return Vector<Vector2>(); }
	void obstacle_set_avoidance_layers(RID in_obstacle, uint32_t in_layers) override {}
	uint32_t obstacle_get_avoidance_layers(RID in_agent) const override { return 0; }

	void query_path(const Ref<NavigationPathQueryParameters2D> &in_query_parameters, Ref<NavigationPathQueryResult2D> in_query_result, const Callable &in_callback = Callable()) override {}

	void set_active(bool in_active) override {}
	void process(double in_delta_time) override {}
	void physics_process(double in_delta_time) override {}
	void init() override {}
	void sync() override {}
	void finish() override {}

	int get_process_info(ProcessInfo in_info) const override { return 0; }

	void free_rid(RID in_object) override {}

	void parse_source_geometry_data(const Ref<NavigationPolygon> &in_navigation_mesh, const Ref<NavigationMeshSourceGeometryData2D> &in_source_geometry_data, Entity *in_root_node, const Callable &in_callback = Callable()) override {}
	void bake_from_source_geometry_data(const Ref<NavigationPolygon> &in_navigation_mesh, const Ref<NavigationMeshSourceGeometryData2D> &in_source_geometry_data, const Callable &in_callback = Callable()) override {}
	void bake_from_source_geometry_data_async(const Ref<NavigationPolygon> &in_navigation_mesh, const Ref<NavigationMeshSourceGeometryData2D> &in_source_geometry_data, const Callable &in_callback = Callable()) override {}
	bool is_baking_navigation_polygon(Ref<NavigationPolygon> in_navigation_polygon) const override { return false; }

	RID source_geometry_parser_create() override { return RID(); }
	void source_geometry_parser_set_callback(RID in_parser, const Callable &in_callback) override {}

	Vector<Vector2> simplify_path(const Vector<Vector2> &in_path, real_t in_epsilon) override { return Vector<Vector2>(); }

	void set_debug_enabled(bool in_enabled) {}
	bool get_debug_enabled() const { return false; }
};
