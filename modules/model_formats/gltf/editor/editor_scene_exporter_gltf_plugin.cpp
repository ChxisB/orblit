/**************************************************************************/
/*  editor_scene_exporter_gltf_plugin.cpp                                 */

#include "editor_scene_exporter_gltf_plugin.h"

#include "editor_scene_exporter_gltf_settings.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/import/spatial/scene_import_settings.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/stage/stage.h"
#include "scene/ui/dialogs.h"

String SceneExporterGLTFPlugin::get_plugin_name() const {
	return "ConvertGLTF2";
}

SceneExporterGLTFPlugin::SceneExporterGLTFPlugin() {
	_gltf_document.instantiate();
	// Set up the file dialog.
	_file_dialog = heap_new(EditorFileDialog);
	_file_dialog->connect("file_selected", member_callable(this, &SceneExporterGLTFPlugin::_popup_gltf_settings_dialog));
	_file_dialog->set_title(TTR("Export Library"));
	_file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
	_file_dialog->set_access(EditorFileDialog::ACCESS_FILESYSTEM);
	_file_dialog->clear_filters();
	_file_dialog->add_filter("*.glb");
	_file_dialog->add_filter("*.gltf");
	_file_dialog->set_title(TTR("Export Scene to glTF 2.0 File"));
	EditorNode::get_singleton()->get_gui_base()->add_child(_file_dialog);
	// Set up the export settings menu.
	_config_dialog = heap_new(ConfirmationDialog);
	_config_dialog->set_title(TTRC("Export Settings"));
	EditorNode::get_singleton()->get_gui_base()->add_child(_config_dialog);
	_config_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &SceneExporterGLTFPlugin::_export_scene_as_gltf));

	_export_settings.instantiate();
	_export_settings->generate_property_list(_gltf_document);
	_settings_inspector = heap_new(EditorInspector);
	_settings_inspector->set_custom_minimum_size(Size2(350, 300) * EDSCALE);
	_config_dialog->add_child(_settings_inspector);
	// Add a button to the Scene -> Export menu to pop up the settings dialog.
	PopupMenu *menu = get_export_as_menu();
	int idx = menu->get_item_count();
	menu->add_item(TTRC("glTF 2.0 Scene..."));
	menu->set_item_metadata(idx, member_callable(this, &SceneExporterGLTFPlugin::_popup_gltf_export_dialog));
}

void SceneExporterGLTFPlugin::_popup_gltf_settings_dialog(const String &in_selected_path) {
	export_path = in_selected_path;

	Entity *root = EditorNode::get_singleton()->get_stage()->get_edited_scene_root();
	RETURN_IF_NULL(root);
	// Generate and refresh the export settings.
	_export_settings->generate_property_list(_gltf_document, root);
	_settings_inspector->edit(nullptr);
	_settings_inspector->edit(_export_settings.ptr());
	// Show the config dialog.
	_config_dialog->popup_centered();
}

void SceneExporterGLTFPlugin::_popup_gltf_export_dialog() {
	Entity *root = EditorNode::get_singleton()->get_stage()->get_edited_scene_root();
	if (!root) {
		EditorNode::get_singleton()->show_warning(TTR("This operation can't be done without a scene."));
		return;
	}
	// Set the file dialog's file name to the scene name.
	String filename = String(root->get_scene_file_path().get_file().get_basename());
	if (filename.is_empty()) {
		filename = root->get_name();
	}
	_file_dialog->set_current_file(filename + String(".gltf"));
	// Show the file dialog.
	_file_dialog->popup_file_dialog();
}

void SceneExporterGLTFPlugin::_export_scene_as_gltf() {
	Entity *root = EditorNode::get_singleton()->get_stage()->get_edited_scene_root();
	RETURN_IF_NULL(root);
	Ref<GLTFState> state;
	state.instantiate();
	state->set_copyright(_export_settings->get_copyright());
	int32_t flags = 0;
	flags |= EditorSceneFormatImporter::IMPORT_USE_NAMED_SKIN_BINDS;
	state->set_bake_fps(_export_settings->get_bake_fps());
	Error err = _gltf_document->append_from_scene(root, state, flags);
	if (err != OK) {
		PRINT_ERROR(vformat("glTF2 save scene error %s.", itos(err)));
	}
	err = _gltf_document->write_to_filesystem(state, export_path);
	if (err != OK) {
		PRINT_ERROR(vformat("glTF2 save scene error %s.", itos(err)));
	}
	EditorFileSystem::get_singleton()->scan_changes();
}
