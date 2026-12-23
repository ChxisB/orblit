/**************************************************************************/
/*  export_template_manager_install.cpp                                   */

#include "core/io/dir_access.h"
#include "editor/editor_node.h"
#include "editor/export/export_template_manager.h"
#include "editor/export/export_template_rules.h"
#include "editor/export/export_template_zip.h"
#include "editor/file_system/editor_paths.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/progress_dialog.h"
#include "scene/ui/item_list.h"

bool ExportTemplateManager::_scan_template_zip(TemplateZipReader &in_zip, String &out_version, String &out_contents_dir, int &out_file_count) {
	for (bool has_entry = in_zip.first(); has_entry; has_entry = in_zip.next()) {
		TemplateZipReader::Entry entry;
		if (!in_zip.get_entry(entry)) {
			break;
		}
		if (ExportTemplateRules::is_macos_junk(entry.path)) {
			continue;
		}

		if (ExportTemplateRules::is_version_file(entry.path)) {
			Vector<uint8_t> content;
			const int ret = in_zip.read(content);
			BREAK_IF_MSG(ret < 0, vformat("An error occurred while attempting to read from file: %s. This file will not be used.", entry.path));

			const String version = String::utf8((const char *)content.ptr(), content.size()).strip_edges();
			if (!ExportTemplateRules::is_valid_version(version)) {
				EditorNode::get_singleton()->show_warning(vformat(TTR("Invalid version.txt format inside the export templates file: %s."), version));
				return false;
			}
			out_version = version;
			out_contents_dir = ExportTemplateRules::get_contents_dir(entry.path);
		}

		if (!entry.path.get_file().is_empty()) {
			out_file_count++;
		}
	}

	if (out_version.is_empty()) {
		EditorNode::get_singleton()->show_warning(TTR("No version.txt found inside the export templates file."));
		return false;
	}
	return true;
}

void ExportTemplateManager::_extract_template_zip(TemplateZipReader &in_zip, const String &in_template_path, const String &in_contents_dir, int in_file_count) {
	EditorProgress progress("export_tpz", TTR("Extracting Export Templates"), in_file_count);

	int step = 0;
	for (bool has_entry = in_zip.first(); has_entry; has_entry = in_zip.next()) {
		TemplateZipReader::Entry entry;
		if (!in_zip.get_entry(entry)) {
			break;
		}

		// Folders are made when a file of them is written.
		if (entry.path.ends_with("/")) {
			continue;
		}
		CONTINUE_IF_MSG(orblit_unzip_name_escapes(entry.path), vformat("Skipping \"%s\": the name leads outside the target folder.", entry.path));
		const String file_path = entry.path.simplify_path();
		if (file_path.get_file().is_empty() || ExportTemplateRules::is_macos_junk(file_path.get_file())) {
			continue;
		}

		Vector<uint8_t> content;
		const int ret = in_zip.read(content);
		BREAK_IF_MSG(ret < 0, vformat("An error occurred while attempting to read from file: %s. This file will not be used.", file_path.get_file()));

		// The templates may sit in a folder inside the archive. Their own folders are kept below it.
		String subdir;
		const String relative_path = ExportTemplateRules::get_install_path(file_path, in_contents_dir, subdir);
		if (!subdir.is_empty()) {
			Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
			CONTINUE_IF(da.is_null());

			const String output_dir = in_template_path.path_join(subdir);
			if (!DirAccess::exists(output_dir)) {
				const Error mkdir_err = da->make_dir_recursive(output_dir);
				CONTINUE_IF(mkdir_err != OK);
			}
		}
		progress.step(TTR("Importing:") + " " + relative_path, step);

		const String to_write = in_template_path.path_join(relative_path);
		const bool written = write_extracted_file(to_write, content, entry.attributes);
		step++;
		CONTINUE_IF_MSG(!written, "Can't open file from path '" + to_write + "'.");
	}
}

void ExportTemplateManager::_tpz_file_selected(const String &in_file) {
	TemplateZipReader zip(in_file);
	if (!zip.is_open()) {
		EditorNode::get_singleton()->show_warning(TTR("Can't open the export templates file."));
		return;
	}

	String version;
	String contents_dir;
	int file_count = 0;
	if (!_scan_template_zip(zip, version, contents_dir, file_count)) {
		return;
	}

	const String template_path = EditorPaths::get_singleton()->get_export_templates_dir().path_join(version);
	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	if (da->make_dir_recursive(template_path) != OK) {
		EditorNode::get_singleton()->show_warning(TTR("Error creating path for extracting templates:") + "\n" + template_path);
		return;
	}

	_extract_template_zip(zip, template_path, contents_dir, file_count);

	// The next file dialog opens where this one was.
	EditorSettings::get_singleton()->set("_export_template_download_directory", in_file.get_base_dir());
	if (_get_selected_version() == version) {
		_update_template_tree();
	}
}
