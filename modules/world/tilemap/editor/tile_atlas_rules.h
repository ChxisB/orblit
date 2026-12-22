/**************************************************************************/
/*  tile_atlas_rules.h                                                    */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/list.h"
#include "core/containers/local_vector.h"
#include "core/containers/rb_map.h"
#include "core/containers/vector.h"
#include "core/math/rect2.h"
#include "core/math/rect2i.h"
#include "core/object/property_info.h"
#include "core/string/ustring.h"

// Grid, handle and property rules of the atlas source editor. Nothing here touches the UI or a tile set.
namespace TileAtlasRules {

constexpr int NO_HANDLE = -1;
constexpr int HANDLE_COUNT = 8;

enum SideBit {
	LEFT_BIT = 1,
	TOP_BIT = 2,
	RIGHT_BIT = 4,
	BOTTOM_BIT = 8,
};

enum class HandleCursor {
	DIAGONAL_FORWARD,
	DIAGONAL_BACK,
	VERTICAL,
	HORIZONTAL,
};

// Handles run clockwise from the top left corner. Even numbers are corners and odd numbers are edges,
// so slot `i` owns the corner `2 * i` and the edge `2 * i + 1`.
[[nodiscard]] int corner_handle(int in_slot);
[[nodiscard]] int edge_handle(int in_slot);

// The sides of a tile that a handle drags, as a mix of the side bits.
[[nodiscard]] int sides_moved_by(int in_handle);
[[nodiscard]] HandleCursor cursor_for_handle(int in_handle);

// The neighbor cell a slot grows into: up, right, down, then left.
[[nodiscard]] Vector2i growth_direction(int in_slot);

// A slot can grow when the neighbor cell is free, or when the tile is wider than one cell on that axis
// so it can shrink the other way.
[[nodiscard]] bool can_grow_toward(int in_slot, bool in_has_room, const Vector2i &in_size_in_atlas);

// Where the handles of one selected tile sit. The frame is the tile region grown by one handle toward
// the top left, and each handle is a box of the handle size that starts on a frame corner or edge middle.
struct HandleLayout {
	Rect2 frame;
	Size2 handle_size;
	bool slot_can_grow[4] = { false, false, false, false };

	[[nodiscard]] static HandleLayout around(const Rect2 &in_region, const Size2 &in_handle_size, const bool *in_slot_can_grow);

	// A corner needs both of the slots that meet there. An edge needs only its own.
	[[nodiscard]] bool corner_usable(int in_slot) const;
	[[nodiscard]] bool edge_usable(int in_slot) const;
	[[nodiscard]] Rect2 corner_rect(int in_slot) const;
	[[nodiscard]] Rect2 edge_rect(int in_slot) const;

	// The handle under the point. When two overlap, the one later in clockwise order wins.
	[[nodiscard]] int pick(const Point2 &in_point) const;
};

[[nodiscard]] Vector2i clamped_cell(const Vector2i &in_cell, const Vector2i &in_grid_size);

// The cells between two corner cells, both included.
[[nodiscard]] Rect2i spanned_cells(const Vector2i &in_from, const Vector2i &in_to);

// The same span, cut off at the grid size.
[[nodiscard]] Rect2i dragged_area(const Vector2i &in_from, const Vector2i &in_to, const Vector2i &in_grid_size);

[[nodiscard]] Vector2i cell_origin(const Vector2i &in_margins, const Vector2i &in_separation, const Vector2i &in_cell_size, const Vector2i &in_cell);

// The pixels covered by a block of cells, with the separation between the cells counted in.
[[nodiscard]] Rect2i cells_in_pixels(const Vector2i &in_margins, const Vector2i &in_separation, const Vector2i &in_cell_size, const Rect2i &in_cells);

[[nodiscard]] bool reaches_past_grid(const Vector2i &in_coords, const Vector2i &in_size, const Vector2i &in_grid_size);

// The pixels of a tile that spans several cells.
[[nodiscard]] Rect2i tile_pixels(const Vector2i &in_margins, const Vector2i &in_separation, const Vector2i &in_cell_size, const Vector2i &in_coords, const Vector2i &in_size_in_atlas);

template <class IsOpaque>
[[nodiscard]] bool has_opaque_pixel(const Rect2i &in_region, IsOpaque &&in_is_opaque) {
	const Vector2i end = in_region.get_end();
	for (int x = in_region.position.x; x < end.x; x++) {
		for (int y = in_region.position.y; y < end.y; y++) {
			if (in_is_opaque(x, y)) {
				return true;
			}
		}
	}
	return false;
}

// The tile rectangle after dragging a handle. `in_cell_toward` is asked for the cell the pointer
// reaches in a direction, and only for the sides that the handle moves.
template <class CellToward>
[[nodiscard]] Rect2i resized_tile(const Rect2i &in_old, int in_handle, CellToward &&in_cell_toward) {
	const int sides = sides_moved_by(in_handle);
	Rect2i result = in_old;
	if (sides & LEFT_BIT) {
		const Vector2i cell = in_cell_toward(Vector2i(-1, 0));
		result.position.x = MIN(cell.x + 1, in_old.get_end().x - 1);
		result.size.x = in_old.get_end().x - result.position.x;
	}
	if (sides & TOP_BIT) {
		const Vector2i cell = in_cell_toward(Vector2i(0, -1));
		result.position.y = MIN(cell.y + 1, in_old.get_end().y - 1);
		result.size.y = in_old.get_end().y - result.position.y;
	}
	if (sides & RIGHT_BIT) {
		const Vector2i cell = in_cell_toward(Vector2i(1, 0));
		result.set_end(Vector2i(MAX(cell.x, in_old.position.x + 1), result.get_end().y));
	}
	if (sides & BOTTOM_BIT) {
		const Vector2i cell = in_cell_toward(Vector2i(0, 1));
		result.set_end(Vector2i(result.get_end().x, MAX(cell.y, in_old.position.y + 1)));
	}
	return result;
}

// "physics_layer_3" with the prefix "physics_layer_" gives 3. The rest must be a whole number.
[[nodiscard]] bool parse_indexed_name(const String &in_name, const String &in_prefix, int &out_index);

// "animation_frame_2/duration" gives frame 2 and the field "duration".
[[nodiscard]] bool parse_animation_frame_path(const String &in_path, int &out_frame, String &out_field);

// Stored tile properties start with the tile coordinates, like "3:4/0/probability".
[[nodiscard]] bool parse_tile_key(const String &in_property, Vector2i &out_coords);

// Whether "3:4/2/probability" belongs to alternative 2 of its tile.
[[nodiscard]] bool is_alternative_key(const String &in_property, int in_alternative);

[[nodiscard]] HashMap<Vector2i, Vector<String>> group_by_tile(const List<PropertyInfo> &in_properties);

// Finds the properties that every edited tile has, in the order the first tile lists them.
class CommonPropertyTally {
	struct Key {
		int occurrence = 0;
		String name;

		bool operator<(const Key &in_other) const {
			return occurrence == in_other.occurrence ? name < in_other.name : occurrence < in_other.occurrence;
		}
	};

	struct Entry {
		int uses = 0;
		PropertyInfo info;
	};

	RBMap<Key, Entry> entries;
	LocalVector<Key> in_order;

public:
	// A property that a tile lists twice, such as a repeated group, counts as a separate occurrence each time.
	void add_tile(const List<PropertyInfo> &in_properties, bool in_allows_transform);

	[[nodiscard]] Vector<PropertyInfo> shared_by(int in_tile_count) const;
};

} // namespace TileAtlasRules
