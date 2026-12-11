/**************************************************************************/
/*  canvas_item_editor_plugin.cpp                                         */

#include "canvas_item_editor_plugin.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "core/string/translation_system.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/debugger/editor_debugger_node.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_main_screen.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_context_menu_plugin.h"
#include "editor/plugins/editor_plugin_list.h"
#include "editor/run/editor_run_bar.h"
#include "editor/scene/canvas_item_snap_dialog.h"
#include "editor/scene/ui/control_editor_plugin.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "editor/translations/editor_translation_preview_button.h"
#include "editor/translations/editor_translation_preview_menu.h"
#include "editor/widgets/create_dialog.h"
#include "editor/widgets/editor_quick_open_dialog.h"
#include "editor/widgets/editor_toaster.h"
#include "editor/widgets/editor_toolbar_group.h"
#include "editor/widgets/editor_zoom_widget.h"
#include "scene/debugger/canvas_item_manipulator.h"
#include "scene/debugger/debugger_helpers.h"
#include "scene/planar/audio_stream_player_planar.h"
#include "scene/planar/mesh_instance_planar.h"
#include "scene/planar/physics/touch_screen_button.h"
#include "scene/planar/polygon_planar.h"
#include "scene/planar/skeleton_planar.h"
#include "scene/planar/sprite_planar.h"
#include "scene/property_utils.h"
#include "scene/resources/gradient.h"
#include "scene/resources/prefab.h"
#include "scene/resources/style_box_texture.h"
#include "scene/stage/canvas_layer.h"
#include "scene/stage/stage.h"
#include "scene/stage/timer.h"
#include "scene/stage/window.h"
#include "scene/ui/base_button.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/grid_container.h"
#include "scene/ui/rich_text_label.h"
#include "scene/ui/separator.h"
#include "scene/ui/split_container.h"
#include "scene/ui/subviewport_container.h"
#include "scene/ui/texture_button.h"
#include "scene/ui/view_panner.h"
#include "systems/rendering/rendering_system.h"

Object *CanvasItemEditor::_get_editor_data(Object *in_what) {
	CanvasItem *ci = Object::cast_to<CanvasItem>(in_what);
	if (!ci) {
		return nullptr;
	}

	return heap_new(CanvasItemEditorSelectedItem);
}

void CanvasItemEditor::_keying_changed() {
	AnimationTrackEditor *te = AnimationPlayerEditor::get_singleton()->get_track_editor();
	animation_hb->set_visible(te && te->has_keying());
}

Rect2 CanvasItemEditor::_get_encompassing_rect_from_list(const List<CanvasItem *> &in_list_arg) {
	RETURN_VALUE_IF(in_list_arg.is_empty(), Rect2());

	// Handles the first element
	CanvasItem *ci = in_list_arg.front()->get();
	Rect2 rect = Rect2(ci->get_global_transform_with_canvas().xform(ci->_edit_get_rect().get_center()), Size2());

	// Expand with the other ones
	for (CanvasItem *ci2 : in_list_arg) {
		Transform2D xform = ci2->get_global_transform_with_canvas();

		Rect2 current_rect = ci2->_edit_get_rect();
		rect.expand_to(xform.xform(current_rect.position));
		rect.expand_to(xform.xform(current_rect.position + Vector2(current_rect.size.x, 0)));
		rect.expand_to(xform.xform(current_rect.position + current_rect.size));
		rect.expand_to(xform.xform(current_rect.position + Vector2(0, current_rect.size.y)));
	}

	return rect;
}

void CanvasItemEditor::_expand_encompassing_rect_using_children(Rect2 &out_rect_arg, const Entity *in_node_arg, bool &out_first, const Transform2D &in_parent_xform, const Transform2D &in_canvas_xform, bool include_locked_nodes) {
	if (!in_node_arg) {
		return;
	}
	if (Object::cast_to<Viewport>(in_node_arg)) {
		return;
	}

	const CanvasItem *ci = Object::cast_to<CanvasItem>(in_node_arg);

	for (int i = in_node_arg->get_child_count() - 1; i >= 0; i--) {
		if (ci && !ci->is_set_as_top_level()) {
			_expand_encompassing_rect_using_children(out_rect_arg, in_node_arg->get_child(i), out_first, in_parent_xform * ci->get_transform(), in_canvas_xform);
		} else {
			const CanvasLayer *cl = Object::cast_to<CanvasLayer>(in_node_arg);
			_expand_encompassing_rect_using_children(out_rect_arg, in_node_arg->get_child(i), out_first, Transform2D(), cl ? cl->get_transform() : in_canvas_xform);
		}
	}

	if (ci && ci->is_visible_in_stage() && (include_locked_nodes || !CanvasItemManipulator::is_node_locked(ci))) {
		Transform2D xform = in_canvas_xform;
		if (!ci->is_set_as_top_level()) {
			xform *= in_parent_xform;
		}
		xform *= ci->get_transform();
		Rect2 rect = ci->_edit_get_rect();
		if (out_first) {
			out_rect_arg = Rect2(xform.xform(rect.get_center()), Size2());
			out_first = false;
		}
		out_rect_arg.expand_to(xform.xform(rect.position));
		out_rect_arg.expand_to(xform.xform(rect.position + Point2(rect.size.x, 0)));
		out_rect_arg.expand_to(xform.xform(rect.position + Point2(0, rect.size.y)));
		out_rect_arg.expand_to(xform.xform(rect.position + rect.size));
	}
}

Rect2 CanvasItemEditor::_get_encompassing_rect(const Entity *in_node_arg) {
	Rect2 rect;
	bool first = true;
	_expand_encompassing_rect_using_children(rect, in_node_arg, first);

	return rect;
}

Dictionary CanvasItemEditor::_get_context_data() {
	const Vector2 mouse_pos = transform.affine_inverse().xform(viewport->get_local_mouse_position());

	Vector<DebuggerHelpers::SelectResult> currently_hovered;
	ci_manipulator->get_canvas_items_at_pos(mouse_pos, currently_hovered, true);

	TypedArray<CanvasItem *> items;
	items.reserve(currently_hovered.size());
	for (const DebuggerHelpers::SelectResult &result : currently_hovered) {
		items.push_back(result.item);
	}

	EditorContextMenuPlugin::OptionsData context_data;
	context_data["hovered_nodes"] = items;
	context_data["mouse_position"] = mouse_pos;
	return context_data;
}

bool CanvasItemEditor::_select_click_on_item(const Variant &in_node_arg, bool in_append) {
	Entity *node = Object::cast_to<Entity>(in_node_arg);
	bool still_selected = true;
	const List<Entity *> &top_node_list = editor_selection->get_top_selected_node_list();

	if (in_append && !top_node_list.is_empty()) {
		if (editor_selection->is_selected(node)) {
			// Already in the selection, remove it from the selected nodes
			editor_selection->remove_entity(node);
			still_selected = false;

			if (top_node_list.size() == 1) {
				EditorNode::get_singleton()->push_item(top_node_list.front()->get());
			}
		} else {
			// Add the item to the selection
			editor_selection->add_entity(node);
		}
	} else {
		if (!editor_selection->is_selected(node)) {
			// Select a new one and clear previous selection
			editor_selection->clear();
			editor_selection->add_entity(node);
			// Reselect
			selected_from_canvas = true;
		}
	}

	viewport->queue_redraw();
	return still_selected;
}

Vector2 CanvasItemEditor::_anchor_to_position(const Control *in_control, Vector2 anchor) {
	RETURN_VALUE_IF_NULL(in_control, Vector2());

	Transform2D parent_transform = in_control->get_transform().affine_inverse();
	Rect2 parent_rect = in_control->get_parent_anchorable_rect();

	if (in_control->is_layout_rtl()) {
		return parent_transform.xform(parent_rect.position + Vector2(parent_rect.size.x - parent_rect.size.x * anchor.x, parent_rect.size.y * anchor.y));
	} else {
		return parent_transform.xform(parent_rect.position + Vector2(parent_rect.size.x * anchor.x, parent_rect.size.y * anchor.y));
	}
}

Vector2 CanvasItemEditor::_position_to_anchor(const Control *in_control, Vector2 position) {
	RETURN_VALUE_IF_NULL(in_control, Vector2());

	Rect2 parent_rect = in_control->get_parent_anchorable_rect();

	Vector2 output;
	if (in_control->is_layout_rtl()) {
		output.x = (parent_rect.size.x == 0) ? 0.0 : (parent_rect.size.x - in_control->get_transform().xform(position).x - parent_rect.position.x) / parent_rect.size.x;
	} else {
		output.x = (parent_rect.size.x == 0) ? 0.0 : (in_control->get_transform().xform(position).x - parent_rect.position.x) / parent_rect.size.x;
	}
	output.y = (parent_rect.size.y == 0) ? 0.0 : (in_control->get_transform().xform(position).y - parent_rect.position.y) / parent_rect.size.y;
	return output;
}

bool CanvasItemEditor::_get_selection_callback(Array out_selection) {
	bool has_locked_items = false;
	List<CanvasItem *> selection = _get_edited_canvas_items(false, true, &has_locked_items);
	for (const CanvasItem *ci : selection) {
		out_selection.append(ci);
	}
	return has_locked_items;
}

void CanvasItemEditor::_box_selection_updated(const Rect2 &in_rect_arg) {
	box_selection_rect = transform.xform(in_rect_arg);
	viewport->queue_redraw();
}

void CanvasItemEditor::_box_selected(const Array &in_selection) {
	if (in_selection.size() == 1 && editor_selection->get_selection().is_empty()) {
		EditorNode::get_singleton()->push_item(in_selection.front());
	}

	for (const Variant &var : in_selection) {
		CanvasItem *ci = Object::cast_to<CanvasItem>(var);
		editor_selection->add_entity(ci);
	}
}

void CanvasItemEditor::_clear_selection_requested(bool in_selected_from_canvas) {
	editor_selection->clear();
	viewport->queue_redraw();
	selected_from_canvas = in_selected_from_canvas;
}

void CanvasItemEditor::_tool_menu_requested(const Point2 &in_pos_arg) {
	add_node_menu->clear();
	add_node_menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("Add")), TTRC("Add 2D Node Here..."), ADD_NODE);
	add_node_menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("Instance")), TTRC("Instantiate Scene Here..."), ADD_INSTANCE);
	for (Entity *node : StageDock::get_singleton()->get_node_clipboard()) {
		if (Object::cast_to<CanvasItem>(node)) {
			add_node_menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("ActionPaste")), TTRC("Paste Node(s) Here"), ADD_PASTE);
			break;
		}
	}
	for (Entity *node : EditorNode::get_singleton()->get_editor_selection()->get_top_selected_node_list()) {
		if (Object::cast_to<CanvasItem>(node) && ci_manipulator->is_node_movable(node, false)) {
			add_node_menu->add_icon_item(get_editor_theme_icon(CACHED_NAME("ToolMove")), TTRC("Move Node(s) Here"), ADD_MOVE);
			break;
		}
	}

	if (EditorContextMenuPluginManager::get_singleton()->has_plugins_for_slot(EditorContextMenuPlugin::CONTEXT_SLOT_2D_EDITOR)) {
		EditorContextMenuPlugin::OptionsData context_data = _get_context_data();
		EditorContextMenuPluginManager::get_singleton()->add_options_from_plugins(add_node_menu, EditorContextMenuPlugin::CONTEXT_SLOT_2D_EDITOR, context_data);
	}

	add_node_menu->reset_size();
	add_node_menu->set_position(viewport->get_screen_transform().xform(in_pos_arg));
	add_node_menu->popup();
	node_create_position = transform.affine_inverse().xform(in_pos_arg);
}

void CanvasItemEditor::_commit_guide_meta_requested(const String &in_msg_arg, const Dictionary &in_meta) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(in_msg_arg);

	for (const KeyValue<Variant, Variant> &kv : in_meta) {
		Array guides = kv.value;
		if (guides.is_empty()) {
			undo_redo->add_do_method(EditorNode::get_singleton()->get_edited_scene(), "remove_meta", kv.key);
		} else {
			undo_redo->add_do_method(EditorNode::get_singleton()->get_edited_scene(), "set_meta", kv.key, guides);
		}

		Array prev_guides = EditorNode::get_singleton()->get_edited_scene()->get_meta(kv.key, Array());
		if (prev_guides.is_empty()) {
			undo_redo->add_undo_method(EditorNode::get_singleton()->get_edited_scene(), "remove_meta", kv.key);
		} else {
			undo_redo->add_undo_method(EditorNode::get_singleton()->get_edited_scene(), "set_meta", kv.key, prev_guides);
		}
	}

	undo_redo->add_undo_method(viewport, "queue_redraw");
	undo_redo->commit_action();
}

void CanvasItemEditor::_save_canvas_state_requested(const Array &in_selection, bool in_save_bones) {
	original_transform = Transform2D();
	bool transform_stored = false;

	for (const Variant &var : in_selection) {
		CanvasItem *ci = Object::cast_to<CanvasItem>(var);
		CanvasItemEditorSelectedItem *se = editor_selection->get_node_editor_data<CanvasItemEditorSelectedItem>(ci);
		if (se) {
			if (!transform_stored) {
				original_transform = ci->get_global_transform();
				transform_stored = true;
			}

			se->undo_state = ci->_edit_get_state();
			se->pre_drag_xform = ci->get_screen_transform();
			if (ci->_edit_use_rect()) {
				se->pre_drag_rect = ci->_edit_get_rect();
			} else {
				se->pre_drag_rect = Rect2();
			}
		}
	}
}

void CanvasItemEditor::_restore_canvas_state_requested(const Array &in_selection, bool in_restore_bones) {
	message = "";

	for (const Variant &var : in_selection) {
		CanvasItem *ci = Object::cast_to<CanvasItem>(var);
		CanvasItemEditorSelectedItem *se = editor_selection->get_node_editor_data<CanvasItemEditorSelectedItem>(ci);
		ci->_edit_set_state(se->undo_state);
	}
}

void CanvasItemEditor::_selection_result_pressed(int in_result) {
	if (selection_results_menu.size() <= in_result) {
		return;
	}

	Variant var = selection_results_menu[in_result];
	if (var) {
		_select_click_on_item(var, selection_menu_additive_selection);
	}

	selection_results_menu.clear();
}

void CanvasItemEditor::_selection_menu_hide() {
	selection_results_menu.clear();
	selection_menu->clear();
	selection_menu->reset_size();
}

Transform2D CanvasItemEditor::_get_paste_parent_inverse() const {
	// A paste adds its nodes when the action commits, so the parent is found the way the paste picks it.
	const List<Entity *> selection = EditorNode::get_singleton()->get_editor_selection()->get_top_selected_node_list();
	Entity *parent = selection.is_empty() ? EditorNode::get_singleton()->get_edited_scene() : selection.back()->get();
	for (; parent; parent = parent->get_parent()) {
		const CanvasItem *item = Object::cast_to<CanvasItem>(parent);
		if (item) {
			return item->get_global_transform_with_canvas().affine_inverse();
		}
	}
	return Transform2D();
}

void CanvasItemEditor::_create_node() {
	CanvasItem *child = add_node_dialog->instantiate_selected<CanvasItem>();
	RETURN_IF_NULL(child);

	Entity *parent = StageDock::get_singleton()->get_tree_editor()->get_selected();
	if (!parent) {
		parent = EditorNode::get_editor_data().get_edited_scene_root();
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action_for_history(TTR("Create 2D Node"), EditorNode::get_editor_data().get_current_edited_scene_history_id());
	undo_redo->add_do_method(editor_selection, "clear");
	add_node_to_scene(parent, child, node_create_position);
	undo_redo->commit_action();
}

void CanvasItemEditor::_instantiate_scene(const String &in_path) {
	Entity *parent = StageDock::get_singleton()->get_tree_editor()->get_selected();
	if (!parent) {
		parent = EditorNode::get_editor_data().get_edited_scene_root();
	}

	Ref<Prefab> sdata = ResourceLoader::load(in_path);
	if (sdata.is_null()) {
		RETURN_AFTER_ERROR_MSG("Loading scene failed.");
	}

	Entity *instantiated_scene = sdata->instantiate(Prefab::GEN_EDIT_STATE_INSTANCE);
	if (!instantiated_scene) {
		RETURN_AFTER_ERROR_MSG("Instantiating scene failed.");
	}

	Entity *edited_scene = EditorNode::get_singleton()->get_edited_scene();
	if (!edited_scene->get_scene_file_path().is_empty()) { // Cyclic instantiation.
		if (cyclical_dependency_exists(edited_scene->get_scene_file_path(), instantiated_scene)) {
			heap_delete(instantiated_scene);
			RETURN_AFTER_ERROR_MSG("Instantiate scene failed due to cyclic references.");
		}
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action_for_history(TTR("Instantiate Scene"), EditorNode::get_editor_data().get_current_edited_scene_history_id());
	undo_redo->add_do_method(editor_selection, "clear");
	add_node_to_scene(parent, instantiated_scene, node_create_position);
	undo_redo->commit_action();
}

bool CanvasItemEditor::is_grid_visible() const {
	switch (grid_visibility) {
		case GRID_VISIBILITY_SHOW:
			return true;
		case GRID_VISIBILITY_SHOW_WHEN_SNAPPING:
			return ci_manipulator->is_grid_snap_enabled();
		case GRID_VISIBILITY_HIDE:
			return false;
	}
	RETURN_VALUE_AFTER_ERROR_MSG(true, "Unexpected grid_visibility value");
}

void CanvasItemEditor::_prepare_grid_menu() {
	for (int i = GRID_VISIBILITY_SHOW; i <= GRID_VISIBILITY_HIDE; i++) {
		grid_menu->set_item_checked(i, i == grid_visibility);
	}
}

void CanvasItemEditor::_switch_theme_preview(int in_mode) {
	view_menu->get_popup()->hide();

	if (theme_preview == in_mode) {
		return;
	}
	theme_preview = (ThemePreviewMode)in_mode;
	EditorSettings::get_singleton()->set_project_metadata("2d_editor", "theme_preview", theme_preview);

	for (int i = 0; i < THEME_PREVIEW_MAX; i++) {
		theme_menu->set_item_checked(i, i == theme_preview);
	}

	EditorNode::get_singleton()->update_preview_themes(theme_preview);
}

bool CanvasItemEditor::_gui_input_zoom_or_pan(const Ref<InputEvent> &in_event, bool in_already_accepted) {
	panner->set_force_drag(ci_manipulator->get_tool() == CanvasItemManipulator::TOOL_PAN);
	bool panner_active = panner->gui_input(in_event, viewport->get_global_rect());
	if (panner->is_panning() != pan_pressed) {
		pan_pressed = panner->is_panning();
		_update_cursor();
	}

	if (panner_active) {
		return true;
	}

	Ref<InputEventKey> k = in_event;
	if (k.is_valid()) {
		if (k->is_pressed()) {
			if (ED_IS_SHORTCUT("canvas_item_editor/zoom_3.125_percent", in_event)) {
				_shortcut_zoom_set(1.0 / 32.0);
			} else if (ED_IS_SHORTCUT("canvas_item_editor/zoom_6.25_percent", in_event)) {
				_shortcut_zoom_set(1.0 / 16.0);
			} else if (ED_IS_SHORTCUT("canvas_item_editor/zoom_12.5_percent", in_event)) {
				_shortcut_zoom_set(1.0 / 8.0);
			} else if (ED_IS_SHORTCUT("canvas_item_editor/zoom_25_percent", in_event)) {
				_shortcut_zoom_set(1.0 / 4.0);
			} else if (ED_IS_SHORTCUT("canvas_item_editor/zoom_50_percent", in_event)) {
				_shortcut_zoom_set(1.0 / 2.0);
			} else if (ED_IS_SHORTCUT("canvas_item_editor/zoom_100_percent", in_event)) {
				_shortcut_zoom_set(1.0);
			} else if (ED_IS_SHORTCUT("canvas_item_editor/zoom_200_percent", in_event)) {
				_shortcut_zoom_set(2.0);
			} else if (ED_IS_SHORTCUT("canvas_item_editor/zoom_400_percent", in_event)) {
				_shortcut_zoom_set(4.0);
			} else if (ED_IS_SHORTCUT("canvas_item_editor/zoom_800_percent", in_event)) {
				_shortcut_zoom_set(8.0);
			} else if (ED_IS_SHORTCUT("canvas_item_editor/zoom_1600_percent", in_event)) {
				_shortcut_zoom_set(16.0);
			}
		}
	}

	return false;
}

void CanvasItemEditor::_pan_callback(Vector2 in_scroll_vec, Ref<InputEvent> in_event) {
	view_offset.x -= in_scroll_vec.x / zoom;
	view_offset.y -= in_scroll_vec.y / zoom;
	ci_manipulator->set_view_offset(view_offset);
	update_viewport();
}

void CanvasItemEditor::_zoom_callback(float in_zoom_factor, Vector2 in_origin, Ref<InputEvent> in_event) {
	Ref<InputEventMouseButton> mb = in_event;
	if (mb.is_valid()) {
		// Special behavior for scroll events, as the zoom_by_increment method can smartly end up on powers of two.
		int increment = in_zoom_factor > 1.0 ? 1 : -1;
		bool by_integer = mb->is_alt_pressed();

		if (GET_EDITOR_SETTING("editors/planar/use_integer_zoom_by_default")) {
			by_integer = !by_integer;
		}

		zoom_widget->set_zoom_by_increments(increment, by_integer);
	} else {
		zoom_widget->set_zoom(zoom_widget->get_zoom() * in_zoom_factor);
	}

	_zoom_on_position(zoom_widget->get_zoom(), in_origin);
}

void CanvasItemEditor::_gui_input_viewport(const Ref<InputEvent> &in_event) {
	bool accepted = false;

	Ref<InputEventMouseButton> mb = in_event;
	bool release_lmb = (mb.is_valid() && !mb->is_pressed() && mb->get_button_index() == MouseButton::LEFT); // Required to properly release some stuff (e.g. selection box) while panning.

	if (simple_panning || !pan_pressed || release_lmb) {
		accepted = ci_manipulator->gui_input(in_event);
	}

	accepted = (_gui_input_zoom_or_pan(in_event, accepted) || accepted);

	if (accepted) {
		accept_event();
	}

	// Handles the mouse hovering
	_gui_input_hover(in_event);

	if (mb.is_valid()) {
		// Update the default cursor.
		_update_cursor();
	}

	// Grab focus
	if (!viewport->has_focus() && (!get_viewport()->gui_get_focus_owner() || !get_viewport()->gui_get_focus_owner()->is_text_field())) {
		member_callable((Control *)viewport, &Control::grab_focus).call_deferred(false);
	}
}

void CanvasItemEditor::_update_cursor() {
	if (cursor_shape_override != CURSOR_ARROW) {
		set_default_cursor_shape(cursor_shape_override);
		return;
	}
	set_default_cursor_shape((Control::CursorShape)ci_manipulator->get_cursor_shape());
}

void CanvasItemEditor::set_cursor_shape_override(CursorShape in_shape) {
	if (cursor_shape_override != in_shape) {
		cursor_shape_override = in_shape;
		_update_cursor();
	}
}

Control::CursorShape CanvasItemEditor::get_cursor_shape(const Point2 &in_pos_arg) const {
	return pan_pressed ? CURSOR_DRAG : get_default_cursor_shape();
}

bool CanvasItemEditor::cyclical_dependency_exists(const String &in_target_scene_path, Entity *in_desired_node) const {
	if (in_desired_node->get_scene_file_path() == in_target_scene_path) {
		return true;
	}

	for (Entity *child : in_desired_node->iterate_children()) {
		if (cyclical_dependency_exists(in_target_scene_path, child)) {
			return true;
		}
	}
	return false;
}

static Transform2D get_parent_screen_transform(Entity *in_node_arg) {
	CanvasItem *ci = Object::cast_to<CanvasItem>(in_node_arg);
	if (ci) {
		return ci->get_screen_transform();
	}
	SubViewport *vp = Object::cast_to<SubViewport>(in_node_arg);
	if (vp) {
		return vp->get_popup_base_transform();
	}
	return Transform2D();
}

void CanvasItemEditor::add_node_to_scene(Entity *in_parent, Entity *in_child, const Vector2 &in_target_position) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	if (in_parent) {
		undo_redo->add_do_method(in_parent, "add_child", in_child, true);
		undo_redo->add_do_method(in_child, "set_owner", EditorNode::get_singleton()->get_edited_scene());
		undo_redo->add_do_reference(in_child);
		undo_redo->add_undo_method(in_parent, "remove_child", in_child);

		const String new_name = in_parent->validate_child_name(in_child);
		EditorDebuggerNode *ed = EditorDebuggerNode::get_singleton();
		const EntityPath path_to_child = EditorNode::get_singleton()->get_edited_scene()->get_path_to(in_parent);
		if (in_child->is_instance()) {
			undo_redo->add_do_method(ed, "live_debug_instantiate_node", path_to_child, in_child->get_scene_file_path(), new_name);
		} else {
			undo_redo->add_do_method(ed, "live_debug_create_node", path_to_child, in_child->get_class(), new_name);
		}
		undo_redo->add_undo_method(ed, "live_debug_remove_node", EntityPath(String(path_to_child) + "/" + new_name));
	} else { // If no parent is selected, set as root node of the scene.
		undo_redo->add_do_method(EditorNode::get_singleton(), "set_edited_scene", in_child);
		undo_redo->add_do_reference(in_child);
		undo_redo->add_undo_method(EditorNode::get_singleton(), "set_edited_scene", (Object *)nullptr);
	}

	if (Object::cast_to<CanvasItem>(in_child)) {
		// There's nothing to be used as source position, so snapping will work as absolute if enabled.
		Vector2 target_position = ci_manipulator->snap_point(in_target_position);
		// Set position via undo_redo for proper live editing support.
		undo_redo->add_do_method(in_child, "set_position", get_parent_screen_transform(in_parent).affine_inverse().xform(target_position));
	}

	undo_redo->add_do_method(editor_selection, "add_entity", in_child);
}

void CanvasItemEditor::update_viewport() {
	_update_scrollbars();
	viewport->queue_redraw();
}

void CanvasItemEditor::set_current_tool(CanvasItemManipulator::Tool in_tool) {
	_button_tool_select(in_tool);
}

void CanvasItemEditor::_update_editor_settings() {
	button_center_view->set_button_icon(get_editor_theme_icon(CACHED_NAME("CenterView")));
	select_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ToolSelect")));
	scene_paint_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Paint")));
	select_sb->set_texture(get_editor_theme_icon(CACHED_NAME("EditorRect2D")));
	list_select_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ListSelect")));
	move_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ToolMove")));
	scale_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ToolScale")));
	rotate_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ToolRotate")));
	local_space_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Object")));
	smart_snap_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Snap")));
	grid_snap_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("SnapGrid")));
	snap_config_menu->set_button_icon(get_editor_theme_icon(CACHED_NAME("GuiDropdown")));
	skeleton_menu->set_button_icon(get_editor_theme_icon(CACHED_NAME("Bone")));
	pan_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("ToolPan")));
	ruler_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Ruler")));
	pivot_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("EditPivot")));
	select_handle = get_editor_theme_icon(CACHED_NAME("EditorHandle"));
	anchor_handle = get_editor_theme_icon(CACHED_NAME("EditorControlAnchor"));
	lock_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Lock")));
	unlock_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Unlock")));
	group_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Group")));
	ungroup_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Ungroup")));
	key_loc_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("KeyPosition")));
	key_rot_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("KeyRotation")));
	key_scale_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("KeyScale")));
	key_insert_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Key")));
	key_auto_insert_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("AutoKey")));
	// Use a different color for the active autokey icon to make them easier
	// to distinguish from the other key icons at the top. On a light theme,
	// the icon will be dark, so we need to lighten it before blending it
	// with the red color.
	const Color key_auto_color = EditorThemeManager::is_dark_icon_and_font() ? Color(1, 1, 1) : Color(4.25, 4.25, 4.25);
	key_auto_insert_button->add_theme_color_override("icon_pressed_color", key_auto_color.lerp(Color(1, 0, 0), 0.55));
	animation_menu->set_button_icon(get_editor_theme_icon(CACHED_NAME("GuiTabMenuHl")));

	selection_rectangle_color = GET_EDITOR_SETTING("editors/planar/selection_rectangle_color");
	locked_selection_rectangle_color = GET_EDITOR_SETTING("editors/planar/locked_selection_rectangle_color");

	context_toolbar_panel->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(CACHED_NAME("ContextualToolbar"), EditorStringName(EditorStyles)));

	simple_panning = GET_EDITOR_SETTING("editors/panning/simple_panning");
	panner->setup((ViewPanner::ControlScheme)GET_EDITOR_SETTING("editors/panning/planar_editor_panning_scheme").operator int(), ED_GET_SHORTCUT("canvas_item_editor/pan_view"), simple_panning);
	panner->set_scroll_speed(GET_EDITOR_SETTING("editors/panning/planar_editor_pan_speed"));
	panner->setup_warped_panning(this, GET_EDITOR_SETTING("editors/panning/warped_mouse_panning"));
	panner->set_zoom_style((ViewPanner::ZoomStyle)GET_EDITOR_SETTING("editors/panning/zoom_style").operator int());

	// Compute the ruler width here so we can reuse the result throughout the various draw functions.
	real_t ruler_width_unscaled = GET_EDITOR_SETTING("editors/planar/ruler_width");
	ruler_font_size = MAX(get_theme_font_size(CACHED_NAME("rulers_size"), EditorStringName(EditorFonts)) * ruler_width_unscaled / 15.0, 8);
	ci_manipulator->set_ruler_width(MAX(ruler_width_unscaled * EDSCALE, ruler_font_size * 2.0));

	ci_manipulator->set_grab_distance(GET_EDITOR_SETTING("editors/polygon_editor/point_grab_radius"));
	ci_manipulator->set_shortcut(CanvasItemManipulator::SHORTCUT_CANCEL_TRANSFORM, ED_GET_SHORTCUT("canvas_item_editor/cancel_transform"));

	resample_delay = GET_EDITOR_SETTING("editors/planar/auto_resample_delay");
	resample_timer->set_wait_time(resample_delay);
}

void CanvasItemEditor::_project_settings_changed() {
	EditorNode::get_singleton()->get_scene_root()->set_snap_controls_to_pixels(GET_PROJECT_SETTING("gui/common/snap_controls_to_pixels"));
}

void CanvasItemEditor::edit(CanvasItem *in_canvas_item) {
	if (!in_canvas_item) {
		return;
	}

	Array selection = editor_selection->get_selected_entities();
	if (selection.size() != 1 || Object::cast_to<Entity>(selection[0]) != in_canvas_item) {
		ci_manipulator->reset_drag();
	}
}

void CanvasItemEditor::_update_scroll(real_t) {
	if (updating_scroll) {
		return;
	}

	view_offset.x = h_scroll->get_value();
	view_offset.y = v_scroll->get_value();
	ci_manipulator->set_view_offset(view_offset);
	viewport->queue_redraw();
}

void CanvasItemEditor::_update_zoom(real_t in_zoom) {
	_zoom_on_position(in_zoom, viewport_scrollable->get_size() / 2.0);
}

void CanvasItemEditor::_update_oversampling() {
	EditorNode::get_singleton()->get_scene_root()->set_oversampling_override(auto_resampling_enabled ? zoom : 0.0);
}

void CanvasItemEditor::_shortcut_zoom_set(real_t in_zoom) {
	_zoom_on_position(in_zoom * MAX(1, EDSCALE), viewport->get_local_mouse_position());
}

void CanvasItemEditor::_button_toggle_local_space(bool in_status) {
	ci_manipulator->set_local_space_enabled(in_status);
	viewport->queue_redraw();
}

void CanvasItemEditor::_button_toggle_smart_snap(bool in_status) {
	ci_manipulator->set_smart_snap_enabled(in_status);
	viewport->queue_redraw();
}

void CanvasItemEditor::_button_toggle_grid_snap(bool in_status) {
	ci_manipulator->set_grid_snap_enabled(in_status);
	viewport->queue_redraw();
	emit_signal("grid_visibility_changed", is_grid_visible());
}

void CanvasItemEditor::_button_tool_select(int in_index) {
	Button *tb[CanvasItemManipulator::TOOL_MAX] = { select_button, scene_paint_button, list_select_button, move_button, scale_button, rotate_button, pivot_button, pan_button, ruler_button };
	for (int i = 0; i < CanvasItemManipulator::TOOL_MAX; i++) {
		tb[i]->set_pressed(i == in_index);
	}

	ci_manipulator->set_tool((CanvasItemManipulator::Tool)in_index);
	if (ci_manipulator->get_tool() == CanvasItemManipulator::TOOL_EDIT_PIVOT && Input::get_singleton()->is_key_pressed(Key::SHIFT)) {
		ci_manipulator->center_temp_pivot_on_selection();
	}

	viewport->queue_redraw();
	emit_signal("canvas_item_tool_changed", ci_manipulator->get_tool());
}

void CanvasItemEditor::_prepare_view_menu() {
	PopupMenu *popup = view_menu->get_popup();

	Entity *root = EditorNode::get_singleton()->get_edited_scene();
	bool has_guides = root && (root->has_meta("_edit_horizontal_guides_") || root->has_meta("_edit_vertical_guides_"));
	popup->set_item_disabled(popup->get_item_index(CLEAR_GUIDES), !has_guides);
}

void CanvasItemEditor::_set_owner_for_node_and_children(Entity *in_node_arg, Entity *in_owner) {
	in_node_arg->set_owner(in_owner);
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		_set_owner_for_node_and_children(in_node_arg->get_child(i), in_owner);
	}
}

void CanvasItemEditor::register_members() {
	ClassRegistry::bind_method("_get_editor_data", &CanvasItemEditor::_get_editor_data);

	ClassRegistry::bind_method(D_METHOD("update_viewport"), &CanvasItemEditor::update_viewport);
	ClassRegistry::bind_method(D_METHOD("center_at", "position"), &CanvasItemEditor::center_at);

	ClassRegistry::bind_method("_set_owner_for_node_and_children", &CanvasItemEditor::_set_owner_for_node_and_children);

	ADD_SIGNAL(MethodInfo("snap_changed"));
	ADD_SIGNAL(MethodInfo("grid_visibility_changed", PropertyInfo(Variant::BOOL, "visible")));
	ADD_SIGNAL(MethodInfo("item_lock_status_changed"));
	ADD_SIGNAL(MethodInfo("item_group_status_changed"));
	ADD_SIGNAL(MethodInfo("canvas_item_tool_changed", PropertyInfo(Variant::INT, "tool")));
}

void CanvasItemEditor::add_control_to_menu_panel(Control *in_control) {
	RETURN_IF_NULL(in_control);
	RETURN_IF(in_control->get_parent());

	VSeparator *sep = heap_new(VSeparator);
	context_toolbar_hbox->add_child(sep);
	context_toolbar_hbox->add_child(in_control);
	context_toolbar_separators[in_control] = sep;

	in_control->connect(SCENE_NAME(visibility_changed), member_callable(this, &CanvasItemEditor::_update_context_toolbar));

	_update_context_toolbar();
}

void CanvasItemEditor::remove_control_from_menu_panel(Control *in_control) {
	RETURN_IF_NULL(in_control);
	RETURN_IF(in_control->get_parent() != context_toolbar_hbox);

	in_control->disconnect(SCENE_NAME(visibility_changed), member_callable(this, &CanvasItemEditor::_update_context_toolbar));

	VSeparator *sep = context_toolbar_separators[in_control];
	context_toolbar_hbox->remove_child(sep);
	context_toolbar_hbox->remove_child(in_control);
	context_toolbar_separators.erase(in_control);
	heap_delete(sep);

	_update_context_toolbar();
}

void CanvasItemEditor::add_control_to_left_panel(Control *in_control) {
	left_panel_split->add_child(in_control);
	left_panel_split->move_child(in_control, 0);
}

void CanvasItemEditor::add_control_to_right_panel(Control *in_control) {
	right_panel_split->add_child(in_control);
	right_panel_split->move_child(in_control, 1);
}

void CanvasItemEditor::remove_control_from_left_panel(Control *in_control) {
	left_panel_split->remove_child(in_control);
}

void CanvasItemEditor::remove_control_from_right_panel(Control *in_control) {
	right_panel_split->remove_child(in_control);
}

VSplitContainer *CanvasItemEditor::get_bottom_split() {
	return bottom_split;
}

void CanvasItemEditor::focus_selection() {
	_focus_selection(VIEW_CENTER_TO_SELECTION);
}

void CanvasItemEditor::center_at(const Point2 &in_pos_arg) {
	Vector2 offset = viewport->get_size() / 2 - EditorNode::get_singleton()->get_scene_root()->get_global_canvas_transform().xform(in_pos_arg);
	view_offset = (view_offset - offset / zoom).round();
	ci_manipulator->set_view_offset(view_offset);
	update_viewport();
}

CanvasItemEditor *CanvasItemEditor::singleton = nullptr;

void CanvasItemEditorPlugin::edit(Object *in_object) {
	canvas_item_editor->edit(Object::cast_to<CanvasItem>(in_object));
}

bool CanvasItemEditorPlugin::handles(Object *in_object) const {
	return Object::cast_to<CanvasItem>(in_object);
}

void CanvasItemEditorPlugin::make_visible(bool in_visible) {
	if (in_visible) {
		canvas_item_editor->make_visible();
	}
}

Dictionary CanvasItemEditorPlugin::get_state() const {
	return canvas_item_editor->get_state();
}

void CanvasItemEditorPlugin::set_state(const Dictionary &in_state_arg) {
	canvas_item_editor->set_state(in_state_arg);
}

void CanvasItemEditorPlugin::clear() {
	canvas_item_editor->clear();
}

void CanvasItemEditorPlugin::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			connect("scene_changed", member_callable((CanvasItem *)canvas_item_editor->get_viewport_control(), &CanvasItem::queue_redraw).unbind(1));
			connect("scene_closed", member_callable((CanvasItem *)canvas_item_editor->get_viewport_control(), &CanvasItem::queue_redraw).unbind(1));
		} break;
	}
}

CanvasItemEditorPlugin::CanvasItemEditorPlugin() {
	canvas_item_editor = heap_new(CanvasItemEditor);
	EditorDockManager::get_singleton()->add_dock(canvas_item_editor);
}
