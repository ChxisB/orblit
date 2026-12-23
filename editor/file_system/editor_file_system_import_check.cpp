/**************************************************************************/
/*  editor_file_system_import_check.cpp                                   */

#include "core/io/file_access.h"
#include "core/io/resource_importer.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/file_system/editor_file_system_import_info.h"
#include "editor/file_system/editor_file_system_rules.h"
#include "editor/file_system/editor_file_system_support.h"

using namespace EditorFileSystemImportInfo;

namespace {

// The importer is gone or newer, or its settings no longer match the project settings.
bool importer_state_stale(const String &path, const ImportSummary &summary) {
	if (!summary.has_uid) {
		return true; // Old format.
	}
	if (EditorFileSystemRules::any_missing(summary.output_paths)) {
		return true;
	}
	const Ref<ResourceImporter> importer = ResourceFormatImporter::get_singleton()->get_importer_by_name(summary.importer);
	if (importer.is_null()) {
		return true; // The importer may have changed.
	}
	if (importer->get_format_version() > summary.version) {
		return true;
	}
	return !importer->are_import_settings_valid(path, summary.metadata);
}

// The hashes live in their own file so that the import settings stay stable in version control.
bool hashes_stale(const String &path, const ImportSummary &summary) {
	const String base_path = ResourceFormatImporter::get_singleton()->get_import_base_path(path);
	const HashSummary hashes = read_hash_file(base_path, summary.lines_read);
	if (hashes.status == ReadStatus::MISSING) {
		return true;
	}
	if (hashes.status != ReadStatus::READ) {
		return false;
	}
	const bool was_moved = !summary.source_file.is_empty() && summary.source_file != path;
	if (was_moved || hashes.source_md5.is_empty()) {
		return true;
	}
	if (FileAccess::get_md5(path) != hashes.source_md5) {
		return true;
	}
	if (summary.dest_files.is_empty() || hashes.dest_md5.is_empty()) {
		return false;
	}
	return FileAccess::get_multiple_md5(summary.dest_files) != hashes.dest_md5;
}

} // namespace

bool EditorFileSystem::_test_for_reimport(const String &path, const String &expected_import_md5) {
	if (expected_import_md5.is_empty()) {
		return true; // The caller already marked the file as stale.
	}
	if (FileAccess::get_md5(path + ".import") != expected_import_md5) {
		return true;
	}

	const ImportSummary summary = read_import_file(path);
	if (summary.status == ReadStatus::MISSING) {
		return true;
	}
	// A broken or failed import waits for the user, otherwise it would loop on every scan.
	if (summary.status != ReadStatus::READ || EditorFileSystemSupport::is_passive_importer(summary.importer)) {
		return false;
	}
	return importer_state_stale(path, summary) || hashes_stale(path, summary);
}

Vector<String> EditorFileSystem::_get_import_dest_paths(const String &path) {
	const ImportSummary summary = read_import_file(path);
	if (summary.status != ReadStatus::READ || EditorFileSystemSupport::is_passive_importer(summary.importer)) {
		return Vector<String>();
	}
	return summary.output_paths;
}

bool EditorFileSystem::_needs_reimport_test(const FileTimes &cached, const FileTimes &current, const Vector<String> &dest_paths) const {
	// The cache is trusted: when the times still match, nothing changed since the last import
	// and the files in the import folder should all be there. A test then reads the hashes.
	if (EditorFileSystemRules::times_differ(cached, current)) {
		return true;
	}
	return reimport_on_missing_imported_files && EditorFileSystemRules::any_missing(dest_paths);
}

bool EditorFileSystem::_can_import_file(const String &file_name) const {
	return EditorFileSystemRules::has_import_extension(file_name, import_extensions);
}

bool EditorFileSystem::_scan_import_support(const Vector<String> &reimports) {
	HashMap<String, int> query_for_extension;
	for (int i = 0; i < import_support_queries.size(); i++) {
		if (!import_support_queries[i]->is_active()) {
			continue;
		}
		for (const String &extension : import_support_queries[i]->get_file_extensions()) {
			query_for_extension.insert(extension, i);
		}
	}
	if (query_for_extension.is_empty()) {
		return false;
	}

	HashSet<int> wanted;
	for (const String &file : reimports) {
		HashMap<String, int>::Iterator found = query_for_extension.find(file.get_extension().to_lower());
		if (found) {
			wanted.insert(found->value);
		}
	}
	// Queries run in registration order. The first one that asks for it stops the import.
	for (int i = 0; i < import_support_queries.size(); i++) {
		if (wanted.has(i) && import_support_queries[i]->query()) {
			return true;
		}
	}
	return false;
}
