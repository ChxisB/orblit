/**************************************************************************/
/*  document_editor_container_menu.cpp                                    */

#include "core/io/resource_loader.h"
#include "core/os/os.h"
#include "core/version.h"
#include "editor/doc/editor_help.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_paths.h"
#include "editor/inspector/editor_context_menu_plugin.h"
#include "editor/script/code_file_dialog.h"
#include "editor/script/find_in_files.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/shader/shader_create_dialog.h"
#include "editor/widgets/editor_file_dialog.h"
#include "editor/widgets/editor_toaster.h"
#include "scene/resources/shader.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/tab_container.h"

namespace {

bool is_native_class_page(EditorHelp *in_help) {
	if (in_help == nullptr) {
		return false;
	}
	const HashMap<String, DocData::ClassDoc>::ConstIterator found = EditorHelp::get_doc_data()->class_list.find(in_help->get_class());
	return found && !found->value.is_script_doc;
}

void open_online_documentation(ScriptEditorBase *in_script_tab, EditorHelp *in_help) {
	String url = ORBLIT_VERSION_DOCS_URL "/";
	if (is_native_class_page(in_help)) {
		url = vformat(ORBLIT_VERSION_DOCS_URL "/classes/class_%s.html", in_help->get_class().to_lower());
	} else if (in_script_tab) {
		url = vformat(ORBLIT_VERSION_DOCS_URL "%s", in_script_tab->get_doc_url_path());
	}
	OS::get_singleton()->shell_open(url);
}

void reload_tool_script(ScriptEditorBase *in_tab) {
	const Ref<Script> script = in_tab->get_edited_resource();
	if (script.is_null()) {
		EditorNode::get_singleton()->show_warning(TTR("Can't obtain the script for reloading."));
		return;
	}
	if (!script->is_tool()) {
		EditorNode::get_singleton()->show_warning(TTR("Reload only takes effect on tool scripts."));
		return;
	}
	script->reload(true);
}

void run_edited_script(ScriptEditorBase *in_tab) {
	const Ref<Script> script = in_tab->get_edited_resource();
	if (script.is_null()) {
		EditorToaster::get_singleton()->popup_str(TTR("Cannot run the edited file because it's not a script."), EditorToaster::SEVERITY_WARNING);
		return;
	}
	in_tab->apply_code();
	EditorNode::get_singleton()->run_editor_script(script);
}

void show_edited_file_in_file_system(const ScriptEditorBase *in_tab) {
	const Ref<Resource> resource = in_tab->get_edited_resource();
	String path = resource->get_path();
	if (path.is_empty()) {
		return;
	}
	// A built-in script has no file of its own, so its scene is shown.
	if (resource->is_built_in()) {
		path = path.get_slice("::", 0);
	}
	FileSystemDock::get_singleton()->navigate_to_path(path);
}

void show_shader_create_dialog(ShaderCreateDialog *in_dialog, const String &in_type) {
	const String folder = FileSystemDock::get_singleton()->get_current_path().get_base_dir();
	in_dialog->config(folder.path_join("new_shader"), false, false, in_type);
	in_dialog->popup_centered();
}

} // namespace

void DocumentEditorContainer::_warn_cannot_load(const String &in_path) {
	EditorNode::get_singleton()->show_warning(TTR("Could not load file at:") + "\n\n" + in_path, TTR("Error!"));
}

// Every file dialog here starts the same way, then the caller adds its filters and title.
void DocumentEditorContainer::_begin_file_dialog(int in_mode, int in_option) {
	file_dialog->set_file_mode(static_cast<EditorFileDialog::FileMode>(in_mode));
	file_dialog->set_access(EditorFileDialog::ACCESS_FILESYSTEM);
	file_dialog_option = in_option;
	file_dialog->clear_filters();
}

void DocumentEditorContainer::_show_new_text_file_dialog() {
	_begin_file_dialog(EditorFileDialog::FILE_MODE_SAVE_FILE, FILE_MENU_NEW_TEXTFILE);
	for (const String &extension : textfile_extensions) {
		file_dialog->add_filter("*." + extension, extension.to_upper());
	}
	file_dialog->set_title(TTRC("New Text File..."));
	file_dialog->popup_file_dialog();
}

void DocumentEditorContainer::_show_open_file_dialog() {
	_begin_file_dialog(EditorFileDialog::FILE_MODE_OPEN_FILE, FILE_MENU_OPEN);

	List<String> script_extensions;
	ResourceLoader::get_recognized_extensions_for_type("Script", &script_extensions);
	for (const String &extension : script_extensions) {
		file_dialog->add_filter("*." + extension, extension.to_upper());
	}
	for (const String &extension : textfile_extensions) {
		file_dialog->add_filter("*." + extension, extension.to_upper());
	}
	file_dialog->set_title(TTRC("Open File"));
	file_dialog->popup_file_dialog();
}

void DocumentEditorContainer::_reopen_closed_script() {
	if (previous_scripts.is_empty()) {
		return;
	}
	const String path = previous_scripts.back()->get();
	previous_scripts.pop_back();

	const bool built_in = !path.is_resource_file();
	if (built_in || _get_recognized_extensions().find(path.get_extension())) {
		if (built_in) {
			// A built-in script can only load once its scene is open.
			EditorNode::get_singleton()->load_scene_or_resource(path.get_slice("::", 0), false, false);
		}
		const Ref<Resource> reloaded = ResourceLoader::load(path);
		if (reloaded.is_valid()) {
			edit(reloaded);
		} else {
			_warn_cannot_load(path);
		}
		file_dialog_option = -1;
		return;
	}

	Error load_error;
	const Ref<TextFile> text = _load_text_file(path, &load_error);
	if (load_error != OK) {
		_warn_cannot_load(path);
	}
	if (text.is_valid()) {
		edit(text);
		file_dialog_option = -1;
	}
}

void DocumentEditorContainer::_save_current_as(ScriptEditorBase *in_tab) {
	_auto_format_text(in_tab);

	const Ref<Resource> resource = in_tab->get_edited_resource();
	const Ref<TextFile> text_file = resource;
	if (text_file.is_valid()) {
		_begin_file_dialog(EditorFileDialog::FILE_MODE_SAVE_FILE, FILE_MENU_SAVE_AS);
		const String old_path = text_file->get_path();
		file_dialog->set_title(TTRC("Save File As..."));
		file_dialog->set_current_dir(old_path.get_base_dir());
		file_dialog->set_current_file(old_path.get_file());
		file_dialog->popup_file_dialog();
		return;
	}

	// The docs of a script come from its source, so they are rebuilt around the save.
	const Ref<Script> script = resource;
	if (script.is_valid()) {
		clear_docs_from_script(script);
	}
	EditorNode::get_singleton()->push_item(resource.ptr());
	EditorNode::get_singleton()->save_resource_as(resource);
	if (script.is_valid()) {
		update_docs_from_script(script);
	}
}

void DocumentEditorContainer::_move_current_tab(int in_step) {
	const int target = tab_container->get_current_tab() + in_step;
	if (target < 0 || target >= tab_container->get_tab_count()) {
		return;
	}
	tab_container->move_child(tab_container->get_current_tab_control(), target);
	document_list->update_list();
}

void DocumentEditorContainer::_script_menu_option(int in_option, ScriptEditorBase *in_tab) {
	switch (in_option) {
		case FILE_MENU_SAVE:
			save_current_script();
			break;
		case FILE_MENU_SAVE_AS:
			_save_current_as(in_tab);
			break;
		case FILE_MENU_SOFT_RELOAD_TOOL:
			reload_tool_script(in_tab);
			break;
		case FILE_MENU_RUN:
			run_edited_script(in_tab);
			break;
		case FILE_MENU_SHOW_IN_FILE_SYSTEM:
			show_edited_file_in_file_system(in_tab);
			break;
		case FILE_MENU_COPY_UID:
			_copy_script_uid();
			break;
		case FILE_MENU_COPY_PATH:
			_copy_script_path();
			break;
	}
}

void DocumentEditorContainer::_help_menu_option(int in_option, EditorHelp *in_help) {
	switch (in_option) {
		case HELP_SEARCH_FIND:
			in_help->popup_search();
			break;
		case HELP_SEARCH_FIND_NEXT:
			in_help->search_again();
			break;
		case HELP_SEARCH_FIND_PREVIOUS:
			in_help->search_again(true);
			break;
	}
}

void DocumentEditorContainer::_create_menu_option(int in_option) {
	switch (in_option) {
		case FILE_MENU_NEW:
			if (mode_selected != MODE_CODE) {
				_menu_option(FILE_MENU_NEW_SCRIPT);
				break;
			}
			code_file_dialog->config(FileSystemDock::get_singleton()->get_current_directory());
			code_file_dialog->popup_centered();
			break;
		case FILE_MENU_NEW_SCRIPT:
			script_create_dialog->config("Entity", "new_script", false, false);
			script_create_dialog->popup_centered();
			break;
		case FILE_MENU_NEW_SHADER:
			show_shader_create_dialog(shader_create_dialog, "Shader");
			break;
		case FILE_MENU_NEW_INCLUDE:
			show_shader_create_dialog(shader_create_dialog, "ShaderInclude");
			break;
		case FILE_MENU_OPEN_SHADER:
			InspectorDock::get_singleton()->open_resource("Shader");
			break;
		case FILE_MENU_OPEN_INCLUDE:
			InspectorDock::get_singleton()->open_resource("ShaderInclude");
			break;
	}
}

void DocumentEditorContainer::_search_menu_option(int in_option, ScriptEditorBase *in_script_tab, EditorHelp *in_help_tab) {
	switch (in_option) {
		case SEARCH_IN_FILES:
		case REPLACE_IN_FILES:
			FindInFiles::get_singleton()->open_dock("", in_option == REPLACE_IN_FILES);
			break;
		case SEARCH_WEBSITE:
			open_online_documentation(in_script_tab, in_help_tab);
			break;
		case SEARCH_HELP:
			_help_search();
			break;
	}
}

void DocumentEditorContainer::_tab_menu_option(int in_option, ScriptEditorBase *in_script_tab) {
	switch (in_option) {
		case FILE_MENU_SAVE_ALL:
			if (!_test_script_times_on_disk()) {
				save_all_scripts();
			}
			break;
		case FILE_MENU_INSPECT:
			if (in_script_tab && in_script_tab->get_edited_resource().is_valid()) {
				EditorNode::get_singleton()->push_item(in_script_tab->get_edited_resource().ptr());
			}
			break;
		case FILE_MENU_INSPECT_NATIVE_SHADER_CODE: {
			const Ref<Shader> shader = in_script_tab ? Ref<Shader>(in_script_tab->get_edited_resource()) : Ref<Shader>();
			if (shader.is_valid()) {
				shader->inspect_native_shader_code();
			}
			break;
		}
		case FILE_MENU_CLOSE:
			if (in_script_tab && in_script_tab->is_unsaved()) {
				_ask_close_current_unsaved_tab(in_script_tab);
			} else {
				_close_current_tab(false);
			}
			break;
		case FILE_MENU_MOVE_DOWN:
			_move_current_tab(1);
			break;
		case FILE_MENU_MOVE_UP:
			_move_current_tab(-1);
			break;
	}
}

void DocumentEditorContainer::_menu_option(int in_option) {
	// Ids from context menu plugins start above every id of this menu.
	if (in_option >= EditorContextMenuPlugin::BASE_ID) {
		EditorContextMenuPluginManager::get_singleton()->activate_custom_option(EditorContextMenuPlugin::CONTEXT_SLOT_SCRIPT_EDITOR, in_option);
		return;
	}

	// Entries that run one member function and need nothing from the current tab.
	struct PlainAction {
		int option;
		void (DocumentEditorContainer::*run)();
	};
	static const PlainAction plain_actions[] = {
		{ FILE_MENU_NEW_TEXTFILE, &DocumentEditorContainer::_show_new_text_file_dialog },
		{ FILE_MENU_OPEN, &DocumentEditorContainer::_show_open_file_dialog },
		{ FILE_MENU_REOPEN_CLOSED, &DocumentEditorContainer::_reopen_closed_script },
		{ FILE_MENU_HISTORY_NEXT, &DocumentEditorContainer::_history_forward },
		{ FILE_MENU_HISTORY_PREV, &DocumentEditorContainer::_history_back },
		{ FILE_MENU_SORT, &DocumentEditorContainer::sort_document_editors },
		{ FILE_MENU_CLOSE_DOCS, &DocumentEditorContainer::_close_docs_tab },
		{ FILE_MENU_CLOSE_OTHER_TABS, &DocumentEditorContainer::_close_other_tabs },
		{ FILE_MENU_CLOSE_TABS_BELOW, &DocumentEditorContainer::_close_tabs_below },
		{ FILE_MENU_CLOSE_ALL, &DocumentEditorContainer::_close_all_tabs },
	};
	for (const PlainAction &action : plain_actions) {
		if (action.option == in_option) {
			(this->*action.run)();
		}
	}

	Control *current = tab_container->get_current_tab_control();
	ScriptEditorBase *script_tab = Object::cast_to<ScriptEditorBase>(current);
	EditorHelp *help_tab = Object::cast_to<EditorHelp>(current);

	_create_menu_option(in_option);
	_tab_menu_option(in_option, script_tab);
	_search_menu_option(in_option, script_tab, help_tab);

	if (script_tab) {
		_script_menu_option(in_option, script_tab);
	} else if (help_tab) {
		_help_menu_option(in_option, help_tab);
	}
}

void DocumentEditorContainer::_theme_option(int in_option) {
	switch (in_option) {
		case THEME_SAVE_AS:
			_show_save_theme_as_dialog();
			break;
		case THEME_RELOAD:
			EditorSettings::get_singleton()->mark_setting_changed("text_editor/theme/color_theme");
			EditorSettings::get_singleton()->notify_changes();
			break;
		case THEME_IMPORT:
			_begin_file_dialog(EditorFileDialog::FILE_MODE_OPEN_FILE, THEME_IMPORT);
			file_dialog->set_title(TTRC("Import Theme"));
			file_dialog->add_filter("*.tet");
			file_dialog->popup_file_dialog();
			break;
	}
}

void DocumentEditorContainer::_show_save_theme_as_dialog() {
	_begin_file_dialog(EditorFileDialog::FILE_MODE_SAVE_FILE, THEME_SAVE_AS);
	file_dialog->add_filter("*.tet");
	const String themes_dir = EditorPaths::get_singleton()->get_text_editor_themes_dir();
	file_dialog->set_current_path(themes_dir.path_join(GET_EDITOR_SETTING("text_editor/theme/color_theme")) + " New");
	file_dialog->set_title(TTRC("Save Theme As..."));
	file_dialog->popup_file_dialog();
}

void DocumentEditorContainer::_update_online_doc() {
	EditorHelp *help_tab = Object::cast_to<EditorHelp>(tab_container->get_current_tab_control());
	if (is_native_class_page(help_tab)) {
		site_search->set_tooltip_text(vformat(TTR("Open '%s' in Orblit online documentation."), help_tab->get_class()));
	} else {
		site_search->set_tooltip_text(TTRC("Open Orblit online documentation."));
	}
}

void DocumentEditorContainer::_prepare_file_menu() {
	PopupMenu *popup = file_menu->get_popup();
	auto set_row_disabled = [popup](int in_id, bool in_disabled) {
		popup->set_item_disabled(popup->get_item_index(in_id), in_disabled);
	};

	ScriptEditorBase *script_tab = _get_current_editor();
	const Ref<Resource> edited = script_tab ? script_tab->get_edited_resource() : Ref<Resource>();
	const Ref<Script> script = edited;
	const bool no_tabs = tab_container->get_tab_count() < 1;

	set_row_disabled(FILE_MENU_REOPEN_CLOSED, previous_scripts.is_empty());
	if (edited.is_valid()) {
		set_row_disabled(FILE_MENU_SAVE, false);
		set_row_disabled(FILE_MENU_SAVE_AS, false);
	}
	set_row_disabled(FILE_MENU_SAVE_ALL, !_has_script_tab());
	set_row_disabled(FILE_MENU_CLOSE, no_tabs);
	set_row_disabled(FILE_MENU_CLOSE_ALL, no_tabs);
	set_row_disabled(FILE_MENU_SOFT_RELOAD_TOOL, script.is_null() || !script->is_tool());
	set_row_disabled(FILE_MENU_RUN, script.is_null());
}

void DocumentEditorContainer::_file_menu_closed() {
	PopupMenu *popup = file_menu->get_popup();
	for (int row = 0; row < popup->get_item_count(); row++) {
		popup->set_item_disabled(row, false);
	}
}
