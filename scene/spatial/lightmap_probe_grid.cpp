/**************************************************************************/
/*  lightmap_probe_grid.cpp                                               */

#include "lightmap_probe_grid.h"

#include "core/math/geometry_spatial.h"

namespace {

// Offset of corner 0 to 7 of a box with those sides, one bit per axis.
Vector3i lightmap_corner_offset(int in_corner, const Vector3i &in_sides) {
	return Vector3i(in_corner & 1 ? in_sides.x : 0, in_corner & 2 ? in_sides.y : 0, in_corner & 4 ? in_sides.z : 0);
}

bool lightmap_has_probe_near(const Vector<Vector3> &in_probes, const Vector3 &in_position, float in_distance) {
	for (const Vector3 &probe : in_probes) {
		if (probe.distance_to(in_position) < in_distance) {
			return true;
		}
	}
	return false;
}

} // namespace

LightmapProbeGrid::LightmapProbeGrid(const AABB &in_bounds, int in_divisions) :
		bounds(in_bounds) {
	const int longest_axis = bounds.get_longest_axis_index();
	cell_size = bounds.size[longest_axis] / in_divisions;
	for (int axis = 0; axis < 3; axis++) {
		if (axis == longest_axis) {
			limit[axis] = in_divisions;
			continue;
		}
		limit[axis] = int(Math::ceil(bounds.size[axis] / cell_size));
		bounds.size[axis] = limit[axis] * cell_size;
	}

	Cell root;
	root.size = in_divisions;
	cells.push_back(root);
}

void LightmapProbeGrid::add_triangles(const Vector<Vector3> &in_points) {
	for (int i = 0; i < in_points.size(); i += 3) {
		const Vector3 triangle[3] = { in_points[i] - bounds.position, in_points[i + 1] - bounds.position, in_points[i + 2] - bounds.position };
		_plot(0, triangle);
	}
}

// Splits every child cell the triangle touches, down to the finest size.
void LightmapProbeGrid::_plot(int in_cell, const Vector3 *in_triangle) {
	for (int i = 0; i < 8; i++) {
		const uint32_t half = cells[in_cell].size / 2;
		const Vector3i offset = cells[in_cell].offset + lightmap_corner_offset(i, Vector3i(half, half, half));
		const AABB box(Vector3(offset) * cell_size, Vector3(half, half, half) * cell_size);
		if (!Geometry3D::triangle_box_overlap(box.get_center(), box.size * 0.5, in_triangle)) {
			continue;
		}

		if (cells[in_cell].children[i] < 0) {
			const int32_t child = cells.size();
			cells.push_back({ offset, half });
			// Indexed again, since the push can move the cells.
			cells[in_cell].children[i] = child;
		}
		if (half > 1) {
			_plot(cells[in_cell].children[i], in_triangle);
		}
	}
}

// Adds a probe on every free corner of the finest cells below in_cell.
void LightmapProbeGrid::_collect(int in_cell, const Vector<Vector3> &in_user_probes, HashSet<Vector3i> &r_taken, LocalVector<Vector3> &r_added) const {
	const Cell &cell = cells[in_cell];
	const Vector3i sides(cell.size, cell.size, cell.size);
	for (int i = 0; i < 8; i++) {
		const Vector3i corner = cell.offset + lightmap_corner_offset(i, sides);
		if (cell.size == 1 && !r_taken.has(corner)) {
			r_taken.insert(corner);
			const Vector3 position = bounds.position + Vector3(corner) * cell_size;
			if (!lightmap_has_probe_near(in_user_probes, position, cell_size * 0.5f)) {
				r_added.push_back(position);
			}
		}
		if (cell.children[i] >= 0) {
			_collect(cell.children[i], in_user_probes, r_taken, r_added);
		}
	}
}

void LightmapProbeGrid::append_probes(Vector<Vector3> &r_probes) const {
	HashSet<Vector3i> taken;
	LocalVector<Vector3> added;

	// The box corners always get a probe, even next to a hand placed one.
	for (int i = 0; i < 8; i++) {
		const Vector3i corner = lightmap_corner_offset(i, limit);
		taken.insert(corner);
		added.push_back(bounds.position + Vector3(corner) * cell_size);
	}
	// The root's own corners are among those, so start at its children.
	for (const int32_t child : cells[0].children) {
		if (child >= 0) {
			_collect(child, r_probes, taken, added);
		}
	}

	for (const Vector3 &position : added) {
		r_probes.push_back(position);
	}
}
