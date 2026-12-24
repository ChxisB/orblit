/**************************************************************************/
/*  editor_node_resources.cpp                                             */

#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/os/os.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_save_support.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/dependency_editor.h"
#include "editor/inspector/editor_resource_picker.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/editor_file_dialog.h"
#include "editor/widgets/editor_toaster.h"

namespace {

// Files that were forced open as text still go through the loader when it knows them, except translations.
Ref<Resource> load_forced_text_file(const String &in_path) {
	if (ResourceLoader::get_resource_type(in_path) != "Translation" && ResourceLoader::exists(in_path, "")) {
		const Ref<Resource> loaded = ResourceLoader::load(in_path, "", ResourceFormatLoader::CACHE_MODE_REUSE);
		if (loaded.is_valid()) {
			return loaded;
		}
	}
	Ref<Resource> cached = ResourceCache::get_ref(in_path);
	if (cached.is_null() || !cached->is_class("TextFile")) {
		cached = ScriptEditor::get_singleton()->open_file(in_path);
	}
	return cached;
}

void warn_if_text_resource_is_large(const String &in_path) {
	if (!GET_EDITOR_SETTING("filesystem/on_save/warn_on_saving_large_text_resources") || !in_path.ends_with(".ores")) {
		return;
	}
	const int64_t size = FileAccess::get_size(in_path);
	if (size < EditorSaveSupport::LARGE_TEXT_FILE_BYTES) {
		return;
	}
	// Large text resources usually hold binary data as Base64, which is slow to save and to load.
	EditorToaster::get_singleton()->popup_str(
			vformat(TTR("The text-based resource at path \"%s\" is large on disk (%s), likely because it has embedded binary data.\nThis slows down resource saving and loading.\nConsider saving its binary subresource(s) to a binary `.oresb` file or saving the resource as a binary `.oresb` file.\nThis warning can be disabled in the Editor Settings (FileSystem > On Save > Warn on Saving Large Text Resources)."), in_path, String::humanize_size(size)),
			EditorToaster::SEVERITY_WARNING);
}

// The warning that stops a resource from being saved on its own, or an empty string when it can be saved.
String find_save_blocker(const String &in_resource_path, const Entity *in_edited_scene) {
	if (in_resource_path.is_resource_file()) {
		return FileAccess::exists(in_resource_path + ".import") ? TTR("This resource can't be saved because it was imported from another file. Make it unique first.") : String();
	}
	const int separator = in_resource_path.find("::");
	if (separator == -1) {
		return String();
	}
	const String owner_path = in_resource_path.substr(0, separator);
	const bool owned_by_other_scene = ResourceLoader::get_resource_type(owner_path) == "Prefab" && (!in_edited_scene || in_edited_scene->get_scene_file_path() != owner_path);
	return owned_by_other_scene ? TTR("This resource can't be saved because it does not belong to the edited scene. Make it unique first.") : String();
}

List<String> list_usable_extensions(const Ref<Resource> &in_resource, const List<String> &in_all) {
	const bool is_script = in_resource->is_class("Script");
	List<String> usable;
	for (const String &extension : in_all) {
		// A script saved as a resource serves no purpose and confused people.
		if (!(is_script && (extension == "ores" || extension == "oresb"))) {
			usable.push_back(extension);
		}
	}
	return usable;
}

// The file name suggestion takes the first extension, and the compact binary format comes last because it hides
// the text one.
void suggest_save_location(EditorFileDialog *in_dialog, const Ref<Resource> &in_resource, const String &in_at_path, const List<String> &in_all, const List<String> &in_usable) {
	List<String> ordered(in_usable);
	if (List<String>::Element *binary = ordered.find("oresb")) {
		ordered.move_to_back(binary);
	}

	const String resource_path = in_resource->get_path();
	const bool is_file = resource_path.is_resource_file();
	String new_file;
	if (!ordered.is_empty()) {
		new_file = "new_" + in_resource->get_class().to_snake_case() + "." + ordered.front()->get().to_lower();
	}

	if (!in_at_path.is_empty()) {
		in_dialog->set_current_dir(in_at_path);
		in_dialog->set_current_file(is_file ? resource_path.get_file() : new_file);
	} else if (!resource_path.get_base_dir().is_empty()) {
		const String extension = resource_path.get_extension().to_lower();
		if (!is_file) {
			in_dialog->set_current_file(new_file);
		} else if (!in_all.is_empty() && in_all.find(extension) == nullptr) {
			in_dialog->set_current_path(resource_path.replacen("." + extension, "." + in_all.front()->get()));
		}
	} else if (!ordered.is_empty()) {
		in_dialog->set_current_file(new_file);
		in_dialog->set_current_path(new_file);
	}
}

String describe_save_error(Error in_error, const String &in_file) {
	switch (in_error) {
		case ERR_FILE_CANT_WRITE:
			return TTR("Can't open file for writing:") + " " + in_file.get_extension();
		case ERR_FILE_UNRECOGNIZED:
			return TTR("Requested file format unknown:") + " " + in_file.get_extension();
		default:
			return TTR("Error while saving.");
	}
}

String describe_load_error(Error in_error, const String &in_file) {
	const String name = in_file.get_file();
	switch (in_error) {
		case ERR_CANT_OPEN:
			return vformat(TTR("Can't open file '%s'. The file could have been moved or deleted."), name);
		case ERR_PARSE_ERROR:
			return vformat(TTR("Error while parsing file '%s'."), name);
		case ERR_FILE_CORRUPT:
			return vformat(TTR("Scene file '%s' appears to be invalid/corrupt."), name);
		case ERR_FILE_NOT_FOUND:
			return vformat(TTR("Missing file '%s' or one of its dependencies."), name);
		case ERR_FILE_UNRECOGNIZED:
			return vformat(TTR("File '%s' is saved in a format that is newer than the formats supported by this version of Orblit, so it can't be opened."), name);
		default:
			return vformat(TTR("Error while loading file '%s'."), name);
	}
}

} //namespace

// The loader calls this for each dependency that fails to load. The dialog lists them per file.
void EditorNode::_dependency_error_report(const String &in_path, const String &in_dep, const String &in_type_arg) {
	ASSERT_IN_DEV_BUILD(Thread::get_caller_id() == Thread::get_main_id());
	singleton->dependency_errors[in_path].insert(in_dep + "::" + in_type_arg);
}

void EditorNode::_dialog_display_save_error(String in_file, Error in_error_arg) {
	if (in_error_arg != OK) {
		show_warning(describe_save_error(in_error_arg, in_file));
	}
}

void EditorNode::_dialog_display_load_error(String in_file, Error in_error_arg) {
	if (in_error_arg != OK) {
		show_warning(describe_load_error(in_error_arg, in_file));
	}
}

Error EditorNode::load_resource(const String &in_resource, bool in_ignore_broken_deps) {
	dependency_errors.clear();

	const String extension = in_resource.get_extension();
	Ref<Resource> resource;
	if (force_textfile_extensions.has(extension)) {
		resource = load_forced_text_file(in_resource);
	} else if (ResourceLoader::exists(in_resource, "")) {
		resource = ResourceLoader::load(in_resource, "", ResourceFormatLoader::CACHE_MODE_REUSE);
	} else if (textfile_extensions.has(extension)) {
		resource = ScriptEditor::get_singleton()->open_file(in_resource);
	} else if (other_file_extensions.has(extension)) {
		OS::get_singleton()->shell_open(ProjectSettings::get_singleton()->globalize_path(in_resource));
		return OK;
	}
	RETURN_VALUE_IF(resource.is_null(), ERR_CANT_OPEN);

	if (!in_ignore_broken_deps && !dependency_errors.is_empty()) {
		dependency_error->show(in_resource, dependency_errors);
		dependency_errors.clear();
		return ERR_FILE_MISSING_DEPENDENCIES;
	}

	InspectorDock::get_singleton()->edit_resource(resource);
	return OK;
}

void EditorNode::save_resource_in_path(const Ref<Resource> &in_resource, const String &in_path) {
	editor_data.apply_changes_in_editors();
	if (saving_resources_in_path.has(in_resource)) {
		return;
	}
	saving_resources_in_path.insert(in_resource);

	const String path = ProjectSettings::get_singleton()->localize_path(in_path);
	const Error err = ResourceSaver::save(in_resource, path, EditorSaveSupport::get_resource_save_flags());
	if (err != OK) {
		if (ResourceLoader::is_imported(in_resource->get_path())) {
			show_warning(vformat(TTR("Cannot save resource at path \"%s\", as it is imported.\nImported resources can't be saved. Instead, modify the source file or change options in the Import dock."), path));
		} else {
			show_warning(vformat(TTR("Error saving resource at path \"%s\": %s."), path, TTR(error_names[err])));
		}
		saving_resources_in_path.erase(in_resource);
		return;
	}

	const Ref<Resource> previous = ResourceCache::get_ref(in_path);
	const bool replaces_other = previous.is_valid() && previous != in_resource;
	if (previous.is_null() || replaces_other) {
		in_resource->set_path(path, true);
	}
	if (replaces_other) {
		replace_resources_in_scenes({ previous }, { in_resource });
	}
	saving_resources_in_path.erase(in_resource);

	_resource_saved(in_resource, path);
	clear_node_reference(in_resource); // Once it is on disk, the scene no longer owns it.
	emit_signal(CACHED_NAME("resource_saved"), in_resource);
	editor_data.notify_resource_saved(in_resource);
	warn_if_text_resource_is_large(in_path);
}

void EditorNode::save_resource(const Ref<Resource> &in_resource) {
	// A resource inside a scene is saved with the scene.
	if (in_resource->is_built_in()) {
		const String owner_path = in_resource->get_path().get_slice("::", 0);
		if (!owner_path.is_empty()) {
			if (ResourceLoader::exists(owner_path) && ResourceLoader::get_resource_type(owner_path) == "Prefab") {
				save_scene_if_open(owner_path);
				return;
			}
			// The owner is not a prefab, so it is saved as a resource of its own.
			const Ref<Resource> owner = ResourceCache::get_ref(owner_path);
			RETURN_IF_MSG(owner.is_null(), "Parent resource not loaded, can't save.");
			save_resource(owner);
			return;
		}
	}

	// An imported resource has to go to a different path.
	const String path = in_resource->get_path();
	if (path.is_resource_file() && !FileAccess::exists(path + ".import")) {
		save_resource_in_path(in_resource, path);
	} else {
		save_resource_as(in_resource);
	}
}

void EditorNode::save_resource_as(const Ref<Resource> &in_resource, const String &in_at_path) {
	const String blocker = find_save_blocker(in_resource->get_path(), get_edited_scene());
	if (!blocker.is_empty()) {
		show_warning(blocker);
		return;
	}

	file->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
	saving_resource = in_resource;
	current_menu_option = RESOURCE_SAVE_AS;

	List<String> extensions;
	ResourceSaver::get_recognized_extensions(in_resource, &extensions);
	const List<String> usable = list_usable_extensions(in_resource, extensions);
	file->clear_filters();
	for (const String &extension : usable) {
		file->add_filter("*." + extension, extension.to_upper());
	}

	suggest_save_location(file, in_resource, in_at_path, extensions, usable);
	file->set_title(TTR("Save Resource As..."));
	file->popup_file_dialog();
}
