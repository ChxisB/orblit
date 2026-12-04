/**************************************************************************/
/*  canvas_item_manipulator_drags.cpp                                     */

// Transform drags: how each one starts, follows the pointer and ends.

#if defined(DEBUG_ENABLED) && defined(TOOLS_ENABLED)
#include "core/input/shortcut.h"
#include "scene/debugger/canvas_item_manipulator.h"
#include "scene/planar/entity_planar.h"
#include "scene/stage/viewport.h"
#include "scene/ui/container.h"

namespace {

enum class GizmoArm {
	NONE,
	X,
	Y,
};

// The arm of the move or scale gizmo under a point. Y wins where both do.
GizmoArm pick_gizmo_arm(const Transform2D &in_frame, const Point2 &in_position, real_t in_scale) {
	const Point2 local = in_frame.affine_inverse().xform(in_position);
	const Rect2 &x_rect = CanvasItemManipulator::GIZMO_HANDLE_X_RECT;
	const Rect2 &y_rect = CanvasItemManipulator::GIZMO_HANDLE_Y_RECT;
	if (Rect2(y_rect.position * in_scale, y_rect.size * in_scale).has_point(local)) {
		return GizmoArm::Y;
	}
	if (Rect2(x_rect.position * in_scale, x_rect.size * in_scale).has_point(local)) {
		return GizmoArm::X;
	}
	return GizmoArm::NONE;
}

// Maps the space the item's position lives in to screen space.
Transform2D get_parent_screen_xform(const CanvasItem *in_item) {
	return in_item->get_screen_transform() * in_item->get_transform().affine_inverse();
}

// The resize handle under a point, or DRAG_NONE. The handles sit just outside
// the corners and edges of the item's box.
CanvasItemManipulator::DragType pick_resize_handle(const Rect2 &in_rect, const Transform2D &in_to_screen, const Point2 &in_position, real_t in_scale) {
	using Manipulator = CanvasItemManipulator;
	static constexpr Manipulator::DragType CORNERS[4] = { Manipulator::DRAG_TOP_LEFT, Manipulator::DRAG_TOP_RIGHT, Manipulator::DRAG_BOTTOM_RIGHT, Manipulator::DRAG_BOTTOM_LEFT };
	static constexpr Manipulator::DragType EDGES[4] = { Manipulator::DRAG_TOP, Manipulator::DRAG_RIGHT, Manipulator::DRAG_BOTTOM, Manipulator::DRAG_LEFT };

	const Point2 ends[4] = {
		in_to_screen.xform(in_rect.position),
		in_to_screen.xform(in_rect.position + Point2(in_rect.size.x, 0)),
		in_to_screen.xform(in_rect.position + in_rect.size),
		in_to_screen.xform(in_rect.position + Point2(0, in_rect.size.y)),
	};
	const real_t offset = Manipulator::RESIZE_HANDLE_DIAMETER / 2;
	const real_t reach = offset * 1.5 * in_scale;

	Manipulator::DragType hit = Manipulator::DRAG_NONE;
	for (int i = 0; i < 4; i++) {
		const Point2 &previous = ends[(i + 3) % 4];
		const Point2 &next = ends[(i + 1) % 4];

		const Point2 outward = ((ends[i] - previous).normalized() + (ends[i] - next).normalized()).normalized();
		if ((outward * offset + ends[i]).distance_to(in_position) < reach) {
			hit = CORNERS[i];
		}

		const Point2 middle = (ends[i] + next) / 2 + (next - ends[i]).orthogonal().normalized() * offset;
		if (middle.distance_to(in_position) < reach) {
			hit = EDGES[i];
		}
	}
	return hit;
}

// Which side of the box a resize drag pulls, per axis: -1 the low one, 1 the
// high one, 0 neither.
Vector2i get_resize_sides(CanvasItemManipulator::DragType in_type) {
	static constexpr int SIDES[][2] = { { -1, 0 }, { -1, -1 }, { 0, -1 }, { 1, -1 }, { 1, 0 }, { 1, 1 }, { 0, 1 }, { -1, 1 } };
	const int index = in_type - CanvasItemManipulator::DRAG_LEFT;
	return Vector2i(SIDES[index][0], SIDES[index][1]);
}

struct Resize {
	Rect2 rect;
	Size2 minimum;
	Vector2i sides;
	// Where the low and high corners would land if both followed the pointer.
	Point2 pulled_low;
	Point2 pulled_high;
	bool uniform = false;
	bool symmetric = false;
};

// Keeps the box's aspect ratio by stretching the axis the drag does not lead.
void keep_aspect(const Resize &in_resize, Point2 &r_low, Point2 &r_high) {
	const Size2 size = in_resize.rect.size;
	const real_t aspect = in_resize.rect.has_area() ? (size.y / size.x) : (size.y + 1.0) / (size.x + 1.0);
	const Vector2i sides = in_resize.sides;

	// Edge drags follow the dragged axis. Corner drags follow the shorter one.
	const bool width_leads = sides.y == 0 || (sides.x != 0 && aspect >= 1.0);
	if (width_leads) {
		if (sides.y < 0) {
			r_low.y = r_high.y - aspect * (r_high.x - r_low.x);
		} else {
			r_high.y = r_low.y + aspect * (r_high.x - r_low.x);
		}
	} else if (sides.x < 0) {
		r_low.x = r_high.x - (r_high.y - r_low.y) / aspect;
	} else {
		r_high.x = r_low.x + (r_high.y - r_low.y) / aspect;
	}
}

Rect2 get_resized_rect(const Resize &in_resize) {
	const Point2 begin = in_resize.rect.position;
	const Point2 end = in_resize.rect.position + in_resize.rect.size;
	const Point2 center = (begin + end) / 2.0;
	const Size2 minimum = in_resize.minimum;
	// The dragged side stops where the box would drop below its minimum size.
	const Point2 low_limit = in_resize.symmetric ? (begin + end - minimum) / 2.0 : end - minimum;
	const Point2 high_limit = in_resize.symmetric ? (begin + end + minimum) / 2.0 : begin + minimum;

	Point2 low = begin;
	Point2 high = end;
	for (int axis = 0; axis < 2; axis++) {
		if (in_resize.sides[axis] < 0) {
			low[axis] = MIN(in_resize.pulled_low[axis], low_limit[axis]);
		} else if (in_resize.sides[axis] > 0) {
			high[axis] = MAX(in_resize.pulled_high[axis], high_limit[axis]);
		}
	}

	if (in_resize.uniform) {
		keep_aspect(in_resize, low, high);
	}

	// Mirrors the dragged side around the middle of the box.
	for (int axis = 0; in_resize.symmetric && axis < 2; axis++) {
		if (in_resize.sides[axis] < 0) {
			high[axis] = 2.0 * center[axis] - low[axis];
		} else if (in_resize.sides[axis] > 0) {
			low[axis] = 2.0 * center[axis] - high[axis];
		}
	}

	return Rect2(low, high - low);
}

// The anchor handle drawn outside one corner of a control, starting top left
// and going clockwise.
Rect2 get_anchor_handle(const Point2 &in_position, int in_corner, bool in_rtl) {
	const Size2 size = CanvasItemManipulator::ANCHOR_HANDLE_SIZE;
	const bool left_of_point = in_rtl ? (in_corner == 1 || in_corner == 2) : (in_corner == 0 || in_corner == 3);
	return Rect2(in_position - size * Vector2(real_t(left_of_point), real_t(in_corner <= 1)), size);
}

bool is_resize(CanvasItemManipulator::DragType in_type) {
	return in_type >= CanvasItemManipulator::DRAG_LEFT && in_type <= CanvasItemManipulator::DRAG_BOTTOM_LEFT;
}

bool is_anchor(CanvasItemManipulator::DragType in_type) {
	return in_type >= CanvasItemManipulator::DRAG_ANCHOR_TOP_LEFT && in_type <= CanvasItemManipulator::DRAG_ANCHOR_ALL;
}

bool is_move(CanvasItemManipulator::DragType in_type) {
	return in_type >= CanvasItemManipulator::DRAG_MOVE && in_type <= CanvasItemManipulator::DRAG_MOVE_Y;
}

bool is_scale(CanvasItemManipulator::DragType in_type) {
	return in_type >= CanvasItemManipulator::DRAG_SCALE_X && in_type <= CanvasItemManipulator::DRAG_SCALE_BOTH;
}

// A drag on one arm of the scale gizmo.
struct ArmScale {
	// Growth per axis, from how far the pointer went.
	Size2 factor;
	int axis = 0;
	bool uniform = false;
	// The item may turn and skew, as it scales along its parent's axes.
	bool reshapes = false;
};

Size2 get_arm_scale(const Size2 &in_original, Transform2D &r_transform, const ArmScale &in_drag) {
	const Size2 factor = in_drag.factor;
	const real_t ratio = in_original.y / in_original.x;
	Size2 result = in_original;

	if (in_drag.reshapes) {
		r_transform.set_origin(Point2());
		r_transform.scale(in_drag.axis == 0 ? Size2(factor.x + 1.0, 1) : Size2(1, -factor.y + 1.0));
		result *= r_transform.get_scale();
	} else if (in_drag.axis == 0) {
		result.x += factor.x;
	} else {
		result.y -= factor.y;
	}

	if (in_drag.uniform && in_drag.axis == 0) {
		result.y = result.x * ratio;
	} else if (in_drag.uniform) {
		result.x = result.y / ratio;
	}
	return result;
}

bool is_arrow_key(Key in_key) {
	return in_key == Key::UP || in_key == Key::DOWN || in_key == Key::LEFT || in_key == Key::RIGHT;
}

} // namespace

bool CanvasItemManipulator::_handle_transform(const ToolEvent &in_event) {
	// An anchor drag lets arrow keys nudge before it looks for a cancel.
	if (is_anchor(drag_type) && _handle_arrow_keys(in_event)) {
		return true;
	}
	const bool handled = drag_type == DRAG_NONE ? _try_start_drag(in_event) : _follow_drag(in_event);
	return handled || _handle_arrow_keys(in_event);
}

bool CanvasItemManipulator::_try_start_drag(const ToolEvent &in_event) {
	return _try_start_scale(in_event) ||
			_try_start_pivot(in_event) ||
			_try_start_resize(in_event) ||
			_try_start_rotate(in_event) ||
			_try_start_move(in_event) ||
			_try_start_anchors(in_event);
}

bool CanvasItemManipulator::is_node_movable(const Entity *in_node_arg, bool in_popup_warning) {
	if (is_node_locked(in_node_arg)) {
		return false;
	}

	if (Object::cast_to<Control>(in_node_arg) && Object::cast_to<Container>(in_node_arg->get_parent())) {
		if (in_popup_warning) {
			emit_signal("warning_emitted", TTRC("Children of a container get their position and size determined only by their parent."));
		}
		return false;
	}

	return true;
}

void CanvasItemManipulator::_keep_movable(const Array &in_selection) {
	drag_selection.clear();
	for (const Variant &entry : in_selection) {
		if (is_node_movable(Object::cast_to<Entity>(entry), true)) {
			drag_selection.push_back(entry);
		}
	}
}

bool CanvasItemManipulator::_try_warn_locked(bool in_has_locked) {
	if (in_has_locked) {
		emit_signal("warning_emitted", TTRC("All selected CanvasItems are either invisible or locked in some way and can't be transformed."));
	}
	return in_has_locked;
}

// Fills the drag selection. When nothing in it can move, `r_press_used` says
// whether the press still counts as handled.
bool CanvasItemManipulator::_try_collect_movable(bool &r_press_used) {
	Array selection;
	const bool has_locked = get_selection_callback.call(selection);
	_keep_movable(selection);
	r_press_used = drag_selection.is_empty() && _try_warn_locked(has_locked);
	return !drag_selection.is_empty();
}

// The frame the gizmo of a drag is drawn in, in screen space. `in_pose` holds
// the item's position and axes on the canvas.
Transform2D CanvasItemManipulator::_get_gizmo_frame(const Transform2D &in_pose) const {
	const Transform2D upright = local_space ? in_pose : Transform2D(0.0f, in_pose.get_origin());
	return (Transform2D)local_transform_callback.call() * upright;
}

bool CanvasItemManipulator::_try_start_scale(const ToolEvent &in_event) {
	if (!in_event.is_press(MouseButton::LEFT)) {
		return false;
	}
	const InputEventMouseButton &button = **in_event.button;
	if (tool != TOOL_SCALE && !(tool == TOOL_SELECT && button.is_alt_pressed() && button.is_command_or_control_pressed())) {
		return false;
	}

	bool press_used = false;
	if (!_try_collect_movable(press_used)) {
		return press_used;
	}

	drag_type = DRAG_SCALE_BOTH;
	if (show_transformation_gizmos) {
		const CanvasItem *item = Object::cast_to<CanvasItem>(drag_selection.front());
		const Transform2D pose = _has_temp_pivot() ? Transform2D(item->_edit_get_rotation(), temp_pivot) : item->_edit_get_transform();
		const Transform2D on_screen = (Transform2D)global_transform_callback.call() * item->get_screen_transform();
		const Transform2D on_canvas = (on_screen * item->get_transform().affine_inverse() * pose).orthonormalized();
		const GizmoArm arm = pick_gizmo_arm(_get_gizmo_frame(on_canvas), button.get_position(), scale);
		if (arm != GizmoArm::NONE) {
			drag_type = arm == GizmoArm::X ? DRAG_SCALE_X : DRAG_SCALE_Y;
		}
	}

	drag_from = _to_canvas(button.get_position());
	drag_to = drag_from;
	emit_signal("save_canvas_state_requested", drag_selection, false);
	return true;
}

// Shift on the click or on the V key drops a pivot for one transform only.
bool CanvasItemManipulator::_try_start_pivot(const ToolEvent &in_event) {
	const bool temporary = (in_event.button.is_valid() && in_event.button->is_shift_pressed()) || (in_event.key.is_valid() && in_event.key->is_shift_pressed());
	const bool clicked = tool == TOOL_EDIT_PIVOT && in_event.is_press(MouseButton::LEFT);
	const bool keyed = tool == TOOL_SELECT && in_event.key.is_valid() && in_event.key->is_pressed() && !in_event.key->is_echo() &&
			in_event.key->get_keycode() == Key::V && (temporary || in_event.key->get_modifiers_mask().is_empty());
	if (!clicked && !keyed) {
		return false;
	}

	Array selection;
	get_selection_callback.call(selection);
	drag_selection.clear();
	for (const Variant &entry : selection) {
		const CanvasItem *item = Object::cast_to<CanvasItem>(entry);
		if (temporary || item->_edit_use_pivot()) {
			drag_selection.push_back(entry);
		}
	}
	if (drag_selection.is_empty()) {
		return true;
	}

	const Point2 pointer = in_event.button.is_valid() ? in_event.button->get_position() : (Point2)local_mouse_pos_callback.call();
	if (temporary) {
		drag_type = DRAG_TEMP_PIVOT;
		temp_pivot = _to_canvas(pointer);
		emit_signal("update_canvas_requested");
		return true;
	}

	emit_signal("save_canvas_state_requested", drag_selection, false);
	drag_from = _to_canvas(pointer);
	_set_pivots(_snap_pivot(drag_from, drag_selection));
	drag_type = DRAG_PIVOT;
	return true;
}

bool CanvasItemManipulator::_try_start_resize(const ToolEvent &in_event) {
	if (tool != TOOL_SELECT || !in_event.is_press(MouseButton::LEFT)) {
		return false;
	}

	Array selection;
	get_selection_callback.call(selection);
	if (selection.size() != 1) {
		return false;
	}
	CanvasItem *item = Object::cast_to<CanvasItem>(selection.front());
	if (!item->_edit_use_rect() || !is_node_movable(item)) {
		return false;
	}

	const Point2 pointer = in_event.button->get_position();
	const Transform2D to_screen = (Transform2D)global_transform_callback.call() * item->get_screen_transform();
	const DragType handle = pick_resize_handle(item->_edit_get_rect(), to_screen, pointer, scale);
	if (handle == DRAG_NONE) {
		return false;
	}

	drag_type = handle;
	drag_from = _to_canvas(pointer);
	drag_selection.clear();
	drag_selection.push_back(item);
	emit_signal("save_canvas_state_requested", drag_selection, false);
	return true;
}

bool CanvasItemManipulator::_try_start_rotate(const ToolEvent &in_event) {
	if (!in_event.is_press(MouseButton::LEFT)) {
		return false;
	}
	const InputEventMouseButton &button = **in_event.button;
	if (tool != TOOL_ROTATE && !(tool == TOOL_SELECT && button.is_command_or_control_pressed() && !button.is_alt_pressed())) {
		return false;
	}

	bool press_used = false;
	if (!_try_collect_movable(press_used)) {
		return press_used;
	}

	drag_type = DRAG_ROTATE;
	drag_from = _to_canvas(button.get_position());
	drag_to = drag_from;

	const CanvasItem *item = Object::cast_to<CanvasItem>(drag_selection.front());
	if (_has_temp_pivot()) {
		drag_rotation_center = temp_pivot;
	} else if (item->_edit_use_pivot()) {
		drag_rotation_center = item->get_screen_transform().xform(item->_edit_get_pivot());
	} else {
		drag_rotation_center = item->get_screen_transform().get_origin();
	}

	emit_signal("save_canvas_state_requested", drag_selection, false);
	return true;
}

bool CanvasItemManipulator::_try_start_move(const ToolEvent &in_event) {
	if (!in_event.is_press(MouseButton::LEFT)) {
		return false;
	}
	const InputEventMouseButton &button = **in_event.button;
	if (tool != TOOL_MOVE && !(tool == TOOL_SELECT && button.is_alt_pressed() && !button.is_command_or_control_pressed())) {
		return false;
	}

	bool press_used = false;
	if (!_try_collect_movable(press_used)) {
		return press_used;
	}

	drag_type = DRAG_MOVE;
	if (show_transformation_gizmos) {
		const CanvasItem *item = Object::cast_to<CanvasItem>(drag_selection.front());
		const Transform2D on_canvas = ((Transform2D)global_transform_callback.call() * get_parent_screen_xform(item) * item->_edit_get_transform()).orthonormalized();
		const GizmoArm arm = pick_gizmo_arm(_get_gizmo_frame(on_canvas), button.get_position(), scale);
		if (arm != GizmoArm::NONE) {
			drag_type = arm == GizmoArm::X ? DRAG_MOVE_X : DRAG_MOVE_Y;
		}
	}

	drag_from = _to_canvas(button.get_position());
	emit_signal("save_canvas_state_requested", drag_selection, true);
	return true;
}

bool CanvasItemManipulator::_try_start_anchors(const ToolEvent &in_event) {
	if (tool != TOOL_SELECT || !in_event.is_press(MouseButton::LEFT)) {
		return false;
	}

	Array selection;
	get_selection_callback.call(selection);
	if (selection.size() != 1) {
		return false;
	}
	Control *control = Object::cast_to<Control>(selection.front());
	if (!control || !is_node_movable(control)) {
		return false;
	}

	static constexpr Side CORNER_SIDES[4][2] = { { SIDE_LEFT, SIDE_TOP }, { SIDE_RIGHT, SIDE_TOP }, { SIDE_RIGHT, SIDE_BOTTOM }, { SIDE_LEFT, SIDE_BOTTOM } };
	Point2 corners[4];
	for (int i = 0; i < 4; i++) {
		const Point2 anchor(control->get_anchor(CORNER_SIDES[i][0]), control->get_anchor(CORNER_SIDES[i][1]));
		corners[i] = ((Transform2D)global_transform_callback.call() * control->get_screen_transform()).xform(anchor_to_position(control, anchor));
	}

	const Point2 pointer = in_event.button->get_position();
	for (int i = 0; i < 4; i++) {
		if (!get_anchor_handle(corners[i], i, control->is_layout_rtl()).has_point(pointer)) {
			continue;
		}
		// Anchors stacked on one point are dragged together from near it.
		const bool stacked = corners[0] == corners[2] && corners[0].distance_to(pointer) < ANCHOR_HANDLE_SIZE.length() / 3.0;
		drag_type = stacked ? DRAG_ANCHOR_ALL : DragType(DRAG_ANCHOR_TOP_LEFT + i);
		drag_from = _to_canvas(pointer);
		drag_selection.clear();
		drag_selection.push_back(control);
		emit_signal("save_canvas_state_requested", drag_selection, false);
		return true;
	}
	return false;
}

bool CanvasItemManipulator::_follow_drag(const ToolEvent &in_event) {
	if (drag_type == DRAG_TEMP_PIVOT) {
		return _follow_temp_pivot(in_event);
	}
	const bool pivot = drag_type == DRAG_PIVOT;
	const bool move = is_move(drag_type);
	if (!pivot && !move && !is_scale(drag_type) && drag_type != DRAG_ROTATE && !is_resize(drag_type) && !is_anchor(drag_type)) {
		return false;
	}

	if (in_event.motion.is_valid() && !(move && drag_selection.is_empty())) {
		if (_validate_drag_selection()) {
			_apply_drag(**in_event.motion);
		} else {
			drag_type = DRAG_NONE;
		}
		return true;
	}

	if (pivot ? _ends_pivot_drag(in_event) : in_event.is_release(MouseButton::LEFT)) {
		commit_drag();
		if (pivot) {
			_clear_snap_targets();
		}
		return true;
	}

	return _try_cancel_drag(in_event);
}

void CanvasItemManipulator::_apply_drag(const InputEventMouseMotion &in_motion) {
	drag_to = _to_canvas(in_motion.get_position());
	// Every motion starts again from the saved state, so steps never add up.
	emit_signal("restore_canvas_state_requested", drag_selection, is_move(drag_type));

	if (is_scale(drag_type)) {
		_scale_selection(in_motion);
	} else if (is_resize(drag_type)) {
		_resize_item(in_motion);
	} else if (is_anchor(drag_type)) {
		_move_anchors(in_motion.is_shift_pressed());
	} else if (drag_type == DRAG_ROTATE) {
		_rotate_selection(in_motion.is_command_or_control_pressed());
	} else if (drag_type == DRAG_PIVOT) {
		_set_pivots(_snap_pivot(drag_to, Array()));
	} else {
		_move_selection(in_motion.is_shift_pressed());
	}
}

bool CanvasItemManipulator::_ends_pivot_drag(const ToolEvent &in_event) const {
	const bool button_up = tool == TOOL_EDIT_PIVOT && in_event.is_release(MouseButton::LEFT);
	const bool key_up = in_event.key.is_valid() && !in_event.key->is_pressed() && in_event.key->get_keycode() == Key::V;
	return button_up || key_up;
}

bool CanvasItemManipulator::_follow_temp_pivot(const ToolEvent &in_event) {
	if (in_event.motion.is_valid()) {
		temp_pivot = _to_canvas(in_event.motion->get_position());
		emit_signal("update_canvas_requested");
		return true;
	}
	if (!_ends_pivot_drag(in_event)) {
		return false;
	}
	drag_type = DRAG_NONE;
	return true;
}

bool CanvasItemManipulator::_try_cancel_drag(const ToolEvent &in_event) {
	if (!in_event.is_press(MouseButton::RIGHT) && !DebuggerHelpers::is_shortcut_pressed(SHORTCUT_CANCEL_TRANSFORM, inputs)) {
		return false;
	}

	if (drag_type != DRAG_ROTATE && !is_scale(drag_type)) {
		_clear_snap_targets();
	}
	emit_signal("restore_canvas_state_requested", drag_selection, is_move(drag_type));
	reset_drag();
	emit_signal("update_canvas_requested");
	return true;
}

// Arrow keys are always used up, whether or not the tool moves anything.
bool CanvasItemManipulator::_handle_arrow_keys(const ToolEvent &in_event) {
	if (in_event.key.is_null() || !is_arrow_key(in_event.key->get_keycode())) {
		return false;
	}

	if (tool == TOOL_SELECT || tool == TOOL_MOVE) {
		if (in_event.key->is_pressed()) {
			_nudge_selection(**in_event.key);
		} else if (drag_type == DRAG_KEY_MOVE) {
			commit_drag();
		}
	}
	return true;
}

void CanvasItemManipulator::_start_key_move() {
	Array selection;
	get_selection_callback.call(selection);
	_keep_movable(selection);

	drag_type = DRAG_KEY_MOVE;
	drag_from = Vector2();
	drag_to = Vector2();
	emit_signal("save_canvas_state_requested", drag_selection, true);
}

// Where the held keys have taken the selection from `in_previous`.
Point2 CanvasItemManipulator::_get_nudged_position(const InputEventKey &in_key, const Point2 &in_previous) const {
	// For one item, Ctrl moves along its own axes and Alt along its parent's.
	const bool single = drag_selection.size() == 1;
	if (single && (in_key.is_ctrl_pressed() || in_key.is_meta_pressed())) {
		if (const Entity2D *turned = Object::cast_to<Entity2D>(drag_selection.front())) {
			return Transform2D(turned->get_rotation(), Point2()).xform(drag_to);
		}
	}
	if (single && in_key.is_alt_pressed()) {
		return drag_to;
	}
	return in_previous + (drag_to - drag_from);
}

// Held keys repeat, and all repeats add up to one move that commits on release.
void CanvasItemManipulator::_nudge_selection(const InputEventKey &in_key) {
	if (!in_key.is_echo()) {
		_start_key_move();
	}
	// A held key outlives nodes deleted under it.
	if (!_validate_drag_selection()) {
		return;
	}
	emit_signal("restore_canvas_state_requested", drag_selection, true);

	const Key code = in_key.get_keycode();
	Vector2 direction(real_t(code == Key::RIGHT) - real_t(code == Key::LEFT), real_t(code == Key::DOWN) - real_t(code == Key::UP));
	if (in_key.is_shift_pressed()) {
		direction *= grid.get_cell();
	}
	drag_to += direction;
	if (in_key.is_shift_pressed()) {
		drag_to = drag_to.snapped(grid.get_cell());
	}

	Point2 previous;
	if (drag_selection.size() == 1) {
		const CanvasItem *item = Object::cast_to<CanvasItem>(drag_selection.front());
		previous = (item->get_global_transform_with_canvas() * item->get_transform().affine_inverse()).xform(item->_edit_get_position());
	} else {
		previous = _get_bounds(drag_selection).position;
	}
	const Point2 next = _get_nudged_position(in_key, previous);

	for (const Variant &entry : drag_selection) {
		CanvasItem *item = Object::cast_to<CanvasItem>(entry);
		const Transform2D to_local = item->get_global_transform_with_canvas().affine_inverse() * item->get_transform();
		item->_edit_set_position(item->_edit_get_position() + to_local.xform(next) - to_local.xform(previous));
	}
}

// Drops entries freed during the drag.
bool CanvasItemManipulator::_validate_drag_selection() {
	for (int i = drag_selection.size() - 1; i >= 0; i--) {
		if (!drag_selection[i]) {
			drag_selection.remove_at(i);
		}
	}
	return !drag_selection.is_empty();
}

// The scale furthest from zero on each axis, keeping its sign.
Size2 CanvasItemManipulator::_get_largest_scale() const {
	Size2 largest;
	for (const Variant &entry : drag_selection) {
		const Size2 item_scale = Object::cast_to<CanvasItem>(entry)->_edit_get_scale();
		for (int axis = 0; axis < 2; axis++) {
			if (Math::abs(item_scale[axis]) > Math::abs(largest[axis])) {
				largest[axis] = item_scale[axis];
			}
		}
	}
	return largest;
}

void CanvasItemManipulator::_scale_selection(const InputEventMouseMotion &in_motion) {
	const CanvasItem *first = Object::cast_to<CanvasItem>(drag_selection.front());

	ScaleStep step;
	step.pose = _has_temp_pivot() ? Transform2D(first->_edit_get_rotation(), temp_pivot) : first->_edit_get_transform();
	step.uniform = in_motion.is_shift_pressed();
	step.snapped = snapping.scale && !in_motion.is_command_or_control_pressed();

	if (drag_type != DRAG_SCALE_BOTH) {
		step.largest = _get_largest_scale();
	}

	for (const Variant &entry : drag_selection) {
		_scale_item(Object::cast_to<CanvasItem>(entry), step);
	}
}

// Rounds a scale to whole steps, of the starting scale when relative.
Size2 CanvasItemManipulator::_get_snapped_scale(const Size2 &in_scale, const Size2 &in_original) const {
	const real_t step = snapping.scale_step;
	// A step of zero would divide the scale by nothing.
	if (step == 0) {
		return in_scale;
	}
	Size2 result = in_scale;
	for (int axis = 0; axis < 2; axis++) {
		if (snapping.relative) {
			result[axis] = in_original[axis] * (Math::round((result[axis] / in_original[axis]) / step) * step);
		} else {
			result[axis] = Math::round(result[axis] / step) * step;
		}
	}
	return result;
}

// Maps canvas positions into the space a scale drag is measured in.
Transform2D CanvasItemManipulator::_get_scale_space(const Transform2D &in_parent_xform, const Transform2D &in_pose) const {
	const Transform2D on_canvas = ((Transform2D)global_transform_callback.call() * in_parent_xform * in_pose).orthonormalized();
	const bool along_item = local_space || drag_type == DRAG_SCALE_BOTH;
	const Transform2D upright = along_item ? on_canvas : Transform2D(0.0f, on_canvas.get_origin());
	return ((Transform2D)local_transform_callback.call() * upright).affine_inverse() * (Transform2D)global_transform_callback.call();
}

void CanvasItemManipulator::_scale_item(CanvasItem *in_item, const ScaleStep &in_step) {
	const Transform2D parent_xform = get_parent_screen_xform(in_item);
	const Transform2D to_gizmo = _get_scale_space(parent_xform, in_step.pose);
	const Point2 from = to_gizmo.xform(drag_from);
	const Point2 to = to_gizmo.xform(drag_to);

	Transform2D transform = in_item->_edit_get_transform();
	if (in_item->is_class("Entity2D")) {
		transform.set_skew(in_item->get("skew"));
	}
	const Size2 original = in_item->_edit_get_scale();
	const bool reshapes = !local_space && !in_step.uniform;
	Size2 result = original;

	if (drag_type == DRAG_SCALE_BOTH) {
		const Size2 factor = to / from;
		if (in_step.uniform) {
			result *= (factor.x + factor.y) / 2.0;
		} else {
			result *= factor;
		}
	} else {
		const Point2 offset = to - from;
		const Size2 parent_scale = parent_xform.get_scale();
		Size2 factor = Size2(offset.x, -offset.y) / GIZMO_HANDLE_DISTANCE;
		// Divides by the largest scale, so every item grows at the same rate.
		factor *= Size2(1.0 / parent_scale.x, 1.0 / parent_scale.y) / (in_step.largest / original);
		result = get_arm_scale(original, transform, { factor, drag_type == DRAG_SCALE_X ? 0 : 1, in_step.uniform, reshapes });
	}
	if (in_step.snapped) {
		result = _get_snapped_scale(result, original);
	}

	in_item->_edit_set_scale(result);
	Entity2D *planar = reshapes ? Object::cast_to<Entity2D>(in_item) : nullptr;
	if (planar) {
		planar->_edit_set_rotation(transform.get_rotation());
		planar->set_skew(transform.get_skew());
	}

	if (_has_temp_pivot()) {
		const Point2 origin = in_item->_edit_get_transform().get_origin();
		in_item->_edit_set_position(origin + (origin - temp_pivot) * ((result - original) / original));
	}
}

void CanvasItemManipulator::_rotate_selection(bool in_toggle_snap) {
	const real_t step = snapping.rotation_step;
	const bool snaps = (snapping.smart || snapping.rotation) != in_toggle_snap && step != 0;

	for (const Variant &entry : drag_selection) {
		CanvasItem *item = Object::cast_to<CanvasItem>(entry);
		// A mirrored item turns the other way to follow the pointer.
		const bool mirrored = item->get_global_transform().get_scale().sign().dot(item->get_transform().get_scale().sign()) == 0;

		const real_t previous = item->_edit_get_rotation();
		real_t angle = previous + (mirrored ? -1 : 1) * (drag_from - drag_rotation_center).angle_to(drag_to - drag_rotation_center);
		if (snaps && snapping.relative) {
			angle = Math::snapped(angle - snapping.rotation_offset, step) + snapping.rotation_offset + (previous - (int)(previous / step) * step);
		} else if (snaps) {
			angle = Math::snapped(angle - snapping.rotation_offset, step) + snapping.rotation_offset;
		}
		item->_edit_set_rotation(angle);

		if (_has_temp_pivot()) {
			const Transform2D parent_xform = get_parent_screen_xform(item);
			const Vector2 arm = (parent_xform.xform(item->_edit_get_position()) - temp_pivot).rotated(angle - previous);
			item->_edit_set_position(parent_xform.affine_inverse().xform(temp_pivot + arm));
		}

		emit_signal("update_canvas_requested");
	}
}

Vector2 CanvasItemManipulator::_lock_to_drag_axis(const Vector2 &in_delta) const {
	Transform2D frame = local_transform_callback.call();
	if (local_space) {
		const CanvasItem *item = Object::cast_to<CanvasItem>(drag_selection.front());
		frame *= ((Transform2D)global_transform_callback.call() * get_parent_screen_xform(item) * item->_edit_get_transform()).orthonormalized();
	}

	Vector2 delta = frame.affine_inverse().basis_xform(in_delta);
	if (drag_type == DRAG_MOVE_X) {
		delta.y = 0;
	} else {
		delta.x = 0;
	}
	return frame.basis_xform(delta);
}

void CanvasItemManipulator::_move_selection(bool in_single_axis) {
	Point2 previous;
	if (drag_selection.size() == 1) {
		const CanvasItem *item = Object::cast_to<CanvasItem>(drag_selection.front());
		previous = get_parent_screen_xform(item).xform(item->_edit_get_position());
	} else {
		previous = _get_bounds(drag_selection).position;
	}

	Point2 delta = drag_to - drag_from;
	if (drag_type != DRAG_MOVE) {
		delta = _lock_to_drag_axis(delta);
	}
	const unsigned int modes = SNAP_GRID | SNAP_GUIDES | SNAP_PIXEL | SNAP_NODE_PARENT | SNAP_NODE_ANCHORS | SNAP_OTHER_NODES;
	Point2 next = snap_point(previous + delta, modes, 0, nullptr, drag_selection);

	if (in_single_axis) {
		const bool sideways = Math::abs(next.x - previous.x) > Math::abs(next.y - previous.y);
		next[sideways ? 1 : 0] = previous[sideways ? 1 : 0];
	}

	for (const Variant &entry : drag_selection) {
		CanvasItem *item = Object::cast_to<CanvasItem>(entry);
		const Transform2D to_parent = item->get_transform() * item->get_screen_transform().affine_inverse();
		item->_edit_set_position(item->_edit_get_position() + to_parent.basis_xform(next - previous));
	}
}

void CanvasItemManipulator::_resize_item(const InputEventMouseMotion &in_motion) {
	CanvasItem *item = Object::cast_to<CanvasItem>(drag_selection.front());

	Resize resize;
	resize.rect = item->_edit_get_rect();
	resize.minimum = item->_edit_get_minimum_size();
	resize.sides = get_resize_sides(drag_type);
	resize.uniform = in_motion.is_shift_pressed();
	resize.symmetric = in_motion.is_alt_pressed();

	const Transform2D to_canvas = item->get_screen_transform();
	const Point2 delta = drag_to - drag_from;
	const unsigned int modes = SNAP_NODE_ANCHORS | SNAP_NODE_PARENT | SNAP_OTHER_NODES | SNAP_GRID | SNAP_PIXEL;
	// The low corner snaps last, so its guides are the ones left on screen.
	const Point2 high = snap_point(to_canvas.xform(resize.rect.position + resize.rect.size) + delta, modes, 0, item);
	const Point2 low = snap_point(to_canvas.xform(resize.rect.position) + delta, modes, 0, item);
	resize.pulled_low = to_canvas.affine_inverse().xform(low);
	resize.pulled_high = to_canvas.affine_inverse().xform(high);
	const Rect2 rect = get_resized_rect(resize);

	const Control *control = anchors_mode ? Object::cast_to<Control>(item) : nullptr;
	if (control) {
		const Size2 parent_size = control->get_parent_anchorable_rect().size;
		if (parent_size.x == 0.0 || parent_size.y == 0.0) {
			emit_signal("warning_emitted", TTRC("Can't modify anchor offsets when the parent has a size of 0. Disable the anchors mode in the toolbar."));
			return;
		}
	}

	item->_edit_set_rect(rect);
}

// The side an anchor drag reads on an axis. Dragging all anchors reads the high one.
Side CanvasItemManipulator::_get_anchor_side(int in_axis) const {
	if (in_axis == 0) {
		return drag_type == DRAG_ANCHOR_TOP_LEFT || drag_type == DRAG_ANCHOR_BOTTOM_LEFT ? SIDE_LEFT : SIDE_RIGHT;
	}
	return drag_type == DRAG_ANCHOR_TOP_LEFT || drag_type == DRAG_ANCHOR_TOP_RIGHT ? SIDE_TOP : SIDE_BOTTOM;
}

void CanvasItemManipulator::_move_anchors(bool in_single_axis) {
	Control *control = Object::cast_to<Control>(drag_selection.front());
	const Transform2D to_local = control->get_screen_transform().affine_inverse();

	const Point2 start(control->get_anchor(_get_anchor_side(0)), control->get_anchor(_get_anchor_side(1)));
	const Point2 start_on_canvas = to_local.affine_inverse().xform(anchor_to_position(control, start));
	const unsigned int forced = SNAP_NODE_PARENT | SNAP_NODE_SIDES | SNAP_NODE_CENTER;
	const Point2 snapped = to_local.xform(snap_point(start_on_canvas + (drag_to - drag_from), SNAP_GRID | SNAP_OTHER_NODES, forced, control));
	const Point2 anchor = position_to_anchor(control, snapped).snappedf(0.001);

	const Vector2 travel = to_local.xform(drag_to) - to_local.xform(drag_from);
	const int leading_axis = Math::abs(travel.y) > Math::abs(travel.x) ? 1 : 0;

	for (int axis = 0; axis < 2; axis++) {
		if (in_single_axis && axis != leading_axis) {
			continue;
		}
		if (drag_type == DRAG_ANCHOR_ALL) {
			// Each side pushes the other, so they end up together.
			control->set_anchor(axis == 0 ? SIDE_LEFT : SIDE_TOP, anchor[axis], false, true);
			control->set_anchor(axis == 0 ? SIDE_RIGHT : SIDE_BOTTOM, anchor[axis], false, true);
		} else {
			control->set_anchor(_get_anchor_side(axis), anchor[axis], false, false);
		}
	}
}

Point2 CanvasItemManipulator::_snap_pivot(const Point2 &in_target, const Array &in_exceptions) {
	if (drag_selection.size() == 1) {
		const unsigned int modes = SNAP_NODE_SIDES | SNAP_NODE_CENTER | SNAP_NODE_ANCHORS | SNAP_OTHER_NODES | SNAP_GRID | SNAP_PIXEL;
		return snap_point(in_target, modes, 0, Object::cast_to<Entity2D>(drag_selection.front()));
	}
	return snap_point(in_target, SNAP_OTHER_NODES | SNAP_GRID | SNAP_PIXEL, 0, nullptr, in_exceptions);
}

void CanvasItemManipulator::_set_pivots(const Point2 &in_canvas_position) {
	for (const Variant &entry : drag_selection) {
		CanvasItem *item = Object::cast_to<CanvasItem>(entry);
		item->_edit_set_pivot(item->get_screen_transform().affine_inverse().xform(in_canvas_position));
	}
}

String CanvasItemManipulator::_get_move_label() const {
	if (drag_selection.size() != 1) {
		return vformat(RTR("Move %d CanvasItems"), drag_selection.size());
	}
	const CanvasItem *item = Object::cast_to<CanvasItem>(drag_selection.front());
	return vformat(RTR("Move CanvasItem \"%s\" to (%d, %d)"), item->get_name(), item->_edit_get_position().x, item->_edit_get_position().y);
}

String CanvasItemManipulator::_get_resize_label(const CanvasItem *in_item) const {
	// A planar entity has no size of its own, so a resize scales it.
	if (Object::cast_to<Entity2D>(in_item)) {
		return vformat(RTR("Scale Node2D \"%s\" to (%s, %s)"), in_item->get_name(), Math::snapped(in_item->_edit_get_scale().x, 0.01), Math::snapped(in_item->_edit_get_scale().y, 0.01));
	}
	return vformat(RTR("Resize Control \"%s\" to (%d, %d)"), in_item->get_name(), in_item->_edit_get_rect().size.x, in_item->_edit_get_rect().size.y);
}

String CanvasItemManipulator::_get_scale_label(const CanvasItem *in_item) const {
	if (drag_selection.size() != 1) {
		return vformat(RTR("Scale %d CanvasItems"), drag_selection.size());
	}
	return vformat(RTR("Scale CanvasItem \"%s\" to (%s, %s)"), in_item->get_name(), Math::snapped(in_item->_edit_get_scale().x, 0.01), Math::snapped(in_item->_edit_get_scale().y, 0.01));
}

// The undo step's name for the open drag, or empty when nothing needs recording.
String CanvasItemManipulator::_get_undo_label() const {
	const CanvasItem *item = Object::cast_to<CanvasItem>(drag_selection.front());

	if (is_anchor(drag_type)) {
		return vformat(RTR("Move CanvasItem \"%s\" Anchor"), item->get_name());
	}
	if (is_resize(drag_type)) {
		return _get_resize_label(item);
	}
	if (is_scale(drag_type)) {
		return _get_scale_label(item);
	}
	if (is_move(drag_type)) {
		return _to_canvas(viewport->get_mouse_position()) != drag_from ? _get_move_label() : String();
	}

	switch (drag_type) {
		case DRAG_PIVOT:
			return vformat(RTR("Set CanvasItem \"%s\" Pivot Offset to (%d, %d)"), item->get_name(), item->_edit_get_pivot().x, item->_edit_get_pivot().y);
		case DRAG_ROTATE:
			if (drag_selection.size() != 1) {
				return vformat(RTR("Rotate %d CanvasItems"), drag_selection.size());
			}
			return vformat(RTR("Rotate CanvasItem \"%s\" to %d degrees"), item->get_name(), Math::rad_to_deg(item->_edit_get_rotation()));
		case DRAG_KEY_MOVE:
			return _get_move_label();
		default:
			return String();
	}
}

void CanvasItemManipulator::commit_drag() {
	if (_validate_drag_selection()) {
		if (is_move(drag_type)) {
			RETURN_IF_NULL(viewport);
		}
		const String label = _get_undo_label();
		if (!label.is_empty()) {
			// Pivot and anchor edits never touch bones.
			const bool commits_bones = drag_type != DRAG_PIVOT && !is_anchor(drag_type);
			emit_signal("commit_canvas_state_requested", drag_selection, label, commits_bones);
		}
		if (is_move(drag_type) || is_resize(drag_type) || is_anchor(drag_type)) {
			_clear_snap_targets();
		}
	}

	reset_drag();
	emit_signal("update_canvas_requested");
}

bool CanvasItemManipulator::reset_temp_pivot() {
	const Point2 none(Math::INF, Math::INF);
	if (temp_pivot == none) {
		return false;
	}
	temp_pivot = none;
	return true;
}

void CanvasItemManipulator::center_temp_pivot_on_selection() {
	Array selection;
	get_selection_callback.call(selection);
	if (selection.is_empty()) {
		return;
	}

	Vector2 total;
	for (const Variant &entry : selection) {
		const CanvasItem *item = Object::cast_to<CanvasItem>(entry);
		total += get_parent_screen_xform(item).xform(item->_edit_get_position());
	}
	temp_pivot = total / selection.size();
}

void CanvasItemManipulator::set_shortcut(const ShortcutName in_name_arg, const Ref<Shortcut> &in_shortcut) {
	RETURN_IF_BAD_INDEX(in_name_arg, SHORTCUT_MAX);
	inputs[in_name_arg] = in_shortcut;
}
#endif // DEBUG_ENABLED && TOOLS_ENABLED
