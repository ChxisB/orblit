/**************************************************************************/
/*  macos_debug_symbols.cpp                                               */

#include "macos_debug_symbols.h"

#include "macos_zip_entry.h"

namespace {

struct MacOSSymbolCopy {
	EditorExportPlatform &platform;
	Ref<DirAccess> dir;
	String app_name;
	String binary_name; // What the symbols are called in the template.
};

void _macos_warn_symbols(const MacOSSymbolCopy &in_copy, const String &in_message) {
	in_copy.platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_WARNING, TTR("Export"), in_message);
}

// Makes the target folder and enters the source one.
Error _macos_open_symbol_folder(const MacOSSymbolCopy &in_copy, const String &in_path, const Ref<DirAccess> &in_source, const String &in_source_path) {
	if (!in_copy.dir->dir_exists(in_path)) {
		const Error err = in_copy.dir->make_dir(in_path);
		if (err != OK) {
			_macos_warn_symbols(in_copy, vformat(TTR("Cannot create directory \"%s\"."), in_path));
			return err;
		}
	}

	const Error err = in_source->change_dir(in_source_path);
	if (err != OK) {
		_macos_warn_symbols(in_copy, vformat(TTR("Cannot change current directory to \"%s\"."), in_source_path));
	}
	return err;
}

Error _macos_copy_symbol_folder(const MacOSSymbolCopy &in_copy, const String &in_path, const String &in_source_path) {
	const Ref<DirAccess> source = DirAccess::create_for_path(in_source_path);
	Error err = _macos_open_symbol_folder(in_copy, in_path, source, in_source_path);
	if (err != OK) {
		return err;
	}

	List<String> dirs;
	source->list_dir_begin();
	for (String n = source->get_next(); !n.is_empty(); n = source->get_next()) {
		if (n == "." || n == "..") {
			continue;
		}
		if (source->current_is_dir()) {
			dirs.push_back(n);
			continue;
		}
		const String rel_path = n.replace(in_copy.binary_name, in_copy.app_name);
		if (!n.is_relative_path()) {
			// Ends the listing. `err` is always OK here, so nothing is said.
			source->list_dir_end();
			if (err != OK) {
				_macos_warn_symbols(in_copy, vformat(TTR("\"%s\" is not a relative path."), n));
				return err;
			}
		}
		print_verbose("ADDING: " + rel_path);

		err = in_copy.dir->copy(source->get_current_dir().path_join(n), in_path.path_join(rel_path));
		if (err != OK) {
			source->list_dir_end();
			_macos_warn_symbols(in_copy, vformat(TTR("Failed to copy file \"%s\"."), n));
			return err;
		}
	}
	source->list_dir_end();

	for (const String &rel_path : dirs) {
		err = _macos_copy_symbol_folder(in_copy, in_path.path_join(rel_path), in_source_path.path_join(rel_path));
		if (err != OK) {
			return err;
		}
	}
	return OK;
}

void _macos_write_symbol_file(const MacOSSymbolCopy &in_copy, const String &in_file, const Vector<uint8_t> &in_data) {
	Error err = in_copy.dir->make_dir_recursive(in_file.get_base_dir());
	if (err != OK) {
		_macos_warn_symbols(in_copy, vformat(TTR("Could not create directory \"%s\"."), in_file.get_base_dir()));
		return;
	}
	const Ref<FileAccess> f = FileAccess::open(in_file, FileAccess::WRITE);
	if (f.is_valid()) {
		f->store_buffer(in_data.ptr(), in_data.size());
	} else {
		_macos_warn_symbols(in_copy, vformat(TTR("Could not open \"%s\"."), in_file));
	}
}

// A file that cannot be written is reported and does not stop the export.
Error _macos_unzip_symbols(const MacOSSymbolCopy &in_copy, const String &in_path, const String &in_zip_path) {
	MacOSZipReader zip(in_zip_path);
	if (!zip.is_open()) {
		in_copy.platform.add_message(EditorExportPlatform::EXPORT_MESSAGE_WARNING, TTR("Prepare Templates"), vformat(TTR("Could not find debug symbols to export: \"%s\"."), in_zip_path));
		return ERR_FILE_NOT_FOUND;
	}

	const String root = in_copy.binary_name + ".dSYM/";
	MacOSZipEntry entry;
	while (zip.next_entry(entry)) {
		String file = entry.name.trim_prefix("out/macos/templates/");
		if (!file.begins_with(root)) {
			continue;
		}
		file = file.trim_prefix(root).replace(in_copy.binary_name, in_copy.app_name);

		const Vector<uint8_t> data = zip.read_current(entry.size);
		if (data.size() > 0) {
			print_verbose("ADDING: " + file + " size: " + itos(data.size()));
			_macos_write_symbol_file(in_copy, in_path.path_join(file), data);
		}
	}
	return OK;
}

} // namespace

void macos_export_debug_symbols(EditorExportPlatform &in_platform, const Ref<DirAccess> &in_dir, const MacOSDebugSymbols &in_symbols, Error &r_error) {
	const String base = in_symbols.template_path.get_basename();
	const String simple_base = in_symbols.template_path.simplify_path().get_basename();
	const String target = in_symbols.dsym_path.simplify_path();
	const String binary_name = vformat("orblit.macos.%s.universal", in_symbols.debug ? "template_debug" : "template_release");
	const MacOSSymbolCopy copy = { in_platform, in_dir, in_symbols.app_name, binary_name };

	if (DirAccess::exists(base + ".dSYM")) {
		r_error = _macos_copy_symbol_folder(copy, target, simple_base + ".dSYM");
	} else if (FileAccess::exists(base + ".dSYM.zip")) {
		r_error = _macos_unzip_symbols(copy, target, simple_base + ".dSYM.zip");
	}
}
