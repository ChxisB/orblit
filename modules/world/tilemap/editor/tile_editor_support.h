/**************************************************************************/
/*  tile_editor_support.h                                                 */

#pragma once

#include "tile_atlas_view.h"

#include "core/containers/rb_set.h"

// Pieces the tile data editors have in common.
namespace TileEditorSupport {

// The colour of the tile grid, from the editor settings.
Color grid_color();

// The colour that marks selected tiles: the grid colour turned half way round the hue wheel.
Color selection_color();

// White for a tile marker, or the selection colour when its tile is selected.
Color marker_color(bool in_selected);

// The cell of the first atlas source for a tile and one of its alternatives.
TileMapCell atlas_cell(const Vector2i &in_coords, int in_alternative = 0);

// The path of a tile property in an atlas source: `x:y/alternative/suffix`.
String property_path(const Vector2i &in_coords, int in_alternative, const String &in_suffix);

// Records, for each painted cell, one property of its tile going back to the old value on undo
// and to the new value on redo. The property is `in_suffix` after the cell's path.
void add_property_undo(TileSetAtlasSource *in_source, const HashMap<TileMapCell, Variant, TileMapCell> &in_previous_values, const Variant &in_new_value, const String &in_suffix);

// Where a tile marker is drawn: the middle of the texture region, moved by the texture origin.
Vector2i marker_position(const Rect2i &in_region, const TileData *in_tile_data);

struct AlternativeAt {
	Vector2i coords;
	int alternative = 0;
};
AlternativeAt alternative_at(const TileAtlasView *in_view, const Vector2 &in_position);

// The tile coordinates covered by a drag between two positions of the atlas view.
Rect2i dragged_rect(const TileAtlasView *in_view, const Vector2 &in_from, const Vector2 &in_to);

// The first-alternative cell of each tile start inside the rectangle that `in_accept` takes.
template <typename Accept>
RBSet<TileMapCell> cells_in_rect(TileSetAtlasSource *in_source, const Rect2i &in_rect, Accept in_accept) {
	RBSet<TileMapCell> cells;
	for (int x = in_rect.get_position().x; x <= in_rect.get_end().x; x++) {
		for (int y = in_rect.get_position().y; y <= in_rect.get_end().y; y++) {
			const Vector2i coords = in_source->get_tile_at_coords(Vector2i(x, y));
			if (coords != TileSetSource::INVALID_ATLAS_COORDS && in_accept(coords)) {
				cells.insert(atlas_cell(coords));
			}
		}
	}
	return cells;
}

// Outlines the tiles that a rectangle drag from `in_drag_start` to the mouse would paint.
void draw_rect_selection(CanvasItem *in_canvas_item, const Transform2D &in_transform, TileAtlasView *in_view, TileSetAtlasSource *in_source, const Vector2 &in_drag_start);

// The position icon, centered on a point of the tile.
void draw_position_icon(CanvasItem *in_canvas_item, const Transform2D &in_transform, const Vector2 &in_position, const Color &in_color);

// Text centered on a tile marker, with a dark outline.
struct LabelStyle {
	int outline_size = 1;
	int drop_divisor = 2;
};
void draw_tile_label(CanvasItem *in_canvas_item, const Point2 &in_anchor, const String &in_text, const Color &in_color, const LabelStyle &in_style);

} // namespace TileEditorSupport
