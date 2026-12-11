/**************************************************************************/
/*  text_resource_rewrite.cpp                                             */

#include "core/error/error_macros.h"
#include "core/io/resource_saver.h"
#include "scene/resources/text_resource_format.h"
#include "scene/resources/text_resource_reader.h"

// Changes to the header and `ext_resource` tags of a file. Everything below
// them is copied byte for byte, so nothing has to be loaded.

static void text_copy_remaining(const Ref<FileAccess> &p_from, const Ref<FileAccess> &p_to) {
	uint8_t chunk[2048];
	while (!p_from->eof_reached()) {
		const uint64_t read = p_from->get_buffer(chunk, sizeof(chunk));
		p_to->store_buffer(chunk, read);
	}
}

// A relative path is matched as a resource path and stays relative.
static String text_renamed_path(const String &p_path, const String &p_base_dir, const HashMap<String, String> &p_renames) {
	const bool relative = !p_path.begins_with("res://");
	String path = relative ? p_base_dir.path_join(p_path).simplify_path() : p_path;
	if (const String *renamed = p_renames.getptr(path)) {
		path = *renamed;
	}
	return relative ? p_base_dir.path_to_file(path) : path;
}

// The header tag as read, without a newline.
String TextResourceReader::_header_tag(const String &in_uid_attribute) const {
	const String tail = "format=" + itos(format_version) + in_uid_attribute + "]";
	if (is_scene) {
		return "[orb_scene " + tail;
	}
	const String script = script_class.is_empty() ? String() : "script_class=\"" + script_class + "\" ";
	return "[orb_resource type=\"" + res_type + "\" " + script + tail;
}

Error TextResourceReader::rename_dependencies(const Ref<FileAccess> &in_file, const String &in_path, const HashMap<String, String> &in_renames) {
	open(in_file, true);
	RETURN_VALUE_IF(error != OK, error);
	ignore_resource_parsing = true;

	Ref<FileAccess> out;
	uint64_t tags_end = f->get_position();
	while (true) {
		if (VariantParser::parse_tag(&stream, lines, error_text, next_tag, &parser) != OK) {
			error = ERR_FILE_CORRUPT;
			PRINT_ERROR(_get_error_string());
			RETURN_VALUE_AFTER_ERROR(error);
		}
		if (next_tag.name != "ext_resource") {
			break;
		}
		if (out.is_null()) {
			out = _start_dependency_rewrite(in_path);
			RETURN_VALUE_IF(out.is_null(), ERR_CANT_CREATE);
		}
		const Error result = _rewrite_ext_resource(out, in_renames);
		if (result != OK) {
			return result;
		}
		tags_end = f->get_position();
	}
	// Without a dependency there is nothing to rewrite.
	return out.is_null() ? OK : _copy_after_tags(out, tags_end);
}

// Opens the new file and writes its header. Null if it cannot be opened.
Ref<FileAccess> TextResourceReader::_start_dependency_rewrite(const String &in_path) {
	Ref<FileAccess> out = FileAccess::open(in_path + ".depren", FileAccess::WRITE);
	if (out.is_null()) {
		return out;
	}
	if (res_uid == ResourceUID::INVALID_ID) {
		res_uid = ResourceSaver::get_resource_id_for_path(in_path);
	}
	out->store_line(_header_tag(TextResourceFormat::uid_attribute(res_uid)) + "\n");
	return out;
}

Error TextResourceReader::_rewrite_ext_resource(const Ref<FileAccess> &in_out, const HashMap<String, String> &in_renames) {
	if (_missing_field({ "path", "id", "type" })) {
		error = ERR_FILE_CORRUPT;
		RETURN_VALUE_AFTER_ERROR(error);
	}
	String path = next_tag.fields["path"];
	const String id = next_tag.fields["id"];
	const String type = next_tag.fields["type"];

	// A known uid says where the file is now, whatever the written path.
	const ResourceUID::ID written = _tag_uid(next_tag);
	if (written != ResourceUID::INVALID_ID && ResourceUID::get_singleton()->has_id(written)) {
		path = ResourceUID::get_singleton()->get_id_path(written);
	}
	path = text_renamed_path(path, local_path.get_base_dir(), in_renames);

	const String uid = TextResourceFormat::uid_attribute(ResourceSaver::get_resource_id_for_path(path));
	in_out->store_line("[ext_resource type=\"" + type + "\"" + uid + " path=\"" + path + "\" id=\"" + id + "\"]");
	return OK;
}

Error TextResourceReader::_copy_after_tags(const Ref<FileAccess> &in_out, uint64_t in_from) {
	f->seek(in_from);
	uint8_t chunk[2048];
	const uint32_t num_read = f->get_buffer(chunk, sizeof(chunk));
	RETURN_VALUE_IF_MSG(num_read == UINT32_MAX, ERR_CANT_CREATE, "Failed to allocate memory for buffer.");
	RETURN_VALUE_IF(num_read == 0, ERR_FILE_CORRUPT);

	// The last rewritten line already ends with the newline that comes next.
	const uint32_t skip = chunk[0] == '\n' ? 1 : 0;
	if (num_read > skip) {
		in_out->store_buffer(chunk + skip, num_read - skip);
	}
	text_copy_remaining(f, in_out);
	return in_out->get_error() != OK ? ERR_CANT_CREATE : OK;
}

Error TextResourceReader::set_uid(const Ref<FileAccess> &in_file, ResourceUID::ID in_uid) {
	open(in_file, true);
	RETURN_VALUE_IF(error != OK, error);
	ignore_resource_parsing = true;

	const Ref<FileAccess> out = FileAccess::open(local_path + ".uidren", FileAccess::WRITE);
	RETURN_VALUE_IF(out.is_null(), ERR_CANT_CREATE);
	// An invalid id is written too, as `uid://<invalid>`.
	out->store_string(_header_tag(" uid=\"" + ResourceUID::get_singleton()->id_to_text(in_uid) + "\""));
	text_copy_remaining(f, out);
	return out->get_error() != OK ? ERR_CANT_CREATE : OK;
}
