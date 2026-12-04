/**************************************************************************/
/*  lightmap_probe_grid.h                                                 */

#pragma once

#include "core/containers/hash_set.h"
#include "core/containers/local_vector.h"
#include "core/containers/vector.h"
#include "core/math/aabb.h"
#include "core/math/vector3i.h"

// A grid over the bake bounds that is only fine where there is geometry.
class LightmapProbeGrid {
	struct Cell {
		// Position and side, counted in finest cells.
		Vector3i offset;
		uint32_t size = 0;
		int32_t children[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
	};

	AABB bounds;
	// Finest cells along each axis.
	Vector3i limit;
	float cell_size = 0.0f;
	// The first one is the root.
	LocalVector<Cell> cells;

	void _plot(int in_cell, const Vector3 *in_triangle);
	void _collect(int in_cell, const Vector<Vector3> &in_user_probes, HashSet<Vector3i> &r_taken, LocalVector<Vector3> &r_added) const;

public:
	// in_divisions splits the longest side of in_bounds.
	LightmapProbeGrid(const AABB &in_bounds, int in_divisions);

	// in_points holds three corners per triangle.
	void add_triangles(const Vector<Vector3> &in_points);
	// r_probes holds the hand placed probes, which the grid keeps clear of.
	void append_probes(Vector<Vector3> &r_probes) const;

	// The bounds, grown to end on a cell boundary.
	AABB get_bounds() const { return bounds; }
};
