/**************************************************************************/
/*  tile_map_layer_editor_rules.h                                         */

#pragma once

#include "core/containers/list.h"
#include "core/containers/rb_set.h"
#include "core/containers/vector.h"
#include "core/math/rect2i.h"
#include "core/math/vector2.h"
#include "core/math/vector2i.h"

// Painting rules of the tile map editor that need no widgets or tile map.
namespace TileMapLayerEditorRules {

enum class Tool {
	SELECT,
	PAINT,
	LINE,
	RECT,
	BUCKET,
	OTHER,
};

enum class Stroke {
	NONE,
	PICK,
	PAINT,
	LINE,
	RECT,
	BUCKET,
};

// What a press with a drawing tool starts. Control picks tiles, shift turns the paint tool into
// a line, and control with shift turns it into a rectangle. The picker button wins over all of it.
[[nodiscard]] Stroke stroke_for_press(Tool in_tool, bool in_picker_pressed, bool in_ctrl, bool in_shift);

// The drawing part of the choice: it ignores the picker, so control never turns a tool into a pick.
[[nodiscard]] Stroke drawing_stroke_for_tool(Tool in_tool, bool in_ctrl, bool in_shift);

enum class PatternTransform {
	ROTATE_LEFT,
	ROTATE_RIGHT,
	FLIP_H,
	FLIP_V,
};

// Where the cell at (x, y) of a pattern of this size lands after the transform.
[[nodiscard]] Vector2i transformed_cell(PatternTransform in_transform, const Vector2i &in_cell, const Vector2i &in_size);

// The flip and transpose flags of an alternative tile after the transform. The other bits stay.
[[nodiscard]] int transformed_alternative(int in_alternative_id, PatternTransform in_transform);

// Position of a cell inside a repeating pattern, always inside the pattern, also for negative offsets.
[[nodiscard]] Vector2i wrapped_pattern_cell(const Vector2i &in_offset, const Vector2i &in_pattern_size);

// Calls the function with the corner of every copy of a pattern that tiles a rectangle, column
// by column. A rectangle dragged to the left or up is aligned to its far side, so the partial
// copy sits at the near side.
template <class Visit>
void for_each_pattern_origin(const Rect2i &in_rect, const Vector2i &in_pattern_size, bool in_aligned_right, bool in_aligned_bottom, Visit &&in_visit) {
	const Vector2i shift(
			in_aligned_right ? -(in_pattern_size.x - (in_rect.size.x % in_pattern_size.x)) : 0,
			in_aligned_bottom ? -(in_pattern_size.y - (in_rect.size.y % in_pattern_size.y)) : 0);
	for (int x = 0; x <= in_rect.size.x / in_pattern_size.x; x++) {
		for (int y = 0; y <= in_rect.size.y / in_pattern_size.y; y++) {
			in_visit(in_rect.position + Vector2i(x, y) * in_pattern_size + shift);
		}
	}
}

// Visits every cell reachable from the start through cells that match, last found first.
// A cell is tested once. The neighbors of a matching cell are tested after it is visited,
// so the visit order is part of the contract: painting a random tile draws from a seeded
// generator in that order.
template <class Matches, class Neighbors, class Visit>
void flood_visit(const Vector2i &in_start, Matches &&in_matches, Neighbors &&in_neighbors, Visit &&in_visit) {
	RBSet<Vector2i> checked;
	List<Vector2i> pending;
	pending.push_back(in_start);
	while (!pending.is_empty()) {
		const Vector2i coords = pending.back()->get();
		pending.pop_back();
		if (checked.has(coords)) {
			continue;
		}
		if (in_matches(coords)) {
			in_visit(coords);
			const auto around = in_neighbors(coords);
			for (int i = 0; i < around.size(); i++) {
				pending.push_back(around[i]);
			}
		}
		checked.insert(coords);
	}
}

// Calls the function with every cell of a rectangle, column by column, without the far edge.
template <class Visit>
void for_each_cell(const Rect2i &in_rect, Visit &&in_visit) {
	const Vector2i end = in_rect.get_end();
	for (int x = in_rect.position.x; x < end.x; x++) {
		for (int y = in_rect.position.y; y < end.y; y++) {
			in_visit(Vector2i(x, y));
		}
	}
}

// The cells spanned by a drag from one cell to another. Both end cells are inside.
[[nodiscard]] Rect2i inclusive_rect(const Vector2i &in_start, const Vector2i &in_end);

// The smallest rectangle that holds the key of every entry. The map must not be empty.
template <class Cells>
[[nodiscard]] Rect2i bounds_of_keys(const Cells &in_cells) {
	Rect2i bounds(in_cells.begin()->key, Vector2i(0, 0));
	for (const auto &cell : in_cells) {
		bounds.expand_to(cell.key);
	}
	bounds.size += Vector2i(1, 1);
	return bounds;
}

// How visible a cell of the preview grid is. The grid fades out over a few cells at its border.
[[nodiscard]] float grid_opacity(const Vector2i &in_cell, const Vector2i &in_grid_size, int in_fading);

// The cell with the smallest x and the smallest y of a selection, or zero when it is empty.
[[nodiscard]] Vector2i min_corner(const RBSet<Vector2i> &in_cells);

// The bounds of a terrain preview. It grows from a one cell rectangle, and expand_to keeps the
// far edge exclusive, so cells right of or below the first one can end up outside the result.
[[nodiscard]] Rect2i terrain_preview_bounds(const RBSet<Vector2i> &in_cells);

// Folds the source of one more picked cell into the sources seen so far.
// -1 means none yet, a value of zero or more is the one shared source and -2 means a mix.
[[nodiscard]] int combine_picked_source(int in_picked, int in_source);

// The index after a step through a ring of items, wrapping at both ends. A count of zero gives zero.
[[nodiscard]] int cycled_index(int in_index, int in_step, int in_count);

enum class LayerHighlight {
	DEFAULT,
	ABOVE,
	BELOW,
};

// How a layer is shown while another layer is edited. Layers that come after the edited one in
// the scene, and layers with a higher z index, are above it. The edited layer keeps its look.
[[nodiscard]] LayerHighlight layer_highlight(bool in_is_edited, bool in_after_edited, int in_layer_z, int in_edited_z);

// Cuts a rectangle to at most this many cells in width and height. Both sides lose the same amount.
[[nodiscard]] Rect2i trimmed_to_extent(const Rect2i &in_rect, int in_max_extent);

// How visible the overlay is for tiles of this size on screen: 0 when they are tiny, 1 when
// they are comfortably big.
[[nodiscard]] float overlay_fade(const Vector2 &in_tile_screen_size);

// Size of the warning icon drawn on a missing tile, in tile units. It is a third of the tile
// along the short side of the icon texture and keeps the proportions of the texture.
[[nodiscard]] Vector2 missing_tile_icon_size(const Vector2 &in_texture_size, const Vector2i &in_tile_size);

// The cells of a line between two cells of a half offset grid that is stored as stacked rows.
// Both end cells are part of the line. Rows are shifted by half a cell, so each step sideways
// depends on the parity of the row it leaves.
[[nodiscard]] Vector<Vector2i> stacked_half_offset_line(const Vector2i &in_from, const Vector2i &in_to);

} // namespace TileMapLayerEditorRules
