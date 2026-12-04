/**************************************************************************/
/*  file_access.cpp                                                       */

#include "file_access.h"

#include "core/config/project_settings.h"
#include "core/crypto/crypto_core.h"
#include "core/io/file_access_compressed.h"
#include "core/io/file_access_encrypted.h"
#include "core/io/file_access_pack.h"
#include "core/io/marshalls.h"
#include "core/io/resource_uid.h"
#include "core/object/class_registry.h"
#include "core/os/os.h"
#include "core/os/time.h"

Ref<FileAccess> FileAccess::create(AccessType in_access) {
	RETURN_VALUE_IF_BAD_INDEX(in_access, ACCESS_MAX, nullptr);
	RETURN_VALUE_IF_NULL(create_func[in_access], nullptr);

	Ref<FileAccess> ret = create_func[in_access]();
	ret->_set_access_type(in_access);
	return ret;
}

bool FileAccess::exists(const String &in_name_arg) {
	if (PackedData::get_singleton() && !PackedData::get_singleton()->is_disabled() && PackedData::get_singleton()->has_path(in_name_arg)) {
		return true;
	}

	// Using file_exists because it's faster than trying to open the file.
	Ref<FileAccess> ret = create_for_path(in_name_arg);
	return ret->file_exists(in_name_arg);
}

void FileAccess::_set_access_type(AccessType in_access) {
	_access_type = in_access;
}

Ref<FileAccess> FileAccess::create_for_path(const String &in_path) {
	Ref<FileAccess> ret;
	if (in_path.begins_with("res://") || in_path.begins_with("uid://")) {
		ret = create(ACCESS_RESOURCES);
	} else if (in_path.begins_with("user://")) {
		ret = create(ACCESS_USERDATA);
	} else if (in_path.begins_with("pipe://")) {
		ret = create(ACCESS_PIPE);
	} else {
		ret = create(ACCESS_FILESYSTEM);
	}

	return ret;
}

Ref<FileAccess> FileAccess::create_temp(ModeFlags in_mode_flags, const String &in_prefix, const String &in_extension, bool in_keep, Error *out_error_arg) {
	const String ERROR_COMMON_PREFIX = "Error while creating temporary file";

	if (!in_prefix.is_empty() && !in_prefix.is_valid_filename()) {
		*out_error_arg = ERR_FILE_BAD_PATH;
		RETURN_VALUE_AFTER_ERROR_MSG(Ref<FileAccess>(), vformat(R"(%s: "%s" is not a valid prefix.)", ERROR_COMMON_PREFIX, in_prefix));
	}

	if (!in_extension.is_empty() && !in_extension.is_valid_filename()) {
		*out_error_arg = ERR_FILE_BAD_PATH;
		RETURN_VALUE_AFTER_ERROR_MSG(Ref<FileAccess>(), vformat(R"(%s: "%s" is not a valid extension.)", ERROR_COMMON_PREFIX, in_extension));
	}

	const String TEMP_DIR = OS::get_singleton()->get_temp_path();
	String extension = in_extension.trim_prefix(".");

	uint32_t suffix_i = 0;
	String path;
	while (true) {
		String datetime = Time::get_singleton()->get_datetime_string_from_system().remove_chars("-T:");
		datetime += itos(Time::get_singleton()->get_ticks_usec());
		String suffix = datetime + (suffix_i > 0 ? itos(suffix_i) : "");
		path = TEMP_DIR.path_join((in_prefix.is_empty() ? "" : in_prefix + "-") + suffix + (extension.is_empty() ? "" : "." + extension));
		if (!DirAccess::exists(path)) {
			break;
		}
		suffix_i += 1;
	}

	Error err;
	{
		// Create file first with WRITE mode.
		// Otherwise, it would fail to open with a READ mode.
		Ref<FileAccess> ret = FileAccess::open(path, FileAccess::ModeFlags::WRITE, &err);
		if (err != OK) {
			*out_error_arg = err;
			RETURN_VALUE_AFTER_ERROR_MSG(Ref<FileAccess>(), vformat(R"(%s: could not create "%s".)", ERROR_COMMON_PREFIX, path));
		}
		ret->flush();
	}

	// Open then the temp file with the correct mode flag.
	Ref<FileAccess> ret = FileAccess::open(path, in_mode_flags, &err);
	if (err != OK) {
		*out_error_arg = err;
		RETURN_VALUE_AFTER_ERROR_MSG(Ref<FileAccess>(), vformat(R"(%s: could not open "%s".)", ERROR_COMMON_PREFIX, path));
	}
	if (ret.is_valid()) {
		ret->_is_temp_file = true;
		ret->_temp_keep_after_use = in_keep;
		ret->_temp_path = ret->get_path_absolute();
	}

	*out_error_arg = OK;
	return ret;
}

Ref<FileAccess> FileAccess::_create_temp(ModeFlags in_mode_flags, const String &in_prefix, const String &in_extension, bool in_keep) {
	return create_temp(in_mode_flags, in_prefix, in_extension, in_keep, &last_file_open_error);
}

void FileAccess::_delete_temp() {
	if (!_is_temp_file || _temp_keep_after_use) {
		return;
	}

	if (!FileAccess::exists(_temp_path)) {
		return;
	}

	DirAccess::remove_absolute(_temp_path);
}

Error FileAccess::reopen(const String &in_path, int in_mode_flags) {
	return open_internal(in_path, in_mode_flags);
}

Ref<FileAccess> FileAccess::open(const String &in_path, int in_mode_flags, Error *out_error_arg) {
	//try packed data first

	Ref<FileAccess> ret;
	if (!(in_mode_flags & WRITE) && !(in_mode_flags & SKIP_PACK) && PackedData::get_singleton() && !PackedData::get_singleton()->is_disabled()) {
		ret = PackedData::get_singleton()->try_open_path(in_path);
		if (ret.is_valid()) {
			if (out_error_arg) {
				*out_error_arg = OK;
			}
			return ret;
		}
	}

	ret = create_for_path(in_path);
	Error err = ret->open_internal(in_path, in_mode_flags & ~SKIP_PACK);

	if (out_error_arg) {
		*out_error_arg = err;
	}
	if (err != OK) {
		ret.unref();
	}

	return ret;
}

Ref<FileAccess> FileAccess::_open(const String &in_path, ModeFlags in_mode_flags) {
	Error err = OK;
	Ref<FileAccess> fa = open(in_path, in_mode_flags, &err);
	last_file_open_error = err;
	if (err) {
		return Ref<FileAccess>();
	}
	return fa;
}

Ref<FileAccess> FileAccess::open_encrypted(const String &in_path, ModeFlags in_mode_flags, const Vector<uint8_t> &in_key, const Vector<uint8_t> &in_iv_arg) {
	Ref<FileAccess> fa = _open(in_path, in_mode_flags);
	if (fa.is_null()) {
		return fa;
	}

	Ref<FileAccessEncrypted> fae;
	fae.instantiate();
	Error err = fae->open_and_parse(fa, in_key, (in_mode_flags == WRITE) ? FileAccessEncrypted::MODE_WRITE_AES256 : FileAccessEncrypted::MODE_READ, true, in_iv_arg);
	last_file_open_error = err;
	if (err) {
		return Ref<FileAccess>();
	}
	return fae;
}

Ref<FileAccess> FileAccess::open_encrypted_pass(const String &in_path, ModeFlags in_mode_flags, const String &in_pass) {
	Ref<FileAccess> fa = _open(in_path, in_mode_flags);
	if (fa.is_null()) {
		return fa;
	}

	Ref<FileAccessEncrypted> fae;
	fae.instantiate();
	Error err = fae->open_and_parse_password(fa, in_pass, (in_mode_flags == WRITE) ? FileAccessEncrypted::MODE_WRITE_AES256 : FileAccessEncrypted::MODE_READ);
	last_file_open_error = err;
	if (err) {
		return Ref<FileAccess>();
	}
	return fae;
}

Ref<FileAccess> FileAccess::open_compressed(const String &in_path, ModeFlags in_mode_flags, CompressionMode in_compress_mode) {
	Ref<FileAccessCompressed> fac;
	fac.instantiate();
	fac->configure("GCPF", (Compression::Mode)in_compress_mode);
	Error err = fac->open_internal(in_path, in_mode_flags);
	last_file_open_error = err;
	if (err) {
		return Ref<FileAccess>();
	}

	return fac;
}

Error FileAccess::get_open_error() {
	return last_file_open_error;
}

FileAccess::CreateFunc FileAccess::get_create_func(AccessType in_access) {
	return create_func[in_access];
}

FileAccess::AccessType FileAccess::get_access_type() const {
	return _access_type;
}

String FileAccess::fix_path(const String &in_path) const {
	// Helper used by file accesses that use a single filesystem.

	String out_path_arg = in_path.replace_char('\\', '/');

	switch (_access_type) {
		case ACCESS_RESOURCES: {
			if (ProjectSettings::get_singleton()) {
				if (out_path_arg.begins_with("uid://")) {
					ResourceUID::ID uid = ResourceUID::get_singleton()->text_to_id(out_path_arg);
					if (ResourceUID::get_singleton()->has_id(uid)) {
						out_path_arg = ResourceUID::get_singleton()->get_id_path(uid);
					} else {
						out_path_arg.clear();
					}
				}

				if (out_path_arg.begins_with("res://")) {
					String resource_path = ProjectSettings::get_singleton()->get_resource_path();
					if (!resource_path.is_empty()) {
						return out_path_arg.replace("res:/", resource_path);
					}
					return out_path_arg.replace("res://", "");
				}
			}

		} break;
		case ACCESS_USERDATA: {
			if (out_path_arg.begins_with("user://")) {
				String data_dir = OS::get_singleton()->get_user_data_dir();
				if (!data_dir.is_empty()) {
					return out_path_arg.replace("user:/", data_dir);
				}
				return out_path_arg.replace("user://", "");
			}

		} break;
		case ACCESS_PIPE: {
			return out_path_arg;
		} break;
		case ACCESS_FILESYSTEM: {
			return out_path_arg;
		} break;
		case ACCESS_MAX:
			break; // Can't happen, but silences warning
	}

	return out_path_arg;
}

/* these are all implemented for ease of porting, then can later be optimized */
uint8_t FileAccess::get_8() const {
	uint8_t data = 0;
	get_buffer(&data, sizeof(uint8_t));

	return data;
}

uint16_t FileAccess::get_16() const {
	uint16_t data = 0;
	get_buffer(reinterpret_cast<uint8_t *>(&data), sizeof(uint16_t));

	if (big_endian) {
		data = BSWAP16(data);
	}

	return data;
}

uint32_t FileAccess::get_32() const {
	uint32_t data = 0;
	get_buffer(reinterpret_cast<uint8_t *>(&data), sizeof(uint32_t));

	if (big_endian) {
		data = BSWAP32(data);
	}

	return data;
}

uint64_t FileAccess::get_64() const {
	uint64_t data = 0;
	get_buffer(reinterpret_cast<uint8_t *>(&data), sizeof(uint64_t));

	if (big_endian) {
		data = BSWAP64(data);
	}

	return data;
}

float FileAccess::get_half() const {
	return Math::half_to_float(get_16());
}

float FileAccess::get_float() const {
	MarshallFloat m;
	m.i = get_32();
	return m.f;
}

real_t FileAccess::get_real() const {
	if (real_is_double) {
		return get_double();
	} else {
		return get_float();
	}
}

Variant FileAccess::get_var(bool in_allow_objects) const {
	uint32_t len = get_32();
	Vector<uint8_t> buff = get_buffer(len);
	RETURN_VALUE_IF((uint32_t)buff.size() != len, Variant());

	const uint8_t *r = buff.ptr();

	Variant v;
	Error err = decode_variant(v, &r[0], len, nullptr, in_allow_objects);
	RETURN_VALUE_IF_MSG(err != OK, Variant(), "Error when trying to encode Variant.");

	return v;
}

double FileAccess::get_double() const {
	MarshallDouble m;
	m.l = get_64();
	return m.d;
}

String FileAccess::get_token() const {
	CharString token;

	uint8_t c = get_8();

	while (!eof_reached()) {
		if (c <= ' ') {
			if (token.length()) {
				break;
			}
		} else {
			token += char(c);
		}
		c = get_8();
	}

	return String::utf8(token.get_data());
}

class CharBuffer {
	Vector<char> vector;
	char stack_buffer[256];

	char *buffer = nullptr;
	int64_t capacity = 0;
	int64_t written = 0;

	bool grow() {
		if (vector.resize(Math::next_power_of_2((uint64_t)1 + (uint64_t)written)) != OK) {
			return false;
		}

		if (buffer == stack_buffer) { // first chunk?

			for (int64_t i = 0; i < written; i++) {
				vector.write[i] = stack_buffer[i];
			}
		}

		buffer = vector.ptrw();
		capacity = vector.size();
		RETURN_VALUE_IF(written >= capacity, false);

		return true;
	}

public:
	_FORCE_INLINE_ CharBuffer() :
			buffer(stack_buffer),
			capacity(std_size(stack_buffer)) {
	}

	_FORCE_INLINE_ void push_back(char in_char) {
		if (written >= capacity) {
			RETURN_IF(!grow());
		}

		buffer[written++] = in_char;
	}

	_FORCE_INLINE_ const char *get_data() const {
		return buffer;
	}
};

String FileAccess::get_line() const {
	CharBuffer line;

	uint8_t c = get_8();

	while (!eof_reached()) {
		if (c == '\r' || c == '\n' || c == '\0' || get_error() != OK) {
			if (c == '\r') {
				// Check for Windows-style EOL.
				const uint64_t prev_pos = get_position() - 1;
				if (unlikely(get_8() != '\n')) {
					// HACK: We can't simply check the next value in a vacuum, so we risk triggering
					//  an EOL false-positive in the unlikely event that this `\r` was the final
					//  value of the file. Unilaterally work around by re-reading the *previous*
					//  byte (the starting `\r`) to ensure `get_error()` returns `OK`.
					const_cast<FileAccess *>(this)->seek(prev_pos);
					get_8();
				}
			}
			line.push_back(0);
			return String::utf8(line.get_data());
		} else {
			line.push_back(char(c));
		}

		c = get_8();
	}
	line.push_back(0);
	return String::utf8(line.get_data());
}

Vector<String> FileAccess::get_csv_line(const String &in_delim) const {
	RETURN_VALUE_IF_MSG(in_delim.length() != 1, Vector<String>(), "Only single character delimiters are supported to parse CSV lines.");
	RETURN_VALUE_IF_MSG(in_delim[0] == '"', Vector<String>(), "The double quotation mark character (\") is not supported as a delimiter for CSV lines.");

	String line;

	// CSV can support entries with line breaks as long as they are enclosed
	// in double quotes. So our "line" might be more than a single line in the
	// text file.
	int qc = 0;
	do {
		if (eof_reached()) {
			break;
		}
		line += get_line() + "\n";
		qc = 0;
		for (int i = 0; i < line.length(); i++) {
			if (line[i] == '"') {
				qc++;
			}
		}
	} while (qc % 2);

	// Remove the extraneous newline we've added above.
	line = line.substr(0, line.length() - 1);

	Vector<String> strings;

	bool in_quote = false;
	String current;
	for (int i = 0; i < line.length(); i++) {
		char32_t c = line[i];
		// A delimiter ends the current entry, unless it's in a quoted string.
		if (!in_quote && c == in_delim[0]) {
			strings.push_back(current);
			current = String();
		} else if (c == '"') {
			// Doubled quotes are escapes for intentional quotes in the string.
			if (line[i + 1] == '"' && in_quote) {
				current += '"';
				i++;
			} else {
				in_quote = !in_quote;
			}
		} else {
			current += c;
		}
	}

	if (in_quote) {
		PRINT_WARNING(vformat("Reached end of file before closing '\"' in CSV file '%s'.", get_path()));
	}

	strings.push_back(current);

	return strings;
}

String FileAccess::get_as_text() const {
	uint64_t original_pos = get_position();
	const_cast<FileAccess *>(this)->seek(0);

	String text = get_as_utf8_string();

	const_cast<FileAccess *>(this)->seek(original_pos);

	return text;
}

Vector<uint8_t> FileAccess::get_buffer(int64_t in_length_arg) const {
	Vector<uint8_t> data;

	RETURN_VALUE_IF_MSG(in_length_arg < 0, data, "Length of buffer cannot be smaller than 0.");
	if (in_length_arg == 0) {
		return data;
	}

	data.reserve_exact(in_length_arg);
	Error err = data.resize(in_length_arg);
	RETURN_VALUE_IF_MSG(err != OK, data, vformat("Can't resize data to %d elements.", in_length_arg));

	uint8_t *w = data.ptrw();
	int64_t len = get_buffer(w, in_length_arg);

	if (len < in_length_arg) {
		data.resize(len);
	}

	return data;
}

String FileAccess::get_as_utf8_string() const {
	Vector<uint8_t> sourcef;
	uint64_t len = get_length();
	sourcef.resize(len + 1);

	uint8_t *w = sourcef.ptrw();
	uint64_t r = get_buffer(w, len);
	RETURN_VALUE_IF(r != len, String());
	w[len] = 0;

	String s;
	s.append_utf8((const char *)w, len);
	return s;
}

bool FileAccess::store_8(uint8_t in_dest) {
	return store_buffer(&in_dest, sizeof(uint8_t));
}

bool FileAccess::store_16(uint16_t in_dest) {
	if (big_endian) {
		in_dest = BSWAP16(in_dest);
	}

	return store_buffer(reinterpret_cast<uint8_t *>(&in_dest), sizeof(uint16_t));
}

bool FileAccess::store_32(uint32_t in_dest) {
	if (big_endian) {
		in_dest = BSWAP32(in_dest);
	}

	return store_buffer(reinterpret_cast<uint8_t *>(&in_dest), sizeof(uint32_t));
}

bool FileAccess::store_64(uint64_t in_dest) {
	if (big_endian) {
		in_dest = BSWAP64(in_dest);
	}

	return store_buffer(reinterpret_cast<uint8_t *>(&in_dest), sizeof(uint64_t));
}

bool FileAccess::store_real(real_t in_real) {
	if constexpr (sizeof(real_t) == 4) {
		return store_float(in_real);
	} else {
		return store_double(in_real);
	}
}

bool FileAccess::store_half(float in_dest) {
	return store_16(Math::make_half_float(in_dest));
}

bool FileAccess::store_float(float in_dest) {
	MarshallFloat m;
	m.f = in_dest;
	return store_32(m.i);
}

bool FileAccess::store_double(double in_dest) {
	MarshallDouble m;
	m.d = in_dest;
	return store_64(m.l);
}

uint64_t FileAccess::get_modified_time(const String &in_file) {
	if (PackedData::get_singleton() && !PackedData::get_singleton()->is_disabled() && (PackedData::get_singleton()->has_path(in_file) || PackedData::get_singleton()->has_directory(in_file))) {
		return 0;
	}

	Ref<FileAccess> fa = create_for_path(in_file);
	RETURN_VALUE_IF_MSG(fa.is_null(), 0, vformat("Cannot create FileAccess for path '%s'.", in_file));

	return fa->_get_modified_time(in_file);
}

uint64_t FileAccess::get_access_time(const String &in_file) {
	if (PackedData::get_singleton() && !PackedData::get_singleton()->is_disabled() && (PackedData::get_singleton()->has_path(in_file) || PackedData::get_singleton()->has_directory(in_file))) {
		return 0;
	}

	Ref<FileAccess> fa = create_for_path(in_file);
	RETURN_VALUE_IF_MSG(fa.is_null(), 0, "Cannot create FileAccess for path '" + in_file + "'.");

	return fa->_get_access_time(in_file);
}

int64_t FileAccess::get_size(const String &in_file) {
	if (PackedData::get_singleton() && !PackedData::get_singleton()->is_disabled() && (PackedData::get_singleton()->has_path(in_file) || PackedData::get_singleton()->has_directory(in_file))) {
		return PackedData::get_singleton()->get_size(in_file);
	}

	Ref<FileAccess> fa = create_for_path(in_file);
	RETURN_VALUE_IF_MSG(fa.is_null(), -1, "Cannot create FileAccess for path '" + in_file + "'.");

	return fa->_get_size(in_file);
}

BitField<FileAccess::UnixPermissionFlags> FileAccess::get_unix_permissions(const String &in_file) {
	if (PackedData::get_singleton() && !PackedData::get_singleton()->is_disabled() && (PackedData::get_singleton()->has_path(in_file) || PackedData::get_singleton()->has_directory(in_file))) {
		return 0;
	}

	Ref<FileAccess> fa = create_for_path(in_file);
	RETURN_VALUE_IF_MSG(fa.is_null(), 0, vformat("Cannot create FileAccess for path '%s'.", in_file));

	return fa->_get_unix_permissions(in_file);
}

Error FileAccess::set_unix_permissions(const String &in_file, BitField<FileAccess::UnixPermissionFlags> in_permissions) {
	if (PackedData::get_singleton() && !PackedData::get_singleton()->is_disabled() && (PackedData::get_singleton()->has_path(in_file) || PackedData::get_singleton()->has_directory(in_file))) {
		return ERR_UNAVAILABLE;
	}

	Ref<FileAccess> fa = create_for_path(in_file);
	RETURN_VALUE_IF_MSG(fa.is_null(), ERR_CANT_CREATE, vformat("Cannot create FileAccess for path '%s'.", in_file));

	Error err = fa->_set_unix_permissions(in_file, in_permissions);
	return err;
}

bool FileAccess::get_hidden_attribute(const String &in_file) {
	if (PackedData::get_singleton() && !PackedData::get_singleton()->is_disabled() && (PackedData::get_singleton()->has_path(in_file) || PackedData::get_singleton()->has_directory(in_file))) {
		return false;
	}

	Ref<FileAccess> fa = create_for_path(in_file);
	RETURN_VALUE_IF_MSG(fa.is_null(), false, vformat("Cannot create FileAccess for path '%s'.", in_file));

	return fa->_get_hidden_attribute(in_file);
}

Error FileAccess::set_hidden_attribute(const String &in_file, bool in_hidden) {
	if (PackedData::get_singleton() && !PackedData::get_singleton()->is_disabled() && (PackedData::get_singleton()->has_path(in_file) || PackedData::get_singleton()->has_directory(in_file))) {
		return ERR_UNAVAILABLE;
	}

	Ref<FileAccess> fa = create_for_path(in_file);
	RETURN_VALUE_IF_MSG(fa.is_null(), ERR_CANT_CREATE, vformat("Cannot create FileAccess for path '%s'.", in_file));

	Error err = fa->_set_hidden_attribute(in_file, in_hidden);
	return err;
}

bool FileAccess::get_read_only_attribute(const String &in_file) {
	if (PackedData::get_singleton() && !PackedData::get_singleton()->is_disabled() && (PackedData::get_singleton()->has_path(in_file) || PackedData::get_singleton()->has_directory(in_file))) {
		return false;
	}

	Ref<FileAccess> fa = create_for_path(in_file);
	RETURN_VALUE_IF_MSG(fa.is_null(), false, vformat("Cannot create FileAccess for path '%s'.", in_file));

	return fa->_get_read_only_attribute(in_file);
}

Error FileAccess::set_read_only_attribute(const String &in_file, bool in_ro) {
	if (PackedData::get_singleton() && !PackedData::get_singleton()->is_disabled() && (PackedData::get_singleton()->has_path(in_file) || PackedData::get_singleton()->has_directory(in_file))) {
		return ERR_UNAVAILABLE;
	}

	Ref<FileAccess> fa = create_for_path(in_file);
	RETURN_VALUE_IF_MSG(fa.is_null(), ERR_CANT_CREATE, vformat("Cannot create FileAccess for path '%s'.", in_file));

	Error err = fa->_set_read_only_attribute(in_file, in_ro);
	return err;
}

PackedByteArray FileAccess::get_extended_attribute(const String &in_file, const String &in_attribute_name) {
	if (PackedData::get_singleton() && !PackedData::get_singleton()->is_disabled() && (PackedData::get_singleton()->has_path(in_file) || PackedData::get_singleton()->has_directory(in_file))) {
		return PackedByteArray();
	}

	Ref<FileAccess> fa = create_for_path(in_file);
	RETURN_VALUE_IF_MSG(fa.is_null(), PackedByteArray(), vformat("Cannot create FileAccess for path '%s'.", in_file));

	return fa->_get_extended_attribute(in_file, in_attribute_name);
}

String FileAccess::get_extended_attribute_string(const String &in_file, const String &in_attribute_name) {
	if (PackedData::get_singleton() && !PackedData::get_singleton()->is_disabled() && (PackedData::get_singleton()->has_path(in_file) || PackedData::get_singleton()->has_directory(in_file))) {
		return String();
	}

	Ref<FileAccess> fa = create_for_path(in_file);
	RETURN_VALUE_IF_MSG(fa.is_null(), String(), vformat("Cannot create FileAccess for path '%s'.", in_file));

	PackedByteArray data = fa->_get_extended_attribute(in_file, in_attribute_name);
	if (data.is_empty()) {
		return String();
	}
	return String::utf8((const char *)data.ptr(), data.size());
}

Error FileAccess::set_extended_attribute(const String &in_file, const String &in_attribute_name, const PackedByteArray &in_data_arg) {
	if (PackedData::get_singleton() && !PackedData::get_singleton()->is_disabled() && (PackedData::get_singleton()->has_path(in_file) || PackedData::get_singleton()->has_directory(in_file))) {
		return ERR_UNAVAILABLE;
	}

	Ref<FileAccess> fa = create_for_path(in_file);
	RETURN_VALUE_IF_MSG(fa.is_null(), ERR_CANT_CREATE, vformat("Cannot create FileAccess for path '%s'.", in_file));

	return fa->_set_extended_attribute(in_file, in_attribute_name, in_data_arg);
}

Error FileAccess::set_extended_attribute_string(const String &in_file, const String &in_attribute_name, const String &in_data_arg) {
	if (PackedData::get_singleton() && !PackedData::get_singleton()->is_disabled() && (PackedData::get_singleton()->has_path(in_file) || PackedData::get_singleton()->has_directory(in_file))) {
		return ERR_UNAVAILABLE;
	}

	Ref<FileAccess> fa = create_for_path(in_file);
	RETURN_VALUE_IF_MSG(fa.is_null(), ERR_CANT_CREATE, vformat("Cannot create FileAccess for path '%s'.", in_file));

	PackedByteArray data;
	CharString cs = in_data_arg.utf8();
	data.resize(cs.size());
	if (cs.size() > 0) {
		memcpy(data.ptrw(), cs.get_data(), cs.size());
	}

	return fa->_set_extended_attribute(in_file, in_attribute_name, data);
}

Error FileAccess::remove_extended_attribute(const String &in_file, const String &in_attribute_name) {
	if (PackedData::get_singleton() && !PackedData::get_singleton()->is_disabled() && (PackedData::get_singleton()->has_path(in_file) || PackedData::get_singleton()->has_directory(in_file))) {
		return ERR_UNAVAILABLE;
	}

	Ref<FileAccess> fa = create_for_path(in_file);
	RETURN_VALUE_IF_MSG(fa.is_null(), ERR_CANT_CREATE, vformat("Cannot create FileAccess for path '%s'.", in_file));

	return fa->_remove_extended_attribute(in_file, in_attribute_name);
}

PackedStringArray FileAccess::get_extended_attributes_list(const String &in_file) {
	if (PackedData::get_singleton() && !PackedData::get_singleton()->is_disabled() && (PackedData::get_singleton()->has_path(in_file) || PackedData::get_singleton()->has_directory(in_file))) {
		return PackedStringArray();
	}

	Ref<FileAccess> fa = create_for_path(in_file);
	RETURN_VALUE_IF_MSG(fa.is_null(), PackedStringArray(), vformat("Cannot create FileAccess for path '%s'.", in_file));

	return fa->_get_extended_attributes_list(in_file);
}

bool FileAccess::store_string(const String &in_string_arg) {
	if (in_string_arg.length() == 0) {
		return true;
	}

	CharString cs = in_string_arg.utf8();
	return store_buffer((uint8_t *)&cs[0], cs.length());
}

bool FileAccess::store_pascal_string(const String &in_string_arg) {
	CharString cs = in_string_arg.utf8();
	return store_32(cs.length()) && store_buffer((uint8_t *)&cs[0], cs.length());
}

String FileAccess::get_pascal_string() {
	uint32_t sl = get_32();
	CharString cs;
	cs.resize_uninitialized(sl + 1);
	get_buffer((uint8_t *)cs.ptr(), sl);
	cs[sl] = 0;

	return String::utf8(cs.ptr(), sl);
}

bool FileAccess::store_line(const String &in_line) {
	return store_string(in_line) && store_8('\n');
}

bool FileAccess::store_csv_line(const Vector<String> &in_values_arg, const String &in_delim) {
	RETURN_VALUE_IF(in_delim.length() != 1, false);

	String line = "";
	int size = in_values_arg.size();
	for (int i = 0; i < size; ++i) {
		String value = in_values_arg[i];

		if (value.contains_char('"') || value.contains(in_delim) || value.contains_char('\n')) {
			value = "\"" + value.replace("\"", "\"\"") + "\"";
		}
		if (i < size - 1) {
			value += in_delim;
		}

		line += value;
	}

	return store_line(line);
}

bool FileAccess::store_buffer(const Vector<uint8_t> &in_buffer_arg) {
	uint64_t len = in_buffer_arg.size();
	if (len == 0) {
		return true;
	}

	const uint8_t *r = in_buffer_arg.ptr();

	return store_buffer(r, len);
}

bool FileAccess::store_buffer(const uint8_t *in_src, uint64_t in_length_arg) {
	RETURN_VALUE_IF(!in_src && in_length_arg > 0, false);
	for (uint64_t i = 0; i < in_length_arg; i++) {
		if (unlikely(!store_8(in_src[i]))) {
			return false;
		}
	}
	return true;
}

bool FileAccess::store_var(const Variant &in_var_arg, bool in_full_objects) {
	int len;
	Error err = encode_variant(in_var_arg, nullptr, len, in_full_objects);
	RETURN_VALUE_IF_MSG(err != OK, false, "Error when trying to encode Variant.");

	Vector<uint8_t> buff;
	buff.resize(len);

	uint8_t *w = buff.ptrw();
	err = encode_variant(in_var_arg, &w[0], len, in_full_objects);
	RETURN_VALUE_IF_MSG(err != OK, false, "Error when trying to encode Variant.");

	return store_32(uint32_t(len)) && store_buffer(buff);
}

Vector<uint8_t> FileAccess::get_file_as_bytes(const String &in_path, Error *out_error_arg) {
	Ref<FileAccess> f = FileAccess::open(in_path, READ, out_error_arg);
	if (f.is_null()) {
		if (out_error_arg) { // if error requested, do not throw error
			return Vector<uint8_t>();
		}
		RETURN_VALUE_AFTER_ERROR_MSG(Vector<uint8_t>(), vformat("Can't open file from path '%s'.", String(in_path)));
	}
	Vector<uint8_t> data;
	data.reserve_exact(f->get_length());
	data.resize(f->get_length());
	f->get_buffer(data.ptrw(), data.size());
	return data;
}

String FileAccess::get_file_as_string(const String &in_path, Error *out_error_arg) {
	Error err;
	Vector<uint8_t> array = get_file_as_bytes(in_path, &err);
	if (out_error_arg) {
		*out_error_arg = err;
	}
	if (err != OK) {
		if (out_error_arg) {
			return String();
		}
		RETURN_VALUE_AFTER_ERROR_MSG(String(), vformat("Can't get file as string from path '%s'.", String(in_path)));
	}

	String ret;
	ret.append_utf8((const char *)array.ptr(), array.size());
	return ret;
}

String FileAccess::get_md5(const String &in_file) {
	Ref<FileAccess> f = FileAccess::open(in_file, READ);
	if (f.is_null()) {
		return String();
	}

	CryptoCore::MD5Context ctx;
	ctx.start();

	unsigned char step[32768];

	while (true) {
		uint64_t br = f->get_buffer(step, 32768);
		if (br > 0) {
			ctx.update(step, br);
		}
		if (br < 4096) {
			break;
		}
	}

	unsigned char hash[16];
	ctx.finish(hash);

	return String::md5(hash);
}

String FileAccess::get_multiple_md5(const Vector<String> &in_file) {
	CryptoCore::MD5Context ctx;
	ctx.start();

	for (int i = 0; i < in_file.size(); i++) {
		Ref<FileAccess> f = FileAccess::open(in_file[i], READ);
		CONTINUE_IF(f.is_null());

		unsigned char step[32768];

		while (true) {
			uint64_t br = f->get_buffer(step, 32768);
			if (br > 0) {
				ctx.update(step, br);
			}
			if (br < 4096) {
				break;
			}
		}
	}

	unsigned char hash[16];
	ctx.finish(hash);

	return String::md5(hash);
}

String FileAccess::get_sha256(const String &in_file) {
	Ref<FileAccess> f = FileAccess::open(in_file, READ);
	if (f.is_null()) {
		return String();
	}

	CryptoCore::SHA256Context ctx;
	ctx.start();

	unsigned char step[32768];

	while (true) {
		uint64_t br = f->get_buffer(step, 32768);
		if (br > 0) {
			ctx.update(step, br);
		}
		if (br < 4096) {
			break;
		}
	}

	unsigned char hash[32];
	ctx.finish(hash);

	return String::hex_encode_buffer(hash, 32);
}

void FileAccess::register_members() {
	ClassRegistry::bind_static_method("FileAccess", D_METHOD("open", "path", "flags"), &FileAccess::_open);
	ClassRegistry::bind_static_method("FileAccess", D_METHOD("open_encrypted", "path", "mode_flags", "key", "iv"), &FileAccess::open_encrypted, DEFVAL(Vector<uint8_t>()));
	ClassRegistry::bind_static_method("FileAccess", D_METHOD("open_encrypted_with_pass", "path", "mode_flags", "pass"), &FileAccess::open_encrypted_pass);
	ClassRegistry::bind_static_method("FileAccess", D_METHOD("open_compressed", "path", "mode_flags", "compression_mode"), &FileAccess::open_compressed, DEFVAL(0));
	ClassRegistry::bind_static_method("FileAccess", D_METHOD("get_open_error"), &FileAccess::get_open_error);
	ClassRegistry::bind_static_method("FileAccess", D_METHOD("create_temp", "mode_flags", "prefix", "extension", "keep"), &FileAccess::_create_temp, DEFVAL(""), DEFVAL(""), DEFVAL(false));

	ClassRegistry::bind_static_method("FileAccess", D_METHOD("get_file_as_bytes", "path"), &FileAccess::_get_file_as_bytes);
	ClassRegistry::bind_static_method("FileAccess", D_METHOD("get_file_as_string", "path"), &FileAccess::_get_file_as_string);

	ClassRegistry::bind_method(D_METHOD("resize", "length"), &FileAccess::resize);
	ClassRegistry::bind_method(D_METHOD("flush"), &FileAccess::flush);
	ClassRegistry::bind_method(D_METHOD("get_path"), &FileAccess::get_path);
	ClassRegistry::bind_method(D_METHOD("get_path_absolute"), &FileAccess::get_path_absolute);
	ClassRegistry::bind_method(D_METHOD("is_open"), &FileAccess::is_open);
	ClassRegistry::bind_method(D_METHOD("seek", "position"), &FileAccess::seek);
	ClassRegistry::bind_method(D_METHOD("seek_end", "position"), &FileAccess::seek_end, DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("get_position"), &FileAccess::get_position);
	ClassRegistry::bind_method(D_METHOD("get_length"), &FileAccess::get_length);
	ClassRegistry::bind_method(D_METHOD("eof_reached"), &FileAccess::eof_reached);
	ClassRegistry::bind_method(D_METHOD("get_8"), &FileAccess::get_8);
	ClassRegistry::bind_method(D_METHOD("get_16"), &FileAccess::get_16);
	ClassRegistry::bind_method(D_METHOD("get_32"), &FileAccess::get_32);
	ClassRegistry::bind_method(D_METHOD("get_64"), &FileAccess::get_64);
	ClassRegistry::bind_method(D_METHOD("get_half"), &FileAccess::get_half);
	ClassRegistry::bind_method(D_METHOD("get_float"), &FileAccess::get_float);
	ClassRegistry::bind_method(D_METHOD("get_double"), &FileAccess::get_double);
	ClassRegistry::bind_method(D_METHOD("get_real"), &FileAccess::get_real);
	ClassRegistry::bind_method(D_METHOD("get_buffer", "length"), (Vector<uint8_t> (FileAccess::*)(int64_t) const) & FileAccess::get_buffer);
	ClassRegistry::bind_method(D_METHOD("get_line"), &FileAccess::get_line);
	ClassRegistry::bind_method(D_METHOD("get_csv_line", "delim"), &FileAccess::get_csv_line, DEFVAL(","));
	ClassRegistry::bind_method(D_METHOD("get_as_text"), &FileAccess::get_as_text);
	ClassRegistry::bind_static_method("FileAccess", D_METHOD("get_md5", "path"), &FileAccess::get_md5);
	ClassRegistry::bind_static_method("FileAccess", D_METHOD("get_sha256", "path"), &FileAccess::get_sha256);
	ClassRegistry::bind_method(D_METHOD("is_big_endian"), &FileAccess::is_big_endian);
	ClassRegistry::bind_method(D_METHOD("set_big_endian", "big_endian"), &FileAccess::set_big_endian);
	ClassRegistry::bind_method(D_METHOD("get_error"), &FileAccess::get_error);
	ClassRegistry::bind_method(D_METHOD("get_var", "allow_objects"), &FileAccess::get_var, DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("store_8", "value"), &FileAccess::store_8);
	ClassRegistry::bind_method(D_METHOD("store_16", "value"), &FileAccess::store_16);
	ClassRegistry::bind_method(D_METHOD("store_32", "value"), &FileAccess::store_32);
	ClassRegistry::bind_method(D_METHOD("store_64", "value"), &FileAccess::store_64);
	ClassRegistry::bind_method(D_METHOD("store_half", "value"), &FileAccess::store_half);
	ClassRegistry::bind_method(D_METHOD("store_float", "value"), &FileAccess::store_float);
	ClassRegistry::bind_method(D_METHOD("store_double", "value"), &FileAccess::store_double);
	ClassRegistry::bind_method(D_METHOD("store_real", "value"), &FileAccess::store_real);
	ClassRegistry::bind_method(D_METHOD("store_buffer", "buffer"), (bool (FileAccess::*)(const Vector<uint8_t> &))&FileAccess::store_buffer);
	ClassRegistry::bind_method(D_METHOD("store_line", "line"), &FileAccess::store_line);
	ClassRegistry::bind_method(D_METHOD("store_csv_line", "values", "delim"), &FileAccess::store_csv_line, DEFVAL(","));
	ClassRegistry::bind_method(D_METHOD("store_string", "string"), &FileAccess::store_string);
	ClassRegistry::bind_method(D_METHOD("store_var", "value", "full_objects"), &FileAccess::store_var, DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("store_pascal_string", "string"), &FileAccess::store_pascal_string);
	ClassRegistry::bind_method(D_METHOD("get_pascal_string"), &FileAccess::get_pascal_string);

	ClassRegistry::bind_method(D_METHOD("close"), &FileAccess::close);

	ClassRegistry::bind_static_method("FileAccess", D_METHOD("file_exists", "path"), &FileAccess::exists);
	ClassRegistry::bind_static_method("FileAccess", D_METHOD("get_modified_time", "file"), &FileAccess::get_modified_time);
	ClassRegistry::bind_static_method("FileAccess", D_METHOD("get_access_time", "file"), &FileAccess::get_access_time);
	ClassRegistry::bind_static_method("FileAccess", D_METHOD("get_size", "file"), &FileAccess::get_size);

	ClassRegistry::bind_static_method("FileAccess", D_METHOD("get_unix_permissions", "file"), &FileAccess::get_unix_permissions);
	ClassRegistry::bind_static_method("FileAccess", D_METHOD("set_unix_permissions", "file", "permissions"), &FileAccess::set_unix_permissions);

	ClassRegistry::bind_static_method("FileAccess", D_METHOD("get_hidden_attribute", "file"), &FileAccess::get_hidden_attribute);
	ClassRegistry::bind_static_method("FileAccess", D_METHOD("set_hidden_attribute", "file", "hidden"), &FileAccess::set_hidden_attribute);
	ClassRegistry::bind_static_method("FileAccess", D_METHOD("set_read_only_attribute", "file", "ro"), &FileAccess::set_read_only_attribute);
	ClassRegistry::bind_static_method("FileAccess", D_METHOD("get_read_only_attribute", "file"), &FileAccess::get_read_only_attribute);

	ClassRegistry::bind_static_method("FileAccess", D_METHOD("get_extended_attribute", "file", "attribute_name"), &FileAccess::get_extended_attribute);
	ClassRegistry::bind_static_method("FileAccess", D_METHOD("get_extended_attribute_string", "file", "attribute_name"), &FileAccess::get_extended_attribute_string);
	ClassRegistry::bind_static_method("FileAccess", D_METHOD("set_extended_attribute", "file", "attribute_name", "data"), &FileAccess::set_extended_attribute);
	ClassRegistry::bind_static_method("FileAccess", D_METHOD("set_extended_attribute_string", "file", "attribute_name", "data"), &FileAccess::set_extended_attribute_string);
	ClassRegistry::bind_static_method("FileAccess", D_METHOD("remove_extended_attribute", "file", "attribute_name"), &FileAccess::remove_extended_attribute);
	ClassRegistry::bind_static_method("FileAccess", D_METHOD("get_extended_attributes_list", "file"), &FileAccess::get_extended_attributes_list);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "big_endian"), "set_big_endian", "is_big_endian");

	BIND_ENUM_VALUE(READ);
	BIND_ENUM_VALUE(WRITE);
	BIND_ENUM_VALUE(READ_WRITE);
	BIND_ENUM_VALUE(WRITE_READ);

	BIND_ENUM_VALUE(COMPRESSION_FASTLZ);
	BIND_ENUM_VALUE(COMPRESSION_DEFLATE);
	BIND_ENUM_VALUE(COMPRESSION_ZSTD);
	BIND_ENUM_VALUE(COMPRESSION_GZIP);
	BIND_ENUM_VALUE(COMPRESSION_BROTLI);

	BIND_FLAG_VALUE(UNIX_READ_OWNER);
	BIND_FLAG_VALUE(UNIX_WRITE_OWNER);
	BIND_FLAG_VALUE(UNIX_EXECUTE_OWNER);
	BIND_FLAG_VALUE(UNIX_READ_GROUP);
	BIND_FLAG_VALUE(UNIX_WRITE_GROUP);
	BIND_FLAG_VALUE(UNIX_EXECUTE_GROUP);
	BIND_FLAG_VALUE(UNIX_READ_OTHER);
	BIND_FLAG_VALUE(UNIX_WRITE_OTHER);
	BIND_FLAG_VALUE(UNIX_EXECUTE_OTHER);
	BIND_FLAG_VALUE(UNIX_SET_USER_ID);
	BIND_FLAG_VALUE(UNIX_SET_GROUP_ID);
	BIND_FLAG_VALUE(UNIX_RESTRICTED_DELETE);
}

FileAccess::~FileAccess() {
	_delete_temp();
}
