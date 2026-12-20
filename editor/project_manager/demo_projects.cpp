/**************************************************************************/
/*  demo_projects.cpp                                                     */

#include "demo_projects.h"

#include "core/io/compression.h"
#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "editor/project_manager/demo_files.gen.h"

namespace {

// The settings go through the map, so the name the user typed stays.
Error add_settings(const String &in_text, ProjectSettings::CustomMap &out_settings) {
	Ref<ConfigFile> config;
	config.instantiate();
	const Error err = config->parse(in_text);
	RETURN_VALUE_IF(err != OK, err);
	for (const String &section : config->get_sections()) {
		if (section.is_empty()) {
			continue;
		}
		for (const String &key : config->get_section_keys(section)) {
			const String setting = section + "/" + key;
			if (!out_settings.has(setting)) {
				out_settings[setting] = config->get_value(section, key);
			}
		}
	}
	return OK;
}

Error write_file(const String &in_path, const Vector<uint8_t> &in_bytes) {
	DirAccess::make_dir_recursive_absolute(in_path.get_base_dir());
	Error err = OK;
	Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE, &err);
	RETURN_VALUE_IF(err != OK, err);
	file->store_buffer(in_bytes);
	return file->get_error();
}

Vector<uint8_t> unpack(const DemoFile &in_file) {
	Vector<uint8_t> bytes;
	bytes.resize(in_file.size);
	Compression::decompress(bytes.ptrw(), in_file.size, in_file.packed, in_file.packed_size, Compression::MODE_DEFLATE);
	return bytes;
}

} // namespace

Error DemoProjects::write(const String &in_id_arg, const String &in_dir_arg, ProjectSettings::CustomMap &out_settings) {
	const String prefix = in_id_arg + "/";
	Error err = ERR_DOES_NOT_EXIST;
	for (const DemoFile &file : demo_files) {
		const String path = String::utf8(file.path);
		if (!path.begins_with(prefix)) {
			continue;
		}
		const String inside = path.substr(prefix.length());
		const Vector<uint8_t> bytes = unpack(file);
		if (inside == "project.orblit") {
			err = add_settings(String::utf8(reinterpret_cast<const char *>(bytes.ptr()), bytes.size()), out_settings);
		} else {
			err = write_file(in_dir_arg.path_join(inside), bytes);
		}
		RETURN_VALUE_IF(err != OK, err);
	}
	return err;
}
