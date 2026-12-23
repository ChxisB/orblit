/**************************************************************************/
/*  tile_map_layer_editor_tiles_selection.cpp                             */

#include "tile_map_layer_editor.h"
#include "tile_map_layer_editor_cells.h"
#include "tile_map_layer_editor_rules.h"
#include "tile_map_layer_editor_widgets.h"
#include "tiles_editor_plugin.h"

#include "editor/scene/canvas_item_editor_plugin.h"

namespace {
namespace Rules = TileMapLayerEditorRules;

// Calls the function with the tile that starts at each cell of the region. Cells without a tile are skipped.
template <class Visit>
void for_each_atlas_tile(const TileSetAtlasSource *in_atlas, const Rect2i &in_region, Visit &&in_visit) {
	Rules::for_each_cell(in_region, [&](const Vector2i &coords) {
		const Vector2i tile = in_atlas->get_tile_at_coords(coords);
		if (tile != TileSetSource::INVALID_ATLAS_COORDS) {
			in_visit(tile);
		}
	});
}

bool tile_exists(const Ref<TileSet> &in_tile_set, const TileMapCell &in_cell) {
	return in_tile_set->has_source(in_cell.source_id) &&
			in_tile_set->get_source(in_cell.source_id)->has_tile(in_cell.get_atlas_coords()) &&
			in_tile_set->get_source(in_cell.source_id)->has_alternative_tile(in_cell.get_atlas_coords(), in_cell.alternative_tile);
}
} // namespace

void TileMapLayerEditorTilesPlugin::_clear_selection_state() {
	tile_set_selection.clear();
	patterns_item_list->deselect_all();
	tile_map_selection.clear();
	selection_pattern.instantiate();
}

void TileMapLayerEditorTilesPlugin::_update_fix_selected_and_hovered() {
	const EditedTiles edited = _get_edited_tiles();
	const int source_index = sources_list->get_current();
	if (!edited || source_index < 0 || source_index >= sources_list->get_item_count()) {
		hovered_tile = TileMapCell();
		_clear_selection_state();
		return;
	}

	const int source_id = sources_list->get_item_metadata(source_index);
	if (source_id != hovered_tile.source_id || !tile_exists(edited.tile_set, hovered_tile)) {
		hovered_tile = TileMapCell();
	}

	for (RBSet<TileMapCell>::Element *element = tile_set_selection.front(); element;) {
		RBSet<TileMapCell>::Element *next = element->next();
		if (!tile_exists(edited.tile_set, element->get())) {
			tile_set_selection.erase(element);
		}
		element = next;
	}

	for (const KeyValue<Vector2i, TileMapCell> &entry : selection_pattern->get_pattern()) {
		const Vector2i key = entry.key;
		if (!tile_exists(edited.tile_set, entry.value)) {
			selection_pattern->remove_cell(key);
		}
	}
}

void TileMapLayerEditorTilesPlugin::_fix_invalid_tiles_in_tile_map_selection() {
	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	RBSet<Vector2i> emptied;
	for (const Vector2i &selected : tile_map_selection) {
		if (edited_layer->get_cell(selected) == TileMapCell()) {
			emptied.insert(selected);
		}
	}
	for (const Vector2i &coords : emptied) {
		tile_map_selection.erase(coords);
	}
}

void TileMapLayerEditorTilesPlugin::patterns_item_list_empty_clicked(const Vector2 &in_pos_arg, MouseButton in_mouse_button_index) {
	if (in_mouse_button_index == MouseButton::LEFT) {
		_update_selection_pattern_from_tileset_pattern_selection();
	}
}

void TileMapLayerEditorTilesPlugin::_update_selection_pattern_from_tilemap_selection() {
	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return;
	}

	TypedArray<Vector2i> coords_array;
	for (const Vector2i &coords : tile_map_selection) {
		coords_array.push_back(coords);
	}
	selection_pattern = edited.layer->get_pattern(coords_array);
	_update_transform_buttons();
}

void TileMapLayerEditorTilesPlugin::_append_source_to_selection_pattern(const Ref<TileSet> &in_tile_set, int in_source_id, const List<const TileMapCell *> &in_cells, int &io_vertical_offset) {
	List<const TileMapCell *> loose_cells;
	HashMap<Vector2i, const TileMapCell *> by_atlas_coords;
	Rect2i atlas_bounds;

	if (Object::cast_to<TileSetAtlasSource>(*in_tile_set->get_source(in_source_id))) {
		// Tiles with no alternative keep their layout from the atlas. The others follow in a row.
		for (const TileMapCell *cell : in_cells) {
			if (cell->alternative_tile == 0) {
				by_atlas_coords[cell->get_atlas_coords()] = cell;
			} else {
				loose_cells.push_back(cell);
			}
		}
		HashMap<Vector2i, const TileMapCell *>::Iterator first = by_atlas_coords.begin();
		if (first) {
			atlas_bounds = Rect2i(first->key, Vector2i(1, 1));
			for (; first; ++first) {
				atlas_bounds.expand_to(first->key + Vector2i(1, 1));
				atlas_bounds.expand_to(first->key);
			}
		}
	} else {
		for (const TileMapCell *cell : in_cells) {
			loose_cells.push_back(cell);
		}
	}

	for (const KeyValue<Vector2i, const TileMapCell *> &placed : by_atlas_coords) {
		selection_pattern->set_cell(placed.key - atlas_bounds.position + Vector2i(0, io_vertical_offset), placed.value->source_id, placed.value->get_atlas_coords(), placed.value->alternative_tile);
	}
	const Vector2i organized_size = selection_pattern->get_size();
	int loose_index = 0;
	for (const TileMapCell *cell : loose_cells) {
		selection_pattern->set_cell(Vector2(organized_size.x + loose_index, io_vertical_offset), cell->source_id, cell->get_atlas_coords(), cell->alternative_tile);
		loose_index++;
	}
	io_vertical_offset += MAX(organized_size.y, 1);
}

void TileMapLayerEditorTilesPlugin::_update_selection_pattern_from_tileset_tiles_selection() {
	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return;
	}

	tile_map_selection.clear();
	selection_pattern.instantiate();

	HashMap<int, List<const TileMapCell *>> per_source;
	for (const TileMapCell &selected : tile_set_selection) {
		per_source[selected.source_id].push_back(&selected);
	}

	int vertical_offset = 0;
	for (const KeyValue<int, List<const TileMapCell *>> &source : per_source) {
		_append_source_to_selection_pattern(edited.tile_set, source.key, source.value, vertical_offset);
	}
	CanvasItemEditor::get_singleton()->update_viewport();
	_update_transform_buttons();
}

void TileMapLayerEditorTilesPlugin::_update_selection_pattern_from_tileset_pattern_selection() {
	if (!_get_edited_tiles()) {
		return;
	}

	tile_map_selection.clear();
	selection_pattern.instantiate();
	if (patterns_item_list->get_selected_items().size() >= 1) {
		selection_pattern = patterns_item_list->get_item_metadata(patterns_item_list->get_selected_items()[0]);
	}
	CanvasItemEditor::get_singleton()->update_viewport();
}

void TileMapLayerEditorTilesPlugin::_update_tileset_selection_from_selection_pattern() {
	tile_set_selection.clear();
	TypedArray<Vector2i> used_cells = selection_pattern->get_used_cells();
	for (int i = 0; i < used_cells.size(); i++) {
		const TileMapCell cell = TileMapLayerEditorCells::from_pattern(selection_pattern, used_cells[i]);
		if (cell.source_id != TileSet::INVALID_SOURCE) {
			tile_set_selection.insert(cell);
		}
	}
	_update_source_display();
	tile_atlas_control->queue_redraw();
	alternative_tiles_control->queue_redraw();
	_update_transform_buttons();
}

TileMapLayerEditorTilesPlugin::ActiveAtlas TileMapLayerEditorTilesPlugin::_get_active_atlas() const {
	ActiveAtlas active;
	const EditedTiles edited = _get_edited_tiles();
	const int source_index = sources_list->get_current();
	if (!edited || source_index < 0 || source_index >= sources_list->get_item_count()) {
		return active;
	}

	const int source_id = sources_list->get_item_metadata(source_index);
	if (edited.tile_set->has_source(source_id)) {
		active.source_id = source_id;
		active.atlas = Object::cast_to<TileSetAtlasSource>(*edited.tile_set->get_source(source_id));
	}
	return active;
}

void TileMapLayerEditorTilesPlugin::_draw_atlas_selection(const ActiveAtlas &in_active) {
	const Color base_color = TileMapLayerEditorWidgets::selection_color();
	for (const TileMapCell &selected : tile_set_selection) {
		const int16_t untransformed_alternative_id = selected.alternative_tile & TileSetAtlasSource::UNTRANSFORM_MASK;
		if (selected.source_id != in_active.source_id || untransformed_alternative_id != 0) {
			continue;
		}
		// Later frames of an animated tile are drawn fainter.
		for (int frame = 0; frame < in_active.atlas->get_tile_animation_frames_count(selected.get_atlas_coords()); frame++) {
			Color color = base_color;
			if (frame > 0) {
				color.a *= 0.3;
			}
			TilesEditorUtils::draw_selection_rect(tile_atlas_control, in_active.atlas->get_tile_texture_region(selected.get_atlas_coords(), frame), color);
		}
	}
}

void TileMapLayerEditorTilesPlugin::_draw_atlas_drag_rect(const TileSetAtlasSource *in_atlas) {
	const Vector2i start_tile = tile_atlas_view->get_atlas_tile_coords_at_pos(tile_set_drag_start_mouse_pos, true);
	const Vector2i end_tile = tile_atlas_view->get_atlas_tile_coords_at_pos(tile_atlas_control->get_local_mouse_position(), true);

	RBSet<Vector2i> covered;
	for_each_atlas_tile(in_atlas, Rules::inclusive_rect(start_tile, end_tile), [&](const Vector2i &tile) {
		covered.insert(tile);
	});
	for (const Vector2i &tile : covered) {
		TilesEditorUtils::draw_selection_rect(tile_atlas_control, in_atlas->get_tile_texture_region(tile));
	}
}

void TileMapLayerEditorTilesPlugin::_tile_atlas_control_draw() {
	const ActiveAtlas active = _get_active_atlas();
	if (!active) {
		return;
	}

	_draw_atlas_selection(active);

	if (hovered_tile.get_atlas_coords() != TileSetSource::INVALID_ATLAS_COORDS && hovered_tile.alternative_tile == 0 && !tile_set_dragging_selection) {
		for (int frame = 0; frame < active.atlas->get_tile_animation_frames_count(hovered_tile.get_atlas_coords()); frame++) {
			const Color color = Color(1.0, 0.8, 0.0, frame == 0 ? 0.6 : 0.3);
			TilesEditorUtils::draw_selection_rect(tile_atlas_control, active.atlas->get_tile_texture_region(hovered_tile.get_atlas_coords(), frame), color);
		}
	}

	if (tile_set_dragging_selection) {
		_draw_atlas_drag_rect(active.atlas);
	}
}

void TileMapLayerEditorTilesPlugin::_tile_atlas_control_mouse_exited() {
	hovered_tile = TileMapCell();
	tile_atlas_control->queue_redraw();
}

void TileMapLayerEditorTilesPlugin::_toggle_tile_set_selection(const TileMapCell &in_cell, bool in_extend) {
	if (in_extend && tile_set_selection.has(in_cell)) {
		tile_set_selection.erase(in_cell);
	} else {
		tile_set_selection.insert(in_cell);
	}
}

void TileMapLayerEditorTilesPlugin::_press_atlas_tile(const ActiveAtlas &in_active, bool in_extend) {
	tile_set_dragging_selection = true;
	tile_set_drag_start_mouse_pos = tile_atlas_control->get_local_mouse_position();
	if (!in_extend) {
		tile_set_selection.clear();
	}
	if (hovered_tile.get_atlas_coords() != TileSetSource::INVALID_ATLAS_COORDS && hovered_tile.alternative_tile == 0) {
		_toggle_tile_set_selection(TileMapCell(in_active.source_id, hovered_tile.get_atlas_coords(), 0), in_extend);
	}
	_update_selection_pattern_from_tileset_tiles_selection();
}

void TileMapLayerEditorTilesPlugin::_release_atlas_drag(const ActiveAtlas &in_active, bool in_extend) {
	if (tile_set_dragging_selection) {
		if (!in_extend) {
			tile_set_selection.clear();
		}
		const Vector2i start_tile = tile_atlas_view->get_atlas_tile_coords_at_pos(tile_set_drag_start_mouse_pos, true);
		const Vector2i end_tile = tile_atlas_view->get_atlas_tile_coords_at_pos(tile_atlas_control->get_local_mouse_position(), true);
		if (start_tile != TileSetSource::INVALID_ATLAS_COORDS && end_tile != TileSetSource::INVALID_ATLAS_COORDS) {
			const Rect2i region = Rules::inclusive_rect(start_tile, end_tile);
			const int source_id = in_active.source_id;

			// The drag copies the state of the tile it starts on: it unselects tiles when that one is not selected.
			const Vector2i start_coords = in_active.atlas->get_tile_at_coords(start_tile);
			if (in_extend && start_coords != TileSetSource::INVALID_ATLAS_COORDS && !tile_set_selection.has(TileMapCell(source_id, start_coords, 0))) {
				for_each_atlas_tile(in_active.atlas, region, [&](const Vector2i &tile) {
					if (tile_set_selection.has(TileMapCell(source_id, tile, 0))) {
						tile_set_selection.erase(TileMapCell(source_id, tile, 0));
					}
				});
			} else {
				for_each_atlas_tile(in_active.atlas, region, [&](const Vector2i &tile) {
					tile_set_selection.insert(TileMapCell(source_id, tile, 0));
				});
			}
		}
		_update_selection_pattern_from_tileset_tiles_selection();
	}
	tile_set_dragging_selection = false;
}

void TileMapLayerEditorTilesPlugin::_tile_atlas_control_gui_input(const Ref<InputEvent> &in_event) {
	const ActiveAtlas active = _get_active_atlas();
	if (!active) {
		return;
	}

	hovered_tile = TileMapCell(active.source_id, TileSetSource::INVALID_ATLAS_COORDS, TileSetSource::INVALID_TILE_ALTERNATIVE);
	const Vector2i hovered_coords = tile_atlas_view->get_atlas_tile_coords_at_pos(tile_atlas_control->get_local_mouse_position());
	if (hovered_coords != TileSetSource::INVALID_ATLAS_COORDS) {
		const Vector2i tile = active.atlas->get_tile_at_coords(hovered_coords);
		if (tile != TileSetSource::INVALID_ATLAS_COORDS) {
			hovered_tile.set_atlas_coords(tile);
			hovered_tile.alternative_tile = 0;
		}
	}

	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		tile_atlas_control->queue_redraw();
		alternative_tiles_control->queue_redraw();
	}

	Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid() && button->get_button_index() == MouseButton::LEFT) {
		if (button->is_pressed()) {
			_press_atlas_tile(active, button->is_shift_pressed());
		} else {
			_release_atlas_drag(active, button->is_shift_pressed());
		}
		tile_atlas_control->queue_redraw();
	}
}

void TileMapLayerEditorTilesPlugin::_tile_alternatives_control_draw() {
	const ActiveAtlas active = _get_active_atlas();
	if (!active) {
		return;
	}

	for (const TileMapCell &selected : tile_set_selection) {
		const int16_t untransformed_alternative_id = selected.alternative_tile & TileSetAtlasSource::UNTRANSFORM_MASK;
		if (selected.source_id != active.source_id || selected.get_atlas_coords() == TileSetSource::INVALID_ATLAS_COORDS || untransformed_alternative_id <= 0) {
			continue;
		}
		const Rect2i rect = tile_atlas_view->get_alternative_tile_rect(selected.get_atlas_coords(), untransformed_alternative_id);
		if (rect != Rect2i()) {
			TilesEditorUtils::draw_selection_rect(alternative_tiles_control, rect);
		}
	}

	if (hovered_tile.get_atlas_coords() != TileSetSource::INVALID_ATLAS_COORDS && hovered_tile.alternative_tile > 0) {
		const Rect2i rect = tile_atlas_view->get_alternative_tile_rect(hovered_tile.get_atlas_coords(), hovered_tile.alternative_tile);
		if (rect != Rect2i()) {
			TilesEditorUtils::draw_selection_rect(alternative_tiles_control, rect, Color(1.0, 0.8, 0.0, 0.5));
		}
	}
}

void TileMapLayerEditorTilesPlugin::_tile_alternatives_control_mouse_exited() {
	hovered_tile = TileMapCell();
	alternative_tiles_control->queue_redraw();
}

void TileMapLayerEditorTilesPlugin::_tile_alternatives_control_gui_input(const Ref<InputEvent> &in_event) {
	const ActiveAtlas active = _get_active_atlas();
	if (!active) {
		return;
	}

	const Vector3i hovered = tile_atlas_view->get_alternative_tile_at_pos(alternative_tiles_control->get_local_mouse_position());
	const Vector2i coords = Vector2i(hovered.x, hovered.y);
	const int alternative = hovered.z;
	const bool over_tile = coords != TileSetSource::INVALID_ATLAS_COORDS && alternative != TileSetSource::INVALID_TILE_ALTERNATIVE;
	hovered_tile = TileMapCell(active.source_id, over_tile ? coords : TileSetSource::INVALID_ATLAS_COORDS, over_tile ? alternative : TileSetSource::INVALID_TILE_ALTERNATIVE);

	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		tile_atlas_control->queue_redraw();
		alternative_tiles_control->queue_redraw();
	}

	Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid() && button->get_button_index() == MouseButton::LEFT) {
		if (button->is_pressed()) {
			if (!button->is_shift_pressed()) {
				tile_set_selection.clear();
			}
			if (over_tile) {
				_toggle_tile_set_selection(TileMapCell(active.source_id, hovered_tile.get_atlas_coords(), hovered_tile.alternative_tile), button->is_shift_pressed());
			}
			_update_selection_pattern_from_tileset_tiles_selection();
		}
		tile_atlas_control->queue_redraw();
		alternative_tiles_control->queue_redraw();
	}
}
