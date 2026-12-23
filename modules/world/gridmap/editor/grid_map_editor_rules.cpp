/**************************************************************************/
/*  grid_map_editor_rules.cpp                                             */

#include "grid_map_editor_rules.h"

#include "core/math/geometry_planar.h"
#include "core/variant/variant.h"

namespace GridMapEditorRules {

Box get_ordered_box(const Vector3 &in_click, const Vector3 &in_current) {
	Box box;
	for (int axis = 0; axis < 3; axis++) {
		box.begin[axis] = MIN(in_click[axis], in_current[axis]);
		box.end[axis] = MAX(in_click[axis], in_current[axis]);
	}
	return box;
}

LocalVector<Vector3i> get_box_cells(const Box &in_box) {
	LocalVector<Vector3i> cells;
	for (int x = in_box.begin.x; x <= in_box.end.x; x++) {
		for (int y = in_box.begin.y; y <= in_box.end.y; y++) {
			for (int z = in_box.begin.z; z <= in_box.end.z; z++) {
				cells.push_back(Vector3i(x, y, z));
			}
		}
	}
	return cells;
}

Vector3::Axis get_facing_axis(const Basis &in_grid_basis, const Vector3 &in_direction) {
	// Column n spans the planes that are normal to axis n, so its dot with the view direction ranks them.
	const real_t along[3] = {
		Math::abs(in_grid_basis.get_column(0).dot(in_direction)),
		Math::abs(in_grid_basis.get_column(1).dot(in_direction)),
		Math::abs(in_grid_basis.get_column(2).dot(in_direction)),
	};
	if (along[2] >= along[1] && along[2] >= along[0]) {
		return Vector3::AXIS_Z;
	}
	if (along[1] >= along[2] && along[1] >= along[0]) {
		return Vector3::AXIS_Y;
	}
	return Vector3::AXIS_X;
}

Vector3 get_turn_axis(Vector3::Axis in_axis, bool in_backward) {
	Vector3 turn;
	turn[in_axis] = in_backward ? -1 : 1;
	return turn;
}

LocalVector<Vector3i> get_stroke_cells(const Vector3i &in_from, const Vector3i &in_to, Vector3::Axis in_axis, const int *in_floor) {
	// The two axes that are left are walked as a 2D line.
	const int first = in_axis == 0 ? 1 : 0;
	const int second = in_axis == 2 ? 1 : 2;
	const Vector<Point2i> line = Geometry2D::bresenham_line(Point2i(in_from[first], in_from[second]), Point2i(in_to[first], in_to[second]));

	LocalVector<Vector3i> cells;
	for (const Point2i &point : line) {
		Vector3i cell;
		cell[in_axis] = in_floor[in_axis];
		cell[first] = point[0];
		cell[second] = point[1];
		cells.push_back(cell);
	}
	return cells;
}

FloorScroll add_floor_scroll(double in_rest, double in_delta) {
	FloorScroll scroll;
	scroll.rest = in_rest + in_delta;
	if (Math::abs(scroll.rest) > 1.0) {
		scroll.step = SIGN(scroll.rest);
		scroll.rest -= scroll.step;
	}
	return scroll;
}

Box get_pasted_box(const Basis &in_turn, const Vector3 &in_size, const Vector3 &in_origin) {
	return get_ordered_box(in_origin, in_turn.xform(in_size) + in_origin);
}

bool matches_search(const String &in_name, const String &in_category, const String &in_searched) {
	return in_searched.is_empty() || in_name.to_lower().contains(in_searched) || in_category.contains(in_searched);
}

int clamp_palette_item(int in_item, int in_count) {
	return CLAMP(in_item, -1, in_count - 1);
}

String get_cursor_text(const Vector3i &in_cursor, bool in_selecting, const Box &in_selection) {
	if (!in_selecting) {
		return vformat("(%d, %d, %d)", (int)in_cursor.x, (int)in_cursor.y, (int)in_cursor.z);
	}
	const Vector3 &begin = in_selection.begin;
	const Vector3 &end = in_selection.end;
	const String where = vformat(String::utf8(u8"(%d, %d, %d)  \u2317  (%d, %d, %d)"), (int)in_cursor.x, (int)in_cursor.y, (int)in_cursor.z, (int)begin.x, (int)begin.y, (int)begin.z);
	if (begin == end) {
		return where;
	}
	return where + vformat(String::utf8(u8" \u2192 (%d, %d, %d)"), (int)end.x, (int)end.y, (int)end.z);
}

CategoryMap build_category_map(const LocalVector<CategoryItem> &in_items) {
	CategoryMap map;
	for (const CategoryItem &item : in_items) {
		const Vector<String> parts = item.category.split("/", false);
		String path;
		for (int i = 0; i < parts.size(); i++) {
			if (i == 0 && !map.roots.has(parts[i])) {
				map.roots.push_back(parts[i]);
			}

			const String parent = path;
			path = path.path_join(parts[i]);
			map.items[path].insert(item.id);
			map.children[parent].insert(path);
			// A leaf still gets an entry, so that looking up its children finds an empty set.
			(void)map.children[path];
		}
	}
	return map;
}

// Each face has four corners in turn, and two triangles that share the first and third.
static void add_cube_faces(Vector<Vector3> &out_triangles) {
	static const int corner_order[6] = { 0, 1, 2, 2, 3, 0 };
	for (int face = 0; face < 6; face++) {
		Vector3 corners[4];
		for (int j = 0; j < 4; j++) {
			const float side = 1 - 2 * ((j >> 1) & 1);
			const float across[3] = { 1.0, side, side * (1 - 2 * (j & 1)) };
			for (int k = 0; k < 3; k++) {
				if (face < 3) {
					corners[j][(face + k) % 3] = across[k];
				} else {
					corners[3 - j][(face + k) % 3] = -across[k];
				}
			}
		}
		for (int index : corner_order) {
			out_triangles.push_back(corners[index] * 0.5 + Vector3(0.5, 0.5, 0.5));
		}
	}
}

static void add_plane_outline(Vector<Vector3> &out_outline, int in_axis) {
	static const bool step_first[4] = { false, true, true, false };
	static const bool step_second[4] = { false, false, true, true };

	Vector3 corners[4];
	for (int j = 0; j < 4; j++) {
		if (step_first[j]) {
			corners[j][(in_axis + 1) % 3] = 1.0;
		}
		if (step_second[j]) {
			corners[j][(in_axis + 2) % 3] = 1.0;
		}
	}

	// Each side is drawn as a thin strip, so the outline shows from both sides of the plane.
	Vector3 thickness;
	thickness[in_axis] = 0.01;
	for (int j = 0; j < 4; j++) {
		const Vector3 &next = corners[(j + 1) % 4];
		out_outline.push_back(corners[j] - thickness);
		out_outline.push_back(next - thickness);
		out_outline.push_back(corners[j] + thickness);
		out_outline.push_back(next + thickness);
	}
}

CubeGeometry get_cube_geometry() {
	CubeGeometry geometry;
	add_cube_faces(geometry.triangles);

	const AABB unit(Vector3(0, 0, 0), Vector3(1, 1, 1));
	for (int edge = 0; edge < 12; edge++) {
		Vector3 from;
		Vector3 to;
		unit.get_edge(edge, from, to);
		geometry.lines.push_back(from);
		geometry.lines.push_back(to);
	}

	for (int axis = 0; axis < 3; axis++) {
		add_plane_outline(geometry.plane_outlines[axis], axis);
	}
	return geometry;
}

} // namespace GridMapEditorRules
