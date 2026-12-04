/**************************************************************************/
/*  binary_resource_rewrite.cpp                                           */

#include "core/io/binary_resource_rewrite.h"

#include "core/config/project_settings.h"
#include "core/error/error_macros.h"
#include "core/io/binary_resource_reader.h"
#include "core/io/binary_resource_wire.h"
#include "core/io/binary_resource_writer.h"
#include "core/io/dir_access.h"
#include "core/io/file_access_compressed.h"
#include "core/io/resource_saver.h"

namespace BinaryResourceRewrite {

namespace Wire = ::BinaryResourceWire;

namespace {

constexpr uint64_t COPY_CHUNK_SIZE = 64 * 1024;

// Smallest number of bytes one table entry occupies. A table that claims more
// entries than the rest of the file can hold is corrupt.
constexpr uint64_t MIN_STRING_ENTRY_SIZE = 4;
constexpr uint64_t MIN_EXTERNAL_ENTRY_SIZE = 8;
constexpr uint64_t MIN_EXTERNAL_ENTRY_WITH_UID_SIZE = 16;
constexpr uint64_t MIN_INTERNAL_ENTRY_SIZE = 12;

// A copy of a resource file that is patched on its way through. The copy is
// written beside the original and replaces it only once it is complete.
struct PatchedCopy {
	PatchedCopy(const String &in_path, const String &in_temp_suffix) :
			path(in_path), temp_path(in_path + in_temp_suffix) {}

	String path;
	String temp_path;
	Ref<FileAccess> source;
	Ref<FileAccess> target;
	Wire::Preamble preamble;

	// Opens the original and starts the copy. Prints every failure except a
	// file that is not a binary resource, which returns ERR_FILE_UNRECOGNIZED
	// quietly because callers probe files of any kind.
	Error open();
	// Takes the byte order from the original and passes it on to the copy.
	void copy_byte_order();
	// Files from before the table layout was settled cannot be patched in place.
	[[nodiscard]] bool is_too_old() const { return preamble.format < Wire::FORMAT_FIRST_REWRITABLE; }
	// Refuses a file from a newer engine. The partial copy is left where it is.
	[[nodiscard]] Error check_supported() const;
	// The patched file keeps the versions of the original, because its
	// contents are not converted.
	void write_versions_and_type();
	void copy_rest();
	// Abandons the copy and removes it from disk.
	void discard();
	// Closes the copy and puts it in place of the original.
	[[nodiscard]] Error replace_original();

private:
	Error create_compressed_target();
	Error create_plain_target();
};

Error PatchedCopy::open() {
	source = FileAccess::open(path, FileAccess::READ);
	RETURN_VALUE_IF_MSG(source.is_null(), ERR_CANT_OPEN, vformat("Cannot open file '%s'.", path));

	bool compressed = false;
	const Error stream_error = Wire::open_stream(source, compressed);
	if (stream_error == ERR_FILE_UNRECOGNIZED) {
		return stream_error;
	}
	RETURN_VALUE_IF_MSG(stream_error != OK, stream_error, vformat("Cannot open file '%s'.", path));
	return compressed ? create_compressed_target() : create_plain_target();
}

Error PatchedCopy::create_compressed_target() {
	Ref<FileAccessCompressed> compressor;
	compressor.instantiate();
	compressor->configure("RSCC");
	const Error err = compressor->open_internal(temp_path, FileAccess::WRITE);
	RETURN_VALUE_IF_MSG(err != OK, ERR_FILE_CORRUPT, vformat("Cannot create file '%s'.", temp_path));
	target = compressor;
	return OK;
}

Error PatchedCopy::create_plain_target() {
	target = FileAccess::open(temp_path, FileAccess::WRITE);
	RETURN_VALUE_IF_MSG(target.is_null(), ERR_CANT_CREATE, vformat("Cannot create file '%s'.", temp_path));
	const uint8_t magic[4] = { 'R', 'S', 'R', 'C' };
	target->store_buffer(magic, 4);
	return OK;
}

void PatchedCopy::copy_byte_order() {
	preamble = Wire::read_preamble(source);
	Wire::write_byte_order_words(target, preamble);
}

Error PatchedCopy::check_supported() const {
	if (!preamble.is_supported()) {
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_FILE_UNRECOGNIZED, preamble.unsupported_message(path));
	}
	return OK;
}

void PatchedCopy::write_versions_and_type() {
	Wire::write_version_words(target, preamble);
	Wire::copy_counted_string(source, target);
}

void PatchedCopy::copy_rest() {
	Vector<uint8_t> chunk;
	chunk.resize(COPY_CHUNK_SIZE);
	uint64_t count = 0;
	do {
		count = source->get_buffer(chunk.ptrw(), COPY_CHUNK_SIZE);
		if (count > 0) {
			target->store_buffer(chunk.ptr(), count);
		}
	} while (count == COPY_CHUNK_SIZE);
}

void PatchedCopy::discard() {
	// A compressed copy is written when it closes, so close it before removing it.
	target.unref();
	Ref<DirAccess> dir = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	dir->remove(temp_path);
}

Error PatchedCopy::replace_original() {
	RETURN_VALUE_IF(target->get_error() != OK, ERR_CANT_CREATE);
	source.unref();
	target.unref();
	Ref<DirAccess> dir = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	// The original is removed only when the copy exists, so a path the
	// directory access cannot see never costs the file.
	if (dir->file_exists(temp_path)) {
		dir->remove(path);
		dir->rename(temp_path, path);
	}
	return OK;
}

// Rewrites the external resource table of a file and moves everything after
// it by the change in size.
class DependencyRenamer {
public:
	DependencyRenamer(const String &in_path, const HashMap<String, String> &in_renames) :
			copy(in_path, ".depren"), renames(in_renames), base_dir(in_path.get_base_dir()) {}

	[[nodiscard]] Error run();

private:
	Error resave_old_file();
	Error check_table_fits(uint32_t in_count, uint64_t in_entry_size);
	void copy_header_fields();
	Error copy_string_table();
	Error rename_external_table();
	void rename_external_entry();
	Error shift_internal_table();

	PatchedCopy copy;
	const HashMap<String, String> &renames;
	String base_dir;
	Vector<char> scratch;
	bool uses_uids = false;
	// Where the metadata offset sits. The header before it is copied as it
	// was, so the position is the same in the original and in the copy.
	uint64_t metadata_offset_slot = 0;
	uint64_t saved_metadata_offset = 0;
	// How far the tables moved everything after them.
	int64_t size_change = 0;
};

Error DependencyRenamer::run() {
	Error err = copy.open();
	if (err == ERR_FILE_UNRECOGNIZED) {
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_FILE_UNRECOGNIZED, vformat("Unrecognized binary resource file '%s'.", copy.path));
	}
	RETURN_VALUE_IF(err != OK, err);

	copy.copy_byte_order();
	if (copy.is_too_old()) {
		copy.discard();
		PRINT_WARNING(vformat("This file is old, so it can't refactor dependencies, opening and resaving '%s'.", copy.path));
		return resave_old_file();
	}
	err = copy.check_supported();
	RETURN_VALUE_IF(err != OK, err);

	copy.write_versions_and_type();
	copy_header_fields();
	err = copy_string_table();
	RETURN_VALUE_IF(err != OK, err);
	err = rename_external_table();
	RETURN_VALUE_IF(err != OK, err);
	err = shift_internal_table();
	RETURN_VALUE_IF(err != OK, err);

	copy.copy_rest();
	copy.target->seek(metadata_offset_slot);
	copy.target->store_64(saved_metadata_offset + uint64_t(size_change));
	return copy.replace_original();
}

// Loads the file and saves it again, which renames its dependencies through the
// load options.
Error DependencyRenamer::resave_old_file() {
	Error err = OK;
	const Ref<FileAccess> file = FileAccess::open(copy.path, FileAccess::READ, &err);
	RETURN_VALUE_IF_MSG(err != OK, ERR_FILE_CANT_OPEN, vformat("Cannot open file '%s'.", copy.path));

	const String local_path = ProjectSettings::get_singleton()->localize_path(copy.path);
	BinaryLoadOptions options;
	options.remaps = renames;
	BinaryResourceReader reader(local_path, options);
	reader.open_for_load(file);
	err = reader.load();
	// A load that runs to the end reports OK, so only one cut short by the end
	// of the file gets past this check. Older releases behaved the same, which
	// means such files report corruption here.
	RETURN_VALUE_IF(err != ERR_FILE_EOF, ERR_FILE_CORRUPT);
	const Ref<Resource> resource = reader.get_resource();
	RETURN_VALUE_IF(resource.is_null(), ERR_FILE_CORRUPT);

	BinaryResourceWriter writer;
	return writer.save(local_path, resource, 0);
}

Error DependencyRenamer::check_table_fits(uint32_t in_count, uint64_t in_entry_size) {
	if (uint64_t(in_count) * in_entry_size > Wire::bytes_left(copy.source)) {
		copy.discard();
		RETURN_VALUE_AFTER_ERROR_MSG(ERR_FILE_CORRUPT, vformat("Table of '%s' is larger than the file.", copy.path));
	}
	return OK;
}

void DependencyRenamer::copy_header_fields() {
	const Ref<FileAccess> &source = copy.source;
	const Ref<FileAccess> &target = copy.target;

	metadata_offset_slot = source->get_position();
	saved_metadata_offset = source->get_64();
	target->store_64(0); // Patched once the new size is known.

	const uint32_t flags = source->get_32();
	uses_uids = flags & Wire::FLAG_UIDS;
	target->store_32(flags);
	target->store_64(source->get_64());
	if (flags & Wire::FLAG_HAS_SCRIPT_CLASS) {
		Wire::copy_counted_string(source, target);
	}
	for (int i = 0; i < Wire::RESERVED_HEADER_WORDS; i++) {
		source->get_32();
		target->store_32(0);
	}
}

Error DependencyRenamer::copy_string_table() {
	const uint32_t count = copy.source->get_32();
	copy.target->store_32(count);
	const Error err = check_table_fits(count, MIN_STRING_ENTRY_SIZE);
	RETURN_VALUE_IF(err != OK, err);
	for (uint32_t i = 0; i < count; i++) {
		Wire::copy_counted_string(copy.source, copy.target);
	}
	return OK;
}

Error DependencyRenamer::rename_external_table() {
	const uint32_t count = copy.source->get_32();
	copy.target->store_32(count);
	const Error err = check_table_fits(count, uses_uids ? MIN_EXTERNAL_ENTRY_WITH_UID_SIZE : MIN_EXTERNAL_ENTRY_SIZE);
	RETURN_VALUE_IF(err != OK, err);
	for (uint32_t i = 0; i < count; i++) {
		rename_external_entry();
	}
	return OK;
}

void DependencyRenamer::rename_external_entry() {
	const String type = Wire::read_counted_string(copy.source, scratch);
	String stored_path = Wire::read_counted_string(copy.source, scratch);
	if (uses_uids) {
		const ResourceUID::ID uid = ResourceUID::ID(copy.source->get_64());
		// A UID that is still known gives the current path. Otherwise the
		// stored path is the best guess.
		if (uid != ResourceUID::INVALID_ID && ResourceUID::get_singleton()->has_id(uid)) {
			stored_path = ResourceUID::get_singleton()->get_id_path(uid);
		}
	}

	const bool relative = !stored_path.begins_with("res://");
	String full_path = relative ? base_dir.path_join(stored_path).simplify_path() : stored_path;
	if (const String *renamed = renames.getptr(full_path)) {
		full_path = *renamed;
	}
	// A path that was relative stays relative to this file.
	const String written_path = relative ? base_dir.path_to_file(full_path) : full_path;

	Wire::write_counted_string(copy.target, type);
	Wire::write_counted_string(copy.target, written_path);
	if (uses_uids) {
		copy.target->store_64(uint64_t(ResourceSaver::get_resource_id_for_path(full_path)));
	}
}

// The internal table stores where each resource body starts. The external
// table above changed the size of everything before the bodies.
Error DependencyRenamer::shift_internal_table() {
	size_change = int64_t(copy.target->get_position()) - int64_t(copy.source->get_position());

	const uint32_t count = copy.source->get_32();
	copy.target->store_32(count);
	const Error err = check_table_fits(count, MIN_INTERNAL_ENTRY_SIZE);
	RETURN_VALUE_IF(err != OK, err);
	for (uint32_t i = 0; i < count; i++) {
		Wire::copy_counted_string(copy.source, copy.target);
		const uint64_t offset = copy.source->get_64();
		copy.target->store_64(offset + uint64_t(size_change));
	}
	return OK;
}

} // namespace

Error set_uid(const String &in_path, ResourceUID::ID in_uid) {
	PatchedCopy copy(in_path, ".uidren");
	Error err = copy.open();
	RETURN_VALUE_IF(err != OK, err);

	copy.copy_byte_order();
	if (copy.is_too_old()) {
		copy.discard();
		PRINT_WARNING(vformat("This file is old, so it does not support UIDs, opening and resaving '%s'.", in_path));
		return ERR_UNAVAILABLE;
	}
	err = copy.check_supported();
	RETURN_VALUE_IF(err != OK, err);

	copy.write_versions_and_type();
	copy.target->store_64(copy.source->get_64()); // Metadata offset.
	const uint32_t flags = copy.source->get_32() | Wire::FLAG_UIDS;
	copy.source->get_64(); // The UID that is being replaced.
	copy.target->store_32(flags);
	copy.target->store_64(uint64_t(in_uid));
	if (flags & Wire::FLAG_HAS_SCRIPT_CLASS) {
		Wire::copy_counted_string(copy.source, copy.target);
	}
	copy.copy_rest();
	return copy.replace_original();
}

Error rename_dependencies(const String &in_path, const HashMap<String, String> &in_map) {
	DependencyRenamer renamer(in_path, in_map);
	return renamer.run();
}

} // namespace BinaryResourceRewrite
