/**************************************************************************/
/*  navigation_mesh_source_geometry_data_planar.h                             */

#pragma once

#include "core/io/resource.h"
#include "core/os/rw_lock.h"

class NavigationMeshSourceGeometryData2D : public Resource {
	friend class NavMeshGenerator2D;

	ORBLIT_CLASS(NavigationMeshSourceGeometryData2D, Resource);
	RWLock geometry_rwlock;

	Vector<Vector<Vector2>> traversable_outlines;
	Vector<Vector<Vector2>> obstruction_outlines;

	Rect2 bounds;
	bool bounds_dirty = true;

public:
	struct ProjectedObstruction;

private:
	Vector<ProjectedObstruction> _projected_obstructions;

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	static void register_members();

public:
	struct ProjectedObstruction {
		static inline uint32_t VERSION = 1; // Increase when format changes so we can detect outdated formats and provide compatibility.

		Vector<float> vertices;
		bool carve = false;
	};

	void _set_traversable_outlines(const Vector<Vector<Vector2>> &in_traversable_outlines);
	const Vector<Vector<Vector2>> &_get_traversable_outlines() const;

	void _set_obstruction_outlines(const Vector<Vector<Vector2>> &in_obstruction_outlines);
	const Vector<Vector<Vector2>> &_get_obstruction_outlines() const;

	void _add_traversable_outline(const Vector<Vector2> &in_shape_outline);
	void _add_obstruction_outline(const Vector<Vector2> &in_shape_outline);

	// kept root node transform here on the geometry data
	// if we add this transform to all exposed functions we need to break comp on all functions later
	// when navmesh changes from global transform to relative to navregion
	// but if it stays here we can just remove it and change the internal functions only
	Transform2D root_node_transform;

	void set_traversable_outlines(const TypedArray<Vector<Vector2>> &in_traversable_outlines);
	TypedArray<Vector<Vector2>> get_traversable_outlines() const;

	void set_obstruction_outlines(const TypedArray<Vector<Vector2>> &in_obstruction_outlines);
	TypedArray<Vector<Vector2>> get_obstruction_outlines() const;

	void append_traversable_outlines(const TypedArray<Vector<Vector2>> &in_traversable_outlines);
	void append_obstruction_outlines(const TypedArray<Vector<Vector2>> &in_obstruction_outlines);

	void add_traversable_outline(const PackedVector2Array &in_shape_outline);
	void add_obstruction_outline(const PackedVector2Array &in_shape_outline);

	bool has_data();
	void clear();
	void clear_projected_obstructions();

	void add_projected_obstruction(const Vector<Vector2> &in_vertices, bool in_carve);
	Vector<ProjectedObstruction> _get_projected_obstructions() const;

	void set_projected_obstructions(const Array &in_array);
	Array get_projected_obstructions() const;

	void merge(const Ref<NavigationMeshSourceGeometryData2D> &in_other_geometry);

	void set_data(const Vector<Vector<Vector2>> &in_traversable_outlines, const Vector<Vector<Vector2>> &in_obstruction_outlines, Vector<ProjectedObstruction> &in_projected_obstructions);
	void get_data(Vector<Vector<Vector2>> &out_traversable_outlines, Vector<Vector<Vector2>> &out_obstruction_outlines, Vector<ProjectedObstruction> &out_projected_obstructions);

	Rect2 get_bounds();

	~NavigationMeshSourceGeometryData2D() { clear(); }
};
