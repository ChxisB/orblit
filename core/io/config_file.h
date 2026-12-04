/**************************************************************************/
/*  config_file.h                                                         */

#pragma once

#include "core/containers/hash_map.h"
#include "core/io/file_access.h"
#include "core/object/ref_counted.h"
#include "core/variant/variant_parser.h"

class ConfigFile : public RefCounted {
	ORBLIT_CLASS(ConfigFile, RefCounted);

	HashMap<String, HashMap<String, Variant>> values;

	Error _internal_load(const String &in_path, Ref<FileAccess> in_file);
	Error _internal_save(Ref<FileAccess> in_file);

	Error _parse(const String &in_path, VariantParser::Stream *in_stream);

protected:
	static void register_members();

public:
	void set_value(const String &in_section, const String &in_key, const Variant &in_value);
	Variant get_value(const String &in_section, const String &in_key, const Variant &in_default = Variant()) const;

	bool has_section(const String &in_section) const;
	bool has_section_key(const String &in_section, const String &in_key) const;

	Vector<String> get_sections() const;
	Vector<String> get_section_keys(const String &in_section) const;

	void erase_section(const String &in_section);
	void erase_section_key(const String &in_section, const String &in_key);

	Error save(const String &in_path);
	Error load(const String &in_path);
	Error parse(const String &in_data_arg);

	String encode_to_text() const; // used by exporter

	void clear();

	Error load_encrypted(const String &in_path, const Vector<uint8_t> &in_key);
	Error load_encrypted_pass(const String &in_path, const String &in_pass);

	Error save_encrypted(const String &in_path, const Vector<uint8_t> &in_key);
	Error save_encrypted_pass(const String &in_path, const String &in_pass);
};
