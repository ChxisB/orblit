/**************************************************************************/
/*  navigation_system_planar.h                                                */

#pragma once

#include "../nav_agent_planar.h"
#include "../nav_link_planar.h"
#include "../nav_map_planar.h"
#include "../nav_obstacle_planar.h"
#include "../nav_region_planar.h"

#include "core/containers/local_vector.h"
#include "core/containers/rid.h"
#include "core/containers/rid_owner.h"
#include "systems/navigation_planar/navigation_path_query_parameters_planar.h"
#include "systems/navigation_planar/navigation_path_query_result_planar.h"
#include "systems/navigation_planar/navigation_system_planar.h"

/// The commands are functions executed during the `sync` phase.

#define MERGE_INTERNAL(A, B) A##B
#define MERGE(A, B) MERGE_INTERNAL(A, B)

#define COMMAND_1(F_NAME, T_0, D_0) \
	virtual void F_NAME(T_0 D_0) override; \
	void MERGE(_cmd_, F_NAME)(T_0 D_0)

#define COMMAND_2(F_NAME, T_0, D_0, T_1, D_1) \
	virtual void F_NAME(T_0 D_0, T_1 D_1) override; \
	void MERGE(_cmd_, F_NAME)(T_0 D_0, T_1 D_1)

class OrblitNavigationSystem2D;
#ifdef CLIPPER2_ENABLED
class NavMeshGenerator2D;
#endif // CLIPPER2_ENABLED

struct SetCommand2D {
	virtual ~SetCommand2D() {}
	virtual void exec(OrblitNavigationSystem2D *in_server) = 0;
};

// This server exposes the `NavigationSystem3D` features in the 2D world.
class OrblitNavigationSystem2D : public NavigationSystem2D {
	ORBLIT_CLASS(OrblitNavigationSystem2D, NavigationSystem2D);

	Mutex commands_mutex;
	/// Mutex used to make any operation threadsafe.
	Mutex operations_mutex;

	LocalVector<SetCommand2D *> commands;

	mutable RID_Owner<NavLink2D> link_owner;
	mutable RID_Owner<NavMap2D> map_owner;
	mutable RID_Owner<NavRegion2D> region_owner;
	mutable RID_Owner<NavAgent2D> agent_owner;
	mutable RID_Owner<NavObstacle2D> obstacle_owner;

	bool active = true;
	LocalVector<NavMap2D *> active_maps;

#ifdef CLIPPER2_ENABLED
	NavMeshGenerator2D *navmesh_generator_2d = nullptr;
#endif // CLIPPER2_ENABLED

	// Performance Monitor.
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
	OrblitNavigationSystem2D();
	virtual ~OrblitNavigationSystem2D();

	void add_command(SetCommand2D *in_command);

	virtual TypedArray<RID> get_maps() const override;

	virtual RID map_create() override;
	COMMAND_2(map_set_active, RID, in_map, bool, in_active);
	virtual bool map_is_active(RID in_map) const override;

	COMMAND_2(map_set_cell_size, RID, in_map, real_t, in_cell_size);
	virtual real_t map_get_cell_size(RID in_map) const override;

	COMMAND_2(map_set_merge_rasterizer_cell_scale, RID, in_map, float, in_value);
	virtual float map_get_merge_rasterizer_cell_scale(RID in_map) const override;

	COMMAND_2(map_set_use_edge_connections, RID, in_map, bool, in_enabled);
	virtual bool map_get_use_edge_connections(RID in_map) const override;

	COMMAND_2(map_set_edge_connection_margin, RID, in_map, real_t, in_connection_margin);
	virtual real_t map_get_edge_connection_margin(RID in_map) const override;

	COMMAND_2(map_set_link_connection_radius, RID, in_map, real_t, in_connection_radius);
	virtual real_t map_get_link_connection_radius(RID in_map) const override;

	virtual Vector<Vector2> map_get_path(RID in_map, Vector2 in_origin, Vector2 in_destination, bool in_optimize, uint32_t in_navigation_layers = 1) override;

	virtual Vector2 map_get_closest_point(RID in_map, const Vector2 &in_point) const override;

	virtual RID map_get_closest_point_owner(RID in_map, const Vector2 &in_point) const override;

	virtual TypedArray<RID> map_get_links(RID in_map) const override;
	virtual TypedArray<RID> map_get_regions(RID in_map) const override;
	virtual TypedArray<RID> map_get_agents(RID in_map) const override;
	virtual TypedArray<RID> map_get_obstacles(RID in_map) const override;

	virtual uint32_t map_get_iteration_id(RID in_map) const override;

	COMMAND_2(map_set_use_async_iterations, RID, in_map, bool, in_enabled);
	virtual bool map_get_use_async_iterations(RID in_map) const override;

	virtual Vector2 map_get_random_point(RID in_map, uint32_t in_navigation_layers, bool in_uniformly) const override;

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

	virtual bool region_owns_point(RID in_region_arg, const Vector2 &in_point) const override;

	COMMAND_2(region_set_map, RID, in_region_arg, RID, in_map);
	virtual RID region_get_map(RID in_region_arg) const override;
	COMMAND_2(region_set_navigation_layers, RID, in_region_arg, uint32_t, in_navigation_layers);
	virtual uint32_t region_get_navigation_layers(RID in_region_arg) const override;
	COMMAND_2(region_set_transform, RID, in_region_arg, Transform2D, in_transform);
	virtual Transform2D region_get_transform(RID in_region_arg) const override;
	COMMAND_2(region_set_navigation_polygon, RID, in_region_arg, Ref<NavigationPolygon>, in_navigation_polygon);
	virtual int region_get_connections_count(RID in_region_arg) const override;
	virtual Vector2 region_get_connection_pathway_start(RID in_region_arg, int in_connection_id) const override;
	virtual Vector2 region_get_connection_pathway_end(RID in_region_arg, int in_connection_id) const override;
	virtual Vector2 region_get_closest_point(RID in_region_arg, const Vector2 &in_point) const override;
	virtual Vector2 region_get_random_point(RID in_region_arg, uint32_t in_navigation_layers, bool in_uniformly) const override;
	virtual Rect2 region_get_bounds(RID in_region_arg) const override;

	virtual RID link_create() override;
	virtual uint32_t link_get_iteration_id(RID in_link) const override;

	/// Set the map of this link.
	COMMAND_2(link_set_map, RID, in_link, RID, in_map);
	virtual RID link_get_map(RID in_link) const override;
	COMMAND_2(link_set_enabled, RID, in_link, bool, in_enabled);
	virtual bool link_get_enabled(RID in_link) const override;

	/// Set whether this link travels in both directions.
	COMMAND_2(link_set_bidirectional, RID, in_link, bool, in_bidirectional);
	virtual bool link_is_bidirectional(RID in_link) const override;

	/// Set the link's layers.
	COMMAND_2(link_set_navigation_layers, RID, in_link, uint32_t, in_navigation_layers);
	virtual uint32_t link_get_navigation_layers(RID in_link) const override;

	/// Set the start position of the link.
	COMMAND_2(link_set_start_position, RID, in_link, Vector2, in_position);
	virtual Vector2 link_get_start_position(RID in_link) const override;

	/// Set the end position of the link.
	COMMAND_2(link_set_end_position, RID, in_link, Vector2, in_position);
	virtual Vector2 link_get_end_position(RID in_link) const override;

	/// Set the enter cost of the link.
	COMMAND_2(link_set_enter_cost, RID, in_link, real_t, in_enter_cost);
	virtual real_t link_get_enter_cost(RID in_link) const override;

	/// Set the travel cost of the link.
	COMMAND_2(link_set_travel_cost, RID, in_link, real_t, in_travel_cost);
	virtual real_t link_get_travel_cost(RID in_link) const override;

	/// Set the node which manages this link.
	COMMAND_2(link_set_owner_id, RID, in_link, ObjectID, in_owner_id);
	virtual ObjectID link_get_owner_id(RID in_link) const override;

	/// Creates the agent.
	virtual RID agent_create() override;

	/// Put the agent in the map.
	COMMAND_2(agent_set_map, RID, in_agent, RID, in_map);
	virtual RID agent_get_map(RID in_agent) const override;

	COMMAND_2(agent_set_paused, RID, in_agent, bool, in_paused);
	virtual bool agent_get_paused(RID in_agent) const override;

	COMMAND_2(agent_set_avoidance_enabled, RID, in_agent, bool, in_enabled);
	virtual bool agent_get_avoidance_enabled(RID in_agent) const override;

	/// The maximum distance (center point to
	/// center point) to other agents this agent
	/// takes into account in the navigation. The
	/// larger this number, the longer the running
	/// time of the simulation. If the number is too
	/// low, the simulation will not be safe.
	/// Must be non-negative.
	COMMAND_2(agent_set_neighbor_distance, RID, in_agent, real_t, in_distance);
	virtual real_t agent_get_neighbor_distance(RID in_agent) const override;

	/// The maximum number of other agents this
	/// agent takes into account in the navigation.
	/// The larger this number, the longer the
	/// running time of the simulation. If the
	/// number is too low, the simulation will not
	/// be safe.
	COMMAND_2(agent_set_max_neighbors, RID, in_agent, int, in_count);
	virtual int agent_get_max_neighbors(RID in_agent) const override;

	/// The minimal amount of time for which this
	/// agent's velocities that are computed by the
	/// simulation are safe with respect to other
	/// agents. The larger this number, the sooner
	/// this agent will respond to the presence of
	/// other agents, but the less freedom this
	/// agent has in choosing its velocities.
	/// Must be positive.
	COMMAND_2(agent_set_time_horizon_agents, RID, in_agent, real_t, in_time_horizon);
	virtual real_t agent_get_time_horizon_agents(RID in_agent) const override;
	COMMAND_2(agent_set_time_horizon_obstacles, RID, in_agent, real_t, in_time_horizon);
	virtual real_t agent_get_time_horizon_obstacles(RID in_agent) const override;

	/// The radius of this agent.
	/// Must be non-negative.
	COMMAND_2(agent_set_radius, RID, in_agent, real_t, in_radius);
	virtual real_t agent_get_radius(RID in_agent) const override;

	/// The maximum speed of this agent.
	/// Must be non-negative.
	COMMAND_2(agent_set_max_speed, RID, in_agent, real_t, in_max_speed);
	virtual real_t agent_get_max_speed(RID in_agent) const override;

	/// forces and agent velocity change in the avoidance simulation, adds simulation instability if done recklessly
	COMMAND_2(agent_set_velocity_forced, RID, in_agent, Vector2, in_velocity);

	/// The wanted velocity for the agent as a "suggestion" to the avoidance simulation.
	/// The simulation will try to fulfill this velocity wish if possible but may change the velocity depending on other agent's and obstacles'.
	COMMAND_2(agent_set_velocity, RID, in_agent, Vector2, in_velocity);
	virtual Vector2 agent_get_velocity(RID in_agent) const override;

	/// Position of the agent in world space.
	COMMAND_2(agent_set_position, RID, in_agent, Vector2, in_position);
	virtual Vector2 agent_get_position(RID in_agent) const override;

	/// Returns true if the map got changed the previous frame.
	virtual bool agent_is_map_changed(RID in_agent) const override;

	/// Callback called at the end of the RVO process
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
	COMMAND_2(obstacle_set_map, RID, in_obstacle, RID, in_map);
	virtual RID obstacle_get_map(RID in_obstacle) const override;
	COMMAND_2(obstacle_set_paused, RID, in_obstacle, bool, in_paused);
	virtual bool obstacle_get_paused(RID in_obstacle) const override;
	COMMAND_2(obstacle_set_radius, RID, in_obstacle, real_t, in_radius);
	virtual real_t obstacle_get_radius(RID in_obstacle) const override;
	COMMAND_2(obstacle_set_velocity, RID, in_obstacle, Vector2, in_velocity);
	virtual Vector2 obstacle_get_velocity(RID in_obstacle) const override;
	COMMAND_2(obstacle_set_position, RID, in_obstacle, Vector2, in_position);
	virtual Vector2 obstacle_get_position(RID in_obstacle) const override;
	COMMAND_2(obstacle_set_vertices, RID, in_obstacle, const Vector<Vector2> &, in_vertices);
	virtual Vector<Vector2> obstacle_get_vertices(RID in_obstacle) const override;
	COMMAND_2(obstacle_set_avoidance_layers, RID, in_obstacle, uint32_t, in_layers);
	virtual uint32_t obstacle_get_avoidance_layers(RID in_obstacle) const override;

	virtual void query_path(const Ref<NavigationPathQueryParameters2D> &in_query_parameters, Ref<NavigationPathQueryResult2D> in_query_result, const Callable &in_callback = Callable()) override;

	COMMAND_1(free_rid, RID, in_object);

	virtual void set_active(bool in_active) override;

	void flush_queries();

	virtual void process(double in_delta_time) override;
	virtual void physics_process(double in_delta_time) override;
	virtual void init() override;
	virtual void sync() override;
	virtual void finish() override;

	virtual int get_process_info(ProcessInfo in_info) const override;

	virtual void parse_source_geometry_data(const Ref<NavigationPolygon> &in_navigation_mesh, const Ref<NavigationMeshSourceGeometryData2D> &in_source_geometry_data, Entity *in_root_node, const Callable &in_callback = Callable()) override;
	virtual void bake_from_source_geometry_data(const Ref<NavigationPolygon> &in_navigation_mesh, const Ref<NavigationMeshSourceGeometryData2D> &in_source_geometry_data, const Callable &in_callback = Callable()) override;
	virtual void bake_from_source_geometry_data_async(const Ref<NavigationPolygon> &in_navigation_mesh, const Ref<NavigationMeshSourceGeometryData2D> &in_source_geometry_data, const Callable &in_callback = Callable()) override;
	virtual bool is_baking_navigation_polygon(Ref<NavigationPolygon> in_navigation_polygon) const override;

	virtual RID source_geometry_parser_create() override;
	virtual void source_geometry_parser_set_callback(RID in_parser, const Callable &in_callback) override;

	virtual Vector<Vector2> simplify_path(const Vector<Vector2> &in_path, real_t in_epsilon) override;

private:
	void internal_free_agent(RID in_object);
	void internal_free_obstacle(RID in_object);
};

#undef COMMAND_1
#undef COMMAND_2
