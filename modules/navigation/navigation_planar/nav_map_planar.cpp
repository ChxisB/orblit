/**************************************************************************/
/*  nav_map_planar.cpp                                                    */

#include "nav_map_planar.h"

#include "nav_agent_planar.h"
#include "nav_link_planar.h"
#include "nav_obstacle_planar.h"
#include "nav_region_planar.h"
#include "planar/nav_map_builder_planar.h"
#include "planar/nav_region_iteration_planar.h"

#include "core/config/project_settings.h"
#include "core/os/os.h"
#include "systems/navigation_planar/navigation_system_planar.h"

#include <Obstacle2d.h>

using namespace Nav2D;

namespace {

// A map has as many slots as queries it runs at once, and this waits for one.
NavMeshQueries2D::PathQuerySlot *_claim_path_query_slot_2d(NavMapIteration2D &in_iteration) {
	in_iteration.path_query_slots_semaphore.wait();
	MutexLock lock(in_iteration.path_query_slots_mutex);
	for (NavMeshQueries2D::PathQuerySlot &slot : in_iteration.path_query_slots) {
		if (!slot.in_use) {
			slot.in_use = true;
			return &slot;
		}
	}
	PRINT_ERROR("No unused NavMap2D path query slot found! This should never happen :(.");
	return nullptr;
}

// Takes null too, so that a failed claim still gives its place back.
void _release_path_query_slot_2d(NavMapIteration2D &in_iteration, NavMeshQueries2D::PathQuerySlot *in_slot) {
	if (in_slot) {
		MutexLock lock(in_iteration.path_query_slots_mutex);
		in_slot->in_use = false;
	}
	in_iteration.path_query_slots_semaphore.post();
}

// Null if the build does not know the region or the margin joins it to nothing.
const LocalVector<Connection> *_find_region_connections_2d(const NavMapIteration2D &in_iteration, NavRegion2D *in_region) {
	HashMap<NavRegion2D *, Ref<NavRegionIteration2D>>::ConstIterator region = in_iteration.region_ptr_to_region_iteration.find(in_region);
	if (!region) {
		return nullptr;
	}
	HashMap<const NavBaseIteration2D *, LocalVector<Connection>>::ConstIterator connections = in_iteration.external_region_connections.find(region->value.ptr());
	return connections ? &connections->value : nullptr;
}

// A blank connection stands for none, so both ends of its pathway read as zero.
Connection _region_connection_at_2d(const NavMapIteration2D &in_iteration, NavRegion2D *in_region, int in_id) {
	const LocalVector<Connection> *connections = _find_region_connections_2d(in_iteration, in_region);
	if (!connections) {
		return Connection();
	}
	RETURN_VALUE_IF_BAD_INDEX(in_id, int(connections->size()), Connection());
	return (*connections)[in_id];
}

// Adds one obstacle outline as a ring of linked corners. The avoidance library
// keeps raw pointers and its simulator deletes them.
void _append_rvo_ring_2d(const NavObstacle2D &in_obstacle, std::vector<RVO2D::Obstacle2D *> &r_corners) {
	const Vector2 position = in_obstacle.get_position();
	std::vector<RVO2D::Vector2> points;
	points.reserve(in_obstacle.get_vertices().size());
	for (const Vector2 &vertex : in_obstacle.get_vertices()) {
		points.emplace_back(vertex.x + position.x, vertex.y + position.y);
	}

	const size_t first = r_corners.size();
	const size_t count = points.size();
	for (size_t i = 0; i < count; i++) {
		const RVO2D::Vector2 &previous = points[(i + count - 1) % count];
		const RVO2D::Vector2 &next = points[(i + 1) % count];
		RVO2D::Obstacle2D *corner = new RVO2D::Obstacle2D();
		corner->point_ = points[i];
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
auto NavMap2D::_with_iteration(Map &in_map, F &&in_query) {
	in_map.iteration_slot_rwlock.read_lock();
	auto &iteration = in_map.iteration_slots[in_map.iteration_slot_index];
	NavMapIterationRead2D read_lock(iteration);
	in_map.iteration_slot_rwlock.read_unlock();
	return in_query(iteration);
}

bool NavMap2D::_is_queryable() const {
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

void NavMap2D::set_cell_size(real_t in_cell_size) {
	if (cell_size == in_cell_size) {
		return;
	}
	cell_size = MAX(in_cell_size, NavigationDefaults2D::NAV_MESH_CELL_SIZE_MIN);
	_update_merge_rasterizer_cell_dimensions();
}

void NavMap2D::set_merge_rasterizer_cell_scale(float in_scale) {
	if (merge_rasterizer_cell_scale == in_scale) {
		return;
	}
	merge_rasterizer_cell_scale = MAX(MIN(in_scale, 0.1), NavigationDefaults2D::NAV_MESH_CELL_SIZE_MIN);
	_update_merge_rasterizer_cell_dimensions();
}

// A new merge grid means every region has to snap to it again.
void NavMap2D::_update_merge_rasterizer_cell_dimensions() {
	merge_rasterizer_cell_size = Vector2(cell_size, cell_size) * merge_rasterizer_cell_scale;
	map_settings_dirty = true;
}

void NavMap2D::set_use_edge_connections(bool in_enabled) {
	if (use_edge_connections == in_enabled) {
		return;
	}
	use_edge_connections = in_enabled;
	iteration_dirty = true;
}

void NavMap2D::set_edge_connection_margin(real_t in_margin) {
	if (edge_connection_margin == in_margin) {
		return;
	}
	edge_connection_margin = in_margin;
	iteration_dirty = true;
}

void NavMap2D::set_link_connection_radius(real_t in_radius) {
	if (link_connection_radius == in_radius) {
		return;
	}
	link_connection_radius = in_radius;
	iteration_dirty = true;
}

void NavMap2D::set_use_async_iterations(bool in_enabled) {
#ifdef THREADS_ENABLED
	use_async_iterations = in_enabled;
#endif
}

void NavMap2D::query_path(NavMeshQueries2D::NavMeshPathQueryTask2D &in_query_task) {
	if (iteration_id == 0) {
		return;
	}
	_with_iteration(*this, [&in_query_task](NavMapIteration2D &iteration) {
		NavMeshQueries2D::PathQuerySlot *slot = _claim_path_query_slot_2d(iteration);
		if (slot) {
			in_query_task.path_query_slot = slot;
			NavMeshQueries2D::query_task_map_iteration_get_path(in_query_task, iteration);
			in_query_task.path_query_slot = nullptr;
		}
		_release_path_query_slot_2d(iteration, slot);
	});
}

Vector2 NavMap2D::get_closest_point(const Vector2 &in_point) const {
	if (!_is_queryable()) {
		return Vector2();
	}
	return _with_iteration(*this, [&in_point](const NavMapIteration2D &iteration) {
		return NavMeshQueries2D::map_iteration_get_closest_point(iteration, in_point);
	});
}

RID NavMap2D::get_closest_point_owner(const Vector2 &in_point) const {
	if (!_is_queryable()) {
		return RID();
	}
	return _with_iteration(*this, [&in_point](const NavMapIteration2D &iteration) {
		return NavMeshQueries2D::map_iteration_get_closest_point_owner(iteration, in_point);
	});
}

Vector2 NavMap2D::get_random_point(uint32_t in_navigation_layers, bool in_uniformly) const {
	return _with_iteration(*this, [&](const NavMapIteration2D &iteration) {
		return NavMeshQueries2D::map_iteration_get_random_point(iteration, in_navigation_layers, in_uniformly);
	});
}

int NavMap2D::get_region_connections_count(NavRegion2D *in_region) const {
	RETURN_VALUE_IF_NULL(in_region, 0);
	return _with_iteration(*this, [in_region](const NavMapIteration2D &iteration) {
		const LocalVector<Connection> *connections = _find_region_connections_2d(iteration, in_region);
		return connections ? int(connections->size()) : 0;
	});
}

Connection NavMap2D::_get_region_connection(NavRegion2D *in_region, int in_connection_id) const {
	RETURN_VALUE_IF_NULL(in_region, Connection());
	return _with_iteration(*this, [in_region, in_connection_id](const NavMapIteration2D &iteration) {
		return _region_connection_at_2d(iteration, in_region, in_connection_id);
	});
}

Vector2 NavMap2D::get_region_connection_pathway_start(NavRegion2D *in_region, int in_connection_id) const {
	return _get_region_connection(in_region, in_connection_id).pathway_start;
}

Vector2 NavMap2D::get_region_connection_pathway_end(NavRegion2D *in_region, int in_connection_id) const {
	return _get_region_connection(in_region, in_connection_id).pathway_end;
}

void NavMap2D::add_region(NavRegion2D *in_region) {
	ASSERT_IN_DEV_BUILD(!regions.has(in_region));
	regions.push_back(in_region);
	iteration_dirty = true;
}

void NavMap2D::remove_region(NavRegion2D *in_region) {
	if (regions.erase_unordered(in_region)) {
		iteration_dirty = true;
	}
}

void NavMap2D::add_link(NavLink2D *in_link) {
	ASSERT_IN_DEV_BUILD(!links.has(in_link));
	links.push_back(in_link);
	iteration_dirty = true;
}

void NavMap2D::remove_link(NavLink2D *in_link) {
	if (links.erase_unordered(in_link)) {
		iteration_dirty = true;
	}
}

void NavMap2D::add_agent(NavAgent2D *in_agent) {
	if (agents.has(in_agent)) {
		return;
	}
	agents.push_back(in_agent);
	agents_dirty = true;
}

void NavMap2D::remove_agent(NavAgent2D *in_agent) {
	remove_agent_as_controlled(in_agent);
	if (agents.erase_unordered(in_agent)) {
		agents_dirty = true;
	}
}

void NavMap2D::set_agent_as_controlled(NavAgent2D *in_agent) {
	remove_agent_as_controlled(in_agent);
	// A paused agent comes back through here when it resumes.
	if (in_agent->get_paused()) {
		return;
	}
	active_avoidance_agents.push_back(in_agent);
	agents_dirty = true;
}

void NavMap2D::remove_agent_as_controlled(NavAgent2D *in_agent) {
	if (active_avoidance_agents.erase_unordered(in_agent)) {
		agents_dirty = true;
	}
}

void NavMap2D::add_obstacle(NavObstacle2D *in_obstacle) {
	// A paused obstacle comes back through here when it resumes.
	if (in_obstacle->get_paused() || obstacles.has(in_obstacle)) {
		return;
	}
	obstacles.push_back(in_obstacle);
	obstacles_dirty = true;
}

void NavMap2D::remove_obstacle(NavObstacle2D *in_obstacle) {
	if (obstacles.erase_unordered(in_obstacle)) {
		obstacles_dirty = true;
	}
}

void NavMap2D::sync() {
	performance_data.pm_region_count = regions.size();
	performance_data.pm_agent_count = agents.size();
	performance_data.pm_link_count = links.size();
	performance_data.pm_obstacle_count = obstacles.size();

	// A region whose build has finished asks to be synced just below.
	async_regions.for_each([](NavRegion2D &region) { region.sync_async_tasks(); });
	_sync_dirty_map_update_requests();

	_build_iteration();
	_finish_async_build();
	if (iteration_ready) {
		_publish_iteration();
	}

	_sync_avoidance();
	_count_region_polygons();
}

void NavMap2D::_sync_dirty_map_update_requests() {
	if (map_settings_dirty) {
		for (NavRegion2D *region : regions) {
			region->scratch_polygons();
		}
		iteration_dirty = true;
		map_settings_dirty = false;
	}
	sync_dirty_requests.regions.drain([this](NavRegion2D &region) {
		iteration_dirty = region.sync() || iteration_dirty;
	});
	sync_dirty_requests.links.drain([this](NavLink2D &link) {
		iteration_dirty = link.sync() || iteration_dirty;
	});
}

NavMapIteration2D *NavMap2D::_free_iteration_slot() {
	RWLockRead read_lock(iteration_slot_rwlock);
	NavMapIteration2D &slot = iteration_slots[(iteration_slot_index + 1) % 2];
	// A long query can still be reading it from when it was published.
	return slot.users.get() == 0 ? &slot : nullptr;
}

void NavMap2D::_fill_iteration(NavMapIteration2D &r_iteration) {
	iteration_build.reset();
	iteration_build.merge_rasterizer_cell_size = merge_rasterizer_cell_size;
	iteration_build.use_edge_connections = use_edge_connections;
	iteration_build.edge_connection_margin = edge_connection_margin;
	iteration_build.link_connection_radius = link_connection_radius;
	iteration_build.map_iteration = &r_iteration;

	r_iteration.clear();
	for (NavRegion2D *region : regions) {
		const Ref<NavRegionIteration2D> region_iteration = region->get_iteration();
		r_iteration.region_iterations.push_back(region_iteration);
		r_iteration.region_ptr_to_region_iteration[region] = region_iteration;
	}
	for (NavLink2D *link : links) {
		r_iteration.link_iterations.push_back(link->get_iteration());
	}
}

void NavMap2D::_build_iteration() {
	if (!iteration_dirty || iteration_building || iteration_ready) {
		return;
	}
	NavMapIteration2D *iteration = _free_iteration_slot();
	if (!iteration) {
		return; // The next sync tries again.
	}
	// New queries go to the other slot, so this one is filled without a lock.
	iteration_dirty = false;
	iteration_building = true;
	_fill_iteration(*iteration);

	if (use_async_iterations) {
		iteration_build_thread_task_id = WorkerThreadPool::get_singleton()->add_native_task(&NavMap2D::_build_iteration_threaded, &iteration_build, true, CACHED_NAME("NavMapBuilder2D"));
		return;
	}
	NavMapBuilder2D::build_navmap_iteration(iteration_build);
	iteration_building = false;
	iteration_ready = true;
}

void NavMap2D::_build_iteration_threaded(void *in_arg) {
	NavMapBuilder2D::build_navmap_iteration(*static_cast<NavMapIterationBuild2D *>(in_arg));
}

// Looks only at the task. A build that was running when async iterations were
// switched off still has to be published.
void NavMap2D::_finish_async_build() {
	WorkerThreadPool *pool = WorkerThreadPool::get_singleton();
	if (iteration_build_thread_task_id == WorkerThreadPool::INVALID_TASK_ID || !pool->is_task_completed(iteration_build_thread_task_id)) {
		return;
	}
	pool->wait_for_task_completion(iteration_build_thread_task_id);
	iteration_build_thread_task_id = WorkerThreadPool::INVALID_TASK_ID;
	iteration_building = false;
	iteration_ready = true;
}

void NavMap2D::_publish_iteration() {
	performance_data.pm_edge_connection_count = iteration_build.performance_data.pm_edge_connection_count;
	performance_data.pm_edge_free_count = iteration_build.performance_data.pm_edge_free_count;
	// Zero means that no build has been published yet.
	iteration_id = iteration_id % UINT32_MAX + 1;
	{
		RWLockWrite write_lock(iteration_slot_rwlock);
		iteration_slot_index = (iteration_slot_index + 1) % 2;
	}
	iteration_ready = false;

	NavigationSystem2D::get_singleton()->emit_signal(CACHED_NAME("map_changed"), get_self());
}

void NavMap2D::_count_region_polygons() {
	performance_data.pm_polygon_count = 0;
	performance_data.pm_edge_count = 0;
	performance_data.pm_edge_merge_count = 0;
	for (NavRegion2D *region : regions) {
		performance_data.pm_polygon_count += region->get_pm_polygon_count();
		performance_data.pm_edge_count += region->get_pm_edge_count();
		performance_data.pm_edge_merge_count += region->get_pm_edge_merge_count();
	}
}

void NavMap2D::_sync_avoidance() {
	agents_dirty = agents_dirty || !sync_dirty_requests.agents.is_empty();
	sync_dirty_requests.agents.drain([](NavAgent2D &agent) { agent.sync(); });
	obstacles_dirty = obstacles_dirty || !sync_dirty_requests.obstacles.is_empty();
	sync_dirty_requests.obstacles.drain([](NavObstacle2D &obstacle) { obstacle.sync(); });

	if (obstacles_dirty) {
		_update_rvo_obstacles_tree();
		obstacles_dirty = false;
	}
	if (agents_dirty) {
		_update_rvo_agent_tree();
		agents_dirty = false;
	}
}

void NavMap2D::_update_rvo_obstacles_tree() {
	std::vector<RVO2D::Obstacle2D *> &corners = rvo_simulation.obstacles_;
	for (RVO2D::Obstacle2D *corner : corners) {
		delete corner;
	}
	corners.clear();

	for (NavObstacle2D *obstacle : obstacles) {
		if (obstacle->is_avoidance_enabled() && obstacle->get_vertices().size() >= 2) {
			_append_rvo_ring_2d(*obstacle, corners);
		}
	}
	rvo_simulation.kdTree_->buildObstacleTree(corners);
}

// The avoidance library builds its trees from std::vector.
void NavMap2D::_update_rvo_agent_tree() {
	std::vector<RVO2D::Agent2D *> rvo_agents;
	rvo_agents.reserve(active_avoidance_agents.size());
	for (NavAgent2D *agent : active_avoidance_agents) {
		rvo_agents.push_back(agent->get_rvo_agent());
	}
	rvo_simulation.kdTree_->buildAgentTree(rvo_agents);
}

void NavMap2D::_step_agent(uint32_t in_index, NavAgent2D **in_agents) {
	NavAgent2D *agent = in_agents[in_index];
	RVO2D::Agent2D *rvo_agent = agent->get_rvo_agent();
	rvo_agent->computeNeighbors(&rvo_simulation);
	rvo_agent->computeNewVelocity(&rvo_simulation);
	rvo_agent->update(&rvo_simulation);
	agent->update();
}

void NavMap2D::step(double in_delta_time) {
	rvo_simulation.setTimeStep(float(in_delta_time));
	if (active_avoidance_agents.is_empty()) {
		return;
	}
	if (!avoidance_use_multiple_threads) {
		for (uint32_t i = 0; i < active_avoidance_agents.size(); i++) {
			_step_agent(i, active_avoidance_agents.ptr());
		}
		return;
	}
	WorkerThreadPool *pool = WorkerThreadPool::get_singleton();
	const WorkerThreadPool::GroupID group = pool->add_template_group_task(this, &NavMap2D::_step_agent, active_avoidance_agents.ptr(), active_avoidance_agents.size(), -1, avoidance_use_high_priority_threads, CACHED_NAME("RVOAvoidanceAgents2D"));
	pool->wait_for_group_task_completion(group);
}

void NavMap2D::dispatch_callbacks() {
	for (NavAgent2D *agent : active_avoidance_agents) {
		agent->dispatch_avoidance_callback();
	}
}

NavMap2D::NavMap2D() {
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
	for (NavMapIteration2D &slot : iteration_slots) {
		slot.path_query_slots.resize(query_count);
		slot.path_query_slots_semaphore.post(query_count);
	}
}

NavMap2D::~NavMap2D() {
	if (iteration_build_thread_task_id != WorkerThreadPool::INVALID_TASK_ID) {
		WorkerThreadPool::get_singleton()->wait_for_task_completion(iteration_build_thread_task_id);
	}
}
