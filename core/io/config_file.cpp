/**************************************************************************/
/*  config_file.cpp                                                       */

#include "config_file.h"

#include "core/io/file_access_encrypted.h"
#include "core/object/class_registry.h"
#include "core/string/string_builder.h"
#include "core/variant/variant_parser.h"

void ConfigFile::set_value(const String &in_section, const String &in_key, const Variant &in_value) {
	if (in_value.get_type() == Variant::NIL) { // Erase key.
		if (!values.has(in_section)) {
			return;
		}

		values[in_section].erase(in_key);
		if (values[in_section].is_empty()) {
			values.erase(in_section);
		}
	} else {
		if (!values.has(in_section)) {
			// Insert section-less keys at the beginning.
			values.insert(in_section, HashMap<String, Variant>(), in_section.is_empty());
		}

		values[in_section][in_key] = in_value;
	}
}

Variant ConfigFile::get_value(const String &in_section, const String &in_key, const Variant &in_default) const {
	if (!values.has(in_section) || !values[in_section].has(in_key)) {
		RETURN_VALUE_IF_MSG(in_default.get_type() == Variant::NIL, Variant(),
				vformat("Couldn't find the given section \"%s\" and key \"%s\", and no default was given.", in_section, in_key));
		return in_default;
	}

	return values[in_section][in_key];
}

bool ConfigFile::has_section(const String &in_section) const {
	return values.has(in_section);
}

bool ConfigFile::has_section_key(const String &in_section, const String &in_key) const {
	if (!values.has(in_section)) {
		return false;
	}
	return values[in_section].has(in_key);
}

Vector<String> ConfigFile::get_sections() const {
	Vector<String> sections;
	sections.resize(values.size());

	int i = 0;
	String *sections_write = sections.ptrw();
	for (const KeyValue<String, HashMap<String, Variant>> &E : values) {
		sections_write[i++] = E.key;
	}

	return sections;
}

Vector<String> ConfigFile::get_section_keys(const String &in_section) const {
	Vector<String> keys;
	RETURN_VALUE_IF_MSG(!values.has(in_section), keys, vformat("Cannot get keys from nonexistent section \"%s\".", in_section));

	const HashMap<String, Variant> &keys_map = values[in_section];
	keys.resize(keys_map.size());

	int i = 0;
	String *keys_write = keys.ptrw();
	for (const KeyValue<String, Variant> &E : keys_map) {
		keys_write[i++] = E.key;
	}

	return keys;
}

void ConfigFile::erase_section(const String &in_section) {
	RETURN_IF_MSG(!values.has(in_section), vformat("Cannot erase nonexistent section \"%s\".", in_section));
	values.erase(in_section);
}

void ConfigFile::erase_section_key(const String &in_section, const String &in_key) {
	RETURN_IF_MSG(!values.has(in_section), vformat("Cannot erase key \"%s\" from nonexistent section \"%s\".", in_key, in_section));
	RETURN_IF_MSG(!values[in_section].has(in_key), vformat("Cannot erase nonexistent key \"%s\" from section \"%s\".", in_key, in_section));

	values[in_section].erase(in_key);
	if (values[in_section].is_empty()) {
		values.erase(in_section);
	}
}

String ConfigFile::encode_to_text() const {
	StringBuilder sb;
	bool first = true;
	for (const KeyValue<String, HashMap<String, Variant>> &E : values) {
		if (first) {
			first = false;
		} else {
			sb.append("\n");
		}
		if (!E.key.is_empty()) {
			sb.append("[" + E.key + "]\n\n");
		}

		for (const KeyValue<String, Variant> &F : E.value) {
			String vstr;
			VariantWriter::write_to_string(F.value, vstr, true);
			sb.append(F.key.property_name_encode() + "=" + vstr + "\n");
		}
	}
	return sb.as_string();
}

Error ConfigFile::save(const String &in_path) {
	Error err;
	Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE, &err);

	if (err) {
		return err;
	}

	return _internal_save(file);
}

Error ConfigFile::save_encrypted(const String &in_path, const Vector<uint8_t> &in_key) {
	Error err;
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::WRITE, &err);

	if (err) {
		return err;
	}

	Ref<FileAccessEncrypted> fae;
	fae.instantiate();
	err = fae->open_and_parse(f, in_key, FileAccessEncrypted::MODE_WRITE_AES256);
	if (err) {
		return err;
	}
	return _internal_save(fae);
}

Error ConfigFile::save_encrypted_pass(const String &in_path, const String &in_pass) {
	Error err;
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::WRITE, &err);

	if (err) {
		return err;
	}

	Ref<FileAccessEncrypted> fae;
	fae.instantiate();
	err = fae->open_and_parse_password(f, in_pass, FileAccessEncrypted::MODE_WRITE_AES256);
	if (err) {
		return err;
	}

	return _internal_save(fae);
}

Error ConfigFile::_internal_save(Ref<FileAccess> in_file) {
	bool first = true;
	for (const KeyValue<String, HashMap<String, Variant>> &E : values) {
		if (first) {
			first = false;
		} else {
			in_file->store_string("\n");
		}
		if (!E.key.is_empty()) {
			in_file->store_string("[" + E.key.replace("]", "\\]") + "]\n\n");
		}

		for (const KeyValue<String, Variant> &F : E.value) {
			String vstr;
			VariantWriter::write_to_string(F.value, vstr, true);
			in_file->store_string(F.key.property_name_encode() + "=" + vstr + "\n");
		}
	}

	return OK;
}

Error ConfigFile::load(const String &in_path) {
	Error err;
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ, &err);

	if (f.is_null()) {
		return err;
	}

	return _internal_load(in_path, f);
}

Error ConfigFile::load_encrypted(const String &in_path, const Vector<uint8_t> &in_key) {
	Error err;
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ, &err);

	if (err) {
		return err;
	}

	Ref<FileAccessEncrypted> fae;
	fae.instantiate();
	err = fae->open_and_parse(f, in_key, FileAccessEncrypted::MODE_READ);
	if (err) {
		return err;
	}
	return _internal_load(in_path, fae);
}

Error ConfigFile::load_encrypted_pass(const String &in_path, const String &in_pass) {
	Error err;
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ, &err);

	if (err) {
		return err;
	}

	Ref<FileAccessEncrypted> fae;
	fae.instantiate();
	err = fae->open_and_parse_password(f, in_pass, FileAccessEncrypted::MODE_READ);
	if (err) {
		return err;
	}

	return _internal_load(in_path, fae);
}

Error ConfigFile::_internal_load(const String &in_path, Ref<FileAccess> in_file) {
	VariantParser::StreamFile stream;
	stream.f = in_file;

	Error err = _parse(in_path, &stream);

	return err;
}

Error ConfigFile::parse(const String &in_data_arg) {
	VariantParser::StreamString stream;
	stream.s = in_data_arg;
	return _parse("<string>", &stream);
}

Error ConfigFile::_parse(const String &in_path, VariantParser::Stream *in_stream) {
	String assign;
	Variant value;
	VariantParser::Tag next_tag;

	int lines = 0;
	String error_text;

	String section;

	while (true) {
		assign = Variant();
		next_tag.fields.clear();
		next_tag.name = String();

		Error err = VariantParser::parse_tag_assign_eof(in_stream, lines, error_text, next_tag, assign, value, nullptr, true);
		if (err == ERR_FILE_EOF) {
			return OK;
		} else if (err != OK) {
			PRINT_ERROR(vformat("ConfigFile parse error at %s:%d: %s.", in_path, lines, error_text));
			return err;
		}

		if (!assign.is_empty()) {
			set_value(section, assign, value);
		} else if (!next_tag.name.is_empty()) {
			section = next_tag.name.replace("\\]", "]");
		}
	}

	return OK;
}

void ConfigFile::clear() {
	values.clear();
}

void ConfigFile::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_value", "section", "key", "value"), &ConfigFile::set_value);
	ClassRegistry::bind_method(D_METHOD("get_value", "section", "key", "default"), &ConfigFile::get_value, DEFVAL(Variant()));

	ClassRegistry::bind_method(D_METHOD("has_section", "section"), &ConfigFile::has_section);
	ClassRegistry::bind_method(D_METHOD("has_section_key", "section", "key"), &ConfigFile::has_section_key);

	ClassRegistry::bind_method(D_METHOD("get_sections"), &ConfigFile::get_sections);
	ClassRegistry::bind_method(D_METHOD("get_section_keys", "section"), &ConfigFile::get_section_keys);

	ClassRegistry::bind_method(D_METHOD("erase_section", "section"), &ConfigFile::erase_section);
	ClassRegistry::bind_method(D_METHOD("erase_section_key", "section", "key"), &ConfigFile::erase_section_key);

	ClassRegistry::bind_method(D_METHOD("load", "path"), &ConfigFile::load);
	ClassRegistry::bind_method(D_METHOD("parse", "data"), &ConfigFile::parse);
	ClassRegistry::bind_method(D_METHOD("save", "path"), &ConfigFile::save);

	ClassRegistry::bind_method(D_METHOD("encode_to_text"), &ConfigFile::encode_to_text);

	BIND_METHOD_ERR_RETURN_DOC("load", ERR_FILE_CANT_OPEN);

	ClassRegistry::bind_method(D_METHOD("load_encrypted", "path", "key"), &ConfigFile::load_encrypted);
	ClassRegistry::bind_method(D_METHOD("load_encrypted_pass", "path", "password"), &ConfigFile::load_encrypted_pass);

	ClassRegistry::bind_method(D_METHOD("save_encrypted", "path", "key"), &ConfigFile::save_encrypted);
	ClassRegistry::bind_method(D_METHOD("save_encrypted_pass", "path", "password"), &ConfigFile::save_encrypted_pass);

	ClassRegistry::bind_method(D_METHOD("clear"), &ConfigFile::clear);
}
