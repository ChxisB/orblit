/**************************************************************************/
/*  filesystem_dock_open.cpp                                              */

#include "core/io/config_file.h"
#include "core/io/file_access.h"
#include "core/io/resource_importer.h"
#include "core/io/resource_loader.h"
#include "editor/docks/filesystem_dock.h"
#include "editor/editor_node.h"
#include "editor/import/spatial/scene_import_settings.h"

namespace {

// A file that opts out of importing cannot be opened for editing.
[[nodiscard]] bool import_is_disabled(const String &in_path) {
	const String import_path = in_path + ".import";
	if (!FileAccess::exists(import_path)) {
		return false;
	}
	Ref<ConfigFile> config;
	config.instantiate();
	if (config->load(import_path) != OK || !config->has_section_key("remap", "importer")) {
		return false;
	}
	const String importer = config->get_value("remap", "importer");
	return importer == "keep" || importer == "skip";
}

[[nodiscard]] bool has_scene_importer_extension(const String &in_path) {
	List<String> importer_extensions;
	ResourceImporterScene::get_scene_importer_extensions(&importer_extensions);
	const String extension = in_path.get_extension();
	for (const String &candidate : importer_extensions) {
		if (extension.nocasecmp_to(candidate) == 0) {
			return true;
		}
	}
	return false;
}

// The importer of the file, when it has options of its own to show.
[[nodiscard]] Ref<ResourceImporter> find_advanced_importer(const String &in_path) {
	int order = 0;
	bool can_threads = false;
	String name;
	if (ResourceFormatImporter::get_singleton()->get_import_order_threads_and_importer(in_path, order, can_threads, name) != OK) {
		return Ref<ResourceImporter>();
	}
	const Ref<ResourceImporter> importer = ResourceFormatImporter::get_singleton()->get_importer_by_name(name);
	return importer.is_valid() && importer->has_advanced_options() ? importer : Ref<ResourceImporter>();
}

} // namespace

void FileSystemDock::_open_file(const String &in_path) {
	const String resource_type = ResourceLoader::get_resource_type(in_path);
	if (resource_type == "Prefab" || resource_type == "AnimationLibrary") {
		if (has_scene_importer_extension(in_path)) {
			SceneImportSettingsDialog::get_singleton()->open_settings(in_path, resource_type);
		} else {
			EditorNode::get_singleton()->load_scene_or_resource(in_path);
		}
		return;
	}
	if (ResourceLoader::is_imported(in_path)) {
		const Ref<ResourceImporter> importer = find_advanced_importer(in_path);
		if (importer.is_valid()) {
			importer->show_advanced_options(in_path);
			return;
		}
	}
	EditorNode::get_singleton()->load_resource(in_path);
}

void FileSystemDock::_select_file(const String &in_path, bool in_select_in_favorites, bool in_navigate) {
	const bool opens_a_file = !in_path.ends_with("/") && in_path != "Favorites";
	if (opens_a_file) {
		if (import_is_disabled(in_path)) {
			EditorNode::get_singleton()->show_warning(TTRC("Importing has been disabled for this file, so it can't be opened for editing."));
			return;
		}
		_open_file(in_path);
	}
	if (in_navigate) {
		_navigate_to_path(in_path, in_select_in_favorites);
	}
}

void FileSystemDock::_tree_activate_file() {
	TreeItem *selected = tree->get_selected();
	if (!selected) {
		return;
	}
	const String path = selected->get_metadata(0);
	TreeItem *parent = selected->get_parent();
	const bool is_favorite = parent != nullptr && parent->get_metadata(0) == "Favorites";
	const bool is_folder = path.ends_with("/");

	if ((!is_favorite && is_folder) || path == "Favorites") {
		selected->set_collapsed(!selected->is_collapsed());
		return;
	}
	_select_file(path, is_favorite && !is_folder, is_favorite && is_folder);
}
