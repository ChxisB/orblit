/**************************************************************************/
/*  tile_set_atlas_source_editor_draw.cpp                                 */

#include "tile_set_atlas_source_editor.h"
#include "tiles_editor_plugin.h"

void TileSetAtlasSourceEditor::_outline_tile_frames(const Vector2i &in_coords, const Color &in_first, const Color &in_rest) {
	const int frames = edited_source->get_tile_animation_frames_count(in_coords);
	for (int frame = 0; frame < frames; frame++) {
		TilesEditorUtils::draw_selection_rect(atlas_overlay.scaled, edited_source->get_tile_texture_region(in_coords, frame), frame == 0 ? in_first : in_rest);
	}
}

void TileSetAtlasSourceEditor::_draw_selected_base_tiles() {
	for (const TileSelection &tile : selected_tiles) {
		if (tile.alternative == 0) {
			_outline_tile_frames(tile.tile, Color(0.0, 1.0, 0.0, 1.0), Color(0.0, 1.0, 0.0, 0.3));
		}
	}
}

void TileSetAtlasSourceEditor::_draw_resize_handles() {
	// Handles show only for a single base tile, and the ones that cannot grow are dimmed.
	if (selected_tiles.size() != 1 || selected_tiles.front()->get().alternative != 0) {
		return;
	}
	const TileAtlasRules::HandleLayout layout = _handle_layout(selected_tiles.front()->get().tile);
	for (int slot = 0; slot < 4; slot++) {
		atlas_overlay.scaled->draw_texture_rect(layout.corner_usable(slot) ? handle_icon : handle_icon_disabled, layout.corner_rect(slot), false);
		atlas_overlay.scaled->draw_texture_rect(layout.edge_usable(slot) ? handle_icon : handle_icon_disabled, layout.edge_rect(slot), false);
	}
}

void TileSetAtlasSourceEditor::_outline_area_tiles(const Color &in_color) {
	const Rect2i area = _dragged_cells();
	RBSet<Vector2i> base_tiles;
	for (int x = area.get_position().x; x < area.get_end().x; x++) {
		for (int y = area.get_position().y; y < area.get_end().y; y++) {
			const Vector2i base_tile = edited_source->get_tile_at_coords(Vector2i(x, y));
			if (base_tile != TileSetSource::INVALID_ATLAS_COORDS) {
				base_tiles.insert(base_tile);
			}
		}
	}
	for (const Vector2i &base_tile : base_tiles) {
		TilesEditorUtils::draw_selection_rect(atlas_overlay.scaled, edited_source->get_tile_texture_region(base_tile), in_color);
	}
}

void TileSetAtlasSourceEditor::_outline_empty_area_cells() {
	const Rect2i area = _dragged_cells();
	for (int x = area.get_position().x; x < area.get_end().x; x++) {
		for (int y = area.get_position().y; y < area.get_end().y; y++) {
			const Vector2i cell(x, y);
			if (edited_source->get_tile_at_coords(cell) == TileSetSource::INVALID_ATLAS_COORDS) {
				TilesEditorUtils::draw_selection_rect(atlas_overlay.scaled, TileAtlasRules::tile_pixels(edited_source->get_margins(), edited_source->get_separation(), edited_source->get_texture_region_size(), cell, Vector2i(1, 1)));
			}
		}
	}
}

void TileSetAtlasSourceEditor::_draw_drag_preview() {
	switch (drag.gesture) {
		case Gesture::REMOVE_TILES:
			for (const Vector2i &base_tile : drag.touched) {
				_outline_tile_frames(base_tile, Color(0.0, 0.0, 0.0), Color(0.0, 0.0, 0.0));
			}
			break;
		case Gesture::SELECT_RECT:
			_outline_area_tiles(Color(1.0, 1.0, 0.0));
			break;
		case Gesture::REMOVE_TILES_IN_RECT:
			_outline_area_tiles(Color(0.0, 0.0, 0.0));
			break;
		case Gesture::CREATE_TILES_IN_RECT:
			_outline_empty_area_cells();
			break;
		default:
			break;
	}
}

void TileSetAtlasSourceEditor::_draw_hovered_cell() {
	const Vector2i margins = edited_source->get_margins();
	const Vector2i separation = edited_source->get_separation();
	const Vector2i cell_size = edited_source->get_texture_region_size();

	if (drag.gesture == Gesture::REMOVE_TILES_IN_RECT || drag.gesture == Gesture::CREATE_TILES_IN_RECT) {
		TilesEditorUtils::draw_selection_rect(atlas_overlay.scaled, TileAtlasRules::cells_in_pixels(margins, separation, cell_size, _dragged_cells()));
		return;
	}

	if (!Rect2i(Vector2i(), edited_source->get_atlas_grid_size()).has_point(hovered_cell)) {
		return;
	}
	const Vector2i hovered_tile = edited_source->get_tile_at_coords(hovered_cell);
	if (hovered_tile != TileSetSource::INVALID_ATLAS_COORDS) {
		_outline_tile_frames(hovered_tile, Color(1.0, 0.8, 0.0, 0.6), Color(1.0, 0.8, 0.0, 0.3));
	} else if (_setup_active()) {
		// An empty cell shows only while tiles are being added or removed.
		TilesEditorUtils::draw_selection_rect(atlas_overlay.scaled, TileAtlasRules::tile_pixels(margins, separation, cell_size, hovered_cell, Vector2i(1, 1)));
	}
}

void TileSetAtlasSourceEditor::_tile_atlas_control_draw() {
	if (_select_active()) {
		_draw_selected_base_tiles();
		_draw_resize_handles();
	}
	_draw_drag_preview();
	_draw_hovered_cell();
}

void TileSetAtlasSourceEditor::_draw_data_over_tile(Control *in_scaled_overlay, Control *in_canvas, const Vector2 &in_center, const TileSelection &in_tile, bool in_selected) {
	Transform2D xform = in_scaled_overlay->get_parent_control()->get_transform();
	xform.translate_local(in_center + edited_source->get_tile_data(in_tile.tile, in_tile.alternative)->get_texture_origin());

	TileMapCell cell;
	cell.source_id = edited_source_id;
	cell.set_atlas_coords(in_tile.tile);
	cell.alternative_tile = in_tile.alternative;
	active_data_editor->draw_over_tile(in_canvas, xform, cell, in_selected);
}

void TileSetAtlasSourceEditor::_tile_atlas_control_unscaled_draw() {
	if (!active_data_editor) {
		return;
	}

	for (int i = 0; i < edited_source->get_tiles_count(); i++) {
		const Vector2i coords = edited_source->get_tile_id(i);
		if (_select_active() && _tile_is_selected(coords, 0)) {
			continue;
		}
		// The region is cut to whole pixels before the center is taken.
		const Rect2i region = edited_source->get_tile_texture_region(coords);
		_draw_data_over_tile(atlas_overlay.scaled, atlas_overlay.unscaled, Rect2(region).get_center(), { coords, 0 }, false);
	}

	// Selected tiles go last so that they sit on top.
	if (_select_active()) {
		for (const TileSelection &tile : selected_tiles) {
			if (tile.alternative == 0) {
				const Rect2i region = edited_source->get_tile_texture_region(tile.tile);
				_draw_data_over_tile(atlas_overlay.scaled, atlas_overlay.unscaled, Rect2(region).get_center(), tile, true);
			}
		}
	}

	if (_paint_active()) {
		active_data_editor->forward_draw_over_atlas(atlas_view, edited_source, atlas_overlay.unscaled, atlas_overlay.scaled->get_parent_control()->get_transform());
	}
}

void TileSetAtlasSourceEditor::_tile_alternatives_control_draw() {
	if (!_select_active()) {
		return;
	}

	const Vector2i hovered_tile = Vector2(hovered_alternative.x, hovered_alternative.y);
	if (hovered_tile != TileSetSource::INVALID_ATLAS_COORDS) {
		const Rect2i rect = atlas_view->get_alternative_tile_rect(hovered_tile, hovered_alternative.z);
		if (rect != Rect2i()) {
			TilesEditorUtils::draw_selection_rect(alternatives_overlay.scaled, rect, Color(1.0, 0.8, 0.0, 0.5));
		}
	}

	for (const TileSelection &tile : selected_tiles) {
		if (tile.alternative < 1) {
			continue;
		}
		const Rect2i rect = atlas_view->get_alternative_tile_rect(tile.tile, tile.alternative);
		if (rect != Rect2i()) {
			TilesEditorUtils::draw_selection_rect(alternatives_overlay.scaled, rect);
		}
	}
}

void TileSetAtlasSourceEditor::_tile_alternatives_control_unscaled_draw() {
	if (!active_data_editor) {
		return;
	}

	for (int i = 0; i < edited_source->get_tiles_count(); i++) {
		const Vector2i coords = edited_source->get_tile_id(i);
		for (int j = 0; j < edited_source->get_alternative_tiles_count(coords); j++) {
			const int alternative = edited_source->get_alternative_tile_id(coords, j);
			if (alternative == 0 || (_select_active() && _tile_is_selected(coords, alternative))) {
				continue;
			}
			const Rect2i rect = atlas_view->get_alternative_tile_rect(coords, alternative);
			_draw_data_over_tile(alternatives_overlay.scaled, alternatives_overlay.unscaled, Vector2(rect.get_center()), { coords, alternative }, false);
		}
	}

	if (_select_active()) {
		for (const TileSelection &tile : selected_tiles) {
			if (tile.alternative != 0) {
				const Rect2i rect = atlas_view->get_alternative_tile_rect(tile.tile, tile.alternative);
				_draw_data_over_tile(alternatives_overlay.scaled, alternatives_overlay.unscaled, Vector2(rect.get_center()), tile, true);
			}
		}
	}

	if (_paint_active()) {
		// The transform comes from the atlas side, as it always has.
		active_data_editor->forward_draw_over_alternatives(atlas_view, edited_source, alternatives_overlay.unscaled, atlas_overlay.scaled->get_parent_control()->get_transform());
	}
}
