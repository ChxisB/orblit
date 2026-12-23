/**************************************************************************/
/*  stage_dock_events.cpp                                                 */

#include "editor/docks/inspector_dock.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_context_menu_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/style_box_flat.h"
#include "scene/stage/timer.h"

namespace {

struct EventShortcut {
	const char *shortcut;
	int tool;
	bool confirm_override;
};

template <size_t N>
const EventShortcut *events_find_shortcut(const EventShortcut (&in_table)[N], const Ref<InputEvent> &in_event) {
	for (const EventShortcut &entry : in_table) {
		if (ED_IS_SHORTCUT(entry.shortcut, in_event)) {
			return &entry;
		}
	}
	return nullptr;
}

// Items keep the colour that the tree gave them, in a meta entry, so that the hover colour can be undone.
void events_restore_item_color(TreeItem *in_item) {
	if (!in_item) {
		return;
	}
	const Color custom_color = in_item->get_meta(CACHED_NAME("custom_color"), Color(0, 0, 0, 0));
	if (custom_color != Color(0, 0, 0, 0)) {
		in_item->set_custom_color(0, custom_color);
	} else {
		in_item->clear_custom_color(0);
	}
}

} //namespace

void StageDock::_nodes_drag_begin() {
	scene_tree_drag_active = true;
	pending_click_select = nullptr;
	edited_object_at_drag_start = InspectorDock::get_inspector_singleton()->get_edited_object();
}

void StageDock::_quick_open(const String &in_file_path) {
	const List<Entity *> selection = editor_selection->get_top_selected_node_list();
	if (selection.is_empty()) {
		instantiate_scenes({ in_file_path }, nullptr);
		return;
	}
	for (Entity *target : selection) {
		instantiate_scenes({ in_file_path }, target);
	}
}

void StageDock::_inspect_hovered_node() {
	Tree *tree = scene_tree->get_scene_tree();
	if (!tree->get_rect().has_point(tree->get_local_mouse_position())) {
		return;
	}

	TreeItem *item = tree->get_item_with_metadata(edited_scene->get_path_to(node_hovered_now));
	events_restore_item_color(tree_item_inspected);
	tree_item_inspected = item;
	if (item) {
		item->set_custom_color(0, get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor)));
	}

	EditorNode::get_singleton()->get_editor_selection_history()->add_object(node_hovered_now->get_instance_id());
	InspectorDock *inspector = InspectorDock::get_singleton();
	InspectorDock::get_inspector_singleton()->edit(node_hovered_now);
	// The drag preview of the inspector only works once it has refreshed.
	InspectorDock::get_inspector_singleton()->propagate_notification(NOTIFICATION_DRAG_BEGIN);
	inspector->update(node_hovered_now);
	EditorNode::get_singleton()->hide_unused_editors();
}

void StageDock::_handle_hover_to_inspect() {
	Tree *tree = scene_tree->get_scene_tree();
	TreeItem *item = tree->get_item_at_position(tree->get_local_mouse_position());
	if (!item) {
		_reset_hovering_timer();
		return;
	}

	const EntityPath &path = item->get_metadata(0);
	node_hovered_now = edited_scene->get_entity_or_null(path);
	const bool moved_to_other = node_hovered_previously != node_hovered_now;
	node_hovered_previously = node_hovered_now;
	if (moved_to_other) {
		inspect_hovered_node_delay->start();
	}
}

void StageDock::_reset_hovering_timer() {
	node_hovered_previously = nullptr;
	if (!inspect_hovered_node_delay->is_stopped()) {
		inspect_hovered_node_delay->stop();
	}
}

void StageDock::input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	Tree *tree = scene_tree->get_scene_tree();
	const bool over_tree = tree->get_rect().has_point(tree->get_local_mouse_position());

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid() && (button->get_button_index() == MouseButton::LEFT || button->get_button_index() == MouseButton::RIGHT)) {
		if (button->is_pressed() && over_tree) {
			tree_clicked = true;
		} else if (!button->is_pressed()) {
			tree_clicked = false;
		}

		if (!button->is_pressed() && pending_click_select) {
			_push_item(pending_click_select);
			pending_click_select = nullptr;
		}
	}

	const Ref<InputEventMouseMotion> motion = in_event;
	const bool moved_over_tree = motion.is_valid() && over_tree;
	if ((tree_clicked || moved_over_tree) && get_viewport()->gui_is_dragging()) {
		_handle_hover_to_inspect();
	}
}

bool StageDock::_run_custom_shortcut(const Ref<InputEvent> &in_event) {
	EditorContextMenuPluginManager *plugins = EditorContextMenuPluginManager::get_singleton();
	const Callable callback = plugins->match_custom_shortcut(EditorContextMenuPlugin::CONTEXT_SLOT_SCENE_TREE, in_event);
	if (!callback.is_valid()) {
		return false;
	}
	plugins->invoke_callback(callback, StageDock::_get_context_data(editor_selection->get_top_selected_node_list()));
	return true;
}

void StageDock::shortcut_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	Control *focus_owner = get_viewport()->gui_get_focus_owner();
	if ((focus_owner && focus_owner->is_text_field()) || !in_event->is_pressed()) {
		return;
	}

	// These shortcuts allow echo events for continuous execution.
	static const EventShortcut repeating[] = {
		{ "scene_tree/duplicate", TOOL_DUPLICATE, false },
		{ "scene_tree/move_up", TOOL_MOVE_UP, false },
		{ "scene_tree/move_down", TOOL_MOVE_DOWN, false },
		{ "scene_tree/paste_node", TOOL_PASTE, false },
		{ "scene_tree/paste_node_as_sibling", TOOL_PASTE_AS_SIBLING, false },
	};
	if (const EventShortcut *hit = events_find_shortcut(repeating, in_event)) {
		_tool_selected(hit->tool);
		accept_event();
		return;
	}
	if (in_event->is_echo()) {
		return;
	}

	static const EventShortcut once[] = {
		{ "scene_tree/batch_rename", TOOL_BATCH_RENAME, false },
		{ "scene_tree/add_child_node", TOOL_NEW, false },
		{ "scene_tree/instantiate_scene", TOOL_INSTANTIATE, false },
		{ "scene_tree/expand_collapse_all", TOOL_EXPAND_COLLAPSE, false },
		{ "scene_tree/cut_node", TOOL_CUT, false },
		{ "scene_tree/copy_node", TOOL_COPY, false },
		{ "scene_tree/paste_node_as_replacement", TOOL_PASTE_AS_REPLACEMENT, false },
		{ "scene_tree/change_node_type", TOOL_CHANGE_TYPE, false },
		{ "scene_tree/attach_script", TOOL_ATTACH_SCRIPT, false },
		{ "scene_tree/extend_script", TOOL_EXTEND_SCRIPT, false },
		{ "scene_tree/detach_script", TOOL_DETACH_SCRIPT, false },
		{ "scene_tree/reparent", TOOL_REPARENT, false },
		{ "scene_tree/reparent_to_new_node", TOOL_REPARENT_TO_NEW_NODE, false },
		{ "scene_tree/make_root", TOOL_MAKE_ROOT, false },
		{ "scene_tree/save_branch_as_scene", TOOL_NEW_SCENE_FROM, false },
		{ "scene_tree/delete_no_confirm", TOOL_ERASE, true },
		{ "scene_tree/copy_node_path", TOOL_COPY_ENTITY_PATH, false },
		{ "scene_tree/show_in_file_system", TOOL_SHOW_IN_FILE_SYSTEM, false },
		{ "scene_tree/toggle_unique_name", TOOL_TOGGLE_SCENE_UNIQUE_NAME, false },
		{ "scene_tree/toggle_editable_children", TOOL_SCENE_EDITABLE_CHILDREN, false },
		{ "scene_tree/open_scene_in_editor", TOOL_SCENE_OPEN, false },
		{ "scene_tree/delete", TOOL_ERASE, false },
	};

	if (ED_IS_SHORTCUT("scene_tree/rename", in_event)) {
		// A focused button or range would otherwise clash with the Enter shortcut on macOS.
		if ((focus_owner && (Object::cast_to<BaseButton>(focus_owner) || Object::cast_to<Range>(focus_owner))) || !scene_tree->is_visible_in_stage()) {
			return;
		}
		_tool_selected(TOOL_RENAME);
	} else if (const EventShortcut *hit = events_find_shortcut(once, in_event)) {
		_tool_selected(hit->tool, hit->confirm_override);
	} else if (!_run_custom_shortcut(in_event)) {
		return;
	}

	// Tool selection was successful, accept the event to stop propagation.
	accept_event();
}

void StageDock::_scene_tree_gui_input(Ref<InputEvent> in_event) {
	const Ref<InputEventKey> key = in_event;
	if (key.is_null() || !key->is_pressed() || key->is_echo()) {
		return;
	}

	if (ED_IS_SHORTCUT("editor/open_search", in_event)) {
		accept_event();
		filter->grab_focus();
		filter->select_all();
	} else if (ED_IS_SHORTCUT("scene_tree/open_scene_in_editor", in_event)) {
		_tool_selected(TOOL_SCENE_OPEN);
		accept_event();
	}
}

void StageDock::_scene_tree_draw() {
	if (highlighted_item.is_null()) {
		return;
	}
	Tree *tree = scene_tree->get_scene_tree();
	TreeItem *item = ObjectRegistry::get_instance<TreeItem>(highlighted_item);
	if (!item || item->get_tree() != tree) {
		return;
	}

	constexpr float shrink = 4;
	Rect2 rect = tree->get_item_rect(item);
	rect.position.x += EDSCALE_RND(shrink);
	rect.size.x -= EDSCALE_RND(shrink * 2);
	// The outline fades during the last second of the highlight.
	theme_cache.item_highlight->set_border_color(Color(theme_cache.item_highlight->get_border_color(), MIN(highlight_timer, 1.0)));
	tree->draw_style_box(theme_cache.item_highlight, rect);
}

void StageDock::_scene_tree_item_selected() {
	if (highlighted_item.is_null()) {
		return;
	}
	const TreeItem *item = ObjectRegistry::get_instance<TreeItem>(highlighted_item);
	if (item && scene_tree->get_scene_tree()->get_selected() == item) {
		_cancel_highlight();
	}
}

void StageDock::_finish_drag_to_inspector() {
	Entity *edited = Object::cast_to<Entity>(InspectorDock::get_inspector_singleton()->get_edited_object());

	// Dropped on the inspector dock. Anything else restores what the inspector showed.
	InspectorDock *inspector_dock = InspectorDock::get_singleton();
	if (inspector_dock->get_rect().has_point(inspector_dock->get_local_mouse_position())) {
		if (!edited) {
			return;
		}
		editor_selection->clear();
		TreeItem *item = scene_tree->get_scene_tree()->get_item_with_metadata(edited_scene->get_path_to(edited));
		if (item) {
			scene_tree->get_scene_tree()->set_selected(item);
		}
		return;
	}

	if (editor_selection->get_full_selected_node_list().size() == 1 && !editor_selection->is_selected(edited)) {
		EditorNode::get_singleton()->push_node_item(scene_tree->get_selected());
		return;
	}
	if (edited_object_at_drag_start) {
		EditorNode::get_singleton()->get_editor_selection_history()->add_object(edited_object_at_drag_start->get_instance_id());
		InspectorDock::get_inspector_singleton()->edit(edited_object_at_drag_start);
		InspectorDock::get_singleton()->update(edited_object_at_drag_start);
	}
}

void StageDock::_end_drag() {
	_reset_hovering_timer();
	if (tree_item_inspected) {
		events_restore_item_color(tree_item_inspected);
		tree_item_inspected = nullptr;
	}

	if (scene_tree_drag_active) {
		scene_tree_drag_active = false;
		_finish_drag_to_inspector();
	}
}

void StageDock::_advance_highlight() {
	highlight_timer -= get_frame_delta();
	const bool expired = highlight_timer <= 0.0;
	if (expired || !ObjectRegistry::get_instance<TreeItem>(highlighted_item)) {
		_cancel_highlight();
	}
	if (!expired && highlight_timer < 1.0) {
		scene_tree->get_scene_tree()->queue_redraw();
	}
}
