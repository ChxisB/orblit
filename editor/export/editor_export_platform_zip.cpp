/**************************************************************************/
/*  editor_export_platform_zip.cpp                                        */

// Writes zips: the exported project files, and whole folders for bundles.

#include "core/io/dir_access.h"
#include "core/io/file_access_pack.h"
#include "core/io/zip_io.h"
#include "core/os/os.h"
#include "core/os/shared_object.h"
#include "core/string/translation.h"
#include "editor/editor_node.h"
#include "editor/export/editor_export_platform.h"
#include "editor/file_system/editor_paths.h"

namespace {

// What the zip writer callbacks share.
struct ZipData {
	zipFile zip = nullptr;
	EditorProgress *ep = nullptr;
	Vector<SharedObject> *so_files = nullptr;
	// Zero at the end means the export had nothing to write.
	int file_count = 0;
};

Error _save_zip_file(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const EditorExportPlatform::SaveFileInfo &in_info, const Vector<uint8_t> &in_data_arg) {
	RETURN_VALUE_IF_MSG(in_info.file_count < 1, ERR_PARAMETER_RANGE_ERROR, "Must select at least one file to export.");

	const String path = EditorExportPlatform::simplify_path(in_info.path).trim_prefix("res://");
	ZipData *zd = (ZipData *)in_userdata;
	zipOpenNewFileInZip(zd->zip, path.utf8().get_data(), nullptr, nullptr, 0, nullptr, 0, nullptr, Z_DEFLATED, Z_DEFAULT_COMPRESSION);
	zipWriteInFileInZip(zd->zip, in_data_arg.ptr(), in_data_arg.size());
	zipCloseFileInZip(zd->zip);
	zd->file_count++;

	if (zd->ep->step(TTR("Storing File:") + " " + in_info.path, 2 + in_info.file_index * 100 / in_info.file_count, false)) {
		return ERR_SKIP;
	}
	return OK;
}

// Stores a file only when the mounted packs do not already hold the same bytes.
Error _save_zip_patch_file(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const EditorExportPlatform::SaveFileInfo &in_info, const Vector<uint8_t> &in_data_arg) {
	Ref<FileAccess> old_file = PackedData::get_singleton()->try_open_path(in_info.path);
	// The sum stored in a pack can be stale after a delta patch, so compare bytes.
	if (old_file.is_valid() && in_data_arg == old_file->get_buffer(old_file->get_length())) {
		return OK;
	}
	return _save_zip_file(in_preset, in_userdata, in_info, in_data_arg);
}

Error _zip_add_shared_object(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SharedObject &in_so) {
	ZipData *zd = (ZipData *)in_userdata;
	if (zd->so_files) {
		zd->so_files->push_back(in_so);
	}
	return OK;
}

// Starts an entry that keeps Unix permissions, so links and executables survive unzipping.
void open_unix_entry(zipFile in_zip, const String &in_name, uint32_t in_mode) {
	const OS::DateTime now = OS::get_singleton()->get_datetime();

	zip_fileinfo info;
	info.tmz_date.tm_year = now.year;
	// Months count from zero in the zip library and from one in the engine.
	info.tmz_date.tm_mon = now.month - 1;
	info.tmz_date.tm_mday = now.day;
	info.tmz_date.tm_hour = now.hour;
	info.tmz_date.tm_min = now.minute;
	info.tmz_date.tm_sec = now.second;
	info.dosDate = 0;
	info.internal_fa = 0;
	// The high half holds the Unix mode. The low bit is the DOS read-only flag.
	info.external_fa = (in_mode << 16L) | ((in_mode & 0200) ? 0 : 1);

	// Version 0x0314 says Unix and zip 2.0, which readers need before they apply the mode.
	// Bit 11 says the name is UTF-8.
	zipOpenNewFileInZip4(in_zip, in_name.utf8().get_data(), &info, nullptr, 0, nullptr, 0, nullptr, Z_DEFLATED, Z_DEFAULT_COMPRESSION, 0, -MAX_WBITS, DEF_MEM_LEVEL, Z_DEFAULT_STRATEGY, nullptr, 0, 0x0314, 1 << 11);
}

// False when the file cannot be read, which leaves the open entry empty.
bool write_file_entry(zipFile in_zip, const String &in_path) {
	Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::READ);
	if (file.is_null()) {
		return false;
	}
	uint8_t buffer[16384];
	while (true) {
		const uint64_t got = file->get_buffer(buffer, sizeof(buffer));
		if (got == 0) {
			break;
		}
		zipWriteInFileInZip(in_zip, buffer, got);
	}
	zipCloseFileInZip(in_zip);
	return true;
}

} // namespace

void EditorExportPlatform::zip_folder_recursive(zipFile &in_zip, const String &in_root_path, const String &in_folder, const String &in_pkg_name) {
	const String dir = in_folder.is_empty() ? in_root_path : in_root_path.path_join(in_folder);
	Ref<DirAccess> da = DirAccess::open(dir);
	RETURN_IF(da.is_null());

	da->list_dir_begin();
	for (String f = da->get_next(); !f.is_empty(); f = da->get_next()) {
		if (f == "." || f == "..") {
			continue;
		}
		const String name = in_folder.path_join(f);
		if (da->is_link(f)) {
			open_unix_entry(in_zip, name, 0120644);
			// The stored target includes the terminator, so write size() and not length().
			const CharString target = da->read_link(f).utf8();
			zipWriteInFileInZip(in_zip, target.get_data(), target.size());
			zipCloseFileInZip(in_zip);
		} else if (da->current_is_dir()) {
			zip_folder_recursive(in_zip, in_root_path, name, in_pkg_name);
		} else {
			const String file_path = dir.path_join(f);
			open_unix_entry(in_zip, name, is_executable(file_path) ? 0100755 : 0100644);
			if (!write_file_entry(in_zip, file_path)) {
				add_message(EXPORT_MESSAGE_ERROR, TTR("ZIP Creation"), vformat(TTR("Could not open file to read from path \"%s\"."), file_path));
				return;
			}
		}
	}
	da->list_dir_end();
}

Error EditorExportPlatform::save_zip(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, Vector<SharedObject> *in_so_files, SaveFileFunction in_save_func) {
	EditorProgress ep("savezip", TTR("Packing"), 102, true);

	// Written to a temporary file first, so a failed export keeps the old zip.
	const String tmppath = EditorPaths::get_singleton()->get_temp_dir().path_join("packtmp");
	Ref<FileAccess> io_fa;
	zlib_filefunc_def io = zipio_create_io(&io_fa);
	zipFile zip = zipOpen2(tmppath.utf8().get_data(), APPEND_STATUS_CREATE, nullptr, &io);

	ZipData zd;
	zd.zip = zip;
	zd.ep = &ep;
	zd.so_files = in_so_files;

	const SaveFileFunction save = in_save_func ? in_save_func : _save_zip_file;
	const Error err = export_project_files(in_preset, in_debug, save, nullptr, &zd, _zip_add_shared_object);
	zipClose(zip, nullptr);
	// A cancel arrives as ERR_SKIP and still leaves a partial zip behind.
	if (err != OK && err != ERR_SKIP) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Save ZIP"), TTR("Failed to export project files."));
		return err;
	}

	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	// An empty zip is never moved into place.
	const Error moved = zd.file_count == 0 ? FAILED : da->rename(tmppath, in_path);
	if (moved == OK) {
		return OK;
	}
	da->remove(tmppath);
	if (zd.file_count == 0) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Save ZIP"), TTR("No files or changes to export."));
	} else {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Save ZIP"), vformat(TTR("Failed to move temporary file \"%s\" to \"%s\"."), tmppath, in_path));
	}
	return moved;
}

Error EditorExportPlatform::save_zip_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, Vector<SharedObject> *in_so_files) {
	return save_zip(in_preset, in_debug, in_path, in_so_files, _save_zip_patch_file);
}
