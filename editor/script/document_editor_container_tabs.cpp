/**************************************************************************/
/*  document_editor_container_tabs.cpp                                    */

#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "editor/doc/editor_help.h"
#include "editor/editor_node.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/script/text_editor.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/tab_container.h"
#include "systems/display/display_system.h"

namespace {

constexpr int MAX_RECENT_FILES = 10;

} // namespace

bool DocumentEditorContainer::_has_docs_tab() const {
	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		if (Object::cast_to<EditorHelp>(tab_container->get_tab_control(tab))) {
			return true;
		}
	}
	return false;
}

bool DocumentEditorContainer::_has_script_tab() const {
	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		if (Object::cast_to<ScriptEditorBase>(tab_container->get_tab_control(tab))) {
			return true;
		}
	}
	return false;
}

Array DocumentEditorContainer::_get_recent_files() const {
	return EditorSettings::get_singleton()->get_project_metadata("recent_files", config_section, Array());
}

void DocumentEditorContainer::_set_recent_files(const Array &in_files) {
	EditorSettings::get_singleton()->set_project_metadata("recent_files", config_section, in_files);
}

void DocumentEditorContainer::_add_recent_script(const String &in_path) {
	if (in_path.is_empty()) {
		return;
	}
	Array recent = _get_recent_files();
	if (recent.has(in_path)) {
		recent.erase(in_path);
	}
	recent.push_front(in_path);
	if (recent.size() > MAX_RECENT_FILES) {
		recent.resize(MAX_RECENT_FILES);
	}
	_set_recent_files(recent);
	_update_recent_scripts();
}

void DocumentEditorContainer::_update_recent_scripts() {
	const Array recent = _get_recent_files();
	recent_scripts->clear();
	for (const Variant &entry : recent) {
		recent_scripts->add_item(String(entry).replace("res://", ""));
	}

	recent_scripts->add_separator();
	recent_scripts->add_shortcut(ED_GET_SHORTCUT("script_editor/clear_recent"));
	recent_scripts->set_item_auto_translate_mode(-1, AUTO_TRANSLATE_MODE_ALWAYS);
	recent_scripts->set_item_disabled(-1, recent.is_empty());
	recent_scripts->reset_size();
}

// Returns false when the entry points at something that is gone, so the caller can drop it.
bool DocumentEditorContainer::_open_recent_path(const String &in_path) {
	if (FileAccess::exists(in_path)) {
		if (_get_recognized_extensions().find(in_path.get_extension())) {
			const Ref<Resource> loaded = ResourceLoader::load(in_path);
			if (loaded.is_valid()) {
				edit(loaded, true);
				return true;
			}
		}
		Error load_error;
		const Ref<TextFile> text = _load_text_file(in_path, &load_error);
		if (text.is_null()) {
			return false;
		}
		edit(text, true);
		return true;
	}

	if (in_path.contains("::")) {
		// A built-in script lives in its scene, so the scene opens first.
		EditorNode::get_singleton()->load_scene_or_resource(in_path.get_slice("::", 0), false, false);
		const Ref<Script> built_in = ResourceLoader::load(in_path);
		if (built_in.is_null()) {
			return false;
		}
		edit(built_in, true);
		return true;
	}

	// Anything that is not a file path is the name of a help page.
	if (in_path.is_resource_file()) {
		return false;
	}
	_help_class_open(in_path);
	return true;
}

void DocumentEditorContainer::_open_recent_script(int in_idx_arg) {
	// The last row of the menu clears the list.
	if (in_idx_arg == recent_scripts->get_item_count() - 1) {
		_set_recent_files(Array());
		member_callable(this, &DocumentEditorContainer::_update_recent_scripts).call_deferred();
		return;
	}

	Array recent = _get_recent_files();
	RETURN_IF_BAD_INDEX(in_idx_arg, recent.size());

	const String path = recent[in_idx_arg];
	if (_open_recent_path(path)) {
		return;
	}
	recent.remove_at(in_idx_arg);
	_set_recent_files(recent);
	_update_recent_scripts();
	_show_error_dialog(path);
}

void DocumentEditorContainer::_show_error_dialog(const String &in_path) {
	error_dialog->set_text(vformat(TTR("Can't open '%s'. The file could have been moved or deleted."), in_path));
	error_dialog->popup_centered();
}

void DocumentEditorContainer::_remember_closed_script(ScriptEditorBase *in_tab, bool in_save) {
	const Ref<Resource> edited = in_tab->get_edited_resource();
	if (edited.is_null()) {
		return;
	}
	// Built-in scripts are saved with their scene. A script without a path is asked about instead.
	if (in_save && !edited->is_built_in()) {
		save_current_script();
	}
	// Only a saved script can be reopened.
	if (!edited->get_path().is_empty()) {
		previous_scripts.push_back(edited->get_path());
	}
	const Ref<Script> script = edited;
	if (script.is_valid()) {
		ScriptEditor::get_singleton()->notify_script_close(script);
	}
}

void DocumentEditorContainer::_forget_history_of(const Control *in_tab) {
	int at = 0;
	while (at < history.size()) {
		if (history[at].control != in_tab) {
			at++;
			continue;
		}
		history.remove_at(at);
		history_pos--;
	}
}

void DocumentEditorContainer::_close_tab(int in_idx_arg, bool in_save) {
	if (in_idx_arg < 0 || in_idx_arg >= tab_container->get_tab_count()) {
		return;
	}
	Control *closing = tab_container->get_tab_control(in_idx_arg);

	if (ScriptEditorBase *script_tab = Object::cast_to<ScriptEditorBase>(closing)) {
		_remember_closed_script(script_tab, in_save);
	}

	// Closing goes back to the tab that was open before, not just to the previous history entry.
	_roll_back_to_pre_tab();
	_forget_history_of(closing);
	_compress_history_patterns(false);

	int next_tab = tab_container->get_current_tab();
	if (next_tab > in_idx_arg) {
		next_tab--; // The tabs after the closed one move down a place.
	}
	if (TextEditorBase *text_tab = Object::cast_to<TextEditorBase>(closing)) {
		_save_editor_state(text_tab);
	}
	heap_delete(closing);

	// While a batch is closing, the last close does the refresh.
	if (!script_close_queue.is_empty()) {
		return;
	}
	next_tab = MIN(next_tab, tab_container->get_tab_count() - 1);
	if (next_tab < 0) {
		_update_history_arrows();
		_update_mode_area();
	} else {
		if (history_pos >= 0) {
			next_tab = tab_container->get_tab_idx_from_control(history[history_pos].control);
		}
		_go_to_tab(next_tab, true);
	}

	_update_filenames();
	_save_layout();
	_update_find_replace_bar();
}

void DocumentEditorContainer::_close_current_tab(bool in_save) {
	_close_tab(tab_container->get_current_tab(), in_save);
}

void DocumentEditorContainer::_close_discard_current_tab(const String &in_str) {
	if (ScriptEditorBase *script_tab = _get_current_editor()) {
		const Ref<Script> script = script_tab->get_edited_resource();
		if (script.is_valid()) {
			script->reload_from_file();
		}
	}
	_close_tab(tab_container->get_current_tab(), false);
	erase_tab_confirm->hide();
}

void DocumentEditorContainer::_close_docs_tab() {
	for (int tab = tab_container->get_tab_count() - 1; tab >= 0; tab--) {
		if (Object::cast_to<EditorHelp>(tab_container->get_tab_control(tab))) {
			_close_tab(tab, true);
		}
	}
}

void DocumentEditorContainer::_copy_script_path() {
	ScriptEditorBase *script_tab = _get_current_editor();
	if (script_tab) {
		DisplaySystem::get_singleton()->clipboard_set(script_tab->get_edited_resource()->get_path());
	}
}

void DocumentEditorContainer::_copy_script_uid() {
	ScriptEditorBase *script_tab = _get_current_editor();
	if (!script_tab) {
		return;
	}
	const ResourceUID::ID uid = ResourceLoader::get_resource_uid(script_tab->get_edited_resource()->get_path());
	DisplaySystem::get_singleton()->clipboard_set(ResourceUID::get_singleton()->id_to_text(uid));
}

// Tabs go into the queue from the last one down, so closing one never shifts a tab that still waits.
void DocumentEditorContainer::_queue_tabs_for_close(int in_after, int in_skip) {
	for (int tab = tab_container->get_tab_count() - 1; tab > in_after; tab--) {
		if (tab != in_skip) {
			script_close_queue.push_back(tab);
		}
	}
}

void DocumentEditorContainer::_close_other_tabs() {
	_queue_tabs_for_close(-1, tab_container->get_current_tab());
	_queue_close_tabs();
}

void DocumentEditorContainer::_close_tabs_below() {
	const int keep = tab_container->get_current_tab();
	_queue_tabs_for_close(keep, -1);
	_go_to_tab(keep, true);
	_queue_close_tabs();
}

void DocumentEditorContainer::_close_all_tabs() {
	_queue_tabs_for_close(-1, -1);
	_queue_close_tabs();
}

void DocumentEditorContainer::_queue_close_tabs() {
	while (!script_close_queue.is_empty()) {
		const int tab = script_close_queue.front()->get();
		script_close_queue.pop_front();

		tab_container->set_current_tab(tab);
		ScriptEditorBase *script_tab = Object::cast_to<ScriptEditorBase>(tab_container->get_tab_control(tab));
		if (script_tab && script_tab->is_unsaved()) {
			// The queue waits for the answer and picks up again when the dialog hides.
			_ask_close_current_unsaved_tab(script_tab);
			erase_tab_confirm->connect(SCENE_NAME(visibility_changed), member_callable(this, &DocumentEditorContainer::_queue_close_tabs), CONNECT_ONE_SHOT);
			break;
		}
		_close_current_tab(false);
	}
	_update_find_replace_bar();
}

void DocumentEditorContainer::_ask_close_current_unsaved_tab(ScriptEditorBase *in_seb) {
	erase_tab_confirm->set_text(TTR("Close and save changes?") + "\n\"" + in_seb->get_document_name() + "\"");
	erase_tab_confirm->popup_centered();
}

void DocumentEditorContainer::_close_builtin_scripts_from_scene(const String &in_scene_arg) {
	// A built-in script belongs to the scene closing when its path starts with the scene path.
	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		ScriptEditorBase *script_tab = Object::cast_to<ScriptEditorBase>(tab_container->get_tab_control(tab));
		if (!script_tab) {
			continue;
		}
		const Ref<Resource> edited = script_tab->get_edited_resource();
		if (edited.is_valid() && edited->is_built_in() && edited->get_path().begins_with(in_scene_arg)) {
			_close_tab(tab, false);
			tab--;
		}
	}
}
