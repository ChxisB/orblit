/**************************************************************************/
/*  android_axml.cpp                                                      */

#include "android_axml.h"

#include "core/error/error_macros.h"
#include "core/io/marshalls.h"
#include "core/string/print_string.h"

namespace {

constexpr uint32_t CHUNK_STRING_POOL = 0x001C0001;
constexpr uint32_t CHUNK_START_TAG = 0x00100102;
constexpr uint32_t CHUNK_END_TAG = 0x00100103;
constexpr uint32_t POOL_UTF8_FLAG = 0x00000100;
constexpr uint32_t NO_INDEX = 0xFFFFFFFF;
constexpr uint32_t FILE_HEADER_SIZE = 8;
constexpr uint32_t CHUNK_HEADER_SIZE = 8;

// Field positions, counted from the first byte of the chunk that holds them.
constexpr uint32_t POOL_COUNT = 8;
constexpr uint32_t POOL_FLAGS = 16;
constexpr uint32_t POOL_STRINGS_START = 20;
constexpr uint32_t POOL_TABLE = 28;
constexpr uint32_t TAG_NAME = 20;
constexpr uint32_t TAG_ATTR_COUNT = 28;
constexpr uint32_t TAG_FIRST_ATTR = 36;

// Field positions inside one attribute record.
constexpr uint32_t ATTR_SIZE = 20;
constexpr uint32_t ATTR_NAME = 4;
constexpr uint32_t ATTR_VALUE = 8;
constexpr uint32_t ATTR_DATA = 16;

constexpr uint16_t TYPED_VALUE_STRING = 0x03;
constexpr const char *ANDROID_NAMESPACE = "http://schemas.android.com/apk/res/android";

enum class Field {
	PACKAGE,
	VERSION_CODE,
	VERSION_NAME,
	LEGACY_STORAGE,
	ALLOW_BACKUP,
	APP_CATEGORY,
	IS_GAME,
	FRAGILE_DATA,
	ORIENTATION,
	EXCLUDE_RECENTS,
	RESIZEABLE,
	AUTHORITIES,
	SMALL_SCREENS,
	NORMAL_SCREENS,
	LARGE_SCREENS,
	XLARGE_SCREENS,
};

struct Rule {
	const char *tag;
	const char *attribute;
	Field field;
};

const Rule RULES[] = {
	{ "manifest", "package", Field::PACKAGE },
	{ "manifest", "versionCode", Field::VERSION_CODE },
	{ "manifest", "versionName", Field::VERSION_NAME },
	{ "application", "requestLegacyExternalStorage", Field::LEGACY_STORAGE },
	{ "application", "allowBackup", Field::ALLOW_BACKUP },
	{ "application", "appCategory", Field::APP_CATEGORY },
	{ "application", "isGame", Field::IS_GAME },
	{ "application", "hasFragileUserData", Field::FRAGILE_DATA },
	{ "activity", "screenOrientation", Field::ORIENTATION },
	{ "activity", "excludeFromRecents", Field::EXCLUDE_RECENTS },
	{ "activity", "resizeableActivity", Field::RESIZEABLE },
	{ "provider", "authorities", Field::AUTHORITIES },
	{ "supports-screens", "smallScreens", Field::SMALL_SCREENS },
	{ "supports-screens", "normalScreens", Field::NORMAL_SCREENS },
	{ "supports-screens", "largeScreens", Field::LARGE_SCREENS },
	{ "supports-screens", "xlargeScreens", Field::XLARGE_SCREENS },
};

const Rule *find_rule(const String &in_tag, const String &in_attribute) {
	for (const Rule &rule : RULES) {
		if (in_tag == rule.tag && in_attribute == rule.attribute) {
			return &rule;
		}
	}
	return nullptr;
}

uint32_t all_bits(bool in_flag) {
	return in_flag ? 0xFFFFFFFF : 0;
}

void put_u8(Vector<uint8_t> &io_bytes, uint8_t in_value) {
	io_bytes.push_back(in_value);
}

void put_u16(Vector<uint8_t> &io_bytes, uint16_t in_value) {
	const int at = io_bytes.size();
	io_bytes.resize(at + 2);
	encode_uint16(in_value, io_bytes.ptrw() + at);
}

void put_u32(Vector<uint8_t> &io_bytes, uint32_t in_value) {
	const int at = io_bytes.size();
	io_bytes.resize(at + 4);
	encode_uint32(in_value, io_bytes.ptrw() + at);
}

void pad_to_four(Vector<uint8_t> &io_bytes) {
	while (io_bytes.size() % 4) {
		io_bytes.push_back(0);
	}
}

void splice_bytes(Vector<uint8_t> &io_bytes, uint32_t in_at, const Vector<uint8_t> &in_added) {
	const int old_size = io_bytes.size();
	io_bytes.resize(old_size + in_added.size());
	uint8_t *data = io_bytes.ptrw();
	memmove(data + in_at + in_added.size(), data + in_at, old_size - in_at);
	memcpy(data + in_at, in_added.ptr(), in_added.size());
}

struct StringAttribute {
	uint32_t name;
	uint32_t value;
};

class ManifestPatcher final {
	Vector<uint8_t> &bytes;
	const AndroidManifestPatch &patch;

	Vector<String> pool;
	Vector<uint8_t> pool_padding;
	uint32_t pool_start = 0;
	uint32_t pool_end = 0;
	uint32_t table_start = 0;
	bool has_pool = false;
	uint32_t namespace_index = 0;
	uint32_t name_attribute = 0;

	uint32_t read32(uint32_t in_at) const { return decode_uint32(bytes.ptr() + in_at); }
	bool chunk_fits(uint32_t in_start) const;
	String pool_string(uint32_t in_index) const;
	uint32_t intern(const String &in_text);

	AndroidAxmlStatus read_pool(uint32_t in_start, uint32_t in_size);
	AndroidAxmlStatus patch_start_tag(uint32_t in_start, uint32_t in_size);
	AndroidAxmlStatus add_elements(uint32_t in_start, uint32_t &out_added);
	AndroidAxmlStatus rebuild();

	void patch_attribute(const String &in_tag, uint32_t in_attr);
	void replace_pool_string(uint32_t in_index, const String &in_text);
	uint32_t data_word(Field in_field) const;

	void append_element(Vector<uint8_t> &out_bytes, uint32_t in_tag, const Vector<StringAttribute> &in_attributes) const;
	void append_features(Vector<uint8_t> &out_bytes);
	void append_permissions(Vector<uint8_t> &out_bytes);
	void append_metadata(Vector<uint8_t> &out_bytes);

public:
	ManifestPatcher(Vector<uint8_t> &io_bytes, const AndroidManifestPatch &in_patch) :
			bytes(io_bytes), patch(in_patch) {}

	AndroidAxmlStatus run();
};

bool ManifestPatcher::chunk_fits(uint32_t in_start) const {
	const uint64_t total = bytes.size();
	if (in_start + (uint64_t)CHUNK_HEADER_SIZE > total) {
		return false;
	}
	const uint32_t size = read32(in_start + 4);
	return size >= CHUNK_HEADER_SIZE && in_start + (uint64_t)size <= total;
}

String ManifestPatcher::pool_string(uint32_t in_index) const {
	return in_index < (uint32_t)pool.size() ? pool[in_index] : String();
}

uint32_t ManifestPatcher::intern(const String &in_text) {
	const int found = pool.find(in_text);
	if (found >= 0) {
		return found;
	}
	pool.push_back(in_text);
	return pool.size() - 1;
}

AndroidAxmlStatus ManifestPatcher::run() {
	uint32_t at = FILE_HEADER_SIZE;
	while (at < (uint32_t)bytes.size()) {
		if (!chunk_fits(at)) {
			return AndroidAxmlStatus::TRUNCATED;
		}
		const uint32_t type = read32(at);
		const uint32_t size = read32(at + 4);
		uint32_t added = 0;
		AndroidAxmlStatus status = AndroidAxmlStatus::OK;
		if (type == CHUNK_STRING_POOL) {
			status = read_pool(at, size);
		} else if (type == CHUNK_START_TAG) {
			status = patch_start_tag(at, size);
		} else if (type == CHUNK_END_TAG) {
			status = add_elements(at, added);
		}
		if (status != AndroidAxmlStatus::OK) {
			return status;
		}
		at += added + size;
	}
	return rebuild();
}

AndroidAxmlStatus ManifestPatcher::read_pool(uint32_t in_start, uint32_t in_size) {
	const uint32_t chunk_end = in_start + in_size;
	if (in_size < POOL_TABLE) {
		return AndroidAxmlStatus::TRUNCATED;
	}
	const uint32_t count = read32(in_start + POOL_COUNT);
	if (count > 0 && (read32(in_start + POOL_FLAGS) & POOL_UTF8_FLAG)) {
		return AndroidAxmlStatus::UTF8_POOL;
	}
	table_start = in_start + POOL_TABLE;
	const uint64_t data_start = table_start + 4ull * count;
	if (data_start > chunk_end) {
		return AndroidAxmlStatus::TRUNCATED;
	}

	pool.resize(count);
	uint32_t strings_end = data_start;
	for (uint32_t i = 0; i < count; i++) {
		const uint64_t at = data_start + read32(table_start + i * 4);
		if (at + 2 > chunk_end) {
			return AndroidAxmlStatus::TRUNCATED;
		}
		const uint32_t length = decode_uint16(bytes.ptr() + at);
		if (at + 2 + 2ull * length > chunk_end) {
			return AndroidAxmlStatus::TRUNCATED;
		}
		Vector<char32_t> chars;
		chars.resize(length + 1);
		for (uint32_t j = 0; j < length; j++) {
			chars.write[j] = decode_uint16(bytes.ptr() + at + 2 + 2 * j);
		}
		chars.write[length] = 0;
		pool.write[i] = String(chars.ptr());
		strings_end = MAX(strings_end, (uint32_t)(at + 2 + 2ull * length));
	}

	// The bytes between the last string and the end of the chunk are alignment padding.
	pool_padding = bytes.slice(strings_end, chunk_end);
	pool_start = in_start;
	pool_end = chunk_end;
	has_pool = true;
	return AndroidAxmlStatus::OK;
}

AndroidAxmlStatus ManifestPatcher::patch_start_tag(uint32_t in_start, uint32_t in_size) {
	const uint32_t attribute_count = decode_uint16(bytes.ptr() + in_start + TAG_ATTR_COUNT);
	if (TAG_FIRST_ATTR + (uint64_t)attribute_count * ATTR_SIZE > in_size) {
		return AndroidAxmlStatus::TRUNCATED;
	}
	const String tag = pool_string(read32(in_start + TAG_NAME));
	for (uint32_t i = 0; i < attribute_count; i++) {
		patch_attribute(tag, in_start + TAG_FIRST_ATTR + i * ATTR_SIZE);
	}
	return AndroidAxmlStatus::OK;
}

void ManifestPatcher::replace_pool_string(uint32_t in_index, const String &in_text) {
	// A reference value has no string slot to replace.
	if (in_index < (uint32_t)pool.size()) {
		pool.write[in_index] = in_text;
	}
}

uint32_t ManifestPatcher::data_word(Field in_field) const {
	switch (in_field) {
		case Field::VERSION_CODE:
			return patch.version_code;
		case Field::LEGACY_STORAGE:
			return all_bits(patch.legacy_external_storage);
		case Field::ALLOW_BACKUP:
			return patch.allow_backup;
		case Field::APP_CATEGORY:
			return patch.app_category_value;
		case Field::IS_GAME:
			return patch.is_game;
		case Field::FRAGILE_DATA:
			return patch.retain_data_on_uninstall;
		case Field::ORIENTATION:
			return patch.screen_orientation;
		case Field::EXCLUDE_RECENTS:
			return patch.exclude_from_recents;
		case Field::RESIZEABLE:
			return patch.resizeable;
		case Field::SMALL_SCREENS:
			return all_bits(patch.support_small);
		case Field::NORMAL_SCREENS:
			return all_bits(patch.support_normal);
		case Field::LARGE_SCREENS:
			return all_bits(patch.support_large);
		case Field::XLARGE_SCREENS:
			return all_bits(patch.support_xlarge);
		default:
			return 0;
	}
}

void ManifestPatcher::patch_attribute(const String &in_tag, uint32_t in_attr) {
	const Rule *rule = find_rule(in_tag, pool_string(read32(in_attr + ATTR_NAME)));
	if (!rule) {
		return;
	}
	const uint32_t value_index = read32(in_attr + ATTR_VALUE);
	switch (rule->field) {
		case Field::PACKAGE:
			replace_pool_string(value_index, patch.package_name);
			break;
		case Field::AUTHORITIES:
			replace_pool_string(value_index, patch.package_name + ".fileprovider");
			break;
		case Field::VERSION_NAME:
			if (value_index == NO_INDEX) {
				PRINT_WARNING("Version name in a resource, should be plain text");
			} else {
				replace_pool_string(value_index, patch.version_name);
			}
			break;
		default:
			encode_uint32(data_word(rule->field), bytes.ptrw() + in_attr + ATTR_DATA);
			break;
	}
}

void ManifestPatcher::append_element(Vector<uint8_t> &out_bytes, uint32_t in_tag, const Vector<StringAttribute> &in_attributes) const {
	const uint32_t start_size = TAG_FIRST_ATTR + ATTR_SIZE * in_attributes.size();
	put_u32(out_bytes, CHUNK_START_TAG); // type and header size in one word
	put_u32(out_bytes, start_size);
	put_u32(out_bytes, 0); // line number
	put_u32(out_bytes, NO_INDEX); // comment
	put_u32(out_bytes, NO_INDEX); // namespace
	put_u32(out_bytes, in_tag);
	put_u16(out_bytes, ATTR_SIZE); // attribute start, counted from the tag fields
	put_u16(out_bytes, ATTR_SIZE);
	put_u16(out_bytes, in_attributes.size());
	put_u16(out_bytes, 0); // id index
	put_u16(out_bytes, 0); // class index
	put_u16(out_bytes, 0); // style index
	for (const StringAttribute &attribute : in_attributes) {
		put_u32(out_bytes, namespace_index);
		put_u32(out_bytes, attribute.name);
		put_u32(out_bytes, attribute.value);
		put_u16(out_bytes, 8); // typed value size
		put_u8(out_bytes, 0);
		put_u8(out_bytes, TYPED_VALUE_STRING);
		put_u32(out_bytes, attribute.value);
	}
	put_u32(out_bytes, CHUNK_END_TAG);
	put_u32(out_bytes, 24);
	put_u32(out_bytes, 0);
	put_u32(out_bytes, NO_INDEX);
	put_u32(out_bytes, NO_INDEX);
	put_u32(out_bytes, in_tag);
}

void ManifestPatcher::append_features(Vector<uint8_t> &out_bytes) {
	const uint32_t tag = intern("uses-feature");
	const uint32_t required_attribute = intern("required");
	for (const AndroidManifestFeature &feature : patch.features) {
		print_line("Adding feature " + feature.name);
		Vector<StringAttribute> attributes;
		attributes.push_back({ name_attribute, intern(feature.name) });
		attributes.push_back({ required_attribute, intern(feature.required ? "true" : "false") });
		if (!feature.version.is_empty()) {
			const uint32_t version_attribute = intern("version");
			attributes.push_back({ version_attribute, intern(feature.version) });
		}
		append_element(out_bytes, tag, attributes);
	}
}

void ManifestPatcher::append_permissions(Vector<uint8_t> &out_bytes) {
	const uint32_t tag = intern("uses-permission");
	for (const String &permission : patch.permissions) {
		print_line("Adding permission " + permission);
		Vector<StringAttribute> attributes;
		attributes.push_back({ name_attribute, intern(permission) });
		append_element(out_bytes, tag, attributes);
	}
}

void ManifestPatcher::append_metadata(Vector<uint8_t> &out_bytes) {
	const uint32_t tag = intern("meta-data");
	const uint32_t value_attribute = intern("value");
	for (const MetadataInfo &entry : patch.metadata) {
		print_line("Adding application metadata " + entry.name);
		const uint32_t name = intern(entry.name);
		const uint32_t value = intern(entry.value);
		Vector<StringAttribute> attributes;
		attributes.push_back({ name_attribute, name });
		attributes.push_back({ value_attribute, value });
		append_element(out_bytes, tag, attributes);
	}
}

AndroidAxmlStatus ManifestPatcher::add_elements(uint32_t in_start, uint32_t &out_added) {
	const String tag = pool_string(read32(in_start + TAG_NAME));
	const bool is_manifest = tag == "manifest";
	if (!is_manifest && tag != "application") {
		return AndroidAxmlStatus::OK;
	}
	const int name_found = pool.find("name");
	if (name_found == -1) {
		return AndroidAxmlStatus::NO_NAME_ATTRIBUTE;
	}
	name_attribute = name_found;
	namespace_index = intern(ANDROID_NAMESPACE);

	Vector<uint8_t> elements;
	if (is_manifest) {
		append_features(elements);
		append_permissions(elements);
	} else {
		append_metadata(elements);
	}
	// The new elements go in front of the closing tag.
	splice_bytes(bytes, in_start, elements);
	out_added = elements.size();
	return AndroidAxmlStatus::OK;
}

AndroidAxmlStatus ManifestPatcher::rebuild() {
	if (!has_pool) {
		return AndroidAxmlStatus::TRUNCATED;
	}
	Vector<uint8_t> offsets;
	Vector<uint8_t> data;
	android_encode_utf16_pool(pool, offsets, data);

	Vector<uint8_t> out = bytes.slice(0, table_start);
	out.append_array(offsets);
	const uint32_t data_start = out.size();
	out.append_array(data);
	out.append_array(pool_padding);
	pad_to_four(out);
	const uint32_t new_pool_end = out.size();

	out.append_array(bytes.slice(pool_end));
	pad_to_four(out);

	uint8_t *raw = out.ptrw();
	encode_uint32(out.size(), raw + 4);
	encode_uint32(new_pool_end - pool_start, raw + pool_start + 4);
	encode_uint32(pool.size(), raw + pool_start + POOL_COUNT);
	encode_uint32(data_start - pool_start, raw + pool_start + POOL_STRINGS_START);
	bytes = out;
	return AndroidAxmlStatus::OK;
}

} // namespace

AndroidAxmlStatus android_patch_manifest(Vector<uint8_t> &io_manifest, const AndroidManifestPatch &in_patch) {
	return ManifestPatcher(io_manifest, in_patch).run();
}

void android_encode_utf16_pool(const Vector<String> &in_strings, Vector<uint8_t> &out_offsets, Vector<uint8_t> &out_data) {
	for (const String &text : in_strings) {
		put_u32(out_offsets, out_data.size());
		put_u16(out_data, text.length());
		for (int i = 0; i < text.length(); i++) {
			put_u16(out_data, text[i]);
		}
		put_u16(out_data, 0);
	}
}
