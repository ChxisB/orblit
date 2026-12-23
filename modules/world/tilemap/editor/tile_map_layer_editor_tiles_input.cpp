/**************************************************************************/
/*  tile_map_layer_editor_tiles_input.cpp                                 */

#include "tile_map_layer_editor.h"
#include "tile_map_layer_editor_cells.h"
#include "tile_map_layer_editor_rules.h"

#include "core/input/input.h"
#include "core/os/keyboard.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/settings/editor_command_palette.h"
#include "editor/settings/editor_settings.h"

namespace {
namespace Cells = TileMapLayerEditorCells;
namespace Rules = TileMapLayerEditorRules;
} // namespace

bool TileMapLayerEditorTilesPlugin::forward_canvas_gui_input(const Ref<InputEvent> &in_event) {
	// Nothing is edited while the bottom panels are hidden.
	if (!(tiles_bottom_panel->is_visible_in_stage() || patterns_mc->is_visible_in_stage())) {
		return false;
	}

	if (CanvasItemEditor::get_singleton()->get_current_tool() != CanvasItemManipulator::TOOL_SELECT) {
		_stop_dragging();
		return false;
	}

	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return false;
	}

	if (_handle_edit_shortcut(edited.layer, in_event) || _press_viewport_shortcut_button(in_event)) {
		return true;
	}

	Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		return _on_canvas_mouse_motion(edited, motion);
	}
	Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid()) {
		return _on_canvas_mouse_button(edited, button);
	}
	return false;
}

bool TileMapLayerEditorTilesPlugin::_handle_edit_shortcut(TileMapLayer *in_layer, const Ref<InputEvent> &in_event) {
	const bool is_cut = ED_IS_SHORTCUT("tiles_editor/cut", in_event);
	if (is_cut || ED_IS_SHORTCUT("tiles_editor/copy", in_event)) {
		_copy_selection_to_clipboard(in_layer);
		if (is_cut) {
			_delete_selected_tiles(in_layer);
		}
		return true;
	}
	if (ED_IS_SHORTCUT("tiles_editor/paste", in_event)) {
		if (drag_type == DRAG_TYPE_NONE) {
			drag_type = DRAG_TYPE_CLIPBOARD_PASTE;
		}
		CanvasItemEditor::get_singleton()->update_viewport();
		return true;
	}
	if (ED_IS_SHORTCUT("tiles_editor/cancel", in_event) && drag_type == DRAG_TYPE_CLIPBOARD_PASTE) {
		drag_type = DRAG_TYPE_NONE;
		CanvasItemEditor::get_singleton()->update_viewport();
		return true;
	}
	if (ED_IS_SHORTCUT("tiles_editor/delete", in_event)) {
		_delete_selected_tiles(in_layer);
		return true;
	}
	return false;
}

void TileMapLayerEditorTilesPlugin::_copy_selection_to_clipboard(TileMapLayer *in_layer) {
	if (tile_map_selection.is_empty()) {
		return;
	}
	TypedArray<Vector2i> coords_array;
	for (const Vector2i &coords : tile_map_selection) {
		coords_array.push_back(coords);
	}
	tile_map_clipboard = in_layer->get_pattern(coords_array);
}

void TileMapLayerEditorTilesPlugin::_delete_selected_tiles(TileMapLayer *in_layer) {
	if (tile_map_selection.is_empty()) {
		return;
	}
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Delete tiles"));
	for (const Vector2i &coords : tile_map_selection) {
		Cells::add_do_cell(undo_redo, in_layer, coords, TileMapCell());
		Cells::add_undo_cell(undo_redo, in_layer, coords, in_layer->get_cell(coords));
	}
	undo_redo->add_undo_method(this, "_set_tile_map_selection", _get_tile_map_selection());
	tile_map_selection.clear();
	undo_redo->add_do_method(this, "_set_tile_map_selection", _get_tile_map_selection());
	undo_redo->commit_action();
}

bool TileMapLayerEditorTilesPlugin::_press_viewport_shortcut_button(const Ref<InputEvent> &in_event) {
	Ref<InputEventKey> key = in_event;
	if (key.is_null() || !key->is_pressed() || key->is_echo()) {
		return false;
	}
	for (BaseButton *button : viewport_shortcut_buttons) {
		if (button->is_disabled() || button->get_shortcut().is_null() || !button->get_shortcut()->matches_event(in_event)) {
			continue;
		}
		if (button->is_toggle_mode()) {
			button->set_pressed(button->get_button_group().is_valid() || !button->is_pressed());
		} else {
			// A button without toggle mode cannot be pressed, so the signal goes out directly.
			button->emit_signal(SCENE_NAME(pressed));
		}
		return true;
	}
	return false;
}

bool TileMapLayerEditorTilesPlugin::_on_canvas_mouse_motion(const EditedTiles &in_edited, const Ref<InputEventMouseMotion> &in_event) {
	has_mouse = true;
	const Vector2 mouse_pos = _to_layer_space(in_edited.layer, in_event->get_position());

	// A new cell gets a new random seed, so each cell shows a different random tile.
	if (in_edited.layer->local_to_map(drag_last_mouse_pos) != in_edited.layer->local_to_map(mouse_pos)) {
		pattern_rng.randomize();
		rng_base_state = pattern_rng.get_state();
	}

	if (drag_type == DRAG_TYPE_PAINT) {
		Cells::paint_new_cells(in_edited.layer, _draw_line(drag_start_mouse_pos, drag_last_mouse_pos, mouse_pos, drag_erasing), drag_modified, drag_erasing);
		_fix_invalid_tiles_in_tile_map_selection();
	} else if (drag_type == DRAG_TYPE_BUCKET) {
		_fill_bucket_along_line(in_edited, mouse_pos);
	}
	drag_last_mouse_pos = mouse_pos;
	CanvasItemEditor::get_singleton()->update_viewport();
	return true;
}

bool TileMapLayerEditorTilesPlugin::_on_canvas_mouse_button(const EditedTiles &in_edited, const Ref<InputEventMouseButton> &in_event) {
	has_mouse = true;
	const Vector2 mouse_pos = _to_layer_space(in_edited.layer, in_event->get_position());

	const MouseButton button = in_event->get_button_index();
	if (button != MouseButton::LEFT && button != MouseButton::RIGHT) {
		drag_last_mouse_pos = mouse_pos;
		return false;
	}

	if (in_event->is_pressed()) {
		_start_drag_from_press(in_edited, in_event, mouse_pos);
	} else if (drag_type == DRAG_TYPE_NONE) {
		drag_erasing = false;
		return false;
	} else {
		_stop_dragging();
		drag_erasing = false;
	}
	CanvasItemEditor::get_singleton()->update_viewport();
	return true;
}

void TileMapLayerEditorTilesPlugin::_start_drag_from_press(const EditedTiles &in_edited, const Ref<InputEventMouseButton> &in_event, const Vector2 &in_mouse_pos) {
	const bool right_click = in_event->get_button_index() == MouseButton::RIGHT;
	if (erase_button->is_pressed() || right_click) {
		drag_erasing = true;
	}

	if (drag_type == DRAG_TYPE_CLIPBOARD_PASTE) {
		// A right click drops the paste instead of starting a stroke.
		if (right_click) {
			drag_type = DRAG_TYPE_NONE;
		}
	} else if (tool_buttons_group->get_pressed_button() == select_tool_button) {
		_start_select_drag(in_edited, in_event, in_mouse_pos);
	} else {
		_start_stroke(in_edited, in_mouse_pos);
	}
}

void TileMapLayerEditorTilesPlugin::_start_select_drag(const EditedTiles &in_edited, const Ref<InputEventMouseButton> &in_event, const Vector2 &in_mouse_pos) {
	drag_start_mouse_pos = in_mouse_pos;
	const bool on_selection = tile_map_selection.has(in_edited.tile_set->local_to_map(drag_start_mouse_pos));
	if (!on_selection || in_event->is_shift_pressed() || in_event->is_command_or_control_pressed()) {
		drag_type = DRAG_TYPE_SELECT;
		return;
	}

	// Moving lifts the selected cells off the layer. They are put back or placed again on release.
	_update_selection_pattern_from_tilemap_selection();
	drag_type = DRAG_TYPE_MOVE;
	drag_modified.clear();
	for (const Vector2i &coords : tile_map_selection) {
		drag_modified.insert(coords, in_edited.layer->get_cell(coords));
		Cells::put(in_edited.layer, coords, TileMapCell());
	}
}

TileMapLayerEditorRules::Tool TileMapLayerEditorTilesPlugin::_pressed_tool() const {
	const BaseButton *pressed = tool_buttons_group->get_pressed_button();
	if (pressed == paint_tool_button) {
		return Rules::Tool::PAINT;
	}
	if (pressed == line_tool_button) {
		return Rules::Tool::LINE;
	}
	if (pressed == rect_tool_button) {
		return Rules::Tool::RECT;
	}
	return pressed == bucket_tool_button ? Rules::Tool::BUCKET : Rules::Tool::OTHER;
}

void TileMapLayerEditorTilesPlugin::_begin_drag(DragType in_type, const Vector2 &in_mouse_pos) {
	drag_type = in_type;
	drag_start_mouse_pos = in_mouse_pos;
	drag_modified.clear();
}

void TileMapLayerEditorTilesPlugin::_start_stroke(const EditedTiles &in_edited, const Vector2 &in_mouse_pos) {
	Input *input = Input::get_singleton();
	switch (Rules::stroke_for_press(_pressed_tool(), picker_button->is_pressed(), input->is_key_pressed(Key::CMD_OR_CTRL), input->is_key_pressed(Key::SHIFT))) {
		case Rules::Stroke::PICK:
			drag_type = DRAG_TYPE_PICK;
			drag_start_mouse_pos = in_mouse_pos;
			break;
		case Rules::Stroke::PAINT:
			_begin_drag(DRAG_TYPE_PAINT, in_mouse_pos);
			Cells::paint_and_remember(in_edited.layer, _draw_line(drag_start_mouse_pos, in_mouse_pos, in_mouse_pos, drag_erasing), drag_modified, drag_erasing);
			_fix_invalid_tiles_in_tile_map_selection();
			break;
		case Rules::Stroke::LINE:
			_begin_drag(DRAG_TYPE_LINE, in_mouse_pos);
			break;
		case Rules::Stroke::RECT:
			_begin_drag(DRAG_TYPE_RECT, in_mouse_pos);
			break;
		case Rules::Stroke::BUCKET:
			_begin_drag(DRAG_TYPE_BUCKET, in_mouse_pos);
			_fill_bucket_along_line(in_edited, in_mouse_pos);
			break;
		case Rules::Stroke::NONE:
			break;
	}
}

void TileMapLayerEditorTilesPlugin::_fill_bucket_along_line(const EditedTiles &in_edited, const Vector2 &in_mouse_pos) {
	const Vector<Vector2i> line = TileMapLayerEditor::get_line(in_edited.layer, in_edited.tile_set->local_to_map(drag_last_mouse_pos), in_edited.tile_set->local_to_map(in_mouse_pos));
	for (const Vector2i &start : line) {
		if (!drag_modified.has(start)) {
			Cells::paint_new_cells(in_edited.layer, _draw_bucket_fill(start, bucket_contiguous_checkbox->is_pressed(), drag_erasing), drag_modified, drag_erasing);
		}
	}
	_fix_invalid_tiles_in_tile_map_selection();
}
