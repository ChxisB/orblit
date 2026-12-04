/**************************************************************************/
/*  canvas_item_manipulator.cpp                                           */

// Input routing, selection by click and box, and the cursor.

#ifdef DEBUG_ENABLED
#include "canvas_item_manipulator.h"

#include "core/input/shortcut.h"
#include "scene/stage/canvas_item.h"
#include "scene/stage/window.h"

void CanvasItemManipulator::set_callbacks(const Callable &in_find_items_start, const Callable &in_point_selected, const Callable &in_get_selection, const Callable &in_local_xform, const Callable &in_global_xform, const Callable &in_local_mouse_pos, const Callable &in_plugin_input) {
	find_items_start_callback = in_find_items_start;
	point_selected_callback = in_point_selected;
	get_selection_callback = in_get_selection;
	global_transform_callback = in_global_xform;
#ifdef TOOLS_ENABLED
	local_transform_callback = in_local_xform;
	local_mouse_pos_callback = in_local_mouse_pos;
	plugin_input_callback = in_plugin_input;
#endif
}

void CanvasItemManipulator::set_tool(Tool in_tool) {
#ifdef TOOLS_ENABLED
	// The open drag belongs to the old tool, so record it first.
	if (drag_type != DRAG_NONE) {
		commit_drag();
	}
#endif
	tool = in_tool;
}

void CanvasItemManipulator::reset_drag() {
	drag_type = DRAG_NONE;
	drag_selection.clear();
}

bool CanvasItemManipulator::gui_input(const Ref<InputEvent> &in_event) {
	const ToolEvent event(in_event);
#ifdef TOOLS_ENABLED
	const bool accepted = _handle_editing(event);
#else
	const bool accepted = _open_instance_on_double_click(event) || _handle_selection(event);
#endif

	const Input::CursorShape shape = _find_cursor_shape();
	if (cursor_shape != shape) {
		cursor_shape = shape;
		emit_signal("cursor_shape_changed");
	}

	return accepted;
}

#ifdef TOOLS_ENABLED
// The order matters. Each step only sees the events the ones before it left.
bool CanvasItemManipulator::_handle_editing(const ToolEvent &in_event) {
	return _handle_guides(in_event) ||
			bool(plugin_input_callback.call(in_event.raw)) ||
			_open_instance_on_double_click(in_event) ||
			_handle_transform(in_event) ||
			_handle_measuring(in_event) ||
			_handle_selection(in_event);
}

bool CanvasItemManipulator::_handle_measuring(const ToolEvent &in_event) {
	if (tool != TOOL_RULER) {
		rulers.measuring = false;
		return false;
	}

	const Point2 previous_origin = rulers.measure_origin;
	if (!rulers.measuring) {
		rulers.measure_origin = snap_point((Point2)local_mouse_pos_callback.call() / zoom + view_offset);
	}

	if (rulers.measuring && in_event.button.is_valid() && in_event.button->get_button_index() == MouseButton::RIGHT) {
		rulers.measuring = false;
	} else if (in_event.button.is_valid() && in_event.button->get_button_index() == MouseButton::LEFT) {
		rulers.measuring = in_event.button->is_pressed();
	} else {
		// Without a held button, only the snapped starting marker can move.
		const bool redraws = rulers.measuring || (grid.enabled && previous_origin != rulers.measure_origin);
		if (in_event.motion.is_null() || !redraws) {
			return false;
		}
	}

	emit_signal("update_canvas_requested");
	return true;
}
#endif // TOOLS_ENABLED

bool CanvasItemManipulator::_open_instance_on_double_click(const ToolEvent &in_event) {
	if (tool != TOOL_SELECT || !in_event.is_press(MouseButton::LEFT) || !in_event.button->is_double_click()) {
		return false;
	}

	Array selection;
	get_selection_callback.call(selection);
	if (selection.size() != 1) {
		return false;
	}

	CanvasItem *item = Object::cast_to<CanvasItem>(selection.front());
	if (!item->is_instance() || item == find_items_start_callback.call()) {
		return false;
	}

	emit_signal("scene_double_clicked", item->get_scene_file_path());
	return true;
}

bool CanvasItemManipulator::_handle_selection(const ToolEvent &in_event) {
	const bool box_released = drag_type == DRAG_BOX_SELECTION && in_event.button.is_valid() && !in_event.button->is_pressed();
	if ((drag_type == DRAG_NONE || box_released) && _handle_click(in_event)) {
		return true;
	}
	if (drag_type == DRAG_QUEUED && _follow_queued_drag(in_event)) {
		return true;
	}
	if (drag_type == DRAG_BOX_SELECTION && _follow_box_selection(in_event)) {
		return true;
	}

	if (drag_type == DRAG_NONE && in_event.key.is_valid() && in_event.key->is_action_pressed(CACHED_NAME("ui_cancel"), false, true)) {
		emit_signal("clear_selection_requested", false);
	}
	return false;
}

bool CanvasItemManipulator::_handle_click(const ToolEvent &in_event) {
	if (in_event.button.is_null()) {
		return false;
	}
	return _open_selection_menu(in_event) || _open_tool_menu(in_event) || _click_select(in_event);
}

// Lists everything under the pointer, so items hidden behind others can be picked.
bool CanvasItemManipulator::_open_selection_menu(const ToolEvent &in_event) {
	const bool alt_right = in_event.is_press(MouseButton::RIGHT) && in_event.button->is_alt_pressed();
	if (!alt_right && !(tool == TOOL_LIST_SELECT && in_event.is_press(MouseButton::LEFT))) {
		return false;
	}

	const InputEventMouseButton &button = **in_event.button;
	Vector<DebuggerHelpers::SelectResult> picks;
	get_canvas_items_at_pos(_to_canvas(button.get_position()), picks, button.is_alt_pressed());

	if (picks.size() == 1) {
		point_selected_callback.call(picks[0].item, button.is_shift_pressed());
		return true;
	}
	if (picks.is_empty()) {
		return false;
	}

	picks.sort();
	Array nodes;
	for (const DebuggerHelpers::SelectResult &pick : picks) {
		nodes.append(pick.item);
	}
	emit_signal("selection_menu_requested", nodes, button.get_position(), button.is_shift_pressed());
	return true;
}

bool CanvasItemManipulator::_open_tool_menu(const ToolEvent &in_event) {
	if (tool == TOOL_SCENE_PAINT || !in_event.is_press(MouseButton::RIGHT)) {
		return false;
	}
	emit_signal("tool_menu_requested", viewport->get_screen_transform().xform(in_event.button->get_position()));
	return true;
}

// A press picks the top item or starts a box. The release of a box that barely
// moved picks too, which is how Shift adds a single item.
bool CanvasItemManipulator::_click_select(const ToolEvent &in_event) {
	const InputEventMouseButton &button = **in_event.button;
	const bool selects = tool == TOOL_SELECT || tool == TOOL_MOVE || tool == TOOL_SCALE || tool == TOOL_ROTATE;
	if (!selects || button.get_button_index() != MouseButton::LEFT) {
		return false;
	}

	const Point2 position = _to_canvas(button.get_position());
	const bool pressed = button.is_pressed();
	if (!pressed && !(drag_type == DRAG_BOX_SELECTION && position.distance_to(drag_from) <= DRAG_THRESHOLD * scale)) {
		return false;
	}

	Vector<DebuggerHelpers::SelectResult> picks;
	get_canvas_items_at_pos(position, picks);
	picks.sort();
	CanvasItem *item = picks.is_empty() ? nullptr : Object::cast_to<CanvasItem>(picks[0].item);

	if (!item || (button.is_shift_pressed() && pressed)) {
		if (!button.is_shift_pressed()) {
			emit_signal("clear_selection_requested", true);
		}
		if (pressed) {
			drag_from = position;
			box_selecting_to = position;
			drag_type = DRAG_BOX_SELECTION;
		}
		return pressed;
	}

	const bool selected = point_selected_callback.call(item, button.is_shift_pressed());
	if (selected && pressed && (tool == TOOL_SELECT || tool == TOOL_MOVE)) {
		drag_type = DRAG_QUEUED;
		drag_start_origin = position;
	} else if (!pressed) {
		reset_drag();
	}
	return true;
}

// A click on an item becomes a move only once the pointer travels far enough.
bool CanvasItemManipulator::_follow_queued_drag(const ToolEvent &in_event) {
	if (in_event.button.is_valid() && !in_event.button->is_pressed()) {
		reset_drag();
		return true;
	}

#ifdef TOOLS_ENABLED
	if (in_event.motion.is_null()) {
		return false;
	}
	const bool travelled = drag_start_origin.distance_to(_to_canvas(in_event.motion->get_position())) > (8 * MAX(1, scale)) / zoom;
	if (!travelled) {
		return false;
	}

	Array selection;
	get_selection_callback.call(selection);
	_keep_movable(selection);
	if (!selection.is_empty()) {
		drag_type = DRAG_MOVE;
		drag_from = drag_start_origin;
		emit_signal("save_canvas_state_requested", drag_selection, false);
	}
	return true;
#else
	return false;
#endif
}

void CanvasItemManipulator::_end_box_selection() {
	reset_drag();
	emit_signal("box_selection_updated", Rect2());
}

bool CanvasItemManipulator::_follow_box_selection(const ToolEvent &in_event) {
	const auto get_area = [this]() {
		const Point2 low = drag_from.min(box_selecting_to);
		return Rect2(low, drag_from.max(box_selecting_to) - low);
	};

	if (in_event.is_release(MouseButton::LEFT)) {
		Entity *start = Object::cast_to<Entity>(find_items_start_callback.call());
		Vector<DebuggerHelpers::SelectResult> picks;
		find_canvas_items_in_rect(get_area(), start, picks);
		if (!picks.is_empty()) {
			Array nodes;
			for (const DebuggerHelpers::SelectResult &pick : picks) {
				nodes.append(pick.item);
			}
			emit_signal("box_selected", nodes);
		}
		_end_box_selection();
		return true;
	}

	if (in_event.is_press(MouseButton::RIGHT)) {
		_end_box_selection();
		return true;
	}

	if (in_event.motion.is_null()) {
		return false;
	}
	box_selecting_to = _to_canvas(in_event.motion->get_position());
	emit_signal("box_selection_updated", get_area());
	return true;
}

Input::CursorShape CanvasItemManipulator::_get_tool_cursor() const {
#ifdef TOOLS_ENABLED
	if (tool == TOOL_MOVE) {
		return Input::CursorShape::CURSOR_MOVE;
	}
	if (tool == TOOL_EDIT_PIVOT || tool == TOOL_RULER) {
		return Input::CursorShape::CURSOR_CROSS;
	}
#endif
	return tool == TOOL_PAN ? Input::CursorShape::CURSOR_DRAG : Input::CursorShape::CURSOR_ARROW;
}

#ifdef TOOLS_ENABLED
// Resize arrows turn with a single item, in steps of an eighth of a turn.
Input::CursorShape CanvasItemManipulator::_get_resize_cursor() const {
	int turn = 0;
	// The only item may have been deleted mid drag.
	if (drag_selection.size() == 1 && drag_selection.front()) {
		const CanvasItem *item = Object::cast_to<CanvasItem>(drag_selection.front());
		const double angle = Math::fposmod((double)item->get_global_transform_with_canvas().get_rotation(), Math::PI);
		for (int step = 0; step < 4; step++) {
			if (angle > Math::PI * (7 - 2 * step) / 8.0) {
				turn = step;
				break;
			}
		}
	}

	static constexpr Input::CursorShape ARROWS[4] = { Input::CursorShape::CURSOR_HSIZE, Input::CursorShape::CURSOR_BDIAGSIZE, Input::CursorShape::CURSOR_VSIZE, Input::CursorShape::CURSOR_FDIAGSIZE };
	// How far each handle's arrow is turned from the left one, in drag type order.
	static constexpr int OFFSETS[8] = { 0, 3, 2, 1, 0, 3, 2, 1 };
	return ARROWS[(turn + OFFSETS[drag_type - DRAG_LEFT]) % 4];
}

Input::CursorShape CanvasItemManipulator::_get_drag_cursor() const {
	if (drag_type >= DRAG_LEFT && drag_type <= DRAG_BOTTOM_LEFT) {
		return _get_resize_cursor();
	}
	switch (drag_type) {
		case DRAG_V_GUIDE:
			return Input::CursorShape::CURSOR_HSIZE;
		case DRAG_H_GUIDE:
			return Input::CursorShape::CURSOR_VSIZE;
		case DRAG_DOUBLE_GUIDE:
			return Input::CursorShape::CURSOR_FDIAGSIZE;
		case DRAG_MOVE:
			return Input::CursorShape::CURSOR_MOVE;
		default:
			return _get_tool_cursor();
	}
}
#endif // TOOLS_ENABLED

Input::CursorShape CanvasItemManipulator::_find_cursor_shape() const {
#ifdef TOOLS_ENABLED
	if (drag_type != DRAG_NONE) {
		return _get_drag_cursor();
	}
	if (rulers.hovering_h_guide) {
		return Input::CursorShape::CURSOR_VSIZE;
	}
	if (rulers.hovering_v_guide) {
		return Input::CursorShape::CURSOR_HSIZE;
	}
#endif
	return _get_tool_cursor();
}

void CanvasItemManipulator::register_members() {
	ADD_SIGNAL(MethodInfo("box_selected", PropertyInfo(Variant::ARRAY, "selection")));
	ADD_SIGNAL(MethodInfo("box_selection_updated", PropertyInfo(Variant::RECT2, "area")));
	ADD_SIGNAL(MethodInfo("clear_selection_requested", PropertyInfo(Variant::BOOL, "selected_from_canvas")));
	ADD_SIGNAL(MethodInfo("selection_menu_requested", PropertyInfo(Variant::ARRAY, "selection"), PropertyInfo(Variant::VECTOR2, "position"), PropertyInfo(Variant::BOOL, "append")));

	ADD_SIGNAL(MethodInfo("update_canvas_requested"));

	ADD_SIGNAL(MethodInfo("tool_menu_requested", PropertyInfo(Variant::VECTOR2, "position")));
	ADD_SIGNAL(MethodInfo("scene_double_clicked", PropertyInfo(Variant::STRING, "path")));

	ADD_SIGNAL(MethodInfo("cursor_shape_changed"));

#ifdef TOOLS_ENABLED
	ADD_SIGNAL(MethodInfo("save_canvas_state_requested", PropertyInfo(Variant::ARRAY, "selection"), PropertyInfo(Variant::BOOL, "save_bones")));
	ADD_SIGNAL(MethodInfo("restore_canvas_state_requested", PropertyInfo(Variant::ARRAY, "selection"), PropertyInfo(Variant::BOOL, "restore_bones")));
	ADD_SIGNAL(MethodInfo("commit_canvas_state_requested", PropertyInfo(Variant::ARRAY, "selection"), PropertyInfo(Variant::STRING, "message"), PropertyInfo(Variant::BOOL, "commit_bones")));

	ADD_SIGNAL(MethodInfo("commit_guide_meta_requested", PropertyInfo(Variant::STRING, "message"), PropertyInfo(Variant::DICTIONARY, "meta")));

	ADD_SIGNAL(MethodInfo("warning_emitted", PropertyInfo(Variant::STRING, "message")));
#endif
}
#endif // DEBUG_ENABLED
