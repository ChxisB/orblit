/**************************************************************************/
/*  tile_map_layer_editor_dock_overlay.cpp                                */

#include "../tile_map_layer.h"
#include "tile_map_layer_editor.h"
#include "tile_map_layer_editor_rules.h"
#include "tile_map_layer_editor_widgets.h"

#include "core/math/random_pcg.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/settings/editor_settings.h"

namespace {

// Cells at the border of the grid that fade out.
constexpr int GRID_FADING_CELLS = 5;

// A grid wider than this is trimmed, because drawing a huge grid can bring the editor down.
constexpr int MAX_GRID_EXTENT = 100;

// A tile is missing when its source, its atlas position or its alternative is gone from the tile set.
bool exists_in_tile_set(const Ref<TileSet> &in_tile_set, const TileMapCell &in_cell) {
	if (!in_tile_set->has_source(in_cell.source_id)) {
		return false;
	}
	TileSetSource *source = *in_tile_set->get_source(in_cell.source_id);
	return source && source->has_tile(in_cell.get_atlas_coords()) && source->has_alternative_tile(in_cell.get_atlas_coords(), in_cell.alternative_tile);
}

// One byte of the hash as a fraction below one.
double hash_byte_fraction(uint32_t in_hash, int in_shift) {
	return (float)((in_hash >> in_shift) & 0xFF) / 256.0;
}

// The same missing tile always gets the same color, so a run of them is easy to tell apart.
Color missing_tile_color(const TileMapCell &in_cell, float in_fade) {
	const int source_id = in_cell.source_id;
	const Vector2i atlas_coords = in_cell.get_atlas_coords();
	const int alternative_tile = in_cell.alternative_tile;
	const Array to_hash = { source_id, atlas_coords, alternative_tile };
	const uint32_t hash = RandomPCG(to_hash.hash()).rand();

	return Color::from_hsv(
			hash_byte_fraction(hash, 24),
			Math::lerp(0.5, 1.0, hash_byte_fraction(hash, 16)),
			Math::lerp(0.5, 1.0, hash_byte_fraction(hash, 8)),
			0.8 * in_fade);
}

} // namespace

void TileMapLayerEditor::_draw_missing_tile_marker(const OverlayView &in_view, const Vector2i &in_coords, const Color &in_color) {
	const Ref<TileSet> &tile_set = in_view.tile_set;
	const Transform2D shape_xform = in_view.xform * TileMapLayerEditorWidgets::tile_transform(tile_set, in_coords);
	tile_set->draw_tile_shape(custom_overlay, shape_xform, in_color, true, warning_pattern_texture);

	const Vector2 icon_size = TileMapLayerEditorRules::missing_tile_icon_size(missing_tile_texture->get_size(), tile_set->get_tile_size());
	const Vector2 icon_size_on_screen = icon_size * in_view.xform.get_scale();
	const Vector2 tile_center = in_view.xform.xform(tile_set->map_to_local(in_coords));
	custom_overlay->draw_texture_rect(missing_tile_texture, Rect2(tile_center - icon_size_on_screen / 2, icon_size_on_screen), false, Color(1, 1, 1, in_view.fade));
}

void TileMapLayerEditor::_draw_invalid_tiles(const OverlayView &in_view) {
	const TypedArray<Vector2i> used_cells = in_view.layer->get_used_cells();
	for (int i = 0; i < used_cells.size(); i++) {
		const Vector2i coords = used_cells[i];
		const TileMapCell cell = in_view.layer->get_cell(coords);
		if (cell.source_id < 0 || exists_in_tile_set(in_view.tile_set, cell)) {
			continue;
		}
		_draw_missing_tile_marker(in_view, coords, missing_tile_color(cell, in_view.fade));
	}
}

Rect2i TileMapLayerEditor::_get_grid_rect(const OverlayView &in_view) const {
	// The cells on screen are bounded by the cells under the four corners of the overlay.
	const Transform2D to_layer_space = in_view.xform.affine_inverse();
	const Size2 screen_size = custom_overlay->get_size();
	const Vector2 corners[] = { Vector2(), Vector2(0, screen_size.height), Vector2(screen_size.width, 0), screen_size };
	Rect2i screen_rect;
	screen_rect.position = in_view.tile_set->local_to_map(to_layer_space.xform(corners[0]));
	for (const Vector2 &corner : corners) {
		screen_rect.expand_to(in_view.tile_set->local_to_map(to_layer_space.xform(corner)));
	}

	const Rect2i used_on_screen = in_view.layer->get_used_rect().intersection(screen_rect.grow(1));
	return TileMapLayerEditorRules::trimmed_to_extent(used_on_screen.grow(GRID_FADING_CELLS), MAX_GRID_EXTENT);
}

void TileMapLayerEditor::_draw_grid(const OverlayView &in_view) {
	const bool display_grid = GET_EDITOR_SETTING("editors/tiles_editor/display_grid");
	if (!display_grid) {
		return;
	}

	const Color grid_color = GET_EDITOR_SETTING("editors/tiles_editor/grid_color");
	const Rect2i grid_rect = _get_grid_rect(in_view);
	TileMapLayerEditorRules::for_each_cell(grid_rect, [&](const Vector2i &in_coords) {
		Color color = grid_color;
		color.a = color.a * TileMapLayerEditorRules::grid_opacity(in_coords - grid_rect.position, grid_rect.size, GRID_FADING_CELLS) * in_view.fade;
		in_view.tile_set->draw_tile_shape(custom_overlay, in_view.xform * TileMapLayerEditorWidgets::tile_transform(in_view.tile_set, in_coords), color, false);
	});
}

void TileMapLayerEditor::_draw_overlay() {
	const TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer || !edited_layer->is_visible_in_stage()) {
		return;
	}
	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return;
	}

	OverlayView view;
	view.layer = edited_layer;
	view.tile_set = tile_set;
	view.xform = CanvasItemEditor::get_singleton()->get_canvas_transform() * edited_layer->get_global_transform_with_canvas();
	view.fade = TileMapLayerEditorRules::overlay_fade(view.xform.get_scale() * Vector2(tile_set->get_tile_size()));
	if (view.fade > 0) {
		_draw_invalid_tiles(view);
		_draw_grid(view);
	}

	tabs_plugins[tabs_bar->get_current_tab()]->forward_canvas_draw_over_viewport(custom_overlay);
}
