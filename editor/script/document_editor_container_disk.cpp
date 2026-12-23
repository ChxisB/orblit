/**************************************************************************/
/*  document_editor_container_disk.cpp                                    */

#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/os/thread.h"
#include "editor/debugger/editor_debugger_node.h"
#include "editor/editor_node.h"
#include "editor/script/graph_script_editor.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/script/script_text_editor.h"
#include "editor/script/text_editor.h"
#include "editor/settings/editor_settings.h"
#include "editor/shader/shader_text_editor.h"
#include "scene/resources/shader.h"
#include "scene/resources/shader_include.h"
#include "scene/stage/entity.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/tab_container.h"
#include "scene/ui/tree.h"

namespace {

// Loading with the cache ignored returns what is on disk now, not the copy in memory.
template <typename T>
Ref<T> read_current_from_disk(const Ref<T> &in_loaded) {
	return ResourceLoader::load(in_loaded->get_path(), in_loaded->get_class(), ResourceFormatLoader::CACHE_MODE_IGNORE);
}

void gather_scripts_below(Entity *in_root, Entity *in_node, HashSet<Ref<Script>> &out_scripts) {
	const bool in_scene = in_node == in_root || in_node->get_owner() == in_root;
	if (!in_scene) {
		return;
	}
	const Ref<Script> attached = in_node->get_script();
	if (attached.is_valid()) {
		out_scripts.insert(attached);
	}
	for (int child = 0; child < in_node->get_child_count(); child++) {
		gather_scripts_below(in_root, in_node->get_child(child), out_scripts);
	}
}

bool refresh_shader_tab(ShaderTextEditor *in_tab, const Ref<Resource> &in_edited) {
	String code;
	const Ref<Shader> shader = in_edited;
	const Ref<ShaderInclude> include = in_edited;
	if (shader.is_valid()) {
		const Ref<Shader> on_disk = read_current_from_disk(shader);
		RETURN_VALUE_IF(on_disk.is_null(), false);
		code = on_disk->get_code();
	} else if (include.is_valid()) {
		const Ref<ShaderInclude> on_disk = read_current_from_disk(include);
		RETURN_VALUE_IF(on_disk.is_null(), false);
		code = on_disk->get_code();
	}
	in_tab->set_code_block_changed(code);
	return true;
}

} // namespace

bool DocumentEditorContainer::_test_script_times_on_disk(Ref<Resource> in_for_script) {
	disk_changed_list->clear();
	TreeItem *list_root = disk_changed_list->create_item();

	const bool auto_reload = GET_EDITOR_SETTING("text_editor/behavior/files/auto_reload_scripts_on_external_change");
	bool any_changed = false;
	bool must_ask = false;

	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		ScriptEditorBase *script_tab = _script_tab_at(tab);
		if (!script_tab) {
			continue;
		}
		const Ref<Resource> edited = script_tab->get_edited_resource();
		const bool wanted_other = in_for_script.is_valid() && edited.is_valid() && in_for_script != edited;
		// A built-in script is saved with its scene, so it has no file time of its own.
		if (wanted_other || edited->is_built_in()) {
			continue;
		}

		const String file_path = script_tab->edited_file_data.path;
		if (script_tab->edited_file_data.last_modified_time == FileAccess::get_modified_time(file_path)) {
			continue;
		}
		disk_changed_list->create_item(list_root)->set_text(0, file_path.get_file());
		must_ask = must_ask || !auto_reload || script_tab->is_unsaved();
		any_changed = true;
	}

	if (!any_changed) {
		return false;
	}
	if (!must_ask) {
		reload_scripts();
		return false;
	}
	member_callable((Window *)disk_changed, &Window::popup_centered_ratio).call_deferred(0.3);
	return true;
}

void DocumentEditorContainer::_update_modified_scripts_for_external_editor(Ref<Script> in_for_script) {
	const bool use_external_editor = bool(GET_EDITOR_SETTING("text_editor/external/use_external_editor"));

	RETURN_IF_NULL(get_stage());

	HashSet<Ref<Script>> scene_scripts;
	if (Entity *scene_root = get_stage()->get_edited_scene_root()) {
		gather_scripts_below(scene_root, scene_root, scene_scripts);
	}

	for (const Ref<Script> &script : scene_scripts) {
		const bool handled_elsewhere = !use_external_editor && !script->get_language()->overrides_external_editor();
		const bool wanted_other = in_for_script.is_valid() && in_for_script != script;
		if (handled_elsewhere || wanted_other || script->is_built_in()) {
			continue;
		}
		if (script->get_last_modified_time() == FileAccess::get_modified_time(script->get_path())) {
			continue;
		}

		const Ref<Script> on_disk = read_current_from_disk(script);
		CONTINUE_IF(on_disk.is_null());
		script->set_source_code(on_disk->get_source_code());
		script->set_last_modified_time(on_disk->get_last_modified_time());
		script->update_exports();

		trigger_live_script_reload(script->get_path());
	}
}

void DocumentEditorContainer::reload_open_files() {
	_test_script_times_on_disk();
	_update_modified_scripts_for_external_editor();
}

void DocumentEditorContainer::reload_scripts(bool in_refresh_only) {
	// Resource reloads touch the scene, so they run on the main thread.
	if (Thread::is_main_thread()) {
		_reload_scripts(in_refresh_only);
		return;
	}
	member_callable(this, &DocumentEditorContainer::_reload_scripts).call_deferred(in_refresh_only);
}

// Returns false when the tab needs no refresh of its text afterwards.
bool DocumentEditorContainer::_reload_changed_tab(ScriptEditorBase *in_tab, const Ref<Resource> &in_edited) {
	const uint64_t disk_time = FileAccess::get_modified_time(in_edited->get_path());
	if (in_tab->edited_file_data.last_modified_time == disk_time) {
		return false;
	}
	in_tab->edited_file_data.last_modified_time = disk_time;

	if (GraphScriptEditor *graph_tab = Object::cast_to<GraphScriptEditor>(in_tab)) {
		graph_tab->reload_from_file();
		update_docs_from_script(Ref<Script>(in_edited));
		return false;
	}

	const Ref<Script> script = in_edited;
	if (script.is_valid()) {
		const Ref<Script> on_disk = read_current_from_disk(script);
		RETURN_VALUE_IF(on_disk.is_null(), false);
		script->set_source_code(on_disk->get_source_code());
		script->reload(true);
		update_docs_from_script(script);
	}

	const Ref<JSON> json = in_edited;
	if (json.is_valid()) {
		const Ref<JSON> on_disk = read_current_from_disk(json);
		RETURN_VALUE_IF(on_disk.is_null(), false);
		json->parse(on_disk->get_parsed_text(), true);
	}

	const Ref<TextFile> text_file = in_edited;
	if (text_file.is_valid()) {
		text_file->reload_from_file();
	}

	ShaderTextEditor *shader_tab = Object::cast_to<ShaderTextEditor>(in_tab);
	return shader_tab == nullptr || refresh_shader_tab(shader_tab, in_edited);
}

void DocumentEditorContainer::_reload_scripts(bool in_refresh_only) {
	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		ScriptEditorBase *script_tab = _script_tab_at(tab);
		if (!script_tab) {
			continue;
		}
		const Ref<Resource> edited = script_tab->get_edited_resource();
		if (edited->is_built_in()) {
			continue;
		}

		if (in_refresh_only) {
			// The caller only wants the recorded file time brought up to date.
			script_tab->edited_file_data.last_modified_time = FileAccess::get_modified_time(edited->get_path());
		} else if (!_reload_changed_tab(script_tab, edited)) {
			continue;
		}

		if (TextEditorBase *text_tab = Object::cast_to<TextEditorBase>(script_tab)) {
			const Dictionary kept_state = text_tab->get_edit_state();
			text_tab->reload_text();
			text_tab->set_edit_state(kept_state);
		}
	}
	disk_changed->hide();
}

void DocumentEditorContainer::_files_moved(const String &in_old_file, const String &in_new_file) {
	if (!script_editor_cache->has_section(in_old_file)) {
		return;
	}

	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		ScriptEditorBase *script_tab = _script_tab_at(tab);
		if (script_tab && script_tab->edited_file_data.path == in_old_file) {
			script_tab->edited_file_data.path = in_new_file;
			break;
		}
	}

	// The cache file is written later, when the editor layout is saved.
	const Variant kept_state = script_editor_cache->get_value(in_old_file, "state");
	script_editor_cache->erase_section(in_old_file);
	script_editor_cache->set_value(in_new_file, "state", kept_state);

	// The debugger knows breakpoints by path, so they move with the file.
	const bool new_path_debuggable = !in_new_file.begins_with("local://") && ResourceLoader::exists(in_new_file, "Script");
	for (int line : _get_cached_breakpoints_for_script(in_new_file)) {
		EditorDebuggerNode::get_singleton()->set_breakpoint(in_old_file, line + 1, false);
		if (new_path_debuggable) {
			EditorDebuggerNode::get_singleton()->set_breakpoint(in_new_file, line + 1, true);
		}
	}
}

void DocumentEditorContainer::_file_removed(const String &in_removed_file) {
	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		ScriptEditorBase *script_tab = _script_tab_at(tab);
		if (script_tab && script_tab->edited_file_data.path == in_removed_file) {
			// The file is gone with no undo, so the tab goes without a save prompt.
			_close_tab(tab, false);
		}
	}

	if (!script_editor_cache->has_section(in_removed_file)) {
		return;
	}
	for (int line : _get_cached_breakpoints_for_script(in_removed_file)) {
		EditorDebuggerNode::get_singleton()->set_breakpoint(in_removed_file, line + 1, false);
	}
	script_editor_cache->erase_section(in_removed_file);
}

Ref<Resource> DocumentEditorContainer::open_file(const String &in_file) {
	if (_get_recognized_extensions().find(in_file.get_extension())) {
		Ref<Resource> loaded = ResourceLoader::load(in_file);
		if (loaded.is_null()) {
			_warn_cannot_load(in_file);
			return Ref<Resource>();
		}
		edit(loaded);
		return loaded;
	}

	Error load_error;
	const Ref<TextFile> text = _load_text_file(in_file, &load_error);
	if (load_error != OK) {
		_warn_cannot_load(in_file);
		return Ref<Resource>();
	}
	if (text.is_null()) {
		return Ref<Resource>();
	}
	edit(text);
	return text;
}

bool DocumentEditorContainer::can_open_file(const String &in_file) const {
	if (in_file.is_empty() || !FileAccess::exists(in_file)) {
		return false;
	}
	if (handled_resource_types.has(ResourceLoader::get_resource_type(in_file))) {
		return true;
	}
	if (!is_main_editor || !textfile_extensions.has(in_file.get_extension())) {
		return false;
	}
	Error load_error;
	const Ref<TextFile> text = _load_text_file(in_file, &load_error);
	return text.is_valid() && load_error == OK;
}

Error DocumentEditorContainer::close_file(const String &in_file) {
	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		ScriptEditorBase *script_tab = _script_tab_at(tab);
		if (!script_tab || script_tab->get_edited_resource()->get_path() != in_file) {
			continue;
		}
		// Unsaved edits are dropped, because the caller is deleting the file.
		if (script_tab->is_unsaved()) {
			script_tab->get_edited_resource()->reload_from_file();
		}
		_close_tab(tab, false);
		return OK;
	}
	return ERR_FILE_NOT_FOUND;
}

void DocumentEditorContainer::_add_callback(Object *in_obj, const String &in_function, const PackedStringArray &in_args) {
	RETURN_IF_NULL(in_obj);
	const Ref<Script> script = in_obj->get_script();
	RETURN_IF(script.is_null());
	if (!script->get_language()->can_make_function()) {
		return;
	}

	EditorNode::get_singleton()->push_item(script.ptr());

	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		ScriptTextEditor *text_tab = Object::cast_to<ScriptTextEditor>(tab_container->get_tab_control(tab));
		if (!text_tab || text_tab->get_edited_resource() != script) {
			continue;
		}

		text_tab->add_callback(in_function, in_args);
		_go_to_tab(tab, true);

		// An external editor picks the change up from disk, so a file-backed script is saved at once.
		if (script->is_built_in()) {
			text_tab->apply_code();
			script->reload(true);
		} else {
			save_current_script();
		}
		break;
	}

	// The callback was added for the previous item, so selecting it again fills the Inspector and the signals panel.
	EditorNode::get_singleton()->edit_previous_item();
}
