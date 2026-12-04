/**************************************************************************/
/*  navigation_system_spatial.h                                                */

#pragma once

#include "../nav_agent_spatial.h"
#include "../nav_link_spatial.h"
#include "../nav_map_spatial.h"
#include "../nav_obstacle_spatial.h"
#include "../nav_region_spatial.h"

#include "core/containers/local_vector.h"
#include "core/containers/rid.h"
#include "core/containers/rid_owner.h"
#include "systems/navigation_spatial/navigation_path_query_parameters_spatial.h"
#include "systems/navigation_spatial/navigation_path_query_result_spatial.h"
#include "systems/navigation_spatial/navigation_system_spatial.h"

/// The commands are functions executed during the `sync` phase.

#define MERGE_INTERNAL(A, B) A##B
#define MERGE(A, B) MERGE_INTERNAL(A, B)

#define COMMAND_1(F_NAME, T_0, D_0) \
	virtual void F_NAME(T_0 D_0) override; \
	void MERGE(_cmd_, F_NAME)(T_0 D_0)

#define COMMAND_2(F_NAME, T_0, D_0, T_1, D_1) \
	virtual void F_NAME(T_0 D_0, T_1 D_1) override; \
	void MERGE(_cmd_, F_NAME)(T_0 D_0, T_1 D_1)

class OrblitNavigationSystem3D;
class NavMeshGenerator3D;

struct SetCommand3D {
	virtual ~SetCommand3D() {}
	virtual void exec(OrblitNavigationSystem3D *server) = 0;
};

class OrblitNavigationSystem3D : public NavigationSystem3D {
	Mutex commands_mutex;
	/// Mutex used to make any operation threadsafe.
	Mutex operations_mutex;

	LocalVector<SetCommand3D *> commands;

	mutable RID_Owner<NavLink3D> link_owner;
	mutable RID_Owner<NavMap3D> map_owner;
	mutable RID_Owner<NavRegion3D> region_owner;
	mutable RID_Owner<NavAgent3D> agent_owner;
	mutable RID_Owner<NavObstacle3D> obstacle_owner;

	bool active = true;
	LocalVector<NavMap3D *> active_maps;

	NavMeshGenerator3D *navmesh_generator_3d = nullptr;

	// Performance Monitor
	int pm_region_count = 0;
	int pm_agent_count = 0;
	int pm_link_count = 0;
	int pm_polygon_count = 0;
	int pm_edge_count = 0;
	int pm_edge_merge_count = 0;
	int pm_edge_connection_count = 0;
	int pm_edge_free_count = 0;
	int pm_obstacle_count = 0;

public:
	OrblitNavigationSystem3D();
	virtual ~OrblitNavigationSystem3D();

	void add_command(SetCommand3D *command);

	virtual TypedArray<RID> get_maps() const override;

	virtual RID map_create() override;
	COMMAND_2(map_set_active, RID, in_map, bool, in_active);
	virtual bool map_is_active(RID in_map) const override;

	COMMAND_2(map_set_up, RID, in_map, Vector3, in_up);
	virtual Vector3 map_get_up(RID in_map) const override;

	COMMAND_2(map_set_cell_size, RID, in_map, real_t, in_cell_size);
	virtual real_t map_get_cell_size(RID in_map) const override;

	COMMAND_2(map_set_cell_height, RID, in_map, real_t, in_cell_height);
	virtual real_t map_get_cell_height(RID in_map) const override;

	COMMAND_2(map_set_merge_rasterizer_cell_scale, RID, in_map, float, in_value);
	virtual float map_get_merge_rasterizer_cell_scale(RID in_map) const override;

	COMMAND_2(map_set_use_edge_connections, RID, in_map, bool, in_enabled);
	virtual bool map_get_use_edge_connections(RID in_map) const override;

	COMMAND_2(map_set_edge_connection_margin, RID, in_map, real_t, in_connection_margin);
	virtual real_t map_get_edge_connection_margin(RID in_map) const override;

	COMMAND_2(map_set_link_connection_radius, RID, in_map, real_t, in_connection_radius);
	virtual real_t map_get_link_connection_radius(RID in_map) const override;

	virtual Vector<Vector3> map_get_path(RID in_map, Vector3 in_origin, Vector3 in_destination, bool in_optimize, uint32_t in_navigation_layers = 1) override;

	virtual Vector3 map_get_closest_point_to_segment(RID in_map, const Vector3 &in_from, const Vector3 &in_to, const bool in_use_collision = false) const override;
	virtual Vector3 map_get_closest_point(RID in_map, const Vector3 &in_point) const override;
	virtual Vector3 map_get_closest_point_normal(RID in_map, const Vector3 &in_point) const override;
	virtual RID map_get_closest_point_owner(RID in_map, const Vector3 &in_point) const override;

	virtual TypedArray<RID> map_get_links(RID in_map) const override;
	virtual TypedArray<RID> map_get_regions(RID in_map) const override;
	virtual TypedArray<RID> map_get_agents(RID in_map) const override;
	virtual TypedArray<RID> map_get_obstacles(RID in_map) const override;

	virtual uint32_t map_get_iteration_id(RID in_map) const override;

	COMMAND_2(map_set_use_async_iterations, RID, in_map, bool, in_enabled);
	virtual bool map_get_use_async_iterations(RID in_map) const override;

	virtual Vector3 map_get_random_point(RID in_map, uint32_t in_navigation_layers, bool in_uniformly) const override;

	virtual RID region_create() override;
	virtual uint32_t region_get_iteration_id(RID in_region_arg) const override;

	COMMAND_2(region_set_use_async_iterations, RID, in_region_arg, bool, in_enabled);
	virtual bool region_get_use_async_iterations(RID in_region_arg) const override;

	COMMAND_2(region_set_enabled, RID, in_region_arg, bool, in_enabled);
	virtual bool region_get_enabled(RID in_region_arg) const override;

	COMMAND_2(region_set_use_edge_connections, RID, in_region_arg, bool, in_enabled);
	virtual bool region_get_use_edge_connections(RID in_region_arg) const override;

	COMMAND_2(region_set_enter_cost, RID, in_region_arg, real_t, in_enter_cost);
	virtual real_t region_get_enter_cost(RID in_region_arg) const override;
	COMMAND_2(region_set_travel_cost, RID, in_region_arg, real_t, in_travel_cost);
	virtual real_t region_get_travel_cost(RID in_region_arg) const override;

	COMMAND_2(region_set_owner_id, RID, in_region_arg, ObjectID, in_owner_id);
	virtual ObjectID region_get_owner_id(RID in_region_arg) const override;

	virtual bool region_owns_point(RID in_region_arg, const Vector3 &in_point) const override;

	COMMAND_2(region_set_map, RID, in_region_arg, RID, in_map);
	virtual RID region_get_map(RID in_region_arg) const override;
	COMMAND_2(region_set_navigation_layers, RID, in_region_arg, uint32_t, in_navigation_layers);
	virtual uint32_t region_get_navigation_layers(RID in_region_arg) const override;
	COMMAND_2(region_set_transform, RID, in_region_arg, Transform3D, in_transform);
	virtual Transform3D region_get_transform(RID in_region_arg) const override;
	COMMAND_2(region_set_navigation_mesh, RID, in_region_arg, Ref<NavigationMesh>, in_navigation_mesh);
	virtual int region_get_connections_count(RID in_region_arg) const override;
	virtual Vector3 region_get_connection_pathway_start(RID in_region_arg, int in_connection_id) const override;
	virtual Vector3 region_get_connection_pathway_end(RID in_region_arg, int in_connection_id) const override;
	virtual Vector3 region_get_closest_point_to_segment(RID in_region_arg, const Vector3 &in_from, const Vector3 &in_to, bool in_use_collision = false) const override;
	virtual Vector3 region_get_closest_point(RID in_region_arg, const Vector3 &in_point) const override;
	virtual Vector3 region_get_closest_point_normal(RID in_region_arg, const Vector3 &in_point) const override;
	virtual Vector3 region_get_random_point(RID in_region_arg, uint32_t in_navigation_layers, bool in_uniformly) const override;
	virtual AABB region_get_bounds(RID in_region_arg) const override;

	virtual RID link_create() override;
	virtual uint32_t link_get_iteration_id(RID in_link) const override;
	COMMAND_2(link_set_map, RID, in_link, RID, in_map);
	virtual RID link_get_map(RID in_link) const override;
	COMMAND_2(link_set_enabled, RID, in_link, bool, in_enabled);
	virtual bool link_get_enabled(RID in_link) const override;
	COMMAND_2(link_set_bidirectional, RID, in_link, bool, in_bidirectional);
	virtual bool link_is_bidirectional(RID in_link) const override;
	COMMAND_2(link_set_navigation_layers, RID, in_link, uint32_t, in_navigation_layers);
	virtual uint32_t link_get_navigation_layers(RID in_link) const override;
	COMMAND_2(link_set_start_position, RID, in_link, Vector3, in_position);
	virtual Vector3 link_get_start_position(RID in_link) const override;
	COMMAND_2(link_set_end_position, RID, in_link, Vector3, in_position);
	virtual Vector3 link_get_end_position(RID in_link) const override;
	COMMAND_2(link_set_enter_cost, RID, in_link, real_t, in_enter_cost);
	virtual real_t link_get_enter_cost(RID in_link) const override;
	COMMAND_2(link_set_travel_cost, RID, in_link, real_t, in_travel_cost);
	virtual real_t link_get_travel_cost(RID in_link) const override;
	COMMAND_2(link_set_owner_id, RID, in_link, ObjectID, in_owner_id);
	virtual ObjectID link_get_owner_id(RID in_link) const override;

	virtual RID agent_create() override;
	COMMAND_2(agent_set_avoidance_enabled, RID, in_agent, bool, in_enabled);
	virtual bool agent_get_avoidance_enabled(RID in_agent) const override;
	COMMAND_2(agent_set_use_3d_avoidance, RID, in_agent, bool, in_enabled);
	virtual bool agent_get_use_3d_avoidance(RID in_agent) const override;
	COMMAND_2(agent_set_map, RID, in_agent, RID, in_map);
	virtual RID agent_get_map(RID in_agent) const override;
	COMMAND_2(agent_set_paused, RID, in_agent, bool, in_paused);
	virtual bool agent_get_paused(RID in_agent) const override;
	COMMAND_2(agent_set_neighbor_distance, RID, in_agent, real_t, in_distance);
	virtual real_t agent_get_neighbor_distance(RID in_agent) const override;
	COMMAND_2(agent_set_max_neighbors, RID, in_agent, int, in_count);
	virtual int agent_get_max_neighbors(RID in_agent) const override;
	COMMAND_2(agent_set_time_horizon_agents, RID, in_agent, real_t, in_time_horizon);
	virtual real_t agent_get_time_horizon_agents(RID in_agent) const override;
	COMMAND_2(agent_set_time_horizon_obstacles, RID, in_agent, real_t, in_time_horizon);
	virtual real_t agent_get_time_horizon_obstacles(RID in_agent) const override;
	COMMAND_2(agent_set_radius, RID, in_agent, real_t, in_radius);
	virtual real_t agent_get_radius(RID in_agent) const override;
	COMMAND_2(agent_set_height, RID, in_agent, real_t, in_height_arg);
	virtual real_t agent_get_height(RID in_agent) const override;
	COMMAND_2(agent_set_max_speed, RID, in_agent, real_t, in_max_speed);
	virtual real_t agent_get_max_speed(RID in_agent) const override;
	COMMAND_2(agent_set_velocity, RID, in_agent, Vector3, in_velocity);
	virtual Vector3 agent_get_velocity(RID in_agent) const override;
	COMMAND_2(agent_set_velocity_forced, RID, in_agent, Vector3, in_velocity);
	COMMAND_2(agent_set_position, RID, in_agent, Vector3, in_position);
	virtual Vector3 agent_get_position(RID in_agent) const override;
	virtual bool agent_is_map_changed(RID in_agent) const override;
	COMMAND_2(agent_set_avoidance_callback, RID, in_agent, Callable, in_callback);
	virtual bool agent_has_avoidance_callback(RID in_agent) const override;
	COMMAND_2(agent_set_avoidance_layers, RID, in_agent, uint32_t, in_layers);
	virtual uint32_t agent_get_avoidance_layers(RID in_agent) const override;
	COMMAND_2(agent_set_avoidance_mask, RID, in_agent, uint32_t, in_mask_arg);
	virtual uint32_t agent_get_avoidance_mask(RID in_agent) const override;
	COMMAND_2(agent_set_avoidance_priority, RID, in_agent, real_t, in_priority);
	virtual real_t agent_get_avoidance_priority(RID in_agent) const override;

	virtual RID obstacle_create() override;
	COMMAND_2(obstacle_set_avoidance_enabled, RID, in_obstacle, bool, in_enabled);
	virtual bool obstacle_get_avoidance_enabled(RID in_obstacle) const override;
	COMMAND_2(obstacle_set_use_3d_avoidance, RID, in_obstacle, bool, in_enabled);
	virtual bool obstacle_get_use_3d_avoidance(RID in_obstacle) const override;
	COMMAND_2(obstacle_set_map, RID, in_obstacle, RID, in_map);
	virtual RID obstacle_get_map(RID in_obstacle) const override;
	COMMAND_2(obstacle_set_paused, RID, in_obstacle, bool, in_paused);
	virtual bool obstacle_get_paused(RID in_obstacle) const override;
	COMMAND_2(obstacle_set_radius, RID, in_obstacle, real_t, in_radius);
	virtual real_t obstacle_get_radius(RID in_obstacle) const override;
	COMMAND_2(obstacle_set_velocity, RID, in_obstacle, Vector3, in_velocity);
	virtual Vector3 obstacle_get_velocity(RID in_obstacle) const override;
	COMMAND_2(obstacle_set_position, RID, in_obstacle, Vector3, in_position);
	virtual Vector3 obstacle_get_position(RID in_obstacle) const override;
	COMMAND_2(obstacle_set_height, RID, in_obstacle, real_t, in_height_arg);
	virtual real_t obstacle_get_height(RID in_obstacle) const override;
	virtual void obstacle_set_vertices(RID in_obstacle, const Vector<Vector3> &in_vertices) override;
	virtual Vector<Vector3> obstacle_get_vertices(RID in_obstacle) const override;
	COMMAND_2(obstacle_set_avoidance_layers, RID, in_obstacle, uint32_t, in_layers);
	virtual uint32_t obstacle_get_avoidance_layers(RID in_obstacle) const override;

	virtual void parse_source_geometry_data(const Ref<NavigationMesh> &in_navigation_mesh, const Ref<NavigationMeshSourceGeometryData3D> &in_source_geometry_data, Entity *in_root_node, const Callable &in_callback = Callable()) override;
	virtual void bake_from_source_geometry_data(const Ref<NavigationMesh> &in_navigation_mesh, const Ref<NavigationMeshSourceGeometryData3D> &in_source_geometry_data, const Callable &in_callback = Callable()) override;
	virtual void bake_from_source_geometry_data_async(const Ref<NavigationMesh> &in_navigation_mesh, const Ref<NavigationMeshSourceGeometryData3D> &in_source_geometry_data, const Callable &in_callback = Callable()) override;
	virtual bool is_baking_navigation_mesh(Ref<NavigationMesh> in_navigation_mesh) const override;
	virtual String get_baking_navigation_mesh_state_msg(Ref<NavigationMesh> in_navigation_mesh) const override;

	virtual RID source_geometry_parser_create() override;
	virtual void source_geometry_parser_set_callback(RID in_parser, const Callable &in_callback) override;

	virtual Vector<Vector3> simplify_path(const Vector<Vector3> &in_path, real_t in_epsilon) override;

public:
	COMMAND_1(free_rid, RID, in_object);

	virtual void set_active(bool in_active) override;

	void flush_queries();

	virtual void process(double in_delta_time) override;
	virtual void physics_process(double in_delta_time) override;
	virtual void init() override;
	virtual void sync() override;
	virtual void finish() override;

	virtual void query_path(const Ref<NavigationPathQueryParameters3D> &in_query_parameters, Ref<NavigationPathQueryResult3D> in_query_result, const Callable &in_callback = Callable()) override;

	int get_process_info(ProcessInfo in_info) const override;

private:
	void internal_free_agent(RID in_object);
	void internal_free_obstacle(RID in_object);
};

#undef COMMAND_1
#undef COMMAND_2
