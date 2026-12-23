/**************************************************************************/
/*  tile_map_layer_editor_tiles_draw.cpp                                  */

#include "tile_map_layer_editor.h"
#include "tile_map_layer_editor_cells.h"
#include "tile_map_layer_editor_rules.h"
#include "tile_map_layer_editor_widgets.h"

#include "core/input/input.h"
#include "core/os/keyboard.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/settings/editor_settings.h"

namespace {
namespace Rules = TileMapLayerEditorRules;
using TileMapLayerEditorWidgets::draw_preview_grid;
using TileMapLayerEditorWidgets::tile_transform;
} // namespace

void TileMapLayerEditorTilesPlugin::forward_canvas_draw_over_viewport(Control *in_overlay) {
	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return;
	}

	const Transform2D xform = CanvasItemEditor::get_singleton()->get_canvas_transform() * edited.layer->get_global_transform_with_canvas();
	const Vector2 mouse_pos = edited.layer->get_local_mouse_position();
	const bool panels_visible = tiles_bottom_panel->is_visible_in_stage() || patterns_mc->is_visible_in_stage();

	if (panels_visible && tool_buttons_group->get_pressed_button() == select_tool_button) {
		_draw_selection_outline(in_overlay, edited.tile_set, xform);
	}

	// The preview only shows while the tile map editor is open and the viewport is hovered.
	if (!(panels_visible && CanvasItemEditor::get_singleton()->get_current_tool() == CanvasItemManipulator::TOOL_SELECT && has_mouse)) {
		return;
	}

	HashMap<Vector2i, TileMapCell> preview;
	Rect2i grid_rect;
	bool drawing_rect = false;

	if (drag_type == DRAG_TYPE_PICK) {
		_draw_pick_area(in_overlay, edited, xform, mouse_pos);
	} else if (drag_type == DRAG_TYPE_SELECT) {
		_draw_select_area(in_overlay, edited, xform, mouse_pos);
	} else if (drag_type == DRAG_TYPE_MOVE) {
		const bool over_patterns = patterns_item_list->is_visible_in_stage() && patterns_item_list->has_point(patterns_item_list->get_local_mouse_position());
		if (!over_patterns) {
			preview = _preview_selection_move(edited.tile_set, mouse_pos);
		}
	} else if (drag_type == DRAG_TYPE_CLIPBOARD_PASTE) {
		preview = _preview_paste(edited.tile_set, mouse_pos);
	} else if (!picker_button->is_pressed() && !(drag_type == DRAG_TYPE_NONE && Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL) && !Input::get_singleton()->is_key_pressed(Key::SHIFT))) {
		StrokePreview stroke = _preview_stroke(edited.tile_set, mouse_pos);
		drawing_rect = stroke.is_rect && !stroke.cells.is_empty();
		if (stroke.expand_grid && !stroke.cells.is_empty()) {
			grid_rect = Rules::bounds_of_keys(stroke.cells);
		}
		preview = stroke.cells;
	}

	if (!preview.is_empty()) {
		if (GET_EDITOR_SETTING("editors/tiles_editor/display_grid")) {
			draw_preview_grid(in_overlay, edited.tile_set, xform, grid_rect);
		}
		for (const KeyValue<Vector2i, TileMapCell> &cell : preview) {
			_draw_preview_tile(in_overlay, edited, xform, cell);
		}
	}

	draw_tile_coords_over_viewport(in_overlay, edited.layer, edited.tile_set, drawing_rect, drag_start_mouse_pos);
}

void TileMapLayerEditorTilesPlugin::_draw_selection_outline(Control *in_overlay, const Ref<TileSet> &in_tile_set, const Transform2D &in_xform) {
	// While selecting or moving, the selection is hidden unless control or shift edits it.
	const bool editing_selection = Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL) || Input::get_singleton()->is_key_pressed(Key::SHIFT);
	if (drag_type == DRAG_TYPE_MOVE || (drag_type == DRAG_TYPE_SELECT && !editing_selection)) {
		return;
	}
	in_tile_set->draw_cells_outline(in_overlay, tile_map_selection, TileMapLayerEditorWidgets::selection_color(), in_xform);
}

void TileMapLayerEditorTilesPlugin::_draw_pick_area(Control *in_overlay, const EditedTiles &in_edited, const Transform2D &in_xform, const Vector2 &in_mouse_pos) {
	const Rect2i span = Rules::inclusive_rect(in_edited.tile_set->local_to_map(drag_start_mouse_pos), in_edited.tile_set->local_to_map(in_mouse_pos));
	Rules::for_each_cell(span, [&](const Vector2i &coords) {
		if (in_edited.layer->get_cell(coords).source_id != TileSet::INVALID_SOURCE) {
			in_edited.tile_set->draw_tile_shape(in_overlay, in_xform * tile_transform(in_edited.tile_set, coords), Color(1.0, 1.0, 1.0), false);
		}
	});
}

void TileMapLayerEditorTilesPlugin::_draw_select_area(Control *in_overlay, const EditedTiles &in_edited, const Transform2D &in_xform, const Vector2 &in_mouse_pos) {
	const Rect2i span = Rules::inclusive_rect(in_edited.tile_set->local_to_map(drag_start_mouse_pos), in_edited.tile_set->local_to_map(in_mouse_pos));
	RBSet<Vector2i> filled;
	Rules::for_each_cell(span, [&](const Vector2i &coords) {
		if (in_edited.layer->get_cell(coords).source_id != TileSet::INVALID_SOURCE) {
			filled.insert(coords);
		}
		in_edited.tile_set->draw_tile_shape(in_overlay, in_xform * tile_transform(in_edited.tile_set, coords), Color(1.0, 1.0, 1.0, 0.2), true);
	});
	in_edited.tile_set->draw_cells_outline(in_overlay, filled, Color(1.0, 1.0, 1.0), in_xform);
}

HashMap<Vector2i, TileMapCell> TileMapLayerEditorTilesPlugin::_preview_selection_move(const Ref<TileSet> &in_tile_set, const Vector2 &in_mouse_pos) {
	const Vector2i top_left = Rules::min_corner(tile_map_selection);
	Vector2i offset = drag_start_mouse_pos - in_tile_set->map_to_local(top_left);
	offset = in_tile_set->local_to_map(in_mouse_pos - offset) - in_tile_set->local_to_map(drag_start_mouse_pos - offset);

	HashMap<Vector2i, TileMapCell> preview;
	TypedArray<Vector2i> used_cells = selection_pattern->get_used_cells();
	for (int i = 0; i < used_cells.size(); i++) {
		const Vector2i coords = in_tile_set->map_pattern(offset + top_left, used_cells[i], selection_pattern);
		preview[coords] = TileMapLayerEditorCells::from_pattern(selection_pattern, used_cells[i]);
	}
	return preview;
}

HashMap<Vector2i, TileMapCell> TileMapLayerEditorTilesPlugin::_preview_paste(const Ref<TileSet> &in_tile_set, const Vector2 &in_mouse_pos) {
	const Vector2 mouse_offset = (Vector2(tile_map_clipboard->get_size()) / 2.0 - Vector2(0.5, 0.5)) * in_tile_set->get_tile_size();
	HashMap<Vector2i, TileMapCell> preview;
	TypedArray<Vector2i> used_cells = tile_map_clipboard->get_used_cells();
	for (int i = 0; i < used_cells.size(); i++) {
		const Vector2i coords = in_tile_set->map_pattern(in_tile_set->local_to_map(in_mouse_pos - mouse_offset), used_cells[i], tile_map_clipboard);
		preview[coords] = TileMapLayerEditorCells::from_pattern(tile_map_clipboard, used_cells[i]);
	}
	return preview;
}

TileMapLayerEditorTilesPlugin::StrokePreview TileMapLayerEditorTilesPlugin::_preview_stroke(const Ref<TileSet> &in_tile_set, const Vector2 &in_mouse_pos) {
	StrokePreview stroke;
	const Rules::Tool tool = _pressed_tool();
	const bool erasing = erase_button->is_pressed();

	if (tool == Rules::Tool::PAINT && drag_type == DRAG_TYPE_NONE) {
		stroke.cells = _draw_line(in_mouse_pos, in_mouse_pos, in_mouse_pos, erasing);
		stroke.expand_grid = true;
	} else if (tool == Rules::Tool::LINE || drag_type == DRAG_TYPE_LINE) {
		if (drag_type == DRAG_TYPE_NONE) {
			stroke.cells = _draw_line(in_mouse_pos, in_mouse_pos, in_mouse_pos, erasing);
			stroke.expand_grid = true;
		} else if (drag_type == DRAG_TYPE_LINE) {
			stroke.cells = _draw_line(drag_start_mouse_pos, drag_start_mouse_pos, in_mouse_pos, drag_erasing);
			stroke.expand_grid = true;
		}
	} else if (drag_type == DRAG_TYPE_RECT) {
		stroke.cells = _draw_rect(in_tile_set->local_to_map(drag_start_mouse_pos), in_tile_set->local_to_map(in_mouse_pos), drag_erasing);
		stroke.is_rect = true;
		stroke.expand_grid = true;
	} else if (tool == Rules::Tool::BUCKET && drag_type == DRAG_TYPE_NONE) {
		stroke.cells = _draw_bucket_fill(in_tile_set->local_to_map(in_mouse_pos), bucket_contiguous_checkbox->is_pressed(), erasing);
	}
	return stroke;
}

void TileMapLayerEditorTilesPlugin::_draw_preview_tile(Control *in_overlay, const EditedTiles &in_edited, const Transform2D &in_xform, const KeyValue<Vector2i, TileMapCell> &in_cell) {
	const Ref<TileSet> &tile_set = in_edited.tile_set;
	const Transform2D shape_xform = in_xform * tile_transform(tile_set, in_cell.key);
	if (!tile_set->has_source(in_cell.value.source_id)) {
		tile_set->draw_tile_shape(in_overlay, shape_xform, Color(0.0, 0.0, 0.0, 0.5), true);
		return;
	}

	TileSetAtlasSource *atlas_source = Object::cast_to<TileSetAtlasSource>(*tile_set->get_source(in_cell.value.source_id));
	if (!atlas_source) {
		tile_set->draw_tile_shape(in_overlay, shape_xform, Color(1.0, 1.0, 1.0, 0.5), true);
		return;
	}

	const Vector2i atlas_coords = in_cell.value.get_atlas_coords();
	TileData *tile_data = atlas_source->get_tile_data(atlas_coords, in_cell.value.alternative_tile);
	if (!tile_data) {
		return;
	}

	const Rect2i source_rect = atlas_source->get_tile_texture_region(atlas_coords);
	Rect2 dest_rect;
	bool transpose;
	TileMapLayer::compute_transformed_tile_dest_rect(dest_rect, transpose, tile_set->map_to_local(in_cell.key), source_rect.size, tile_data, in_cell.value.alternative_tile);

	const Color modulate = tile_data->get_modulate() * in_edited.layer->get_modulate_in_tree() * in_edited.layer->get_self_modulate();
	in_overlay->draw_set_transform_matrix(in_xform);
	in_overlay->draw_texture_rect_region(atlas_source->get_texture(), dest_rect, source_rect, modulate * Color(1.0, 1.0, 1.0, 0.5), transpose, tile_set->is_uv_clipping());
	in_overlay->draw_set_transform_matrix(Transform2D());
}
