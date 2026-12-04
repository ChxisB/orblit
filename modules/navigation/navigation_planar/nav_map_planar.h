/**************************************************************************/
/*  nav_map_planar.h                                                      */

#pragma once

#include "nav_rid_planar.h"
#include "nav_utils_planar.h"
#include "planar/nav_map_iteration_planar.h"
#include "planar/nav_mesh_queries_planar.h"

#include "core/containers/locked_self_list.h"
#include "core/math/math_defs.h"
#include "core/object/worker_thread_pool.h"
#include "systems/navigation_planar/navigation_constants_planar.h"

#include <KdTree2d.h>
#include <RVOSimulator2d.h>

class NavLink2D;
class NavRegion2D;
class NavAgent2D;
class NavObstacle2D;

class NavMap2D final : public NavRid2D {
	// Vertices snap to a grid of this size before polygon edges are matched.
	real_t cell_size = NavigationDefaults2D::NAV_MESH_CELL_SIZE;
	// Regions are merged on a finer grid than the one they were baked on.
	float merge_rasterizer_cell_scale = 0.1;
	Vector2 merge_rasterizer_cell_size = Vector2(cell_size, cell_size);

	bool use_edge_connections = true;
	real_t edge_connection_margin = NavigationDefaults2D::EDGE_CONNECTION_MARGIN;
	real_t link_connection_radius = NavigationDefaults2D::LINK_CONNECTION_RADIUS;

	// Every region has to rebuild its polygons.
	bool map_settings_dirty = true;

	LocalVector<NavRegion2D *> regions;
	LocalVector<NavLink2D *> links;
	LocalVector<NavAgent2D *> agents;
	LocalVector<NavObstacle2D *> obstacles;

	// The agents that steer around others.
	LocalVector<NavAgent2D *> active_avoidance_agents;
	RVO2D::RVOSimulator2D rvo_simulation;
	bool agents_dirty = true;
	bool obstacles_dirty = true;
	bool avoidance_use_multiple_threads = true;
	bool avoidance_use_high_priority_threads = true;

	Nav2D::PerformanceData performance_data;

	// What changed since the last sync. Filled from any thread.
	struct {
		LockedSelfList<NavRegion2D> regions;
		LockedSelfList<NavLink2D> links;
		LockedSelfList<NavAgent2D> agents;
		LockedSelfList<NavObstacle2D> obstacles;
	} sync_dirty_requests;

	// Regions with a build running on a worker thread.
	LockedSelfList<NavRegion2D> async_regions;

	// Queries read one slot while the next one is built in the other.
	LocalVector<NavMapIteration2D> iteration_slots;
	uint32_t iteration_slot_index = 0;
	mutable RWLock iteration_slot_rwlock;
	uint32_t iteration_id = 0;

	NavMapIterationBuild2D iteration_build;
	WorkerThreadPool::TaskID iteration_build_thread_task_id = WorkerThreadPool::INVALID_TASK_ID;
	bool use_async_iterations = true;
	bool iteration_dirty = true;
	bool iteration_building = false;
	bool iteration_ready = false;

public:
	NavMap2D();
	~NavMap2D();

	uint32_t get_iteration_id() const { return iteration_id; }

	void set_cell_size(real_t in_cell_size);
	real_t get_cell_size() const { return cell_size; }

	void set_merge_rasterizer_cell_scale(float in_scale);
	float get_merge_rasterizer_cell_scale() const { return merge_rasterizer_cell_scale; }
	const Vector2 &get_merge_rasterizer_cell_size() const { return merge_rasterizer_cell_size; }

	void set_use_edge_connections(bool in_enabled);
	bool get_use_edge_connections() const { return use_edge_connections; }

	void set_edge_connection_margin(real_t in_margin);
	real_t get_edge_connection_margin() const { return edge_connection_margin; }

	void set_link_connection_radius(real_t in_radius);
	real_t get_link_connection_radius() const { return link_connection_radius; }

	void set_use_async_iterations(bool in_enabled);
	bool get_use_async_iterations() const { return use_async_iterations; }

	void query_path(NavMeshQueries2D::NavMeshPathQueryTask2D &in_query_task);
	Vector2 get_closest_point(const Vector2 &in_point) const;
	RID get_closest_point_owner(const Vector2 &in_point) const;
	Vector2 get_random_point(uint32_t in_navigation_layers, bool in_uniformly) const;

	void add_region(NavRegion2D *in_region);
	void remove_region(NavRegion2D *in_region);
	const LocalVector<NavRegion2D *> &get_regions() const { return regions; }

	void add_link(NavLink2D *in_link);
	void remove_link(NavLink2D *in_link);
	const LocalVector<NavLink2D *> &get_links() const { return links; }

	void add_agent(NavAgent2D *in_agent);
	void remove_agent(NavAgent2D *in_agent);
	const LocalVector<NavAgent2D *> &get_agents() const { return agents; }

	void set_agent_as_controlled(NavAgent2D *in_agent);
	void remove_agent_as_controlled(NavAgent2D *in_agent);

	void add_obstacle(NavObstacle2D *in_obstacle);
	void remove_obstacle(NavObstacle2D *in_obstacle);
	const LocalVector<NavObstacle2D *> &get_obstacles() const { return obstacles; }

	void sync();
	void step(double in_delta_time);
	void dispatch_callbacks();

	int get_pm_region_count() const { return performance_data.pm_region_count; }
	int get_pm_agent_count() const { return performance_data.pm_agent_count; }
	int get_pm_link_count() const { return performance_data.pm_link_count; }
	int get_pm_polygon_count() const { return performance_data.pm_polygon_count; }
	int get_pm_edge_count() const { return performance_data.pm_edge_count; }
	int get_pm_edge_merge_count() const { return performance_data.pm_edge_merge_count; }
	int get_pm_edge_connection_count() const { return performance_data.pm_edge_connection_count; }
	int get_pm_edge_free_count() const { return performance_data.pm_edge_free_count; }
	int get_pm_obstacle_count() const { return performance_data.pm_obstacle_count; }

	int get_region_connections_count(NavRegion2D *in_region) const;
	Vector2 get_region_connection_pathway_start(NavRegion2D *in_region, int in_connection_id) const;
	Vector2 get_region_connection_pathway_end(NavRegion2D *in_region, int in_connection_id) const;

	void add_region_async_thread_join_request(SelfList<NavRegion2D> *in_request) { async_regions.add(in_request); }
	void remove_region_async_thread_join_request(SelfList<NavRegion2D> *in_request) { async_regions.remove(in_request); }

	void add_region_sync_dirty_request(SelfList<NavRegion2D> *in_request) { sync_dirty_requests.regions.add(in_request); }
	void add_link_sync_dirty_request(SelfList<NavLink2D> *in_request) { sync_dirty_requests.links.add(in_request); }
	void add_agent_sync_dirty_request(SelfList<NavAgent2D> *in_request) { sync_dirty_requests.agents.add(in_request); }
	void add_obstacle_sync_dirty_request(SelfList<NavObstacle2D> *in_request) { sync_dirty_requests.obstacles.add(in_request); }

	void remove_region_sync_dirty_request(SelfList<NavRegion2D> *in_request) { sync_dirty_requests.regions.remove(in_request); }
	void remove_link_sync_dirty_request(SelfList<NavLink2D> *in_request) { sync_dirty_requests.links.remove(in_request); }
	void remove_agent_sync_dirty_request(SelfList<NavAgent2D> *in_request) { sync_dirty_requests.agents.remove(in_request); }
	void remove_obstacle_sync_dirty_request(SelfList<NavObstacle2D> *in_request) { sync_dirty_requests.obstacles.remove(in_request); }

private:
	template <typename Map, typename F>
	static auto _with_iteration(Map &in_map, F &&in_query);
	[[nodiscard]] bool _is_queryable() const;
	[[nodiscard]] Nav2D::Connection _get_region_connection(NavRegion2D *in_region, int in_connection_id) const;

	void _sync_dirty_map_update_requests();
	void _build_iteration();
	[[nodiscard]] NavMapIteration2D *_free_iteration_slot();
	void _fill_iteration(NavMapIteration2D &r_iteration);
	static void _build_iteration_threaded(void *in_arg);
	void _finish_async_build();
	void _publish_iteration();
	void _count_region_polygons();

	void _sync_avoidance();
	void _update_rvo_obstacles_tree();
	void _update_rvo_agent_tree();
	void _step_agent(uint32_t in_index, NavAgent2D **in_agents);

	void _update_merge_rasterizer_cell_dimensions();
};
