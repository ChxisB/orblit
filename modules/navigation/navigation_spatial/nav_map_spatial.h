/**************************************************************************/
/*  nav_map_spatial.h                                                     */

#pragma once

#include "nav_rid_spatial.h"
#include "nav_utils_spatial.h"
#include "spatial/nav_map_iteration_spatial.h"
#include "spatial/nav_mesh_queries_spatial.h"

#include "core/containers/locked_self_list.h"
#include "core/math/math_defs.h"
#include "core/object/worker_thread_pool.h"
#include "systems/navigation_spatial/navigation_constants_spatial.h"

#include <KdTree2d.h>
#include <KdTree3d.h>
#include <RVOSimulator2d.h>
#include <RVOSimulator3d.h>

class NavLink3D;
class NavRegion3D;
class NavAgent3D;
class NavObstacle3D;

class NavMap3D final : public NavRid3D {
	Vector3 up = Vector3(0, 1, 0);

	// Vertices snap to a grid of this size before polygon edges are matched.
	real_t cell_size = NavigationDefaults3D::NAV_MESH_CELL_SIZE;
	real_t cell_height = NavigationDefaults3D::NAV_MESH_CELL_HEIGHT;
	// Regions are merged on a finer grid than the one they were baked on.
	float merge_rasterizer_cell_scale = 0.1;
	Vector3 merge_rasterizer_cell_size = Vector3(cell_size, cell_height, cell_size);

	bool use_edge_connections = true;
	real_t edge_connection_margin = NavigationDefaults3D::EDGE_CONNECTION_MARGIN;
	real_t link_connection_radius = NavigationDefaults3D::LINK_CONNECTION_RADIUS;

	// Every region has to rebuild its polygons.
	bool map_settings_dirty = true;

	LocalVector<NavRegion3D *> regions;
	LocalVector<NavLink3D *> links;
	LocalVector<NavAgent3D *> agents;
	LocalVector<NavObstacle3D *> obstacles;

	// The agents that steer around others, split by the kind of avoidance.
	LocalVector<NavAgent3D *> active_2d_avoidance_agents;
	LocalVector<NavAgent3D *> active_3d_avoidance_agents;
	RVO2D::RVOSimulator2D rvo_simulation_2d;
	RVO3D::RVOSimulator3D rvo_simulation_3d;
	bool agents_dirty = true;
	bool obstacles_dirty = true;
	bool avoidance_use_multiple_threads = true;
	bool avoidance_use_high_priority_threads = true;

	Nav3D::PerformanceData performance_data;

	// What changed since the last sync. Filled from any thread.
	struct {
		LockedSelfList<NavRegion3D> regions;
		LockedSelfList<NavLink3D> links;
		LockedSelfList<NavAgent3D> agents;
		LockedSelfList<NavObstacle3D> obstacles;
	} sync_dirty_requests;

	// Regions with a build running on a worker thread.
	LockedSelfList<NavRegion3D> async_regions;

	// Queries read one slot while the next one is built in the other.
	LocalVector<NavMapIteration3D> iteration_slots;
	uint32_t iteration_slot_index = 0;
	mutable RWLock iteration_slot_rwlock;
	uint32_t iteration_id = 0;

	NavMapIterationBuild3D iteration_build;
	WorkerThreadPool::TaskID iteration_build_thread_task_id = WorkerThreadPool::INVALID_TASK_ID;
	bool use_async_iterations = true;
	bool iteration_dirty = true;
	bool iteration_building = false;
	bool iteration_ready = false;

public:
	NavMap3D();
	~NavMap3D();

	uint32_t get_iteration_id() const { return iteration_id; }

	void set_up(Vector3 in_up);
	Vector3 get_up() const { return up; }

	void set_cell_size(real_t in_cell_size);
	real_t get_cell_size() const { return cell_size; }

	void set_cell_height(real_t in_cell_height);
	real_t get_cell_height() const { return cell_height; }

	void set_merge_rasterizer_cell_scale(float in_scale);
	float get_merge_rasterizer_cell_scale() const { return merge_rasterizer_cell_scale; }
	const Vector3 &get_merge_rasterizer_cell_size() const { return merge_rasterizer_cell_size; }

	void set_use_edge_connections(bool in_enabled);
	bool get_use_edge_connections() const { return use_edge_connections; }

	void set_edge_connection_margin(real_t in_margin);
	real_t get_edge_connection_margin() const { return edge_connection_margin; }

	void set_link_connection_radius(real_t in_radius);
	real_t get_link_connection_radius() const { return link_connection_radius; }

	void set_use_async_iterations(bool in_enabled);
	bool get_use_async_iterations() const { return use_async_iterations; }

	void query_path(NavMeshQueries3D::NavMeshPathQueryTask3D &in_query_task);
	Vector3 get_closest_point_to_segment(const Vector3 &in_from, const Vector3 &in_to, const bool in_use_collision) const;
	Vector3 get_closest_point(const Vector3 &in_point) const;
	Vector3 get_closest_point_normal(const Vector3 &in_point) const;
	RID get_closest_point_owner(const Vector3 &in_point) const;
	Vector3 get_random_point(uint32_t in_navigation_layers, bool in_uniformly) const;

	void add_region(NavRegion3D *in_region);
	void remove_region(NavRegion3D *in_region);
	const LocalVector<NavRegion3D *> &get_regions() const { return regions; }

	void add_link(NavLink3D *in_link);
	void remove_link(NavLink3D *in_link);
	const LocalVector<NavLink3D *> &get_links() const { return links; }

	void add_agent(NavAgent3D *in_agent);
	void remove_agent(NavAgent3D *in_agent);
	const LocalVector<NavAgent3D *> &get_agents() const { return agents; }

	void set_agent_as_controlled(NavAgent3D *in_agent);
	void remove_agent_as_controlled(NavAgent3D *in_agent);

	void add_obstacle(NavObstacle3D *in_obstacle);
	void remove_obstacle(NavObstacle3D *in_obstacle);
	const LocalVector<NavObstacle3D *> &get_obstacles() const { return obstacles; }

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

	int get_region_connections_count(NavRegion3D *in_region) const;
	Vector3 get_region_connection_pathway_start(NavRegion3D *in_region, int in_connection_id) const;
	Vector3 get_region_connection_pathway_end(NavRegion3D *in_region, int in_connection_id) const;

	void add_region_async_thread_join_request(SelfList<NavRegion3D> *in_request) { async_regions.add(in_request); }
	void remove_region_async_thread_join_request(SelfList<NavRegion3D> *in_request) { async_regions.remove(in_request); }

	void add_region_sync_dirty_request(SelfList<NavRegion3D> *in_request) { sync_dirty_requests.regions.add(in_request); }
	void add_link_sync_dirty_request(SelfList<NavLink3D> *in_request) { sync_dirty_requests.links.add(in_request); }
	void add_agent_sync_dirty_request(SelfList<NavAgent3D> *in_request) { sync_dirty_requests.agents.add(in_request); }
	void add_obstacle_sync_dirty_request(SelfList<NavObstacle3D> *in_request) { sync_dirty_requests.obstacles.add(in_request); }

	void remove_region_sync_dirty_request(SelfList<NavRegion3D> *in_request) { sync_dirty_requests.regions.remove(in_request); }
	void remove_link_sync_dirty_request(SelfList<NavLink3D> *in_request) { sync_dirty_requests.links.remove(in_request); }
	void remove_agent_sync_dirty_request(SelfList<NavAgent3D> *in_request) { sync_dirty_requests.agents.remove(in_request); }
	void remove_obstacle_sync_dirty_request(SelfList<NavObstacle3D> *in_request) { sync_dirty_requests.obstacles.remove(in_request); }

private:
	template <typename Map, typename F>
	static auto _with_iteration(Map &in_map, F &&in_query);
	[[nodiscard]] bool _is_queryable() const;
	[[nodiscard]] Nav3D::Connection _get_region_connection(NavRegion3D *in_region, int in_connection_id) const;

	void _sync_dirty_map_update_requests();
	void _build_iteration();
	[[nodiscard]] NavMapIteration3D *_free_iteration_slot();
	void _fill_iteration(NavMapIteration3D &r_iteration);
	static void _build_iteration_threaded(void *in_arg);
	void _finish_async_build();
	void _publish_iteration();
	void _count_region_polygons();

	void _sync_avoidance();
	void _update_rvo_obstacles_tree_2d();
	void _update_rvo_agent_trees();
	void _step_agent_2d(uint32_t in_index, NavAgent3D **in_agents);
	void _step_agent_3d(uint32_t in_index, NavAgent3D **in_agents);
	void _step_agents(LocalVector<NavAgent3D *> &in_agents, void (NavMap3D::*in_step)(uint32_t, NavAgent3D **), const String &in_task_name);

	void _update_merge_rasterizer_cell_dimensions();
};
