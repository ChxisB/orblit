/**************************************************************************/
/*  document_editor_container_layout.cpp                                  */

#include "core/io/config_file.h"
#include "core/io/resource_loader.h"
#include "editor/debugger/editor_debugger_node.h"
#include "editor/doc/editor_help.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_paths.h"
#include "editor/script/script_editor_navigation_marker.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/script/text_editor.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/code_editor.h"
#include "scene/ui/split_container.h"
#include "scene/ui/tab_container.h"

namespace {

struct TabSortRow {
	String key;
	int group = 0;
	int position = 0;
	Control *tab = nullptr;

	bool operator<(const TabSortRow &in_other) const {
		if (group != in_other.group) {
			return group < in_other.group;
		}
		if (key == in_other.key) {
			return position < in_other.position;
		}
		return key.filenocasecmp_to(in_other.key) < 0;
	}
};

} // namespace

String DocumentEditorContainer::_help_page_label(EditorHelp *in_help) {
	const String class_name = in_help->get_class();
	return class_name.is_empty() ? TTR("Unknown Help Class") : class_name.unquote();
}

void DocumentEditorContainer::_apply_editor_settings() {
	textfile_extensions.clear();
	for (const String &extension : String(GET_EDITOR_SETTING("docks/filesystem/textfile_extensions")).split(",", false)) {
		textfile_extensions.insert(extension);
	}

	convert_indent_on_save = GET_EDITOR_SETTING("text_editor/behavior/files/convert_indent_on_save");
	trim_final_newlines_on_save = GET_EDITOR_SETTING("text_editor/behavior/files/trim_final_newlines_on_save");
	trim_trailing_whitespace_on_save = GET_EDITOR_SETTING("text_editor/behavior/files/trim_trailing_whitespace_on_save");

	document_outline->update_editor_settings();
	_update_autosave_timer();

	const DocumentNameDisplayMode old_name_mode = document_display_name_mode;
	document_display_name_mode = (DocumentNameDisplayMode)(int)GET_EDITOR_SETTING("text_editor/script_list/list_script_names_as");
	if (old_name_mode != document_display_name_mode) {
		_update_filenames();
	}

	const DocumentSortMode old_sort_mode = document_sort_by_mode;
	const bool old_group_help = document_sort_group_help_pages;
	document_sort_by_mode = (DocumentSortMode)(int)GET_EDITOR_SETTING("text_editor/script_list/sort_scripts_by");
	document_sort_group_help_pages = GET_EDITOR_SETTING("text_editor/script_list/group_help_pages");
	if (old_sort_mode != document_sort_by_mode || old_group_help != document_sort_group_help_pages) {
		sort_document_editors();
	}

	const bool old_highlight = highlight_scene_scripts;
	highlight_scene_scripts = GET_EDITOR_SETTING("text_editor/script_list/highlight_scene_scripts");
	if (highlight_scene_scripts && !old_highlight) {
		_connect_to_scene();
	}

	document_list->update_editor_settings();
	ScriptSystem::set_reload_scripts_on_save(GET_EDITOR_SETTING("text_editor/behavior/files/auto_reload_and_parse_scripts_on_save"));

	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		if (TextEditorBase *text_tab = Object::cast_to<TextEditorBase>(tab_container->get_tab_control(tab))) {
			text_tab->update_settings();
		}
	}
}

String DocumentEditorContainer::_tab_display_name(ScriptEditorBase *in_tab) const {
	const String path = in_tab->get_edited_resource()->get_path();
	const String name = in_tab->get_document_name();
	switch (document_display_name_mode) {
		case DISPLAY_FULL_PATH: {
			return path;
		}
		case DISPLAY_DIR_AND_NAME: {
			const String folder = path.get_base_dir().get_file();
			return folder.is_empty() ? name : folder.path_join(name);
		}
		case DISPLAY_NAME: {
			return name;
		}
	}
	return String();
}

void DocumentEditorContainer::_update_filenames() {
	if (restoring_layout) {
		return;
	}

	const int tab_count = tab_container->get_tab_count();
	PackedStringArray shown_names;
	PackedStringArray identity_paths;
	LocalVector<bool> unsaved_flags;
	shown_names.reserve(tab_count);
	identity_paths.reserve(tab_count);
	unsaved_flags.reserve(tab_count);

	for (int tab = 0; tab < tab_count; tab++) {
		Control *page = tab_container->get_tab_control(tab);
		if (ScriptEditorBase *script_tab = Object::cast_to<ScriptEditorBase>(page)) {
			unsaved_flags.push_back(script_tab->is_unsaved());
			identity_paths.push_back(script_tab->get_edited_resource()->get_path());
			shown_names.push_back(_tab_display_name(script_tab));
		}
		if (EditorHelp *help_tab = Object::cast_to<EditorHelp>(page)) {
			const String label = _help_page_label(help_tab);
			unsaved_flags.push_back(false);
			identity_paths.push_back(label);
			shown_names.push_back(label);
		}
	}

	// Equal names get a folder prefix, so two tabs never look alike.
	EditorNode::disambiguate_filenames(identity_paths, shown_names);

	for (int slot = 0; slot < shown_names.size(); slot++) {
		const String title = unsaved_flags[slot] ? shown_names[slot] + "(*)" : shown_names[slot];
		tab_container->set_tab_title(slot, title);
		tab_container->get_tab_control(slot)->set_name(title);
	}

	document_list->update_list();
	_update_document_name_button();
}

void DocumentEditorContainer::sort_document_editors() {
	if (restoring_layout) {
		return;
	}
	if (document_sort_by_mode == SORT_BY_NONE && !document_sort_group_help_pages) {
		return;
	}

	LocalVector<TabSortRow> rows;
	rows.reserve(tab_container->get_tab_count());
	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		TabSortRow row;
		row.position = tab;
		row.tab = tab_container->get_tab_control(tab);

		if (ScriptEditorBase *script_tab = Object::cast_to<ScriptEditorBase>(row.tab)) {
			if (document_sort_by_mode == SORT_BY_NAME) {
				row.key = script_tab->get_document_name().to_lower();
			} else if (document_sort_by_mode == SORT_BY_PATH) {
				row.key = script_tab->get_edited_resource()->get_path();
			}
		}
		if (EditorHelp *help_tab = Object::cast_to<EditorHelp>(row.tab)) {
			row.group = document_sort_group_help_pages ? 1 : 0;
			row.key = _help_page_label(help_tab).to_lower();
		}
		rows.push_back(row);
	}

	rows.sort();
	for (int slot = 0; slot < (int)rows.size(); slot++) {
		tab_container->move_child(rows[slot].tab, slot);
	}
	document_list->update_list();
}

// Opens one saved entry and returns whether a tab came up for it.
bool DocumentEditorContainer::_open_for_restore(const String &in_path) {
	bool as_resource = false;
	if (in_path.is_resource_file()) {
		as_resource = bool(_get_recognized_extensions().find(in_path.get_extension()));
	} else {
		// A built-in script is only there when its scene is open and the script is loaded.
		const Ref<Script> cached = ResourceCache::get_ref(in_path);
		if (cached.is_null()) {
			return false;
		}
		as_resource = true;
	}

	if (as_resource) {
		const Ref<Resource> loaded = ResourceLoader::load(in_path);
		return loaded.is_valid() && edit(loaded, false);
	}
	Error load_error;
	const Ref<TextFile> text = _load_text_file(in_path, &load_error);
	return load_error == OK && text.is_valid() && edit(text, false);
}

void DocumentEditorContainer::_restore_script_tab(const Variant &in_entry, HashSet<String> &out_restored) {
	// An entry is a bare path, or a dictionary with the path and the saved editor state.
	String path = in_entry;
	const Dictionary info = in_entry;
	if (!info.is_empty()) {
		path = info["path"];
	}

	if (!_script_exists(path)) {
		if (script_editor_cache->has_section(path)) {
			script_editor_cache->erase_section(path);
		}
		return;
	}
	if (!path.is_resource_file() && !EditorNode::get_singleton()->is_scene_open(path.get_slice("::", 0))) {
		return;
	}
	out_restored.insert(path);

	if (!_open_for_restore(path) || info.is_empty()) {
		return;
	}
	TextEditorBase *opened = Object::cast_to<TextEditorBase>(tab_container->get_tab_control(tab_container->get_tab_count() - 1));
	if (opened) {
		opened->set_edit_state(info["state"]);
	}
}

// Cached state of files that are gone is dropped. Files that still exist give their breakpoints back to the debugger.
void DocumentEditorContainer::_sync_closed_script_cache(const HashSet<String> &in_restored) {
	for (const String &cached_path : script_editor_cache->get_sections()) {
		if (in_restored.has(cached_path)) {
			continue;
		}
		if (!_script_exists(cached_path)) {
			script_editor_cache->erase_section(cached_path);
			continue;
		}
		for (int line : _get_cached_breakpoints_for_script(cached_path)) {
			EditorDebuggerNode::get_singleton()->set_breakpoint(cached_path, line + 1, true);
		}
	}
}

void DocumentEditorContainer::_select_saved_tab(const Ref<ConfigFile> &in_layout) {
	bool found_saved = false;
	const String saved_path = in_layout->has_section_key(config_section, "selected_script") ? String(in_layout->get_value(config_section, "selected_script")) : String();
	// A saved script that is no longer open selects nothing.
	for (int tab = 0; tab < tab_container->get_tab_count() && !saved_path.is_empty(); tab++) {
		ScriptEditorBase *script_tab = _script_tab_at(tab);
		if (script_tab && script_tab->get_edited_resource()->get_path() == saved_path) {
			_go_to_tab(tab, true);
			found_saved = true;
			break;
		}
	}
	ensure_select_current();
	if (found_saved || tab_container->get_child_count() == 0) {
		return;
	}

	ScriptEditorNavigationMarker::get_singleton()->locate_begin();
	Control *shown = tab_container->get_current_tab_control();
	TextEditorBase *text_tab = Object::cast_to<TextEditorBase>(shown);
	if (text_tab && text_tab->get_code_editor()) {
		text_tab->get_code_editor()->trigger_history_save_on_navigate();
	}
	if (EditorHelp *help_tab = Object::cast_to<EditorHelp>(shown)) {
		help_tab->trigger_history_save_on_navigate();
	}
	ScriptEditorNavigationMarker::get_singleton()->locate_end();
}

void DocumentEditorContainer::set_window_layout(Ref<ConfigFile> in_layout) {
	const bool has_scripts = in_layout->has_section_key(config_section, "open_scripts");
	const bool has_help = in_layout->has_section_key(config_section, "open_help");
	if (!has_scripts && !has_help) {
		return;
	}

	const Array saved_scripts = in_layout->get_value(config_section, "open_scripts");
	Array saved_help;
	if (has_help) {
		saved_help = in_layout->get_value(config_section, "open_help");
	}

	restoring_layout = true;
	ScriptEditorNavigationMarker::get_singleton()->init_begin();
	_set_script_zoom_factor(in_layout->get_value(config_section, "zoom_factor", 1.0f));

	HashSet<String> restored_paths;
	for (const Variant &entry : saved_scripts) {
		_restore_script_tab(entry, restored_paths);
	}
	for (const Variant &class_entry : saved_help) {
		const String class_name = class_entry;
		if (!class_name.is_empty()) {
			_help_class_open(class_name);
		}
	}

	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		tab_container->get_tab_control(tab)->set_meta("__editor_pass", Variant());
	}
	if (in_layout->has_section_key(config_section, "script_split_offset")) {
		script_split->set_split_offset(in_layout->get_value(config_section, "script_split_offset"));
	}
	if (in_layout->has_section_key(config_section, "list_split_offset")) {
		list_split->set_split_offset(in_layout->get_value(config_section, "list_split_offset"));
	}

	_sync_closed_script_cache(restored_paths);
	restoring_layout = false;

	_update_filenames();
	sort_document_editors();
	ScriptEditorNavigationMarker::get_singleton()->init_end();
	_select_saved_tab(in_layout);
}

void DocumentEditorContainer::get_window_layout(Ref<ConfigFile> in_layout) {
	Array open_scripts;
	Array open_help;
	String selected_path;
	const Control *current = tab_container->get_current_tab_control();
	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		Control *page = tab_container->get_tab_control(tab);
		if (ScriptEditorBase *script_tab = Object::cast_to<ScriptEditorBase>(page)) {
			const String path = script_tab->get_edited_resource()->get_path();
			// A tab without a file has nothing to restore.
			if (!path.is_empty()) {
				if (page == current) {
					selected_path = path;
				}
				_save_editor_state(script_tab);
				open_scripts.push_back(path);
			}
		}
		if (EditorHelp *help_tab = Object::cast_to<EditorHelp>(page)) {
			open_help.push_back(help_tab->get_class());
		}
	}

	in_layout->set_value(config_section, "open_scripts", open_scripts);
	in_layout->set_value(config_section, "selected_script", selected_path);
	in_layout->set_value(config_section, "open_help", open_help);
	in_layout->set_value(config_section, "script_split_offset", script_split->get_split_offset());
	in_layout->set_value(config_section, "list_split_offset", list_split->get_split_offset());
	in_layout->set_value(config_section, "zoom_factor", zoom_factor);

	script_editor_cache->save(EditorPaths::get_singleton()->get_project_settings_dir().path_join(cache_path));
}
