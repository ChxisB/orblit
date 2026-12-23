/**************************************************************************/
/*  nav_map_spatial.cpp                                                   */

#include "nav_map_spatial.h"

#include "nav_agent_spatial.h"
#include "nav_link_spatial.h"
#include "nav_obstacle_spatial.h"
#include "nav_region_spatial.h"
#include "spatial/nav_map_builder_spatial.h"
#include "spatial/nav_region_iteration_spatial.h"

#include "core/config/project_settings.h"
#include "core/os/os.h"
#include "systems/navigation_spatial/navigation_system_spatial.h"

#include <Obstacle2d.h>

using namespace Nav3D;

namespace {

// A map has as many slots as queries it runs at once, and this waits for one.
NavMeshQueries3D::PathQuerySlot *_claim_path_query_slot_3d(NavMapIteration3D &in_iteration) {
	in_iteration.path_query_slots_semaphore.wait();
	MutexLock lock(in_iteration.path_query_slots_mutex);
	for (NavMeshQueries3D::PathQuerySlot &slot : in_iteration.path_query_slots) {
		if (!slot.in_use) {
			slot.in_use = true;
			return &slot;
		}
	}
	PRINT_ERROR("No unused NavMap3D path query slot found! This should never happen :(.");
	return nullptr;
}

// Takes null too, so that a failed claim still gives its place back.
void _release_path_query_slot_3d(NavMapIteration3D &in_iteration, NavMeshQueries3D::PathQuerySlot *in_slot) {
	if (in_slot) {
		MutexLock lock(in_iteration.path_query_slots_mutex);
		in_slot->in_use = false;
	}
	in_iteration.path_query_slots_semaphore.post();
}

// Null if the build does not know the region or the margin joins it to nothing.
const LocalVector<Connection> *_find_region_connections_3d(const NavMapIteration3D &in_iteration, NavRegion3D *in_region) {
	HashMap<NavRegion3D *, Ref<NavRegionIteration3D>>::ConstIterator region = in_iteration.region_ptr_to_region_iteration.find(in_region);
	if (!region) {
		return nullptr;
	}
	HashMap<const NavBaseIteration3D *, LocalVector<Connection>>::ConstIterator connections = in_iteration.external_region_connections.find(region->value.ptr());
	return connections ? &connections->value : nullptr;
}

// A blank connection stands for none, so both ends of its pathway read as zero.
Connection _region_connection_at_3d(const NavMapIteration3D &in_iteration, NavRegion3D *in_region, int in_id) {
	const LocalVector<Connection> *connections = _find_region_connections_3d(in_iteration, in_region);
	if (!connections) {
		return Connection();
	}
	RETURN_VALUE_IF_BAD_INDEX(in_id, int(connections->size()), Connection());
	return (*connections)[in_id];
}

// Adds one obstacle outline as a ring of linked corners. The avoidance library
// keeps raw pointers and its simulator deletes them.
void _append_rvo_ring_3d(const NavObstacle3D &in_obstacle, std::vector<RVO2D::Obstacle2D *> &r_corners) {
	const Vector3 &position = in_obstacle.get_position();
	std::vector<RVO2D::Vector2> points;
	points.reserve(in_obstacle.get_vertices().size());
	for (const Vector3 &vertex : in_obstacle.get_vertices()) {
#ifdef TOOLS_ENABLED
		if (vertex.y != 0) {
			PRINT_WARNING_ONCE("Y coordinates of static obstacle vertices are ignored. Please use obstacle position Y to change elevation of obstacle.");
		}
#endif
		points.emplace_back(vertex.x + position.x, vertex.z + position.z);
	}

	const size_t first = r_corners.size();
	const size_t count = points.size();
	for (size_t i = 0; i < count; i++) {
		const RVO2D::Vector2 &previous = points[(i + count - 1) % count];
		const RVO2D::Vector2 &next = points[(i + 1) % count];
		RVO2D::Obstacle2D *corner = new RVO2D::Obstacle2D();
		corner->point_ = points[i];
		corner->height_ = in_obstacle.get_height();
		corner->elevation_ = position.y;
		corner->avoidance_layers_ = in_obstacle.get_avoidance_layers();
		corner->id_ = r_corners.size();
		corner->unitDir_ = normalize(next - points[i]);
		// An outline of two points is a wall, which is convex at both ends.
		corner->isConvex_ = count == 2 || leftOf(previous, points[i], next) >= 0.0f;
		r_corners.push_back(corner);
	}
	for (size_t i = 0; i < count; i++) {
		RVO2D::Obstacle2D *corner = r_corners[first + i];
		corner->nextObstacle_ = r_corners[first + (i + 1) % count];
		corner->nextObstacle_->prevObstacle_ = corner;
	}
}

} // namespace

// The slot lock only covers the choice of slot. The read lock then holds that
// slot, so a long query never stops the map publishing a newer build.
template <typename Map, typename F>
auto NavMap3D::_with_iteration(Map &in_map, F &&in_query) {
	in_map.iteration_slot_rwlock.read_lock();
	auto &iteration = in_map.iteration_slots[in_map.iteration_slot_index];
	NavMapIterationRead3D read_lock(iteration);
	in_map.iteration_slot_rwlock.read_unlock();
	return in_query(iteration);
}

bool NavMap3D::_is_queryable() const {
	if (iteration_id != 0) {
		return true;
	}
#ifdef DEBUG_ENABLED
	PRINT_ERROR_ONCE("NavigationSystem navigation map query failed because it was made before first map synchronization.\n\
	NavigationSystem 'map_changed' signal can be used to receive update notifications.\n\
	NavigationSystem 'map_get_iteration_id()' can be used to check if a map has finished its newest iteration.");
#endif // DEBUG_ENABLED
	return false;
}

void NavMap3D::set_up(Vector3 in_up) {
	if (up == in_up) {
		return;
	}
	up = in_up;
	map_settings_dirty = true;
}

void NavMap3D::set_cell_size(real_t in_cell_size) {
	if (cell_size == in_cell_size) {
		return;
	}
	cell_size = MAX(in_cell_size, NavigationDefaults3D::NAV_MESH_CELL_SIZE_MIN);
	_update_merge_rasterizer_cell_dimensions();
}

void NavMap3D::set_cell_height(real_t in_cell_height) {
	if (cell_height == in_cell_height) {
		return;
	}
	cell_height = MAX(in_cell_height, NavigationDefaults3D::NAV_MESH_CELL_SIZE_MIN);
	_update_merge_rasterizer_cell_dimensions();
}

void NavMap3D::set_merge_rasterizer_cell_scale(float in_scale) {
	if (merge_rasterizer_cell_scale == in_scale) {
		return;
	}
	merge_rasterizer_cell_scale = MAX(MIN(in_scale, 0.1), NavigationDefaults3D::NAV_MESH_CELL_SIZE_MIN);
	_update_merge_rasterizer_cell_dimensions();
}

// A new merge grid means every region has to snap to it again.
void NavMap3D::_update_merge_rasterizer_cell_dimensions() {
	merge_rasterizer_cell_size = Vector3(cell_size, cell_height, cell_size) * merge_rasterizer_cell_scale;
	map_settings_dirty = true;
}

void NavMap3D::set_use_edge_connections(bool in_enabled) {
	if (use_edge_connections == in_enabled) {
		return;
	}
	use_edge_connections = in_enabled;
	iteration_dirty = true;
}

void NavMap3D::set_edge_connection_margin(real_t in_margin) {
	if (edge_connection_margin == in_margin) {
		return;
	}
	edge_connection_margin = in_margin;
	iteration_dirty = true;
}

void NavMap3D::set_link_connection_radius(real_t in_radius) {
	if (link_connection_radius == in_radius) {
		return;
	}
	link_connection_radius = in_radius;
	iteration_dirty = true;
}

void NavMap3D::set_use_async_iterations(bool in_enabled) {
#ifdef THREADS_ENABLED
	use_async_iterations = in_enabled;
#endif
}

void NavMap3D::query_path(NavMeshQueries3D::NavMeshPathQueryTask3D &in_query_task) {
	if (iteration_id == 0) {
		return;
	}
	_with_iteration(*this, [&in_query_task](NavMapIteration3D &iteration) {
		NavMeshQueries3D::PathQuerySlot *slot = _claim_path_query_slot_3d(iteration);
		if (slot) {
			in_query_task.path_query_slot = slot;
			in_query_task.map_up = iteration.map_up;
			NavMeshQueries3D::query_task_map_iteration_get_path(in_query_task, iteration);
			in_query_task.path_query_slot = nullptr;
		}
		_release_path_query_slot_3d(iteration, slot);
	});
}

Vector3 NavMap3D::get_closest_point_to_segment(const Vector3 &in_from, const Vector3 &in_to, const bool in_use_collision) const {
	if (!_is_queryable()) {
		return Vector3();
	}
	return _with_iteration(*this, [&](const NavMapIteration3D &iteration) {
		return NavMeshQueries3D::map_iteration_get_closest_point_to_segment(iteration, in_from, in_to, in_use_collision);
	});
}

Vector3 NavMap3D::get_closest_point(const Vector3 &in_point) const {
	if (!_is_queryable()) {
		return Vector3();
	}
	return _with_iteration(*this, [&in_point](const NavMapIteration3D &iteration) {
		return NavMeshQueries3D::map_iteration_get_closest_point(iteration, in_point);
	});
}

Vector3 NavMap3D::get_closest_point_normal(const Vector3 &in_point) const {
	if (!_is_queryable()) {
		return Vector3();
	}
	return _with_iteration(*this, [&in_point](const NavMapIteration3D &iteration) {
		return NavMeshQueries3D::map_iteration_get_closest_point_normal(iteration, in_point);
	});
}

RID NavMap3D::get_closest_point_owner(const Vector3 &in_point) const {
	if (!_is_queryable()) {
		return RID();
	}
	return _with_iteration(*this, [&in_point](const NavMapIteration3D &iteration) {
		return NavMeshQueries3D::map_iteration_get_closest_point_owner(iteration, in_point);
	});
}

Vector3 NavMap3D::get_random_point(uint32_t in_navigation_layers, bool in_uniformly) const {
	return _with_iteration(*this, [&](const NavMapIteration3D &iteration) {
		return NavMeshQueries3D::map_iteration_get_random_point(iteration, in_navigation_layers, in_uniformly);
	});
}

int NavMap3D::get_region_connections_count(NavRegion3D *in_region) const {
	RETURN_VALUE_IF_NULL(in_region, 0);
	return _with_iteration(*this, [in_region](const NavMapIteration3D &iteration) {
		const LocalVector<Connection> *connections = _find_region_connections_3d(iteration, in_region);
		return connections ? int(connections->size()) : 0;
	});
}

Connection NavMap3D::_get_region_connection(NavRegion3D *in_region, int in_connection_id) const {
	RETURN_VALUE_IF_NULL(in_region, Connection());
	return _with_iteration(*this, [in_region, in_connection_id](const NavMapIteration3D &iteration) {
		return _region_connection_at_3d(iteration, in_region, in_connection_id);
	});
}

Vector3 NavMap3D::get_region_connection_pathway_start(NavRegion3D *in_region, int in_connection_id) const {
	return _get_region_connection(in_region, in_connection_id).pathway_start;
}

Vector3 NavMap3D::get_region_connection_pathway_end(NavRegion3D *in_region, int in_connection_id) const {
	return _get_region_connection(in_region, in_connection_id).pathway_end;
}

void NavMap3D::add_region(NavRegion3D *in_region) {
	ASSERT_IN_DEV_BUILD(!regions.has(in_region));
	regions.push_back(in_region);
	iteration_dirty = true;
}

void NavMap3D::remove_region(NavRegion3D *in_region) {
	if (regions.erase_unordered(in_region)) {
		iteration_dirty = true;
	}
}

void NavMap3D::add_link(NavLink3D *in_link) {
	ASSERT_IN_DEV_BUILD(!links.has(in_link));
	links.push_back(in_link);
	iteration_dirty = true;
}

void NavMap3D::remove_link(NavLink3D *in_link) {
	if (links.erase_unordered(in_link)) {
		iteration_dirty = true;
	}
}

void NavMap3D::add_agent(NavAgent3D *in_agent) {
	if (agents.has(in_agent)) {
		return;
	}
	agents.push_back(in_agent);
	agents_dirty = true;
}

void NavMap3D::remove_agent(NavAgent3D *in_agent) {
	remove_agent_as_controlled(in_agent);
	if (agents.erase_unordered(in_agent)) {
		agents_dirty = true;
	}
}

void NavMap3D::set_agent_as_controlled(NavAgent3D *in_agent) {
	remove_agent_as_controlled(in_agent);
	// A paused agent comes back through here when it resumes.
	if (in_agent->get_paused()) {
		return;
	}
	LocalVector<NavAgent3D *> &controlled = in_agent->get_use_3d_avoidance() ? active_3d_avoidance_agents : active_2d_avoidance_agents;
	controlled.push_back(in_agent);
	agents_dirty = true;
}

void NavMap3D::remove_agent_as_controlled(NavAgent3D *in_agent) {
	const bool was_3d = active_3d_avoidance_agents.erase_unordered(in_agent);
	const bool was_2d = active_2d_avoidance_agents.erase_unordered(in_agent);
	agents_dirty = agents_dirty || was_3d || was_2d;
}

void NavMap3D::add_obstacle(NavObstacle3D *in_obstacle) {
	// A paused obstacle comes back through here when it resumes.
	if (in_obstacle->get_paused() || obstacles.has(in_obstacle)) {
		return;
	}
	obstacles.push_back(in_obstacle);
	obstacles_dirty = true;
}

void NavMap3D::remove_obstacle(NavObstacle3D *in_obstacle) {
	if (obstacles.erase_unordered(in_obstacle)) {
		obstacles_dirty = true;
	}
}

void NavMap3D::sync() {
	performance_data.pm_region_count = regions.size();
	performance_data.pm_agent_count = agents.size();
	performance_data.pm_link_count = links.size();
	performance_data.pm_obstacle_count = obstacles.size();

	// A region whose build has finished asks to be synced just below.
	async_regions.for_each([](NavRegion3D &region) { region.sync_async_tasks(); });
	_sync_dirty_map_update_requests();

	_build_iteration();
	_finish_async_build();
	if (iteration_ready) {
		_publish_iteration();
	}

	_sync_avoidance();
	_count_region_polygons();
}

void NavMap3D::_sync_dirty_map_update_requests() {
	if (map_settings_dirty) {
		for (NavRegion3D *region : regions) {
			region->scratch_polygons();
		}
		iteration_dirty = true;
		map_settings_dirty = false;
	}
	sync_dirty_requests.regions.drain([this](NavRegion3D &region) {
		iteration_dirty = region.sync() || iteration_dirty;
	});
	sync_dirty_requests.links.drain([this](NavLink3D &link) {
		iteration_dirty = link.sync() || iteration_dirty;
	});
}

NavMapIteration3D *NavMap3D::_free_iteration_slot() {
	RWLockRead read_lock(iteration_slot_rwlock);
	NavMapIteration3D &slot = iteration_slots[(iteration_slot_index + 1) % 2];
	// A long query can still be reading it from when it was published.
	return slot.users.get() == 0 ? &slot : nullptr;
}

void NavMap3D::_fill_iteration(NavMapIteration3D &r_iteration) {
	iteration_build.reset();
	iteration_build.merge_rasterizer_cell_size = merge_rasterizer_cell_size;
	iteration_build.use_edge_connections = use_edge_connections;
	iteration_build.edge_connection_margin = edge_connection_margin;
	iteration_build.link_connection_radius = link_connection_radius;
	iteration_build.map_iteration = &r_iteration;

	r_iteration.clear();
	r_iteration.map_up = up;
	for (NavRegion3D *region : regions) {
		const Ref<NavRegionIteration3D> region_iteration = region->get_iteration();
		r_iteration.region_iterations.push_back(region_iteration);
		r_iteration.region_ptr_to_region_iteration[region] = region_iteration;
	}
	for (NavLink3D *link : links) {
		r_iteration.link_iterations.push_back(link->get_iteration());
	}
}

void NavMap3D::_build_iteration() {
	if (!iteration_dirty || iteration_building || iteration_ready) {
		return;
	}
	NavMapIteration3D *iteration = _free_iteration_slot();
	if (!iteration) {
		return; // The next sync tries again.
	}
	// New queries go to the other slot, so this one is filled without a lock.
	iteration_dirty = false;
	iteration_building = true;
	_fill_iteration(*iteration);

	if (use_async_iterations) {
		iteration_build_thread_task_id = WorkerThreadPool::get_singleton()->add_native_task(&NavMap3D::_build_iteration_threaded, &iteration_build, true, CACHED_NAME("NavMapBuilder3D"));
		return;
	}
	NavMapBuilder3D::build_navmap_iteration(iteration_build);
	iteration_building = false;
	iteration_ready = true;
}

void NavMap3D::_build_iteration_threaded(void *in_arg) {
	NavMapBuilder3D::build_navmap_iteration(*static_cast<NavMapIterationBuild3D *>(in_arg));
}

// Looks only at the task. A build that was running when async iterations were
// switched off still has to be published.
void NavMap3D::_finish_async_build() {
	WorkerThreadPool *pool = WorkerThreadPool::get_singleton();
	if (iteration_build_thread_task_id == WorkerThreadPool::INVALID_TASK_ID || !pool->is_task_completed(iteration_build_thread_task_id)) {
		return;
	}
	pool->wait_for_task_completion(iteration_build_thread_task_id);
	iteration_build_thread_task_id = WorkerThreadPool::INVALID_TASK_ID;
	iteration_building = false;
	iteration_ready = true;
}

void NavMap3D::_publish_iteration() {
	performance_data.pm_edge_connection_count = iteration_build.performance_data.pm_edge_connection_count;
	performance_data.pm_edge_free_count = iteration_build.performance_data.pm_edge_free_count;
	// Zero means that no build has been published yet.
	iteration_id = iteration_id % UINT32_MAX + 1;
	{
		RWLockWrite write_lock(iteration_slot_rwlock);
		iteration_slot_index = (iteration_slot_index + 1) % 2;
	}
	iteration_ready = false;

	NavigationSystem3D::get_singleton()->emit_signal(CACHED_NAME("map_changed"), get_self());
}

void NavMap3D::_count_region_polygons() {
	performance_data.pm_polygon_count = 0;
	performance_data.pm_edge_count = 0;
	performance_data.pm_edge_merge_count = 0;
	for (NavRegion3D *region : regions) {
		performance_data.pm_polygon_count += region->get_pm_polygon_count();
		performance_data.pm_edge_count += region->get_pm_edge_count();
		performance_data.pm_edge_merge_count += region->get_pm_edge_merge_count();
	}
}

void NavMap3D::_sync_avoidance() {
	agents_dirty = agents_dirty || !sync_dirty_requests.agents.is_empty();
	sync_dirty_requests.agents.drain([](NavAgent3D &agent) { agent.sync(); });
	obstacles_dirty = obstacles_dirty || !sync_dirty_requests.obstacles.is_empty();
	sync_dirty_requests.obstacles.drain([](NavObstacle3D &obstacle) { obstacle.sync(); });

	if (obstacles_dirty) {
		_update_rvo_obstacles_tree_2d();
		obstacles_dirty = false;
	}
	if (agents_dirty) {
		_update_rvo_agent_trees();
		agents_dirty = false;
	}
}

void NavMap3D::_update_rvo_obstacles_tree_2d() {
	std::vector<RVO2D::Obstacle2D *> &corners = rvo_simulation_2d.obstacles_;
	for (RVO2D::Obstacle2D *corner : corners) {
		delete corner;
	}
	corners.clear();

	for (NavObstacle3D *obstacle : obstacles) {
		if (obstacle->is_avoidance_enabled() && obstacle->get_vertices().size() >= 2) {
			_append_rvo_ring_3d(*obstacle, corners);
		}
	}
	rvo_simulation_2d.kdTree_->buildObstacleTree(corners);
}

// The avoidance library builds its trees from std::vector.
void NavMap3D::_update_rvo_agent_trees() {
	std::vector<RVO2D::Agent2D *> agents_2d;
	agents_2d.reserve(active_2d_avoidance_agents.size());
	for (NavAgent3D *agent : active_2d_avoidance_agents) {
		agents_2d.push_back(agent->get_rvo_agent_2d());
	}
	rvo_simulation_2d.kdTree_->buildAgentTree(agents_2d);

	std::vector<RVO3D::Agent3D *> agents_3d;
	agents_3d.reserve(active_3d_avoidance_agents.size());
	for (NavAgent3D *agent : active_3d_avoidance_agents) {
		agents_3d.push_back(agent->get_rvo_agent_3d());
	}
	rvo_simulation_3d.kdTree_->buildAgentTree(agents_3d);
}

void NavMap3D::_step_agent_2d(uint32_t in_index, NavAgent3D **in_agents) {
	NavAgent3D *agent = in_agents[in_index];
	RVO2D::Agent2D *rvo_agent = agent->get_rvo_agent_2d();
	rvo_agent->computeNeighbors(&rvo_simulation_2d);
	rvo_agent->computeNewVelocity(&rvo_simulation_2d);
	rvo_agent->update(&rvo_simulation_2d);
	agent->update();
}

void NavMap3D::_step_agent_3d(uint32_t in_index, NavAgent3D **in_agents) {
	NavAgent3D *agent = in_agents[in_index];
	RVO3D::Agent3D *rvo_agent = agent->get_rvo_agent_3d();
	rvo_agent->computeNeighbors(&rvo_simulation_3d);
	rvo_agent->computeNewVelocity(&rvo_simulation_3d);
	rvo_agent->update(&rvo_simulation_3d);
	agent->update();
}

void NavMap3D::_step_agents(LocalVector<NavAgent3D *> &in_agents, void (NavMap3D::*in_step)(uint32_t, NavAgent3D **), const String &in_task_name) {
	if (in_agents.is_empty()) {
		return;
	}
	if (!avoidance_use_multiple_threads) {
		for (uint32_t i = 0; i < in_agents.size(); i++) {
			(this->*in_step)(i, in_agents.ptr());
		}
		return;
	}
	WorkerThreadPool *pool = WorkerThreadPool::get_singleton();
	const WorkerThreadPool::GroupID group = pool->add_template_group_task(this, in_step, in_agents.ptr(), in_agents.size(), -1, avoidance_use_high_priority_threads, in_task_name);
	pool->wait_for_group_task_completion(group);
}

void NavMap3D::step(double in_delta_time) {
	rvo_simulation_2d.setTimeStep(float(in_delta_time));
	rvo_simulation_3d.setTimeStep(float(in_delta_time));

	_step_agents(active_2d_avoidance_agents, &NavMap3D::_step_agent_2d, CACHED_NAME("RVOAvoidanceAgents2D"));
	_step_agents(active_3d_avoidance_agents, &NavMap3D::_step_agent_3d, CACHED_NAME("RVOAvoidanceAgents3D"));
}

void NavMap3D::dispatch_callbacks() {
	for (NavAgent3D *agent : active_2d_avoidance_agents) {
		agent->dispatch_avoidance_callback();
	}
	for (NavAgent3D *agent : active_3d_avoidance_agents) {
		agent->dispatch_avoidance_callback();
	}
}

NavMap3D::NavMap3D() {
	avoidance_use_multiple_threads = GET_PROJECT_SETTING("navigation/avoidance/thread_model/avoidance_use_multiple_threads");
	avoidance_use_high_priority_threads = GET_PROJECT_SETTING("navigation/avoidance/thread_model/avoidance_use_high_priority_threads");
#ifdef THREADS_ENABLED
	use_async_iterations = GET_PROJECT_SETTING("navigation/world/map_use_async_iterations");
#else
	use_async_iterations = false;
#endif

	const int processor_count = OS::get_singleton()->get_processor_count();
	const int requested_queries = GET_PROJECT_SETTING("navigation/pathfinding/max_threads");
	const int query_count = CLAMP(requested_queries < 0 ? processor_count : requested_queries, 1, processor_count);

	iteration_slots.resize(2);
	for (NavMapIteration3D &slot : iteration_slots) {
		slot.path_query_slots.resize(query_count);
		slot.path_query_slots_semaphore.post(query_count);
	}
}

NavMap3D::~NavMap3D() {
	if (iteration_build_thread_task_id != WorkerThreadPool::INVALID_TASK_ID) {
		WorkerThreadPool::get_singleton()->wait_for_task_completion(iteration_build_thread_task_id);
	}
}
