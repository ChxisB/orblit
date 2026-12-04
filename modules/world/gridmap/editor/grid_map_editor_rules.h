/**************************************************************************/
/*  grid_map_editor_rules.h                                               */

#pragma once

#include "core/containers/a_hash_map.h"
#include "core/containers/hash_set.h"
#include "core/containers/local_vector.h"
#include "core/math/aabb.h"
#include "core/math/basis.h"
#include "core/math/vector3.h"
#include "core/math/vector3i.h"
#include "core/string/string_name.h"
#include "core/string/ustring.h"

// Rules of the GridMap editor that need no editor, so they can be tested alone.
namespace GridMapEditorRules {

struct Box {
	Vector3 begin;
	Vector3 end;
};

// The corners of a drag, with the lower value of each axis in `begin`.
[[nodiscard]] Box get_ordered_box(const Vector3 &in_click, const Vector3 &in_current);

// The cells of a box, corners included. Corners are cut to whole cells, and x runs slowest.
[[nodiscard]] LocalVector<Vector3i> get_box_cells(const Box &in_box);

// The axis that a viewport looking along `in_direction` sees the grid planes of. Ties go to Z, then Y.
[[nodiscard]] Vector3::Axis get_facing_axis(const Basis &in_grid_basis, const Vector3 &in_direction);

// The axis of one quarter turn that the cursor rotate commands make.
[[nodiscard]] Vector3 get_turn_axis(Vector3::Axis in_axis, bool in_backward);

// The cells on a line between two cells of the plane at `in_floor[in_axis]`, ends included.
[[nodiscard]] LocalVector<Vector3i> get_stroke_cells(const Vector3i &in_from, const Vector3i &in_to, Vector3::Axis in_axis, const int *in_floor);

// A scroll adds up until it is worth a whole floor.
struct FloorScroll {
	int step = 0;
	double rest = 0.0;
};
[[nodiscard]] FloorScroll add_floor_scroll(double in_rest, double in_delta);

// The box that a rotated clipboard covers, as the selection that follows a paste.
[[nodiscard]] Box get_pasted_box(const Basis &in_turn, const Vector3 &in_size, const Vector3 &in_origin);

[[nodiscard]] bool matches_search(const String &in_name, const String &in_category, const String &in_searched);

// An item picked from the outside is kept in the range of the library, with -1 for none.
[[nodiscard]] int clamp_palette_item(int in_item, int in_count);

[[nodiscard]] String get_cursor_text(const Vector3i &in_cursor, bool in_selecting, const Box &in_selection);

struct CategoryItem {
	int id = 0;
	String category;
};

// Items hold a category path such as "walls/stone". Every prefix of a path is a category of its own.
struct CategoryMap {
	LocalVector<StringName> roots;
	AHashMap<StringName, HashSet<int>> items;
	AHashMap<StringName, HashSet<StringName>> children;
};
[[nodiscard]] CategoryMap build_category_map(const LocalVector<CategoryItem> &in_items);

// The faces and edges of a unit cube, and a thin outline of its middle plane for each axis.
struct CubeGeometry {
	Vector<Vector3> triangles;
	Vector<Vector3> lines;
	Vector<Vector3> plane_outlines[3];
};
[[nodiscard]] CubeGeometry get_cube_geometry();

} // namespace GridMapEditorRules
