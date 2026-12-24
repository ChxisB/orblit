/**************************************************************************/
/*  abstract_polygon_planar_editor_input.cpp                              */

#include "core/math/geometry_planar.h"
#include "core/os/keyboard.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/scene/planar/abstract_polygon_planar_editor.h"
#include "editor/scene/planar/polygon_edit_rules.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/dialogs.h"

// A modified click belongs to the canvas, for panning and box selection.
static bool is_modified_click(const InputEventMouseButton &in_button) {
	return in_button.is_meta_pressed() || in_button.is_ctrl_pressed() || in_button.is_shift_pressed() || in_button.is_alt_pressed();
}

bool AbstractPolygon2DEditor::_is_node_shown() const {
	if (!_get_node() || !_get_node()->is_visible_in_stage()) {
		return false;
	}
	Viewport *viewport = _get_node()->get_viewport();
	return !viewport || viewport->is_visible_subviewport();
}

bool AbstractPolygon2DEditor::_edits_points() const {
	return mode == MODE_EDIT || (_is_line() && mode == MODE_CREATE);
}

Transform2D AbstractPolygon2DEditor::_get_node_to_canvas() const {
	return canvas_item_editor->get_canvas_transform() * _get_node()->get_screen_transform();
}

Vector2 AbstractPolygon2DEditor::_snap_to_node(const Vector2 &in_screen) const {
	const Vector2 on_canvas = canvas_item_editor->get_canvas_transform().affine_inverse().xform(in_screen);
	const Vector2 snapped = canvas_item_editor->get_canvas_item_manipulator()->snap_point(on_canvas);
	return _get_node()->get_screen_transform().affine_inverse().xform(snapped);
}

AbstractPolygon2DEditor::PosVertex AbstractPolygon2DEditor::closest_point(const Vector2 &in_pos_arg) const {
	real_t closest_distance = GET_EDITOR_SETTING("editors/polygon_editor/point_grab_radius");
	const Transform2D to_screen = _get_node_to_canvas();
	PosVertex closest;

	const int count = _get_polygon_count();
	for (int j = 0; j < count; j++) {
		const Vector<Vector2> points = _get_polygon(j);
		const Vector2 offset = _get_offset(j);
		for (int i = 0; i < points.size(); i++) {
			const Vector2 on_screen = to_screen.xform(points[i] + offset);
			const real_t distance = on_screen.distance_to(in_pos_arg);
			if (distance < closest_distance) {
				closest_distance = distance;
				closest = PosVertex(j, i, on_screen);
			}
		}
	}
	return closest;
}

AbstractPolygon2DEditor::PosVertex AbstractPolygon2DEditor::closest_edge_point(const Vector2 &in_pos_arg) const {
	const real_t grab_radius = GET_EDITOR_SETTING("editors/polygon_editor/point_grab_radius");
	// Near its ends an edge gives way to the points there.
	const real_t end_margin_squared = (grab_radius * 2) * (grab_radius * 2);
	const Transform2D to_screen = _get_node_to_canvas();
	real_t closest_distance = grab_radius;
	PosVertex closest;

	const int count = _get_polygon_count();
	for (int j = 0; j < count; j++) {
		const Vector<Vector2> points = _get_polygon(j);
		const Vector2 offset = _get_offset(j);
		const int edges = points.size() - (_is_line() ? 1 : 0);
		for (int i = 0; i < edges; i++) {
			const Vector2 from = to_screen.xform(points[i] + offset);
			const Vector2 to = to_screen.xform(points[(i + 1) % points.size()] + offset);
			const Vector2 on_edge = Geometry2D::get_closest_point_to_segment(in_pos_arg, from, to);
			if (on_edge.distance_squared_to(from) < end_margin_squared || on_edge.distance_squared_to(to) < end_margin_squared) {
				continue;
			}
			const real_t distance = on_edge.distance_to(in_pos_arg);
			if (distance < closest_distance) {
				closest_distance = distance;
				closest = PosVertex(j, i, on_edge);
			}
		}
	}
	return closest;
}

bool AbstractPolygon2DEditor::forward_gui_input(const Ref<InputEvent> &in_event) {
	if (!_polygon_editing_enabled || !_is_node_shown()) {
		return false;
	}
	const Ref<InputEventMouseButton> button = in_event;
	if (!_has_resource()) {
		return _resourceless_input(button);
	}
	if (CanvasItemEditor::get_singleton()->get_current_tool() != CanvasItemManipulator::TOOL_SELECT) {
		return false;
	}
	if (button.is_valid()) {
		return _button_input(button);
	}
	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid()) {
		_motion_input(**motion);
		return false;
	}
	const Ref<InputEventKey> key = in_event;
	return key.is_valid() && key->is_pressed() && _key_input(key->get_keycode());
}

bool AbstractPolygon2DEditor::_resourceless_input(const Ref<InputEventMouseButton> &in_button) {
	const bool is_left = in_button.is_valid() && in_button->get_button_index() == MouseButton::LEFT;
	if (is_left && in_button->is_pressed()) {
		create_resource->set_text(String("No polygon resource on this node.\nCreate and assign one?"));
		create_resource->popup_centered();
	}
	return is_left;
}

bool AbstractPolygon2DEditor::_button_input(const Ref<InputEventMouseButton> &in_button) {
	const Vector2 screen = in_button->get_position();
	const Pointer pointer = { screen, _snap_to_node(screen), _get_node_to_canvas() };

	ButtonResult result = _edit_button(**in_button, pointer);
	if (result == ButtonResult::PASS_ON) {
		result = _create_button(**in_button, pointer);
	}
	if (result == ButtonResult::PASS_ON) {
		result = _center_button(**in_button, pointer);
	}
	return result == ButtonResult::TAKEN;
}

// Grabbing, inserting and erasing the points that exist.
AbstractPolygon2DEditor::ButtonResult AbstractPolygon2DEditor::_edit_button(const InputEventMouseButton &in_button, const Pointer &in_pointer) {
	const MouseButton index = in_button.get_button_index();
	if (mode == MODE_DELETE) {
		return index == MouseButton::LEFT && in_button.is_pressed() ? _erase_closest(in_pointer.screen) : ButtonResult::PASS_ON;
	}
	if (!_edits_points()) {
		return ButtonResult::PASS_ON;
	}
	if (index == MouseButton::LEFT) {
		return in_button.is_pressed() ? _press_point(in_button, in_pointer) : _release_point(in_pointer);
	}
	if (index != MouseButton::RIGHT || !in_button.is_pressed()) {
		return ButtonResult::PASS_ON;
	}
	if (edited_point.valid()) {
		_cancel_drag();
		return ButtonResult::TAKEN;
	}
	return _erase_closest(in_pointer.screen);
}

AbstractPolygon2DEditor::ButtonResult AbstractPolygon2DEditor::_press_point(const InputEventMouseButton &in_button, const Pointer &in_pointer) {
	if (is_modified_click(in_button)) {
		return ButtonResult::LEFT_TO_CANVAS;
	}
	const PosVertex closest = closest_point(in_pointer.screen);
	if (closest.valid()) {
		_grab_point(closest, in_pointer);
		return ButtonResult::TAKEN;
	}
	selected_point = Vertex();
	const PosVertex edge = closest_edge_point(in_pointer.screen);
	if (!edge.valid()) {
		return ButtonResult::PASS_ON;
	}
	_insert_on_edge(edge, in_pointer);
	return ButtonResult::TAKEN;
}

void AbstractPolygon2DEditor::_grab_point(const PosVertex &in_closest, const Pointer &in_pointer) {
	original_mouse_pos = in_pointer.screen;
	pre_move_edit = _get_polygon(in_closest.polygon);
	edited_point = PosVertex(in_closest, in_pointer.to_screen.affine_inverse().xform(in_closest.pos));
	selected_point = in_closest;
	edge_point = PosVertex();
	canvas_item_editor->update_viewport();
}

void AbstractPolygon2DEditor::_insert_on_edge(const PosVertex &in_edge, const Pointer &in_pointer) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	Vector<Vector2> points = _get_polygon(in_edge.polygon);

	// A polygon that is still short of points grows at its end.
	if (points.size() < _min_point_count()) {
		points.push_back(in_pointer.local);
		undo_redo->create_action(TTR("Edit Polygon"));
		selected_point = Vertex(in_edge.polygon, points.size());
	} else {
		edited_point = PosVertex(in_edge.polygon, in_edge.vertex + 1, in_pointer.to_screen.affine_inverse().xform(in_edge.pos));
		points.insert(edited_point.vertex, edited_point.pos);
		pre_move_edit = points;
		selected_point = edited_point;
		edge_point = PosVertex();
		undo_redo->create_action(TTR("Insert Point"));
	}
	_action_set_polygon(in_edge.polygon, points);
	_commit_action();
}

// The drag becomes one undo step, unless the pointer never moved.
AbstractPolygon2DEditor::ButtonResult AbstractPolygon2DEditor::_release_point(const Pointer &in_pointer) {
	if (!edited_point.valid()) {
		return ButtonResult::PASS_ON;
	}
	if (original_mouse_pos != in_pointer.screen) {
		Vector<Vector2> vertices = _get_polygon(edited_point.polygon);
		RETURN_VALUE_IF_BAD_INDEX(edited_point.vertex, vertices.size(), ButtonResult::LEFT_TO_CANVAS);
		vertices.write[edited_point.vertex] = edited_point.pos - _get_offset(edited_point.polygon);

		EditorUndoRedoManager::get_singleton()->create_action(TTR("Edit Polygon"));
		_action_set_polygon(edited_point.polygon, pre_move_edit, vertices);
		_commit_action();
	}
	edited_point = PosVertex();
	return ButtonResult::TAKEN;
}

AbstractPolygon2DEditor::ButtonResult AbstractPolygon2DEditor::_erase_closest(const Vector2 &in_screen) {
	const PosVertex closest = closest_point(in_screen);
	if (!closest.valid()) {
		return ButtonResult::PASS_ON;
	}
	remove_point(closest);
	return ButtonResult::TAKEN;
}

AbstractPolygon2DEditor::ButtonResult AbstractPolygon2DEditor::_create_button(const InputEventMouseButton &in_button, const Pointer &in_pointer) {
	if (mode != MODE_CREATE || !in_button.is_pressed()) {
		return ButtonResult::PASS_ON;
	}
	if (in_button.get_button_index() == MouseButton::LEFT) {
		_place_point(in_pointer);
		return ButtonResult::TAKEN;
	}
	if (in_button.get_button_index() == MouseButton::RIGHT && wip_active) {
		return _wip_undo() ? ButtonResult::TAKEN : ButtonResult::LEFT_TO_CANVAS;
	}
	return ButtonResult::PASS_ON;
}

void AbstractPolygon2DEditor::_place_point(const Pointer &in_pointer) {
	// A line has no drawing state, so each point is its own undo step.
	if (_is_line()) {
		Vector<Vector2> points = _get_polygon(0);
		points.push_back(in_pointer.local);
		EditorUndoRedoManager::get_singleton()->create_action(TTR("Insert Point"));
		_action_set_polygon(0, points);
		_commit_action();
	} else if (!wip_active) {
		_start_wip(in_pointer.local);
	} else {
		_extend_wip(in_pointer);
	}
}

void AbstractPolygon2DEditor::_start_wip(const Vector2 &in_local) {
	wip.clear();
	wip.push_back(in_local);
	wip_active = true;
	_wip_changed();
	edited_point = PosVertex(-1, 1, in_local);
	canvas_item_editor->update_viewport();
	hover_point = Vertex();
	selected_point = Vertex(0);
	edge_point = PosVertex();
}

// A click on the first point closes the polygon. Any other click adds a point.
void AbstractPolygon2DEditor::_extend_wip(const Pointer &in_pointer) {
	const real_t grab_radius = GET_EDITOR_SETTING("editors/polygon_editor/point_grab_radius");
	if (wip.size() > 1 && in_pointer.to_screen.xform(wip[0]).distance_to(in_pointer.to_screen.xform(in_pointer.local)) < grab_radius) {
		_wip_close();
		return;
	}
	wip.push_back(in_pointer.local);
	_wip_changed();
	edited_point = PosVertex(-1, wip.size(), in_pointer.local);
	selected_point = Vertex(wip.size() - 1);
	canvas_item_editor->update_viewport();
}

AbstractPolygon2DEditor::ButtonResult AbstractPolygon2DEditor::_center_button(const InputEventMouseButton &in_button, const Pointer &in_pointer) {
	if (!edit_origin_and_center) {
		return ButtonResult::PASS_ON;
	}
	if (in_button.get_button_index() == MouseButton::RIGHT && center_drag) {
		_commit_drag();
	}
	if (in_button.get_button_index() != MouseButton::LEFT) {
		return ButtonResult::PASS_ON;
	}
	if (is_modified_click(in_button)) {
		return ButtonResult::LEFT_TO_CANVAS;
	}
	if (center_drag) {
		return _commit_drag() ? ButtonResult::TAKEN : ButtonResult::LEFT_TO_CANVAS;
	}
	return in_button.is_pressed() ? _grab_center(in_pointer) : ButtonResult::PASS_ON;
}

AbstractPolygon2DEditor::ButtonResult AbstractPolygon2DEditor::_grab_center(const Pointer &in_pointer) {
	const real_t grab_radius = GET_EDITOR_SETTING("editors/polygon_editor/point_grab_radius");
	const Vector2 center = in_pointer.to_screen.xform(_get_geometric_center());
	if ((in_pointer.screen - center).length() < grab_radius) {
		pre_center_move_edit = _get_polygons();
		center_drag_origin = in_pointer.local;
		center_drag = true;
		return ButtonResult::TAKEN;
	}
	return ButtonResult::PASS_ON;
}

void AbstractPolygon2DEditor::_motion_input(const InputEventMouseMotion &in_motion) {
	const Vector2 screen = in_motion.get_position();
	if (center_drag) {
		_drag_center(_snap_to_node(screen));
	} else if (edited_point.valid() && (wip_active || in_motion.get_button_mask().has_flag(MouseButtonMask::LEFT))) {
		_drag_point(_snap_to_node(screen), in_motion.is_shift_pressed());
	} else if (_edits_points()) {
		_update_hover(screen);
	}
}

void AbstractPolygon2DEditor::_drag_center(const Vector2 &in_local) {
	const Vector2 delta = center_drag_origin - in_local;
	const int count = _get_polygon_count();
	for (int i = 0; i < count; i++) {
		_set_polygon(i, PolygonEditRules::move_points(_get_polygon(i), -delta));
	}
	center_drag_origin = in_local;
}

void AbstractPolygon2DEditor::_drag_point(Vector2 in_local, bool in_shift) {
	// Shift locks the point to one axis. A polygon that is still being drawn can lack an
	// earlier position to lock to.
	const int anchor = selected_point.vertex;
	if (in_shift && mode == MODE_EDIT && anchor >= 0 && anchor < pre_move_edit.size()) {
		in_local = PolygonEditRules::lock_to_axis(in_local, pre_move_edit[anchor]);
	}
	edited_point = PosVertex(edited_point, in_local);

	if (!wip_active) {
		Vector<Vector2> vertices = _get_polygon(edited_point.polygon);
		RETURN_IF_BAD_INDEX(edited_point.vertex, vertices.size());
		vertices.write[edited_point.vertex] = in_local - _get_offset(edited_point.polygon);
		_set_polygon(edited_point.polygon, vertices);
	}
	canvas_item_editor->update_viewport();
}

// Marks the point under the pointer, or else the place on an edge where one would go.
void AbstractPolygon2DEditor::_update_hover(const Vector2 &in_screen) {
	const PosVertex hovered = closest_point(in_screen);
	if (hover_point != hovered) {
		hover_point = hovered;
		canvas_item_editor->update_viewport();
	}
	const PosVertex edge = hover_point.valid() ? PosVertex() : closest_edge_point(in_screen);
	if (edge.valid()) {
		hover_point = Vertex();
		edge_point = edge;
		canvas_item_editor->update_viewport();
	} else if (edge_point.valid()) {
		edge_point = PosVertex();
		canvas_item_editor->update_viewport();
	}
}

bool AbstractPolygon2DEditor::_key_input(Key in_key) {
	if (wip_active) {
		return _wip_key(in_key);
	}
	if (edited_point.valid() && in_key == Key::ESCAPE) {
		_cancel_drag();
		return true;
	}
	if (in_key != Key::KEY_DELETE || (!edited_point.valid() && !selected_point.valid())) {
		return false;
	}
	if (edited_point.valid()) {
		remove_point(edited_point);
	} else {
		remove_point(selected_point);
	}
	edited_point = PosVertex();
	selected_point = Vertex();
	return true;
}

bool AbstractPolygon2DEditor::_wip_key(Key in_key) {
	switch (in_key) {
		case Key::BACKSPACE:
			return _wip_undo();
		case Key::ENTER:
			_wip_close();
			return true;
		case Key::ESCAPE:
		case Key::KEY_DELETE:
			_wip_cancel();
			return true;
		default:
			return false;
	}
}
