/**************************************************************************/
/*  navigation_mesh.h                                                     */

#pragma once

#include "core/os/rw_lock.h"
#include "scene/resources/mesh.h"
#include "systems/navigation_spatial/navigation_constants_spatial.h"

class NavigationMesh : public Resource {
	ORBLIT_CLASS(NavigationMesh, Resource);
	RWLock rwlock;

	Vector<Vector3> vertices;
	Vector<Vector<int>> polygons;
	Ref<ArrayMesh> debug_mesh;

protected:
	static void register_members();
	void _validate_property(PropertyInfo &in_property) const;

	void _set_polygons(const Array &in_array);
	Array _get_polygons() const;

public:
	enum SamplePartitionType {
		SAMPLE_PARTITION_WATERSHED = 0,
		SAMPLE_PARTITION_MONOTONE,
		SAMPLE_PARTITION_LAYERS,
		SAMPLE_PARTITION_MAX
	};

	enum ParsedGeometryType {
		PARSED_GEOMETRY_MESH_INSTANCES = 0,
		PARSED_GEOMETRY_STATIC_COLLIDERS,
		PARSED_GEOMETRY_BOTH,
		PARSED_GEOMETRY_MAX
	};

	enum SourceGeometryMode {
		SOURCE_GEOMETRY_ROOT_NODE_CHILDREN = 0,
		SOURCE_GEOMETRY_GROUPS_WITH_CHILDREN,
		SOURCE_GEOMETRY_GROUPS_EXPLICIT,
		SOURCE_GEOMETRY_MAX
	};

protected:
	float cell_size = NavigationDefaults3D::NAV_MESH_CELL_SIZE;
	float cell_height = NavigationDefaults3D::NAV_MESH_CELL_HEIGHT;
	float border_size = 0.0f;
	float agent_height = 1.5f;
	float agent_radius = 0.5f;
	float agent_max_climb = 0.25f;
	float agent_max_slope = 45.0f;
	float region_min_size = 2.0f;
	float region_merge_size = 20.0f;
	float edge_max_length = 0.0f;
	float edge_max_error = 1.3f;
	float vertices_per_polygon = 6.0f;
	float detail_sample_distance = 6.0f;
	float detail_sample_max_error = 1.0f;

	SamplePartitionType partition_type = SAMPLE_PARTITION_WATERSHED;
	ParsedGeometryType parsed_geometry_type = PARSED_GEOMETRY_BOTH;
	uint32_t collision_mask = 0xFFFFFFFF;

	SourceGeometryMode source_geometry_mode = SOURCE_GEOMETRY_ROOT_NODE_CHILDREN;
	StringName source_group_name = "navigation_mesh_source_group";

	bool filter_low_hanging_obstacles = false;
	bool filter_ledge_spans = false;
	bool filter_walkable_low_height_spans = false;
	AABB filter_baking_aabb;
	Vector3 filter_baking_aabb_offset;

public:
	// Recast settings
	void set_sample_partition_type(SamplePartitionType in_value);
	SamplePartitionType get_sample_partition_type() const;

	void set_parsed_geometry_type(ParsedGeometryType in_value);
	ParsedGeometryType get_parsed_geometry_type() const;

	void set_collision_mask(uint32_t in_mask_arg);
	uint32_t get_collision_mask() const;

	void set_collision_mask_value(int in_layer_number, bool in_value);
	bool get_collision_mask_value(int in_layer_number) const;

	void set_source_geometry_mode(SourceGeometryMode in_geometry_mode);
	SourceGeometryMode get_source_geometry_mode() const;

	void set_source_group_name(const StringName &in_group_name);
	StringName get_source_group_name() const;

	void set_cell_size(float in_value);
	float get_cell_size() const;

	void set_cell_height(float in_value);
	float get_cell_height() const;

	void set_border_size(float in_value);
	float get_border_size() const;

	void set_agent_height(float in_value);
	float get_agent_height() const;

	void set_agent_radius(float in_value);
	float get_agent_radius();

	void set_agent_max_climb(float in_value);
	float get_agent_max_climb() const;

	void set_agent_max_slope(float in_value);
	float get_agent_max_slope() const;

	void set_region_min_size(float in_value);
	float get_region_min_size() const;

	void set_region_merge_size(float in_value);
	float get_region_merge_size() const;

	void set_edge_max_length(float in_value);
	float get_edge_max_length() const;

	void set_edge_max_error(float in_value);
	float get_edge_max_error() const;

	void set_vertices_per_polygon(float in_value);
	float get_vertices_per_polygon() const;

	void set_detail_sample_distance(float in_value);
	float get_detail_sample_distance() const;

	void set_detail_sample_max_error(float in_value);
	float get_detail_sample_max_error() const;

	void set_filter_low_hanging_obstacles(bool in_value);
	bool get_filter_low_hanging_obstacles() const;

	void set_filter_ledge_spans(bool in_value);
	bool get_filter_ledge_spans() const;

	void set_filter_walkable_low_height_spans(bool in_value);
	bool get_filter_walkable_low_height_spans() const;

	void set_filter_baking_aabb(const AABB &in_aabb_arg);
	AABB get_filter_baking_aabb() const;

	void set_filter_baking_aabb_offset(const Vector3 &in_aabb_offset);
	Vector3 get_filter_baking_aabb_offset() const;

	void create_from_mesh(const Ref<Mesh> &in_mesh);

	void set_vertices(const Vector<Vector3> &in_vertices);
	Vector<Vector3> get_vertices() const;

	void add_polygon(const Vector<int> &in_polygon);
	int get_polygon_count() const;
	Vector<int> get_polygon(int in_idx_arg);
	void clear_polygons();
	void set_polygons(const Vector<Vector<int>> &in_polygons);
	Vector<Vector<int>> get_polygons() const;

	void clear();

	void set_data(const Vector<Vector3> &in_vertices, const Vector<Vector<int>> &in_polygons);
	void get_data(Vector<Vector3> &out_vertices, Vector<Vector<int>> &out_polygons_arg);

#ifdef DEBUG_ENABLED
	Ref<ArrayMesh> get_debug_mesh();
#endif // DEBUG_ENABLED
};

DECLARE_VARIANT_ENUM(NavigationMesh::SamplePartitionType);
DECLARE_VARIANT_ENUM(NavigationMesh::ParsedGeometryType);
DECLARE_VARIANT_ENUM(NavigationMesh::SourceGeometryMode);
