/**************************************************************************/
/*  tile_set_atlas_source_editor_input.cpp                                */

#include "tile_set_atlas_source_editor.h"

#include "core/input/input.h"
#include "core/math/geometry_planar.h"
#include "editor/themes/editor_scale.h"

namespace {

Control::CursorShape resize_cursor_for_handle(int in_handle) {
	switch (TileAtlasRules::cursor_for_handle(in_handle)) {
		case TileAtlasRules::HandleCursor::DIAGONAL_FORWARD:
			return Control::CURSOR_FDIAGSIZE;
		case TileAtlasRules::HandleCursor::DIAGONAL_BACK:
			return Control::CURSOR_BDIAGSIZE;
		case TileAtlasRules::HandleCursor::VERTICAL:
			return Control::CURSOR_VSIZE;
		case TileAtlasRules::HandleCursor::HORIZONTAL:
			return Control::CURSOR_HSIZE;
	}
	return Control::CURSOR_ARROW;
}

} // namespace

bool TileSetAtlasSourceEditor::_tile_fits_at(const Vector2i &in_coords, const Vector2i &in_size, const Vector2i &in_tile) const {
	return edited_source->has_room_for_tile(in_coords, in_size, edited_source->get_tile_animation_columns(in_tile), edited_source->get_tile_animation_separation(in_tile), edited_source->get_tile_animation_frames_count(in_tile), in_tile);
}

TileAtlasRules::HandleLayout TileSetAtlasSourceEditor::_handle_layout(const Vector2i &in_tile) const {
	const Vector2i size_in_atlas = edited_source->get_tile_size_in_atlas(in_tile);
	bool slot_can_grow[4];
	for (int slot = 0; slot < 4; slot++) {
		const bool has_room = _tile_fits_at(in_tile + TileAtlasRules::growth_direction(slot), size_in_atlas, in_tile);
		slot_can_grow[slot] = TileAtlasRules::can_grow_toward(slot, has_room, size_in_atlas);
	}
	return TileAtlasRules::HandleLayout::around(edited_source->get_tile_texture_region(in_tile), handle_icon->get_size() / atlas_view->get_zoom(), slot_can_grow);
}

Vector2i TileSetAtlasSourceEditor::_get_drag_offset_tile_coords(const Vector2i &in_offset_arg) const {
	const Vector2i half_tile = edited_set->get_tile_size() / 2;
	const Vector2i reached = atlas_view->get_atlas_tile_coords_at_pos(atlas_overlay.scaled->get_local_mouse_position() + half_tile * in_offset_arg);
	return reached.maxi(-1).min(edited_source->get_atlas_grid_size());
}

Rect2i TileSetAtlasSourceEditor::_dragged_cells() const {
	const Vector2i from = atlas_view->get_atlas_tile_coords_at_pos(drag.press_pos, true);
	const Vector2i to = atlas_view->get_atlas_tile_coords_at_pos(atlas_overlay.scaled->get_local_mouse_position(), true);
	return TileAtlasRules::dragged_area(from, to, edited_source->get_atlas_grid_size());
}

Vector<Point2i> TileSetAtlasSourceEditor::_cells_along_drag() const {
	const Vector2i grid = edited_source->get_atlas_grid_size();
	const Vector2i from = TileAtlasRules::clamped_cell(atlas_view->get_atlas_tile_coords_at_pos(drag.last_pos, true), grid);
	const Vector2i to = TileAtlasRules::clamped_cell(atlas_view->get_atlas_tile_coords_at_pos(atlas_overlay.scaled->get_local_mouse_position()), grid);
	return Geometry2D::bresenham_line(from, to);
}

void TileSetAtlasSourceEditor::_begin_drag(Gesture in_gesture, const Vector2 &in_pos) {
	drag.gesture = in_gesture;
	drag.press_pos = in_pos;
	drag.last_pos = drag.press_pos;
}

void TileSetAtlasSourceEditor::_tile_atlas_control_gui_input(const Ref<InputEvent> &in_event) {
	hovered_cell = atlas_view->get_atlas_tile_coords_at_pos(atlas_overlay.scaled->get_local_mouse_position());

	if (_paint_active()) {
		if (active_data_editor) {
			active_data_editor->forward_painting_atlas_gui_input(atlas_view, edited_source, in_event);
		}
		// The painting editor edits tiles in place, so the panels need no full refresh.
		needs_refresh = false;
		_queue_redraw_all();
		return;
	}

	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		_on_atlas_motion();
		_queue_redraw_all();
		return;
	}

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid() && (button->get_button_index() == MouseButton::LEFT || button->get_button_index() == MouseButton::RIGHT)) {
		_on_atlas_button(button);
		_queue_redraw_all();
	}
}

void TileSetAtlasSourceEditor::_on_atlas_motion() {
	switch (drag.gesture) {
		case Gesture::CREATE_BIG_TILE:
			_drag_big_tile();
			break;
		case Gesture::CREATE_TILES:
			_drag_create_tiles();
			break;
		case Gesture::REMOVE_TILES:
			_drag_remove_tiles();
			break;
		case Gesture::MOVE_TILE:
			_drag_move_tile();
			break;
		case Gesture::RESIZE_TILE:
			_drag_resize_tile();
			break;
		case Gesture::MAY_OPEN_MENU:
			// A press that travels is a drag, not a request for the menu.
			if (Vector2(drag.press_pos).distance_to(atlas_overlay.scaled->get_local_mouse_position()) > 5.0 * EDSCALE) {
				drag.gesture = Gesture::NONE;
			}
			break;
		default:
			break;
	}
}

void TileSetAtlasSourceEditor::_drag_big_tile() {
	const Vector2i start = atlas_view->get_atlas_tile_coords_at_pos(drag.press_pos, true);
	const Vector2i reached = TileAtlasRules::clamped_cell(atlas_view->get_atlas_tile_coords_at_pos(atlas_overlay.scaled->get_local_mouse_position()), edited_source->get_atlas_grid_size());
	const Rect2i span = TileAtlasRules::spanned_cells(start, reached);
	if (_tile_fits_at(span.position, span.size, drag.tile)) {
		edited_source->move_tile_in_atlas(drag.tile, span.position, span.size);
		drag.tile = span.position;
	}
}

void TileSetAtlasSourceEditor::_drag_create_tiles() {
	for (const Point2i &cell : _cells_along_drag()) {
		if (edited_source->get_tile_at_coords(cell) == TileSetSource::INVALID_ATLAS_COORDS) {
			edited_source->create_tile(cell);
			drag.touched.insert(cell);
		}
	}
	drag.last_pos = atlas_overlay.scaled->get_local_mouse_position();
}

void TileSetAtlasSourceEditor::_drag_remove_tiles() {
	for (const Point2i &cell : _cells_along_drag()) {
		const Vector2i base_tile = edited_source->get_tile_at_coords(cell);
		if (base_tile != TileSetSource::INVALID_ATLAS_COORDS) {
			drag.touched.insert(base_tile);
		}
	}
	drag.last_pos = atlas_overlay.scaled->get_local_mouse_position();
}

void TileSetAtlasSourceEditor::_select_dragged_tile(const Vector2i &in_coords) {
	selected_tiles.clear();
	selected_tiles.insert({ in_coords, 0 });
	drag.tile = in_coords;

	// The refresh is done by hand below, so the pending full one would only repeat it.
	needs_refresh = false;
	_update_tile_inspector();
	_update_atlas_view();
	_update_tile_id_label();
	_update_current_tile_data_editor();
}

void TileSetAtlasSourceEditor::_drag_move_tile() {
	// The pointer holds the middle of the tile, so a tile of several cells follows it from its center.
	const Vector2 center_shift = (Vector2(edited_source->get_tile_size_in_atlas(drag.tile)) / 2.0 - Vector2(0.5, 0.5)) * edited_set->get_tile_size();
	const Vector2i target = atlas_view->get_atlas_tile_coords_at_pos(atlas_overlay.scaled->get_local_mouse_position() - center_shift);
	if (drag.tile != target && _tile_fits_at(target, edited_source->get_tile_size_in_atlas(drag.tile), drag.tile)) {
		edited_source->move_tile_in_atlas(drag.tile, target);
		_select_dragged_tile(target);
	}
}

void TileSetAtlasSourceEditor::_drag_resize_tile() {
	const Rect2i before(drag.tile, edited_source->get_tile_size_in_atlas(drag.tile));
	const Rect2i after = TileAtlasRules::resized_tile(before, drag.handle, [this](const Vector2i &in_direction) {
		return _get_drag_offset_tile_coords(in_direction);
	});
	if (_tile_fits_at(after.position, after.size, drag.tile)) {
		edited_source->move_tile_in_atlas(drag.tile, after.position, after.size);
		_select_dragged_tile(after.position);
	}
}

void TileSetAtlasSourceEditor::_on_atlas_button(const Ref<InputEventMouseButton> &in_button) {
	const Vector2 pos = atlas_overlay.scaled->get_local_mouse_position();
	if (!in_button->is_pressed()) {
		_end_dragging();
	} else if (in_button->get_button_index() == MouseButton::RIGHT) {
		drag.gesture = Gesture::MAY_OPEN_MENU;
		drag.press_pos = pos;
	} else if (_setup_active()) {
		_press_with_setup_tool(in_button, pos);
	} else if (_select_active()) {
		_press_with_select_tool(in_button, pos);
	}
}

void TileSetAtlasSourceEditor::_press_with_setup_tool(const Ref<InputEventMouseButton> &in_button, const Vector2 &in_pos) {
	if (tools.erase->is_pressed()) {
		_press_with_erase(in_button, in_pos);
	} else {
		_press_with_create(in_button, in_pos);
	}
}

void TileSetAtlasSourceEditor::_press_with_erase(const Ref<InputEventMouseButton> &in_button, const Vector2 &in_pos) {
	if (in_button->is_command_or_control_pressed() || in_button->is_shift_pressed()) {
		_begin_drag(Gesture::REMOVE_TILES_IN_RECT, in_pos);
		return;
	}

	_begin_drag(Gesture::REMOVE_TILES, in_pos);

	// The cell under the pointer goes at once, without waiting for the pointer to move.
	Vector2i cell = atlas_view->get_atlas_tile_coords_at_pos(drag.press_pos);
	if (cell != TileSetSource::INVALID_ATLAS_COORDS) {
		cell = edited_source->get_tile_at_coords(cell);
	}
	if (cell != TileSetSource::INVALID_ATLAS_COORDS) {
		drag.touched.insert(cell);
	}
}

void TileSetAtlasSourceEditor::_press_with_create(const Ref<InputEventMouseButton> &in_button, const Vector2 &in_pos) {
	if (in_button->is_shift_pressed()) {
		// A big tile can only grow from an empty cell.
		const Vector2i cell = atlas_view->get_atlas_tile_coords_at_pos(in_pos);
		if (cell != TileSetSource::INVALID_ATLAS_COORDS && edited_source->get_tile_at_coords(cell) == TileSetSource::INVALID_ATLAS_COORDS) {
			_begin_drag(Gesture::CREATE_BIG_TILE, in_pos);
			drag.tile = cell;
			edited_source->create_tile(cell);
		}
	} else if (in_button->is_command_or_control_pressed()) {
		_begin_drag(Gesture::CREATE_TILES_IN_RECT, in_pos);
	} else {
		_begin_drag(Gesture::CREATE_TILES, in_pos);
		const Vector2i cell = atlas_view->get_atlas_tile_coords_at_pos(drag.press_pos);
		if (cell != TileSetSource::INVALID_ATLAS_COORDS && edited_source->get_tile_at_coords(cell) == TileSetSource::INVALID_ATLAS_COORDS) {
			edited_source->create_tile(cell);
			drag.touched.insert(cell);
		}
	}
}

bool TileSetAtlasSourceEditor::_try_begin_resize(const Vector2 &in_pos) {
	if (selected_tiles.size() != 1) {
		return false;
	}
	const TileSelection &only = selected_tiles.front()->get();
	if (only.tile == TileSetSource::INVALID_ATLAS_COORDS || only.alternative != 0) {
		return false;
	}
	const int handle = _handle_layout(only.tile).pick(in_pos);
	if (handle == TileAtlasRules::NO_HANDLE) {
		return false;
	}
	_begin_drag(Gesture::RESIZE_TILE, in_pos);
	drag.handle = handle;
	drag.tile = only.tile;
	drag.start_shape = Rect2i(only.tile, edited_source->get_tile_size_in_atlas(only.tile));
	return true;
}

void TileSetAtlasSourceEditor::_press_with_select_tool(const Ref<InputEventMouseButton> &in_button, const Vector2 &in_pos) {
	drag.gesture = Gesture::NONE;
	if (_try_begin_resize(in_pos)) {
		return;
	}

	TileSelection pressed = { TileSetSource::INVALID_ATLAS_COORDS, TileSetSource::INVALID_TILE_ALTERNATIVE };
	Vector2i cell = atlas_view->get_atlas_tile_coords_at_pos(in_pos);
	if (cell != TileSetSource::INVALID_ATLAS_COORDS) {
		cell = edited_source->get_tile_at_coords(cell);
		if (cell != TileSetSource::INVALID_ATLAS_COORDS) {
			pressed = { cell, 0 };
		}
	}

	// Pressing the only selected tile drags it. Anything else, or shift, starts a rectangle.
	const bool grabs_selected_tile = !in_button->is_shift_pressed() && selected_tiles.size() == 1 && pressed.tile != TileSetSource::INVALID_ATLAS_COORDS && selected_tiles.has(pressed);
	if (grabs_selected_tile) {
		_begin_drag(Gesture::MOVE_TILE, in_pos);
		drag.tile = pressed.tile;
		drag.start_shape = Rect2i(pressed.tile, edited_source->get_tile_size_in_atlas(pressed.tile));
	} else {
		_begin_drag(Gesture::SELECT_RECT, in_pos);
	}
}

Control::CursorShape TileSetAtlasSourceEditor::TileAtlasControl::get_cursor_shape(const Point2 &in_pos_arg) const {
	const Gesture gesture = editor->drag.gesture;
	if (gesture == Gesture::RESIZE_TILE) {
		return resize_cursor_for_handle(editor->drag.handle);
	}
	if (gesture == Gesture::MOVE_TILE) {
		return CURSOR_MOVE;
	}
	if (gesture != Gesture::NONE || editor->selected_tiles.size() != 1) {
		return get_default_cursor_shape();
	}

	// With nothing held, a handle under the pointer shows how it would resize.
	const TileSelection &only = editor->selected_tiles.front()->get();
	if (only.tile == TileSetSource::INVALID_ATLAS_COORDS || only.alternative != 0) {
		return get_default_cursor_shape();
	}
	const Transform2D to_overlay = editor->atlas_overlay.scaled->get_global_transform().affine_inverse() * get_global_transform();
	const int handle = editor->_handle_layout(only.tile).pick(to_overlay.xform(in_pos_arg));
	return handle == TileAtlasRules::NO_HANDLE ? get_default_cursor_shape() : resize_cursor_for_handle(handle);
}
