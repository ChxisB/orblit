/**************************************************************************/
/*  document_editor_container_edit.cpp                                    */

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/file_access.h"
#include "core/object/callable_mp.h"
#include "editor/debugger/editor_debugger_node.h"
#include "editor/doc/editor_help.h"
#include "editor/editor_node.h"
#include "editor/script/script_create_dialog.h"
#include "editor/script/script_editor_navigation_marker.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/script/script_text_editor.h"
#include "editor/script/syntax_highlighters.h"
#include "editor/script/text_editor.h"
#include "editor/settings/editor_settings.h"
#include "editor/shader/shader_text_editor.h"
#include "editor/widgets/code_editor.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/ui/tab_container.h"

namespace {

// Slot in the header row where the edit menu of a text tab goes, after the fixed buttons.
constexpr int EDIT_MENU_SLOT = 3;

void jump_to_requested_line(TextEditorBase *in_tab, int in_line, int in_col) {
	ScriptEditorNavigationMarker *marker = ScriptEditorNavigationMarker::get_singleton();
	marker->locate_begin();
	if (in_line >= 0) {
		in_tab->goto_line_and_center_if_necessary(in_line, in_col);
	} else {
		in_tab->trigger_history_save_on_navigate();
	}
	marker->locate_end();
}

} // namespace

bool DocumentEditorContainer::_open_in_external_editor(const Ref<Resource> &in_resource, int in_line, int in_col) {
	EditorDebuggerNode *debugger = EditorDebuggerNode::get_singleton();
	const Ref<Script> script = in_resource;

	const bool paused_in_other_script = debugger->get_dump_stack_script() != in_resource;
	const bool debugging_externally = debugger->get_debug_with_external_editor() && script.is_valid();
	if (!(paused_in_other_script || debugging_externally) || !in_resource->get_path().is_resource_file()) {
		return false;
	}

	const String global_path = ProjectSettings::get_singleton()->globalize_path(in_resource->get_path());
	if (ScriptEditorPlugin::open_in_external_editor(global_path, in_line, in_col)) {
		return true;
	}
	PRINT_ERROR("Couldn't open external text editor, falling back to the internal editor. Review your `text_editor/external/` editor settings.");
	return false;
}

int DocumentEditorContainer::_find_open_tab(const Ref<Resource> &in_resource) const {
	const Ref<Script> script = in_resource;
	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		ScriptEditorBase *script_tab = _script_tab_at(tab);
		if (!script_tab) {
			continue;
		}
		const Ref<Resource> shown = script_tab->get_edited_resource();
		if ((script.is_valid() && shown == in_resource) || shown->get_path() == in_resource->get_path()) {
			return tab;
		}
	}
	return -1;
}

void DocumentEditorContainer::_show_open_tab(int in_tab, int in_line, int in_col, bool in_grab_focus) {
	ScriptEditorBase *script_tab = _script_tab_at(in_tab);
	TextEditorBase *text_tab = Object::cast_to<TextEditorBase>(script_tab);
	if (text_tab) {
		text_tab->enable_editor();
	}

	if (tab_container->get_current_tab() != in_tab) {
		grab_focus_block = !in_grab_focus;
		_go_to_tab(in_tab, !text_tab);
		grab_focus_block = false;
	} else if (is_visible_in_stage() && in_grab_focus) {
		script_tab->ensure_focus();
	}

	if (text_tab) {
		jump_to_requested_line(text_tab, in_line, in_col);
	}
	document_list->ensure_current_is_visible();
}

ScriptEditorBase *DocumentEditorContainer::_make_editor_for(const Ref<Resource> &in_resource) const {
	// Later registrations win, so the factories are asked from the last one back.
	for (int factory = script_editor_func_count - 1; factory >= 0; factory--) {
		if (ScriptEditorBase *made = script_editor_funcs[factory](in_resource)) {
			return made;
		}
	}
	return nullptr;
}

void DocumentEditorContainer::_attach_edit_menu(TextEditorBase *in_tab) {
	ScriptEditorBase::EditMenusBase *menu = nullptr;
	for (ScriptEditorBase::EditMenusBase *candidate : editor_menus) {
		if (candidate->handles(in_tab)) {
			menu = candidate;
			break;
		}
	}
	if (!menu) {
		menu = in_tab->create_edit_menu(this);
	}
	if (menu->get_parent()) {
		return;
	}

	menu->hide();
	editor_menus.push_back(menu);
	menu_hb->add_child(menu);
	menu_hb->move_child(menu, EDIT_MENU_SLOT);
	for (int child = 0; child < menu->get_child_count(); child++) {
		if (Control *button = Object::cast_to<Control>(menu->get_child(child))) {
			button->set_shortcut_context(this);
		}
	}
}

void DocumentEditorContainer::_install_syntax_highlighters(TextEditorBase *in_tab, const Ref<Resource> &in_resource) {
	const Ref<Script> script = in_resource;
	const String extension = in_resource->get_path().get_extension();
	bool chosen = false;
	for (const Ref<EditorSyntaxHighlighter> &factory : syntax_highlighters) {
		Ref<EditorSyntaxHighlighter> highlighter = factory->_create();
		if (highlighter.is_null()) {
			continue;
		}
		in_tab->add_syntax_highlighter(highlighter);
		if (chosen) {
			continue;
		}

		const PackedStringArray languages = highlighter->_get_supported_languages();
		// A script picks by language. Anything else picks by extension, and a built-in shader has none.
		bool fits = false;
		if (script.is_valid()) {
			fits = languages.has(script->get_language()->get_name());
		} else {
			const bool built_in_shader = Object::cast_to<ShaderTextEditor>(in_tab) && languages.has("oshader");
			fits = languages.has(extension) || built_in_shader;
		}
		if (fits) {
			in_tab->set_syntax_highlighter(highlighter);
			chosen = true;
		}
	}
}

void DocumentEditorContainer::_connect_text_tab(TextEditorBase *in_tab, const Ref<Resource> &in_resource, bool in_grab_focus) {
	in_tab->set_tooltip_request_func(member_callable(this, &DocumentEditorContainer::_get_debug_tooltip));

	in_tab->connect("request_help", member_callable(this, &DocumentEditorContainer::_help_search));
	in_tab->connect("request_open_script_at_line", member_callable(this, &DocumentEditorContainer::_goto_script_line));
	in_tab->connect("go_to_help", member_callable(this, &DocumentEditorContainer::_help_class_goto));
	in_tab->connect("_request_save_new_history", member_callable(this, &DocumentEditorContainer::_save_new_history).bind(in_tab));
	in_tab->connect("_request_save_previous_state", member_callable(this, &DocumentEditorContainer::_save_previous_state).bind(in_tab));
	in_tab->connect("go_to_method", member_callable(this, &DocumentEditorContainer::script_goto_method));

	const String path = in_resource->get_path();
	if (script_editor_cache->has_section(path)) {
		in_tab->set_edit_state(script_editor_cache->get_value(path, "state"), in_grab_focus);
		if (ScriptTextEditor *script_text_tab = Object::cast_to<ScriptTextEditor>(in_tab)) {
			script_text_tab->store_previous_state();
		}
	}

	if (CodeTextEditor *code_editor = in_tab->get_code_editor()) {
		code_editor->set_zoom_factor(zoom_factor);
		code_editor->connect("zoomed", member_callable(this, &DocumentEditorContainer::_set_script_zoom_factor));
		code_editor->connect(SCENE_NAME(visibility_changed), member_callable(this, &DocumentEditorContainer::_update_code_editor_zoom_factor).bind(code_editor));
	}
}

bool DocumentEditorContainer::_open_new_editor_tab(const Ref<Resource> &in_resource, int in_line, int in_col, bool in_grab_focus) {
	ScriptEditorBase *new_tab = _make_editor_for(in_resource);
	RETURN_VALUE_IF_NULL(new_tab, false);
	new_tab->set_edited_resource(in_resource);

	grab_focus_block = !in_grab_focus;
	tab_container->add_child(new_tab);
	grab_focus_block = false;

	TextEditorBase *text_tab = Object::cast_to<TextEditorBase>(new_tab);
	if (text_tab) {
		if (in_grab_focus) {
			text_tab->enable_editor();
		}
		_attach_edit_menu(text_tab);
	}

	_update_filenames();
	grab_focus_block = !in_grab_focus;
	_go_to_tab(tab_container->get_tab_count() - 1);
	ensure_select_current();
	grab_focus_block = false;
	_add_recent_script(in_resource->get_path());

	// Deleting a file in the file system loses the resource path, so the tab keeps its own copy to be found by.
	new_tab->edited_file_data.path = in_resource->get_path();
	new_tab->edited_file_data.last_modified_time = FileAccess::get_modified_time(in_resource->get_path());

	new_tab->connect("name_changed", member_callable(this, &DocumentEditorContainer::_update_filenames));
	new_tab->connect("_validation_updated", member_callable(this, &DocumentEditorContainer::_validation_updated));

	if (text_tab) {
		_install_syntax_highlighters(text_tab, in_resource);
		_connect_text_tab(text_tab, in_resource, in_grab_focus);
	}

	sort_document_editors();
	_save_layout();

	// The file may have changed on disk before it was opened.
	_test_script_times_on_disk(in_resource);
	_update_modified_scripts_for_external_editor(in_resource);

	if (text_tab) {
		jump_to_requested_line(text_tab, in_line, in_col);
	}
	ScriptEditor::get_singleton()->notify_script_changed(in_resource);
	return true;
}

bool DocumentEditorContainer::edit(const Ref<Resource> &in_resource, int in_line, int in_col, bool in_grab_focus) {
	if (in_resource.is_null()) {
		return false;
	}

	const Ref<Script> script = in_resource;
	// With an external editor, the dominant script is opened only when the setting asks for it.
	const bool external = ScriptEditor::get_singleton()->should_use_external_editor(in_resource);
	const bool open_dominant = GET_EDITOR_SETTING("text_editor/behavior/files/open_dominant_script_on_scene_change");
	const bool should_open = (open_dominant && !external) || !EditorNode::get_singleton()->is_changing_scene();

	if (script.is_valid() && script->get_language()->overrides_external_editor()) {
		if (should_open && script->get_language()->open_in_external_editor(script, MAX(in_line, 0), in_col) != OK) {
			PRINT_ERROR("Couldn't open script in the overridden external text editor");
		}
		return false;
	}
	if (external && _open_in_external_editor(in_resource, in_line, in_col)) {
		return false;
	}

	const int open_tab = _find_open_tab(in_resource);
	if (open_tab < 0) {
		return _open_new_editor_tab(in_resource, in_line, in_col, in_grab_focus);
	}
	if (should_open) {
		_show_open_tab(open_tab, in_line, in_col, in_grab_focus);
	}
	return true;
}

Control *DocumentEditorContainer::get_active_editor() const {
	return tab_container->get_current_tab_control();
}

Vector<Control *> DocumentEditorContainer::get_all_editors() const {
	Vector<Control *> all;
	const int tab_count = tab_container->get_tab_count();
	all.reserve(tab_count);
	for (int tab = 0; tab < tab_count; tab++) {
		all.push_back(tab_container->get_tab_control(tab));
	}
	return all;
}

void DocumentEditorContainer::focus_active_editor() {
	Control *active = get_active_editor();
	ScriptEditorBase *script_tab = Object::cast_to<ScriptEditorBase>(active);
	if (script_tab && script_tab->get_base_editor()) {
		script_tab->get_base_editor()->grab_focus();
	} else if (EditorHelp *help_tab = Object::cast_to<EditorHelp>(active)) {
		help_tab->set_focused();
	}
}

Vector<Ref<Script>> DocumentEditorContainer::get_open_scripts() const {
	Vector<Ref<Script>> open_scripts;
	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		ScriptEditorBase *script_tab = _script_tab_at(tab);
		const Ref<Script> script = script_tab ? Ref<Script>(script_tab->get_edited_resource()) : Ref<Script>();
		if (script.is_valid()) {
			open_scripts.push_back(script);
		}
	}
	return open_scripts;
}

ScriptEditorBase *DocumentEditorContainer::get_resource_editor(const Ref<Resource> &in_res) const {
	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		ScriptEditorBase *script_tab = _script_tab_at(tab);
		if (script_tab && script_tab->get_edited_resource() == in_res) {
			return script_tab;
		}
	}
	return nullptr;
}

bool DocumentEditorContainer::script_goto_method(Ref<Script> in_script, const String &in_method) {
	const int method_line = in_script->get_member_line(in_method);
	return method_line != -1 && edit(in_script, method_line, 0);
}

void DocumentEditorContainer::open_script_create_dialog(const String &in_base_name, const String &in_base_path) {
	_menu_option(FILE_MENU_NEW_SCRIPT);
	script_create_dialog->config(in_base_name, in_base_path);
}

void DocumentEditorContainer::open_text_file_create_dialog(const String &in_base_path, const String &in_base_name) {
	_menu_option(FILE_MENU_NEW_TEXTFILE);
	file_dialog->set_current_dir(in_base_path);
	file_dialog->set_current_file(in_base_name);
}

int DocumentEditorContainer::_find_help_tab(const String &in_class) const {
	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		EditorHelp *help_tab = Object::cast_to<EditorHelp>(tab_container->get_tab_control(tab));
		if (help_tab && help_tab->get_class() == in_class) {
			return tab;
		}
	}
	return -1;
}

EditorHelp *DocumentEditorContainer::_make_help_tab() {
	EditorHelp *page = heap_new(EditorHelp);
	page->connect("go_to_help", member_callable(this, &DocumentEditorContainer::_help_class_goto));
	page->connect("_request_save_new_history", member_callable(this, &DocumentEditorContainer::_save_new_history).bind(page));
	return page;
}

void DocumentEditorContainer::_add_help_tab(EditorHelp *in_page, const String &in_recent_name) {
	tab_container->add_child(in_page);
	_update_filenames();
	_go_to_tab(tab_container->get_tab_count() - 1);
	sort_document_editors();
	_add_recent_script(in_recent_name);
	_save_layout();
}

void DocumentEditorContainer::_help_class_open(const String &in_class) {
	if (in_class.is_empty()) {
		return;
	}
	const int existing = _find_help_tab(in_class);
	if (existing >= 0) {
		_go_to_tab(existing, true);
		return;
	}

	EditorHelp *page = _make_help_tab();
	// The class is set before the page is a tab, so the page has a name when it gets selected.
	ScriptEditorNavigationMarker::get_singleton()->locate_begin();
	page->go_to_class(in_class);
	ScriptEditorNavigationMarker::get_singleton()->locate_end();
	_add_help_tab(page, in_class);
}

void DocumentEditorContainer::_help_class_goto(const String &in_desc_arg) {
	const String class_name = in_desc_arg.get_slicec(':', 1);
	const int existing = _find_help_tab(class_name);
	EditorHelp *page = existing >= 0 ? Object::cast_to<EditorHelp>(tab_container->get_tab_control(existing)) : _make_help_tab();

	ScriptEditorNavigationMarker::get_singleton()->locate_begin();
	page->go_to_help(in_desc_arg);
	ScriptEditorNavigationMarker::get_singleton()->locate_end();

	if (existing >= 0) {
		_go_to_tab(existing);
		return;
	}
	_add_help_tab(page, page->get_class());
}

void DocumentEditorContainer::update_doc(const String &in_name_arg) {
	const int help_tab = _find_help_tab(in_name_arg);
	if (help_tab >= 0) {
		Object::cast_to<EditorHelp>(tab_container->get_tab_control(help_tab))->update_doc();
	}
}

void DocumentEditorContainer::clear_docs_from_script(const Ref<Script> &in_script) {
	RETURN_IF(in_script.is_null());

	DocTools *docs = EditorHelp::get_doc_data();
	for (const DocData::ClassDoc &class_doc : in_script->get_documentation()) {
		if (docs->has_doc(class_doc.name)) {
			docs->remove_doc(class_doc.name);
		}
	}
}

void DocumentEditorContainer::update_docs_from_script(const Ref<Script> &in_script) {
	RETURN_IF(in_script.is_null());

	for (const DocData::ClassDoc &class_doc : in_script->get_documentation()) {
		EditorHelp::get_doc_data()->add_doc(class_doc);
		update_doc(class_doc.name);
	}
}

void DocumentEditorContainer::_help_search(const String &in_text) {
	ScriptEditor::get_singleton()->open_help_search_dialog(in_text);
}
