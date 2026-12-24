/**************************************************************************/
/*  abstract_polygon_planar_editor.cpp                                    */

#include "abstract_polygon_planar_editor.h"

#include "core/object/callable_mp.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "editor/scene/planar/polygon_edit_rules.h"
#include "scene/stage/stage.h"
#include "scene/ui/button.h"
#include "scene/ui/dialogs.h"

bool AbstractPolygon2DEditor::_is_line() const {
	return false;
}

bool AbstractPolygon2DEditor::_has_uv() const {
	return false;
}

int AbstractPolygon2DEditor::_get_polygon_count() const {
	return 1;
}

Vector2 AbstractPolygon2DEditor::_get_offset(int in_idx_arg) const {
	return Vector2();
}

Variant AbstractPolygon2DEditor::_get_polygon(int in_idx_arg) const {
	return _get_node()->get("polygon");
}

void AbstractPolygon2DEditor::_set_polygon(int in_idx_arg, const Variant &in_polygon) const {
	_get_node()->set("polygon", in_polygon);
}

Vector2 AbstractPolygon2DEditor::_get_geometric_center() const {
	return PolygonEditRules::get_area_center(_get_polygons());
}

void AbstractPolygon2DEditor::_action_add_polygon(const Variant &in_polygon) {
	_action_set_polygon(0, in_polygon);
}

void AbstractPolygon2DEditor::_action_remove_polygon(int in_idx_arg) {
	_action_set_polygon(in_idx_arg, _get_polygon(in_idx_arg), Vector<Vector2>());
}

void AbstractPolygon2DEditor::_action_set_polygon(int in_idx_arg, const Variant &in_polygon) {
	_action_set_polygon(in_idx_arg, _get_polygon(in_idx_arg), in_polygon);
}

void AbstractPolygon2DEditor::_action_set_polygon(int in_idx_arg, const Variant &in_previous, const Variant &in_polygon) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->add_do_method(_get_node(), "set_polygon", in_polygon);
	undo_redo->add_undo_method(_get_node(), "set_polygon", in_previous);
}

void AbstractPolygon2DEditor::_commit_action() {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->add_do_method(canvas_item_editor, "update_viewport");
	undo_redo->add_undo_method(canvas_item_editor, "update_viewport");
	undo_redo->commit_action();
}

bool AbstractPolygon2DEditor::_has_resource() const {
	return true;
}

void AbstractPolygon2DEditor::_create_resource() {
}

int AbstractPolygon2DEditor::_min_point_count() const {
	return _is_line() ? 2 : 3;
}

Vector<Vector<Vector2>> AbstractPolygon2DEditor::_get_polygons() const {
	Vector<Vector<Vector2>> polygons;
	const int count = _get_polygon_count();
	for (int i = 0; i < count; i++) {
		polygons.push_back(_get_polygon(i));
	}
	return polygons;
}

bool AbstractPolygon2DEditor::_is_empty() const {
	if (!_get_node()) {
		return true;
	}
	for (const Vector<Vector2> &points : _get_polygons()) {
		if (!points.is_empty()) {
			return false;
		}
	}
	return true;
}

void AbstractPolygon2DEditor::_set_mode(int in_mode) {
	mode = in_mode;
	button_create->set_pressed(mode == MODE_CREATE);
	button_edit->set_pressed(mode == MODE_EDIT);
	button_delete->set_pressed(mode == MODE_DELETE);
}

void AbstractPolygon2DEditor::_menu_option(int in_option) {
	switch (in_option) {
		case MODE_CREATE: {
			_set_mode(MODE_CREATE);
		} break;
		case MODE_EDIT:
		case MODE_DELETE: {
			_wip_close();
			_set_mode(in_option);
		} break;
		case CENTER_POLY: {
			_wip_close();
			_move_origin_to_center();
		} break;
	}
}

// The points move against the node, so the shape stays where it is on the canvas.
void AbstractPolygon2DEditor::_move_origin_to_center() {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Move Origin to Geometric Center"));

	const Vector2 center = _get_geometric_center();
	const int count = _get_polygon_count();
	for (int i = 0; i < count; i++) {
		const Vector<Vector2> points = _get_polygon(i);
		_action_set_polygon(i, points, PolygonEditRules::move_points(points, -center));
	}

	Entity2D *node = _get_node();
	const Vector2 position = node->get_position();
	undo_redo->add_do_method(node, "set_position", position + node->get_transform().basis_xform(center));
	undo_redo->add_undo_method(node, "set_position", position);
	_commit_action();
}

void AbstractPolygon2DEditor::_wip_changed() {
	// A line has no closing step, so the node follows the drawing.
	if (wip_active && _is_line()) {
		_set_polygon(0, wip);
	}
}

void AbstractPolygon2DEditor::_clear_edit_state() {
	wip.clear();
	wip_active = false;
	edited_point = PosVertex();
	hover_point = Vertex();
	selected_point = Vertex();
	center_drag = false;
}

void AbstractPolygon2DEditor::_wip_cancel() {
	_clear_edit_state();
	canvas_item_editor->update_viewport();
}

void AbstractPolygon2DEditor::_commit_new_polygon() {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Create Polygon"));
	_action_add_polygon(wip);
	if (_has_uv()) {
		undo_redo->add_do_method(_get_node(), "set_uv", Vector<Vector2>());
		undo_redo->add_undo_method(_get_node(), "set_uv", _get_node()->get("uv"));
	}
	_commit_action();
}

void AbstractPolygon2DEditor::_wip_close() {
	if (!wip_active) {
		return;
	}
	if (_is_line()) {
		_set_polygon(0, wip);
	} else if (wip.size() >= _min_point_count()) {
		_commit_new_polygon();
	} else {
		return; // Too few points for a polygon, so drawing goes on.
	}
	_set_mode(MODE_EDIT);
	_clear_edit_state();
}

bool AbstractPolygon2DEditor::_wip_undo() {
	if (!wip_active || selected_point.polygon != -1) {
		const Vertex active_point = get_active_point();
		if (!active_point.valid()) {
			return false;
		}
		remove_point(active_point);
		return true;
	}
	if (wip.size() == 1) {
		_wip_cancel();
		return true;
	}
	if (wip.size() <= selected_point.vertex) {
		return false;
	}
	wip.remove_at(selected_point.vertex);
	_wip_changed();
	selected_point = Vertex(wip.size() - 1);
	canvas_item_editor->update_viewport();
	return true;
}

bool AbstractPolygon2DEditor::_commit_drag() {
	center_drag = false;
	const int n_polygons = _get_polygon_count();
	RETURN_VALUE_IF(pre_center_move_edit.size() != n_polygons, false);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Move Geometric Center"));
	for (int i = 0; i < n_polygons; i++) {
		_action_set_polygon(i, pre_center_move_edit[i], _get_polygon(i));
	}
	pre_center_move_edit.clear();
	_commit_action();
	return true;
}

void AbstractPolygon2DEditor::_cancel_drag() {
	edited_point = PosVertex();
	_set_polygon(0, pre_move_edit);
	canvas_item_editor->update_viewport();
}

// A polygon that would get too few points is removed as a whole.
void AbstractPolygon2DEditor::remove_point(const Vertex &in_vertex) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	Vector<Vector2> points = _get_polygon(in_vertex.polygon);

	if (points.size() > _min_point_count()) {
		points.remove_at(in_vertex.vertex);
		undo_redo->create_action(TTR("Edit Polygon (Remove Point)"));
		_action_set_polygon(in_vertex.polygon, points);
	} else {
		undo_redo->create_action(TTR("Remove Polygon And Point"));
		_action_remove_polygon(in_vertex.polygon);
	}
	_commit_action();

	if (_is_empty()) {
		_menu_option(MODE_CREATE);
	}
	hover_point = Vertex();
	if (selected_point == in_vertex) {
		selected_point = Vertex();
	}
}

AbstractPolygon2DEditor::Vertex AbstractPolygon2DEditor::get_active_point() const {
	return hover_point.valid() ? hover_point : selected_point;
}

void AbstractPolygon2DEditor::disable_polygon_editing(bool in_disable, const String &in_reason) {
	_polygon_editing_enabled = !in_disable;

	const struct {
		Button *button;
		const char *tooltip;
	} tools[] = {
		{ button_create, TTRC("Create points.") },
		{ button_edit, TTRC("Edit points.\nLMB: Move Point\nRMB: Erase Point") },
		{ button_delete, TTRC("Erase points.") },
		{ button_center, TTRC("Move center of gravity to geometric center.") },
	};
	for (const auto &tool : tools) {
		tool.button->set_disabled(in_disable);
		tool.button->set_tooltip_text(in_disable ? in_reason : String(tool.tooltip));
	}
}

void AbstractPolygon2DEditor::set_edit_origin_and_center(bool in_enabled) {
	edit_origin_and_center = in_enabled;
	if (button_center) {
		button_center->set_visible(edit_origin_and_center);
	}
}

void AbstractPolygon2DEditor::edit(Entity *in_polygon) {
	if (!canvas_item_editor) {
		canvas_item_editor = CanvasItemEditor::get_singleton();
	}
	_set_node(in_polygon);
	if (in_polygon) {
		// An empty node has nothing to edit yet.
		_menu_option(_is_empty() ? MODE_CREATE : MODE_EDIT);
		_clear_edit_state();
	}
	canvas_item_editor->update_viewport();
}

void AbstractPolygon2DEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			disable_polygon_editing(false, String());
			button_edit->set_pressed(true);
			get_stage()->connect("entity_removed", member_callable(this, &AbstractPolygon2DEditor::_node_removed));
			create_resource->connect(SCENE_NAME(confirmed), member_callable(this, &AbstractPolygon2DEditor::_create_resource));
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			button_create->set_button_icon(get_editor_theme_icon(CACHED_NAME("CurveCreate")));
			button_edit->set_button_icon(get_editor_theme_icon(CACHED_NAME("CurveEdit")));
			button_delete->set_button_icon(get_editor_theme_icon(CACHED_NAME("CurveDelete")));
			button_center->set_button_icon(get_editor_theme_icon(CACHED_NAME("CurveCenter")));
		} break;
	}
}

void AbstractPolygon2DEditor::_node_removed(Entity *in_node_arg) {
	if (in_node_arg == _get_node()) {
		edit(nullptr);
		hide();
		canvas_item_editor->update_viewport();
	}
}

Button *AbstractPolygon2DEditor::_add_tool_button(int in_option) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	add_child(button);
	button->connect(SCENE_NAME(pressed), member_callable(this, &AbstractPolygon2DEditor::_menu_option).bind(in_option));
	return button;
}

Button *AbstractPolygon2DEditor::_add_mode_button(int in_mode, const String &in_name) {
	Button *button = _add_tool_button(in_mode);
	button->set_accessibility_name(in_name);
	button->set_toggle_mode(true);
	return button;
}

AbstractPolygon2DEditor::AbstractPolygon2DEditor(bool in_wip_destructive) {
	wip_destructive = in_wip_destructive;

	button_create = _add_mode_button(MODE_CREATE, TTRC("Create Polygon Points"));
	button_edit = _add_mode_button(MODE_EDIT, TTRC("Edit Polygon Points"));
	button_delete = _add_mode_button(MODE_DELETE, TTRC("Delete Polygon Points"));
	button_center = _add_tool_button(CENTER_POLY);
	button_center->set_visible(edit_origin_and_center);

	create_resource = heap_new(ConfirmationDialog);
	create_resource->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	add_child(create_resource);
	create_resource->set_ok_button_text(TTR("Create"));
}

bool AbstractPolygon2DEditorPlugin::handles(Object *in_object) const {
	return in_object->is_class(klass);
}

void AbstractPolygon2DEditorPlugin::edit(Object *in_object) {
	Entity *polygon_node = Object::cast_to<Entity>(in_object);
	polygon_editor->edit(polygon_node);
	make_visible(polygon_node != nullptr);
}

void AbstractPolygon2DEditorPlugin::make_visible(bool in_visible) {
	polygon_editor->set_visible(in_visible);
	if (!in_visible) {
		polygon_editor->edit(nullptr);
	}
}

AbstractPolygon2DEditorPlugin::AbstractPolygon2DEditorPlugin(AbstractPolygon2DEditor *in_polygon_editor, const String &in_class) :
		polygon_editor(in_polygon_editor),
		klass(in_class) {
	CanvasItemEditor::get_singleton()->add_control_to_menu_panel(polygon_editor);
	polygon_editor->hide();
}
