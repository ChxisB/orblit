/**************************************************************************/
/*  text_file.cpp                                                         */

#include "text_file.h"

#include "core/io/file_access.h"
#include "core/io/resource_loader.h"

bool TextFile::has_text() const {
	return !text.is_empty();
}

String TextFile::get_text() const {
	return text;
}

void TextFile::set_text(const String &in_code_arg) {
	text = in_code_arg;
}

void TextFile::reload_from_file() {
	load_text(path);
}

Error TextFile::load_text(const String &in_path) {
	Vector<uint8_t> sourcef;
	Error err;
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ, &err);

	RETURN_VALUE_IF_MSG(err, err, "Cannot open TextFile '" + in_path + "'.");

	uint64_t len = f->get_length();
	sourcef.resize(len + 1);
	uint8_t *w = sourcef.ptrw();
	uint64_t r = f->get_buffer(w, len);

	RETURN_VALUE_IF(r != len, ERR_CANT_OPEN);
	w[len] = 0;

	String s;
	RETURN_VALUE_IF_MSG(s.append_utf8((const char *)w) != OK, ERR_INVALID_DATA, "Script '" + in_path + "' contains invalid unicode (UTF-8), so it was not loaded. Please ensure that scripts are saved in valid UTF-8 unicode.");
	text = s;
	path = in_path;
#ifdef TOOLS_ENABLED
	if (ResourceLoader::get_timestamp_on_load()) {
		set_last_modified_time(FileAccess::get_modified_time(path));
	}
#endif // TOOLS_ENABLED
	return OK;
}
