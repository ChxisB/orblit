/**************************************************************************/
/*  canvas_item_editor_draw_selection.cpp                                 */

#include "core/input/input.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/scene/canvas_item_editor_rules.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/style_box_texture.h"
#include "scene/stage/canvas_layer.h"
#include "scene/stage/viewport.h"
#include "scene/ui/container.h"

#include <array>

namespace {

using Corners = std::array<Vector2, 4>;

// Corners of a rectangle after a transform, clockwise from the top left.
Corners rect_corners(const Transform2D &in_xform, const Rect2 &in_rect) {
	return {
		in_xform.xform(in_rect.position),
		in_xform.xform(in_rect.position + Vector2(in_rect.size.x, 0)),
		in_xform.xform(in_rect.position + in_rect.size),
		in_xform.xform(in_rect.position + Vector2(0, in_rect.size.y)),
	};
}

void draw_outline(CanvasItem *in_canvas, const Corners &in_corners, const Color &in_color, real_t in_width) {
	for (size_t i = 0; i < in_corners.size(); i++) {
		in_canvas->draw_line(in_corners[i], in_corners[(i + 1) % in_corners.size()], in_color, in_width);
	}
}

// Handles stay upright and keep their size. Outside local space they also ignore the item's rotation.
Transform2D gizmo_placement(const Transform2D &in_viewport_xform, const Transform2D &in_item_xform, bool in_local_space) {
	const Transform2D upright = in_item_xform.orthonormalized();
	if (in_local_space) {
		return in_viewport_xform * upright;
	}
	return in_viewport_xform * Transform2D(0.0f, upright.get_origin());
}

struct PlacedIcon {
	Ref<Texture2D> icon;
	Transform2D placement;
	Vector2 offset;
	Color modulate = Color(1, 1, 1, 1);
};

void draw_placed_icon(CanvasItem *in_canvas, const PlacedIcon &in_icon) {
	in_canvas->draw_set_transform_matrix(in_icon.placement);
	in_canvas->draw_texture(in_icon.icon, in_icon.offset, in_icon.modulate);
	in_canvas->draw_set_transform_matrix(in_canvas->get_transform());
}

bool is_transform_tool(CanvasItemManipulator::Tool in_tool) {
	return in_tool == CanvasItemManipulator::TOOL_SELECT || in_tool == CanvasItemManipulator::TOOL_MOVE || in_tool == CanvasItemManipulator::TOOL_SCALE || in_tool == CanvasItemManipulator::TOOL_ROTATE || in_tool == CanvasItemManipulator::TOOL_EDIT_PIVOT;
}

// Calls the visitor for every node the editor shows below `in_node`, last child first and the node itself last.
// Instanced scenes stay closed unless they are editable, and hidden branches are skipped.
template <typename Visit>
void visit_shown_nodes(Entity *in_node, const Transform2D &in_parent_xform, const Transform2D &in_canvas_xform, const Visit &in_visit) {
	RETURN_IF_NULL(in_node);

	Entity *scene = EditorNode::get_singleton()->get_edited_scene();
	if (in_node != scene && in_node->get_owner() != scene && !scene->is_editable_instance(in_node->get_owner())) {
		return;
	}
	CanvasItem *item = Object::cast_to<CanvasItem>(in_node);
	if (item && !item->is_visible_in_stage()) {
		return;
	}

	Transform2D parent_xform = in_parent_xform;
	Transform2D canvas_xform = in_canvas_xform;
	if (item && !item->is_set_as_top_level()) {
		parent_xform = parent_xform * item->get_transform();
	} else if (CanvasLayer *layer = Object::cast_to<CanvasLayer>(in_node)) {
		parent_xform = Transform2D();
		canvas_xform = layer->get_transform();
	} else if (Viewport *sub_viewport = Object::cast_to<Viewport>(in_node)) {
		if (!sub_viewport->is_visible_subviewport()) {
			return;
		}
		parent_xform = Transform2D();
		canvas_xform = sub_viewport->get_popup_base_transform();
	}

	for (int i = in_node->get_child_count() - 1; i >= 0; i--) {
		visit_shown_nodes(in_node->get_child(i), parent_xform, canvas_xform, in_visit);
	}
	in_visit(in_node, item, canvas_xform, parent_xform);
}

const Color HELPER_COLOR(0.8, 0.8, 0.8, 0.5);

} // namespace

void CanvasItemEditor::_draw_invisible_nodes_positions(Entity *in_node_arg, const Transform2D &in_parent_xform, const Transform2D &in_canvas_xform) {
	visit_shown_nodes(in_node_arg, in_parent_xform, in_canvas_xform, [this](Entity *, CanvasItem *in_item, const Transform2D &in_canvas, const Transform2D &in_parent) {
		if (!show_position_gizmos || !in_item || in_item->_edit_use_rect()) {
			return;
		}
		// Selected items already show their own marker, unless they are locked.
		if (editor_selection->is_selected(in_item) && !CanvasItemManipulator::is_node_locked(in_item)) {
			return;
		}
		PlacedIcon marker;
		marker.icon = get_editor_theme_icon(CACHED_NAME("EditorPositionUnselected"));
		marker.placement = gizmo_placement(viewport->get_transform(), transform * in_canvas * in_parent * in_item->get_transform().affine_inverse() * in_item->_edit_get_transform(), ci_manipulator->is_local_space_enabled());
		marker.offset = -marker.icon->get_size() / 2;
		marker.modulate = Color(1.0, 1.0, 1.0, 0.5);
		draw_placed_icon(viewport, marker);
	});
}

void CanvasItemEditor::_draw_locks_and_groups(Entity *in_node_arg, const Transform2D &in_parent_xform, const Transform2D &in_canvas_xform) {
	visit_shown_nodes(in_node_arg, in_parent_xform, in_canvas_xform, [this](Entity *in_node, CanvasItem *in_item, const Transform2D &in_canvas, const Transform2D &in_parent) {
		if (!in_item) {
			return;
		}
		// Badges line up to the right of the node's origin.
		const RID canvas_item = viewport->get_canvas_item();
		const Point2 origin = (transform * in_canvas * in_parent).xform(Point2(0, 0));
		real_t shift = 0;
		if (show_lock_gizmos && in_node->has_meta("_edit_lock_")) {
			const Ref<Texture2D> lock = get_editor_theme_icon(CACHED_NAME("LockViewport"));
			lock->draw(canvas_item, origin + Point2(shift, 0));
			shift += lock->get_size().x;
		}
		if (show_group_gizmos && in_item->has_meta("_edit_group_")) {
			get_editor_theme_icon(CACHED_NAME("GroupViewport"))->draw(canvas_item, origin + Point2(shift, 0));
		}
	});
}

struct CanvasItemEditor::AnchorSet {
	real_t values[4]; // Left, top, right and bottom anchor.
	Vector2 corners[4]; // The anchor points, clockwise from the top left.
	Vector2 screen[4]; // The same points on screen.
};

CanvasItemEditor::AnchorSet CanvasItemEditor::_collect_anchors(const Control *in_control, const Transform2D &in_xform) {
	AnchorSet set;
	set.values[0] = in_control->get_anchor(SIDE_LEFT);
	set.values[1] = in_control->get_anchor(SIDE_TOP);
	set.values[2] = in_control->get_anchor(SIDE_RIGHT);
	set.values[3] = in_control->get_anchor(SIDE_BOTTOM);

	set.corners[0] = Vector2(set.values[0], set.values[1]);
	set.corners[1] = Vector2(set.values[2], set.values[1]);
	set.corners[2] = Vector2(set.values[2], set.values[3]);
	set.corners[3] = Vector2(set.values[0], set.values[3]);
	for (int i = 0; i < 4; i++) {
		set.screen[i] = in_xform.xform(_anchor_to_position(in_control, set.corners[i]));
	}
	return set;
}

void CanvasItemEditor::_draw_control_anchors(Control *control) {
	if (ci_manipulator->get_tool() != CanvasItemManipulator::TOOL_SELECT || Object::cast_to<Container>(control->get_parent())) {
		return;
	}

	const AnchorSet anchors = _collect_anchors(control, transform * control->get_screen_transform());
	const RID canvas_item = viewport->get_canvas_item();
	const bool rtl = control->is_layout_rtl();
	for (int i = 0; i < 4; i++) {
		anchor_handle->draw_rect(canvas_item, CanvasItemEditorRules::anchor_handle_rect(i, rtl, anchors.screen[i], anchor_handle->get_size()));
	}
}

// While an anchor is dragged, lines show where all four anchors sit and labels give the shares they cut off.
void CanvasItemEditor::_draw_anchor_drag_guides(const Control *in_control, const AnchorSet &in_anchors, int in_dragged_corner, const Transform2D &in_xform) {
	const Color snapped_color(0.64, 0.93, 0.67, 0.5);
	const real_t *values = in_anchors.values;

	Vector2 box_corners[4];
	for (int i = 0; i < 4; i++) {
		const bool right = i == 1 || i == 2;
		const bool bottom = i >= 2;
		box_corners[i] = in_xform.xform(_anchor_to_position(in_control, Vector2(right ? ANCHOR_END : ANCHOR_BEGIN, bottom ? ANCHOR_END : ANCHOR_BEGIN)));
	}

	Vector2 line_starts[4];
	Vector2 line_ends[4];
	for (int i = 0; i < 4; i++) {
		const real_t share = (i >= 2) ? (real_t)ANCHOR_END - values[i] : values[i];
		line_starts[i] = box_corners[i].lerp(box_corners[(i + 1) % 4], share);
		line_ends[i] = box_corners[(i + 3) % 4].lerp(box_corners[(i + 2) % 4], share);
		const bool snapped = values[i] == 0.0 || values[i] == 0.5 || values[i] == 1.0;
		const bool next_to_dragged = i == in_dragged_corner || (i + 3) % 4 == in_dragged_corner;
		viewport->draw_line(line_starts[i], line_ends[i], snapped ? snapped_color : HELPER_COLOR, next_to_dragged ? 2 : 1);
	}

	const int d = in_dragged_corner;
	const int next = (d + 1) % 4;
	const int previous = (d + 3) % 4;
	const auto from_far_edge = [](bool in_far, real_t in_value) { return in_far ? (real_t)ANCHOR_END - in_value : in_value; };
	const Vector2 *screen = in_anchors.screen;

	real_t share = values[(d + 2) % 4] - values[d];
	_draw_percentage_at_position(d >= 2 ? -share : share, (screen[d] + screen[next]) / 2, (Side)next);
	share = values[previous] - values[next];
	_draw_percentage_at_position(next >= 2 ? -share : share, (screen[d] + screen[previous]) / 2, (Side)d);
	_draw_percentage_at_position(from_far_edge(next >= 2, values[next]), (line_starts[d] + screen[d]) / 2, (Side)d);
	_draw_percentage_at_position(from_far_edge(d >= 2, values[d]), (line_ends[next] + screen[d]) / 2, (Side)next);
}

// Margins and the size of a control while one of its sides or the whole control is dragged.
void CanvasItemEditor::_draw_side_margins(Control *in_control, const Transform2D &in_xform) {
	const CanvasItemManipulator::DragType drag = ci_manipulator->get_drag_type();
	const Transform2D parent_transform = in_xform * in_control->get_transform().affine_inverse();
	const Rect2 parent_rect = in_control->get_parent_anchorable_rect();
	const bool rtl = in_control->is_layout_rtl();

	// The four edges of the control in its parent's space: left, top, right and bottom.
	real_t edge[4];
	edge[1] = in_control->get_anchor(SIDE_TOP) * parent_rect.size.height + in_control->get_offset(SIDE_TOP) + parent_rect.position.y;
	edge[3] = in_control->get_anchor(SIDE_BOTTOM) * parent_rect.size.height + in_control->get_offset(SIDE_BOTTOM) + parent_rect.position.y;
	if (rtl) {
		edge[0] = (parent_rect.size.width - in_control->get_anchor(SIDE_LEFT) * parent_rect.size.width) - in_control->get_offset(SIDE_LEFT) + parent_rect.position.x;
		edge[2] = (parent_rect.size.width - in_control->get_anchor(SIDE_RIGHT) * parent_rect.size.width) - in_control->get_offset(SIDE_RIGHT) + parent_rect.position.x;
	} else {
		edge[0] = in_control->get_anchor(SIDE_LEFT) * parent_rect.size.width + in_control->get_offset(SIDE_LEFT) + parent_rect.position.x;
		edge[2] = in_control->get_anchor(SIDE_RIGHT) * parent_rect.size.width + in_control->get_offset(SIDE_RIGHT) + parent_rect.position.x;
	}

	const real_t along = 0.33; // How far along the side the offset line starts.
	const Point2 left_start(edge[0], Math::lerp(edge[1], edge[3], along));
	const Point2 right_start(edge[2], Math::lerp(edge[3], edge[1], along));
	const real_t left_offset = in_control->get_offset(SIDE_LEFT);
	const real_t right_offset = in_control->get_offset(SIDE_RIGHT);

	// Draws the gap between a side and its anchor, with its value in the middle.
	const auto draw_offset_line = [&](const Point2 &in_start, const Point2 &in_end, real_t in_value, Side in_label_side) {
		_draw_margin_at_position(in_value, parent_transform.xform((in_start + in_end) / 2), in_label_side);
		viewport->draw_line(parent_transform.xform(in_start), parent_transform.xform(in_end), HELPER_COLOR, Math::round(EDSCALE));
	};
	const auto draw_width = [&]() {
		_draw_margin_at_position(in_control->get_size().width, parent_transform.xform(Vector2((edge[0] + edge[2]) / 2, edge[3])) + Vector2(0, 5), SIDE_BOTTOM);
	};

	using CanvasItemEditorRules::drag_changes_side;
	const bool moving = drag == CanvasItemManipulator::DRAG_MOVE;
	if (drag_changes_side(drag, SIDE_LEFT)) {
		draw_width();
	}
	if (drag_changes_side(drag, SIDE_LEFT) || moving) {
		if (rtl) {
			draw_offset_line(right_start, right_start + Vector2(right_offset, 0), right_offset, SIDE_BOTTOM);
		} else {
			draw_offset_line(left_start, left_start - Vector2(left_offset, 0), left_offset, SIDE_TOP);
		}
	}

	if (drag_changes_side(drag, SIDE_RIGHT)) {
		draw_width();
	}
	if (drag_changes_side(drag, SIDE_RIGHT) || moving) {
		if (rtl) {
			draw_offset_line(left_start, left_start + Vector2(left_offset, 0), left_offset, SIDE_TOP);
		} else {
			draw_offset_line(right_start, right_start - Vector2(right_offset, 0), right_offset, SIDE_BOTTOM);
		}
	}

	if (drag_changes_side(drag, SIDE_TOP)) {
		_draw_margin_at_position(in_control->get_size().height, parent_transform.xform(Vector2(edge[2], (edge[1] + edge[3]) / 2)) + Vector2(5, 0), SIDE_RIGHT);
	}
	if (drag_changes_side(drag, SIDE_TOP) || moving) {
		const Point2 start(Math::lerp(edge[0], edge[2], along), edge[1]);
		draw_offset_line(start, start - Vector2(0, in_control->get_offset(SIDE_TOP)), in_control->get_offset(SIDE_TOP), SIDE_LEFT);
	}

	if (drag_changes_side(drag, SIDE_BOTTOM)) {
		// The five pixel nudge is applied before the transform here, unlike the top label.
		_draw_margin_at_position(in_control->get_size().height, parent_transform.xform(Vector2(edge[2], (edge[1] + edge[3]) / 2) + Vector2(5, 0)), SIDE_RIGHT);
	}
	if (drag_changes_side(drag, SIDE_BOTTOM) || moving) {
		const Point2 start(Math::lerp(edge[2], edge[0], along), edge[3]);
		draw_offset_line(start, start - Vector2(0, in_control->get_offset(SIDE_BOTTOM)), in_control->get_offset(SIDE_BOTTOM), SIDE_RIGHT);
	}

	// A rotated or scaled control also shows where its unrotated box lies.
	const bool transformed = in_control->get_rotation() != 0.0 || in_control->get_scale() != Vector2(1, 1);
	if (CanvasItemEditorRules::drag_moves_or_resizes(drag) && transformed) {
		const Rect2 ghost = Rect2(Vector2(edge[0], edge[1]), in_control->get_size());
		viewport->draw_rect(parent_transform.xform(ghost), HELPER_COLOR, false, Math::round(EDSCALE));
	}
}

void CanvasItemEditor::_draw_control_helpers(Control *control) {
	if (ci_manipulator->get_tool() != CanvasItemManipulator::TOOL_SELECT || !show_helpers || Object::cast_to<Container>(control->get_parent())) {
		return;
	}

	const Transform2D xform = transform * control->get_screen_transform();
	const AnchorSet anchors = _collect_anchors(control, xform);
	const int dragged_corner = CanvasItemEditorRules::dragged_anchor_corner(ci_manipulator->get_drag_type());
	if (dragged_corner >= 0) {
		_draw_anchor_drag_guides(control, anchors, dragged_corner, xform);
	}
	_draw_side_margins(control, xform);
}

// The outline an item had when the drag began, so the move can be judged against it.
void CanvasItemEditor::_draw_pre_drag_outline(CanvasItem *in_item) {
	if (!show_helpers || !CanvasItemEditorRules::drag_moves_resizes_or_rotates(ci_manipulator->get_drag_type())) {
		return;
	}
	const CanvasItemEditorSelectedItem *saved = editor_selection->get_node_editor_data<CanvasItemEditorSelectedItem>(in_item);
	const Transform2D old_xform = transform * saved->pre_drag_xform;
	if (in_item->_edit_use_rect()) {
		draw_outline(viewport, rect_corners(old_xform, saved->pre_drag_rect), Color(0.4, 0.6, 1, 0.7), Math::round(2 * EDSCALE));
		return;
	}
	const Ref<Texture2D> icon = get_editor_theme_icon(CACHED_NAME("EditorPositionPrevious"));
	viewport->draw_texture(icon, (old_xform.xform(Point2()) - (icon->get_size() / 2)).floor());
}

// A rectangle for rect items, a position cross for the rest.
void CanvasItemEditor::_draw_item_marker(CanvasItem *in_item, const Transform2D &in_xform) {
	if (in_item->_edit_use_rect()) {
		const Color color = in_item->has_meta("_edit_lock_") ? locked_selection_rectangle_color : selection_rectangle_color;
		draw_outline(viewport, rect_corners(in_xform, in_item->_edit_get_rect()), color, Math::round(2 * EDSCALE));
		return;
	}
	PlacedIcon cross;
	cross.icon = get_editor_theme_icon(CACHED_NAME("EditorPosition"));
	cross.placement = gizmo_placement(viewport->get_transform(), in_xform * in_item->get_transform().affine_inverse() * in_item->_edit_get_transform(), ci_manipulator->is_local_space_enabled());
	cross.offset = -(cross.icon->get_size() / 2);
	draw_placed_icon(viewport, cross);
}

void CanvasItemEditor::_draw_item_handles(CanvasItem *in_item, const Transform2D &in_xform) {
	if (in_item->_edit_use_pivot()) {
		PlacedIcon pivot;
		pivot.icon = get_editor_theme_icon(CACHED_NAME("EditorPivot"));
		pivot.placement = gizmo_placement(viewport->get_transform(), in_xform * in_item->get_transform().affine_inverse() * in_item->_edit_get_transform(), ci_manipulator->is_local_space_enabled());
		pivot.offset = -(pivot.icon->get_size() / 2).floor();
		draw_placed_icon(viewport, pivot);
	}

	Control *control = Object::cast_to<Control>(in_item);
	if (control && ci_manipulator->is_node_movable(control)) {
		_draw_control_anchors(control);
		_draw_control_helpers(control);
	}

	if (ci_manipulator->get_tool() == CanvasItemManipulator::TOOL_SELECT && in_item->_edit_use_rect() && ci_manipulator->is_node_movable(in_item)) {
		_draw_resize_handles(in_item, in_xform);
	}
}

// One handle on each corner, pushed outward along the corner's bisector, and one in the middle of each side.
void CanvasItemEditor::_draw_resize_handles(CanvasItem *in_item, const Transform2D &in_xform) {
	const Corners corners = rect_corners(in_xform, in_item->_edit_get_rect());
	const RID canvas_item = viewport->get_canvas_item();
	const Size2 handle = select_handle->get_size();
	for (size_t i = 0; i < corners.size(); i++) {
		const Vector2 &corner = corners[i];
		const Vector2 &before = corners[(i + 3) % 4];
		const Vector2 &after = corners[(i + 1) % 4];

		const Vector2 outward = ((corner - before).normalized() + (corner - after).normalized()).normalized() * (Math::SQRT2 * (handle.width / 2));
		select_handle->draw(canvas_item, (corner + outward - (handle / 2)).floor());

		const Vector2 side_middle = (corner + after) / 2 + (after - corner).orthogonal().normalized() * (handle.width / 2);
		select_handle->draw(canvas_item, (side_middle - (handle / 2)).floor());
	}
}

void CanvasItemEditor::_draw_move_handles(CanvasItem *in_item, const Transform2D &in_xform) {
	const Transform2D placement = gizmo_placement(viewport->get_transform(), in_xform * in_item->get_transform().affine_inverse() * in_item->_edit_get_transform(), ci_manipulator->is_local_space_enabled());
	const Color x_color = get_theme_color(CACHED_NAME("axis_x_color"), EditorStringName(Editor));
	const Color y_color = get_theme_color(CACHED_NAME("axis_y_color"), EditorStringName(Editor));
	const real_t reach = CanvasItemManipulator::GIZMO_HANDLE_DISTANCE;

	viewport->draw_set_transform_matrix(placement);
	const Vector<Point2> x_arrow = {
		Vector2(reach * EDSCALE, 5 * EDSCALE),
		Vector2(reach * EDSCALE, -5 * EDSCALE),
		Vector2((reach + 10) * EDSCALE, 0)
	};
	viewport->draw_colored_polygon(x_arrow, x_color);
	viewport->draw_line(Point2(), Point2(reach * EDSCALE, 0), x_color, Math::round(EDSCALE));

	const Vector<Point2> y_arrow = {
		Vector2(5 * EDSCALE, reach * EDSCALE),
		Vector2(-5 * EDSCALE, reach * EDSCALE),
		Vector2(0, (reach + 10) * EDSCALE)
	};
	viewport->draw_colored_polygon(y_arrow, y_color);
	viewport->draw_line(Point2(), Point2(0, reach * EDSCALE), y_color, Math::round(EDSCALE));
	viewport->draw_set_transform_matrix(viewport->get_transform());
}

void CanvasItemEditor::_draw_scale_handles(CanvasItem *in_item, const Transform2D &in_xform) {
	// While a temporary pivot is set the handles sit on it.
	const Point2 temp_pivot = ci_manipulator->get_temp_pivot();
	const bool pivot_is_set = !Math::is_inf(temp_pivot.x) || !Math::is_inf(temp_pivot.y);
	const Transform2D edit_transform = pivot_is_set ? Transform2D(in_item->_edit_get_rotation(), temp_pivot) : in_item->_edit_get_transform();
	const Transform2D placement = gizmo_placement(viewport->get_transform(), in_xform * in_item->get_transform().affine_inverse() * edit_transform, ci_manipulator->is_local_space_enabled());

	// A drag along one axis stretches that handle, and both with Shift held.
	Size2 reach = Size2(CanvasItemManipulator::GIZMO_HANDLE_DISTANCE, CanvasItemManipulator::GIZMO_HANDLE_DISTANCE);
	const bool uniform = Input::get_singleton()->is_key_pressed(Key::SHIFT);
	const Transform2D from_placement = placement.affine_inverse();
	const Point2 drag_offset = (from_placement.xform(ci_manipulator->get_drag_to()) - from_placement.xform(ci_manipulator->get_drag_from())) * zoom;
	const CanvasItemManipulator::DragType drag = ci_manipulator->get_drag_type();
	if (drag == CanvasItemManipulator::DRAG_SCALE_X) {
		reach.x += drag_offset.x;
		if (uniform) {
			reach.y += drag_offset.x;
		}
	} else if (drag == CanvasItemManipulator::DRAG_SCALE_Y) {
		reach.y += drag_offset.y;
		if (uniform) {
			reach.x += drag_offset.y;
		}
	}

	const Color x_color = get_theme_color(CACHED_NAME("axis_x_color"), EditorStringName(Editor));
	const Color y_color = get_theme_color(CACHED_NAME("axis_y_color"), EditorStringName(Editor));
	viewport->draw_set_transform_matrix(placement);
	viewport->draw_rect(Rect2(reach.x * EDSCALE, -5 * EDSCALE, 10 * EDSCALE, 10 * EDSCALE), x_color);
	viewport->draw_line(Point2(), Point2(reach.x * EDSCALE, 0), x_color, Math::round(EDSCALE));
	viewport->draw_rect(Rect2(-5 * EDSCALE, reach.y * EDSCALE, 10 * EDSCALE, 10 * EDSCALE), y_color);
	viewport->draw_line(Point2(), Point2(0, reach.y * EDSCALE), y_color, Math::round(EDSCALE));
	viewport->draw_set_transform_matrix(viewport->get_transform());
}

// The box of a box selection, the line of a rotation and the pivot that is being placed.
void CanvasItemEditor::_draw_drag_overlays() {
	const CanvasItemManipulator::DragType drag = ci_manipulator->get_drag_type();
	if (drag == CanvasItemManipulator::DRAG_BOX_SELECTION) {
		viewport->draw_rect(box_selection_rect, get_theme_color(CACHED_NAME("box_selection_fill_color"), EditorStringName(Editor)));
		viewport->draw_rect(box_selection_rect, get_theme_color(CACHED_NAME("box_selection_stroke_color"), EditorStringName(Editor)), false, Math::round(EDSCALE));
	}

	const Color accent = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	if (drag == CanvasItemManipulator::DRAG_ROTATE) {
		viewport->draw_line(transform.xform(ci_manipulator->get_drag_rotation_center()), transform.xform(ci_manipulator->get_drag_to()), accent * Color(1, 1, 1, 0.6), Math::round(2 * EDSCALE));
	}

	const Point2 temp_pivot = ci_manipulator->get_temp_pivot();
	if (!Math::is_inf(temp_pivot.x) || !Math::is_inf(temp_pivot.y)) {
		const Ref<Texture2D> pivot_icon = get_editor_theme_icon(CACHED_NAME("EditorPivot"));
		viewport->draw_texture(pivot_icon, (temp_pivot - view_offset) * zoom - (pivot_icon->get_size() / 2).floor(), accent);
	}
}

void CanvasItemEditor::_draw_selection() {
	const List<CanvasItem *> selection = _get_edited_canvas_items(true, false);
	const CanvasItemManipulator::Tool tool = ci_manipulator->get_tool();
	const bool transform_tool = is_transform_tool(tool);
	const bool single = selection.size() == 1;

	List<CanvasItem *> movable;
	for (CanvasItem *item : selection) {
		_draw_pre_drag_outline(item);
		const Transform2D xform = transform * item->get_screen_transform();
		_draw_item_marker(item, xform);
		if (single && !item->has_meta("_edit_lock_") && transform_tool) {
			_draw_item_handles(item, xform);
		}
		if (ci_manipulator->is_node_movable(item)) {
			movable.push_back(item);
		}
	}

	if (!movable.is_empty() && transform_tool && ci_manipulator->is_showing_transformation_gizmos()) {
		CanvasItem *first = movable.front()->get();
		const Transform2D xform = transform * first->get_screen_transform();
		const bool ctrl = Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL);
		const bool alt = Input::get_singleton()->is_key_pressed(Key::ALT);
		const CanvasItemManipulator::DragType drag = ci_manipulator->get_drag_type();
		if ((tool == CanvasItemManipulator::TOOL_SELECT && alt && !ctrl) || tool == CanvasItemManipulator::TOOL_MOVE) {
			_draw_move_handles(first, xform);
		}
		if ((tool == CanvasItemManipulator::TOOL_SELECT && alt && ctrl) || tool == CanvasItemManipulator::TOOL_SCALE || drag == CanvasItemManipulator::DRAG_SCALE_X || drag == CanvasItemManipulator::DRAG_SCALE_Y) {
			_draw_scale_handles(first, xform);
		}
	}
	_draw_drag_overlays();
}
