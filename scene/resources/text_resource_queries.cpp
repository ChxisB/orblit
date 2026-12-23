/**************************************************************************/
/*  text_resource_queries.cpp                                             */

#include "core/config/project_settings.h"
#include "core/error/error_macros.h"
#include "scene/resources/text_resource_format.h"
#include "scene/resources/text_resource_reader.h"

// Questions about a file that load nothing: its header, dependencies and classes.

Error TextResourceReader::_read_header_tag(const Ref<FileAccess> &in_file, VariantParser::Tag &out_header) {
	error = OK;
	lines = 1;
	f = in_file;
	stream.f = f;
	ignore_resource_parsing = true;
	return VariantParser::parse_tag(&stream, lines, error_text, out_header);
}

Error TextResourceReader::_read_checked_header(const Ref<FileAccess> &in_file, VariantParser::Tag &out_header) {
	const Error result = _read_header_tag(in_file, out_header);
	RETURN_VALUE_IF_MSG(result, result, _get_error_string());
	const Variant *format = out_header.fields.getptr("format");
	if (format && int(*format) > TextResourceFormat::VERSION) {
		return _fail(ERR_FILE_UNRECOGNIZED, "Saved with newer format version");
	}
	return OK;
}

String TextResourceReader::recognize(const Ref<FileAccess> &in_file) {
	VariantParser::Tag header;
	if (_read_checked_header(in_file, header) != OK) {
		return String();
	}
	if (header.name == "orb_scene") {
		return "Prefab";
	}
	if (header.name != "orb_resource") {
		return String();
	}
	if (!header.fields.has("type")) {
		_fail(ERR_PARSE_ERROR, "Missing 'type' field in 'orb_resource' tag");
		return String();
	}
	return header.fields["type"];
}

String TextResourceReader::recognize_script_class(const Ref<FileAccess> &in_file) {
	VariantParser::Tag header;
	if (_read_checked_header(in_file, header) != OK) {
		return String();
	}
	if (header.name != "orb_resource" || !header.fields.has("script_class")) {
		return String();
	}
	return header.fields["script_class"];
}

ResourceUID::ID TextResourceReader::get_uid(const Ref<FileAccess> &in_file) {
	VariantParser::Tag header;
	const Error result = _read_header_tag(in_file, header);
	RETURN_VALUE_IF_MSG(result, ResourceUID::INVALID_ID, _get_error_string());
	return _tag_uid(header);
}

// The path of the current `ext_resource` tag, or its uid when it has one. The
// type and the written path follow, separated by `::`, as callers ask.
String TextResourceReader::_describe_dependency(bool in_add_types) const {
	String path = _field_or("path", Variant());
	String fallback;
	const ResourceUID::ID uid = _tag_uid(next_tag);
	if (uid != ResourceUID::INVALID_ID) {
		// The dependency editor falls back to the path when the uid is unknown.
		fallback = path;
		path = ResourceUID::get_singleton()->id_to_text(uid);
	} else if (!path.contains("://") && path.is_relative_path()) {
		path = ProjectSettings::get_singleton()->localize_path(local_path.get_base_dir().path_join(path));
	}

	if (in_add_types) {
		path += "::" + String(_field_or("type", Variant()));
	}
	if (!fallback.is_empty()) {
		// The written path is always the third part, with or without a type.
		if (!in_add_types) {
			path += "::";
		}
		path += "::" + fallback;
	}
	return path;
}

void TextResourceReader::get_dependencies(const Ref<FileAccess> &in_file, List<String> *out_dependencies, bool in_add_types) {
	open(in_file);
	ignore_resource_parsing = true;
	RETURN_IF(error != OK);

	while (next_tag.name == "ext_resource") {
		if (const char *field = _missing_field({ "type", "id" })) {
			_fail(ERR_FILE_CORRUPT, vformat("Missing '%s' in external resource tag", field));
			return;
		}
		out_dependencies->push_back(_describe_dependency(in_add_types));
		if (VariantParser::parse_tag(&stream, lines, error_text, next_tag, &parser) != OK) {
			print_line(error_text + " - " + itos(lines));
			_fail(ERR_FILE_CORRUPT, "Unexpected end of file");
			return;
		}
	}
}

Error TextResourceReader::_skip_reference(const char *in_expected, ReferenceTokens in_tokens, Ref<Resource> &out_res) {
	String id;
	const Error result = in_tokens.read_id(in_expected, id);
	if (result != OK) {
		return result;
	}
	out_res.unref();
	return in_tokens.read_close();
}

Error TextResourceReader::get_classes_used(HashSet<StringName> *out_classes) {
	if (error != OK) {
		return error;
	}
	ignore_resource_parsing = true;

	// Nothing is loaded here, so values that name a resource are read past.
	VariantParser::ResourceParser skipping;
	skipping.ext_func = [](void *, VariantParser::Stream *in_stream, Ref<Resource> &out_res, int &in_line, String &out_message) {
		return _skip_reference("Expected number (old style sub-resource index) or String (ext-resource ID)", { in_stream, in_line, out_message }, out_res);
	};
	skipping.sub_func = [](void *, VariantParser::Stream *in_stream, Ref<Resource> &out_res, int &in_line, String &out_message) {
		return _skip_reference("Expected number (old style) or string (sub-resource index)", { in_stream, in_line, out_message }, out_res);
	};

	while (next_tag.name == "ext_resource") {
		error = VariantParser::parse_tag(&stream, lines, error_text, next_tag, &skipping);
		RETURN_VALUE_IF_MSG(error, error, _get_error_string());
	}

	Step step = Step::NEXT;
	while (step == Step::NEXT && (next_tag.name == "sub_resource" || next_tag.name == "resource")) {
		step = _list_resource_classes(skipping, *out_classes);
	}
	while (step == Step::NEXT && next_tag.name == "node") {
		step = _list_node_classes(skipping, *out_classes);
	}
	return step == Step::FAILED ? error : OK;
}

TextResourceReader::Step TextResourceReader::_list_resource_classes(VariantParser::ResourceParser &in_skipping, HashSet<StringName> &out_classes) {
	if (next_tag.name == "sub_resource") {
		if (!next_tag.fields.has("type")) {
			_fail(ERR_FILE_CORRUPT, "Missing 'type' in external resource tag");
			return Step::FAILED;
		}
		out_classes.insert(next_tag.fields["type"]);
	} else {
		// A `[resource]` tag has no `res_type` field, which lists an empty name.
		out_classes.insert(next_tag.fields["res_type"]);
	}
	return _skip_properties(in_skipping, OK);
}

TextResourceReader::Step TextResourceReader::_list_node_classes(VariantParser::ResourceParser &in_skipping, HashSet<StringName> &out_classes) {
	if (!is_scene) {
		_fail(ERR_FILE_CORRUPT, "Unexpected 'node' tag in a resource file");
		return Step::FAILED;
	}
	if (next_tag.fields.has("type")) {
		out_classes.insert(next_tag.fields["type"]);
	}
	return _skip_properties(in_skipping, ERR_FILE_MISSING_DEPENDENCIES);
}

// Reads past the properties under the current tag, up to the next one.
TextResourceReader::Step TextResourceReader::_skip_properties(VariantParser::ResourceParser &in_skipping, Error in_tolerated) {
	while (true) {
		String name;
		Variant value;
		error = VariantParser::parse_tag_assign_eof(&stream, lines, error_text, next_tag, name, value, &in_skipping);
		if (error != OK && error != in_tolerated) {
			RETURN_VALUE_IF_MSG(error != ERR_FILE_EOF, Step::FAILED, _get_error_string());
			return Step::DONE;
		}
		if (!name.is_empty()) {
			continue;
		}
		if (next_tag.name.is_empty()) {
			_fail(ERR_FILE_CORRUPT, "Premature end of file while parsing [sub_resource]");
			return Step::FAILED;
		}
		error = OK;
		return Step::NEXT;
	}
}
