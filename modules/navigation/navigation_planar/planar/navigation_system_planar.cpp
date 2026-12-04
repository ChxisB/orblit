/**************************************************************************/
/*  navigation_system_planar.cpp                                              */

#include "navigation_system_planar.h"

#include "core/os/mutex.h"
#include "scene/resources/planar/navigation_mesh_source_geometry_data_planar.h"
#include "scene/stage/entity.h"

#include <cstdint>

#ifdef CLIPPER2_ENABLED
#include "nav_mesh_generator_planar.h"
#endif // CLIPPER2_ENABLED

#define COMMAND_1(F_NAME, T_0, D_0) \
	struct MERGE(F_NAME, _command_2d) : public SetCommand2D { \
		T_0 d_0; \
		MERGE(F_NAME, _command_2d) \
		(T_0 in_d_0) : \
				d_0(in_d_0) {} \
		virtual void exec(OrblitNavigationSystem2D *in_server) override { \
			in_server->MERGE(_cmd_, F_NAME)(d_0); \
		} \
	}; \
	void OrblitNavigationSystem2D::F_NAME(T_0 D_0) { \
		auto cmd = heap_new(MERGE(F_NAME, _command_2d)( \
				D_0)); \
		add_command(cmd); \
	} \
	void OrblitNavigationSystem2D::MERGE(_cmd_, F_NAME)(T_0 D_0)

#define COMMAND_2(F_NAME, T_0, D_0, T_1, D_1) \
	struct MERGE(F_NAME, _command_2d) : public SetCommand2D { \
		T_0 d_0; \
		T_1 d_1; \
		MERGE(F_NAME, _command_2d) \
		( \
				T_0 in_d_0, \
				T_1 in_d_1) : \
				d_0(in_d_0), \
				d_1(in_d_1) {} \
		virtual void exec(OrblitNavigationSystem2D *in_server) override { \
			in_server->MERGE(_cmd_, F_NAME)(d_0, d_1); \
		} \
	}; \
	void OrblitNavigationSystem2D::F_NAME(T_0 D_0, T_1 D_1) { \
		auto cmd = heap_new(MERGE(F_NAME, _command_2d)( \
				D_0, \
				D_1)); \
		add_command(cmd); \
	} \
	void OrblitNavigationSystem2D::MERGE(_cmd_, F_NAME)(T_0 D_0, T_1 D_1)

void OrblitNavigationSystem2D::init() {
#ifdef CLIPPER2_ENABLED
	navmesh_generator_2d = heap_new(NavMeshGenerator2D);
	RETURN_IF_NULL_MSG(navmesh_generator_2d, "Failed to init NavMeshGenerator2D.");
	RWLockRead read_lock(geometry_parser_rwlock);
	navmesh_generator_2d->set_generator_parsers(LocalVector<NavMeshGeometryParser2D *>(generator_parsers));
#endif // CLIPPER2_ENABLED
	// TODO
}

void OrblitNavigationSystem2D::sync() {
#ifdef CLIPPER2_ENABLED
	if (navmesh_generator_2d) {
		navmesh_generator_2d->sync();
	}
#endif // CLIPPER2_ENABLED
	// TODO
}

void OrblitNavigationSystem2D::finish() {
#ifdef CLIPPER2_ENABLED
	if (navmesh_generator_2d) {
		navmesh_generator_2d->finish();
		heap_delete(navmesh_generator_2d);
		navmesh_generator_2d = nullptr;
	}
#endif // CLIPPER2_ENABLED
	// TODO
}

void OrblitNavigationSystem2D::parse_source_geometry_data(const Ref<NavigationPolygon> &in_navigation_mesh, const Ref<NavigationMeshSourceGeometryData2D> &in_source_geometry_data, Entity *in_root_node, const Callable &in_callback) {
	RETURN_IF_MSG(!Thread::is_main_thread(), "The Stage can only be parsed on the main thread. Call this function from the main thread or use call_deferred().");
	RETURN_IF_MSG(in_navigation_mesh.is_null(), "Invalid navigation polygon.");
	RETURN_IF_NULL_MSG(in_root_node, "No parsing root node specified.");
	RETURN_IF_MSG(!in_root_node->is_inside_stage(), "The root node needs to be inside the Stage.");

#ifdef CLIPPER2_ENABLED
	RETURN_IF_NULL(NavMeshGenerator2D::get_singleton());
	NavMeshGenerator2D::get_singleton()->parse_source_geometry_data(in_navigation_mesh, in_source_geometry_data, in_root_node, in_callback);
#endif // CLIPPER2_ENABLED
}

void OrblitNavigationSystem2D::bake_from_source_geometry_data(const Ref<NavigationPolygon> &in_navigation_mesh, const Ref<NavigationMeshSourceGeometryData2D> &in_source_geometry_data, const Callable &in_callback) {
	RETURN_IF_MSG(in_navigation_mesh.is_null(), "Invalid navigation polygon.");
	RETURN_IF_MSG(in_source_geometry_data.is_null(), "Invalid NavigationMeshSourceGeometryData2D.");

#ifdef CLIPPER2_ENABLED
	RETURN_IF_NULL(NavMeshGenerator2D::get_singleton());
	NavMeshGenerator2D::get_singleton()->bake_from_source_geometry_data(in_navigation_mesh, in_source_geometry_data, in_callback);
#endif // CLIPPER2_ENABLED
}

void OrblitNavigationSystem2D::bake_from_source_geometry_data_async(const Ref<NavigationPolygon> &in_navigation_mesh, const Ref<NavigationMeshSourceGeometryData2D> &in_source_geometry_data, const Callable &in_callback) {
	RETURN_IF_MSG(in_navigation_mesh.is_null(), "Invalid navigation mesh.");
	RETURN_IF_MSG(in_source_geometry_data.is_null(), "Invalid NavigationMeshSourceGeometryData2D.");

#ifdef CLIPPER2_ENABLED
	RETURN_IF_NULL(NavMeshGenerator2D::get_singleton());
	NavMeshGenerator2D::get_singleton()->bake_from_source_geometry_data_async(in_navigation_mesh, in_source_geometry_data, in_callback);
#endif // CLIPPER2_ENABLED
}

bool OrblitNavigationSystem2D::is_baking_navigation_polygon(Ref<NavigationPolygon> in_navigation_polygon) const {
#ifdef CLIPPER2_ENABLED
	return NavMeshGenerator2D::get_singleton()->is_baking(in_navigation_polygon);
#else
	return false;
#endif
}

Vector<Vector2> OrblitNavigationSystem2D::simplify_path(const Vector<Vector2> &in_path, real_t in_epsilon) {
	if (in_path.size() <= 2) {
		return in_path;
	}

	in_epsilon = MAX(0.0, in_epsilon);

	LocalVector<Vector2> source_path;
	{
		source_path.resize(in_path.size());
		const Vector2 *r = in_path.ptr();
		for (uint32_t i = 0; i < in_path.size(); i++) {
			source_path[i] = r[i];
		}
	}

	LocalVector<uint32_t> simplified_path_indices = NavMeshQueries2D::get_simplified_path_indices(source_path, in_epsilon);

	uint32_t index_count = simplified_path_indices.size();

	Vector<Vector2> simplified_path;
	{
		simplified_path.resize(index_count);
		Vector2 *w = simplified_path.ptrw();
		const Vector2 *r = source_path.ptr();
		for (uint32_t i = 0; i < index_count; i++) {
			w[i] = r[simplified_path_indices[i]];
		}
	}

	return simplified_path;
}

OrblitNavigationSystem2D::OrblitNavigationSystem2D() {}

OrblitNavigationSystem2D::~OrblitNavigationSystem2D() {
	flush_queries();
}

void OrblitNavigationSystem2D::add_command(SetCommand2D *in_command) {
	MutexLock lock(commands_mutex);

	commands.push_back(in_command);
}

TypedArray<RID> OrblitNavigationSystem2D::get_maps() const {
	TypedArray<RID> all_map_rids;
	LocalVector<RID> maps_owned = map_owner.get_owned_list();
	uint32_t map_count = maps_owned.size();
	if (map_count) {
		all_map_rids.resize(map_count);
		for (uint32_t i = 0; i < map_count; i++) {
			all_map_rids[i] = maps_owned[i];
		}
	}
	return all_map_rids;
}

TypedArray<RID> OrblitNavigationSystem2D::map_get_links(RID in_map) const {
	TypedArray<RID> link_rids;
	const NavMap2D *map = map_owner.get_or_null(in_map);
	RETURN_VALUE_IF_NULL(map, link_rids);

	const LocalVector<NavLink2D *> &links = map->get_links();
	link_rids.resize(links.size());

	for (uint32_t i = 0; i < links.size(); i++) {
		link_rids[i] = links[i]->get_self();
	}
	return link_rids;
}

TypedArray<RID> OrblitNavigationSystem2D::map_get_regions(RID in_map) const {
	TypedArray<RID> regions_rids;
	const NavMap2D *map = map_owner.get_or_null(in_map);
	RETURN_VALUE_IF_NULL(map, regions_rids);

	const LocalVector<NavRegion2D *> &regions = map->get_regions();
	regions_rids.resize(regions.size());

	for (uint32_t i = 0; i < regions.size(); i++) {
		regions_rids[i] = regions[i]->get_self();
	}
	return regions_rids;
}

TypedArray<RID> OrblitNavigationSystem2D::map_get_agents(RID in_map) const {
	TypedArray<RID> agents_rids;
	const NavMap2D *map = map_owner.get_or_null(in_map);
	RETURN_VALUE_IF_NULL(map, agents_rids);

	const LocalVector<NavAgent2D *> &agents = map->get_agents();
	agents_rids.resize(agents.size());

	for (uint32_t i = 0; i < agents.size(); i++) {
		agents_rids[i] = agents[i]->get_self();
	}
	return agents_rids;
}

TypedArray<RID> OrblitNavigationSystem2D::map_get_obstacles(RID in_map) const {
	TypedArray<RID> obstacles_rids;
	const NavMap2D *map = map_owner.get_or_null(in_map);
	RETURN_VALUE_IF_NULL(map, obstacles_rids);
	const LocalVector<NavObstacle2D *> obstacles(map->get_obstacles());
	obstacles_rids.resize(obstacles.size());
	for (uint32_t i = 0; i < obstacles.size(); i++) {
		obstacles_rids[i] = obstacles[i]->get_self();
	}
	return obstacles_rids;
}

RID OrblitNavigationSystem2D::region_get_map(RID in_region_arg) const {
	NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_VALUE_IF_NULL(region, RID());

	if (region->get_map()) {
		return region->get_map()->get_self();
	}
	return RID();
}

RID OrblitNavigationSystem2D::agent_get_map(RID in_agent) const {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_VALUE_IF_NULL(agent, RID());

	if (agent->get_map()) {
		return agent->get_map()->get_self();
	}
	return RID();
}

RID OrblitNavigationSystem2D::map_create() {
	MutexLock lock(operations_mutex);

	RID rid = map_owner.make_rid();
	NavMap2D *map = map_owner.get_or_null(rid);
	map->set_self(rid);
	return rid;
}

COMMAND_2(map_set_active, RID, in_map, bool, in_active) {
	NavMap2D *map = map_owner.get_or_null(in_map);
	RETURN_IF_NULL(map);

	if (in_active) {
		if (!map_is_active(in_map)) {
			active_maps.push_back(map);
		}
	} else {
		int map_index = active_maps.find(map);
		RETURN_IF(map_index < 0);
		active_maps.remove_at(map_index);
	}
}

bool OrblitNavigationSystem2D::map_is_active(RID in_map) const {
	NavMap2D *map = map_owner.get_or_null(in_map);
	RETURN_VALUE_IF_NULL(map, false);

	return active_maps.has(map);
}

uint32_t OrblitNavigationSystem2D::map_get_iteration_id(RID in_map) const {
	NavMap2D *map = map_owner.get_or_null(in_map);
	RETURN_VALUE_IF_NULL(map, 0);

	return map->get_iteration_id();
}

COMMAND_2(map_set_use_async_iterations, RID, in_map, bool, in_enabled) {
	NavMap2D *map = map_owner.get_or_null(in_map);
	RETURN_IF_NULL(map);
	map->set_use_async_iterations(in_enabled);
}

bool OrblitNavigationSystem2D::map_get_use_async_iterations(RID in_map) const {
	const NavMap2D *map = map_owner.get_or_null(in_map);
	RETURN_VALUE_IF_NULL(map, false);

	return map->get_use_async_iterations();
}

COMMAND_2(map_set_cell_size, RID, in_map, real_t, in_cell_size) {
	NavMap2D *map = map_owner.get_or_null(in_map);
	RETURN_IF_NULL(map);

	map->set_cell_size(in_cell_size);
}

real_t OrblitNavigationSystem2D::map_get_cell_size(RID in_map) const {
	const NavMap2D *map = map_owner.get_or_null(in_map);
	RETURN_VALUE_IF_NULL(map, 0);

	return map->get_cell_size();
}

COMMAND_2(map_set_merge_rasterizer_cell_scale, RID, in_map, float, in_value) {
	NavMap2D *map = map_owner.get_or_null(in_map);
	RETURN_IF_NULL(map);

	map->set_merge_rasterizer_cell_scale(in_value);
}

float OrblitNavigationSystem2D::map_get_merge_rasterizer_cell_scale(RID in_map) const {
	NavMap2D *map = map_owner.get_or_null(in_map);
	RETURN_VALUE_IF_NULL(map, false);

	return map->get_merge_rasterizer_cell_scale();
}

COMMAND_2(map_set_use_edge_connections, RID, in_map, bool, in_enabled) {
	NavMap2D *map = map_owner.get_or_null(in_map);
	RETURN_IF_NULL(map);

	map->set_use_edge_connections(in_enabled);
}

bool OrblitNavigationSystem2D::map_get_use_edge_connections(RID in_map) const {
	NavMap2D *map = map_owner.get_or_null(in_map);
	RETURN_VALUE_IF_NULL(map, false);

	return map->get_use_edge_connections();
}

COMMAND_2(map_set_edge_connection_margin, RID, in_map, real_t, in_connection_margin) {
	NavMap2D *map = map_owner.get_or_null(in_map);
	RETURN_IF_NULL(map);

	map->set_edge_connection_margin(in_connection_margin);
}

real_t OrblitNavigationSystem2D::map_get_edge_connection_margin(RID in_map) const {
	const NavMap2D *map = map_owner.get_or_null(in_map);
	RETURN_VALUE_IF_NULL(map, 0);

	return map->get_edge_connection_margin();
}

COMMAND_2(map_set_link_connection_radius, RID, in_map, real_t, in_connection_radius) {
	NavMap2D *map = map_owner.get_or_null(in_map);
	RETURN_IF_NULL(map);

	map->set_link_connection_radius(in_connection_radius);
}

real_t OrblitNavigationSystem2D::map_get_link_connection_radius(RID in_map) const {
	const NavMap2D *map = map_owner.get_or_null(in_map);
	RETURN_VALUE_IF_NULL(map, 0);

	return map->get_link_connection_radius();
}

Vector<Vector2> OrblitNavigationSystem2D::map_get_path(RID in_map, Vector2 in_origin, Vector2 in_destination, bool in_optimize, uint32_t in_navigation_layers) {
	const NavMap2D *map = map_owner.get_or_null(in_map);
	RETURN_VALUE_IF_NULL(map, Vector<Vector2>());

	Ref<NavigationPathQueryParameters2D> query_parameters;
	query_parameters.instantiate();

	query_parameters->set_map(in_map);
	query_parameters->set_start_position(in_origin);
	query_parameters->set_target_position(in_destination);
	query_parameters->set_navigation_layers(in_navigation_layers);
	query_parameters->set_pathfinding_algorithm(NavigationPathQueryParameters2D::PathfindingAlgorithm::PATHFINDING_ALGORITHM_ASTAR);
	query_parameters->set_path_postprocessing(NavigationPathQueryParameters2D::PathPostProcessing::PATH_POSTPROCESSING_CORRIDORFUNNEL);
	if (!in_optimize) {
		query_parameters->set_path_postprocessing(NavigationPathQueryParameters2D::PATH_POSTPROCESSING_EDGECENTERED);
	}

	Ref<NavigationPathQueryResult2D> query_result;
	query_result.instantiate();

	query_path(query_parameters, query_result);

	return query_result->get_path();
}

Vector2 OrblitNavigationSystem2D::map_get_closest_point(RID in_map, const Vector2 &in_point) const {
	const NavMap2D *map = map_owner.get_or_null(in_map);
	RETURN_VALUE_IF_NULL(map, Vector2());

	return map->get_closest_point(in_point);
}

RID OrblitNavigationSystem2D::map_get_closest_point_owner(RID in_map, const Vector2 &in_point) const {
	const NavMap2D *map = map_owner.get_or_null(in_map);
	RETURN_VALUE_IF_NULL(map, RID());

	return map->get_closest_point_owner(in_point);
}

Vector2 OrblitNavigationSystem2D::map_get_random_point(RID in_map, uint32_t in_navigation_layers, bool in_uniformly) const {
	const NavMap2D *map = map_owner.get_or_null(in_map);
	RETURN_VALUE_IF_NULL(map, Vector2());

	return map->get_random_point(in_navigation_layers, in_uniformly);
}

RID OrblitNavigationSystem2D::region_create() {
	MutexLock lock(operations_mutex);

	RID rid = region_owner.make_rid();
	NavRegion2D *reg = region_owner.get_or_null(rid);
	reg->set_self(rid);
	return rid;
}

uint32_t OrblitNavigationSystem2D::region_get_iteration_id(RID in_region_arg) const {
	NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_VALUE_IF_NULL(region, 0);

	return region->get_iteration_id();
}

COMMAND_2(region_set_use_async_iterations, RID, in_region_arg, bool, in_enabled) {
	NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_IF_NULL(region);
	region->set_use_async_iterations(in_enabled);
}

bool OrblitNavigationSystem2D::region_get_use_async_iterations(RID in_region_arg) const {
	NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_VALUE_IF_NULL(region, false);

	return region->get_use_async_iterations();
}

COMMAND_2(region_set_enabled, RID, in_region_arg, bool, in_enabled) {
	NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_IF_NULL(region);

	region->set_enabled(in_enabled);
}

bool OrblitNavigationSystem2D::region_get_enabled(RID in_region_arg) const {
	const NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_VALUE_IF_NULL(region, false);

	return region->get_enabled();
}

COMMAND_2(region_set_use_edge_connections, RID, in_region_arg, bool, in_enabled) {
	NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_IF_NULL(region);

	region->set_use_edge_connections(in_enabled);
}

bool OrblitNavigationSystem2D::region_get_use_edge_connections(RID in_region_arg) const {
	NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_VALUE_IF_NULL(region, false);

	return region->get_use_edge_connections();
}

COMMAND_2(region_set_enter_cost, RID, in_region_arg, real_t, in_enter_cost) {
	NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_IF_NULL(region);
	RETURN_IF(in_enter_cost < 0.0);

	region->set_enter_cost(in_enter_cost);
}

real_t OrblitNavigationSystem2D::region_get_enter_cost(RID in_region_arg) const {
	NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_VALUE_IF_NULL(region, 0);

	return region->get_enter_cost();
}

COMMAND_2(region_set_travel_cost, RID, in_region_arg, real_t, in_travel_cost) {
	NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_IF_NULL(region);
	RETURN_IF(in_travel_cost < 0.0);

	region->set_travel_cost(in_travel_cost);
}

real_t OrblitNavigationSystem2D::region_get_travel_cost(RID in_region_arg) const {
	NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_VALUE_IF_NULL(region, 0);

	return region->get_travel_cost();
}

COMMAND_2(region_set_owner_id, RID, in_region_arg, ObjectID, in_owner_id) {
	NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_IF_NULL(region);

	region->set_owner_id(in_owner_id);
}

ObjectID OrblitNavigationSystem2D::region_get_owner_id(RID in_region_arg) const {
	const NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_VALUE_IF_NULL(region, ObjectID());

	return region->get_owner_id();
}

bool OrblitNavigationSystem2D::region_owns_point(RID in_region_arg, const Vector2 &in_point) const {
	const NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_VALUE_IF_NULL(region, false);

	if (region->get_map()) {
		RID closest_point_owner = map_get_closest_point_owner(region->get_map()->get_self(), in_point);
		return closest_point_owner == region->get_self();
	}
	return false;
}

COMMAND_2(region_set_map, RID, in_region_arg, RID, in_map) {
	NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_IF_NULL(region);

	NavMap2D *map = map_owner.get_or_null(in_map);

	region->set_map(map);
}

COMMAND_2(region_set_navigation_layers, RID, in_region_arg, uint32_t, in_navigation_layers) {
	NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_IF_NULL(region);

	region->set_navigation_layers(in_navigation_layers);
}

uint32_t OrblitNavigationSystem2D::region_get_navigation_layers(RID in_region_arg) const {
	NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_VALUE_IF_NULL(region, 0);

	return region->get_navigation_layers();
}

COMMAND_2(region_set_transform, RID, in_region_arg, Transform2D, in_transform) {
	NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_IF_NULL(region);

	region->set_transform(in_transform);
}

Transform2D OrblitNavigationSystem2D::region_get_transform(RID in_region_arg) const {
	NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_VALUE_IF_NULL(region, Transform2D());

	return region->get_transform();
}

void OrblitNavigationSystem2D::region_set_navigation_polygon(RID in_region_arg, Ref<NavigationPolygon> in_navigation_polygon) {
	NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_IF_NULL(region);

	region->set_navigation_mesh(in_navigation_polygon);
}

int OrblitNavigationSystem2D::region_get_connections_count(RID in_region_arg) const {
	NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_VALUE_IF_NULL(region, 0);
	NavMap2D *map = region->get_map();
	if (map) {
		return map->get_region_connections_count(region);
	}
	return 0;
}

Vector2 OrblitNavigationSystem2D::region_get_connection_pathway_start(RID in_region_arg, int in_connection_id) const {
	NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_VALUE_IF_NULL(region, Vector2());
	NavMap2D *map = region->get_map();
	if (map) {
		return map->get_region_connection_pathway_start(region, in_connection_id);
	}
	return Vector2();
}

Vector2 OrblitNavigationSystem2D::region_get_connection_pathway_end(RID in_region_arg, int in_connection_id) const {
	NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_VALUE_IF_NULL(region, Vector2());
	NavMap2D *map = region->get_map();
	if (map) {
		return map->get_region_connection_pathway_end(region, in_connection_id);
	}
	return Vector2();
}

Vector2 OrblitNavigationSystem2D::region_get_closest_point(RID in_region_arg, const Vector2 &in_point) const {
	const NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_VALUE_IF_NULL(region, Vector2());

	return region->get_closest_point_info(in_point).point;
}

Vector2 OrblitNavigationSystem2D::region_get_random_point(RID in_region_arg, uint32_t in_navigation_layers, bool in_uniformly) const {
	const NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_VALUE_IF_NULL(region, Vector2());

	return region->get_random_point(in_navigation_layers, in_uniformly);
}

Rect2 OrblitNavigationSystem2D::region_get_bounds(RID in_region_arg) const {
	const NavRegion2D *region = region_owner.get_or_null(in_region_arg);
	RETURN_VALUE_IF_NULL(region, Rect2());

	return region->get_bounds();
}

RID OrblitNavigationSystem2D::link_create() {
	MutexLock lock(operations_mutex);

	RID rid = link_owner.make_rid();
	NavLink2D *link = link_owner.get_or_null(rid);
	link->set_self(rid);
	return rid;
}

uint32_t OrblitNavigationSystem2D::link_get_iteration_id(RID in_link) const {
	NavLink2D *link = link_owner.get_or_null(in_link);
	RETURN_VALUE_IF_NULL(link, 0);

	return link->get_iteration_id();
}

COMMAND_2(link_set_map, RID, in_link, RID, in_map) {
	NavLink2D *link = link_owner.get_or_null(in_link);
	RETURN_IF_NULL(link);

	NavMap2D *map = map_owner.get_or_null(in_map);

	link->set_map(map);
}

RID OrblitNavigationSystem2D::link_get_map(const RID in_link) const {
	const NavLink2D *link = link_owner.get_or_null(in_link);
	RETURN_VALUE_IF_NULL(link, RID());

	if (link->get_map()) {
		return link->get_map()->get_self();
	}
	return RID();
}

COMMAND_2(link_set_enabled, RID, in_link, bool, in_enabled) {
	NavLink2D *link = link_owner.get_or_null(in_link);
	RETURN_IF_NULL(link);

	link->set_enabled(in_enabled);
}

bool OrblitNavigationSystem2D::link_get_enabled(RID in_link) const {
	const NavLink2D *link = link_owner.get_or_null(in_link);
	RETURN_VALUE_IF_NULL(link, false);

	return link->get_enabled();
}

COMMAND_2(link_set_bidirectional, RID, in_link, bool, in_bidirectional) {
	NavLink2D *link = link_owner.get_or_null(in_link);
	RETURN_IF_NULL(link);

	link->set_bidirectional(in_bidirectional);
}

bool OrblitNavigationSystem2D::link_is_bidirectional(RID in_link) const {
	const NavLink2D *link = link_owner.get_or_null(in_link);
	RETURN_VALUE_IF_NULL(link, false);

	return link->is_bidirectional();
}

COMMAND_2(link_set_navigation_layers, RID, in_link, uint32_t, in_navigation_layers) {
	NavLink2D *link = link_owner.get_or_null(in_link);
	RETURN_IF_NULL(link);

	link->set_navigation_layers(in_navigation_layers);
}

uint32_t OrblitNavigationSystem2D::link_get_navigation_layers(const RID in_link) const {
	const NavLink2D *link = link_owner.get_or_null(in_link);
	RETURN_VALUE_IF_NULL(link, 0);

	return link->get_navigation_layers();
}

COMMAND_2(link_set_start_position, RID, in_link, Vector2, in_position) {
	NavLink2D *link = link_owner.get_or_null(in_link);
	RETURN_IF_NULL(link);

	link->set_start_position(in_position);
}

Vector2 OrblitNavigationSystem2D::link_get_start_position(RID in_link) const {
	const NavLink2D *link = link_owner.get_or_null(in_link);
	RETURN_VALUE_IF_NULL(link, Vector2());

	return link->get_start_position();
}

COMMAND_2(link_set_end_position, RID, in_link, Vector2, in_position) {
	NavLink2D *link = link_owner.get_or_null(in_link);
	RETURN_IF_NULL(link);

	link->set_end_position(in_position);
}

Vector2 OrblitNavigationSystem2D::link_get_end_position(RID in_link) const {
	const NavLink2D *link = link_owner.get_or_null(in_link);
	RETURN_VALUE_IF_NULL(link, Vector2());

	return link->get_end_position();
}

COMMAND_2(link_set_enter_cost, RID, in_link, real_t, in_enter_cost) {
	NavLink2D *link = link_owner.get_or_null(in_link);
	RETURN_IF_NULL(link);

	link->set_enter_cost(in_enter_cost);
}

real_t OrblitNavigationSystem2D::link_get_enter_cost(const RID in_link) const {
	const NavLink2D *link = link_owner.get_or_null(in_link);
	RETURN_VALUE_IF_NULL(link, 0);

	return link->get_enter_cost();
}

COMMAND_2(link_set_travel_cost, RID, in_link, real_t, in_travel_cost) {
	NavLink2D *link = link_owner.get_or_null(in_link);
	RETURN_IF_NULL(link);

	link->set_travel_cost(in_travel_cost);
}

real_t OrblitNavigationSystem2D::link_get_travel_cost(const RID in_link) const {
	const NavLink2D *link = link_owner.get_or_null(in_link);
	RETURN_VALUE_IF_NULL(link, 0);

	return link->get_travel_cost();
}

COMMAND_2(link_set_owner_id, RID, in_link, ObjectID, in_owner_id) {
	NavLink2D *link = link_owner.get_or_null(in_link);
	RETURN_IF_NULL(link);

	link->set_owner_id(in_owner_id);
}

ObjectID OrblitNavigationSystem2D::link_get_owner_id(RID in_link) const {
	const NavLink2D *link = link_owner.get_or_null(in_link);
	RETURN_VALUE_IF_NULL(link, ObjectID());

	return link->get_owner_id();
}

RID OrblitNavigationSystem2D::agent_create() {
	MutexLock lock(operations_mutex);

	RID rid = agent_owner.make_rid();
	NavAgent2D *agent = agent_owner.get_or_null(rid);
	agent->set_self(rid);
	return rid;
}

COMMAND_2(agent_set_avoidance_enabled, RID, in_agent, bool, in_enabled) {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_IF_NULL(agent);

	agent->set_avoidance_enabled(in_enabled);
}

bool OrblitNavigationSystem2D::agent_get_avoidance_enabled(RID in_agent) const {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_VALUE_IF_NULL(agent, false);

	return agent->is_avoidance_enabled();
}

COMMAND_2(agent_set_map, RID, in_agent, RID, in_map) {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_IF_NULL(agent);

	NavMap2D *map = map_owner.get_or_null(in_map);

	agent->set_map(map);
}

COMMAND_2(agent_set_neighbor_distance, RID, in_agent, real_t, in_distance) {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_IF_NULL(agent);

	agent->set_neighbor_distance(in_distance);
}

real_t OrblitNavigationSystem2D::agent_get_neighbor_distance(RID in_agent) const {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_VALUE_IF_NULL(agent, 0);

	return agent->get_neighbor_distance();
}

COMMAND_2(agent_set_max_neighbors, RID, in_agent, int, in_count) {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_IF_NULL(agent);

	agent->set_max_neighbors(in_count);
}

int OrblitNavigationSystem2D::agent_get_max_neighbors(RID in_agent) const {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_VALUE_IF_NULL(agent, 0);

	return agent->get_max_neighbors();
}

COMMAND_2(agent_set_time_horizon_agents, RID, in_agent, real_t, in_time_horizon) {
	RETURN_IF_MSG(in_time_horizon < 0.0, "Time horizon must be positive.");
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_IF_NULL(agent);

	agent->set_time_horizon_agents(in_time_horizon);
}

real_t OrblitNavigationSystem2D::agent_get_time_horizon_agents(RID in_agent) const {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_VALUE_IF_NULL(agent, 0);

	return agent->get_time_horizon_agents();
}

COMMAND_2(agent_set_time_horizon_obstacles, RID, in_agent, real_t, in_time_horizon) {
	RETURN_IF_MSG(in_time_horizon < 0.0, "Time horizon must be positive.");
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_IF_NULL(agent);

	agent->set_time_horizon_obstacles(in_time_horizon);
}

real_t OrblitNavigationSystem2D::agent_get_time_horizon_obstacles(RID in_agent) const {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_VALUE_IF_NULL(agent, 0);

	return agent->get_time_horizon_obstacles();
}

COMMAND_2(agent_set_radius, RID, in_agent, real_t, in_radius) {
	RETURN_IF_MSG(in_radius < 0.0, "Radius must be positive.");
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_IF_NULL(agent);

	agent->set_radius(in_radius);
}

real_t OrblitNavigationSystem2D::agent_get_radius(RID in_agent) const {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_VALUE_IF_NULL(agent, 0);

	return agent->get_radius();
}

COMMAND_2(agent_set_max_speed, RID, in_agent, real_t, in_max_speed) {
	RETURN_IF_MSG(in_max_speed < 0.0, "Max speed must be positive.");
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_IF_NULL(agent);

	agent->set_max_speed(in_max_speed);
}

real_t OrblitNavigationSystem2D::agent_get_max_speed(RID in_agent) const {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_VALUE_IF_NULL(agent, 0);

	return agent->get_max_speed();
}

COMMAND_2(agent_set_velocity_forced, RID, in_agent, Vector2, in_velocity) {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_IF_NULL(agent);

	agent->set_velocity_forced(in_velocity);
}

COMMAND_2(agent_set_velocity, RID, in_agent, Vector2, in_velocity) {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_IF_NULL(agent);

	agent->set_velocity(in_velocity);
}

Vector2 OrblitNavigationSystem2D::agent_get_velocity(RID in_agent) const {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_VALUE_IF_NULL(agent, Vector2());

	return agent->get_velocity();
}

COMMAND_2(agent_set_position, RID, in_agent, Vector2, in_position) {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_IF_NULL(agent);

	agent->set_position(in_position);
}

Vector2 OrblitNavigationSystem2D::agent_get_position(RID in_agent) const {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_VALUE_IF_NULL(agent, Vector2());

	return agent->get_position();
}

bool OrblitNavigationSystem2D::agent_is_map_changed(RID in_agent) const {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_VALUE_IF_NULL(agent, false);

	return agent->is_map_changed();
}

COMMAND_2(agent_set_avoidance_callback, RID, in_agent, Callable, in_callback) {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_IF_NULL(agent);

	agent->set_avoidance_callback(in_callback);

	if (agent->get_map()) {
		if (in_callback.is_valid()) {
			agent->get_map()->set_agent_as_controlled(agent);
		} else {
			agent->get_map()->remove_agent_as_controlled(agent);
		}
	}
}

bool OrblitNavigationSystem2D::agent_has_avoidance_callback(RID in_agent) const {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_VALUE_IF_NULL(agent, false);

	return agent->has_avoidance_callback();
}

COMMAND_2(agent_set_avoidance_layers, RID, in_agent, uint32_t, in_layers) {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_IF_NULL(agent);
	agent->set_avoidance_layers(in_layers);
}

uint32_t OrblitNavigationSystem2D::agent_get_avoidance_layers(RID in_agent) const {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_VALUE_IF_NULL(agent, 0);

	return agent->get_avoidance_layers();
}

COMMAND_2(agent_set_avoidance_mask, RID, in_agent, uint32_t, in_mask_arg) {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_IF_NULL(agent);
	agent->set_avoidance_mask(in_mask_arg);
}

uint32_t OrblitNavigationSystem2D::agent_get_avoidance_mask(RID in_agent) const {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_VALUE_IF_NULL(agent, 0);

	return agent->get_avoidance_mask();
}

COMMAND_2(agent_set_avoidance_priority, RID, in_agent, real_t, in_priority) {
	RETURN_IF_MSG(in_priority < 0.0, "Avoidance priority must be between 0.0 and 1.0 inclusive.");
	RETURN_IF_MSG(in_priority > 1.0, "Avoidance priority must be between 0.0 and 1.0 inclusive.");
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_IF_NULL(agent);
	agent->set_avoidance_priority(in_priority);
}

real_t OrblitNavigationSystem2D::agent_get_avoidance_priority(RID in_agent) const {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_VALUE_IF_NULL(agent, 0);

	return agent->get_avoidance_priority();
}

COMMAND_2(agent_set_paused, RID, in_agent, bool, in_paused) {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_IF_NULL(agent);

	agent->set_paused(in_paused);
}

bool OrblitNavigationSystem2D::agent_get_paused(RID in_agent) const {
	NavAgent2D *agent = agent_owner.get_or_null(in_agent);
	RETURN_VALUE_IF_NULL(agent, false);

	return agent->get_paused();
}

RID OrblitNavigationSystem2D::obstacle_create() {
	MutexLock lock(operations_mutex);

	RID rid = obstacle_owner.make_rid();
	NavObstacle2D *obstacle = obstacle_owner.get_or_null(rid);
	obstacle->set_self(rid);

	RID agent_rid = agent_owner.make_rid();
	NavAgent2D *agent = agent_owner.get_or_null(agent_rid);
	agent->set_self(agent_rid);

	obstacle->set_agent(agent);

	return rid;
}

COMMAND_2(obstacle_set_avoidance_enabled, RID, in_obstacle, bool, in_enabled) {
	NavObstacle2D *obstacle = obstacle_owner.get_or_null(in_obstacle);
	RETURN_IF_NULL(obstacle);

	obstacle->set_avoidance_enabled(in_enabled);
}

bool OrblitNavigationSystem2D::obstacle_get_avoidance_enabled(RID in_obstacle) const {
	NavObstacle2D *obstacle = obstacle_owner.get_or_null(in_obstacle);
	RETURN_VALUE_IF_NULL(obstacle, false);

	return obstacle->is_avoidance_enabled();
}

COMMAND_2(obstacle_set_map, RID, in_obstacle, RID, in_map) {
	NavObstacle2D *obstacle = obstacle_owner.get_or_null(in_obstacle);
	RETURN_IF_NULL(obstacle);

	NavMap2D *map = map_owner.get_or_null(in_map);

	obstacle->set_map(map);
}

RID OrblitNavigationSystem2D::obstacle_get_map(RID in_obstacle) const {
	NavObstacle2D *obstacle = obstacle_owner.get_or_null(in_obstacle);
	RETURN_VALUE_IF_NULL(obstacle, RID());
	if (obstacle->get_map()) {
		return obstacle->get_map()->get_self();
	}
	return RID();
}

COMMAND_2(obstacle_set_paused, RID, in_obstacle, bool, in_paused) {
	NavObstacle2D *obstacle = obstacle_owner.get_or_null(in_obstacle);
	RETURN_IF_NULL(obstacle);

	obstacle->set_paused(in_paused);
}

bool OrblitNavigationSystem2D::obstacle_get_paused(RID in_obstacle) const {
	NavObstacle2D *obstacle = obstacle_owner.get_or_null(in_obstacle);
	RETURN_VALUE_IF_NULL(obstacle, false);

	return obstacle->get_paused();
}

COMMAND_2(obstacle_set_radius, RID, in_obstacle, real_t, in_radius) {
	RETURN_IF_MSG(in_radius < 0.0, "Radius must be positive.");
	NavObstacle2D *obstacle = obstacle_owner.get_or_null(in_obstacle);
	RETURN_IF_NULL(obstacle);

	obstacle->set_radius(in_radius);
}

real_t OrblitNavigationSystem2D::obstacle_get_radius(RID in_obstacle) const {
	NavObstacle2D *obstacle = obstacle_owner.get_or_null(in_obstacle);
	RETURN_VALUE_IF_NULL(obstacle, 0);

	return obstacle->get_radius();
}

COMMAND_2(obstacle_set_velocity, RID, in_obstacle, Vector2, in_velocity) {
	NavObstacle2D *obstacle = obstacle_owner.get_or_null(in_obstacle);
	RETURN_IF_NULL(obstacle);

	obstacle->set_velocity(in_velocity);
}

Vector2 OrblitNavigationSystem2D::obstacle_get_velocity(RID in_obstacle) const {
	NavObstacle2D *obstacle = obstacle_owner.get_or_null(in_obstacle);
	RETURN_VALUE_IF_NULL(obstacle, Vector2());

	return obstacle->get_velocity();
}

COMMAND_2(obstacle_set_position, RID, in_obstacle, Vector2, in_position) {
	NavObstacle2D *obstacle = obstacle_owner.get_or_null(in_obstacle);
	RETURN_IF_NULL(obstacle);
	obstacle->set_position(in_position);
}

Vector2 OrblitNavigationSystem2D::obstacle_get_position(RID in_obstacle) const {
	NavObstacle2D *obstacle = obstacle_owner.get_or_null(in_obstacle);
	RETURN_VALUE_IF_NULL(obstacle, Vector2());

	return obstacle->get_position();
}

COMMAND_2(obstacle_set_avoidance_layers, RID, in_obstacle, uint32_t, in_layers) {
	NavObstacle2D *obstacle = obstacle_owner.get_or_null(in_obstacle);
	RETURN_IF_NULL(obstacle);
	obstacle->set_avoidance_layers(in_layers);
}

uint32_t OrblitNavigationSystem2D::obstacle_get_avoidance_layers(RID in_obstacle) const {
	NavObstacle2D *obstacle = obstacle_owner.get_or_null(in_obstacle);
	RETURN_VALUE_IF_NULL(obstacle, 0);

	return obstacle->get_avoidance_layers();
}

void OrblitNavigationSystem2D::obstacle_set_vertices(RID in_obstacle, const Vector<Vector2> &in_vertices) {
	NavObstacle2D *obstacle = obstacle_owner.get_or_null(in_obstacle);
	RETURN_IF_NULL(obstacle);
	obstacle->set_vertices(in_vertices);
}

Vector<Vector2> OrblitNavigationSystem2D::obstacle_get_vertices(RID in_obstacle) const {
	NavObstacle2D *obstacle = obstacle_owner.get_or_null(in_obstacle);
	RETURN_VALUE_IF_NULL(obstacle, Vector<Vector2>());

	return obstacle->get_vertices();
}

void OrblitNavigationSystem2D::flush_queries() {
	MutexLock lock(commands_mutex);
	MutexLock lock2(operations_mutex);

	for (SetCommand2D *command : commands) {
		command->exec(this);
		heap_delete(command);
	}
	commands.clear();
}

COMMAND_1(free_rid, RID, in_object) {
	if (geometry_parser_owner.owns(in_object)) {
		RWLockWrite write_lock(geometry_parser_rwlock);

		NavMeshGeometryParser2D *parser = geometry_parser_owner.get_or_null(in_object);
		RETURN_IF_NULL(parser);

		generator_parsers.erase(parser);
#ifdef CLIPPER2_ENABLED
		NavMeshGenerator2D::get_singleton()->set_generator_parsers(generator_parsers);
#endif
		geometry_parser_owner.free(parser->self);
		return;
	}
	if (map_owner.owns(in_object)) {
		NavMap2D *map = map_owner.get_or_null(in_object);

		// Removes any assigned region.
		for (NavRegion2D *region : map->get_regions()) {
			map->remove_region(region);
			region->set_map(nullptr);
		}

		// Removes any assigned links.
		for (NavLink2D *link : map->get_links()) {
			map->remove_link(link);
			link->set_map(nullptr);
		}

		// Remove any assigned agent.
		for (NavAgent2D *agent : map->get_agents()) {
			map->remove_agent(agent);
			agent->set_map(nullptr);
		}

		// Remove any assigned obstacles.
		for (NavObstacle2D *obstacle : map->get_obstacles()) {
			map->remove_obstacle(obstacle);
			obstacle->set_map(nullptr);
		}

		int map_index = active_maps.find(map);
		if (map_index >= 0) {
			active_maps.remove_at(map_index);
		}
		map_owner.free(in_object);

	} else if (region_owner.owns(in_object)) {
		NavRegion2D *region = region_owner.get_or_null(in_object);

		// Removes this region from the map if assigned.
		if (region->get_map() != nullptr) {
			region->get_map()->remove_region(region);
			region->set_map(nullptr);
		}

		region_owner.free(in_object);

	} else if (link_owner.owns(in_object)) {
		NavLink2D *link = link_owner.get_or_null(in_object);

		// Removes this link from the map if assigned.
		if (link->get_map() != nullptr) {
			link->get_map()->remove_link(link);
			link->set_map(nullptr);
		}

		link_owner.free(in_object);

	} else if (agent_owner.owns(in_object)) {
		internal_free_agent(in_object);

	} else if (obstacle_owner.owns(in_object)) {
		internal_free_obstacle(in_object);

	} else {
		PRINT_ERROR("Attempted to free a NavigationSystem RID that did not exist (or was already freed).");
	}
}

void OrblitNavigationSystem2D::internal_free_agent(RID in_object) {
	NavAgent2D *agent = agent_owner.get_or_null(in_object);
	if (agent) {
		if (agent->get_map() != nullptr) {
			agent->get_map()->remove_agent(agent);
			agent->set_map(nullptr);
		}
		agent_owner.free(in_object);
	}
}

void OrblitNavigationSystem2D::internal_free_obstacle(RID in_object) {
	NavObstacle2D *obstacle = obstacle_owner.get_or_null(in_object);
	if (obstacle) {
		NavAgent2D *obstacle_agent = obstacle->get_agent();
		if (obstacle_agent) {
			RID _agent_rid = obstacle_agent->get_self();
			internal_free_agent(_agent_rid);
			obstacle->set_agent(nullptr);
		}
		if (obstacle->get_map() != nullptr) {
			obstacle->get_map()->remove_obstacle(obstacle);
			obstacle->set_map(nullptr);
		}
		obstacle_owner.free(in_object);
	}
}

void OrblitNavigationSystem2D::process(double in_delta_time) {
	// Called for each main loop iteration AFTER node and user script process() and BEFORE RenderingSystem sync.
	// Will run reliably every rendered frame independent of the physics tick rate.
	// Use for things that (only) need to update once per main loop iteration and rendered frame or is visible to the user.
	// E.g. (final) sync of objects for this main loop iteration, updating rendered debug visuals, updating debug statistics, ...

	sync();
}

void OrblitNavigationSystem2D::physics_process(double in_delta_time) {
	// Called for each physics process step AFTER node and user script physics_process() and BEFORE PhysicsSystem sync.
	// Will NOT run reliably every rendered frame. If there is no physics step this function will not run.
	// Use for physics or step depending calculations and updates where the result affects the next step calculation.
	// E.g. anything physics sync related, avoidance simulations, physics space state queries, ...
	// If physics process needs to play catchup this function will be called multiple times per frame so it should not hold
	// costly updates that are not important outside the stepped calculations to avoid causing a physics performance death spiral.

	flush_queries();

	if (!active) {
		return;
	}

	int _new_pm_region_count = 0;
	int _new_pm_agent_count = 0;
	int _new_pm_link_count = 0;
	int _new_pm_polygon_count = 0;
	int _new_pm_edge_count = 0;
	int _new_pm_edge_merge_count = 0;
	int _new_pm_edge_connection_count = 0;
	int _new_pm_edge_free_count = 0;
	int _new_pm_obstacle_count = 0;

	MutexLock lock(operations_mutex);
	for (uint32_t i(0); i < active_maps.size(); i++) {
		active_maps[i]->sync();
		active_maps[i]->step(in_delta_time);
		active_maps[i]->dispatch_callbacks();

		_new_pm_region_count += active_maps[i]->get_pm_region_count();
		_new_pm_agent_count += active_maps[i]->get_pm_agent_count();
		_new_pm_link_count += active_maps[i]->get_pm_link_count();
		_new_pm_polygon_count += active_maps[i]->get_pm_polygon_count();
		_new_pm_edge_count += active_maps[i]->get_pm_edge_count();
		_new_pm_edge_merge_count += active_maps[i]->get_pm_edge_merge_count();
		_new_pm_edge_connection_count += active_maps[i]->get_pm_edge_connection_count();
		_new_pm_edge_free_count += active_maps[i]->get_pm_edge_free_count();
		_new_pm_obstacle_count += active_maps[i]->get_pm_obstacle_count();
	}

	pm_region_count = _new_pm_region_count;
	pm_agent_count = _new_pm_agent_count;
	pm_link_count = _new_pm_link_count;
	pm_polygon_count = _new_pm_polygon_count;
	pm_edge_count = _new_pm_edge_count;
	pm_edge_merge_count = _new_pm_edge_merge_count;
	pm_edge_connection_count = _new_pm_edge_connection_count;
	pm_edge_free_count = _new_pm_edge_free_count;
	pm_obstacle_count = _new_pm_obstacle_count;
}

void OrblitNavigationSystem2D::set_active(bool in_active) {
	MutexLock lock(operations_mutex);

	active = in_active;
}

void OrblitNavigationSystem2D::query_path(const Ref<NavigationPathQueryParameters2D> &in_query_parameters, Ref<NavigationPathQueryResult2D> in_query_result, const Callable &in_callback) {
	RETURN_IF(in_query_parameters.is_null());
	RETURN_IF(in_query_result.is_null());

	NavMap2D *map = map_owner.get_or_null(in_query_parameters->get_map());
	RETURN_IF_NULL(map);

	NavMeshQueries2D::map_query_path(map, in_query_parameters, in_query_result, in_callback);
}

RID OrblitNavigationSystem2D::source_geometry_parser_create() {
	RWLockWrite write_lock(geometry_parser_rwlock);

	RID rid = geometry_parser_owner.make_rid();

	NavMeshGeometryParser2D *parser = geometry_parser_owner.get_or_null(rid);
	parser->self = rid;

	generator_parsers.push_back(parser);
#ifdef CLIPPER2_ENABLED
	NavMeshGenerator2D::get_singleton()->set_generator_parsers(generator_parsers);
#endif
	return rid;
}

void OrblitNavigationSystem2D::source_geometry_parser_set_callback(RID in_parser, const Callable &in_callback) {
	RWLockWrite write_lock(geometry_parser_rwlock);

	NavMeshGeometryParser2D *parser = geometry_parser_owner.get_or_null(in_parser);
	RETURN_IF_NULL(parser);

	parser->callback = in_callback;
}

int OrblitNavigationSystem2D::get_process_info(ProcessInfo in_info) const {
	switch (in_info) {
		case INFO_ACTIVE_MAPS: {
			return active_maps.size();
		} break;
		case INFO_REGION_COUNT: {
			return pm_region_count;
		} break;
		case INFO_AGENT_COUNT: {
			return pm_agent_count;
		} break;
		case INFO_LINK_COUNT: {
			return pm_link_count;
		} break;
		case INFO_POLYGON_COUNT: {
			return pm_polygon_count;
		} break;
		case INFO_EDGE_COUNT: {
			return pm_edge_count;
		} break;
		case INFO_EDGE_MERGE_COUNT: {
			return pm_edge_merge_count;
		} break;
		case INFO_EDGE_CONNECTION_COUNT: {
			return pm_edge_connection_count;
		} break;
		case INFO_EDGE_FREE_COUNT: {
			return pm_edge_free_count;
		} break;
		case INFO_OBSTACLE_COUNT: {
			return pm_obstacle_count;
		} break;
	}

	return 0;
}

#undef COMMAND_1
#undef COMMAND_2
