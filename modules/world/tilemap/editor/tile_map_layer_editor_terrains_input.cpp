/**************************************************************************/
/*  tile_map_layer_editor_terrains_input.cpp                              */

#include "tile_map_layer_editor.h"
#include "tile_map_layer_editor_cells.h"
#include "tile_map_layer_editor_rules.h"

#include "core/input/input.h"
#include "core/os/keyboard.h"
#include "editor/scene/canvas_item_editor_plugin.h"

namespace {
namespace Cells = TileMapLayerEditorCells;
namespace Rules = TileMapLayerEditorRules;
} // namespace

bool TileMapLayerEditorTerrainsPlugin::forward_canvas_gui_input(const Ref<InputEvent> &in_event) {
	// Nothing is edited while the bottom panel is hidden.
	if (!main_box_container->is_visible_in_stage()) {
		return false;
	}
	if (CanvasItemEditor::get_singleton()->get_current_tool() != CanvasItemManipulator::TOOL_SELECT) {
		return false;
	}

	const EditedTiles edited = _get_edited_tiles();
	if (!edited) {
		return false;
	}

	_update_selection();
	if (_press_viewport_shortcut_button(in_event)) {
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

bool TileMapLayerEditorTerrainsPlugin::_press_viewport_shortcut_button(const Ref<InputEvent> &in_event) {
	Ref<InputEventKey> key = in_event;
	if (key.is_null() || !key->is_pressed() || key->is_echo()) {
		return false;
	}
	for (BaseButton *button : viewport_shortcut_buttons) {
		if (button->get_shortcut().is_valid() && button->get_shortcut()->matches_event(in_event)) {
			button->set_pressed(button->get_button_group().is_valid() || !button->is_pressed());
			return true;
		}
	}
	return false;
}

bool TileMapLayerEditorTerrainsPlugin::_on_canvas_mouse_motion(const EditedTiles &in_edited, const Ref<InputEventMouseMotion> &in_event) {
	has_mouse = true;
	const Vector2 mouse_pos = _to_layer_space(in_edited.layer, in_event->get_position());

	if (drag_type == DRAG_TYPE_PAINT && selected_terrain_set >= 0) {
		Cells::paint_all_and_remember(in_edited.layer, _draw_line(in_edited.tile_set->local_to_map(drag_last_mouse_pos), in_edited.tile_set->local_to_map(mouse_pos), drag_erasing), drag_modified);
	}
	drag_last_mouse_pos = mouse_pos;
	CanvasItemEditor::get_singleton()->update_viewport();
	return true;
}

bool TileMapLayerEditorTerrainsPlugin::_on_canvas_mouse_button(const EditedTiles &in_edited, const Ref<InputEventMouseButton> &in_event) {
	has_mouse = true;
	const Vector2 mouse_pos = _to_layer_space(in_edited.layer, in_event->get_position());

	const MouseButton button = in_event->get_button_index();
	if (button != MouseButton::LEFT && button != MouseButton::RIGHT) {
		drag_last_mouse_pos = mouse_pos;
		return false;
	}

	if (in_event->is_pressed()) {
		// An unusable selection swallows the click without a redraw.
		if (!_start_drag_from_press(in_edited, in_event, mouse_pos)) {
			return true;
		}
	} else {
		_stop_dragging();
		drag_erasing = false;
	}
	CanvasItemEditor::get_singleton()->update_viewport();
	return true;
}

bool TileMapLayerEditorTerrainsPlugin::_has_paintable_selection() const {
	if (selected_terrain_set < 0 || selected_terrain < 0) {
		return false;
	}
	return selected_type != SELECTED_TYPE_PATTERN || selected_terrains_pattern.is_valid();
}

TileMapLayerEditorRules::Tool TileMapLayerEditorTerrainsPlugin::_pressed_tool() const {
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

void TileMapLayerEditorTerrainsPlugin::_begin_drag(DragType in_type, const Vector2 &in_mouse_pos) {
	drag_type = in_type;
	drag_start_mouse_pos = in_mouse_pos;
	drag_modified.clear();
}

bool TileMapLayerEditorTerrainsPlugin::_start_drag_from_press(const EditedTiles &in_edited, const Ref<InputEventMouseButton> &in_event, const Vector2 &in_mouse_pos) {
	if (erase_button->is_pressed() || in_event->get_button_index() == MouseButton::RIGHT) {
		drag_erasing = true;
	}
	if (picker_button->is_pressed()) {
		drag_type = DRAG_TYPE_PICK;
		return true;
	}

	Input *input = Input::get_singleton();
	const Rules::Stroke stroke = Rules::drawing_stroke_for_tool(_pressed_tool(), input->is_key_pressed(Key::CMD_OR_CTRL), input->is_key_pressed(Key::SHIFT));
	if (stroke == Rules::Stroke::NONE) {
		return true;
	}
	if (!_has_paintable_selection()) {
		return false;
	}

	switch (stroke) {
		case Rules::Stroke::PAINT: {
			_begin_drag(DRAG_TYPE_PAINT, in_mouse_pos);
			const Vector2i cell = in_edited.tile_set->local_to_map(in_mouse_pos);
			Cells::paint_all_and_remember(in_edited.layer, _draw_line(cell, cell, drag_erasing), drag_modified);
		} break;
		case Rules::Stroke::LINE:
			_begin_drag(DRAG_TYPE_LINE, in_mouse_pos);
			break;
		case Rules::Stroke::RECT:
			_begin_drag(DRAG_TYPE_RECT, in_mouse_pos);
			break;
		default: // BUCKET
			_begin_drag(DRAG_TYPE_BUCKET, in_mouse_pos);
			for (const Vector2i &start : TileMapLayerEditor::get_line(in_edited.layer, in_edited.tile_set->local_to_map(drag_last_mouse_pos), in_edited.tile_set->local_to_map(in_mouse_pos))) {
				if (!drag_modified.has(start)) {
					Cells::paint_and_remember(in_edited.layer, _draw_bucket_fill(start, bucket_contiguous_checkbox->is_pressed(), drag_erasing), drag_modified, drag_erasing);
				}
			}
			break;
	}
	return true;
}
