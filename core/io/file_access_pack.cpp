/**************************************************************************/
/*  file_access_pack.cpp                                                  */

#include "file_access_pack.h"

#include "core/io/file_access_encrypted.h"
#include "core/io/file_access_patched.h"
#include "core/object/script_language.h"
#include "core/os/os.h"
#include "core/version.h"

Error PackedData::add_pack(const String &in_path, bool in_replace_files, uint64_t in_offset_arg, const Vector<uint8_t> &in_decryption_key) {
	for (int i = 0; i < sources.size(); i++) {
		if (sources[i]->try_open_pack(in_path, in_replace_files, in_offset_arg, in_decryption_key)) {
			return OK;
		}
	}

	return ERR_FILE_UNRECOGNIZED;
}

void PackedData::add_path(const String &in_pkg_path, const String &in_path, uint64_t in_ofs, uint64_t in_size_arg, const uint8_t *in_md5, PackSource *in_src, bool in_replace_files, bool in_encrypted, bool in_bundle, bool in_delta_arg, const String &in_salt) {
	String simplified_path = in_path.simplify_path().trim_prefix("res://");
	PathMD5 pmd5(simplified_path.md5_buffer());

	bool exists = files.has(pmd5);

	PackedFile pf;
	pf.encrypted = in_encrypted;
	pf.bundle = in_bundle;
	pf.delta = in_delta_arg;
	pf.pack = in_pkg_path;
	pf.salt = in_salt;
	pf.offset = in_ofs;
	pf.size = in_size_arg;
	for (int i = 0; i < 16; i++) {
		pf.md5[i] = in_md5[i];
	}
	pf.src = in_src;

	if (in_delta_arg) {
		delta_patches[pmd5].push_back(pf);
	} else if (!exists || in_replace_files) {
		files[pmd5] = pf;
		delta_patches[pmd5].clear();
	}

	if (!exists) {
		// Search for directory.
		PackedDir *cd = root;

		if (simplified_path.contains_char('/')) { // In a subdirectory.
			Vector<String> ds = simplified_path.get_base_dir().split("/");

			for (int j = 0; j < ds.size(); j++) {
				if (!cd->subdirs.has(ds[j])) {
					PackedDir *pd = heap_new(PackedDir);
					pd->name = ds[j];
					pd->parent = cd;
					cd->subdirs[pd->name] = pd;
					cd = pd;
				} else {
					cd = cd->subdirs[ds[j]];
				}
			}
		}
		String filename = simplified_path.get_file();
		// Don't add as a file if the path points to a directory.
		if (!filename.is_empty()) {
			cd->files.insert(filename);
		}
	}
}

void PackedData::remove_path(const String &in_path) {
	String simplified_path = in_path.simplify_path().trim_prefix("res://");
	PathMD5 pmd5(simplified_path.md5_buffer());
	if (!files.has(pmd5)) {
		return;
	}

	// Search for directory.
	PackedDir *cd = root;

	if (simplified_path.contains_char('/')) { // In a subdirectory.
		Vector<String> ds = simplified_path.get_base_dir().split("/");

		for (int j = 0; j < ds.size(); j++) {
			if (!cd->subdirs.has(ds[j])) {
				return; // Subdirectory does not exist, do not bother creating.
			} else {
				cd = cd->subdirs[ds[j]];
			}
		}
	}

	cd->files.erase(simplified_path.get_file());

	files.erase(pmd5);
}

void PackedData::add_pack_source(PackSource *in_source) {
	if (in_source != nullptr) {
		sources.push_back(in_source);
	}
}

uint8_t *PackedData::get_file_hash(const String &in_path) {
	String simplified_path = in_path.simplify_path().trim_prefix("res://");
	PathMD5 pmd5(simplified_path.md5_buffer());
	HashMap<PathMD5, PackedFile, PathMD5>::Iterator E = files.find(pmd5);
	if (!E) {
		return nullptr;
	}

	return E->value.md5;
}

Vector<PackedData::PackedFile> PackedData::get_delta_patches(const String &in_path) const {
	String simplified_path = in_path.simplify_path().trim_prefix("res://");
	PathMD5 pmd5(simplified_path.md5_buffer());
	HashMap<PathMD5, Vector<PackedFile>, PathMD5>::ConstIterator E = delta_patches.find(pmd5);
	if (!E) {
		return Vector<PackedFile>();
	}

	return E->value;
}

bool PackedData::has_delta_patches(const String &in_path) const {
	String simplified_path = in_path.simplify_path().trim_prefix("res://");
	PathMD5 pmd5(simplified_path.md5_buffer());
	HashMap<PathMD5, Vector<PackedFile>, PathMD5>::ConstIterator E = delta_patches.find(pmd5);
	if (!E) {
		return false;
	}

	return !E->value.is_empty();
}

HashSet<String> PackedData::get_file_paths() const {
	HashSet<String> file_paths;
	_get_file_paths(root, root->name, file_paths);
	return file_paths;
}

void PackedData::_get_file_paths(PackedDir *in_dir_arg, const String &in_parent_dir, HashSet<String> &out_paths) const {
	for (const String &E : in_dir_arg->files) {
		out_paths.insert(in_parent_dir.path_join(E));
	}

	for (const KeyValue<String, PackedDir *> &E : in_dir_arg->subdirs) {
		_get_file_paths(E.value, in_parent_dir.path_join(E.key), out_paths);
	}
}

void PackedData::clear() {
	files.clear();
	delta_patches.clear();
	_free_packed_dirs(root);
	root = heap_new(PackedDir);
}

PackedData::PackedData() {
	singleton = this;
	root = heap_new(PackedDir);

	add_pack_source(heap_new(PackedSourcePCK));
}

void PackedData::_free_packed_dirs(PackedDir *in_dir_arg) {
	for (const KeyValue<String, PackedDir *> &E : in_dir_arg->subdirs) {
		_free_packed_dirs(E.value);
	}
	heap_delete(in_dir_arg);
}

PackedData::~PackedData() {
	if (singleton == this) {
		singleton = nullptr;
	}

	for (int i = 0; i < sources.size(); i++) {
		heap_delete(sources[i]);
	}
	_free_packed_dirs(root);
}

//////////////////////////////////////////////////////////////////

bool PackedSourcePCK::try_open_pack(const String &in_path, bool in_replace_files, uint64_t in_offset_arg, const Vector<uint8_t> &in_decryption_key) {
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ);
	if (f.is_null()) {
		return false;
	}

	bool pck_header_found = false;

	// Search for the header at the start offset - standalone PCK file.
	f->seek(in_offset_arg);
	uint32_t magic = f->get_32();
	if (magic == PACK_HEADER_MAGIC) {
		pck_header_found = true;
	}

	// Search for the header in the executable "pck" section - self contained executable.
	if (!pck_header_found) {
		// Loading with offset feature not supported for self contained exe files.
		if (in_offset_arg != 0) {
			RETURN_VALUE_AFTER_ERROR_MSG(false, "Loading self-contained executable with offset not supported.");
		}

		int64_t pck_off = OS::get_singleton()->get_embedded_pck_offset();
		if (pck_off != 0) {
			// Search for the header, in case PCK start and section have different alignment.
			for (int i = 0; i < 8; i++) {
				f->seek(pck_off);
				magic = f->get_32();
				if (magic == PACK_HEADER_MAGIC) {
#ifdef DEBUG_ENABLED
					print_verbose("PCK header found in executable pck section, loading from offset 0x" + String::num_int64(pck_off - 4, 16));
#endif
					pck_header_found = true;
					break;
				}
				pck_off++;
			}
		}
	}

	// Search for the header at the end of file - self contained executable.
	if (!pck_header_found) {
		// Loading with offset feature not supported for self contained exe files.
		if (in_offset_arg != 0) {
			RETURN_VALUE_AFTER_ERROR_MSG(false, "Loading self-contained executable with offset not supported.");
		}

		f->seek_end();
		f->seek(f->get_position() - 4);
		magic = f->get_32();

		if (magic == PACK_HEADER_MAGIC) {
			f->seek(f->get_position() - 12);
			uint64_t ds = f->get_64();
			f->seek(f->get_position() - ds - 8);
			magic = f->get_32();
			if (magic == PACK_HEADER_MAGIC) {
#ifdef DEBUG_ENABLED
				print_verbose("PCK header found at the end of executable, loading from offset 0x" + String::num_int64(f->get_position() - 4, 16));
#endif
				pck_header_found = true;
			}
		}
	}

	if (!pck_header_found) {
		return false;
	}

	int64_t pck_start_pos = f->get_position() - 4;

	// Read header.
	uint32_t version = f->get_32();
	uint32_t ver_major = f->get_32();
	uint32_t ver_minor = f->get_32();
	uint32_t ver_patch = f->get_32(); // Not used for validation.

	RETURN_VALUE_IF_MSG(version != PACK_FORMAT_VERSION_V4 && version != PACK_FORMAT_VERSION_V3 && version != PACK_FORMAT_VERSION_V2, false, vformat("Pack version unsupported: %d.", version));
	RETURN_VALUE_IF_MSG(ver_major > ORBLIT_VERSION_MAJOR || (ver_major == ORBLIT_VERSION_MAJOR && ver_minor > ORBLIT_VERSION_MINOR), false, vformat("Pack created with a newer version of the engine: %d.%d.%d.", ver_major, ver_minor, ver_patch));

	uint32_t pack_flags = f->get_32();
	bool enc_directory = (pack_flags & PACK_DIR_ENCRYPTED);
	bool rel_filebase = (pack_flags & PACK_REL_FILEBASE); // Note: Always enabled for V3.
	bool sparse_bundle = (pack_flags & PACK_SPARSE_BUNDLE);
	String salt;

	uint64_t file_base = f->get_64();
	if ((version == PACK_FORMAT_VERSION_V4) || (version == PACK_FORMAT_VERSION_V3) || (version == PACK_FORMAT_VERSION_V2 && rel_filebase)) {
		file_base += pck_start_pos;
	}

	if (version == PACK_FORMAT_VERSION_V3 || version == PACK_FORMAT_VERSION_V4) {
		// V3/V4: Read directory offset and skip reserved part of the header.
		uint64_t dir_offset = f->get_64() + pck_start_pos;
		if (sparse_bundle && enc_directory && version == PACK_FORMAT_VERSION_V4) {
			// V4: Read encrypted directory salt.
			Vector<uint8_t> salt_data = f->get_buffer(32);
			salt.append_latin1(Span((const char *)salt_data.ptr(), salt_data.size()));
		}
		f->seek(dir_offset);
	} else if (version == PACK_FORMAT_VERSION_V2) {
		// V2: Directory directly after the header.
		for (int i = 0; i < 16; i++) {
			f->get_32(); // Reserved.
		}
	}

	// Read directory.
	int file_count = f->get_32();
	if (enc_directory) {
		Ref<FileAccessEncrypted> fae;
		fae.instantiate();
		RETURN_VALUE_IF_MSG(fae.is_null(), false, "Can't open encrypted pack directory.");

		Vector<uint8_t> key;
#ifdef TOOLS_ENABLED
		if (!in_decryption_key.is_empty()) {
			RETURN_VALUE_IF_MSG(in_decryption_key.size() != 32, false, "Decryption key must be 256-bit.");
			constexpr uint8_t empty_key[32] = {};
			if (memcmp(script_encryption_key, empty_key, sizeof(empty_key)) == 0) {
				key = in_decryption_key;
			}
		} else
#endif
		{
			key.resize(32);
			memcpy(key.ptrw(), script_encryption_key, 32);
		}

		Error err = fae->open_and_parse(f, key, FileAccessEncrypted::MODE_READ, false);
		RETURN_VALUE_IF_MSG(err, false, "Can't open encrypted pack directory.");
		f = fae;
	}

	for (int i = 0; i < file_count; i++) {
		uint32_t sl = f->get_32();
		CharString cs;
		cs.resize_uninitialized(sl + 1);
		f->get_buffer((uint8_t *)cs.ptr(), sl);
		cs[sl] = 0;

		String path = String::utf8(cs.ptr(), sl);
		uint64_t ofs = f->get_64();
		uint64_t size = f->get_64();
		uint8_t md5[16];
		f->get_buffer(md5, 16);
		uint32_t flags = f->get_32();

		if (flags & PACK_FILE_REMOVAL) { // The file was removed.
			PackedData::get_singleton()->remove_path(path);
		} else {
			PackedData::get_singleton()->add_path(in_path, path, file_base + ofs, size, md5, this, in_replace_files, (flags & PACK_FILE_ENCRYPTED), sparse_bundle, (flags & PACK_FILE_DELTA), salt);
		}
	}

	return true;
}

Ref<FileAccess> PackedSourcePCK::get_file(const String &in_path, PackedData::PackedFile *in_file, const Vector<uint8_t> &in_decryption_key) {
	Ref<FileAccess> file(heap_new(FileAccessPack(in_path, *in_file, in_decryption_key)));

	if (PackedData::get_singleton()->has_delta_patches(in_path)) {
		Ref<FileAccessPatched> file_patched;
		file_patched.instantiate();
		Error err = file_patched->open_custom(file);
		RETURN_VALUE_IF(err != OK, Ref<FileAccess>());
		file = file_patched;
	}

	return file;
}

//////////////////////////////////////////////////////////////////

bool PackedSourceDirectory::try_open_pack(const String &in_path, bool in_replace_files, uint64_t in_offset_arg, const Vector<uint8_t> &in_decryption_key) {
	// Load with offset feature only supported for PCK files.
	RETURN_VALUE_IF_MSG(in_offset_arg != 0, false, "Invalid PCK data. Note that loading files with a non-zero offset isn't supported with directories.");

	if (in_path != "res://") {
		return false;
	}
	add_directory(in_path, in_replace_files);
	return true;
}

Ref<FileAccess> PackedSourceDirectory::get_file(const String &in_path, PackedData::PackedFile *in_file, const Vector<uint8_t> &in_decryption_key) {
	Ref<FileAccess> ret = FileAccess::create_for_path(in_path);
	ret->reopen(in_path, FileAccess::READ);
	return ret;
}

void PackedSourceDirectory::add_directory(const String &in_path, bool in_replace_files) {
	Ref<DirAccess> da = DirAccess::open(in_path);
	if (da.is_null()) {
		return;
	}
	da->set_include_hidden(true);

	for (const String &file_name : da->get_files()) {
		String file_path = in_path.path_join(file_name);
		uint8_t md5[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
		PackedData::get_singleton()->add_path(in_path, file_path, 0, 0, md5, this, in_replace_files, false, false, false);
	}

	for (const String &sub_dir_name : da->get_directories()) {
		String sub_dir_path = in_path.path_join(sub_dir_name);
		add_directory(sub_dir_path, in_replace_files);
	}
}

//////////////////////////////////////////////////////////////////

Error FileAccessPack::open_internal(const String &in_path, int in_mode_flags) {
	PRINT_ERROR("Can't open pack-referenced file.");
	return ERR_UNAVAILABLE;
}

bool FileAccessPack::is_open() const {
	if (f.is_valid()) {
		return f->is_open();
	} else {
		return false;
	}
}

void FileAccessPack::seek(uint64_t in_position) {
	RETURN_IF_MSG(f.is_null(), "File must be opened before use.");

	if (in_position > pf.size) {
		eof = true;
	} else {
		eof = false;
	}

	f->seek(off + in_position);
	pos = in_position;
}

void FileAccessPack::seek_end(int64_t in_position) {
	seek(pf.size + in_position);
}

uint64_t FileAccessPack::get_position() const {
	return pos;
}

uint64_t FileAccessPack::get_length() const {
	return pf.size;
}

bool FileAccessPack::eof_reached() const {
	return eof;
}

uint64_t FileAccessPack::get_buffer(uint8_t *in_dst, uint64_t in_length_arg) const {
	RETURN_VALUE_IF_MSG(f.is_null(), -1, "File must be opened before use.");
	RETURN_VALUE_IF(!in_dst && in_length_arg > 0, -1);

	if (eof) {
		return 0;
	}

	int64_t to_read = in_length_arg;
	if (to_read + pos > pf.size) {
		eof = true;
		to_read = (int64_t)pf.size - (int64_t)pos;
	}

	pos += to_read;

	if (to_read <= 0) {
		return 0;
	}
	f->get_buffer(in_dst, to_read);

	return to_read;
}

void FileAccessPack::set_big_endian(bool in_big_endian) {
	RETURN_IF_MSG(f.is_null(), "File must be opened before use.");

	FileAccess::set_big_endian(in_big_endian);
	f->set_big_endian(in_big_endian);
}

Error FileAccessPack::get_error() const {
	if (eof) {
		return ERR_FILE_EOF;
	}
	return OK;
}

void FileAccessPack::flush() {
	RETURN_AFTER_ERROR();
}

bool FileAccessPack::store_buffer(const uint8_t *in_src, uint64_t in_length_arg) {
	RETURN_VALUE_AFTER_ERROR(false);
}

bool FileAccessPack::file_exists(const String &in_name_arg) {
	return false;
}

void FileAccessPack::close() {
	f = Ref<FileAccess>();
}

FileAccessPack::FileAccessPack(const String &in_path, const PackedData::PackedFile &in_file, const Vector<uint8_t> &in_decryption_key) {
	path = in_path;
	pf = in_file;
	if (pf.bundle) {
		String simplified_path = in_path.simplify_path();
		String path_to_load = simplified_path;
#ifdef TOOLS_ENABLED
		if (!pf.salt.is_empty()) {
			path_to_load = pf.pack.get_base_dir().path_join((simplified_path + pf.salt).sha256_text());
		} else {
			path_to_load = pf.pack.get_base_dir().path_join(simplified_path.replace("res://", ""));
		}
#else
		if (!pf.salt.is_empty()) {
			path_to_load = "res://" + (simplified_path + pf.salt).sha256_text();
		}
#endif
		Error err = OK;
		f = FileAccess::open(path_to_load, FileAccess::READ | FileAccess::SKIP_PACK, &err);
		RETURN_IF_MSG(err != OK, vformat(R"(Can't open pack-referenced file "%s" from sparse pack "%s" due to error "%s".)", simplified_path, pf.pack, error_names[err]));
		off = 0; // For the sparse pack offset is always zero.
	} else {
		Error err = OK;
		f = FileAccess::open(pf.pack, FileAccess::READ, &err);
		RETURN_IF_MSG(err != OK, vformat(R"(Can't open pack-referenced file "%s" from pack "%s" due to error "%s".)", in_path, pf.pack, error_names[err]));
		f->seek(pf.offset);
		off = pf.offset;
	}

	if (pf.encrypted) {
		Ref<FileAccessEncrypted> fae;
		fae.instantiate();
		RETURN_IF_MSG(fae.is_null(), vformat(R"(Can't open encrypted pack-referenced file "%s" from pack "%s".)", in_path, pf.pack));

		Vector<uint8_t> key;
#ifdef TOOLS_ENABLED
		if (!in_decryption_key.is_empty()) {
			RETURN_IF_MSG(in_decryption_key.size() != 32, "Decryption key must be 256-bit.");
			constexpr uint8_t empty_key[32] = {};
			if (memcmp(script_encryption_key, empty_key, sizeof(empty_key)) == 0) {
				key = in_decryption_key;
			}
		} else
#endif
		{
			key.resize(32);
			memcpy(key.ptrw(), script_encryption_key, 32);
		}

		Error err = fae->open_and_parse(f, key, FileAccessEncrypted::MODE_READ, false);
		RETURN_IF_MSG(err != OK, vformat(R"(Can't open encrypted pack-referenced file "%s" from pack "%s" due to error "%s".)", in_path, pf.pack, error_names[err]));
		f = fae;
		off = 0;
	}
	pos = 0;
	eof = false;
}

//////////////////////////////////////////////////////////////////////////////////
// DIR ACCESS
//////////////////////////////////////////////////////////////////////////////////

Error DirAccessPack::list_dir_begin() {
	list_dirs.clear();
	list_files.clear();

	for (const KeyValue<String, PackedData::PackedDir *> &E : current->subdirs) {
		list_dirs.push_back(E.key);
	}

	for (const String &E : current->files) {
		list_files.push_back(E);
	}

	return OK;
}

String DirAccessPack::get_next() {
	if (list_dirs.size()) {
		cdir = true;
		String d = list_dirs.front()->get();
		list_dirs.pop_front();
		return d;
	} else if (list_files.size()) {
		cdir = false;
		String f = list_files.front()->get();
		list_files.pop_front();
		return f;
	} else {
		return String();
	}
}

bool DirAccessPack::current_is_dir() const {
	return cdir;
}

bool DirAccessPack::current_is_hidden() const {
	return false;
}

void DirAccessPack::list_dir_end() {
	list_dirs.clear();
	list_files.clear();
}

int DirAccessPack::get_drive_count() {
	return 0;
}

String DirAccessPack::get_drive(int in_drive) {
	return "";
}

PackedData::PackedDir *DirAccessPack::_find_dir(const String &in_dir_arg) {
	String nd = in_dir_arg.replace_char('\\', '/');

	// Special handling since simplify_path() will forbid it
	if (in_dir_arg == "..") {
		return current->parent;
	}

	bool absolute = false;
	if (nd.begins_with("res://")) {
		nd = nd.replace_first("res://", "");
		absolute = true;
	}

	nd = nd.simplify_path();

	if (nd.is_empty()) {
		nd = ".";
	}

	if (nd.begins_with("/")) {
		nd = nd.replace_first("/", "");
		absolute = true;
	}

	Vector<String> paths = nd.split("/");

	PackedData::PackedDir *pd;

	if (absolute) {
		pd = PackedData::get_singleton()->root;
	} else {
		pd = current;
	}

	for (int i = 0; i < paths.size(); i++) {
		const String &p = paths[i];
		if (p == ".") {
			continue;
		} else if (p == "..") {
			if (pd->parent) {
				pd = pd->parent;
			}
		} else if (pd->subdirs.has(p)) {
			pd = pd->subdirs[p];

		} else {
			return nullptr;
		}
	}

	return pd;
}

Error DirAccessPack::change_dir(String in_dir_arg) {
	PackedData::PackedDir *pd = _find_dir(in_dir_arg);
	if (pd) {
		current = pd;
		return OK;
	} else {
		return ERR_INVALID_PARAMETER;
	}
}

String DirAccessPack::get_current_dir(bool in_include_drive) const {
	PackedData::PackedDir *pd = current;
	String p = current->name;

	while (pd->parent) {
		pd = pd->parent;
		p = pd->name.path_join(p);
	}

	return "res://" + p;
}

bool DirAccessPack::file_exists(String in_file) {
	PackedData::PackedDir *pd = _find_dir(in_file.get_base_dir());
	if (!pd) {
		return false;
	}
	return pd->files.has(in_file.get_file());
}

bool DirAccessPack::dir_exists(String in_dir_arg) {
	return _find_dir(in_dir_arg) != nullptr;
}

Error DirAccessPack::make_dir(String in_dir_arg) {
	return ERR_UNAVAILABLE;
}

Error DirAccessPack::rename(String in_from, String in_to) {
	return ERR_UNAVAILABLE;
}

Error DirAccessPack::remove(String in_name_arg) {
	return ERR_UNAVAILABLE;
}

uint64_t DirAccessPack::get_space_left() {
	return 0;
}

String DirAccessPack::get_filesystem_type() const {
	return "PCK";
}

DirAccessPack::DirAccessPack() {
	current = PackedData::get_singleton()->root;
}
