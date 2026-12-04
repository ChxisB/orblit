/**************************************************************************/
/*  canvas_item_manipulator_guides.cpp                                    */

// Ruler guides: dragging them out, moving them and dropping them back.

#if defined(DEBUG_ENABLED) && defined(TOOLS_ENABLED)
#include "scene/debugger/canvas_item_manipulator.h"
#include "scene/stage/entity.h"

namespace {

// The edited scene keeps each direction of guides in its own list. A vertical
// guide is a position on X, so the list's index is also the axis it holds.
struct GuideList {
	const char *meta;
	const char *move_action;
	const char *create_action;
	const char *remove_action;
};

constexpr GuideList GUIDE_LISTS[2] = {
	{ "_edit_vertical_guides_", "Move Vertical Guide", "Create Vertical Guide", "Remove Vertical Guide" },
	{ "_edit_horizontal_guides_", "Move Horizontal Guide", "Create Horizontal Guide", "Remove Horizontal Guide" },
};

constexpr int VERTICAL_GUIDES = 0;
constexpr int HORIZONTAL_GUIDES = 1;

// The last guide within reach of the pointer, or -1.
int find_guide(const Array &in_guides, int in_axis, const Transform2D &in_to_screen, const Point2 &in_pointer) {
	int found = -1;
	for (int i = 0; i < in_guides.size(); i++) {
		Point2 on_guide;
		on_guide[in_axis] = in_guides[i];
		if (Math::abs(in_to_screen.xform(on_guide)[in_axis] - in_pointer[in_axis]) < 8) {
			found = i;
		}
	}
	return found;
}

// A copy, so the scene keeps the old list until the edit is committed and undo
// has something to restore.
Array get_guides(const Entity *in_scene, int in_axis) {
	const Array guides = in_scene->get_meta(GUIDE_LISTS[in_axis].meta, Array());
	return guides.duplicate();
}

} // namespace

bool CanvasItemManipulator::_handle_guides(const ToolEvent &in_event) {
	if (drag_type == DRAG_NONE && rulers.guides_visible && rulers.visible && _try_grab_guide(in_event)) {
		return true;
	}
	const bool dragging = drag_type == DRAG_V_GUIDE || drag_type == DRAG_H_GUIDE || drag_type == DRAG_DOUBLE_GUIDE;
	return dragging && _follow_guide_drag(in_event);
}

// Tracks which guide the pointer hovers, and starts a drag on a ruler press. A
// press on a ruler over no guide pulls out a new one.
bool CanvasItemManipulator::_try_grab_guide(const ToolEvent &in_event) {
	const Entity *scene = Object::cast_to<Entity>(find_items_start_callback.call());
	if (!scene) {
		return false;
	}
	const Transform2D to_screen = (Transform2D)local_transform_callback.call() * (Transform2D)global_transform_callback.call();
	const Array vertical = get_guides(scene, VERTICAL_GUIDES);
	const Array horizontal = get_guides(scene, HORIZONTAL_GUIDES);

	// Only a pointer over a ruler hovers a guide.
	const Point2 hover = in_event.motion.is_valid() ? in_event.motion->get_position() : Point2(Math::INF, Math::INF);
	const bool hover_left = hover.x < rulers.width;
	rulers.hovering_h_guide = hover_left && find_guide(horizontal, HORIZONTAL_GUIDES, to_screen, hover) >= 0;
	rulers.hovering_v_guide = !hover_left && hover.y < rulers.width && find_guide(vertical, VERTICAL_GUIDES, to_screen, hover) >= 0;

	if (!in_event.is_press(MouseButton::LEFT)) {
		return false;
	}
	const Point2 pointer = in_event.button->get_position();
	const bool on_left_ruler = pointer.x < rulers.width;
	const bool on_top_ruler = pointer.y < rulers.width;

	if (on_left_ruler && on_top_ruler) {
		drag_type = DRAG_DOUBLE_GUIDE;
		rulers.dragged_guide_index = -1;
	} else if (on_left_ruler) {
		rulers.dragged_guide_index = find_guide(horizontal, HORIZONTAL_GUIDES, to_screen, pointer);
		drag_type = rulers.dragged_guide_index >= 0 ? DRAG_H_GUIDE : DRAG_V_GUIDE;
	} else if (on_top_ruler) {
		rulers.dragged_guide_index = find_guide(vertical, VERTICAL_GUIDES, to_screen, pointer);
		drag_type = rulers.dragged_guide_index >= 0 ? DRAG_V_GUIDE : DRAG_H_GUIDE;
		drag_from = to_screen.affine_inverse().xform(pointer);
	}
	return on_left_ruler || on_top_ruler;
}

// Anything but a pointer move ends the drag.
bool CanvasItemManipulator::_follow_guide_drag(const ToolEvent &in_event) {
	if (in_event.motion.is_valid()) {
		const Transform2D to_screen = (Transform2D)local_transform_callback.call() * (Transform2D)global_transform_callback.call();
		drag_to = to_screen.affine_inverse().xform(in_event.motion->get_position());
		rulers.dragged_guide_position = to_screen.xform(snap_point(drag_to, SNAP_GRID | SNAP_PIXEL | SNAP_OTHER_NODES));
		emit_signal("update_canvas_requested");
		return true;
	}

	if (rulers.guides_visible && in_event.is_release(MouseButton::LEFT)) {
		_commit_guides(in_event.button->get_position());
	}

	_clear_snap_targets();
	reset_drag();
	emit_signal("update_canvas_requested");
	return true;
}

// A guide dropped back onto its ruler is removed.
void CanvasItemManipulator::_commit_guides(const Point2 &in_screen_position) {
	const Entity *scene = Object::cast_to<Entity>(find_items_start_callback.call());
	if (!scene) {
		return;
	}
	const Transform2D to_screen = (Transform2D)local_transform_callback.call() * (Transform2D)global_transform_callback.call();
	const Point2 dropped = snap_point(to_screen.affine_inverse().xform(in_screen_position), SNAP_GRID | SNAP_PIXEL | SNAP_OTHER_NODES);
	Dictionary changes;

	if (drag_type == DRAG_DOUBLE_GUIDE) {
		const bool inside = in_screen_position.x > rulers.width && in_screen_position.y > rulers.width;
		if (!inside) {
			return;
		}
		for (int axis = 0; axis < 2; axis++) {
			Array guides = get_guides(scene, axis);
			guides.push_back(dropped[axis]);
			changes[GUIDE_LISTS[axis].meta] = guides;
		}
		emit_signal("commit_guide_meta_requested", RTR("Create Horizontal and Vertical Guides"), changes);
		return;
	}

	const int axis = drag_type == DRAG_V_GUIDE ? VERTICAL_GUIDES : HORIZONTAL_GUIDES;
	const int index = rulers.dragged_guide_index;
	Array guides = get_guides(scene, axis);
	String action;

	if (in_screen_position[axis] > rulers.width) {
		if (index >= 0) {
			guides[index] = dropped[axis];
			action = GUIDE_LISTS[axis].move_action;
		} else {
			guides.push_back(dropped[axis]);
			action = GUIDE_LISTS[axis].create_action;
		}
	} else if (index >= 0) {
		guides.remove_at(index);
		action = GUIDE_LISTS[axis].remove_action;
	}

	changes[GUIDE_LISTS[axis].meta] = guides;
	emit_signal("commit_guide_meta_requested", RTR(action), changes);
}
#endif // DEBUG_ENABLED && TOOLS_ENABLED
