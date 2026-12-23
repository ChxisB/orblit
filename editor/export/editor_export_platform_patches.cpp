/**************************************************************************/
/*  editor_export_platform_patches.cpp                                    */

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/file_access_pack.h"
#include "core/io/zip_io.h"
#include "core/string/translation.h"
#include "editor/export/editor_export_platform.h"

namespace {

// The zip inside an .apk or .aab, open for as long as the object lives.
// It owns the archive handle, so it is neither copied nor moved.
class AndroidBundle {
	Ref<FileAccess> stream;
	zlib_filefunc_def io;
	unzFile archive = nullptr;

	// The name and size of the entry under the cursor.
	bool read_entry(String &out_name, unz_file_info64 &out_info) const {
		char name[16384];
		out_info = {};
		if (unzGetCurrentFileInfo64(archive, &out_info, name, sizeof(name), nullptr, 0, nullptr, 0) != UNZ_OK) {
			return false;
		}
		out_name = String::utf8(name);
		return true;
	}

	Error extract_entry(const unz_file_info64 &in_info, const String &in_target) const {
		RETURN_IF_ERROR(DirAccess::make_dir_recursive_absolute(in_target.get_base_dir()));
		if (unzOpenCurrentFile(archive) != UNZ_OK) {
			return ERR_FILE_CANT_OPEN;
		}
		LocalVector<uint8_t> content;
		content.resize(in_info.uncompressed_size);
		const int read = unzReadCurrentFile(archive, content.ptr(), content.size());
		unzCloseCurrentFile(archive);
		if (read < 0 || read != (int)content.size()) {
			return ERR_FILE_CANT_READ;
		}

		Error err = OK;
		Ref<FileAccess> file = FileAccess::open(in_target, FileAccess::WRITE, &err);
		RETURN_IF_ERROR(err);
		return file->store_buffer(content.ptr(), content.size()) ? OK : ERR_FILE_CANT_WRITE;
	}

public:
	explicit AndroidBundle(const String &in_path) :
			io(zipio_create_io(&stream)),
			archive(unzOpen2(in_path.utf8().get_data(), &io)) {}
	AndroidBundle(const AndroidBundle &) = delete;
	AndroidBundle &operator=(const AndroidBundle &) = delete;
	~AndroidBundle() {
		if (archive) {
			unzClose(archive);
		}
	}

	bool is_open() const { return archive != nullptr; }

	// The folder of the first entry whose name ends this way. Empty when there
	// is none, and also when the entry sits at the top of the archive.
	String find_folder_of(const String &in_file_name) const {
		String name;
		unz_file_info64 info;
		for (int ret = unzGoToFirstFile(archive); ret == UNZ_OK; ret = unzGoToNextFile(archive)) {
			if (!read_entry(name, info)) {
				break;
			}
			if (name.ends_with(in_file_name)) {
				return name.trim_suffix(in_file_name);
			}
		}
		return String();
	}

	// Writes every entry below a folder of the archive into a folder on disk.
	Error extract(const String &in_folder, const String &in_target_dir) const {
		String name;
		unz_file_info64 info;
		for (int ret = unzGoToFirstFile(archive); ret == UNZ_OK; ret = unzGoToNextFile(archive)) {
			if (!read_entry(name, info)) {
				return ERR_FILE_CORRUPT;
			}
			if (!name.begins_with(in_folder)) {
				continue;
			}
			CONTINUE_IF_MSG(orblit_unzip_name_escapes(name), vformat("Skipping \"%s\": the name leads outside the target folder.", name));
			const String relative = name.trim_prefix(in_folder).simplify_path();
			if (!relative.is_empty()) {
				RETURN_IF_ERROR(extract_entry(info, in_target_dir.path_join(relative)));
			}
		}
		return OK;
	}
};

} // namespace

Error EditorExportPlatform::_extract_android_assets(const String &in_bundle_path, String &out_pck_path, String &out_temp_dir) {
	const AndroidBundle bundle(in_bundle_path);
	if (!bundle.is_open()) {
		return ERR_FILE_CANT_OPEN;
	}

	const char *pck_name = "assets.sparsepck";
	const String assets = bundle.find_folder_of(pck_name);
	if (assets.is_empty()) {
		return ERR_FILE_UNRECOGNIZED;
	}

	Error err = OK;
	Ref<DirAccess> temp_dir = DirAccess::create_temp("export_patch_base", true, &err);
	RETURN_IF_ERROR(err);

	// The folder is named even when extraction fails part way.
	const String temp_path = temp_dir->get_current_dir();
	out_pck_path = temp_path.path_join(pck_name);
	out_temp_dir = temp_path;
	return bundle.extract(assets, temp_path);
}

Error EditorExportPlatform::_load_patches(const Ref<EditorExportPreset> &in_preset, const Vector<String> &in_patches) {
	for (const String &path : in_patches) {
		String pck_path = path;
		String failure;
		Error err = OK;

		if (path.ends_with(".apk") || path.ends_with(".aab")) {
			String temp_dir;
			err = _extract_android_assets(path, pck_path, temp_dir);
			if (err == OK) {
				patch_temp_dirs.push_back(temp_dir);
			} else {
				failure = vformat(TTR("Could not extract assets from Android bundle \"%s\", due to error \"%s\"."), path, error_names[err]);
			}
		}

		if (err == OK) {
			err = PackedData::get_singleton()->add_pack(pck_path, true, 0, in_preset->resolve_script_encryption_key());
			if (err != OK) {
				failure = vformat(TTR("Could not load patch pack with path \"%s\"."), pck_path);
			}
		}

		// Half a set of patches would give a wrong result, so none stay mounted.
		if (err != OK) {
			_unload_patches();
			add_message(EXPORT_MESSAGE_ERROR, TTR("Patch Creation"), failure);
			return err;
		}
	}
	return OK;
}

void EditorExportPlatform::_unload_patches() {
	PackedData::get_singleton()->clear();

	for (const String &folder : patch_temp_dirs) {
		Ref<DirAccess> dir = DirAccess::open(folder);
		if (dir.is_null()) {
			continue;
		}
		dir->erase_contents_recursive();
		dir->remove(folder);
	}
	patch_temp_dirs.clear();
}
