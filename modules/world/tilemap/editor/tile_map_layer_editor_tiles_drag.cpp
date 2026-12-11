/**************************************************************************/
/*  tile_map_layer_editor_tiles_drag.cpp                                  */

#include "tile_map_layer_editor.h"
#include "tile_map_layer_editor_cells.h"
#include "tile_map_layer_editor_rules.h"
#include "tiles_editor_plugin.h"

#include "core/input/input.h"
#include "core/os/keyboard.h"
#include "editor/editor_node.h"
#include "editor/scene/canvas_item_editor_plugin.h"

namespace {
namespace Cells = TileMapLayerEditorCells;
namespace Rules = TileMapLayerEditorRules;

// The transform rules take the editor's transform buttons by value.
using Transform = TileMapLayerEditorTilesPlugin;
static_assert(int(Rules::PatternTransform::ROTATE_LEFT) == Transform::TRANSFORM_ROTATE_LEFT);
static_assert(int(Rules::PatternTransform::ROTATE_RIGHT) == Transform::TRANSFORM_ROTATE_RIGHT);
static_assert(int(Rules::PatternTransform::FLIP_H) == Transform::TRANSFORM_FLIP_H);
static_assert(int(Rules::PatternTransform::FLIP_V) == Transform::TRANSFORM_FLIP_V);
} // namespace

void TileMapLayerEditorTilesPlugin::_stop_dragging() {
	if (drag_type == DRAG_TYPE_NONE) {
		return;
	}

	TileMapLayer *edited_layer = _get_edited_layer();
	if (!edited_layer) {
		return;
	}

	Ref<TileSet> tile_set = edited_layer->get_tile_set();
	if (tile_set.is_null()) {
		return;
	}

	CanvasItemEditor *canvas_editor = CanvasItemEditor::get_singleton();
	const Transform2D to_layer = (canvas_editor->get_canvas_transform() * edited_layer->get_global_transform_with_canvas()).affine_inverse();
	const Vector2 mouse_pos = to_layer.xform(canvas_editor->get_viewport_control()->get_local_mouse_position());

	switch (drag_type) {
		case DRAG_TYPE_SELECT:
			_commit_select_drag(edited_layer, tile_set, mouse_pos);
			break;
		case DRAG_TYPE_MOVE:
			_commit_move_drag(edited_layer, tile_set, mouse_pos);
			break;
		case DRAG_TYPE_PICK:
			_commit_pick_drag(edited_layer, tile_set, mouse_pos);
			break;
		case DRAG_TYPE_PAINT:
		case DRAG_TYPE_BUCKET:
			Cells::record_modified(TTR("Paint tiles"), edited_layer, drag_modified);
			break;
		case DRAG_TYPE_LINE:
			Cells::record_drawn(TTR("Paint tiles"), edited_layer, _draw_line(drag_start_mouse_pos, drag_start_mouse_pos, mouse_pos, drag_erasing), drag_erasing);
			break;
		case DRAG_TYPE_RECT:
			Cells::record_drawn(TTR("Paint tiles"), edited_layer, _draw_rect(tile_set->local_to_map(drag_start_mouse_pos), tile_set->local_to_map(mouse_pos), drag_erasing), drag_erasing);
			break;
		case DRAG_TYPE_CLIPBOARD_PASTE:
			_commit_paste_drag(edited_layer, tile_set, mouse_pos);
			break;
		default:
			break;
	}
	drag_type = DRAG_TYPE_NONE;
}

void TileMapLayerEditorTilesPlugin::_commit_select_drag(TileMapLayer *in_layer, const Ref<TileSet> &in_tile_set, const Vector2 &in_mouse_pos) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action_for_history(TTR("Change selection"), EditorNode::get_editor_data().get_current_edited_scene_history_id(), UndoRedo::MERGE_DISABLE, false, false);
	undo_redo->add_undo_method(this, "_set_tile_map_selection", _get_tile_map_selection());

	// Control removes the dragged cells from the selection. Shift adds to it. Neither starts a new one.
	const bool removing = Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL);
	if (!Input::get_singleton()->is_key_pressed(Key::SHIFT) && !removing) {
		tile_map_selection.clear();
	}

	const Rect2i span = Rules::inclusive_rect(in_tile_set->local_to_map(drag_start_mouse_pos), in_tile_set->local_to_map(in_mouse_pos));
	Rules::for_each_cell(span, [&](const Vector2i &coords) {
		if (!removing && in_layer->get_cell(coords).source_id != TileSet::INVALID_SOURCE) {
			tile_map_selection.insert(coords);
		} else if (removing && tile_map_selection.has(coords)) {
			tile_map_selection.erase(coords);
		}
	});
	undo_redo->add_do_method(this, "_set_tile_map_selection", _get_tile_map_selection());
	undo_redo->commit_action(false);

	_update_selection_pattern_from_tilemap_selection();
	_update_tileset_selection_from_selection_pattern();
}

void TileMapLayerEditorTilesPlugin::_commit_move_drag(TileMapLayer *in_layer, const Ref<TileSet> &in_tile_set, const Vector2 &in_mouse_pos) {
	const bool over_patterns = patterns_item_list->is_visible_in_stage() && patterns_item_list->has_point(patterns_item_list->get_local_mouse_position());
	if (over_patterns) {
		_drop_selection_on_patterns(in_layer, in_tile_set);
	} else {
		_commit_selection_move(in_layer, in_tile_set, in_mouse_pos);
	}
}

void TileMapLayerEditorTilesPlugin::_drop_selection_on_patterns(TileMapLayer *in_layer, const Ref<TileSet> &in_tile_set) {
	// The preview of the move changed the layer, so it goes back first.
	for (const KeyValue<Vector2i, TileMapCell> &modified : drag_modified) {
		Cells::put(in_layer, modified.key, modified.value);
	}

	if (EditorNode::get_singleton()->is_resource_read_only(in_tile_set)) {
		return;
	}
	select_last_pattern = true;
	const int new_pattern_index = in_tile_set->get_patterns_count();
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Add TileSet pattern"));
	undo_redo->add_do_method(*in_tile_set, "add_pattern", selection_pattern, new_pattern_index);
	undo_redo->add_undo_method(*in_tile_set, "remove_pattern", new_pattern_index);
	undo_redo->commit_action();
}

void TileMapLayerEditorTilesPlugin::_commit_selection_move(TileMapLayer *in_layer, const Ref<TileSet> &in_tile_set, const Vector2 &in_mouse_pos) {
	const Vector2i top_left = Rules::min_corner(tile_map_selection);

	// The grab point inside the first cell decides where the selection lands.
	Vector2i offset = drag_start_mouse_pos - in_tile_set->map_to_local(top_left);
	offset = in_tile_set->local_to_map(in_mouse_pos - offset) - in_tile_set->local_to_map(drag_start_mouse_pos - offset);

	TypedArray<Vector2i> used_cells = selection_pattern->get_used_cells();
	Vector<Vector2i> source_coords;
	Vector<Vector2i> target_coords;
	for (int i = 0; i < used_cells.size(); i++) {
		source_coords.push_back(in_tile_set->map_pattern(top_left, used_cells[i], selection_pattern));
		target_coords.push_back(in_tile_set->map_pattern(top_left + offset, used_cells[i], selection_pattern));
	}

	// Cells that were cleared by the preview come back from the saved copy.
	HashMap<Vector2i, TileMapCell> cells_undo;
	for (const Vector2i &coords : target_coords) {
		cells_undo[coords] = in_layer->get_cell(coords);
	}
	for (const Vector2i &coords : source_coords) {
		cells_undo[coords] = drag_modified[coords];
	}

	HashMap<Vector2i, TileMapCell> cells_do;
	for (const Vector2i &coords : source_coords) {
		cells_do[coords] = TileMapCell();
	}
	for (int i = 0; i < used_cells.size(); i++) {
		cells_do[target_coords[i]] = Cells::from_pattern(selection_pattern, used_cells[i]);
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Move tiles"));
	for (const KeyValue<Vector2i, TileMapCell> &cell : cells_do) {
		Cells::add_do_cell(undo_redo, in_layer, cell.key, cell.value);
	}
	for (const KeyValue<Vector2i, TileMapCell> &cell : cells_undo) {
		Cells::add_undo_cell(undo_redo, in_layer, cell.key, cell.value);
	}

	undo_redo->add_undo_method(this, "_set_tile_map_selection", _get_tile_map_selection());
	tile_map_selection.clear();
	for (const Vector2i &coords : target_coords) {
		tile_map_selection.insert(coords);
	}
	undo_redo->add_do_method(this, "_set_tile_map_selection", _get_tile_map_selection());
	undo_redo->commit_action();
}

void TileMapLayerEditorTilesPlugin::_commit_pick_drag(TileMapLayer *in_layer, const Ref<TileSet> &in_tile_set, const Vector2 &in_mouse_pos) {
	const Rect2i span = Rules::inclusive_rect(in_tile_set->local_to_map(drag_start_mouse_pos), in_tile_set->local_to_map(in_mouse_pos));

	int picked_source = -1;
	TypedArray<Vector2i> picked_coords;
	Rules::for_each_cell(span, [&](const Vector2i &coords) {
		const int source = in_layer->get_cell(coords).source_id;
		if (source != TileSet::INVALID_SOURCE) {
			picked_coords.push_back(coords);
			picked_source = Rules::combine_picked_source(picked_source, source);
		}
	});

	if (picked_source >= 0) {
		_select_source_in_list(picked_source);
	}

	Ref<TileMapPattern> new_selection_pattern = in_layer->get_pattern(picked_coords);
	if (!new_selection_pattern->is_empty()) {
		selection_pattern = new_selection_pattern;
		_update_tileset_selection_from_selection_pattern();
	}
	picker_button->set_pressed(false);
}

void TileMapLayerEditorTilesPlugin::_select_source_in_list(int in_source_id) {
	for (int i = 0; i < sources_list->get_item_count(); i++) {
		if (int(sources_list->get_item_metadata(i)) == in_source_id) {
			sources_list->set_current(i);
			TilesEditorUtils::get_singleton()->set_sources_lists_current(i);
			break;
		}
	}
	sources_list->ensure_current_is_visible();
}

void TileMapLayerEditorTilesPlugin::_commit_paste_drag(TileMapLayer *in_layer, const Ref<TileSet> &in_tile_set, const Vector2 &in_mouse_pos) {
	const Vector2 mouse_offset = (Vector2(tile_map_clipboard->get_size()) / 2.0 - Vector2(0.5, 0.5)) * in_tile_set->get_tile_size();
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Paste tiles"));
	TypedArray<Vector2i> used_cells = tile_map_clipboard->get_used_cells();
	for (int i = 0; i < used_cells.size(); i++) {
		const Vector2i coords = in_tile_set->map_pattern(in_tile_set->local_to_map(in_mouse_pos - mouse_offset), used_cells[i], tile_map_clipboard);
		Cells::add_do_cell(undo_redo, in_layer, coords, Cells::from_pattern(tile_map_clipboard, used_cells[i]));
		Cells::add_undo_cell(undo_redo, in_layer, coords, in_layer->get_cell(coords));
	}
	undo_redo->commit_action();
}

void TileMapLayerEditorTilesPlugin::_apply_transform(TileTransformType in_type_arg) {
	if (selection_pattern.is_null() || selection_pattern->is_empty()) {
		return;
	}

	Ref<TileMapPattern> transformed_pattern;
	transformed_pattern.instantiate();

	const Vector2i size = selection_pattern->get_size();
	for (int y = 0; y < size.y; y++) {
		for (int x = 0; x < size.x; x++) {
			const Vector2i src_coords = Vector2i(x, y);
			if (!selection_pattern->has_cell(src_coords)) {
				continue;
			}
			const Vector2i dst_coords = Rules::transformed_cell(Rules::PatternTransform(in_type_arg), src_coords, size);
			transformed_pattern->set_cell(dst_coords,
					selection_pattern->get_cell_source_id(src_coords), selection_pattern->get_cell_atlas_coords(src_coords),
					_get_transformed_alternative(selection_pattern->get_cell_alternative_tile(src_coords), in_type_arg));
		}
	}
	selection_pattern = transformed_pattern;
	CanvasItemEditor::get_singleton()->update_viewport();
}

int TileMapLayerEditorTilesPlugin::_get_transformed_alternative(int in_alternative_id, TileTransformType in_transform) {
	return Rules::transformed_alternative(in_alternative_id, Rules::PatternTransform(in_transform));
}
