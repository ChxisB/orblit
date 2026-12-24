/**************************************************************************/
/*  runtime_entity_select_overlay.cpp                                     */

#ifdef DEBUG_ENABLED

#include "core/input/input.h"
#include "scene/debugger/runtime_entity_select.h"
#include "scene/debugger/selection_geometry.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/control.h"
#include "systems/rendering/rendering_system.h"

#ifdef TOOLS_ENABLED
#include "scene/resources/texture.h"
#endif

#ifndef PHYSICS_PLANAR_DISABLED
#include "scene/planar/physics/collision_shape_planar.h"
#endif

// Nodes with no rect of their own get a small square, or their shape's bounds.
static Rect2 _runtime_select_outline_rect(const CanvasItem *in_ci) {
	if (in_ci->_edit_use_rect()) {
		return in_ci->_edit_get_rect();
	}
#ifndef PHYSICS_PLANAR_DISABLED
	const CollisionShape2D *collision_shape = Object::cast_to<CollisionShape2D>(in_ci);
	if (collision_shape) {
		const Ref<Shape2D> shape = collision_shape->get_shape();
		if (shape.is_valid()) {
			return shape->get_rect();
		}
	}
#endif // PHYSICS_PLANAR_DISABLED
	return Rect2(Vector2(), Vector2(10, 10));
}

#ifdef TOOLS_ENABLED
static bool _runtime_select_has_pivot(const Point2 &in_temp_pivot) {
	return !Math::is_inf(in_temp_pivot.x) && !Math::is_inf(in_temp_pivot.y);
}

// Where to draw a handle: rotated with the node only in local space.
static Transform2D _runtime_select_handle_transform(const CanvasItem *in_ci, const Transform2D &in_canvas_xform, const Transform2D &in_edit_xform, bool in_local_space) {
	const Transform2D unscaled = (in_canvas_xform * in_ci->get_transform().affine_inverse() * in_edit_xform).orthonormalized();
	return in_local_space ? unscaled : Transform2D(0.0f, unscaled.get_origin());
}
#endif // TOOLS_ENABLED

void RuntimeEntitySelect::_update_selection() {
	const bool lost_nodes = _drop_freed_nodes();

	RenderingSystem *rs = RS::get_singleton();
	rs->canvas_item_clear(srect_ci);
	rs->canvas_item_set_visible(srect_ci, selection_visible);

	for (const KeyValue<ObjectID, Dictionary> &kv : selected_ci_nodes) {
		CanvasItem *ci = ObjectRegistry::get_instance<CanvasItem>(kv.key);
		if (ci->is_inside_stage() && ci->is_visible_in_stage()) {
			_draw_ci_marks(ci);
		}
	}
#ifdef TOOLS_ENABLED
	if (node_select_type == NODE_TYPE_2D && !selected_ci_nodes.is_empty()) {
		_draw_2d_selection_overlay();
	}
#endif
#ifndef SPATIAL_DISABLED
	_update_selection_boxes();
#endif

	// The editor has to drop the nodes that are gone.
	if (lost_nodes) {
		_report_selection();
	}
}

void RuntimeEntitySelect::_draw_ci_marks(CanvasItem *in_ci) {
	const Transform2D xform = in_ci->get_global_transform_with_canvas();
	const bool locked = CanvasItemManipulator::is_node_locked(in_ci);
#ifdef TOOLS_ENABLED
	// Handles only make sense around a single node.
	if (selected_ci_nodes.size() == 1 && node_select_type == NODE_TYPE_2D) {
		_draw_edit_handles(in_ci, xform, locked);
	}
#endif
	_draw_outline(in_ci, xform, locked);
}

void RuntimeEntitySelect::_draw_outline(const CanvasItem *in_ci, const Transform2D &in_xform, bool in_locked) {
	const SelectionGeometry::Quad quad = SelectionGeometry::rect_quad(_runtime_select_outline_rect(in_ci)).transformed(in_xform);
	const Color color = in_locked ? srect_locked_color : srect_color;
	RenderingSystem *rs = RS::get_singleton();
	for (int i = 0; i < 4; i++) {
		rs->canvas_item_add_line(srect_ci, quad.corners[i], quad.corners[(i + 1) % 4], color, sel_2d_scale);
	}
}

#ifdef TOOLS_ENABLED
void RuntimeEntitySelect::_draw_edit_handles(CanvasItem *in_ci, const Transform2D &in_xform, bool in_locked) {
	const CanvasItemManipulator::Tool tool = ci_manipulator->get_tool();
	const bool transform_tool = tool == CanvasItemManipulator::TOOL_SELECT ||
			tool == CanvasItemManipulator::TOOL_MOVE ||
			tool == CanvasItemManipulator::TOOL_SCALE ||
			tool == CanvasItemManipulator::TOOL_ROTATE ||
			tool == CanvasItemManipulator::TOOL_EDIT_PIVOT;
	if (transform_tool && !in_locked && in_ci->_edit_use_pivot()) {
		_draw_pivot(in_ci, in_xform);
	}
	if (tool != CanvasItemManipulator::TOOL_SELECT) {
		return;
	}

	Control *control = Object::cast_to<Control>(in_ci);
	if (control && ci_manipulator->is_node_movable(in_ci)) {
		_draw_anchor_handles(control, in_xform);
	}
	if (in_ci->_edit_use_rect() && ci_manipulator->is_node_movable(in_ci)) {
		_draw_resize_handles(in_ci->_edit_get_rect(), in_xform);
	}
}

void RuntimeEntitySelect::_draw_pivot(const CanvasItem *in_ci, const Transform2D &in_xform) {
	const Transform2D handle_xform = _runtime_select_handle_transform(in_ci, in_xform, in_ci->_edit_get_transform(), ci_manipulator->is_local_space_enabled());
	const Size2 size = pivot_icon->get_size() * scale;
	const Rect2 rect(handle_xform.get_origin() - (size / 2.0).floor(), size);
	RS::get_singleton()->canvas_item_add_texture_rect(srect_ci, rect, pivot_icon->get_rid());
}

void RuntimeEntitySelect::_draw_anchor_handles(Control *in_control, const Transform2D &in_xform) {
	const real_t left = in_control->get_anchor(SIDE_LEFT);
	const real_t top = in_control->get_anchor(SIDE_TOP);
	const real_t right = in_control->get_anchor(SIDE_RIGHT);
	const real_t bottom = in_control->get_anchor(SIDE_BOTTOM);
	const Vector2 anchors[4] = { Vector2(left, top), Vector2(right, top), Vector2(right, bottom), Vector2(left, bottom) };

	const Size2 size = CanvasItemManipulator::ANCHOR_HANDLE_SIZE * scale;
	const bool rtl = in_control->is_layout_rtl();
	for (int i = 0; i < 4; i++) {
		const Point2 anchor = in_xform.xform(CanvasItemManipulator::anchor_to_position(in_control, anchors[i]));
		RS::get_singleton()->canvas_item_add_texture_rect(srect_ci, SelectionGeometry::anchor_handle(anchor, i, rtl, size), anchor_icon->get_rid());
	}
}

void RuntimeEntitySelect::_draw_resize_handles(const Rect2 &in_rect, const Transform2D &in_xform) {
	const Size2 size = Size2(CanvasItemManipulator::RESIZE_HANDLE_DIAMETER, CanvasItemManipulator::RESIZE_HANDLE_DIAMETER) * scale;
	const SelectionGeometry::Quad quad = SelectionGeometry::rect_quad(in_rect).transformed(in_xform);
	for (const Rect2 &handle : SelectionGeometry::resize_handles(quad, size).rects) {
		RS::get_singleton()->canvas_item_add_texture_rect(srect_ci, handle, resize_icon->get_rid());
	}
}

CanvasItem *RuntimeEntitySelect::_first_movable_ci() const {
	for (const KeyValue<ObjectID, Dictionary> &kv : selected_ci_nodes) {
		CanvasItem *ci = ObjectRegistry::get_instance<CanvasItem>(kv.key);
		if (ci_manipulator->is_node_movable(ci)) {
			return ci;
		}
	}
	return nullptr;
}

// What belongs to the selection as a whole: gizmos, rotation line and temporary pivot.
void RuntimeEntitySelect::_draw_2d_selection_overlay() {
	const Point2 temp_pivot = ci_manipulator->get_temp_pivot();
	if (ci_manipulator->is_showing_transformation_gizmos()) {
		const CanvasItem *ci = _first_movable_ci();
		if (ci && ci->is_visible_in_stage()) {
			_draw_gizmos(ci, temp_pivot);
		}
	}

	// The rest is in window coordinates, which an embedded game offsets.
	RenderingSystem *rs = RS::get_singleton();
	rs->canvas_item_add_set_transform(srect_ci, Stage::get_singleton()->get_root()->get_popup_base_transform().affine_inverse());

	if (ci_manipulator->get_drag_type() == CanvasItemManipulator::DRAG_ROTATE) {
		rs->canvas_item_add_line(srect_ci, ci_manipulator->get_drag_rotation_center(), ci_manipulator->get_drag_to(), accent_color * Color(1, 1, 1, 0.6), 2 * scale);
	}
	if (_runtime_select_has_pivot(temp_pivot)) {
		const Size2 size = pivot_icon->get_size() * scale;
		const Rect2 rect(((temp_pivot - view_2d_offset) * view_2d_zoom - (size / 2.0)).floor(), size);
		rs->canvas_item_add_texture_rect(srect_ci, rect, pivot_icon->get_rid(), false, accent_color);
	}

	rs->canvas_item_add_set_transform(srect_ci, Transform2D());
}

void RuntimeEntitySelect::_draw_gizmos(const CanvasItem *in_ci, const Point2 &in_temp_pivot) {
	// The modifier keys decide which handles show.
	const InputEnabledScope input_enabled;
	const Input *input = Input::get_singleton();
	const bool is_ctrl = input->is_key_pressed(Key::CMD_OR_CTRL);
	const bool is_alt = input->is_key_pressed(Key::ALT);
	const CanvasItemManipulator::Tool tool = ci_manipulator->get_tool();
	const bool is_select = tool == CanvasItemManipulator::TOOL_SELECT;
	const bool is_moving = tool == CanvasItemManipulator::TOOL_MOVE || (is_select && is_alt && !is_ctrl);

	// Moving ignores the temporary pivot, which only rotation and scale turn about.
	const bool about_pivot = !is_moving && _runtime_select_has_pivot(in_temp_pivot);
	const Transform2D edit_xform = about_pivot ? Transform2D(in_ci->_edit_get_rotation(), in_temp_pivot) : in_ci->_edit_get_transform();
	const Transform2D handle_xform = _runtime_select_handle_transform(in_ci, in_ci->get_global_transform_with_canvas(), edit_xform, ci_manipulator->is_local_space_enabled());
	RS::get_singleton()->canvas_item_add_set_transform(srect_ci, handle_xform);

	if (is_moving) {
		_draw_move_handles();
	}

	const CanvasItemManipulator::DragType drag = ci_manipulator->get_drag_type();
	const bool scale_dragged = drag == CanvasItemManipulator::DRAG_SCALE_X || drag == CanvasItemManipulator::DRAG_SCALE_Y;
	if (scale_dragged || tool == CanvasItemManipulator::TOOL_SCALE || (is_select && is_alt && is_ctrl)) {
		_draw_scale_handles(handle_xform);
	}
}

// An arrow along each axis.
void RuntimeEntitySelect::_draw_move_handles() {
	const Rect2 x_tip = CanvasItemManipulator::GIZMO_HANDLE_X_RECT;
	const Rect2 y_tip = CanvasItemManipulator::GIZMO_HANDLE_Y_RECT;
	const real_t reach = CanvasItemManipulator::GIZMO_HANDLE_DISTANCE;
	RenderingSystem *rs = RS::get_singleton();

	const Vector<Point2> x_arrow = {
		Point2(x_tip.position.x, x_tip.size.height / 2.0),
		Point2(x_tip.position.x, -x_tip.size.height / 2.0),
		Point2(x_tip.position.x + x_tip.size.width, 0),
	};
	const Vector<Color> x_colors = { axis_x_color };
	rs->canvas_item_add_polygon(srect_ci, x_arrow, x_colors);
	rs->canvas_item_add_line(srect_ci, Point2(), Point2(reach, 0), axis_x_color, scale);

	const Vector<Point2> y_arrow = {
		Point2(y_tip.size.width / 2.0, y_tip.position.y),
		Point2(-y_tip.size.width / 2.0, y_tip.position.y),
		Point2(0, y_tip.position.y + y_tip.size.height),
	};
	const Vector<Color> y_colors = { axis_y_color };
	rs->canvas_item_add_polygon(srect_ci, y_arrow, y_colors);
	rs->canvas_item_add_line(srect_ci, Point2(), Point2(0, reach), axis_y_color, scale);
}

// A square on a stalk along each axis. The dragged one follows the pointer.
void RuntimeEntitySelect::_draw_scale_handles(const Transform2D &in_handle_xform) {
	const Transform2D to_handle = in_handle_xform.affine_inverse();
	const Point2 offset = to_handle.xform(ci_manipulator->get_drag_to()) - to_handle.xform(ci_manipulator->get_drag_from());

	Vector2 pulled;
	const CanvasItemManipulator::DragType drag = ci_manipulator->get_drag_type();
	if (drag == CanvasItemManipulator::DRAG_SCALE_X) {
		pulled.x = offset.x;
	} else if (drag == CanvasItemManipulator::DRAG_SCALE_Y) {
		pulled.y = offset.y;
	}
	// Uniform scaling takes the other handle along.
	if (Input::get_singleton()->is_key_pressed(Key::SHIFT)) {
		pulled = Vector2(pulled.x + pulled.y, pulled.x + pulled.y);
	}
	const real_t rest = CanvasItemManipulator::GIZMO_HANDLE_DISTANCE;
	const Vector2 reach = Vector2(rest, rest) + pulled;

	const Rect2 x_box = CanvasItemManipulator::GIZMO_HANDLE_X_RECT;
	const Rect2 y_box = CanvasItemManipulator::GIZMO_HANDLE_Y_RECT;
	RenderingSystem *rs = RS::get_singleton();
	rs->canvas_item_add_rect(srect_ci, Rect2(Point2(reach.x, x_box.position.y), x_box.size), axis_x_color);
	rs->canvas_item_add_line(srect_ci, Point2(), Point2(reach.x, 0), axis_x_color, scale);
	rs->canvas_item_add_rect(srect_ci, Rect2(Point2(y_box.position.x, reach.y), y_box.size), axis_y_color);
	rs->canvas_item_add_line(srect_ci, Point2(), Point2(0, reach.y), axis_y_color, scale);
}
#endif // TOOLS_ENABLED

#endif // DEBUG_ENABLED
