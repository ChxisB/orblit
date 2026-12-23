/**************************************************************************/
/*  path_planar_editor_plugin.cpp                                         */

#include "path_planar_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/menu_button.h"

Path2DEditor::Path2DEditor() {
	_build_toolbar();
	add_child(toolbar);

	create_curve_button = heap_new(Button);
	create_curve_button->set_text(TTR("Create Curve"));
	create_curve_button->hide();
	create_curve_button->connect(SCENE_NAME(pressed), member_callable(this, &Path2DEditor::_create_curve));
	add_child(create_curve_button);
}

void Path2DEditor::_build_toolbar() {
	toolbar = heap_new(HBoxContainer);

	const String add_point_hint = vformat(TTR("%s+Click: Add Point"), keycode_get_string((Key)KeyModifierMask::CMD_OR_CTRL));
	curve_edit = _add_mode_button(TTR("Select Points") + "\n" + TTR("Shift+Drag: Select Control Points") + "\n" + add_point_hint + "\n" + TTR("Left Click: Split Segment (in curve)") + "\n" + TTR("Right Click: Delete Point"), MODE_EDIT);
	curve_edit->set_pressed(true);
	curve_edit->set_accessibility_name(TTRC("Select Points"));

	curve_edit_curve = _add_mode_button(TTR("Select Control Points (Shift+Drag)"), MODE_EDIT_CURVE);
	curve_edit_curve->set_accessibility_name(TTRC("Select Control Points"));

	curve_create = _add_mode_button(TTR("Add Point (in empty space)") + "\n" + TTR("Right Click: Delete Point"), MODE_CREATE);
	curve_create->set_accessibility_name(TTRC("Add Point (in empty space)"));

	curve_del = _add_mode_button(TTR("Delete Point"), MODE_DELETE);

	curve_close = _add_button(TTR("Close Curve"));
	curve_close->connect(SCENE_NAME(pressed), member_callable(this, &Path2DEditor::_mode_selected).bind(MODE_CLOSE));

	curve_clear_points = _add_button(TTR("Clear Points"));
	curve_clear_points->connect(SCENE_NAME(pressed), member_callable(this, &Path2DEditor::_confirm_clear_points));

	clear_points_dialog = heap_new(ConfirmationDialog);
	clear_points_dialog->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	clear_points_dialog->set_title(TTR("Please Confirm..."));
	clear_points_dialog->set_text(TTR("Remove all curve points?"));
	clear_points_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &Path2DEditor::_mode_selected).bind(MODE_CLEAR_POINTS));
	toolbar->add_child(clear_points_dialog);

	_build_options_menu();
}

void Path2DEditor::_build_options_menu() {
	handle_menu = heap_new(MenuButton);
	handle_menu->set_flat(false);
	handle_menu->set_theme_type_variation("FlatMenuButton");
	handle_menu->set_text(TTR("Options"));
	toolbar->add_child(handle_menu);

	PopupMenu *menu = handle_menu->get_popup();
	menu->add_check_item(TTR("Mirror Handle Angles"));
	menu->set_item_checked(HANDLE_OPTION_ANGLE, mirror_handle_angle);
	menu->add_check_item(TTR("Mirror Handle Lengths"));
	menu->set_item_checked(HANDLE_OPTION_LENGTH, mirror_handle_length);
	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &Path2DEditor::_handle_option_pressed));
}

Button *Path2DEditor::_add_button(const String &p_tooltip) {
	Button *button = heap_new(Button);
	button->set_theme_type_variation(SCENE_NAME(FlatButton));
	button->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	button->set_tooltip_text(p_tooltip);
	toolbar->add_child(button);
	return button;
}

Button *Path2DEditor::_add_mode_button(const String &p_tooltip, Mode p_mode) {
	Button *button = _add_button(p_tooltip);
	button->set_toggle_mode(true);
	button->connect(SCENE_NAME(pressed), member_callable(this, &Path2DEditor::_mode_selected).bind(p_mode));
	return button;
}

void Path2DEditor::_apply_icons() {
	const struct {
		Button *button;
		StringName icon;
	} icons[] = {
		{ curve_edit, CACHED_NAME("CurveEdit") },
		{ curve_edit_curve, CACHED_NAME("CurveCurve") },
		{ curve_create, CACHED_NAME("CurveCreate") },
		{ curve_del, CACHED_NAME("CurveDelete") },
		{ curve_close, CACHED_NAME("CurveClose") },
		{ curve_clear_points, CACHED_NAME("Clear") },
		{ create_curve_button, CACHED_NAME("Curve2D") },
	};
	for (const auto &entry : icons) {
		entry.button->set_button_icon(get_editor_theme_icon(entry.icon));
	}
}

void Path2DEditor::_notification(int p_what) {
	if (p_what == NOTIFICATION_THEME_CHANGED) {
		_apply_icons();
	}
}

void Path2DEditor::_mode_selected(int p_mode) {
	// These two buttons act on the curve and leave the tool as it was.
	if (p_mode == MODE_CLOSE) {
		_close_curve();
		return;
	}
	if (p_mode == MODE_CLEAR_POINTS) {
		_commit_clear_points();
		return;
	}
	if (p_mode >= MODE_CREATE && p_mode <= MODE_DELETE) {
		Button *const tools[] = { curve_create, curve_edit, curve_edit_curve, curve_del };
		for (int i = MODE_CREATE; i <= MODE_DELETE; i++) {
			tools[i]->set_pressed(i == p_mode);
		}
	}
	mode = Mode(p_mode);
}

void Path2DEditor::_close_curve() {
	const Ref<Curve2D> curve = node->get_curve();
	if (curve.is_null() || curve->get_point_count() < 3) {
		return;
	}
	const Vector2 first = curve->get_point_position(0);
	if (first.is_equal_approx(curve->get_point_position(curve->get_point_count() - 1))) {
		return;
	}
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Close the Curve"));
	undo_redo->add_do_method(curve.ptr(), "add_point", first);
	undo_redo->add_undo_method(curve.ptr(), "remove_point", curve->get_point_count());
	_commit_with_refresh(true);
}

void Path2DEditor::_commit_clear_points() {
	const Ref<Curve2D> curve = node->get_curve();
	if (curve.is_null() || curve->get_point_count() == 0) {
		return;
	}
	const PackedVector2Array points = curve->get_points().duplicate();

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Clear Curve Points"), UndoRedo::MERGE_DISABLE, node);
	undo_redo->add_do_method(this, "_clear_curve_points", node);
	undo_redo->add_undo_method(this, "_restore_curve_points", node, points);
	_commit_with_refresh(true);
}

void Path2DEditor::_commit_with_refresh(bool p_execute) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->add_do_method(canvas_item_editor, "update_viewport");
	undo_redo->add_undo_method(canvas_item_editor, "update_viewport");
	undo_redo->commit_action(p_execute);
}

void Path2DEditor::_handle_option_pressed(int p_option) {
	PopupMenu *menu = handle_menu->get_popup();
	switch (p_option) {
		case HANDLE_OPTION_ANGLE: {
			mirror_handle_angle = !menu->is_item_checked(p_option);
			menu->set_item_checked(p_option, mirror_handle_angle);
			// Lengths can only be mirrored along with angles.
			menu->set_item_disabled(HANDLE_OPTION_LENGTH, !mirror_handle_angle);
		} break;
		case HANDLE_OPTION_LENGTH: {
			mirror_handle_length = !menu->is_item_checked(p_option);
			menu->set_item_checked(p_option, mirror_handle_length);
		} break;
	}
}

void Path2DEditor::_create_curve() {
	RETURN_IF_NULL(node);

	Ref<Curve2D> curve;
	curve.instantiate();

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Create Curve in Path2D"));
	undo_redo->add_do_property(node, "curve", curve);
	undo_redo->add_undo_property(node, "curve", Ref<Curve2D>());
	undo_redo->add_do_method(this, "_update_toolbar");
	undo_redo->add_undo_method(this, "_update_toolbar");
	undo_redo->commit_action();
}

void Path2DEditor::_confirm_clear_points() {
	if (!node || node->get_curve().is_null() || node->get_curve()->get_point_count() == 0) {
		return;
	}
	clear_points_dialog->reset_size();
	clear_points_dialog->popup_centered();
}

void Path2DEditor::_clear_curve_points(Path2D *p_path) {
	if (!p_path || p_path->get_curve().is_null() || p_path->get_curve()->get_point_count() == 0) {
		return;
	}
	p_path->get_curve()->clear_points();
	// An empty path is ready for new points.
	if (node == p_path) {
		_mode_selected(MODE_CREATE);
	}
}

void Path2DEditor::_restore_curve_points(Path2D *p_path, const PackedVector2Array &p_points) {
	if (!p_path || p_path->get_curve().is_null()) {
		return;
	}
	const Ref<Curve2D> curve = p_path->get_curve();
	if (curve->get_point_count() > 0) {
		curve->clear_points();
	}
	// Each point is stored as its in handle, its out handle and its position.
	for (int i = 0; i < p_points.size(); i += 3) {
		curve->add_point(p_points[i + 2], p_points[i], p_points[i + 1]);
	}
	if (node == p_path) {
		_mode_selected(MODE_EDIT);
	}
}

bool Path2DEditor::_can_edit_curve() const {
	if (!node || !node->is_visible_in_stage() || node->get_curve().is_null()) {
		return false;
	}
	const Viewport *viewport = node->get_viewport();
	return !viewport || viewport->is_visible_subviewport();
}

Transform2D Path2DEditor::_curve_to_screen() const {
	return canvas_item_editor->get_canvas_transform() * node->get_screen_transform();
}

void Path2DEditor::forward_canvas_draw_over_viewport(Control *p_overlay) {
	if (!_can_edit_curve()) {
		return;
	}
	const Size2 point_size = get_editor_theme_icon(CACHED_NAME("EditorPathSharpHandle"))->get_size();
	// Points and control handles are all drawn with this one texture.
	const Ref<Texture2D> handle_icon = get_editor_theme_icon(CACHED_NAME("EditorCurveHandle"));
	handles.lay_out(node->get_curve(), _curve_to_screen(), point_size, handle_icon->get_size());

	if (on_edge) {
		const Ref<Texture2D> add_icon = get_editor_theme_icon(CACHED_NAME("EditorHandleAdd"));
		p_overlay->draw_texture(add_icon, edge_point - add_icon->get_size() * 0.5);
	}
	painter.paint(canvas_item_editor->get_viewport_control()->get_canvas_item(), handles, handle_icon->get_rid());
}

void Path2DEditor::_node_visibility_changed() {
	if (!node) {
		return;
	}
	canvas_item_editor->update_viewport();
	_update_toolbar();
}

void Path2DEditor::_update_toolbar() {
	if (!node) {
		return;
	}
	const bool has_curve = node->get_curve().is_valid();
	toolbar->set_visible(has_curve);
	create_curve_button->set_visible(!has_curve);
}

void Path2DEditor::edit(Entity *p_path) {
	if (!canvas_item_editor) {
		canvas_item_editor = CanvasItemEditor::get_singleton();
	}
	if (action != ACTION_NONE) {
		_cancel_current_action();
	}

	const Callable on_visibility = member_callable(this, &Path2DEditor::_node_visibility_changed);
	if (p_path) {
		node = Object::cast_to<Path2D>(p_path);
		_update_toolbar();
		if (!node->is_connected(SCENE_NAME(visibility_changed), on_visibility)) {
			node->connect(SCENE_NAME(visibility_changed), on_visibility);
		}
	} else {
		// The node may have been deleted at this point.
		if (node && node->is_connected(SCENE_NAME(visibility_changed), on_visibility)) {
			node->disconnect(SCENE_NAME(visibility_changed), on_visibility);
		}
		node = nullptr;
	}
	canvas_item_editor->update_viewport();
}

void Path2DEditor::register_members() {
	ClassRegistry::bind_method(D_METHOD("_update_toolbar"), &Path2DEditor::_update_toolbar);
	ClassRegistry::bind_method(D_METHOD("_clear_curve_points"), &Path2DEditor::_clear_curve_points);
	ClassRegistry::bind_method(D_METHOD("_restore_curve_points"), &Path2DEditor::_restore_curve_points);
}

bool Path2DEditorPlugin::forward_canvas_gui_input(const Ref<InputEvent> &p_event) {
	return path2d_editor->forward_gui_input(p_event);
}

void Path2DEditorPlugin::forward_canvas_draw_over_viewport(Control *p_overlay) {
	path2d_editor->forward_canvas_draw_over_viewport(p_overlay);
}

String Path2DEditorPlugin::get_plugin_name() const {
	return "Path2D";
}

bool Path2DEditorPlugin::handles(Object *p_object) const {
	return p_object->is_class("Path2D");
}

void Path2DEditorPlugin::edit(Object *p_object) {
	path2d_editor->edit(Object::cast_to<Entity>(p_object));
}

void Path2DEditorPlugin::make_visible(bool p_visible) {
	if (p_visible) {
		path2d_editor->show();
	} else {
		path2d_editor->hide();
		path2d_editor->edit(nullptr);
	}
}

Path2DEditorPlugin::Path2DEditorPlugin() {
	path2d_editor = heap_new(Path2DEditor);
	CanvasItemEditor::get_singleton()->add_control_to_menu_panel(path2d_editor);
	path2d_editor->hide();
}
