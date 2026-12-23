/**************************************************************************/
/*  editor_node_project_checks.cpp                                        */

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/os/os.h"
#include "editor/editor_data.h"
#include "editor/editor_node.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/resources/prefab.h"
#include "scene/stage/stage.h"
#include "scene/ui/dialogs.h"

namespace {
bool is_nested_type(Variant::Type in_type) {
	return in_type == Variant::ARRAY || in_type == Variant::DICTIONARY || in_type == Variant::OBJECT;
}

bool array_has_loop(const Variant &in_array, HashSet<Resource *> &io_visited) {
	const Array items = in_array;
	for (int i = 0; i < items.size(); i++) {
		const Variant item = items[i];
		if (is_nested_type(item.get_type()) && EditorNode::find_recursive_resources(item, io_visited)) {
			return true;
		}
	}
	return false;
}

bool dictionary_has_loop(const Variant &in_dictionary, HashSet<Resource *> &io_visited) {
	const Dictionary entries = in_dictionary;
	for (const KeyValue<Variant, Variant> &entry : entries) {
		for (const Variant *part : { &entry.key, &entry.value }) {
			if (is_nested_type(part->get_type()) && EditorNode::find_recursive_resources(*part, io_visited)) {
				return true;
			}
		}
	}
	return false;
}

bool resource_has_loop(const Variant &in_object, HashSet<Resource *> &io_visited) {
	const Ref<Resource> resource = in_object;
	if (resource.is_null()) {
		return false;
	}
	if (io_visited.has(resource.ptr())) {
		return true;
	}
	io_visited.insert(resource.ptr());

	List<PropertyInfo> properties;
	resource->get_property_list(&properties);
	for (const PropertyInfo &info : properties) {
		const bool stored_container = (info.usage & PROPERTY_USAGE_STORAGE) && is_nested_type(info.type);
		if (stored_container && EditorNode::find_recursive_resources(resource->get(info.name), io_visited)) {
			return true;
		}
	}
	// Only the path from the root counts, so a resource that is shared without a loop is allowed twice.
	io_visited.erase(resource.ptr());
	return false;
}
} // namespace

bool EditorNode::find_recursive_resources(const Variant &in_variant, HashSet<Resource *> &out_resources_found) {
	switch (in_variant.get_type()) {
		case Variant::ARRAY:
			return array_has_loop(in_variant, out_resources_found);
		case Variant::DICTIONARY:
			return dictionary_has_loop(in_variant, out_resources_found);
		case Variant::OBJECT:
			return resource_has_loop(in_variant, out_resources_found);
		default:
			return false;
	}
}

bool EditorNode::is_resource_read_only(Ref<Resource> in_resource, bool in_foreign_resources_are_writable) {
	RETURN_VALUE_IF(in_resource.is_null(), false);

	const String path = in_resource->get_path();
	if (path.is_resource_file()) {
		// A resource file with an import file was imported, so it cannot be edited.
		return FileAccess::exists(path + ".import");
	}

	// A path with "::" names a resource that is embedded in the file in front of it.
	const int separator = path.find("::");
	if (separator == -1) {
		return false;
	}
	const String container = path.substr(0, separator);
	if (ResourceLoader::get_resource_type(container) != "Prefab") {
		return FileAccess::exists(container + ".import");
	}

	// Resources of the scene that is being edited can be changed. Those of other scenes are read only,
	// unless foreign resources were made writable and the scene was not imported.
	Entity *edited_root = get_stage()->get_edited_scene_root();
	if (edited_root && edited_root->get_scene_file_path() == container) {
		return false;
	}
	return !in_foreign_resources_are_writable || FileAccess::exists(container + ".import");
}

bool EditorNode::ensure_main_scene(bool in_from_native) {
	pick_main_scene->set_meta("from_native", in_from_native); // Tells whether the play button or a native run asked.
	const String main_scene = GET_PROJECT_SETTING("application/run/main_scene");

	String problem;
	if (main_scene.is_empty()) {
		problem = TTR("No main scene has ever been defined. Select one?\nYou can change it later in \"Project Settings\" under the 'application' category.");
	} else if (!FileAccess::exists(main_scene)) {
		problem = vformat(TTR("Selected scene '%s' does not exist. Select a valid one?\nYou can change it later in \"Project Settings\" under the 'application' category."), main_scene);
	} else if (ResourceLoader::get_resource_type(main_scene) != "Prefab") {
		problem = vformat(TTR("Selected scene '%s' is not a scene file. Select a valid one?\nYou can change it later in \"Project Settings\" under the 'application' category."), main_scene);
	} else {
		return true;
	}

	current_menu_option = -1;
	pick_main_scene->set_text(problem);
	pick_main_scene->popup_centered();

	// Only a missing main scene offers the open scene as the choice.
	if (main_scene.is_empty()) {
		const bool has_open_scene = editor_data.get_edited_scene_root() != nullptr;
		select_current_scene_button->set_disabled(!has_open_scene);
		if (has_open_scene) {
			select_current_scene_button->grab_focus();
		}
	}
	return false;
}

bool EditorNode::validate_custom_directory() {
	const bool use_custom_dir = GET_PROJECT_SETTING("application/config/use_custom_user_dir");
	if (!use_custom_dir) {
		return true;
	}

	const String data_dir = OS::get_singleton()->get_user_data_dir();
	Ref<DirAccess> user_dir = DirAccess::create(DirAccess::ACCESS_USERDATA);
	if (user_dir->change_dir(data_dir) == OK) {
		return true;
	}
	user_dir->make_dir_recursive(data_dir);
	if (user_dir->change_dir(data_dir) == OK) {
		return true;
	}

	open_project_settings->set_text(vformat(TTR("User data dir '%s' is not valid. Change to a valid one?"), data_dir));
	open_project_settings->popup_centered();
	return false;
}

void EditorNode::_pick_main_scene_custom_action(const String &in_custom_action_name) {
	if (in_custom_action_name != "select_current") {
		return;
	}
	Entity *open_scene_root = editor_data.get_edited_scene_root();
	if (!open_scene_root) {
		show_warning(TTR("There is no defined scene to run."));
		return;
	}

	pick_main_scene->hide();
	const String scene_path = open_scene_root->get_scene_file_path();
	if (FileAccess::exists(scene_path)) {
		current_menu_option = SETTINGS_PICK_MAIN_SCENE;
		_dialog_action(scene_path);
		return;
	}
	// A scene that was never saved has no file to run, so it is saved first.
	current_menu_option = SAVE_AND_RUN_MAIN_SCENE;
	_menu_option_confirm(SCENE_SAVE_AS_SCENE, true);
	file->set_title(TTR("Save scene before running..."));
}
