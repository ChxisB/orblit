/**************************************************************************/
/*  geometry_spatial_wrap.cpp                                             */

#include "core/math/geometry_spatial.h"
#include "core/math/vector2i.h"

// Wrapping turns triangles into voxels, floods the voxels reachable from the
// border, and walls off whatever the flood could not enter.
namespace {

struct GeometryWrapGrid {
	enum CellState : uint8_t {
		CELL_EMPTY,
		CELL_SOLID,
		CELL_OUTSIDE,
	};

	Vector3i size;
	Vector3 cell_size;
	LocalVector<uint8_t> cells;

	GeometryWrapGrid(const Vector3i &in_size, const Vector3 &in_cell_size) :
			size(in_size), cell_size(in_cell_size) {
		cells.resize_initialized(uint32_t(size.x * size.y * size.z));
		for (uint8_t &cell : cells) {
			cell = CELL_EMPTY;
		}
	}

	[[nodiscard]] bool has(const Vector3i &in_cell) const {
		return in_cell.x >= 0 && in_cell.y >= 0 && in_cell.z >= 0 && in_cell.x < size.x && in_cell.y < size.y && in_cell.z < size.z;
	}

	[[nodiscard]] bool on_border(const Vector3i &in_cell) const {
		return in_cell.x == 0 || in_cell.y == 0 || in_cell.z == 0 || in_cell.x == size.x - 1 || in_cell.y == size.y - 1 || in_cell.z == size.z - 1;
	}

	[[nodiscard]] uint32_t index_of(const Vector3i &in_cell) const {
		return uint32_t((in_cell.x * size.y + in_cell.y) * size.z + in_cell.z);
	}

	[[nodiscard]] Vector3i cell_of(uint32_t in_index) const {
		const int index = int(in_index);
		return Vector3i(index / (size.y * size.z), (index / size.z) % size.y, index % size.z);
	}

	void plot(const Face3 &in_face, const Vector3i &in_origin, const Vector3i &in_extent);
	void flood_outside();
	void add_walls(const Vector3i &in_cell, const Vector3 &in_origin, Vector<Face3> &out_faces) const;
};

// Marks the cells a triangle touches, halving the box until it is one cell.
void GeometryWrapGrid::plot(const Face3 &in_face, const Vector3i &in_origin, const Vector3i &in_extent) {
	AABB box{ Vector3(in_origin), Vector3(in_extent) };
	box.position = box.position * cell_size;
	box.size = box.size * cell_size;
	if (!in_face.intersects_aabb(box)) {
		return;
	}
	if (in_extent == Vector3i(1, 1, 1)) {
		cells[index_of(in_origin)] = CELL_SOLID;
		return;
	}

	// Bit 4, 2 and 1 of the child number pick the upper half on x, y and z.
	for (int child = 0; child < 8; child++) {
		Vector3i origin = in_origin;
		Vector3i extent = in_extent;
		bool exists = true;
		for (int axis = 0; axis < 3; axis++) {
			const bool upper = child & (4 >> axis);
			if (in_extent[axis] == 1) {
				exists = exists && !upper;
				continue;
			}
			const int half = in_extent[axis] / 2;
			origin[axis] += upper ? half : 0;
			extent[axis] = upper ? in_extent[axis] - half : half;
		}
		if (exists) {
			plot(in_face, origin, extent);
		}
	}
}

void GeometryWrapGrid::flood_outside() {
	LocalVector<Vector3i> pending;
	const auto enter = [this, &pending](const Vector3i &in_cell) {
		uint8_t &state = cells[index_of(in_cell)];
		if (state == CELL_EMPTY) {
			state = CELL_OUTSIDE;
			pending.push_back(in_cell);
		}
	};

	for (uint32_t i = 0; i < cells.size(); i++) {
		if (on_border(cell_of(i))) {
			enter(cell_of(i));
		}
	}

	while (!pending.is_empty()) {
		const Vector3i cell = pending[pending.size() - 1];
		pending.resize(pending.size() - 1);
		for (int face = 0; face < 6; face++) {
			Vector3i next = cell;
			next[face % 3] += face < 3 ? 1 : -1;
			if (has(next)) {
				enter(next);
			}
		}
	}
}

// Adds two triangles for each side of the cell that borders the outside.
void GeometryWrapGrid::add_walls(const Vector3i &in_cell, const Vector3 &in_origin, Vector<Face3> &out_faces) const {
	// Corner order across the wall, wound so the triangles face out of the cell.
	static const Vector2i far_winding[4] = { Vector2i(1, 1), Vector2i(1, 0), Vector2i(0, 0), Vector2i(0, 1) };
	static const Vector2i near_winding[4] = { Vector2i(0, 0), Vector2i(1, 0), Vector2i(1, 1), Vector2i(0, 1) };

	for (int face = 0; face < 6; face++) {
		const int axis = face % 3;
		const bool far_side = face < 3;
		Vector3i neighbor = in_cell;
		neighbor[axis] += far_side ? 1 : -1;
		if (has(neighbor) && cells[index_of(neighbor)] != CELL_OUTSIDE) {
			continue;
		}

		const Vector2i *winding = far_side ? far_winding : near_winding;
		Vector3 points[4];
		for (int i = 0; i < 4; i++) {
			Vector3i corner = in_cell;
			corner[axis] += far_side ? 1 : 0;
			corner[(axis + 1) % 3] += winding[i].x;
			corner[(axis + 2) % 3] += winding[i].y;
			points[i] = Vector3(corner) * cell_size;
			points[i] += in_origin;
		}
		out_faces.push_back(Face3(points[0], points[1], points[2]));
		out_faces.push_back(Face3(points[2], points[3], points[0]));
	}
}

// One cell per unit of length, up to a limit that keeps the grid small.
int geometry_wrap_cell_count(real_t in_extent) {
	constexpr double cell_length = 1.0;
	constexpr int most_cells = 20;
	return in_extent / cell_length < most_cells ? (int)(in_extent / cell_length) + 1 : most_cells;
}

} // namespace

Vector<Face3> Geometry3D::wrap_geometry(const Vector<Face3> &in_array, real_t *out_error_arg) {
	AABB bounds = in_array.is_empty() ? AABB() : in_array[0].get_aabb();
	for (int i = 1; i < in_array.size(); i++) {
		bounds.merge_with(in_array[i].get_aabb());
	}
	bounds.grow_by(0.01f); // Faces on the boundary must still fall inside a cell.

	const Vector3i size(geometry_wrap_cell_count(bounds.size.x), geometry_wrap_cell_count(bounds.size.y), geometry_wrap_cell_count(bounds.size.z));
	GeometryWrapGrid grid(size, bounds.size / Vector3(size));
	for (const Face3 &face : in_array) {
		Face3 local = face;
		for (Vector3 &vertex : local.vertex) {
			vertex -= bounds.position;
		}
		grid.plot(local, Vector3i(), size);
	}
	grid.flood_outside();

	Vector<Face3> wrapped;
	for (uint32_t i = 0; i < grid.cells.size(); i++) {
		if (grid.cells[i] != GeometryWrapGrid::CELL_OUTSIDE) {
			grid.add_walls(grid.cell_of(i), bounds.position, wrapped);
		}
	}

	if (out_error_arg) {
		*out_error_arg = grid.cell_size.length();
	}
	return wrapped;
}
