/**************************************************************************/
/*  navigation_polygon.h                                                  */

#pragma once

#include "scene/resources/navigation_mesh.h"
#include "systems/navigation_planar/navigation_constants_planar.h"

class NavigationPolygon : public Resource {
	ORBLIT_CLASS(NavigationPolygon, Resource);
	RWLock rwlock;

	Vector<Vector2> vertices;
	Vector<Vector<int>> polygons;
	Vector<Vector<Vector2>> outlines;

	mutable Rect2 item_rect;
	mutable bool rect_cache_dirty = true;

	Mutex navigation_mesh_generation;
	// Navigation mesh
	Ref<NavigationMesh> navigation_mesh;

	real_t cell_size = NavigationDefaults2D::NAV_MESH_CELL_SIZE;
	real_t border_size = 0.0f;

	Rect2 baking_rect;
	Vector2 baking_rect_offset;

protected:
	static void register_members();
	void _validate_property(PropertyInfo &in_property) const;

	void _set_polygons(const TypedArray<Vector<int32_t>> &in_array);
	TypedArray<Vector<int32_t>> _get_polygons() const;

	void _set_outlines(const TypedArray<Vector<Vector2>> &in_array);
	TypedArray<Vector<Vector2>> _get_outlines() const;

public:
#ifdef DEBUG_ENABLED
	Rect2 _edit_get_rect() const;
	bool _edit_is_selected_on_click(const Point2 &in_point, double in_tolerance) const;
#endif // DEBUG_ENABLED

	enum SamplePartitionType {
		SAMPLE_PARTITION_CONVEX_PARTITION = 0,
		SAMPLE_PARTITION_TRIANGULATE,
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

	real_t agent_radius = 10.0f;

	SamplePartitionType partition_type = SAMPLE_PARTITION_CONVEX_PARTITION;
	ParsedGeometryType parsed_geometry_type = PARSED_GEOMETRY_BOTH;
	uint32_t parsed_collision_mask = 0xFFFFFFFF;

	SourceGeometryMode source_geometry_mode = SOURCE_GEOMETRY_ROOT_NODE_CHILDREN;
	StringName source_geometry_group_name = "navigation_polygon_source_geometry_group";

	void set_vertices(const Vector<Vector2> &in_vertices);
	const Vector<Vector2> &get_vertices() const _LIFETIME_BOUND_;

	void add_polygon(const Vector<int> &in_polygon);
	int get_polygon_count() const;

	void add_outline(const Vector<Vector2> &in_outline);
	void add_outline_at_index(const Vector<Vector2> &in_outline, int in_index);
	void set_outline(int in_idx_arg, const Vector<Vector2> &in_outline);
	Vector<Vector2> get_outline(int in_idx_arg) const;
	void remove_outline(int in_idx_arg);
	int get_outline_count() const;
	void set_outlines(const Vector<Vector<Vector2>> &in_outlines);
	Vector<Vector<Vector2>> get_outlines() const;

	void clear_outlines();

	void set_polygons(const Vector<Vector<int>> &in_polygons);
	Vector<Vector<int>> get_polygons() const;
	Vector<int> get_polygon(int in_idx_arg);
	void clear_polygons();

	void set_sample_partition_type(SamplePartitionType in_value);
	SamplePartitionType get_sample_partition_type() const;

	void set_parsed_geometry_type(ParsedGeometryType in_geometry_type);
	ParsedGeometryType get_parsed_geometry_type() const;

	void set_parsed_collision_mask(uint32_t in_mask_arg);
	uint32_t get_parsed_collision_mask() const;

	void set_parsed_collision_mask_value(int in_layer_number, bool in_value);
	bool get_parsed_collision_mask_value(int in_layer_number) const;

	void set_source_geometry_mode(SourceGeometryMode in_geometry_mode);
	SourceGeometryMode get_source_geometry_mode() const;

	void set_source_geometry_group_name(const StringName &in_group_name);
	StringName get_source_geometry_group_name() const;

	void set_agent_radius(real_t in_value);
	real_t get_agent_radius() const;

	Ref<NavigationMesh> get_navigation_mesh();

	void set_cell_size(real_t in_cell_size);
	real_t get_cell_size() const;

	void set_border_size(real_t in_value);
	real_t get_border_size() const;

	void set_baking_rect(const Rect2 &in_rect_arg);
	Rect2 get_baking_rect() const;

	void set_baking_rect_offset(const Vector2 &in_rect_offset);
	Vector2 get_baking_rect_offset() const;

	void clear();

	void set_data(const Vector<Vector2> &in_vertices, const Vector<Vector<int>> &in_polygons);
	void set_data(const Vector<Vector2> &in_vertices, const Vector<Vector<int>> &in_polygons, const Vector<Vector<Vector2>> &in_outlines);
	void get_data(Vector<Vector2> &out_vertices, Vector<Vector<int>> &out_polygons_arg);
	void get_data(Vector<Vector2> &out_vertices, Vector<Vector<int>> &out_polygons_arg, Vector<Vector<Vector2>> &out_outlines);
};

DECLARE_VARIANT_ENUM(NavigationPolygon::SamplePartitionType);
DECLARE_VARIANT_ENUM(NavigationPolygon::ParsedGeometryType);
DECLARE_VARIANT_ENUM(NavigationPolygon::SourceGeometryMode);
