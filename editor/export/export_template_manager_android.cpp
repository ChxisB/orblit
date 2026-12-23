/**************************************************************************/
/*  export_template_manager_android.cpp                                   */

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/version.h"
#include "editor/export/editor_export.h"
#include "editor/export/export_template_manager.h"
#include "editor/export/export_template_rules.h"
#include "editor/export/export_template_zip.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/file_system/editor_paths.h"
#include "editor/widgets/progress_dialog.h"

String ExportTemplateManager::get_android_build_directory(const Ref<EditorExportPreset> &in_preset) {
	const String gradle_directory = in_preset.is_valid() ? String(in_preset->get("gradle_build/gradle_build_directory")) : String();
	return ExportTemplateRules::get_android_build_directory(gradle_directory);
}

String ExportTemplateManager::get_android_source_zip(const Ref<EditorExportPreset> &in_preset) {
	if (in_preset.is_valid()) {
		const String custom_zip = in_preset->get("gradle_build/android_source_template");
		if (!custom_zip.is_empty()) {
			return custom_zip;
		}
	}

	const String templates_dir = EditorPaths::get_singleton()->get_export_templates_dir().path_join(ORBLIT_VERSION_FULL_CONFIG);
	return templates_dir.path_join("android_source.zip");
}

String ExportTemplateManager::get_android_template_identifier(const Ref<EditorExportPreset> &in_preset) {
	// The default template is identified by the version of the editor.
	if (in_preset.is_valid()) {
		const String custom_zip = in_preset->get("gradle_build/android_source_template");
		if (!custom_zip.is_empty()) {
			return ExportTemplateRules::get_android_template_identifier(custom_zip, FileAccess::get_md5(custom_zip));
		}
	}
	return ORBLIT_VERSION_FULL_CONFIG;
}

bool ExportTemplateManager::is_android_template_installed(const Ref<EditorExportPreset> &in_preset) {
	return DirAccess::exists(get_android_build_directory(in_preset));
}

bool ExportTemplateManager::is_android_build_version_valid(const Ref<EditorExportPreset> &in_preset) {
	Ref<FileAccess> version_file = FileAccess::open(ExportTemplateRules::get_android_version_file(get_android_build_directory(in_preset)), FileAccess::READ);
	if (version_file.is_null()) {
		return false;
	}
	return version_file->get_line().strip_edges() == get_android_template_identifier(in_preset);
}

bool ExportTemplateManager::can_install_android_template(const Ref<EditorExportPreset> &in_preset) {
	return FileAccess::exists(get_android_source_zip(in_preset));
}

Error ExportTemplateManager::delete_android_build_directory(const Ref<EditorExportPreset> &in_preset) {
	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	RETURN_VALUE_IF(da.is_null(), ERR_CANT_CREATE);

	const String build_dir = get_android_build_directory(in_preset);
	print_verbose("Deleting android build directory " + build_dir);

	ProgressDialog::get_singleton()->add_task("deleting_android_build_dir", TTR("Deleting Android Build Directory"), 1);

	// The parent folder is emptied, so the version file goes with the build folder.
	Error err = da->change_dir(build_dir.get_base_dir());
	RETURN_VALUE_IF(err != OK, err);

	err = da->erase_contents_recursive();
	RETURN_VALUE_IF(err != OK, err);

	ProgressDialog::get_singleton()->end_task("deleting_android_build_dir");
	EditorFileSystem::get_singleton()->scan_changes();
	return OK;
}

Error ExportTemplateManager::install_android_template(const Ref<EditorExportPreset> &in_preset) {
	const String source_zip = get_android_source_zip(in_preset);
	RETURN_VALUE_IF(!FileAccess::exists(source_zip), ERR_CANT_OPEN);
	return install_android_template_from_file(source_zip, in_preset);
}

Error ExportTemplateManager::install_android_template_from_file(const String &in_file, const Ref<EditorExportPreset> &in_preset) {
	// A custom Android build needs the Java sources and the build system of the template
	// in the project's res://android folder.
	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	RETURN_VALUE_IF(da.is_null(), ERR_CANT_CREATE);

	const String build_dir = get_android_build_directory(in_preset);
	const String parent_dir = build_dir.get_base_dir();
	print_verbose("Installing android build directory " + build_dir);

	// The parent folder may not exist yet. The version file in it makes a build with another template fail early.
	da->make_dir_recursive(parent_dir);
	{
		Ref<FileAccess> version_file = FileAccess::open(ExportTemplateRules::get_android_version_file(build_dir), FileAccess::WRITE);
		RETURN_VALUE_IF(version_file.is_null(), ERR_CANT_CREATE);
		version_file->store_line(get_android_template_identifier(in_preset));
	}

	const Error err = da->make_dir_recursive(build_dir);
	RETURN_VALUE_IF(err != OK, err);
	{
		// An empty ignore file keeps the editor from scanning the build folder.
		Ref<FileAccess> ignore_file = FileAccess::open(build_dir.path_join(".oignore"), FileAccess::WRITE);
		RETURN_VALUE_IF(ignore_file.is_null(), ERR_CANT_CREATE);
		ignore_file->store_line("");
	}

	TemplateZipReader zip(in_file);
	RETURN_VALUE_IF_MSG(!zip.is_open(), ERR_CANT_OPEN, "Android sources not in ZIP format.");

	ProgressDialog::get_singleton()->add_task("uncompress_src", TTR("Uncompressing Android Build Sources"), zip.count_entries());

	HashSet<String> made_dirs;
	int index = 0;
	for (bool has_entry = zip.first(); has_entry; has_entry = zip.next()) {
		TemplateZipReader::Entry entry;
		if (!zip.get_entry(entry)) {
			break;
		}
		CONTINUE_IF_MSG(orblit_unzip_name_escapes(entry.path), vformat("Skipping \"%s\": the name leads outside the target folder.", entry.path));

		if (!entry.path.ends_with("/")) {
			Vector<uint8_t> content;
			zip.read(content);

			const String entry_dir = entry.path.get_base_dir();
			if (!made_dirs.has(entry_dir)) {
				da->make_dir_recursive(build_dir.path_join(entry_dir));
				made_dirs.insert(entry_dir);
			}

			const String to_write = build_dir.path_join(entry.path);
			if (!write_extracted_file(to_write, content, entry.attributes)) {
				PRINT_ERROR("Can't uncompress file: " + to_write);
			}
		}
		ProgressDialog::get_singleton()->task_step("uncompress_src", entry.path, index++);
	}

	ProgressDialog::get_singleton()->end_task("uncompress_src");
	EditorFileSystem::get_singleton()->scan_changes();
	return OK;
}
