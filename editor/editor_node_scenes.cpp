/**************************************************************************/
/*  editor_node_scenes.cpp                                                */

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/file_access.h"
#include "core/io/missing_resource.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/string/translation_system.h"
#include "editor/debugger/editor_debugger_node.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/docks/inspector_dock.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/file_system/dependency_editor.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/file_system/editor_paths.h"
#include "editor/scene/editor_scene_tabs.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "scene/resources/prefab.h"
#include "scene/stage/stage.h"
#include "scene/ui/color_picker.h"
#include "scene/ui/popup.h"
#include "scene/ui/scroll_bar.h"
#include "systems/rendering/rendering_system.h"

void EditorNode::set_edited_scene(Entity *in_scene_arg) {
	set_edited_scene_root(in_scene_arg, true);
}

void EditorNode::set_edited_scene_root(Entity *in_scene_arg, bool in_auto_add) {
	Entity *previous_root = get_editor_data().get_edited_scene_root();
	RETURN_IF_MSG(in_scene_arg && in_scene_arg != previous_root && in_scene_arg->get_parent(), "Non-null nodes that are set as edited scene should not have a parent node.");

	if (in_auto_add && previous_root && previous_root->get_parent() == scene_root) {
		scene_root->remove_child(previous_root);
	}
	get_editor_data().set_edited_scene_root(in_scene_arg);

	if (Popup *popup = Object::cast_to<Popup>(in_scene_arg)) {
		popup->show();
	}
	StageDock::get_singleton()->set_edited_scene(in_scene_arg);
	if (get_stage()) {
		get_stage()->set_edited_scene_root(in_scene_arg);
	}
	if (in_auto_add && in_scene_arg) {
		scene_root->add_child(in_scene_arg, true);
	}
}

String EditorNode::get_preview_locale() const {
	const Ref<TranslationDomain> &domain = TranslationSystem::get_singleton()->get_main_domain();
	return domain->is_enabled() ? domain->get_locale_override() : String();
}

bool EditorNode::is_pseudolocalization_enabled() const {
	return TranslationSystem::get_singleton()->get_main_domain()->is_pseudolocalization_enabled();
}

void EditorNode::set_preview_locale(const String &in_locale, bool in_pseudolocalization) {
	if (get_preview_locale() == in_locale && is_pseudolocalization_enabled() == in_pseudolocalization) {
		return;
	}

	TranslationSystem *translations = TranslationSystem::get_singleton();
	const Ref<TranslationDomain> domain = translations->get_main_domain();
	// Without a preview the domain follows the fallback locale.
	domain->set_locale_override(in_locale.is_empty() ? translations->get_fallback_locale() : in_locale);
	domain->set_pseudolocalization_enabled(in_pseudolocalization);
	// Editor texts can be identifiers that must never be translated, so translation is on only during a preview.
	domain->set_enabled(in_pseudolocalization || !in_locale.is_empty());

	EditorSettings::get_singleton()->set_project_metadata("editor_metadata", "preview_locale", in_locale);
	_translation_resources_changed();
}

Dictionary EditorNode::_get_main_scene_state() {
	Dictionary state;
	state["scene_tree_offset"] = StageDock::get_singleton()->get_tree_editor()->get_scene_tree()->get_vscroll_bar()->get_value();
	state["property_edit_offset"] = InspectorDock::get_inspector_singleton()->get_scroll_offset();
	state["node_filter"] = StageDock::get_singleton()->get_filter();
	return state;
}

void EditorNode::_set_main_scene_state(const Dictionary &in_state_arg) {
	if (in_state_arg.has("scene_tree_offset")) {
		StageDock::get_singleton()->get_tree_editor()->get_scene_tree()->get_vscroll_bar()->set_value(in_state_arg["scene_tree_offset"]);
	}
	if (in_state_arg.has("property_edit_offset")) {
		InspectorDock::get_inspector_singleton()->set_scroll_offset(in_state_arg["property_edit_offset"]);
	}
	if (in_state_arg.has("node_filter")) {
		StageDock::get_singleton()->set_filter(in_state_arg["node_filter"]);
	}

	// These come last, because they read the state that was restored above.
	EditorDebuggerNode::get_singleton()->update_live_edit_root();
	ScriptEditor::get_singleton()->set_scene_root_script(editor_data.get_scene_root_script(editor_data.get_edited_scene()));
	editor_data.notify_edited_scene_changed();
	emit_signal(CACHED_NAME("scene_changed"));
	// SDFGI is reset at the very end so that late changes to the scene are picked up.
	RenderingSystem::get_singleton()->sdfgi_reset();
}

Ref<ConfigFile> EditorNode::_load_scene_config(const String &in_scene_path) {
	Ref<ConfigFile> states;
	states.instantiate();
	states->load(EditorPaths::get_singleton()->get_project_settings_dir().path_join(in_scene_path.get_file() + "-editstate-" + in_scene_path.md5_text() + ".cfg"));
	return states;
}

bool EditorNode::is_changing_scene() const {
	return changing_scene;
}

void EditorNode::_set_current_scene(int in_idx_arg) {
	if (in_idx_arg != editor_data.get_edited_scene()) {
		_set_current_scene_nocheck(in_idx_arg);
	}
}

void EditorNode::_set_current_scene_nocheck(int in_idx_arg, bool in_ignore_state) {
	// The folding of an unsaved scene is kept in case the scene is rebuilt.
	const String scene_path = editor_data.get_scene_path(in_idx_arg);
	if (scene_path.is_empty() && editor_data.get_edited_scene_root(in_idx_arg)) {
		editor_folding.save_scene_folding(editor_data.get_edited_scene_root(in_idx_arg), scene_path);
	}

	changing_scene = true;
	if (!in_ignore_state) {
		editor_data.save_edited_scene_state(editor_selection, &editor_history, _get_main_scene_state());
	}

	Entity *old_scene = get_editor_data().get_edited_scene_root();
	editor_selection->clear();
	StageDock::get_singleton()->clear_previous_node_selection();
	editor_data.set_edited_scene(in_idx_arg);
	Entity *new_scene = editor_data.get_edited_scene_root();

	// Only a different scene is taken out of the tree, because adding and removing the same one is slow.
	if (old_scene && new_scene != old_scene && old_scene->get_parent() == scene_root) {
		scene_root->remove_child(old_scene);
	}
	if (Popup *popup = Object::cast_to<Popup>(new_scene)) {
		popup->show();
	}
	StageDock::get_singleton()->set_edited_scene(new_scene);
	if (get_stage()) {
		get_stage()->set_edited_scene_root(new_scene);
	}
	if (new_scene && new_scene->get_parent() != scene_root) {
		scene_root->add_child(new_scene, true);
	}

	if (editor_data.check_and_update_scene(in_idx_arg)) {
		if (!editor_data.get_scene_path(in_idx_arg).is_empty()) {
			editor_folding.load_scene_folding(editor_data.get_edited_scene_root(in_idx_arg), scene_path);
		}
		EditorUndoRedoManager::get_singleton()->clear_history(editor_data.get_scene_history_id(in_idx_arg), false);
	}
	resource_count.clear();
	StageDock::get_singleton()->get_tree_editor()->update_tree();
	_update_title();

	_set_main_scene_state(editor_data.restore_edited_scene_state(editor_selection, &editor_history));
	_update_undo_redo_allowed();
	_update_unsaved_cache();
	changing_scene = false;

	if (GET_EDITOR_SETTING("interface/scene_tabs/auto_select_current_scene_file")) {
		FileSystemDock::get_singleton()->select_path(scene_path);
	}
}

void EditorNode::setup_built_in_resource(const Ref<Resource> &in_resource, const String &in_owner_path) {
	const Ref<MissingResource> missing = in_resource;
	const String resource_class = missing.is_valid() ? missing->get_original_class() : in_resource->get_class();

	// A random id can clash with a resource that is already cached, so it is drawn until the path is free.
	String unique_id;
	String final_path;
	do {
		unique_id = resource_class + "_" + Resource::generate_scene_unique_id();
		final_path = in_owner_path + "::" + unique_id;
	} while (ResourceCache::has(final_path));
	in_resource->set_scene_unique_id(unique_id);
	in_resource->set_path(final_path);
}

void EditorNode::setup_color_picker(ColorPicker *in_picker) {
	EditorSettings *settings = EditorSettings::get_singleton();
	const int color_mode = settings->get_project_metadata("color_picker", "color_mode", GET_EDITOR_SETTING("interface/inspector/default_color_picker_mode"));
	const int shape = settings->get_project_metadata("color_picker", "picker_shape", GET_EDITOR_SETTING("interface/inspector/default_color_picker_shape"));

	in_picker->set_editor_settings(settings);
	in_picker->set_color_mode(ColorPicker::ColorModeType(color_mode));
	in_picker->set_picker_shape(ColorPicker::PickerShapeType(shape));
	in_picker->set_edit_intensity(GET_EDITOR_SETTING("interface/inspector/color_picker_show_intensity"));

	in_picker->set_quick_open_callback(member_callable(this, &EditorNode::_palette_quick_open_dialog));
	in_picker->set_palette_saved_callback(member_callable(EditorFileSystem::get_singleton(), &EditorFileSystem::update_file));
	palette_file_selected_callback = member_callable(in_picker, &ColorPicker::_quick_open_palette_file_selected);
}

void EditorNode::register_hdr_viewport(Viewport *in_viewport) {
	const bool hdr_output = GET_PROJECT_SETTING("display/window/hdr/request_hdr_output");
	const bool hdr_planar = GET_PROJECT_SETTING("rendering/viewport/hdr_planar");
	in_viewport->set_use_hdr_2d(hdr_planar || hdr_output);
	hdr_viewports.push_back(in_viewport->get_instance_id());
}

bool EditorNode::is_scene_open(const String &in_path) {
	for (int i = 0; i < editor_data.get_edited_scene_count(); i++) {
		if (editor_data.get_scene_path(i) == in_path) {
			return true;
		}
	}
	return false;
}

bool EditorNode::is_multi_window_enabled() const {
	return !Stage::get_singleton()->get_root()->is_embedding_subwindows() && !GET_EDITOR_SETTING("interface/editor/display/single_window_mode") && GET_EDITOR_SETTING("interface/multi_window/enable");
}

int EditorNode::new_scene() {
	int index = editor_data.add_edited_scene(-1);
	// The new tab is current before the empty placeholder tabs are removed.
	_set_current_scene(index);

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	for (int i = 0; i < editor_data.get_edited_scene_count() - 1; i++) {
		const bool is_placeholder = !history->is_history_unsaved(editor_data.get_scene_history_id(i)) && editor_data.get_scene_path(i).is_empty() && editor_data.get_edited_scene_root(i) == nullptr;
		if (is_placeholder) {
			editor_data.remove_scene(i);
			index--;
		}
	}

	editor_data.clear_editor_states();
	scene_tabs->update_scene_tabs();
	return index;
}

Error EditorNode::_load_scene_resource(const String &in_path, bool in_ignore_broken_deps, Ref<Prefab> &out_prefab) {
	dependency_errors.clear();
	Error err = OK;
	out_prefab = ResourceLoader::load(in_path, "", ResourceFormatLoader::CACHE_MODE_REPLACE, &err);

	if (!in_ignore_broken_deps && !dependency_errors.is_empty()) {
		current_menu_option = -1;
		dependency_error->show(in_path, dependency_errors);
		dependency_errors.clear();
		return ERR_FILE_MISSING_DEPENDENCIES;
	}
	if (out_prefab.is_null()) {
		_dialog_display_load_error(in_path, err);
		return ERR_FILE_NOT_FOUND;
	}

	// A scene does not count as broken because of its own path.
	dependency_errors.erase(in_path);
	for (const KeyValue<String, HashSet<String>> &broken : dependency_errors) {
		String report = vformat(TTR("Scene '%s' has broken dependencies:"), broken.key) + "\n";
		for (const String &missing : broken.value) {
			report += "\t" + missing + "\n";
		}
		add_io_error(report);
	}

	// Others may use the cached scene already, so it takes the new state instead of being replaced.
	if (!ResourceCache::has(in_path)) {
		out_prefab->set_path(in_path, true);
		return OK;
	}
	const Ref<Prefab> cached = ResourceCache::get_ref(in_path);
	if (cached.is_valid()) {
		cached->replace_state(out_prefab->get_state());
		cached->set_last_modified_time(out_prefab->get_last_modified_time());
		out_prefab = cached;
	}
	return OK;
}

void EditorNode::_attach_loaded_scene(Entity *in_scene, const Ref<Prefab> &in_prefab, const String &in_path) {
	int index = editor_data.get_edited_scene();
	if (index == -1 || editor_data.get_edited_scene_root() || !editor_data.get_scene_path(index).is_empty()) {
		index = editor_data.add_edited_scene(-1);
	}
	editor_data.set_scene_root(index, in_scene);
	editor_data.set_scene_resource(index, in_prefab);

	const Ref<ConfigFile> saved_states = _load_scene_config(in_path);
	if (saved_states->has_section("editor_states")) {
		editor_data.load_editor_plugin_states_from_config(saved_states, index);
	}

	if (editor_folding.has_folding_data(in_path)) {
		editor_folding.load_scene_folding(in_scene, in_path);
	} else if (GET_EDITOR_SETTING("interface/inspector/auto_unfold_foreign_scenes")) {
		editor_folding.unfold_scene(in_scene);
		editor_folding.save_scene_folding(in_scene, in_path);
	}
}

Error EditorNode::load_scene(const String &in_scene_arg, bool in_ignore_broken_deps, bool in_set_inherited, bool in_force_open_imported, bool in_update_tabs) {
	const String lpath = ProjectSettings::get_singleton()->localize_path(ResourceUID::ensure_path(in_scene_arg));
	_update_prev_closed_scenes(lpath, false);

	if (!in_set_inherited) {
		if (is_scene_open(lpath)) {
			return OK;
		}
		if (!in_force_open_imported && FileAccess::exists(lpath + ".import")) {
			open_imported->set_text(vformat(TTR("Scene '%s' was automatically imported, so it can't be modified.\nTo make changes to it, a new inherited scene can be created."), lpath.get_file()));
			open_imported->popup_centered();
			new_inherited_button->grab_focus();
			open_import_request = lpath;
			return OK;
		}
	}
	if (!lpath.begins_with("res://")) {
		show_warning(TTR("Error loading scene, it must be inside the project path. Use 'Import' to open the scene, then save it inside the project path."));
		return ERR_FILE_NOT_FOUND;
	}

	Ref<Prefab> prefab;
	const Error load_error = _load_scene_resource(lpath, in_ignore_broken_deps, prefab);
	if (load_error != OK) {
		return load_error;
	}

	Entity *new_scene = prefab->instantiate(in_set_inherited ? Prefab::GEN_EDIT_STATE_MAIN_INHERITED : Prefab::GEN_EDIT_STATE_MAIN);
	if (!new_scene) {
		prefab.unref();
		_dialog_display_load_error(lpath, ERR_FILE_CORRUPT);
		return ERR_FILE_CORRUPT;
	}
	if (in_set_inherited) {
		const Ref<SceneState> state = prefab->get_state();
		state->set_path(lpath);
		new_scene->set_scene_inherited_state(state);
		new_scene->set_scene_file_path(String());
	}
	new_scene->set_scene_instance_state(Ref<SceneState>());

	if (!restoring_scenes) {
		save_editor_layout_delayed();
		_add_to_recent_scenes(lpath);
	}
	_attach_loaded_scene(new_scene, prefab, lpath);
	if (in_update_tabs) {
		scene_tabs->update_scene_tabs();
	}
	return OK;
}

Error EditorNode::open_scene(const String &in_scene_arg, bool in_ignore_broken_deps, bool in_set_inherited, bool in_force_open_imported) {
	if (!is_inside_stage()) {
		defer_load_scene = in_scene_arg;
		return OK;
	}

	const String lpath = ProjectSettings::get_singleton()->localize_path(ResourceUID::ensure_path(in_scene_arg));
	if (!in_set_inherited) {
		for (int i = 0; i < editor_data.get_edited_scene_count(); i++) {
			if (editor_data.get_scene_path(i) == lpath) {
				_set_current_scene(i);
				scene_tabs->update_scene_tabs();
				return OK;
			}
		}
	}

	const bool ignore_state = !editor_data.get_edited_scene_root();
	const int scene_count = editor_data.get_edited_scene_count();
	RETURN_IF_ERROR(load_scene(in_scene_arg, in_ignore_broken_deps, in_set_inherited, in_force_open_imported));
	const bool added_tab = editor_data.get_edited_scene_count() > scene_count;
	// A load adds a tab or fills the empty one. An imported scene does neither until its dialog is answered.
	if (!added_tab && !(ignore_state && editor_data.get_edited_scene_root())) {
		return OK;
	}

	const int new_index = added_tab ? editor_data.get_edited_scene_count() - 1 : editor_data.get_edited_scene();
	Entity *new_scene = editor_data.get_edited_scene_root(new_index);
	RETURN_VALUE_IF_NULL(new_scene, ERR_BUG);

	_set_current_scene_nocheck(new_index, ignore_state);
	if (editor_data.get_edited_scene_count() == 1) {
		// The empty history of the first scene is dropped, which can free the object that the inspector shows.
		InspectorDock::get_inspector_singleton()->cleanup_object();
	}
	// Plugins may read node transforms while they set up, so the pending updates are applied first.
	get_stage()->flush_transform_notifications();
	EditorDebuggerNode::get_singleton()->update_live_edit_root();

	if (restoring_scenes && new_scene->get_instance_id() != editor_history.get_current()) {
		editor_history.add_object(new_scene->get_instance_id());
	}
	if (in_set_inherited) {
		EditorUndoRedoManager::get_singleton()->set_history_as_unsaved(editor_data.get_current_edited_scene_history_id());
	}
	_update_title();
	return OK;
}
