/**************************************************************************/
/*  navigation_system_spatial.h                                                */

#pragma once

#include "core/containers/rid_owner.h"
#include "core/object/ref_counted.h"
#include "core/os/rw_lock.h"
#include "scene/resources/material.h"

class Entity;
class NavigationMesh;
class NavigationMeshSourceGeometryData3D;
class NavigationPathQueryParameters3D;
class NavigationPathQueryResult3D;

struct NavMeshGeometryParser3D {
	RID self;
	Callable callback;
};

class NavigationSystem3D : public Object {
	ORBLIT_CLASS(NavigationSystem3D, Object);

	static NavigationSystem3D *singleton;

protected:
	static void register_members();

public:
	static NavigationSystem3D *get_singleton();

	virtual TypedArray<RID> get_maps() const = 0;

	/* MAP API */

	virtual RID map_create() = 0;

	virtual void map_set_active(RID in_map, bool in_active) = 0;
	virtual bool map_is_active(RID in_map) const = 0;

	virtual void map_set_up(RID in_map, Vector3 in_up) = 0;
	virtual Vector3 map_get_up(RID in_map) const = 0;

	virtual void map_set_cell_size(RID in_map, real_t in_cell_size) = 0;
	virtual real_t map_get_cell_size(RID in_map) const = 0;

	virtual void map_set_cell_height(RID in_map, real_t in_height_arg) = 0;
	virtual real_t map_get_cell_height(RID in_map) const = 0;

	virtual void map_set_merge_rasterizer_cell_scale(RID in_map, float in_value) = 0;
	virtual float map_get_merge_rasterizer_cell_scale(RID in_map) const = 0;

	virtual void map_set_use_edge_connections(RID in_map, bool in_enabled) = 0;
	virtual bool map_get_use_edge_connections(RID in_map) const = 0;

	virtual void map_set_edge_connection_margin(RID in_map, real_t in_connection_margin) = 0;
	virtual real_t map_get_edge_connection_margin(RID in_map) const = 0;

	virtual void map_set_link_connection_radius(RID in_map, real_t in_connection_radius) = 0;
	virtual real_t map_get_link_connection_radius(RID in_map) const = 0;

	virtual Vector<Vector3> map_get_path(RID in_map, Vector3 in_origin, Vector3 in_destination, bool in_optimize, uint32_t in_navigation_layers = 1) = 0;

	virtual Vector3 map_get_closest_point_to_segment(RID in_map, const Vector3 &in_from, const Vector3 &in_to, const bool in_use_collision = false) const = 0;
	virtual Vector3 map_get_closest_point(RID in_map, const Vector3 &in_point) const = 0;
	virtual Vector3 map_get_closest_point_normal(RID in_map, const Vector3 &in_point) const = 0;
	virtual RID map_get_closest_point_owner(RID in_map, const Vector3 &in_point) const = 0;

	virtual TypedArray<RID> map_get_links(RID in_map) const = 0;
	virtual TypedArray<RID> map_get_regions(RID in_map) const = 0;
	virtual TypedArray<RID> map_get_agents(RID in_map) const = 0;
	virtual TypedArray<RID> map_get_obstacles(RID in_map) const = 0;

	virtual uint32_t map_get_iteration_id(RID in_map) const = 0;

	virtual void map_set_use_async_iterations(RID in_map, bool in_enabled) = 0;
	virtual bool map_get_use_async_iterations(RID in_map) const = 0;

	virtual Vector3 map_get_random_point(RID in_map, uint32_t in_navigation_layers, bool in_uniformly) const = 0;

	/* REGION API */

	virtual RID region_create() = 0;
	virtual uint32_t region_get_iteration_id(RID in_region_arg) const = 0;

	virtual void region_set_use_async_iterations(RID in_region_arg, bool in_enabled) = 0;
	virtual bool region_get_use_async_iterations(RID in_region_arg) const = 0;

	virtual void region_set_enabled(RID in_region_arg, bool in_enabled) = 0;
	virtual bool region_get_enabled(RID in_region_arg) const = 0;

	virtual void region_set_use_edge_connections(RID in_region_arg, bool in_enabled) = 0;
	virtual bool region_get_use_edge_connections(RID in_region_arg) const = 0;

	virtual void region_set_enter_cost(RID in_region_arg, real_t in_enter_cost) = 0;
	virtual real_t region_get_enter_cost(RID in_region_arg) const = 0;

	virtual void region_set_travel_cost(RID in_region_arg, real_t in_travel_cost) = 0;
	virtual real_t region_get_travel_cost(RID in_region_arg) const = 0;

	virtual void region_set_owner_id(RID in_region_arg, ObjectID in_owner_id) = 0;
	virtual ObjectID region_get_owner_id(RID in_region_arg) const = 0;

	virtual bool region_owns_point(RID in_region_arg, const Vector3 &in_point) const = 0;

	virtual void region_set_map(RID in_region_arg, RID in_map) = 0;
	virtual RID region_get_map(RID in_region_arg) const = 0;

	virtual void region_set_navigation_layers(RID in_region_arg, uint32_t in_navigation_layers) = 0;
	virtual uint32_t region_get_navigation_layers(RID in_region_arg) const = 0;

	virtual void region_set_transform(RID in_region_arg, Transform3D in_transform) = 0;
	virtual Transform3D region_get_transform(RID in_region_arg) const = 0;

	virtual void region_set_navigation_mesh(RID in_region_arg, Ref<NavigationMesh> in_navigation_mesh) = 0;

	virtual int region_get_connections_count(RID in_region_arg) const = 0;
	virtual Vector3 region_get_connection_pathway_start(RID in_region_arg, int in_connection_id) const = 0;
	virtual Vector3 region_get_connection_pathway_end(RID in_region_arg, int in_connection_id) const = 0;

	virtual Vector3 region_get_closest_point_to_segment(RID in_region_arg, const Vector3 &in_from, const Vector3 &in_to, bool in_use_collision = false) const = 0;
	virtual Vector3 region_get_closest_point(RID in_region_arg, const Vector3 &in_point) const = 0;
	virtual Vector3 region_get_closest_point_normal(RID in_region_arg, const Vector3 &in_point) const = 0;
	virtual Vector3 region_get_random_point(RID in_region_arg, uint32_t in_navigation_layers, bool in_uniformly) const = 0;

	virtual AABB region_get_bounds(RID in_region_arg) const = 0;

	/* LINK API */

	virtual RID link_create() = 0;
	virtual uint32_t link_get_iteration_id(RID in_link) const = 0;

	virtual void link_set_map(RID in_link, RID in_map) = 0;
	virtual RID link_get_map(RID in_link) const = 0;

	virtual void link_set_enabled(RID in_link, bool in_enabled) = 0;
	virtual bool link_get_enabled(RID in_link) const = 0;

	virtual void link_set_bidirectional(RID in_link, bool in_bidirectional) = 0;
	virtual bool link_is_bidirectional(RID in_link) const = 0;

	virtual void link_set_navigation_layers(RID in_link, uint32_t in_navigation_layers) = 0;
	virtual uint32_t link_get_navigation_layers(RID in_link) const = 0;

	virtual void link_set_start_position(RID in_link, Vector3 in_position) = 0;
	virtual Vector3 link_get_start_position(RID in_link) const = 0;

	virtual void link_set_end_position(RID in_link, Vector3 in_position) = 0;
	virtual Vector3 link_get_end_position(RID in_link) const = 0;

	virtual void link_set_enter_cost(RID in_link, real_t in_enter_cost) = 0;
	virtual real_t link_get_enter_cost(RID in_link) const = 0;

	virtual void link_set_travel_cost(RID in_link, real_t in_travel_cost) = 0;
	virtual real_t link_get_travel_cost(RID in_link) const = 0;

	virtual void link_set_owner_id(RID in_link, ObjectID in_owner_id) = 0;
	virtual ObjectID link_get_owner_id(RID in_link) const = 0;

	/* AGENT API */

	virtual RID agent_create() = 0;

	virtual void agent_set_map(RID in_agent, RID in_map) = 0;
	virtual RID agent_get_map(RID in_agent) const = 0;

	virtual void agent_set_paused(RID in_agent, bool in_paused) = 0;
	virtual bool agent_get_paused(RID in_agent) const = 0;

	virtual void agent_set_avoidance_enabled(RID in_agent, bool in_enabled) = 0;
	virtual bool agent_get_avoidance_enabled(RID in_agent) const = 0;

	virtual void agent_set_use_3d_avoidance(RID in_agent, bool in_enabled) = 0;
	virtual bool agent_get_use_3d_avoidance(RID in_agent) const = 0;

	virtual void agent_set_neighbor_distance(RID in_agent, real_t in_distance) = 0;
	virtual real_t agent_get_neighbor_distance(RID in_agent) const = 0;

	virtual void agent_set_max_neighbors(RID in_agent, int in_count) = 0;
	virtual int agent_get_max_neighbors(RID in_agent) const = 0;

	virtual void agent_set_time_horizon_agents(RID in_agent, real_t in_time_horizon) = 0;
	virtual real_t agent_get_time_horizon_agents(RID in_agent) const = 0;

	virtual void agent_set_time_horizon_obstacles(RID in_agent, real_t in_time_horizon) = 0;
	virtual real_t agent_get_time_horizon_obstacles(RID in_agent) const = 0;

	virtual void agent_set_radius(RID in_agent, real_t in_radius) = 0;
	virtual real_t agent_get_radius(RID in_agent) const = 0;

	virtual void agent_set_height(RID in_agent, real_t in_height_arg) = 0;
	virtual real_t agent_get_height(RID in_agent) const = 0;

	virtual void agent_set_max_speed(RID in_agent, real_t in_max_speed) = 0;
	virtual real_t agent_get_max_speed(RID in_agent) const = 0;

	virtual void agent_set_velocity_forced(RID in_agent, Vector3 in_velocity) = 0;

	virtual void agent_set_velocity(RID in_agent, Vector3 in_velocity) = 0;
	virtual Vector3 agent_get_velocity(RID in_agent) const = 0;

	virtual void agent_set_position(RID in_agent, Vector3 in_position) = 0;
	virtual Vector3 agent_get_position(RID in_agent) const = 0;

	virtual bool agent_is_map_changed(RID in_agent) const = 0;

	virtual void agent_set_avoidance_callback(RID in_agent, Callable in_callback) = 0;
	virtual bool agent_has_avoidance_callback(RID in_agent) const = 0;

	virtual void agent_set_avoidance_layers(RID in_agent, uint32_t in_layers) = 0;
	virtual uint32_t agent_get_avoidance_layers(RID in_agent) const = 0;

	virtual void agent_set_avoidance_mask(RID in_agent, uint32_t in_mask_arg) = 0;
	virtual uint32_t agent_get_avoidance_mask(RID in_agent) const = 0;

	virtual void agent_set_avoidance_priority(RID in_agent, real_t in_priority) = 0;
	virtual real_t agent_get_avoidance_priority(RID in_agent) const = 0;

	/* OBSTACLE API */

	virtual RID obstacle_create() = 0;

	virtual void obstacle_set_map(RID in_obstacle, RID in_map) = 0;
	virtual RID obstacle_get_map(RID in_obstacle) const = 0;

	virtual void obstacle_set_paused(RID in_obstacle, bool in_paused) = 0;
	virtual bool obstacle_get_paused(RID in_obstacle) const = 0;

	virtual void obstacle_set_avoidance_enabled(RID in_obstacle, bool in_enabled) = 0;
	virtual bool obstacle_get_avoidance_enabled(RID in_obstacle) const = 0;

	virtual void obstacle_set_use_3d_avoidance(RID in_obstacle, bool in_enabled) = 0;
	virtual bool obstacle_get_use_3d_avoidance(RID in_obstacle) const = 0;

	virtual void obstacle_set_radius(RID in_obstacle, real_t in_radius) = 0;
	virtual real_t obstacle_get_radius(RID in_obstacle) const = 0;
	virtual void obstacle_set_height(RID in_obstacle, real_t in_height_arg) = 0;
	virtual real_t obstacle_get_height(RID in_obstacle) const = 0;
	virtual void obstacle_set_velocity(RID in_obstacle, Vector3 in_velocity) = 0;
	virtual Vector3 obstacle_get_velocity(RID in_obstacle) const = 0;
	virtual void obstacle_set_position(RID in_obstacle, Vector3 in_position) = 0;
	virtual Vector3 obstacle_get_position(RID in_obstacle) const = 0;
	virtual void obstacle_set_vertices(RID in_obstacle, const Vector<Vector3> &in_vertices) = 0;
	virtual Vector<Vector3> obstacle_get_vertices(RID in_obstacle) const = 0;
	virtual void obstacle_set_avoidance_layers(RID in_obstacle, uint32_t in_layers) = 0;
	virtual uint32_t obstacle_get_avoidance_layers(RID in_obstacle) const = 0;

	/* QUERY API */

	virtual void query_path(const Ref<NavigationPathQueryParameters3D> &in_query_parameters, Ref<NavigationPathQueryResult3D> in_query_result, const Callable &in_callback = Callable()) = 0;

	/* NAVMESH BAKE API */

#ifndef SPATIAL_DISABLED
	virtual void parse_source_geometry_data(const Ref<NavigationMesh> &in_navigation_mesh, const Ref<NavigationMeshSourceGeometryData3D> &in_source_geometry_data, Entity *in_root_node, const Callable &in_callback = Callable()) = 0;
	virtual void bake_from_source_geometry_data(const Ref<NavigationMesh> &in_navigation_mesh, const Ref<NavigationMeshSourceGeometryData3D> &in_source_geometry_data, const Callable &in_callback = Callable()) = 0;
	virtual void bake_from_source_geometry_data_async(const Ref<NavigationMesh> &in_navigation_mesh, const Ref<NavigationMeshSourceGeometryData3D> &in_source_geometry_data, const Callable &in_callback = Callable()) = 0;
	virtual bool is_baking_navigation_mesh(Ref<NavigationMesh> in_navigation_mesh) const = 0;
	virtual String get_baking_navigation_mesh_state_msg(Ref<NavigationMesh> in_navigation_mesh) const = 0;
#endif // SPATIAL_DISABLED

protected:
	static RWLock geometry_parser_rwlock;
	static RID_Owner<NavMeshGeometryParser3D> geometry_parser_owner;
	static LocalVector<NavMeshGeometryParser3D *> generator_parsers;

public:
	virtual RID source_geometry_parser_create() = 0;
	virtual void source_geometry_parser_set_callback(RID in_parser, const Callable &in_callback) = 0;

	virtual Vector<Vector3> simplify_path(const Vector<Vector3> &in_path, real_t in_epsilon) = 0;

	/* SERVER API */

	virtual void set_active(bool in_active) = 0;
	virtual void process(double in_delta_time) = 0;
	virtual void physics_process(double in_delta_time) = 0;
	virtual void init() = 0;
	virtual void sync() = 0;
	virtual void finish() = 0;
	virtual void free_rid(RID in_rid) = 0;

	NavigationSystem3D();
	~NavigationSystem3D() override;

	/* DEBUG API */

	enum ProcessInfo {
		INFO_ACTIVE_MAPS,
		INFO_REGION_COUNT,
		INFO_AGENT_COUNT,
		INFO_LINK_COUNT,
		INFO_POLYGON_COUNT,
		INFO_EDGE_COUNT,
		INFO_EDGE_MERGE_COUNT,
		INFO_EDGE_CONNECTION_COUNT,
		INFO_EDGE_FREE_COUNT,
		INFO_OBSTACLE_COUNT,
	};

	virtual int get_process_info(ProcessInfo in_info) const = 0;

	void set_debug_enabled(bool in_enabled);
	bool get_debug_enabled() const;

protected:
private:
	bool debug_enabled = false;

#ifdef DEBUG_ENABLED
	bool debug_dirty = true;

	bool debug_navigation_enabled = false;
	bool navigation_debug_dirty = true;
	void _emit_navigation_debug_changed_signal();

	bool debug_avoidance_enabled = false;
	bool avoidance_debug_dirty = true;
	void _emit_avoidance_debug_changed_signal();

	Color debug_navigation_edge_connection_color = Color(1.0, 0.0, 1.0, 1.0);
	Color debug_navigation_geometry_edge_color = Color(0.5, 1.0, 1.0, 1.0);
	Color debug_navigation_geometry_face_color = Color(0.5, 1.0, 1.0, 0.4);
	Color debug_navigation_geometry_edge_disabled_color = Color(0.5, 0.5, 0.5, 1.0);
	Color debug_navigation_geometry_face_disabled_color = Color(0.5, 0.5, 0.5, 0.4);
	Color debug_navigation_link_connection_color = Color(1.0, 0.5, 1.0, 1.0);
	Color debug_navigation_link_connection_disabled_color = Color(0.5, 0.5, 0.5, 1.0);
	Color debug_navigation_agent_path_color = Color(1.0, 0.0, 0.0, 1.0);

	real_t debug_navigation_agent_path_point_size = 4.0;

	Color debug_navigation_avoidance_agents_radius_color = Color(1.0, 1.0, 0.0, 0.25);
	Color debug_navigation_avoidance_obstacles_radius_color = Color(1.0, 0.5, 0.0, 0.25);

	Color debug_navigation_avoidance_static_obstacle_pushin_face_color = Color(1.0, 0.0, 0.0, 0.0);
	Color debug_navigation_avoidance_static_obstacle_pushout_face_color = Color(1.0, 1.0, 0.0, 0.5);
	Color debug_navigation_avoidance_static_obstacle_pushin_edge_color = Color(1.0, 0.0, 0.0, 1.0);
	Color debug_navigation_avoidance_static_obstacle_pushout_edge_color = Color(1.0, 1.0, 0.0, 1.0);

	bool debug_navigation_enable_edge_connections = true;
	bool debug_navigation_enable_edge_connections_xray = true;
	bool debug_navigation_enable_edge_lines = true;
	bool debug_navigation_enable_edge_lines_xray = true;
	bool debug_navigation_enable_geometry_face_random_color = true;
	bool debug_navigation_enable_link_connections = true;
	bool debug_navigation_enable_link_connections_xray = true;
	bool debug_navigation_enable_agent_paths = true;
	bool debug_navigation_enable_agent_paths_xray = true;

	bool debug_navigation_avoidance_enable_agents_radius = true;
	bool debug_navigation_avoidance_enable_obstacles_radius = true;
	bool debug_navigation_avoidance_enable_obstacles_static = true;

	Ref<StandardMaterial3D> debug_navigation_geometry_edge_material;
	Ref<StandardMaterial3D> debug_navigation_geometry_face_material;
	Ref<StandardMaterial3D> debug_navigation_geometry_edge_disabled_material;
	Ref<StandardMaterial3D> debug_navigation_geometry_face_disabled_material;
	Ref<StandardMaterial3D> debug_navigation_edge_connections_material;
	Ref<StandardMaterial3D> debug_navigation_link_connections_material;
	Ref<StandardMaterial3D> debug_navigation_link_connections_disabled_material;
	Ref<StandardMaterial3D> debug_navigation_avoidance_agents_radius_material;
	Ref<StandardMaterial3D> debug_navigation_avoidance_obstacles_radius_material;

	Ref<StandardMaterial3D> debug_navigation_avoidance_static_obstacle_pushin_face_material;
	Ref<StandardMaterial3D> debug_navigation_avoidance_static_obstacle_pushout_face_material;
	Ref<StandardMaterial3D> debug_navigation_avoidance_static_obstacle_pushin_edge_material;
	Ref<StandardMaterial3D> debug_navigation_avoidance_static_obstacle_pushout_edge_material;

	Ref<StandardMaterial3D> debug_navigation_agent_path_line_material;
	Ref<StandardMaterial3D> debug_navigation_agent_path_point_material;

public:
	void set_debug_navigation_enabled(bool in_enabled);
	bool get_debug_navigation_enabled() const;

	void set_debug_avoidance_enabled(bool in_enabled);
	bool get_debug_avoidance_enabled() const;

	void set_debug_navigation_edge_connection_color(const Color &in_color);
	Color get_debug_navigation_edge_connection_color() const;

	void set_debug_navigation_geometry_edge_color(const Color &in_color);
	Color get_debug_navigation_geometry_edge_color() const;

	void set_debug_navigation_geometry_face_color(const Color &in_color);
	Color get_debug_navigation_geometry_face_color() const;

	void set_debug_navigation_geometry_edge_disabled_color(const Color &in_color);
	Color get_debug_navigation_geometry_edge_disabled_color() const;

	void set_debug_navigation_geometry_face_disabled_color(const Color &in_color);
	Color get_debug_navigation_geometry_face_disabled_color() const;

	void set_debug_navigation_link_connection_color(const Color &in_color);
	Color get_debug_navigation_link_connection_color() const;

	void set_debug_navigation_link_connection_disabled_color(const Color &in_color);
	Color get_debug_navigation_link_connection_disabled_color() const;

	void set_debug_navigation_agent_path_color(const Color &in_color);
	Color get_debug_navigation_agent_path_color() const;

	void set_debug_navigation_avoidance_agents_radius_color(const Color &in_color);
	Color get_debug_navigation_avoidance_agents_radius_color() const;

	void set_debug_navigation_avoidance_obstacles_radius_color(const Color &in_color);
	Color get_debug_navigation_avoidance_obstacles_radius_color() const;

	void set_debug_navigation_avoidance_static_obstacle_pushin_face_color(const Color &in_color);
	Color get_debug_navigation_avoidance_static_obstacle_pushin_face_color() const;

	void set_debug_navigation_avoidance_static_obstacle_pushout_face_color(const Color &in_color);
	Color get_debug_navigation_avoidance_static_obstacle_pushout_face_color() const;

	void set_debug_navigation_avoidance_static_obstacle_pushin_edge_color(const Color &in_color);
	Color get_debug_navigation_avoidance_static_obstacle_pushin_edge_color() const;

	void set_debug_navigation_avoidance_static_obstacle_pushout_edge_color(const Color &in_color);
	Color get_debug_navigation_avoidance_static_obstacle_pushout_edge_color() const;

	void set_debug_navigation_enable_edge_connections(const bool in_value);
	bool get_debug_navigation_enable_edge_connections() const;

	void set_debug_navigation_enable_edge_connections_xray(const bool in_value);
	bool get_debug_navigation_enable_edge_connections_xray() const;

	void set_debug_navigation_enable_edge_lines(const bool in_value);
	bool get_debug_navigation_enable_edge_lines() const;

	void set_debug_navigation_enable_edge_lines_xray(const bool in_value);
	bool get_debug_navigation_enable_edge_lines_xray() const;

	void set_debug_navigation_enable_geometry_face_random_color(const bool in_value);
	bool get_debug_navigation_enable_geometry_face_random_color() const;

	void set_debug_navigation_enable_link_connections(const bool in_value);
	bool get_debug_navigation_enable_link_connections() const;

	void set_debug_navigation_enable_link_connections_xray(const bool in_value);
	bool get_debug_navigation_enable_link_connections_xray() const;

	void set_debug_navigation_enable_agent_paths(const bool in_value);
	bool get_debug_navigation_enable_agent_paths() const;

	void set_debug_navigation_enable_agent_paths_xray(const bool in_value);
	bool get_debug_navigation_enable_agent_paths_xray() const;

	void set_debug_navigation_agent_path_point_size(real_t in_point_size);
	real_t get_debug_navigation_agent_path_point_size() const;

	void set_debug_navigation_avoidance_enable_agents_radius(const bool in_value);
	bool get_debug_navigation_avoidance_enable_agents_radius() const;

	void set_debug_navigation_avoidance_enable_obstacles_radius(const bool in_value);
	bool get_debug_navigation_avoidance_enable_obstacles_radius() const;

	void set_debug_navigation_avoidance_enable_obstacles_static(const bool in_value);
	bool get_debug_navigation_avoidance_enable_obstacles_static() const;

	Ref<StandardMaterial3D> get_debug_navigation_geometry_face_material();
	Ref<StandardMaterial3D> get_debug_navigation_geometry_edge_material();
	Ref<StandardMaterial3D> get_debug_navigation_geometry_face_disabled_material();
	Ref<StandardMaterial3D> get_debug_navigation_geometry_edge_disabled_material();
	Ref<StandardMaterial3D> get_debug_navigation_edge_connections_material();
	Ref<StandardMaterial3D> get_debug_navigation_link_connections_material();
	Ref<StandardMaterial3D> get_debug_navigation_link_connections_disabled_material();

	Ref<StandardMaterial3D> get_debug_navigation_agent_path_line_material();
	Ref<StandardMaterial3D> get_debug_navigation_agent_path_point_material();

	Ref<StandardMaterial3D> get_debug_navigation_avoidance_agents_radius_material();
	Ref<StandardMaterial3D> get_debug_navigation_avoidance_obstacles_radius_material();

	Ref<StandardMaterial3D> get_debug_navigation_avoidance_static_obstacle_pushin_face_material();
	Ref<StandardMaterial3D> get_debug_navigation_avoidance_static_obstacle_pushout_face_material();
	Ref<StandardMaterial3D> get_debug_navigation_avoidance_static_obstacle_pushin_edge_material();
	Ref<StandardMaterial3D> get_debug_navigation_avoidance_static_obstacle_pushout_edge_material();
#endif // DEBUG_ENABLED
};

DECLARE_VARIANT_ENUM(NavigationSystem3D::ProcessInfo);
