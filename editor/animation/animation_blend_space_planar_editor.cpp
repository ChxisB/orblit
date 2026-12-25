/**************************************************************************/
/*  animation_blend_space_planar_editor.cpp                               */

#include "animation_blend_space_planar_editor.h"

#include "core/math/delaunay_planar.h"
#include "core/math/geometry_planar.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/stage/timer.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/grid_container.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/option_button.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/separator.h"
#include "scene/ui/spin_box.h"

using namespace BlendSpaceEditing;

AnimationNodeBlendSpace2DEditor *AnimationNodeBlendSpace2DEditor::singleton = nullptr;

bool AnimationNodeBlendSpace2DEditor::can_edit(const Ref<AnimationNode> &p_node) {
	return Object::cast_to<AnimationNodeBlendSpace2D>(p_node.ptr()) != nullptr;
}

void AnimationNodeBlendSpace2DEditor::_blend_space_changed() {
	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace2DEditor::edit(const Ref<AnimationNode> &p_node) {
	const Callable redraw_callback = member_callable(this, &AnimationNodeBlendSpace2DEditor::_blend_space_changed);
	if (blend_space.is_valid()) {
		blend_space->disconnect("triangles_updated", redraw_callback);
	}
	blend_space = p_node;
	read_only = false;

	if (blend_space.is_valid()) {
		read_only = EditorNode::get_singleton()->is_resource_read_only(blend_space);
		blend_space->connect("triangles_updated", redraw_callback);
		_update_space();
	}
	_apply_read_only();
}

void AnimationNodeBlendSpace2DEditor::_apply_read_only() {
	tool_create->set_disabled(read_only);
	tool_triangle->set_disabled(read_only);
	auto_triangles->set_disabled(read_only);
	for (SpinBox *box : { max_x_value, min_x_value, max_y_value, min_y_value, edit_x, edit_y, point_row.index }) {
		box->set_editable(!read_only);
	}
	label_x->set_editable(!read_only);
	label_y->set_editable(!read_only);
	mix.set_read_only(read_only);
}

StringName AnimationNodeBlendSpace2DEditor::get_blend_position_path() const {
	return AnimationTreeEditor::get_singleton()->get_base_path() + "blend_position";
}

View2D AnimationNodeBlendSpace2DEditor::_view() const {
	const float margin = POINT_MARGIN * EDSCALE;
	View2D view;
	view.margin = Vector2(margin, margin);
	view.size = surface.canvas->get_size() - view.margin * 2;
	view.min = blend_space->get_min_space();
	view.max = blend_space->get_max_space();
	return view;
}

Bounds2D AnimationNodeBlendSpace2DEditor::_bounds() const {
	Bounds2D bounds;
	bounds.min = blend_space->get_min_space();
	bounds.max = blend_space->get_max_space();
	bounds.step = blend_space->get_snap();
	bounds.snapping = snap->is_pressed();
	return bounds;
}

void AnimationNodeBlendSpace2DEditor::_blend_space_gui_input(const Ref<InputEvent> &p_event) {
	AnimationTree *tree = AnimationTreeEditor::get_singleton()->get_animation_tree();
	if (!tree) {
		return;
	}

	const Ref<InputEventKey> key = p_event;
	if (key.is_valid() && key->is_pressed() && !key->is_echo()) {
		_key_pressed(key->get_keycode());
	}

	const Ref<InputEventMouseButton> button = p_event;
	if (button.is_valid()) {
		if (button->is_pressed()) {
			_mouse_pressed(button, tree);
		} else if (button->get_button_index() == MouseButton::LEFT) {
			_mouse_released(button->get_position());
		}
	}

	const Ref<InputEventMouseMotion> motion = p_event;
	if (motion.is_valid()) {
		_mouse_moved(motion, tree);
	}
}

void AnimationNodeBlendSpace2DEditor::_key_pressed(Key p_key) {
	if (p_key == Key::ESCAPE && name_editor.point != -1) {
		_cancel_inline_edit();
		accept_event();
		return;
	}

	const bool has_selection = selected_point != -1 || selected_triangle != -1;
	if (p_key == Key::KEY_DELETE && tool_select->is_pressed() && has_selection) {
		if (!read_only) {
			_erase_selected();
		}
		accept_event();
	}
}

void AnimationNodeBlendSpace2DEditor::_mouse_pressed(const Ref<InputEventMouseButton> &p_button, AnimationTree *p_tree) {
	const MouseButton index = p_button->get_button_index();
	const bool left = index == MouseButton::LEFT;
	if ((index == MouseButton::RIGHT && tool_select->is_pressed()) || (left && tool_create->is_pressed())) {
		_open_add_menu(p_button->get_position(), p_tree);
	} else if (left) {
		_left_pressed(p_button, p_tree);
	} else if (index == MouseButton::WHEEL_UP) {
		_wheel_over_point(p_button->get_position(), 1);
	} else if (index == MouseButton::WHEEL_DOWN) {
		_wheel_over_point(p_button->get_position(), -1);
	}
}

void AnimationNodeBlendSpace2DEditor::_left_pressed(const Ref<InputEventMouseButton> &p_button, AnimationTree *p_tree) {
	const bool selecting = tool_select->is_pressed();
	const bool shift = p_button->is_shift_pressed();
	if (selecting && !shift && !p_button->is_command_or_control_pressed()) {
		_click_select(p_button);
	} else if (tool_triangle->is_pressed()) {
		_click_triangle_corner(p_button->get_position());
	} else if (!dragging_selected_attempt && ((selecting && shift) || tool_blend->is_pressed())) {
		_move_blend_position(p_button->get_position(), p_tree);
		dragging_blend_position = true;
	}
}

void AnimationNodeBlendSpace2DEditor::_move_blend_position(const Vector2 &p_position, AnimationTree *p_tree) {
	p_tree->set(get_blend_position_path(), _view().to_value(p_position));
	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace2DEditor::_open_add_menu(const Vector2 &p_position, AnimationTree *p_tree) {
	if (read_only) {
		return;
	}
	add_menu.popup(p_tree, get_editor_theme_icon(CACHED_NAME("Animation")), surface.canvas->get_screen_position() + p_position);

	add_point_pos = _view().to_value(p_position);
	if (snap->is_pressed()) {
		add_point_pos = add_point_pos.snapped(blend_space->get_snap());
	}
}

int AnimationNodeBlendSpace2DEditor::_point_at(const Vector2 &p_position) const {
	for (int i = 0; i < points.size(); i++) {
		if (points[i].distance_to(p_position) < GRAB_RADIUS * EDSCALE) {
			return i;
		}
	}
	return -1;
}

void AnimationNodeBlendSpace2DEditor::_grab_point(const Vector2 &p_position) {
	dragging_selected_attempt = true;
	drag_from = p_position;
}

void AnimationNodeBlendSpace2DEditor::_click_select(const Ref<InputEventMouseButton> &p_button) {
	surface.canvas->queue_redraw();
	_set_selected_point(-1);
	selected_triangle = -1;

	// Names win over keys, since a name can cover a neighboring key.
	const Vector2 position = p_button->get_position();
	const int named = first_rect_at(text_rects, position);
	if (named != -1) {
		_set_selected_point(named);
		_grab_point(position);
		return;
	}

	const int hit = _point_at(position);
	if (hit == -1) {
		_click_triangle(position);
		return;
	}
	_set_selected_point(hit);
	const Ref<AnimationNode> node = blend_space->get_blend_point_node(hit);
	if (p_button->is_double_click() && AnimationTreeEditor::get_singleton()->can_edit(node)) {
		_open_editor();
		return;
	}
	_grab_point(position);
}

void AnimationNodeBlendSpace2DEditor::_click_triangle(const Vector2 &p_position) {
	// Generated triangles can't be picked, since they can't be removed one by one.
	if (blend_space->get_auto_triangles()) {
		return;
	}
	for (int i = 0; i < blend_space->get_triangle_count(); i++) {
		Vector2 corners[3];
		for (int j = 0; j < 3; j++) {
			const int idx = blend_space->get_triangle_point(i, j);
			RETURN_IF_BAD_INDEX(idx, points.size());
			corners[j] = points[idx];
		}

		if (Geometry2D::is_point_in_triangle(p_position, corners[0], corners[1], corners[2])) {
			selected_triangle = i;
			_update_tool_erase();
			return;
		}
	}
}

void AnimationNodeBlendSpace2DEditor::_click_triangle_corner(const Vector2 &p_position) {
	surface.canvas->queue_redraw();
	_set_selected_point(-1);

	for (int i = 0; i < points.size(); i++) {
		const bool hit = points[i].distance_to(p_position) < GRAB_RADIUS * EDSCALE;
		if (!hit || making_triangle.has(i)) {
			continue;
		}
		making_triangle.push_back(i);
		if (making_triangle.size() == 3) {
			_add_pending_triangle();
		}
		return;
	}
}

void AnimationNodeBlendSpace2DEditor::_add_pending_triangle() {
	if (blend_space->has_triangle(making_triangle[0], making_triangle[1], making_triangle[2])) {
		making_triangle.clear();
		EditorNode::get_singleton()->show_warning(TTR("Triangle already exists."));
		return;
	}

	updating = true;
	const Action action(TTR("Add Triangle"), blend_space.ptr());
	action.do_call("add_triangle", making_triangle[0], making_triangle[1], making_triangle[2]);
	action.undo_call("remove_triangle", blend_space->get_triangle_count());
	action.refresh(this, "_update_space");
	action.commit();
	updating = false;
	making_triangle.clear();
}

void AnimationNodeBlendSpace2DEditor::_wheel_over_point(const Vector2 &p_position, int p_direction) {
	if (read_only || !tool_select->is_pressed()) {
		return;
	}
	const int hovered = _point_at(p_position);
	if (hovered == -1) {
		return;
	}
	_set_selected_point(hovered);
	_edit_point_index(hovered + p_direction);
	accept_event();
}

void AnimationNodeBlendSpace2DEditor::_mouse_released(const Vector2 &p_position) {
	if (dragging_selected_attempt) {
		// A click on a name that never turned into a drag renames the point.
		if (!read_only && !dragging_selected) {
			const int named = first_rect_at(text_rects, p_position);
			if (named != -1) {
				_start_inline_edit(named);
				dragging_selected_attempt = false;
				return;
			}
		}
		_drop_dragged_point();
	}
	dragging_blend_position = false;
}

void AnimationNodeBlendSpace2DEditor::_drop_dragged_point() {
	if (dragging_selected && !read_only) {
		_move_point(selected_point, _bounds().settle(blend_space->get_blend_point_position(selected_point) + drag_ofs));
	}
	dragging_selected_attempt = false;
	dragging_selected = false;
	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace2DEditor::_move_point(int p_point, const Vector2 &p_to) {
	updating = true;
	const Action action(TTR("Move BlendSpace2D Node Point"), blend_space.ptr());
	action.do_call("set_blend_point_position", p_point, p_to);
	action.undo_call("set_blend_point_position", p_point, blend_space->get_blend_point_position(p_point));
	action.refresh(this, "_update_space");
	action.refresh(this, "_update_edited_point_pos");
	action.commit();
	updating = false;
}

void AnimationNodeBlendSpace2DEditor::_mouse_moved(const Ref<InputEventMouseMotion> &p_motion, AnimationTree *p_tree) {
	if (dragging_selected_attempt) {
		_drag_point_to(p_motion->get_position());
	}
	_follow_with_triangle();

	const bool blending = (tool_select->is_pressed() && p_motion->is_shift_pressed()) || tool_blend->is_pressed();
	if (blending && dragging_blend_position && !dragging_selected_attempt && p_motion->get_button_mask().has_flag(MouseButtonMask::LEFT)) {
		_move_blend_position(p_motion->get_position(), p_tree);
	}
}

void AnimationNodeBlendSpace2DEditor::_drag_point_to(const Vector2 &p_position) {
	dragging_selected = true;
	if (!read_only) {
		// Both positions include the canvas margin, so it cancels out.
		const View2D view = _view();
		drag_ofs = ((p_position - drag_from) / view.size) * (view.max - view.min) * Vector2(1, -1);
	}
	surface.canvas->queue_redraw();
	_update_edited_point_pos();
}

void AnimationNodeBlendSpace2DEditor::_follow_with_triangle() {
	if (making_triangle.is_empty()) {
		return;
	}
	// Leaving the triangle tool drops a half made triangle.
	if (!tool_triangle->is_pressed()) {
		making_triangle.clear();
	}
	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace2DEditor::_file_opened(const String &p_path) {
	add_menu.load_file(p_path);
	if (add_menu.loaded_file.is_valid()) {
		_add_menu_type(MENU_LOAD_FILE_CONFIRM);
	}
}

void AnimationNodeBlendSpace2DEditor::_add_point(const Ref<AnimationRootNode> &p_node, const String &p_name, const String &p_action_name) {
	updating = true;
	const Action action(p_action_name, blend_space.ptr());
	action.do_call("add_blend_point", p_node, add_point_pos, -1, unique_point_name(blend_space, p_name));
	action.undo_call("remove_blend_point", blend_space->get_blend_point_count());
	action.refresh(this, "_update_space");
	action.commit();
	updating = false;

	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace2DEditor::_add_menu_type(int p_choice) {
	const Ref<AnimationRootNode> node = add_menu.take_node_for(p_choice);
	if (node.is_valid()) {
		_add_point(node, node->get_class().replace_first("AnimationNode", ""), TTR("Add Node Point"));
	}
}

void AnimationNodeBlendSpace2DEditor::_add_animation_type(int p_index) {
	Ref<AnimationNodeAnimation> animation;
	animation.instantiate();

	const StringName &source = add_menu.listed_animations[p_index];
	animation->set_animation(source);
	_add_point(animation, String(source).validate_node_name(), TTR("Add Animation Point"));
}

void AnimationNodeBlendSpace2DEditor::_update_tool_erase() {
	const bool point_valid = selected_point >= 0 && selected_point < blend_space->get_blend_point_count();
	const bool triangle_valid = selected_triangle >= 0 && selected_triangle < blend_space->get_triangle_count();
	tool_erase->set_disabled(!(point_valid || triangle_valid) || read_only);

	if (point_valid) {
		point_row.show_for(blend_space->get_blend_point_node(selected_point), read_only);
	} else {
		point_row.box->hide();
	}
}

void AnimationNodeBlendSpace2DEditor::_tool_switch(int p_tool) {
	making_triangle.clear();
	if (p_tool == TOOL_TRIANGLE) {
		_triangulate();
	}

	const bool selecting = p_tool == TOOL_SELECT;
	tool_erase->set_visible(selecting);
	tool_erase_sep->set_visible(selecting);
	_update_tool_erase();
	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace2DEditor::_triangulate() {
	Vector<Vector2> positions;
	for (int i = 0; i < blend_space->get_blend_point_count(); i++) {
		positions.push_back(blend_space->get_blend_point_position(i));
	}
	// Goes straight to the resource, so it is not on the undo stack.
	const Vector<Delaunay2D::Triangle> triangles = Delaunay2D::triangulate(positions);
	for (const Delaunay2D::Triangle &triangle : triangles) {
		blend_space->add_triangle(triangle.points[0], triangle.points[1], triangle.points[2]);
	}
}

void AnimationNodeBlendSpace2DEditor::_blend_space_draw() {
	AnimationTree *tree = AnimationTreeEditor::get_singleton()->get_animation_tree();
	if (!tree) {
		return;
	}
	// The labels record their rectangles again as they draw.
	text_rects.clear();

	const Style style = Style::of(this);
	const View2D view = _view();
	_draw_zero_lines(style, view);
	if (snap->is_pressed()) {
		_draw_grid(style, view);
	}
	_draw_triangles(style, view);
	_draw_points(style, view);
	_draw_pending_triangle(style, view);
	_draw_cursor(style, view, tree->get(get_blend_position_path()));
}

// The "0" and line where the vertical axis crosses zero.
static void _draw_row_zero(CanvasItem *p_canvas, const Style &p_style, const View2D &p_view, int p_y) {
	const Point2 origin = p_view.margin;
	const float width = Math::round(EDSCALE);
	const real_t baseline = p_y - p_style.font->get_height(p_style.font_size) + p_style.font->get_ascent(p_style.font_size);

	p_canvas->draw_line(origin + Point2(0, p_y), origin + Point2(5 * EDSCALE, p_y), p_style.line, width);
	p_canvas->draw_string(p_style.font, origin + Point2(4 * EDSCALE, baseline), "0", HORIZONTAL_ALIGNMENT_LEFT, -1, p_style.font_size, p_style.line);
	p_canvas->draw_line(origin + Point2(5 * EDSCALE, p_y), origin + Point2(p_view.size.width, p_y), p_style.faded(0.5), width);
}

void AnimationNodeBlendSpace2DEditor::_draw_zero_lines(const Style &p_style, const View2D &p_view) {
	// Whole pixels keep the lines sharp.
	if (p_view.min.y <= 0 && p_view.max.y >= 0) {
		const int y = (p_view.max.y / (p_view.max.y - p_view.min.y)) * p_view.size.height;
		_draw_row_zero(surface.canvas, p_style, p_view, y);
	}
	if (p_view.min.x <= 0 && p_view.max.x >= 0) {
		const int x = (-p_view.min.x / (p_view.max.x - p_view.min.x)) * p_view.size.width;
		draw_zero_mark(surface.canvas, p_style, Rect2(p_view.margin, p_view.size), x);
	}
}

void AnimationNodeBlendSpace2DEditor::_draw_grid(const Style &p_style, const View2D &p_view) {
	const Color color = p_style.faded(0.1);
	const Vector2 step = blend_space->get_snap();
	if (step.x > 0) {
		draw_column_lines(surface.canvas, Rect2(p_view.margin, p_view.size), { p_view.min.x, p_view.max.x, p_view.size.x, step.x }, color);
	}
	if (step.y > 0) {
		// Values fall as pixels go down, so this span runs from max to min.
		for_each_grid_line({ p_view.max.y, p_view.min.y, p_view.size.y, step.y }, [&](int p_y) {
			const Point2 left = p_view.margin + Point2(0, p_y);
			surface.canvas->draw_line(left, p_view.margin + Point2(p_view.size.width, p_y), color, Math::round(EDSCALE));
		});
	}
}

void AnimationNodeBlendSpace2DEditor::_draw_triangles(const Style &p_style, const View2D &p_view) {
	const Bounds2D bounds = _bounds();
	Vector<Vector2> corners;
	corners.resize(3);
	for (int i = 0; i < blend_space->get_triangle_count(); i++) {
		for (int j = 0; j < 3; j++) {
			const int point = blend_space->get_triangle_point(i, j);
			Vector2 value = blend_space->get_blend_point_position(point);
			if (dragging_selected && selected_point == point) {
				value = bounds.settle(value + drag_ofs);
			}
			corners.write[j] = p_view.to_control(value);
		}

		for (int j = 0; j < 3; j++) {
			surface.canvas->draw_line(corners[j], corners[(j + 1) % 3], p_style.line, Math::round(EDSCALE), true);
		}

		Color fill = p_style.faded(0.2);
		if (i == selected_triangle) {
			fill = p_style.accent;
			fill.a *= 0.5;
		}
		surface.canvas->draw_primitive(corners, { fill, fill, fill }, Vector<Vector2>());
	}
}

void AnimationNodeBlendSpace2DEditor::_draw_points(const Style &p_style, const View2D &p_view) {
	const Bounds2D bounds = _bounds();
	points.clear();
	for (int i = 0; i < blend_space->get_blend_point_count(); i++) {
		Vector2 value = blend_space->get_blend_point_position(i);
		if (!read_only && dragging_selected && selected_point == i) {
			value = bounds.settle(value + drag_ofs);
		}
		const Vector2 inner = p_view.to_inner(value);
		points.push_back(p_view.margin + inner);

		const bool broken = point_breaks_cycle(blend_space, i);
		const Vector2 corner = (p_view.margin + inner - p_style.key->get_size() / 2).floor();
		surface.canvas->draw_texture(p_style.key_for(broken, i == selected_point), corner);

		const bool on_canvas = inner.x >= 0.0 && inner.x <= p_view.size.width && inner.y >= 0.0 && inner.y <= p_view.size.height;
		if (on_canvas && name_editor.point != i) {
			_draw_point_label(p_style, p_view, i, inner);
		}
	}
}

void AnimationNodeBlendSpace2DEditor::_draw_point_label(const Style &p_style, const View2D &p_view, int p_point, const Vector2 &p_inner) {
	PointLabel label;
	label.point = p_point;
	label.selected = p_point == selected_point;
	label.text = index_hint.shown ? itos(p_point) : String(blend_space->get_blend_point_name(p_point));
	label.size = p_style.font->get_string_size(label.text, HORIZONTAL_ALIGNMENT_LEFT, -1, p_style.font_size);

	// Above the key, or below it when the top edge leaves no room.
	const Vector2 margin = p_view.margin;
	const float half_key = p_style.key->get_size().y / 2.0;
	const float above = (margin.y + p_inner.y) - half_key - 4 * EDSCALE;
	const float below = (margin.y + p_inner.y) + half_key + p_style.font->get_ascent(p_style.font_size);
	label.position.x = CLAMP((margin.x + p_inner.x) - label.size.x / 2.0, margin.x, margin.x + p_view.size.width - label.size.x);
	label.position.y = above >= (margin.y + label.size.y) ? above : below;

	draw_point_label(surface.canvas, p_style, label, text_rects);
}

void AnimationNodeBlendSpace2DEditor::_draw_pending_triangle(const Style &p_style, const View2D &p_view) {
	if (making_triangle.is_empty()) {
		return;
	}
	Vector<Vector2> corners;
	for (const int point : making_triangle) {
		corners.push_back(p_view.to_control(blend_space->get_blend_point_position(point)));
	}

	const float width = Math::round(2 * EDSCALE);
	for (int i = 0; i + 1 < corners.size(); i++) {
		surface.canvas->draw_line(corners[i], corners[i + 1], p_style.line, width, true);
	}
	// The open side follows the pointer.
	surface.canvas->draw_line(corners[corners.size() - 1], surface.canvas->get_local_mouse_position(), p_style.line, width, true);
}

void AnimationNodeBlendSpace2DEditor::_draw_cursor(const Style &p_style, const View2D &p_view, const Vector2 &p_blend_position) {
	const Color color = p_style.cursor(tool_blend->is_pressed());
	const Vector2 center = p_view.to_control(p_blend_position);

	// A line to where the blend lands when the position is outside every triangle.
	if (blend_space->get_triangle_count()) {
		const Vector2 closest = p_view.to_control(blend_space->get_closest_point(p_blend_position));
		Color guide = color;
		guide.a *= 0.4;
		surface.canvas->draw_line(center, closest, guide, Math::round(2 * EDSCALE), true);
	}
	draw_blend_cross(surface.canvas, center, color);
}

void AnimationNodeBlendSpace2DEditor::_snap_toggled() {
	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace2DEditor::_update_space() {
	if (updating || blend_space.is_null()) {
		return;
	}
	updating = true;

	const bool generated = blend_space->get_auto_triangles();
	tool_triangle->set_visible(!generated);
	auto_triangles->set_pressed(generated);
	mix.show(blend_space);

	const Vector2 max_space = blend_space->get_max_space();
	max_x_value->set_value(max_space.x);
	max_y_value->set_value(max_space.y);
	const Vector2 min_space = blend_space->get_min_space();
	min_x_value->set_value(min_space.x);
	min_y_value->set_value(min_space.y);

	label_x->set_text(blend_space->get_x_label());
	label_y->set_text(blend_space->get_y_label());

	const Vector2 step = blend_space->get_snap();
	snap_x->set_value(step.x);
	snap_y->set_value(step.y);

	surface.canvas->queue_redraw();
	updating = false;
}

void AnimationNodeBlendSpace2DEditor::_config_changed(double) {
	if (updating) {
		return;
	}
	updating = true;

	// Each end of an axis stays at least one step away from the other.
	min_x_value->set_max(max_x_value->get_value() - STEP_UNIT);
	max_x_value->set_min(min_x_value->get_value() + STEP_UNIT);
	min_y_value->set_max(max_y_value->get_value() - STEP_UNIT);
	max_y_value->set_min(min_y_value->get_value() + STEP_UNIT);

	const Action action(TTR("Change BlendSpace2D Config"), blend_space.ptr());
	action.set("set_max_space", Vector2(max_x_value->get_value(), max_y_value->get_value()), blend_space->get_max_space());
	action.set("set_min_space", Vector2(min_x_value->get_value(), min_y_value->get_value()), blend_space->get_min_space());
	action.set("set_snap", Vector2(snap_x->get_value(), snap_y->get_value()), blend_space->get_snap());
	mix.record(action, blend_space);
	action.refresh(this, "_update_space");
	action.commit();
	updating = false;

	// The refresh above ran while updating was set, so show the field here.
	mix.reveal_cycle_length<AnimationNodeBlendSpace2D>(mix.sync->get_selected());
	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace2DEditor::_labels_changed(String) {
	if (updating) {
		return;
	}
	updating = true;
	// Typing merges into one undo step.
	const Action action(TTR("Change BlendSpace2D Labels"), blend_space.ptr(), UndoRedo::MERGE_ENDS);
	action.set("set_x_label", label_x->get_text(), blend_space->get_x_label());
	action.set("set_y_label", label_y->get_text(), blend_space->get_y_label());
	action.refresh(this, "_update_space");
	action.commit();
	updating = false;
}

void AnimationNodeBlendSpace2DEditor::_auto_triangles_toggled() {
	const Action action(TTR("Toggle Auto Triangles"), blend_space.ptr());
	action.set("set_auto_triangles", auto_triangles->is_pressed(), blend_space->get_auto_triangles());
	action.refresh(this, "_update_space");
	action.commit();
}

void AnimationNodeBlendSpace2DEditor::_erase_selected() {
	if (selected_point != -1) {
		_erase_point();
	} else if (selected_triangle != -1) {
		_erase_triangle();
	}
}

void AnimationNodeBlendSpace2DEditor::_restore_triangle(const Action &p_action, int p_triangle) {
	p_action.undo_call("add_triangle", blend_space->get_triangle_point(p_triangle, 0), blend_space->get_triangle_point(p_triangle, 1), blend_space->get_triangle_point(p_triangle, 2), p_triangle);
}

void AnimationNodeBlendSpace2DEditor::_erase_point() {
	updating = true;
	const Ref<AnimationRootNode> node = blend_space->get_blend_point_node(selected_point);
	const Vector2 position = blend_space->get_blend_point_position(selected_point);
	const String name = blend_space->get_blend_point_name(selected_point);

	const Action action(TTR("Remove BlendSpace2D Point"), blend_space.ptr());
	action.do_call("remove_blend_point", selected_point);
	action.undo_call("add_blend_point", node, position, selected_point, name);
	// Removing a point drops its triangles, so undo has to add them back.
	for (int i = 0; i < blend_space->get_triangle_count(); i++) {
		for (int j = 0; j < 3; j++) {
			if (blend_space->get_triangle_point(i, j) == selected_point) {
				_restore_triangle(action, i);
				break;
			}
		}
	}
	action.refresh(this, "_update_space");
	action.commit();

	_set_selected_point(-1);
	updating = false;
	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace2DEditor::_erase_triangle() {
	updating = true;
	const Action action(TTR("Remove BlendSpace2D Triangle"), blend_space.ptr());
	action.do_call("remove_triangle", selected_triangle);
	_restore_triangle(action, selected_triangle);
	action.refresh(this, "_update_space");
	action.commit();

	selected_triangle = -1;
	updating = false;
	_update_tool_erase();
	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace2DEditor::_update_edited_point_pos() {
	if (updating || blend_space.is_null()) {
		return;
	}
	const int count = blend_space->get_blend_point_count();
	if (selected_point < 0 || selected_point >= count) {
		return;
	}

	Vector2 position = blend_space->get_blend_point_position(selected_point);
	if (dragging_selected) {
		position = _bounds().settle(position + drag_ofs);
	}
	updating = true;
	edit_x->set_value(position.x);
	edit_y->set_value(position.y);
	point_row.show_index(selected_point, count, read_only);
	updating = false;
}

// Point name actions call this by name. The canvas reads names as it draws, so no field needs a refresh.
void AnimationNodeBlendSpace2DEditor::_update_edited_point_name() {
}

void AnimationNodeBlendSpace2DEditor::_edit_point_pos(double) {
	if (updating) {
		return;
	}
	_move_point(selected_point, Vector2(edit_x->get_value(), edit_y->get_value()));
	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace2DEditor::_edit_point_index(double p_index) {
	if (updating || selected_point < 0 || selected_point >= blend_space->get_blend_point_count()) {
		return;
	}
	const int index = (int)p_index;
	if (index < 0 || index >= blend_space->get_blend_point_count() || index == selected_point) {
		return;
	}

	updating = true;
	const Action action(TTR("Reorder BlendSpace2D Point Index"), blend_space.ptr());
	action.do_call("reorder_blend_point", selected_point, index);
	action.undo_call("reorder_blend_point", index, selected_point);
	action.refresh(this, "_update_space");
	action.select(this, index, selected_point);
	action.refresh(this, "_show_indices_with_cooldown");
	action.commit();
	updating = false;

	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace2DEditor::_set_selected_point(int p_point) {
	selected_point = p_point;
	if (blend_space.is_null()) {
		return;
	}
	_update_tool_erase();
	if (p_point == -1) {
		EditorNode::get_singleton()->push_item(blend_space.ptr(), "", true);
		return;
	}
	_update_edited_point_pos();
	EditorNode::get_singleton()->push_item(blend_space->get_blend_point_node(p_point).ptr(), "", true);
}

void AnimationNodeBlendSpace2DEditor::_edit_point_name(const String &p_name) {
	if (updating || selected_point == -1 || p_name.is_empty()) {
		return;
	}
	const String old_name = blend_space->get_blend_point_name(selected_point);
	if (p_name == old_name) {
		return;
	}
	const String new_name = unique_point_name(blend_space, p_name);

	updating = true;
	const Action action(TTR("Change BlendSpace2D Point Name"), blend_space.ptr());
	action.do_call("set_blend_point_name", selected_point, new_name);
	action.undo_call("set_blend_point_name", selected_point, old_name);
	action.refresh(this, "_update_space");
	action.refresh(this, "_update_edited_point_name");
	action.commit();
	updating = false;

	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace2DEditor::_open_editor() {
	if (selected_point < 0 || selected_point >= blend_space->get_blend_point_count()) {
		return;
	}
	const Ref<AnimationNode> an = blend_space->get_blend_point_node(selected_point);
	RETURN_IF(an.is_null());
	AnimationTreeEditor::get_singleton()->enter_editor(blend_space->get_blend_point_name(selected_point));
}

void AnimationNodeBlendSpace2DEditor::_start_inline_edit(int p_point) {
	if (name_editor.point != -1 || p_point < 0 || p_point >= blend_space->get_blend_point_count()) {
		return;
	}
	_set_selected_point(p_point);

	const Color accent = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	name_editor.open(surface.canvas, p_point, accent, blend_space->get_blend_point_name(p_point));
	if (p_point < text_rects.size() && p_point < points.size()) {
		name_editor.cover(text_rects[p_point], points[p_point].x);
	}

	LineEdit *field = name_editor.field;
	field->connect(SCENE_NAME(text_changed), member_callable(this, &AnimationNodeBlendSpace2DEditor::_inline_editor_text_changed));
	field->connect(SCENE_NAME(text_submitted), member_callable(this, &AnimationNodeBlendSpace2DEditor::_finish_inline_edit_with_text));
	field->connect(SCENE_NAME(focus_exited), member_callable(this, &AnimationNodeBlendSpace2DEditor::_finish_inline_edit));
	field->grab_focus();
	field->select_all();

	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace2DEditor::_finish_inline_edit() {
	if (name_editor.field) {
		_finish_inline_edit_with_text(name_editor.field->get_text());
	}
}

void AnimationNodeBlendSpace2DEditor::_finish_inline_edit_with_text(const String &p_text) {
	if (!name_editor.field) {
		return;
	}
	_edit_point_name(p_text);
	_cancel_inline_edit();
}

void AnimationNodeBlendSpace2DEditor::_cancel_inline_edit() {
	name_editor.close();
	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace2DEditor::_inline_editor_text_changed(const String &p_text) {
	if (name_editor.field) {
		name_editor.fit_text();
	}
}

void AnimationNodeBlendSpace2DEditor::_index_edit_focus_entered() {
	index_hint.focus();
}

void AnimationNodeBlendSpace2DEditor::_index_edit_focus_exited() {
	index_hint.blur();
}

void AnimationNodeBlendSpace2DEditor::_index_focus_cooldown_timeout() {
	index_hint.expire();
}

void AnimationNodeBlendSpace2DEditor::_show_indices_with_cooldown() {
	index_hint.flash();
}

void AnimationNodeBlendSpace2DEditor::_apply_theme() {
	surface.panel->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(SCENE_NAME(panel), CACHED_NAME("GraphBlendSpace")));
	set_button_icons(this, {
								   { tool_blend, "EditPivot" },
								   { tool_select, "ToolSelect" },
								   { tool_create, "EditKey" },
								   { tool_triangle, "ToolTriangle" },
								   { tool_erase, "Remove" },
								   { snap, "SnapGrid" },
								   { point_row.open, "Edit" },
								   { auto_triangles, "AutoTriangle" },
						   });
	mix.fill_blend_modes(this);
}

void AnimationNodeBlendSpace2DEditor::_notification(int p_what) {
	if (p_what == NOTIFICATION_THEME_CHANGED) {
		_apply_theme();
	}
}

void AnimationNodeBlendSpace2DEditor::register_members() {
	ClassRegistry::bind_method("_update_space", &AnimationNodeBlendSpace2DEditor::_update_space);
	ClassRegistry::bind_method("_update_tool_erase", &AnimationNodeBlendSpace2DEditor::_update_tool_erase);

	ClassRegistry::bind_method("_update_edited_point_pos", &AnimationNodeBlendSpace2DEditor::_update_edited_point_pos);
	ClassRegistry::bind_method("_update_edited_point_name", &AnimationNodeBlendSpace2DEditor::_update_edited_point_name);
	ClassRegistry::bind_method("_set_selected_point", &AnimationNodeBlendSpace2DEditor::_set_selected_point);
	ClassRegistry::bind_method("_show_indices_with_cooldown", &AnimationNodeBlendSpace2DEditor::_show_indices_with_cooldown);
}

void AnimationNodeBlendSpace2DEditor::_build_tools(Control *p_bar) {
	Ref<ButtonGroup> group;
	group.instantiate();
	tool_select = add_tool_button(p_bar, group, TTR("Select and move points.\nRMB: Create point at position clicked.\nShift+LMB+Drag: Set the blending position within the space.\nScroll: Increment or decrement index."));
	tool_select->set_pressed(true);
	tool_create = add_tool_button(p_bar, group, TTR("Create points."));
	tool_blend = add_tool_button(p_bar, group, TTR("Set the blending position within the space."));
	tool_triangle = add_tool_button(p_bar, group, TTR("Create triangles by connecting points."));

	// The buttons are in the order of the TOOL_ values.
	int tool = TOOL_SELECT;
	for (Button *button : { tool_select, tool_create, tool_blend, tool_triangle }) {
		button->connect(SCENE_NAME(pressed), member_callable(this, &AnimationNodeBlendSpace2DEditor::_tool_switch).bind(tool++));
	}

	tool_erase_sep = add_separator(p_bar);
	tool_erase = add_flat_button(p_bar, TTR("Erase points and triangles."));
	tool_erase->connect(SCENE_NAME(pressed), member_callable(this, &AnimationNodeBlendSpace2DEditor::_erase_selected));
	tool_erase->set_disabled(true);
	add_separator(p_bar);

	auto_triangles = add_toggle_button(p_bar, TTR("Generate blend triangles automatically (instead of manually)"));
	auto_triangles->connect(SCENE_NAME(pressed), member_callable(this, &AnimationNodeBlendSpace2DEditor::_auto_triangles_toggled));
	add_separator(p_bar);
}

void AnimationNodeBlendSpace2DEditor::_build_snap(Control *p_bar) {
	snap = add_toggle_button(p_bar, TTR("Enable snap and show grid."));
	snap->set_pressed(true);
	snap->connect(SCENE_NAME(pressed), member_callable(this, &AnimationNodeBlendSpace2DEditor::_snap_toggled));

	snap_x = add_snap_box(p_bar, TTRC("Grid X Step"));
	snap_x->set_format("x: %s");
	snap_y = add_snap_box(p_bar, TTRC("Grid Y Step"));
	snap_y->set_format("y: %s");
	add_separator(p_bar);
}

void AnimationNodeBlendSpace2DEditor::_build_mix_controls(Control *p_bar) {
	mix = MixControls::add_to(p_bar);
	const Callable changed = member_callable(this, &AnimationNodeBlendSpace2DEditor::_config_changed);
	mix.sync->connect(SCENE_NAME(item_selected), changed);
	mix.cycle_length->connect(SCENE_NAME(value_changed), changed);
	mix.blend_mode->connect(SCENE_NAME(item_selected), changed);
}

void AnimationNodeBlendSpace2DEditor::_build_point_row(Control *p_bar) {
	point_row = PointRow::add_to(p_bar);
	point_row.open->connect(SCENE_NAME(pressed), member_callable(this, &AnimationNodeBlendSpace2DEditor::_open_editor), CONNECT_DEFERRED);
	point_row.index->connect(SCENE_NAME(value_changed), member_callable(this, &AnimationNodeBlendSpace2DEditor::_edit_point_index));
	LineEdit *index_field = point_row.index->get_line_edit();
	index_field->connect(SCENE_NAME(focus_entered), member_callable(this, &AnimationNodeBlendSpace2DEditor::_index_edit_focus_entered));
	index_field->connect(SCENE_NAME(focus_exited), member_callable(this, &AnimationNodeBlendSpace2DEditor::_index_edit_focus_exited));

	edit_x = point_row.add_position_box(TTRC("Blend Point X Position"));
	edit_y = point_row.add_position_box(TTRC("Blend Point Y Position"));
	for (SpinBox *box : { edit_x, edit_y }) {
		box->connect(SCENE_NAME(value_changed), member_callable(this, &AnimationNodeBlendSpace2DEditor::_edit_point_pos));
	}
}

void AnimationNodeBlendSpace2DEditor::_build_y_axis(Control *p_grid) {
	VBoxContainer *column = heap_new(VBoxContainer);
	p_grid->add_child(column);
	column->set_v_size_flags(SIZE_EXPAND_FILL);

	max_y_value = make_limit_box(-ABS_MAX + STEP_UNIT, ABS_MAX, TTRC("Max Y"), HORIZONTAL_ALIGNMENT_RIGHT);
	label_y = make_axis_label_edit(TTRC("Y Value"), HORIZONTAL_ALIGNMENT_RIGHT);
	min_y_value = make_limit_box(-ABS_MAX, ABS_MAX - STEP_UNIT, TTRC("Min Y"), HORIZONTAL_ALIGNMENT_RIGHT);
	add_axis_row(column, max_y_value, label_y, min_y_value);
}

void AnimationNodeBlendSpace2DEditor::_build_x_axis(Control *p_grid) {
	HBoxContainer *row = heap_new(HBoxContainer);
	p_grid->add_child(row);
	row->set_h_size_flags(SIZE_EXPAND_FILL);

	min_x_value = make_limit_box(-ABS_MAX, ABS_MAX - STEP_UNIT, TTRC("Min X"), HORIZONTAL_ALIGNMENT_LEFT);
	label_x = make_axis_label_edit(TTRC("X Value"), HORIZONTAL_ALIGNMENT_CENTER);
	max_x_value = make_limit_box(-ABS_MAX + STEP_UNIT, ABS_MAX, TTRC("Max X"), HORIZONTAL_ALIGNMENT_RIGHT);
	add_axis_row(row, min_x_value, label_x, max_x_value);
}

void AnimationNodeBlendSpace2DEditor::_build_canvas() {
	HBoxContainer *row = heap_new(HBoxContainer);
	add_child(row);
	row->set_v_size_flags(SIZE_EXPAND_FILL);

	// Two columns: the Y axis beside the canvas and the X axis under it.
	GridContainer *grid = heap_new(GridContainer);
	grid->set_columns(2);
	row->add_child(grid);
	grid->set_h_size_flags(SIZE_EXPAND_FILL);

	_build_y_axis(grid);
	surface = Surface::add_to(grid);
	surface.canvas->connect(SCENE_NAME(gui_input), member_callable(this, &AnimationNodeBlendSpace2DEditor::_blend_space_gui_input));
	surface.canvas->connect(SCENE_NAME(draw), member_callable(this, &AnimationNodeBlendSpace2DEditor::_blend_space_draw));
	// The cell under the Y axis stays empty.
	grid->add_child(heap_new(Control));
	_build_x_axis(grid);
	_connect_axis_controls();
}

void AnimationNodeBlendSpace2DEditor::_connect_axis_controls() {
	const Callable changed = member_callable(this, &AnimationNodeBlendSpace2DEditor::_config_changed);
	for (SpinBox *box : { snap_x, snap_y, max_x_value, min_x_value, max_y_value, min_y_value }) {
		box->connect(SCENE_NAME(value_changed), changed);
	}
	for (LineEdit *edit : { label_x, label_y }) {
		edit->connect(SCENE_NAME(text_changed), member_callable(this, &AnimationNodeBlendSpace2DEditor::_labels_changed));
	}
}

void AnimationNodeBlendSpace2DEditor::_build_popups() {
	add_menu.add_to(this);
	add_menu.menu->connect(SCENE_NAME(id_pressed), member_callable(this, &AnimationNodeBlendSpace2DEditor::_add_menu_type));
	add_menu.animations->connect("index_pressed", member_callable(this, &AnimationNodeBlendSpace2DEditor::_add_animation_type));
	add_menu.open_file->connect("file_selected", member_callable(this, &AnimationNodeBlendSpace2DEditor::_file_opened));

	index_hint.add_to(this, surface.canvas);
	index_hint.cooldown->connect("timeout", member_callable(this, &AnimationNodeBlendSpace2DEditor::_index_focus_cooldown_timeout));
}

AnimationNodeBlendSpace2DEditor::AnimationNodeBlendSpace2DEditor() {
	singleton = this;

	HFlowContainer *bar = heap_new(HFlowContainer);
	bar->set_h_size_flags(SIZE_EXPAND_FILL);
	add_child(bar);
	_build_tools(bar);
	_build_snap(bar);
	_build_mix_controls(bar);
	_build_point_row(bar);

	_build_canvas();
	set_custom_minimum_size(Size2(0, 300 * EDSCALE));
	_build_popups();
}
