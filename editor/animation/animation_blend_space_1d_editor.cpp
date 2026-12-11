/**************************************************************************/
/*  animation_blend_space_1d_editor.cpp                                   */

#include "animation_blend_space_1d_editor.h"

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
#include "scene/ui/line_edit.h"
#include "scene/ui/option_button.h"
#include "scene/ui/panel_container.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/separator.h"
#include "scene/ui/spin_box.h"

using namespace BlendSpaceEditing;

AnimationNodeBlendSpace1DEditor *AnimationNodeBlendSpace1DEditor::singleton = nullptr;

bool AnimationNodeBlendSpace1DEditor::can_edit(const Ref<AnimationNode> &p_node) {
	return Object::cast_to<AnimationNodeBlendSpace1D>(p_node.ptr()) != nullptr;
}

void AnimationNodeBlendSpace1DEditor::edit(const Ref<AnimationNode> &p_node) {
	blend_space = p_node;
	read_only = false;

	if (blend_space.is_valid()) {
		read_only = EditorNode::get_singleton()->is_resource_read_only(blend_space);
		_update_space();
	}
	_apply_read_only();
}

void AnimationNodeBlendSpace1DEditor::_apply_read_only() {
	tool_create->set_disabled(read_only);
	for (SpinBox *box : { edit_value, point_row.index, min_value, max_value }) {
		box->set_editable(!read_only);
	}
	label_value->set_editable(!read_only);
	mix.set_read_only(read_only);
}

StringName AnimationNodeBlendSpace1DEditor::get_blend_position_path() const {
	return AnimationTreeEditor::get_singleton()->get_base_path() + "blend_position";
}

View1D AnimationNodeBlendSpace1DEditor::_view() const {
	View1D view;
	view.margin = POINT_MARGIN * EDSCALE;
	view.size = surface.canvas->get_size() - Vector2(view.margin, view.margin) * 2;
	view.min = blend_space->get_min_space();
	view.max = blend_space->get_max_space();
	return view;
}

Bounds1D AnimationNodeBlendSpace1DEditor::_bounds() const {
	Bounds1D bounds;
	bounds.min = blend_space->get_min_space();
	bounds.max = blend_space->get_max_space();
	bounds.step = blend_space->get_snap();
	bounds.snapping = snap->is_pressed();
	return bounds;
}

void AnimationNodeBlendSpace1DEditor::_blend_space_gui_input(const Ref<InputEvent> &p_event) {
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

void AnimationNodeBlendSpace1DEditor::_key_pressed(Key p_key) {
	if (p_key == Key::ESCAPE && name_editor.point != -1) {
		_cancel_inline_edit();
		accept_event();
		return;
	}

	if (p_key == Key::KEY_DELETE && tool_select->is_pressed() && selected_point != -1) {
		if (!read_only) {
			_erase_selected();
		}
		accept_event();
	}
}

void AnimationNodeBlendSpace1DEditor::_mouse_pressed(const Ref<InputEventMouseButton> &p_button, AnimationTree *p_tree) {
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

void AnimationNodeBlendSpace1DEditor::_left_pressed(const Ref<InputEventMouseButton> &p_button, AnimationTree *p_tree) {
	const bool selecting = tool_select->is_pressed();
	const bool shift = p_button->is_shift_pressed();
	if (selecting && !shift && !p_button->is_command_or_control_pressed()) {
		_click_select(p_button);
	} else if (!dragging_selected_attempt && ((selecting && shift) || tool_blend->is_pressed())) {
		_move_blend_position(p_button->get_position(), p_tree);
		dragging_blend_position = true;
	}
}

void AnimationNodeBlendSpace1DEditor::_move_blend_position(const Vector2 &p_position, AnimationTree *p_tree) {
	p_tree->set(get_blend_position_path(), _view().to_value(p_position.x));
	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace1DEditor::_open_add_menu(const Vector2 &p_position, AnimationTree *p_tree) {
	if (read_only) {
		return;
	}
	add_menu.popup(p_tree, get_editor_theme_icon(CACHED_NAME("Animation")), surface.canvas->get_screen_position() + p_position);

	add_point_pos = _view().to_value(p_position.x);
	if (snap->is_pressed()) {
		add_point_pos = Math::snapped(add_point_pos, blend_space->get_snap());
	}
}

int AnimationNodeBlendSpace1DEditor::_point_at(real_t p_x) const {
	for (int i = 0; i < points.size(); i++) {
		if (Math::abs(float(points[i] - p_x)) < GRAB_RADIUS * EDSCALE) {
			return i;
		}
	}
	return -1;
}

void AnimationNodeBlendSpace1DEditor::_grab_point(const Vector2 &p_position) {
	dragging_selected_attempt = true;
	drag_from = p_position;
}

void AnimationNodeBlendSpace1DEditor::_click_select(const Ref<InputEventMouseButton> &p_button) {
	surface.canvas->queue_redraw();
	_set_selected_point(-1);

	// Names win over keys, since a name can cover a neighboring key.
	const Vector2 position = p_button->get_position();
	const int named = first_rect_at(text_rects, position);
	if (named != -1) {
		_set_selected_point(named);
		_grab_point(position);
		return;
	}

	const int hit = _point_at(position.x);
	if (hit == -1) {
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

void AnimationNodeBlendSpace1DEditor::_wheel_over_point(const Vector2 &p_position, int p_direction) {
	if (read_only || !tool_select->is_pressed()) {
		return;
	}
	const int hovered = _point_at(p_position.x);
	if (hovered == -1) {
		return;
	}
	_set_selected_point(hovered);
	_edit_point_index(hovered + p_direction);
	accept_event();
}

void AnimationNodeBlendSpace1DEditor::_mouse_released(const Vector2 &p_position) {
	// A read only space keeps its drag state until the next edit.
	if (dragging_selected_attempt && !read_only) {
		// A click on a name that never turned into a drag renames the point.
		if (!dragging_selected) {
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

void AnimationNodeBlendSpace1DEditor::_drop_dragged_point() {
	if (dragging_selected) {
		_move_point(selected_point, _bounds().settle(blend_space->get_blend_point_position(selected_point) + drag_ofs.x));
	}
	dragging_selected_attempt = false;
	dragging_selected = false;
	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace1DEditor::_move_point(int p_point, double p_to) {
	updating = true;
	const Action action(TTR("Move BlendSpace1D Node Point"), blend_space.ptr());
	action.do_call("set_blend_point_position", p_point, p_to);
	action.undo_call("set_blend_point_position", p_point, blend_space->get_blend_point_position(p_point));
	action.refresh(this, "_update_space");
	action.refresh(this, "_update_edited_point_pos");
	action.commit();
	updating = false;
}

void AnimationNodeBlendSpace1DEditor::_mouse_moved(const Ref<InputEventMouseMotion> &p_motion, AnimationTree *p_tree) {
	if (dragging_selected_attempt) {
		_drag_point_to(p_motion->get_position());
	}

	const bool blending = (tool_select->is_pressed() && p_motion->is_shift_pressed()) || tool_blend->is_pressed();
	if (blending && dragging_blend_position && !dragging_selected_attempt && p_motion->get_button_mask().has_flag(MouseButtonMask::LEFT)) {
		_move_blend_position(p_motion->get_position(), p_tree);
	}
}

void AnimationNodeBlendSpace1DEditor::_drag_point_to(const Vector2 &p_position) {
	dragging_selected = true;
	// Both positions include the canvas margin, so it cancels out.
	const View1D view = _view();
	drag_ofs = ((p_position - drag_from) / view.size) * ((view.max - view.min) * Vector2(1, 0));
	surface.canvas->queue_redraw();
	_update_edited_point_pos();
}

void AnimationNodeBlendSpace1DEditor::_blend_space_draw() {
	AnimationTree *tree = AnimationTreeEditor::get_singleton()->get_animation_tree();
	if (!tree) {
		return;
	}
	// The labels record their rectangles again as they draw.
	text_rects.clear();

	const Style style = Style::of(this);
	const View1D view = _view();
	if (view.min <= 0 && view.max >= 0) {
		draw_zero_mark(surface.canvas, style, Rect2(Point2(view.margin, view.margin), view.size), view.to_inner(0.0));
	}
	if (snap->is_pressed()) {
		_draw_grid(style, view);
	}
	_draw_points(style, view);
	_draw_cursor(style, view, tree->get(get_blend_position_path()));
}

void AnimationNodeBlendSpace1DEditor::_draw_grid(const Style &p_style, const View1D &p_view) {
	const float step = blend_space->get_snap();
	if (step > 0) {
		draw_column_lines(surface.canvas, Rect2(Point2(p_view.margin, p_view.margin), p_view.size), { p_view.min, p_view.max, p_view.size.x, step }, p_style.faded(0.1));
	}
}

void AnimationNodeBlendSpace1DEditor::_draw_points(const Style &p_style, const View1D &p_view) {
	const Bounds1D bounds = _bounds();
	const Vector2 margin(p_view.margin, p_view.margin);
	points.clear();
	for (int i = 0; i < blend_space->get_blend_point_count(); i++) {
		float value = blend_space->get_blend_point_position(i);
		if (!read_only && dragging_selected && selected_point == i) {
			value = bounds.settle(value + drag_ofs.x);
		}
		const float inner = p_view.to_inner(value);
		points.push_back(inner + margin.x);

		const bool broken = point_breaks_cycle(blend_space, i);
		const Vector2 corner = (margin + Vector2(inner, p_view.size.height / 2.0) - p_style.key->get_size() / 2.0).floor();
		surface.canvas->draw_texture(p_style.key_for(broken, i == selected_point), corner);

		if (inner >= 0.0 && inner <= p_view.size.width && name_editor.point != i) {
			_draw_point_label(p_style, p_view, i, Vector2(inner, corner.y));
		}
	}
}

// p_key_position is the key's center from the left margin and its top edge on the canvas.
void AnimationNodeBlendSpace1DEditor::_draw_point_label(const Style &p_style, const View1D &p_view, int p_point, const Vector2 &p_key_position) {
	PointLabel label;
	label.point = p_point;
	label.selected = p_point == selected_point;
	label.text = index_hint.shown ? itos(p_point) : String(blend_space->get_blend_point_name(p_point));
	label.size = p_style.font->get_string_size(label.text, HORIZONTAL_ALIGNMENT_LEFT, -1, p_style.font_size);

	const float left = CLAMP(p_key_position.x - label.size.x / 2.0, 0, p_view.size.width - label.size.x);
	label.position = Point2(p_view.margin, p_view.margin) + Vector2(left, p_key_position.y - p_view.margin - 4 * EDSCALE);

	draw_point_label(surface.canvas, p_style, label, text_rects);
}

void AnimationNodeBlendSpace1DEditor::_draw_cursor(const Style &p_style, const View1D &p_view, float p_blend_position) {
	const Point2 center = Point2(p_view.margin, p_view.margin) + Vector2(p_view.to_inner(p_blend_position), p_view.size.height / 2.0);
	draw_blend_cross(surface.canvas, center, p_style.cursor(tool_blend->is_pressed()));
}

void AnimationNodeBlendSpace1DEditor::_update_space() {
	// Undo can call this after the editor has moved on to another node.
	if (updating || blend_space.is_null()) {
		return;
	}
	updating = true;

	max_value->set_value(blend_space->get_max_space());
	min_value->set_value(blend_space->get_min_space());
	mix.show(blend_space);
	label_value->set_text(blend_space->get_value_label());
	snap_value->set_value(blend_space->get_snap());

	surface.canvas->queue_redraw();
	updating = false;
}

void AnimationNodeBlendSpace1DEditor::_config_changed(double) {
	if (updating) {
		return;
	}
	updating = true;

	// Each end of the axis stays at least one step away from the other.
	min_value->set_max(max_value->get_value() - STEP_UNIT);
	max_value->set_min(min_value->get_value() + STEP_UNIT);

	const Action action(TTR("Change BlendSpace1D Config"), blend_space.ptr());
	action.set("set_max_space", max_value->get_value(), blend_space->get_max_space());
	action.set("set_min_space", min_value->get_value(), blend_space->get_min_space());
	action.set("set_snap", snap_value->get_value(), blend_space->get_snap());
	mix.record(action, blend_space);
	action.refresh(this, "_update_space");
	action.commit();
	updating = false;

	// The refresh above ran while updating was set, so show the field here.
	mix.reveal_cycle_length<AnimationNodeBlendSpace1D>(mix.sync->get_selected());
	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace1DEditor::_labels_changed(String) {
	if (updating) {
		return;
	}
	updating = true;
	// Typing merges into one undo step.
	const Action action(TTR("Change BlendSpace1D Labels"), blend_space.ptr(), UndoRedo::MERGE_ENDS);
	action.set("set_value_label", label_value->get_text(), blend_space->get_value_label());
	action.refresh(this, "_update_space");
	action.commit();
	updating = false;
}

void AnimationNodeBlendSpace1DEditor::_snap_toggled() {
	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace1DEditor::_file_opened(const String &p_path) {
	add_menu.load_file(p_path);
	if (add_menu.loaded_file.is_valid()) {
		_add_menu_type(MENU_LOAD_FILE_CONFIRM);
	}
}

void AnimationNodeBlendSpace1DEditor::_add_point(const Ref<AnimationRootNode> &p_node, const String &p_name, const String &p_action_name) {
	updating = true;
	const Action action(p_action_name, blend_space.ptr());
	action.do_call("add_blend_point", p_node, add_point_pos, -1, unique_point_name(blend_space, p_name));
	action.undo_call("remove_blend_point", blend_space->get_blend_point_count());
	action.refresh(this, "_update_space");
	action.commit();
	updating = false;

	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace1DEditor::_add_menu_type(int p_choice) {
	const Ref<AnimationRootNode> node = add_menu.take_node_for(p_choice);
	if (node.is_valid()) {
		_add_point(node, node->get_class().replace_first("AnimationNode", ""), TTR("Add Node Point"));
	}
}

void AnimationNodeBlendSpace1DEditor::_add_animation_type(int p_index) {
	Ref<AnimationNodeAnimation> animation;
	animation.instantiate();

	const StringName &source = add_menu.listed_animations[p_index];
	animation->set_animation(source);
	_add_point(animation, String(source).validate_node_name(), TTR("Add Animation Point"));
}

void AnimationNodeBlendSpace1DEditor::_tool_switch(int p_tool) {
	const bool selecting = p_tool == TOOL_SELECT;
	tool_erase->set_visible(selecting);
	tool_erase_sep->set_visible(selecting);
	_update_tool_erase();
	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace1DEditor::_update_edited_point_pos() {
	if (updating || blend_space.is_null()) {
		return;
	}
	const int count = blend_space->get_blend_point_count();
	if (selected_point < 0 || selected_point >= count) {
		return;
	}

	float position = blend_space->get_blend_point_position(selected_point);
	if (dragging_selected) {
		position = _bounds().settle(position + drag_ofs.x);
	}
	updating = true;
	edit_value->set_value(position);
	point_row.show_index(selected_point, count, read_only);
	updating = false;
}

// Point name actions call this by name. The canvas reads names as it draws, so no field needs a refresh.
void AnimationNodeBlendSpace1DEditor::_update_edited_point_name() {
}

void AnimationNodeBlendSpace1DEditor::_update_tool_erase() {
	const bool point_valid = selected_point >= 0 && selected_point < blend_space->get_blend_point_count();
	tool_erase->set_disabled(!point_valid || read_only);

	if (point_valid) {
		point_row.show_for(blend_space->get_blend_point_node(selected_point), read_only);
	} else {
		point_row.box->hide();
	}
}

void AnimationNodeBlendSpace1DEditor::_erase_selected() {
	if (selected_point == -1) {
		return;
	}
	updating = true;
	const Ref<AnimationRootNode> node = blend_space->get_blend_point_node(selected_point);
	const float position = blend_space->get_blend_point_position(selected_point);
	const String name = blend_space->get_blend_point_name(selected_point);

	const Action action(TTR("Remove BlendSpace1D Point"), blend_space.ptr());
	action.do_call("remove_blend_point", selected_point);
	action.undo_call("add_blend_point", node, position, selected_point, name);
	action.refresh(this, "_update_space");
	action.commit();

	_set_selected_point(-1);
	updating = false;
	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace1DEditor::_edit_point_pos(double) {
	if (updating) {
		return;
	}
	_move_point(selected_point, edit_value->get_value());
	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace1DEditor::_edit_point_index(double p_index) {
	if (updating || selected_point < 0 || selected_point >= blend_space->get_blend_point_count()) {
		return;
	}
	const int index = (int)p_index;
	if (index < 0 || index >= blend_space->get_blend_point_count() || index == selected_point) {
		return;
	}

	updating = true;
	const Action action(TTR("Reorder BlendSpace1D Point Index"), blend_space.ptr());
	action.do_call("reorder_blend_point", selected_point, index);
	action.undo_call("reorder_blend_point", index, selected_point);
	action.refresh(this, "_update_space");
	action.select(this, index, selected_point);
	action.refresh(this, "_show_indices_with_cooldown");
	action.commit();
	updating = false;

	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace1DEditor::_set_selected_point(int p_point) {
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

void AnimationNodeBlendSpace1DEditor::_edit_point_name(const String &p_name) {
	if (updating || selected_point == -1 || p_name.is_empty()) {
		return;
	}
	const String old_name = blend_space->get_blend_point_name(selected_point);
	if (p_name == old_name) {
		return;
	}
	const String new_name = unique_point_name(blend_space, p_name);

	updating = true;
	const Action action(TTR("Change BlendSpace1D Point Name"), blend_space.ptr());
	action.do_call("set_blend_point_name", selected_point, new_name);
	action.undo_call("set_blend_point_name", selected_point, old_name);
	action.refresh(this, "_update_space");
	action.refresh(this, "_update_edited_point_name");
	action.commit();
	updating = false;

	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace1DEditor::_open_editor() {
	if (selected_point < 0 || selected_point >= blend_space->get_blend_point_count()) {
		return;
	}
	const Ref<AnimationNode> an = blend_space->get_blend_point_node(selected_point);
	RETURN_IF(an.is_null());
	AnimationTreeEditor::get_singleton()->enter_editor(blend_space->get_blend_point_name(selected_point));
}

void AnimationNodeBlendSpace1DEditor::_start_inline_edit(int p_point) {
	if (name_editor.point != -1 || p_point < 0 || p_point >= blend_space->get_blend_point_count()) {
		return;
	}
	_set_selected_point(p_point);

	const Color accent = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	name_editor.open(surface.canvas, p_point, accent, blend_space->get_blend_point_name(p_point));
	if (p_point < text_rects.size() && p_point < points.size()) {
		name_editor.cover(text_rects[p_point], points[p_point]);
	}

	LineEdit *field = name_editor.field;
	field->connect(SCENE_NAME(text_changed), member_callable(this, &AnimationNodeBlendSpace1DEditor::_inline_editor_text_changed));
	field->connect(SCENE_NAME(text_submitted), member_callable(this, &AnimationNodeBlendSpace1DEditor::_finish_inline_edit_with_text));
	field->connect(SCENE_NAME(focus_exited), member_callable(this, &AnimationNodeBlendSpace1DEditor::_finish_inline_edit));
	field->grab_focus();
	field->select_all();

	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace1DEditor::_finish_inline_edit() {
	if (name_editor.field) {
		_finish_inline_edit_with_text(name_editor.field->get_text());
	}
}

void AnimationNodeBlendSpace1DEditor::_finish_inline_edit_with_text(const String &p_text) {
	if (!name_editor.field) {
		return;
	}
	_edit_point_name(p_text);
	_cancel_inline_edit();
}

void AnimationNodeBlendSpace1DEditor::_cancel_inline_edit() {
	name_editor.close();
	surface.canvas->queue_redraw();
}

void AnimationNodeBlendSpace1DEditor::_inline_editor_text_changed(const String &p_text) {
	if (name_editor.field) {
		name_editor.fit_text();
	}
}

void AnimationNodeBlendSpace1DEditor::_index_edit_focus_entered() {
	index_hint.focus();
}

void AnimationNodeBlendSpace1DEditor::_index_edit_focus_exited() {
	index_hint.blur();
}

void AnimationNodeBlendSpace1DEditor::_index_focus_cooldown_timeout() {
	index_hint.expire();
}

void AnimationNodeBlendSpace1DEditor::_show_indices_with_cooldown() {
	index_hint.flash();
}

void AnimationNodeBlendSpace1DEditor::_apply_theme() {
	surface.panel->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(SCENE_NAME(panel), CACHED_NAME("GraphBlendSpace")));
	set_button_icons(this, {
								   { tool_blend, "EditPivot" },
								   { tool_select, "ToolSelect" },
								   { tool_create, "EditKey" },
								   { tool_erase, "Remove" },
								   { snap, "SnapGrid" },
								   { point_row.open, "Edit" },
						   });
	mix.fill_blend_modes(this);
}

void AnimationNodeBlendSpace1DEditor::_notification(int p_what) {
	if (p_what == NOTIFICATION_THEME_CHANGED) {
		_apply_theme();
	}
}

void AnimationNodeBlendSpace1DEditor::register_members() {
	ClassRegistry::bind_method("_update_space", &AnimationNodeBlendSpace1DEditor::_update_space);
	ClassRegistry::bind_method("_update_tool_erase", &AnimationNodeBlendSpace1DEditor::_update_tool_erase);

	ClassRegistry::bind_method("_update_edited_point_pos", &AnimationNodeBlendSpace1DEditor::_update_edited_point_pos);
	ClassRegistry::bind_method("_update_edited_point_name", &AnimationNodeBlendSpace1DEditor::_update_edited_point_name);
	ClassRegistry::bind_method("_set_selected_point", &AnimationNodeBlendSpace1DEditor::_set_selected_point);
	ClassRegistry::bind_method("_show_indices_with_cooldown", &AnimationNodeBlendSpace1DEditor::_show_indices_with_cooldown);
}

void AnimationNodeBlendSpace1DEditor::_build_tools(Control *p_bar) {
	Ref<ButtonGroup> group;
	group.instantiate();
	tool_select = add_tool_button(p_bar, group, TTR("Select and move points.\nRMB: Create point at position clicked.\nShift+LMB+Drag: Set the blending position within the space.\nScroll: Increment or decrement index."));
	tool_select->set_pressed(true);
	tool_create = add_tool_button(p_bar, group, TTR("Create points."));
	tool_blend = add_tool_button(p_bar, group, TTR("Set the blending position within the space."));

	// The buttons are in the order of the TOOL_ values.
	int tool = TOOL_SELECT;
	for (Button *button : { tool_select, tool_create, tool_blend }) {
		button->connect(SCENE_NAME(pressed), member_callable(this, &AnimationNodeBlendSpace1DEditor::_tool_switch).bind(tool++));
	}

	tool_erase_sep = add_separator(p_bar);
	tool_erase = add_flat_button(p_bar, TTR("Erase points."));
	tool_erase->connect(SCENE_NAME(pressed), member_callable(this, &AnimationNodeBlendSpace1DEditor::_erase_selected));
	add_separator(p_bar);
}

void AnimationNodeBlendSpace1DEditor::_build_snap(Control *p_bar) {
	snap = add_toggle_button(p_bar, TTR("Enable snap and show grid."));
	snap->set_pressed(true);
	snap->connect(SCENE_NAME(pressed), member_callable(this, &AnimationNodeBlendSpace1DEditor::_snap_toggled));

	snap_value = add_snap_box(p_bar, TTRC("Grid Step"));
	add_separator(p_bar);
}

void AnimationNodeBlendSpace1DEditor::_build_mix_controls(Control *p_bar) {
	mix = MixControls::add_to(p_bar);
	const Callable changed = member_callable(this, &AnimationNodeBlendSpace1DEditor::_config_changed);
	mix.sync->connect(SCENE_NAME(item_selected), changed);
	mix.cycle_length->connect(SCENE_NAME(value_changed), changed);
	mix.blend_mode->connect(SCENE_NAME(item_selected), changed);
}

void AnimationNodeBlendSpace1DEditor::_build_point_row(Control *p_bar) {
	point_row = PointRow::add_to(p_bar);
	point_row.open->connect(SCENE_NAME(pressed), member_callable(this, &AnimationNodeBlendSpace1DEditor::_open_editor), CONNECT_DEFERRED);
	point_row.index->connect(SCENE_NAME(value_changed), member_callable(this, &AnimationNodeBlendSpace1DEditor::_edit_point_index));
	LineEdit *index_field = point_row.index->get_line_edit();
	index_field->connect(SCENE_NAME(focus_entered), member_callable(this, &AnimationNodeBlendSpace1DEditor::_index_edit_focus_entered));
	index_field->connect(SCENE_NAME(focus_exited), member_callable(this, &AnimationNodeBlendSpace1DEditor::_index_edit_focus_exited));

	edit_value = point_row.add_position_box(TTRC("Blend Point Position"));
	edit_value->connect(SCENE_NAME(value_changed), member_callable(this, &AnimationNodeBlendSpace1DEditor::_edit_point_pos));
}

void AnimationNodeBlendSpace1DEditor::_build_axis(Control *p_column) {
	HBoxContainer *row = heap_new(HBoxContainer);
	p_column->add_child(row);
	row->set_h_size_flags(SIZE_EXPAND_FILL);

	min_value = make_limit_box(-ABS_MAX, ABS_MAX - STEP_UNIT, TTRC("Min"), HORIZONTAL_ALIGNMENT_LEFT);
	label_value = make_axis_label_edit(TTRC("Value"), HORIZONTAL_ALIGNMENT_CENTER);
	max_value = make_limit_box(-ABS_MAX + STEP_UNIT, ABS_MAX, TTRC("Max"), HORIZONTAL_ALIGNMENT_RIGHT);
	add_axis_row(row, min_value, label_value, max_value);
}

void AnimationNodeBlendSpace1DEditor::_build_canvas() {
	VBoxContainer *column = heap_new(VBoxContainer);
	add_child(column);
	column->set_v_size_flags(SIZE_EXPAND_FILL);

	surface = Surface::add_to(column);
	surface.panel->set_v_size_flags(SIZE_EXPAND_FILL);
	surface.canvas->connect(SCENE_NAME(gui_input), member_callable(this, &AnimationNodeBlendSpace1DEditor::_blend_space_gui_input));
	surface.canvas->connect(SCENE_NAME(draw), member_callable(this, &AnimationNodeBlendSpace1DEditor::_blend_space_draw));
	_build_axis(column);
	_connect_axis_controls();
}

void AnimationNodeBlendSpace1DEditor::_connect_axis_controls() {
	const Callable changed = member_callable(this, &AnimationNodeBlendSpace1DEditor::_config_changed);
	for (SpinBox *box : { snap_value, min_value, max_value }) {
		box->connect(SCENE_NAME(value_changed), changed);
	}
	label_value->connect(SCENE_NAME(text_changed), member_callable(this, &AnimationNodeBlendSpace1DEditor::_labels_changed));
}

void AnimationNodeBlendSpace1DEditor::_build_popups() {
	add_menu.add_to(this);
	add_menu.menu->connect(SCENE_NAME(id_pressed), member_callable(this, &AnimationNodeBlendSpace1DEditor::_add_menu_type));
	add_menu.animations->connect("index_pressed", member_callable(this, &AnimationNodeBlendSpace1DEditor::_add_animation_type));
	add_menu.open_file->connect("file_selected", member_callable(this, &AnimationNodeBlendSpace1DEditor::_file_opened));

	index_hint.add_to(this, surface.canvas);
	index_hint.cooldown->connect("timeout", member_callable(this, &AnimationNodeBlendSpace1DEditor::_index_focus_cooldown_timeout));
}

AnimationNodeBlendSpace1DEditor::AnimationNodeBlendSpace1DEditor() {
	singleton = this;

	HFlowContainer *bar = heap_new(HFlowContainer);
	bar->set_h_size_flags(SIZE_EXPAND_FILL);
	add_child(bar);
	_build_tools(bar);
	_build_snap(bar);
	_build_mix_controls(bar);
	_build_point_row(bar);

	_build_canvas();
	_build_popups();
	set_custom_minimum_size(Size2(0, 150 * EDSCALE));
}
