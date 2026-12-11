/**************************************************************************/
/*  editor_property_array_reorder.cpp                                     */

// Dragging an element of EditorPropertyArray to another place, across pages if need be.

#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "editor/inspector/editor_properties_array_dict.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/button.h"

void EditorPropertyArray::_reorder_button_down(int in_slot_index) {
	if (is_read_only()) {
		return;
	}
	reorder_slot = slots[in_slot_index];
	reorder_target = reorder_slot.index;
	// Captured rather than hidden, because hiding it left mouse enter and exit signals unreliable.
	Input::get_singleton()->set_mouse_mode(Input::MouseMode::MOUSE_MODE_CAPTURED);
}

void EditorPropertyArray::_reorder_button_gui_input(const Ref<InputEvent> &in_event) {
	if (reorder_slot.index < 0 || is_read_only()) {
		return;
	}
	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		_drag_row(motion->get_relative().y);
	}
}

// Travel adds up, so that a slow drag still moves the row in the end.
void EditorPropertyArray::_drag_row(float in_mouse_travel) {
	const int size = object->get_array().call("size");
	reorder_travel += in_mouse_travel;
	const collection_rules::DragStep step = collection_rules::drag_step(reorder_travel, reorder_target, size, 20.0f * EDSCALE);
	reorder_travel = step.travel_left;
	if (step.direction != 0) {
		_move_dragged_row(step.direction);
	}
}

void EditorPropertyArray::_move_dragged_row(int in_direction) {
	reorder_target += in_direction;
	const int row = reorder_target % page_length;
	body.rows->move_child(reorder_slot.container, row);

	// Wrapping round to the other end of the page means the target is on the next one.
	const int entry_row = in_direction < 0 ? page_length - 1 : 0;
	if (row == entry_row) {
		_page_changed(page_index + in_direction);
	}

	if (EditorInspector *inspector = get_parent_inspector()) {
		// Deferred, or rows near the edges of the inspector draw in the wrong place.
		member_callable((ScrollContainer *)inspector->get_root_inspector(), &ScrollContainer::ensure_control_visible).call_deferred(reorder_slot.container);
	}
}

// The dragged row keeps its number, and the other rows step over the element it holds.
void EditorPropertyArray::_renumber_around_dragged(int in_page) {
	const int dragged = reorder_slot.index;
	int next = in_page * page_length + (dragged / page_length < in_page ? 1 : 0);
	for (Slot &slot : slots) {
		if (slot.index != dragged) {
			_bind_slot(slot, next++);
		} else if (next == dragged) {
			next++;
		}
	}
}

void EditorPropertyArray::_commit_reorder() {
	Variant array = object->get_array().duplicate();
	body.rows->move_child(reorder_slot.container, reorder_slot.index % page_length);
	const Variant moved = array.get(reorder_slot.index);
	array.call("remove_at", reorder_slot.index);
	array.call("insert", reorder_target, moved);
	slots[reorder_target % page_length].reorder_button->grab_focus();
	emit_changed(get_edited_property(), array);
}

void EditorPropertyArray::_reorder_button_up() {
	if (is_read_only()) {
		return;
	}
	if (reorder_slot.index != reorder_target) {
		_commit_reorder();
	}
	Input::get_singleton()->set_mouse_mode(Input::MouseMode::MOUSE_MODE_VISIBLE);

	RETURN_IF_NULL(reorder_slot.reorder_button);
	reorder_slot.reorder_button->warp_mouse(reorder_slot.reorder_button->get_size() / 2.0f);
	reorder_slot = Slot();
	reorder_target = -1;
	reorder_travel = 0.0f;
	_page_changed(page_index);
}
