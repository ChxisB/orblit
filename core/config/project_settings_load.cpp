/**************************************************************************/
/*  project_settings_load.cpp                                             */

#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/io/marshalls.h"
#include "core/variant/variant_parser.h"

Error ProjectSettings::_load_settings_binary(const String &in_path) {
	Error err;
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ, &err);
	if (err != OK) {
		return err;
	}

	uint8_t hdr[4] = {};
	f->get_buffer(hdr, 4);
	RETURN_VALUE_IF_MSG((hdr[0] != 'E' || hdr[1] != 'C' || hdr[2] != 'F' || hdr[3] != 'G'), ERR_FILE_CORRUPT, "Corrupted header in binary project.binary (not ECFG).");

	const uint32_t count = f->get_32();
	for (uint32_t i = 0; i < count; i++) {
		const String key = f->get_pascal_string();
		Vector<uint8_t> encoded;
		encoded.resize(f->get_32());
		f->get_buffer(encoded.ptrw(), encoded.size());
		Variant value;
		err = decode_variant(value, encoded.ptr(), encoded.size(), nullptr, true);
		CONTINUE_IF_MSG(err != OK, vformat("Error decoding property: '%s'.", key));
		set(key, value);
	}
	return OK;
}

Error ProjectSettings::_load_settings_text(const String &in_path) {
	Error err;
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ, &err);
	if (f.is_null()) {
		// Opening a missing file reports ERR_FILE_CANT_OPEN. Callers need to tell a
		// missing file from a broken one.
		return ERR_FILE_NOT_FOUND;
	}

	VariantParser::StreamFile stream;
	stream.f = f;

	String section;
	String error_text;
	int line = 0;
	while (true) {
		String assign;
		Variant value;
		VariantParser::Tag tag;
		err = VariantParser::parse_tag_assign_eof(&stream, line, error_text, tag, assign, value, nullptr, true);
		if (err == ERR_FILE_EOF) {
			last_save_time = FileAccess::get_modified_time(get_resource_path().path_join("project.orblit"));
			return OK;
		}
		RETURN_VALUE_IF_MSG(err != OK, err, vformat("Error parsing '%s' at line %d: %s File might be corrupted.", in_path, line, error_text));

		if (assign.is_empty()) {
			if (!tag.name.is_empty()) {
				section = tag.name;
			}
		} else if (section.is_empty() && assign == "config_version") {
			const int config_version = value;
			RETURN_VALUE_IF_MSG(config_version > CONFIG_VERSION, ERR_FILE_CANT_OPEN, vformat("Can't open project at '%s', its `config_version` (%d) is from a more recent and incompatible version of the engine. Expected config version: %d.", in_path, config_version, CONFIG_VERSION));
		} else {
			set(section.is_empty() ? assign : section + "/" + assign, value);
		}
	}
}

// The binary file of an exported project wins over the text file.
Error ProjectSettings::_load_settings_text_or_binary(const String &in_text_path, const String &in_bin_path) {
	Error err = _load_settings_binary(in_bin_path);
	if (err == OK) {
		return OK;
	}
	// A file that is there but cannot be loaded is worth reporting.
	if (err != ERR_FILE_NOT_FOUND) {
		PRINT_ERROR(vformat("Couldn't load file '%s', error code %d.", in_bin_path, err));
	}

	err = _load_settings_text(in_text_path);
	if (err != OK && err != ERR_FILE_NOT_FOUND) {
		PRINT_ERROR(vformat("Couldn't load file '%s', error code %d.", in_text_path, err));
	}
	return err;
}

Error ProjectSettings::load_custom(const String &in_path) {
	return in_path.ends_with(".binary") ? _load_settings_binary(in_path) : _load_settings_text(in_path);
}

ProjectSettings::ProjectSettings(const String &in_path) {
	if (load_custom(in_path) == OK) {
		resource_path = in_path.get_base_dir();
		project_loaded = true;
	}
}
