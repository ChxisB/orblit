/**************************************************************************/
/*  editor_export_platform_pack.cpp                                       */

// Writes packs: the header, the file data, the directory and, for a pack
// appended to an executable, the trailer that finds it again.

#include "core/crypto/crypto_core.h"
#include "core/io/delta_encoding.h"
#include "core/io/dir_access.h"
#include "core/io/file_access_encrypted.h"
#include "core/io/file_access_pack.h" // PACK_HEADER_MAGIC, PACK_FORMAT_VERSION
#include "core/os/shared_object.h"
#include "core/string/translation.h"
#include "core/version.h"
#include "editor/editor_node.h"
#include "editor/export/editor_export_platform.h"
#include "editor/export/export_rules.h"
#include "editor/file_system/editor_paths.h"

namespace {

constexpr int PCK_PADDING = 16;

void store_zeros(const Ref<FileAccess> &in_file, uint64_t in_count) {
	for (uint64_t i = 0; i < in_count; i++) {
		in_file->store_8(0);
	}
}

void pad_to(const Ref<FileAccess> &in_file, int in_alignment) {
	store_zeros(in_file, ExportRules::padding_to(in_alignment, in_file->get_position()));
}

Error _save_pack_file(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const EditorExportPlatform::SaveFileInfo &in_info, const Vector<uint8_t> &in_data_arg) {
	RETURN_VALUE_IF_MSG(in_info.file_count < 1, ERR_PARAMETER_RANGE_ERROR, "Must select at least one file to export.");

	EditorExportPlatform::PackData *pd = (EditorExportPlatform::PackData *)in_userdata;
	const String path = EditorExportPlatform::simplify_path(in_info.path);

	EditorExportPlatform::SavedData sd;
	sd.path_utf8 = path.trim_prefix("res://").utf8();
	sd.ofs = pd->f->get_position();
	sd.size = in_data_arg.size();
	sd.delta = in_info.delta;
	RETURN_IF_ERROR(EditorExportPlatform::_encrypt_and_store_data(pd->f, in_preset, path, in_data_arg, sd.encrypted));
	// Encryption only ever adds bytes, so fewer means the disk is full.
	RETURN_VALUE_IF(pd->f->get_position() - sd.ofs < (uint64_t)in_data_arg.size(), ERR_FILE_CANT_WRITE);
	pad_to(pd->f, PCK_PADDING);

	// The sum is of the file as it was, so it can be checked after decryption.
	sd.md5.resize(16);
	CryptoCore::md5(in_data_arg.ptr(), in_data_arg.size(), sd.md5.ptrw());
	pd->file_ofs.push_back(sd);

	// TRANSLATORS: This is an editor progress label describing the storing of a file.
	if (pd->ep->step(vformat(TTR("Storing File: %s"), in_info.path), 2 + in_info.file_index * 100 / in_info.file_count, false)) {
		return ERR_SKIP;
	}
	return OK;
}

bool wants_delta(const Ref<EditorExportPreset> &in_preset, const String &in_path) {
	return ExportRules::matches_any(in_path, ExportRules::split_list(in_preset->get_patch_delta_include_filter())) &&
			!ExportRules::matches_any(in_path, ExportRules::split_list(in_preset->get_patch_delta_exclude_filter()));
}

// Replaces the content with a delta against the old file when that saves
// enough, and marks the file info to match.
Error encode_patch(const Ref<EditorExportPreset> &in_preset, const Vector<uint8_t> &in_old, EditorExportPlatform::SaveFileInfo &r_info, Vector<uint8_t> &r_content) {
	r_info.delta = false;
	if (!wants_delta(in_preset, r_info.path)) {
		print_verbose(vformat("Skipped delta encoding for patch of \"%s\", due to include/exclude filters.", r_info.path));
		return OK;
	}

	Vector<uint8_t> delta;
	RETURN_IF_ERROR(DeltaEncoding::encode_delta(in_old, r_content, delta, in_preset->get_patch_delta_zstd_level()));

	const int64_t saved = MAX(0, r_content.size() - delta.size());
	const double ratio = saved / (double)r_content.size();
	if (ratio >= in_preset->get_patch_delta_min_reduction()) {
		print_verbose(vformat("Used delta encoding for patch of \"%s\", resulting in a patch of %d bytes, which reduced the size by %.1f%% (%d bytes) compared to the actual file.", r_info.path, delta.size(), ratio * 100, saved));
		r_content = delta;
		r_info.delta = true;
	} else {
		print_verbose(vformat("Skipped delta encoding for patch of \"%s\", as it resulted in a patch of %d bytes, which only reduced the size by %.1f%% (%d bytes) compared to the actual file.", r_info.path, delta.size(), ratio * 100, saved));
	}
	return OK;
}

// Stores a file only when the mounted packs do not already hold the same bytes.
Error _save_pack_patch_file(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const EditorExportPlatform::SaveFileInfo &in_info, const Vector<uint8_t> &in_data_arg) {
	Ref<FileAccess> old_file = PackedData::get_singleton()->try_open_path(in_info.path, in_preset->resolve_script_encryption_key());
	if (old_file.is_null()) {
		return _save_pack_file(in_preset, in_userdata, in_info, in_data_arg);
	}

	// The sum stored in a pack can be stale after a delta patch, so compare bytes.
	const Vector<uint8_t> old_data = old_file->get_buffer(old_file->get_length());
	if (in_data_arg == old_data) {
		return OK;
	}
	if (!in_preset->is_patch_delta_encoding_enabled()) {
		return _save_pack_file(in_preset, in_userdata, in_info, in_data_arg);
	}

	EditorExportPlatform::SaveFileInfo info = in_info;
	Vector<uint8_t> content = in_data_arg;
	RETURN_IF_ERROR(encode_patch(in_preset, old_data, info, content));
	return _save_pack_file(in_preset, in_userdata, info, content);
}

// A removal is a directory entry without bytes. It keeps the path as given.
Error _remove_pack_file(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const String &in_path) {
	EditorExportPlatform::PackData *pd = (EditorExportPlatform::PackData *)in_userdata;

	EditorExportPlatform::SavedData sd;
	sd.path_utf8 = in_path.utf8();
	sd.ofs = pd->f->get_position();
	sd.removal = true;
	sd.md5.resize_initialized(16);
	// The position is aligned already, unless nothing was written before.
	pad_to(pd->f, PCK_PADDING);
	pd->file_ofs.push_back(sd);
	return OK;
}

Error _pack_add_shared_object(const Ref<EditorExportPreset> &in_preset, void *in_userdata, const SharedObject &in_so) {
	EditorExportPlatform::PackData *pd = (EditorExportPlatform::PackData *)in_userdata;
	if (pd->so_files) {
		pd->so_files->push_back(in_so);
	}
	return OK;
}

// Folds every directory entry into the seed, so the vector follows the content.
uint64_t directory_seed(uint64_t in_seed, const Vector<EditorExportPlatform::SavedData> &in_entries, uint64_t in_file_base) {
	for (const EditorExportPlatform::SavedData &entry : in_entries) {
		in_seed = ExportRules::mix_seed(in_seed, entry.path_utf8.get_data(), entry.path_utf8.length());
		in_seed = ExportRules::mix_seed(in_seed, entry.md5.ptr(), entry.md5.size());
		in_seed = ExportRules::mix_seed(in_seed, entry.ofs - in_file_base);
		in_seed = ExportRules::mix_seed(in_seed, entry.size);
	}
	return in_seed;
}

void store_directory_entry(const Ref<FileAccess> &in_file, const EditorExportPlatform::SavedData &in_entry, uint64_t in_file_base) {
	// The name is padded to a multiple of four, and the stored length includes that.
	const uint32_t length = in_entry.path_utf8.length();
	const uint32_t padding = ExportRules::padding_to(4, length);
	in_file->store_32(length + padding);
	in_file->store_buffer((const uint8_t *)in_entry.path_utf8.get_data(), length);
	store_zeros(in_file, padding);

	// Offsets count from the start of the file data, so an embedded pack can move.
	in_file->store_64(in_entry.ofs - in_file_base);
	in_file->store_64(in_entry.size);
	in_file->store_buffer(in_entry.md5.ptr(), 16);

	uint32_t flags = in_entry.encrypted ? PACK_FILE_ENCRYPTED : 0;
	flags |= in_entry.removal ? PACK_FILE_REMOVAL : 0;
	flags |= in_entry.delta ? PACK_FILE_DELTA : 0;
	in_file->store_32(flags);
}

struct PackLayout {
	int64_t pack_start = 0;
	uint64_t file_base = 0;
	// Where the header holds the offset of the directory.
	uint64_t directory_field = 0;
};

// Moves to the end of the executable and returns where the appended data begins.
int64_t start_embedded_pack(const Ref<FileAccess> &in_file, int64_t *out_start) {
	in_file->seek_end();
	const int64_t end = in_file->get_position();
	if (out_start) {
		*out_start = end;
	}
	// The pack itself has to start on a multiple of eight bytes.
	pad_to(in_file, 8);
	return end;
}

PackLayout begin_pack(const Ref<FileAccess> &in_file, const Ref<EditorExportPreset> &in_preset) {
	PackLayout layout;
	layout.pack_start = in_file->get_position();

	uint64_t file_base_field = 0;
	const bool encrypted = in_preset->get_enc_pck() && in_preset->get_enc_directory();
	EditorExportPlatform::_store_header(in_file, encrypted, false, file_base_field, layout.directory_field, String());
	pad_to(in_file, PCK_PADDING);

	layout.file_base = in_file->get_position();
	in_file->seek(file_base_field);
	in_file->store_64(layout.file_base - layout.pack_start);
	in_file->seek(layout.file_base);
	return layout;
}

// Appends the directory and points the header at it.
bool write_directory(const Ref<EditorExportPreset> &in_preset, EditorExportPlatform::PackData &in_pack, const PackLayout &in_layout) {
	const Ref<FileAccess> &file = in_pack.f;
	pad_to(file, PCK_PADDING);

	const uint64_t directory = file->get_position();
	file->seek(in_layout.directory_field);
	file->store_64(directory - in_layout.pack_start);
	file->seek(directory);

	Vector<uint8_t> key;
	if (in_preset->get_enc_pck() && in_preset->get_enc_directory()) {
		key = in_preset->resolve_script_encryption_key();
	}
	return EditorExportPlatform::_encrypt_and_store_directory(file, in_pack, key, in_preset->get_seed(), in_layout.file_base);
}

// The size and magic at the very end are how the engine finds an embedded pack.
void finish_embedded_pack(const Ref<FileAccess> &in_file, int64_t in_embed_start, int64_t in_pack_start) {
	// The 12 bytes are the trailer, so the whole appendix ends on a multiple of eight.
	const uint64_t end = in_file->get_position() - in_embed_start + 12;
	store_zeros(in_file, ExportRules::padding_to(8, end));

	const uint64_t pack_size = in_file->get_position() - in_pack_start;
	in_file->store_64(pack_size);
	in_file->store_32(PACK_HEADER_MAGIC);
}

} // namespace

bool EditorExportPlatform::_store_header(Ref<FileAccess> in_fd, bool in_enc, bool in_sparse_arg, uint64_t &out_file_base_ofs, uint64_t &out_dir_base_ofs, const String &in_salt) {
	uint32_t pack_flags = PACK_REL_FILEBASE;
	pack_flags |= in_enc ? PACK_DIR_ENCRYPTED : 0;
	pack_flags |= in_sparse_arg ? PACK_SPARSE_BUNDLE : 0;

	in_fd->store_32(PACK_HEADER_MAGIC);
	in_fd->store_32(PACK_FORMAT_VERSION);
	// The engine version that wrote the pack.
	in_fd->store_32(ORBLIT_VERSION_MAJOR);
	in_fd->store_32(ORBLIT_VERSION_MINOR);
	in_fd->store_32(ORBLIT_VERSION_PATCH);
	in_fd->store_32(pack_flags);

	// Both offsets are filled in once the sizes are known.
	out_file_base_ofs = in_fd->get_position();
	in_fd->store_64(0);
	out_dir_base_ofs = in_fd->get_position();
	in_fd->store_64(0);

	// Sixteen reserved words. An encrypted sparse pack keeps its salt in the first eight.
	const bool stores_salt = in_enc && in_sparse_arg && in_salt.length() == 32;
	if (stores_salt) {
		in_fd->store_buffer((const uint8_t *)in_salt.latin1().get_data(), 32);
	}
	store_zeros(in_fd, stores_salt ? 32 : 64);
	return true;
}

Error EditorExportPlatform::_encrypt_and_store_data(Ref<FileAccess> in_fd, const Ref<EditorExportPreset> &in_preset, const String &in_path, const Vector<uint8_t> &in_data_arg, bool &out_encrypt) {
	// An exclude filter wins over an include filter.
	out_encrypt = in_preset->get_enc_pck() &&
			ExportRules::matches_any(in_path, in_preset->get_enc_in_filters()) &&
			!ExportRules::matches_any(in_path, in_preset->get_enc_ex_filters());

	Ref<FileAccessEncrypted> fae;
	Ref<FileAccess> target = in_fd;
	if (out_encrypt) {
		const Vector<uint8_t> key = in_preset->resolve_script_encryption_key();
		// A preset with a seed always encrypts the same way. Without one the vector is random.
		Vector<uint8_t> iv;
		if (in_preset->get_seed() != 0) {
			iv = ExportRules::iv_from_seed(ExportRules::mix_seed(in_preset->get_seed(), in_data_arg.ptr(), in_data_arg.size()));
		}

		fae.instantiate();
		RETURN_VALUE_IF(fae.is_null(), ERR_FILE_CANT_OPEN);
		const Error err = fae->open_and_parse(in_fd, key, FileAccessEncrypted::MODE_WRITE_AES256, false, iv);
		RETURN_VALUE_IF(err != OK, ERR_FILE_CANT_OPEN);
		target = fae;
	}

	// An encryptor writes its bytes when the last reference goes, on return.
	target->store_buffer(in_data_arg.ptr(), in_data_arg.size());
	return OK;
}

bool EditorExportPlatform::_encrypt_and_store_directory(Ref<FileAccess> in_fd, PackData &in_pack_data, const Vector<uint8_t> &in_key, uint64_t in_seed, uint64_t in_file_base) {
	// The number of files stays readable even when the directory is encrypted.
	in_fd->store_32(in_pack_data.file_ofs.size());

	Ref<FileAccessEncrypted> fae;
	Ref<FileAccess> target = in_fd;
	if (!in_key.is_empty()) {
		fae.instantiate();
		if (fae.is_null()) {
			return false;
		}
		Vector<uint8_t> iv;
		if (in_seed != 0) {
			iv = ExportRules::iv_from_seed(directory_seed(in_seed, in_pack_data.file_ofs, in_file_base));
		}
		if (fae->open_and_parse(in_fd, in_key, FileAccessEncrypted::MODE_WRITE_AES256, false, iv) != OK) {
			return false;
		}
		target = fae;
	}

	for (const SavedData &entry : in_pack_data.file_ofs) {
		store_directory_entry(target, entry, in_file_base);
	}
	return true;
}

Error EditorExportPlatform::save_pack(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, Vector<SharedObject> *in_so_files, SaveFileFunction in_save_func, RemoveFileFunction in_remove_func, bool in_embed, int64_t *out_embedded_start, int64_t *out_embedded_size) {
	EditorProgress ep("savepack", TTR("Packing"), 102, true);
	DirAccess::create(DirAccess::ACCESS_FILESYSTEM)->make_dir_recursive(EditorPaths::get_singleton()->get_temp_dir());

	// An embedded pack is appended to the executable that is already there.
	Ref<FileAccess> f = FileAccess::open(in_path, in_embed ? FileAccess::READ_WRITE : FileAccess::WRITE);
	if (f.is_null()) {
		const String reason = in_embed ? TTR("Can't open file for reading-writing at path \"%s\".") : TTR("Can't open file for writing at path \"%s\".");
		add_message(EXPORT_MESSAGE_ERROR, TTR("Save PCK"), vformat(reason, in_path));
		return in_embed ? ERR_FILE_CANT_OPEN : ERR_CANT_CREATE;
	}
	const int64_t embed_start = in_embed ? start_embedded_pack(f, out_embedded_start) : 0;
	const PackLayout layout = begin_pack(f, in_preset);

	PackData pd;
	pd.ep = &ep;
	pd.f = f;
	pd.so_files = in_so_files;
	pd.path = in_path;

	const SaveFileFunction save = in_save_func ? in_save_func : _save_pack_file;
	const Error err = export_project_files(in_preset, in_debug, save, in_remove_func, &pd, _pack_add_shared_object);
	if (err != OK) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Save PCK"), TTR("Failed to export project files."));
		return err;
	}
	if (pd.file_ofs.is_empty()) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Save PCK"), TTR("No files or changes to export."));
		return FAILED;
	}

	// The engine searches the directory, so it is sorted by path.
	pd.file_ofs.sort();
	if (!write_directory(in_preset, pd, layout)) {
		add_message(EXPORT_MESSAGE_ERROR, TTR("Save PCK"), TTR("Can't create encrypted file."));
		return ERR_CANT_CREATE;
	}

	if (in_embed) {
		finish_embedded_pack(f, embed_start, layout.pack_start);
		if (out_embedded_size) {
			*out_embedded_size = f->get_position() - embed_start;
		}
	}
	f->close();
	return OK;
}

Error EditorExportPlatform::save_pack_patch(const Ref<EditorExportPreset> &in_preset, bool in_debug, const String &in_path, Vector<SharedObject> *in_so_files, bool in_embed, int64_t *out_embedded_start, int64_t *out_embedded_size) {
	return save_pack(in_preset, in_debug, in_path, in_so_files, _save_pack_patch_file, _remove_pack_file, in_embed, out_embedded_start, out_embedded_size);
}
