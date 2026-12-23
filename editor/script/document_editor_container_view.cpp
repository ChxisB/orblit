/**************************************************************************/
/*  document_editor_container_view.cpp                                    */

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/script/graph_script_editor.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "scene/stage/entity.h"
#include "scene/ui/split_container.h"
#include "scene/ui/tab_container.h"

void DocumentEditorContainer::_toggle_files_pressed(bool in_pressed) {
	RETURN_IF_NULL(list_split);
	EditorSettings::get_singleton()->set_project_metadata("show_files_panel", config_section, in_pressed);
	_update_list_split();
}

GraphScriptEditor *DocumentEditorContainer::_get_current_graph() const {
	return Object::cast_to<GraphScriptEditor>(tab_container->get_current_tab_control());
}

// A graph lists the open scripts on its own rail, so the shared list makes way for it.
void DocumentEditorContainer::_update_list_split() {
	list_split->set_visible(!zen_mode && _get_current_graph() == nullptr && toggle_files_button->is_pressed());
}

// Zen hides the header and the files panel on top of the editor's own distraction-free mode.
// It is never saved, so the next launch opens with the panels back.
void DocumentEditorContainer::_toggle_zen_mode() {
	zen_mode = !zen_mode;
	EditorNode *editor_node = EditorNode::get_singleton();
	if (zen_mode) {
		zen_was_distraction_free = editor_node->is_distraction_free_mode_enabled();
		editor_node->set_distraction_free_mode(true);
	} else {
		editor_node->set_distraction_free_mode(zen_was_distraction_free);
	}
	menu_hb->set_visible(!zen_mode);
	_update_list_split();
}

// A graph opens over the whole window, as a blueprint does in other engines. Exit full screen docks it
// among the panels. Leaving it for another tab or screen, or closing it, puts the docks back as they were.
void DocumentEditorContainer::_update_whole_window() {
	const GraphScriptEditor *graph = _get_current_graph();
	toggle_files_button->set_visible(graph == nullptr);
	_update_list_split();
	const bool wanted = is_main_editor && is_visible_in_stage() && graph != nullptr && graph->takes_whole_window();
	if (wanted != whole_window) {
		whole_window = wanted;
		EditorNode *editor_node = EditorNode::get_singleton();
		if (whole_window) {
			whole_window_was_distraction_free = editor_node->is_distraction_free_mode_enabled();
			editor_node->set_distraction_free_mode(true);
		} else {
			editor_node->set_distraction_free_mode(whole_window_was_distraction_free);
		}
	}
	whole_window_button->set_visible(whole_window);
}

void DocumentEditorContainer::_toggle_whole_window() {
	GraphScriptEditor *graph = _get_current_graph();
	RETURN_IF_NULL(graph);
	graph->set_whole_window(!graph->takes_whole_window());
	// Asking to leave full screen means docked, even if the panels were hidden before the graph opened.
	whole_window_was_distraction_free = false;
	_update_whole_window();
}

// The editor's own full screen button moves the graph too, so the Exit button and Esc never go stale.
// Calls from _update_whole_window set whole_window first, so they stop at the first check.
void DocumentEditorContainer::_on_distraction_free_changed(bool in_enabled) {
	GraphScriptEditor *graph = _get_current_graph();
	if (in_enabled == whole_window || graph == nullptr || !is_visible_in_stage()) {
		return;
	}
	graph->set_whole_window(in_enabled);
	whole_window = in_enabled;
	whole_window_was_distraction_free = false;
	whole_window_button->set_visible(whole_window);
}

// A graph hides the shared list, so its name opens the list on the graph's own rail.
void DocumentEditorContainer::_on_script_name_pressed() {
	GraphScriptEditor *graph = _get_current_graph();
	if (graph != nullptr) {
		graph->show_open_scripts();
	} else {
		document_list->ensure_current_is_visible();
	}
}

void DocumentEditorContainer::edited_scene_changed() {
	_update_modified_scripts_for_external_editor();
}

void DocumentEditorContainer::_connect_to_scene() {
	if (!highlight_scene_scripts) {
		return;
	}
	Entity *edited_scene = EditorNode::get_singleton()->get_edited_scene();
	if (!edited_scene) {
		return;
	}
	_connect_to_scene_recursive(edited_scene);
}

void DocumentEditorContainer::_connect_to_scene_recursive(Entity *in_current) {
	_queue_update_list();
	const Callable update_callable = member_callable(this, &DocumentEditorContainer::_queue_update_list);
	if (in_current->is_connected(CoreStringName(script_changed), update_callable)) {
		return;
	}
	in_current->connect(CoreStringName(script_changed), update_callable);
	in_current->connect(SCENE_NAME(stage_exited), update_callable);
	// Use `child_entered_stage` to recursively connect to children.
	in_current->connect(CACHED_NAME("child_entered_stage"), member_callable(this, &DocumentEditorContainer::_connect_to_scene_recursive));
}

void DocumentEditorContainer::_update_document_list() {
	document_list->update_list();
	list_update_queued = false;
}

void DocumentEditorContainer::_queue_update_list() {
	if (list_update_queued || !highlight_scene_scripts) {
		return;
	}
	list_update_queued = true;
	member_callable(this, &DocumentEditorContainer::_update_document_list).call_deferred();
}
