/**************************************************************************/
/*  editor_node_dialogs.cpp                                               */

#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_node.h"
#include "editor/export/project_zip_packer.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/run/editor_run_bar.h"
#include "editor/scene/editor_scene_tabs.h"
#include "editor/scene/spatial/mesh_library_editor_plugin.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/resources/spatial/mesh_library.h"

void EditorNode::_set_main_scene_from_dialog(const String &in_file) {
	ProjectSettings *project = ProjectSettings::get_singleton();
	project->set("application/run/main_scene", ResourceUID::path_to_uid(in_file));
	project->save();
}

void EditorNode::_apply_scene_save_dialog(const String &in_file) {
	const bool closes_tab = current_menu_option == SCENE_CLOSE || current_menu_option == SCENE_TAB_CLOSE;
	const bool from_tab_menu = current_menu_option == SCENE_TAB_SAVE_SCENE || current_menu_option == SCENE_TAB_SAVE_AS_MAIN_SCENE || current_menu_option == SCENE_TAB_SAVE_AS_AND_RUN;
	int scene_idx = -1;
	if (closes_tab) {
		scene_idx = tab_closing_idx;
	} else if (from_tab_menu) {
		scene_idx = scene_tabs->get_option_tab();
	}

	if (file->get_file_mode() == EditorFileDialog::FILE_MODE_SAVE_FILE) {
		for (int i = 0; i < editor_data.get_edited_scene_count(); i++) {
			if (i != scene_idx && editor_data.get_scene_path(i) == in_file) {
				show_warning(TTR("Can't overwrite scene that is still open!"));
				return;
			}
		}

		save_default_environment();
		_save_scene_with_preview(in_file, scene_idx);
		_add_to_recent_scenes(in_file);
		save_editor_layout_delayed();
		if (scene_idx != -1) {
			_discard_changes();
		} else {
			// The history of later undo and redo steps is matched by path, so the open scene takes the new one.
			editor_data.set_scene_path(editor_data.get_edited_scene(), in_file);
		}
	}

	switch (current_menu_option) {
		case SCENE_MULTI_SAVE_AS_SCENE:
			_proceed_save_asing_scene_tabs();
			break;
		case SCENE_TAB_SAVE_AS_MAIN_SCENE:
			_menu_option_confirm(EditorSceneTabs::SCENE_SET_AS_MAIN_SCENE, true);
			break;
		case SCENE_TAB_SAVE_AS_AND_RUN:
			project_run_bar->play_custom_scene(in_file);
			break;
		default:
			break;
	}
}

void EditorNode::_apply_mesh_library_export(const String &in_file) {
	const Dictionary &options = file_export_lib->get_selected_options();
	const bool merge = options.get(TTR("Merge With Existing"), true);
	const bool apply_transforms = options.get(TTR("Apply MeshInstance Transforms"), false);

	Ref<MeshLibrary> library;
	if (merge && FileAccess::exists(in_file)) {
		library = ResourceLoader::load(in_file, "MeshLibrary");
		if (library.is_null()) {
			show_warning(TTR("Can't load MeshLibrary for merging!"));
			return;
		}
	} else {
		library.instantiate();
	}

	MeshLibraryEditor::update_library_file(editor_data.get_edited_scene_root(), library, merge, apply_transforms);
	if (ResourceSaver::save(library, in_file) != OK) {
		show_warning(TTR("Error saving MeshLibrary!"));
	} else if (ResourceCache::has(in_file)) {
		// The editor may hold the old library, so the cached copy reads the new file.
		ResourceLoader::load(in_file)->reload_from_file();
	}
}

void EditorNode::_apply_resource_save_dialog(const String &in_file) {
	if (saving_resource.is_null()) {
		return;
	}
	save_resource_in_path(saving_resource, in_file);
	saving_resource = Ref<Resource>();

	const ObjectID current_id = editor_history.get_current();
	Object *current_object = current_id.is_valid() ? ObjectRegistry::get_instance(current_id) : nullptr;
	RETURN_IF_NULL(current_object);
	InspectorDock::get_inspector_singleton()->update_properties_recursive();
}

void EditorNode::_dialog_action(String in_file) {
	const bool saving = file->get_file_mode() == EditorFileDialog::FILE_MODE_SAVE_FILE;
	switch (current_menu_option) {
		case SCENE_NEW_INHERITED_SCENE:
			// A rootless scene on screen is closed in favor of the new one.
			if (!editor_data.get_edited_scene_root()) {
				_menu_option_confirm(SCENE_CLOSE, true);
			}
			open_scene(in_file, false, true);
			break;
		case SCENE_OPEN_SCENE:
			open_scene(in_file);
			break;
		case SETTINGS_PICK_MAIN_SCENE:
			_set_main_scene_from_dialog(in_file);
			project_run_bar->play_main_scene((bool)pick_main_scene->get_meta("from_native", false));
			break;
		case SCENE_CLOSE:
		case SCENE_TAB_CLOSE:
		case SCENE_SAVE_SCENE:
		case SCENE_MULTI_SAVE_AS_SCENE:
		case SCENE_SAVE_AS_SCENE:
		case SCENE_TAB_SAVE_SCENE:
		case SCENE_TAB_SAVE_AS_MAIN_SCENE:
		case SCENE_TAB_SAVE_AS_AND_RUN:
			_apply_scene_save_dialog(in_file);
			break;
		case SAVE_AND_RUN:
		case SAVE_AND_RUN_MAIN_SCENE: {
			const bool runs_main = current_menu_option == SAVE_AND_RUN_MAIN_SCENE;
			if (runs_main) {
				_set_main_scene_from_dialog(in_file);
			}
			if (saving) {
				save_default_environment();
				_save_scene_with_preview(in_file);
				if (runs_main) {
					project_run_bar->play_main_scene((bool)pick_main_scene->get_meta("from_native", false));
				} else {
					project_run_bar->play_custom_scene(in_file);
				}
			}
		} break;
		case FILE_EXPORT_MESH_LIBRARY:
			_apply_mesh_library_export(in_file);
			break;
		case PROJECT_PACK_AS_ZIP:
			ProjectZIPPacker::pack_project_zip(in_file);
			RETURN_IF_MSG(FileAccess::open(in_file, FileAccess::READ).is_null(), vformat("Unable to create ZIP file at: %s. Check for write permissions and whether you have enough disk space left.", in_file));
			break;
		case RESOURCE_SAVE:
		case RESOURCE_SAVE_AS:
			_apply_resource_save_dialog(in_file);
			break;
		case LAYOUT_SAVE:
			_apply_layout_save(in_file);
			break;
		case LAYOUT_DELETE:
			_apply_layout_delete(in_file);
			break;
		default:
			if (saving) {
				_save_scene_with_preview(in_file);
			}
			break;
	}
}
