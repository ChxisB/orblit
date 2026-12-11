/**************************************************************************/
/*  export_file_selection.cpp                                             */

#include "export_file_selection.h"

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/io/resource_uid.h"
#include "core/native_extension/native_extension.h"
#include "editor/export/export_rules.h"
#include "editor/file_system/editor_file_system.h"

namespace {

// The current folder of the accessor, with forward slashes and one at the end.
String current_folder(const Ref<DirAccess> &in_da) {
	const String dir = in_da->get_current_dir().replace_char('\\', '/');
	return dir.ends_with("/") ? dir : dir + "/";
}

// Walks the accessor's folder and everything below it.
void filter_folder(const Ref<DirAccess> &in_da, const Vector<String> &in_filters, bool in_exclude, HashSet<String> &r_paths) {
	in_da->list_dir_begin();
	const String dir = current_folder(in_da);

	Vector<String> subdirs;
	for (String f = in_da->get_next(); !f.is_empty(); f = in_da->get_next()) {
		if (in_da->current_is_dir()) {
			subdirs.push_back(f);
		} else if (ExportRules::matches_any(dir + f, in_filters)) {
			if (in_exclude) {
				r_paths.erase(dir + f);
			} else {
				r_paths.insert(dir + f);
			}
		}
	}
	in_da->list_dir_end();

	// Recursing only after the listing ends, as the accessor holds one listing at a time.
	for (const String &subdir : subdirs) {
		if (subdir.begins_with(".") || EditorFileSystem::_should_skip_directory(dir + subdir)) {
			continue;
		}
		in_da->change_dir(subdir);
		filter_folder(in_da, in_filters, in_exclude, r_paths);
		in_da->change_dir("..");
	}
}

HashSet<String> read_extension_list() {
	HashSet<String> lines;
	Ref<FileAccess> file = FileAccess::open(NativeExtension::get_extension_list_config_file(), FileAccess::READ);
	if (file.is_valid()) {
		while (!file->eof_reached()) {
			lines.insert(file->get_line().strip_edges());
		}
	}
	return lines;
}

HashMap<String, Dictionary> global_classes_by_path(const Ref<ConfigFile> &in_list) {
	HashMap<String, Dictionary> classes;
	if (in_list->load(ProjectSettings::get_singleton()->get_global_class_list_path()) == OK) {
		const Array list = in_list->get_value("", "list", Array());
		classes.reserve(list.size());
		for (const Variant &item : list) {
			const Dictionary &class_dict = item;
			CONTINUE_IF(!class_dict.has("path"));
			classes[class_dict["path"]] = class_dict;
		}
	}
	return classes;
}

} // namespace

void ExportFileSelection::add_all(EditorFileSystemDirectory *in_dir, HashSet<String> &r_paths) {
	for (int i = 0; i < in_dir->get_subdir_count(); i++) {
		add_all(in_dir->get_subdir(i), r_paths);
	}
	for (int i = 0; i < in_dir->get_file_count(); i++) {
		if (in_dir->get_file_type(i) != "TextFile") {
			r_paths.insert(in_dir->get_file_path(i));
		}
	}
}

void ExportFileSelection::add_customized(const Ref<EditorExportPreset> &in_preset, EditorFileSystemDirectory *in_dir, EditorExportPreset::FileExportMode in_mode, HashSet<String> &r_paths) {
	// A folder's choice is the default of everything in it.
	for (int i = 0; i < in_dir->get_subdir_count(); i++) {
		EditorFileSystemDirectory *subdir = in_dir->get_subdir(i);
		add_customized(in_preset, subdir, in_preset->get_file_export_mode(subdir->get_path(), in_mode), r_paths);
	}
	for (int i = 0; i < in_dir->get_file_count(); i++) {
		if (in_dir->get_file_type(i) == "TextFile") {
			continue;
		}
		const String path = in_dir->get_file_path(i);
		if (in_preset->get_file_export_mode(path, in_mode) != EditorExportPreset::MODE_FILE_REMOVE) {
			r_paths.insert(path);
		}
	}
}

void ExportFileSelection::add_with_dependencies(const String &in_path, HashSet<String> &r_paths) {
	if (r_paths.has(in_path)) {
		return;
	}
	r_paths.insert(in_path);

	int file_index = 0;
	EditorFileSystemDirectory *dir = EditorFileSystem::get_singleton()->find_file(in_path, &file_index);
	if (!dir) {
		return;
	}
	for (const String &dependency : dir->get_file_deps(file_index)) {
		add_with_dependencies(dependency, r_paths);
	}
}

void ExportFileSelection::apply_filter(HashSet<String> &r_paths, const String &in_filter, bool in_exclude) {
	if (in_filter.is_empty()) {
		return;
	}
	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	RETURN_IF(da.is_null());
	filter_folder(da, ExportRules::split_list(in_filter), in_exclude, r_paths);
}

ExportFileSelection::FilteredCaches ExportFileSelection::filtered_caches(const HashSet<String> &in_paths) {
	const HashSet<String> extension_lines = read_extension_list();
	Ref<ConfigFile> class_list;
	class_list.instantiate();
	const HashMap<String, Dictionary> class_by_path = global_classes_by_path(class_list);

	FilteredCaches result;
	Array classes;
	Vector<Pair<ResourceUID::ID, String>> uids;
	classes.reserve(class_by_path.size());
	uids.reserve(in_paths.size());
	for (const String &path : in_paths) {
		if (extension_lines.has(path)) {
			result.extension_list.append_array(path.to_utf8_buffer());
			result.extension_list.append('\n');
		}
		if (class_by_path.has(path)) {
			classes.push_back(class_by_path[path]);
		}
		const ResourceUID::ID uid = EditorFileSystem::get_singleton()->get_file_uid(path);
		if (uid != ResourceUID::INVALID_ID) {
			uids.push_back(Pair<ResourceUID::ID, String>(uid, path));
		}
	}

	// The loaded file is reused, so anything besides the list is carried over.
	class_list->set_value("", "list", classes);
	result.global_class_list = class_list->encode_to_text().to_utf8_buffer();
	result.uids = ResourceUID::encode_binary_cache(uids);
	return result;
}
