/**************************************************************************/
/*  text_resource_reader.cpp                                              */

#include "text_resource_reader.h"

#include "core/config/project_settings.h"
#include "core/error/error_macros.h"
#include "core/object/class_registry.h"
#include "scene/resources/text_resource_format.h"

// Each sub resource counts one. The nodes parse together into one Prefab, so
// they and the main resource count one between them. Ext resources load apart
// and do not count.

static uint64_t skip_blanks(const Vector<uint8_t> &p_text, uint64_t p_from) {
	const uint64_t size = p_text.size();
	while (p_from < size && (p_text[p_from] == ' ' || p_text[p_from] == '\t')) {
		p_from++;
	}
	return p_from;
}

static uint64_t next_line_start(const Vector<uint8_t> &p_text, uint64_t p_from) {
	const uint64_t size = p_text.size();
	while (p_from < size && p_text[p_from] != '\n') {
		p_from++;
	}
	return p_from + 1;
}

static bool has_prefix_at(const Vector<uint8_t> &p_text, uint64_t p_from, const char *p_prefix) {
	const uint64_t length = strlen(p_prefix);
	return p_from + length <= (uint64_t)p_text.size() && memcmp(p_text.ptr() + p_from, p_prefix, length) == 0;
}

static int count_progress_units(const Vector<uint8_t> &p_text) {
	int sub_resources = 0;
	bool has_nodes_or_main = false;
	for (uint64_t at = 0; at < (uint64_t)p_text.size(); at = next_line_start(p_text, at)) {
		const uint64_t tag = skip_blanks(p_text, at);
		if (has_prefix_at(p_text, tag, "[sub_resource")) {
			sub_resources++;
		} else if (has_prefix_at(p_text, tag, "[node ") || has_prefix_at(p_text, tag, "[resource]")) {
			has_nodes_or_main = true;
		}
	}
	return sub_resources + (has_nodes_or_main ? 1 : 0);
}

static void text_skip_byte_order_mark(const Ref<FileAccess> &p_file) {
	if (p_file->get_position() != 0 || p_file->get_length() <= 3) {
		return;
	}
	uint8_t head[3] = {};
	p_file->get_buffer(head, 3);
	if (head[0] != 0xef || head[1] != 0xbb || head[2] != 0xbf) {
		p_file->seek(0);
	}
}

ResourceUID::ID TextResourceReader::_tag_uid(const VariantParser::Tag &in_tag) {
	const Variant *uid = in_tag.fields.getptr("uid");
	return uid ? ResourceUID::get_singleton()->text_to_id(*uid) : ResourceUID::INVALID_ID;
}

String TextResourceReader::_get_error_string() const {
	return vformat("%s:%d - Parse Error: %s.", local_path, lines, error_text);
}

Error TextResourceReader::_fail(Error in_error, const String &in_text) {
	error = in_error;
	error_text = in_text;
	PRINT_ERROR(_get_error_string());
	return error;
}

const char *TextResourceReader::_missing_field(std::initializer_list<const char *> in_names) const {
	for (const char *name : in_names) {
		if (!next_tag.fields.has(name)) {
			return name;
		}
	}
	return nullptr;
}

Variant TextResourceReader::_field_or(const String &in_name, const Variant &in_default) const {
	const Variant *value = next_tag.fields.getptr(in_name);
	return value ? *value : in_default;
}

Error TextResourceReader::_read_header(const VariantParser::Tag &in_header) {
	format_version = TextResourceFormat::VERSION;
	if (const Variant *format = in_header.fields.getptr("format")) {
		format_version = *format;
		if (format_version > TextResourceFormat::VERSION) {
			return _fail(ERR_FILE_UNRECOGNIZED, "Saved with newer format version");
		}
	}

	if (in_header.name == "orb_scene") {
		is_scene = true;
	} else if (in_header.name == "orb_resource") {
		if (!in_header.fields.has("type")) {
			return _fail(ERR_PARSE_ERROR, "Missing 'type' field in 'orb_resource' tag");
		}
		if (const Variant *named = in_header.fields.getptr("script_class")) {
			script_class = *named;
		}
		res_type = in_header.fields["type"];
	} else {
		return _fail(ERR_PARSE_ERROR, vformat("Unrecognized file type '%s'", in_header.name));
	}

	res_uid = _tag_uid(in_header);
	return OK;
}

void TextResourceReader::open(const Ref<FileAccess> &in_file, bool in_skip_first_tag) {
	error = OK;
	lines = 1;
	f = in_file;
	text_skip_byte_order_mark(f);
	stream.f = f;
	is_scene = false;
	ignore_resource_parsing = false;

	VariantParser::Tag header;
	error = VariantParser::parse_tag(&stream, lines, error_text, header);
	RETURN_IF_MSG(error, _get_error_string());
	if (_read_header(header) != OK) {
		return;
	}
	if (!in_skip_first_tag && VariantParser::parse_tag(&stream, lines, error_text, next_tag, &parser) != OK) {
		_fail(ERR_FILE_CORRUPT, "Unexpected end of file");
	}
	// Even a truncated file can still be asked for its classes.
	_bind_reference_parser();
}

Error TextResourceReader::ReferenceTokens::read_id(const char *in_expected, String &out_id) {
	VariantParser::Token token;
	VariantParser::get_token(stream, token, line, message);
	if (token.type != VariantParser::TK_NUMBER && token.type != VariantParser::TK_STRING) {
		message = in_expected;
		return ERR_PARSE_ERROR;
	}
	out_id = token.value;
	return OK;
}

Error TextResourceReader::ReferenceTokens::read_close() {
	VariantParser::Token token;
	VariantParser::get_token(stream, token, line, message);
	if (token.type != VariantParser::TK_PARENTHESIS_CLOSE) {
		message = "Expected ')'";
		return ERR_PARSE_ERROR;
	}
	return OK;
}

void TextResourceReader::_bind_reference_parser() {
	parser.userdata = this;
	parser.ext_func = [](void *in_self, VariantParser::Stream *in_stream, Ref<Resource> &out_res, int &in_line, String &out_message) {
		return static_cast<TextResourceReader *>(in_self)->_parse_ext_reference({ in_stream, in_line, out_message }, out_res);
	};
	parser.sub_func = [](void *in_self, VariantParser::Stream *in_stream, Ref<Resource> &out_res, int &in_line, String &out_message) {
		return static_cast<TextResourceReader *>(in_self)->_parse_sub_reference({ in_stream, in_line, out_message }, out_res);
	};
}

Error TextResourceReader::_parse_ext_reference(ReferenceTokens in_tokens, Ref<Resource> &out_res) {
	String id;
	Error result = in_tokens.read_id("Expected number (old style sub-resource index) or String (ext-resource ID)", id);
	if (result != OK) {
		return result;
	}

	Error loaded = OK;
	if (!ignore_resource_parsing) {
		const ExtResource *declared = ext_resources.getptr(id);
		if (!declared) {
			in_tokens.message = "Can't load cached ext-resource id: " + id;
			return ERR_PARSE_ERROR;
		}
		loaded = _resolve_dependency(*declared, out_res);
	}

	result = in_tokens.read_close();
	return result != OK ? result : loaded;
}

Error TextResourceReader::_parse_sub_reference(ReferenceTokens in_tokens, Ref<Resource> &out_res) const {
	String id;
	const Error result = in_tokens.read_id("Expected number (old style sub-resource index) or string", id);
	if (result != OK) {
		return result;
	}
	if (!ignore_resource_parsing) {
		RETURN_VALUE_IF(!int_resources.has(id), ERR_INVALID_PARAMETER);
		out_res = int_resources[id];
	}
	return in_tokens.read_close();
}

// Waits for a dependency that `_load_ext_resource` started. A dependency that
// failed to load is only an error when the project says to abort on it.
Error TextResourceReader::_resolve_dependency(const ExtResource &in_declared, Ref<Resource> &out_res) {
	Error loaded = OK;
	const Ref<ResourceLoader::LoadToken> &token = in_declared.load_token;

	if (token.is_null()) {
		out_res = Ref<Resource>();
	} else {
		Ref<Resource> dependency = ResourceLoader::_load_complete(*token.ptr(), &loaded);
		if (dependency.is_valid()) {
			out_res = dependency;
		} else if (!ResourceLoader::is_cleaning_tasks()) {
			if (ResourceLoader::get_abort_on_missing_resources()) {
				return _fail(ERR_FILE_MISSING_DEPENDENCIES, "[ext_resource] referenced non-existent resource at: " + in_declared.path);
			}
			ResourceLoader::notify_dependency_error(local_path, in_declared.path, in_declared.type);
		}
	}

#ifdef TOOLS_ENABLED
	if (out_res.is_null()) {
		// A stand-in keeps the path, so saving again does not drop the reference.
		out_res.instantiate();
		out_res->set_meta("__load_path__", in_declared.path);
	}
#endif
	return loaded;
}

void TextResourceReader::_count_resources() {
	// A line reader costs a locked stdio call for every byte, so the file is read once.
	const Ref<FileAccess> scan_f = FileAccess::open(f->get_path(), FileAccess::READ);
	if (scan_f.is_null()) {
		return;
	}
	resources_total = count_progress_units(scan_f->get_buffer(scan_f->get_length()));
	resource_current = 0;
}

void TextResourceReader::_advance_progress() {
	resource_current++;
	if (settings.progress && resources_total > 0) {
		*settings.progress = resource_current / float(resources_total);
	}
}

Error TextResourceReader::load() {
	if (error != OK) {
		return error;
	}
	if (settings.progress) {
		_count_resources();
	}

	Error result = _load_ext_resources();
	if (result != OK) {
		return result;
	}
	result = _load_sub_resources();
	if (result != OK) {
		return result;
	}

	if (is_scene) {
		prefab = ResourceLoader::get_resource_ref_override(local_path);
		if (prefab.is_null()) {
			prefab.instantiate();
		}
	}
	while (next_tag.name == "resource") {
		result = _load_main_section();
		if (result != OK) {
			return result;
		}
		if (!is_scene) {
			error = OK;
			return error;
		}
	}
	return _load_root_nodes();
}

Error TextResourceReader::_load_ext_resources() {
	while (next_tag.name == "ext_resource") {
		const Error result = _load_ext_resource();
		if (result != OK) {
			return result;
		}
	}
#ifdef TOOLS_ENABLED
	// The ids are remembered, so saving again reuses them.
	for (const KeyValue<String, ExtResource> &E : ext_resources) {
		Resource::set_resource_id_for_path(local_path, E.value.path, E.key);
	}
#endif
	return OK;
}

static void text_warn_invalid_uid(const String &p_location, const String &p_uid, const String &p_path) {
#ifdef TOOLS_ENABLED
	// A dependency that was saved again with this uid needs no warning.
	if (ResourceLoader::get_resource_uid(p_path) == ResourceUID::get_singleton()->text_to_id(p_uid)) {
		return;
	}
#endif
	PRINT_WARNING(p_location + " - ext_resource, invalid UID: " + p_uid + " - using text path instead: " + p_path);
}

// The path to load for the current `ext_resource` tag. A known uid wins over
// the written path, because the file may have moved.
String TextResourceReader::_ext_resource_path() const {
	String path = next_tag.fields["path"];
	if (const Variant *uid_field = next_tag.fields.getptr("uid")) {
		const String uid_text = *uid_field;
		const ResourceUID::ID uid = ResourceUID::get_singleton()->text_to_id(uid_text);
		if (uid != ResourceUID::INVALID_ID && ResourceUID::get_singleton()->has_id(uid)) {
			path = ResourceUID::get_singleton()->get_id_path(uid);
		} else {
			text_warn_invalid_uid(local_path + ":" + itos(lines), uid_text, path);
		}
	}
	if (!path.contains("://") && path.is_relative_path()) {
		path = ProjectSettings::get_singleton()->localize_path(local_path.get_base_dir().path_join(path));
	}
	return path;
}

Error TextResourceReader::_load_ext_resource() {
	if (const char *field = _missing_field({ "path", "type", "id" })) {
		return _fail(ERR_FILE_CORRUPT, vformat("Missing '%s' in external resource tag", field));
	}

	const String type = next_tag.fields["type"];
	const String id = next_tag.fields["id"];
	const String path = _ext_resource_path();
	const ResourceLoader::LoadThreadMode thread_mode = settings.use_sub_threads ? ResourceLoader::LOAD_THREAD_DISTRIBUTE : ResourceLoader::LOAD_THREAD_FROM_CURRENT;

	ExtResource &declared = ext_resources[id];
	declared.path = path;
	declared.type = type;
	declared.load_token = ResourceLoader::_load_start(path, type, thread_mode, settings.external_cache_mode);
	if (declared.load_token.is_null()) {
		if (ResourceLoader::get_abort_on_missing_resources()) {
			return _fail(ERR_FILE_CORRUPT, "[ext_resource] referenced non-existent resource at: " + path);
		}
		ResourceLoader::notify_dependency_error(local_path, path, type);
	}

	error = VariantParser::parse_tag(&stream, lines, error_text, next_tag, &parser);
	RETURN_VALUE_IF_MSG(error, error, _get_error_string());
	return OK;
}

Error TextResourceReader::_load_sub_resources() {
	while (next_tag.name == "sub_resource") {
		const Error result = _load_sub_resource();
		if (result != OK) {
			return result;
		}
	}
	return OK;
}

// Replacing a cached resource of the same class reuses the object, so whatever
// holds it sees the new content. Null when there is nothing to reuse.
Ref<Resource> TextResourceReader::_claim_for_replace(const String &in_path, const String &in_type) const {
	if (settings.cache_mode != ResourceFormatLoader::CACHE_MODE_REPLACE || !ResourceCache::has(in_path)) {
		return Ref<Resource>();
	}
	Ref<Resource> cached = ResourceCache::get_ref(in_path);
	if (cached.is_null() || cached->get_class() != in_type) {
		return Ref<Resource>();
	}
	cached->reset_state();
	return cached;
}

// A class that is gone becomes a `MissingResource` when that is allowed, so
// saving the file again loses nothing.
Ref<Resource> TextResourceReader::_instantiate(const String &in_type, Ref<MissingResource> &out_missing) {
	Object *object = ClassRegistry::instantiate(in_type);
	if (!object && ResourceLoader::is_creating_missing_resources_if_class_unavailable_enabled()) {
		out_missing = heap_new(MissingResource);
		out_missing->set_original_class(in_type);
		out_missing->set_recording_properties(true);
		object = out_missing.ptr();
	}
	if (!object) {
		_fail(ERR_FILE_CORRUPT, vformat("Can't create sub resource of type '%s'", in_type));
		return Ref<Resource>();
	}

	Resource *created = Object::cast_to<Resource>(object);
	if (!created) {
		_fail(ERR_FILE_CORRUPT, vformat("Can't create sub resource of type '%s' as it's not a resource type", in_type));
		return Ref<Resource>();
	}
	return Ref<Resource>(created);
}

Error TextResourceReader::_load_sub_resource() {
	if (const char *field = _missing_field({ "type", "id" })) {
		return _fail(ERR_FILE_CORRUPT, vformat("Missing '%s' in external resource tag", field));
	}

	const String type = next_tag.fields["type"];
	const String id = next_tag.fields["id"];
	const String path = local_path + "::" + id;

	Target target;
	target.resource = _claim_for_replace(path, type);
	target.filled_here = target.resource.is_valid();
	if (target.resource.is_null()) {
		Ref<Resource> cached = ResourceCache::get_ref(path);
		if (settings.cache_mode != ResourceFormatLoader::CACHE_MODE_IGNORE && cached.is_valid()) {
			target.resource = cached;
		} else {
			target.resource = _instantiate(type, target.missing);
			if (target.resource.is_null()) {
				return error;
			}
			target.filled_here = true;
		}
	}

	_advance_progress();
	int_resources[id] = target.resource;
	if (target.filled_here) {
		if (settings.cache_mode != ResourceFormatLoader::CACHE_MODE_IGNORE) {
			target.resource->set_path(path, settings.cache_mode == ResourceFormatLoader::CACHE_MODE_REPLACE);
		} else {
			target.resource->set_path_cache(path);
		}
		target.resource->set_scene_unique_id(id);
	}
	return _load_sub_properties(type, target);
}

// A typed container property rejects an untyped value, which is what a file
// gives after the property gained its type.
static void text_retype_container(const Resource *p_target, const String &p_name, Variant &r_value) {
	const Variant::Type type = r_value.get_type();
	if (type != Variant::ARRAY && type != Variant::DICTIONARY) {
		return;
	}
	bool is_valid = false;
	const Variant held = p_target->get(p_name, &is_valid);
	if (!is_valid || held.get_type() != type) {
		return;
	}

	if (type == Variant::ARRAY) {
		const Array current = held;
		const Array read = r_value;
		if (!read.is_same_typed(current)) {
			r_value = Array(read, current.get_element_type());
		}
		return;
	}
	const Dictionary current = held;
	const Dictionary read = r_value;
	if (!read.is_same_typed(current)) {
		r_value = Dictionary(read, current.get_key_type(), current.get_value_type());
	}
}

// A value that stands in for a missing resource would not survive being set on
// a real property, so it is kept aside and the next save writes it back.
void TextResourceReader::Target::set(const String &in_name, const Variant &in_value) {
	if (missing.is_null() && in_value.get_type() == Variant::OBJECT && ResourceLoader::is_creating_missing_resources_if_class_unavailable_enabled()) {
		const Ref<MissingResource> stand_in = in_value;
		if (stand_in.is_valid()) {
			kept[in_name] = stand_in;
			return;
		}
	}
	Variant value = in_value;
	text_retype_container(resource.ptr(), in_name, value);
	resource->set(in_name, value);
}

void TextResourceReader::Target::finish() const {
	if (missing.is_valid()) {
		missing->set_recording_properties(false);
	}
	// A nested prefab that failed to parse leaves no resource.
	if (resource.is_valid() && !kept.is_empty()) {
		resource->set_meta(META_MISSING_RESOURCES, kept);
	}
}

Error TextResourceReader::_load_sub_properties(const String &in_type, Target &io_target) {
	// A prefab that stores `_bundled` keeps its nodes there, so the node tags
	// that follow are not its own.
	bool has_bundled = false;

	while (true) {
		String name;
		Variant value;
		error = VariantParser::parse_tag_assign_eof(&stream, lines, error_text, next_tag, name, value, &parser);
		RETURN_VALUE_IF_MSG(error, error, _get_error_string());
		if (name.is_empty()) {
			break;
		}

		has_bundled = has_bundled || name == "_bundled";
		if (io_target.filled_here) {
			io_target.set(name, value);
		}
	}

	if (next_tag.name.is_empty()) {
		return _fail(ERR_FILE_CORRUPT, "Premature end of file while parsing [sub_resource]");
	}
	if (in_type == "Prefab" && !has_bundled && next_tag.name == "node") {
		const Ref<Prefab> nested = io_target.resource;
		if (nested.is_null()) {
			return _fail(ERR_FILE_CORRUPT, "Node tags follow a sub resource that is not a Prefab");
		}
		io_target.resource = _parse_node_tags(nested);
		error = OK;
	}

	io_target.finish();
	return OK;
}

// The `[resource]` section holds the properties of a resource file. In a scene
// it holds what the prefab itself stores beside its nodes.
Error TextResourceReader::_load_main_section() {
	Target target;
	if (is_scene) {
		target.resource = prefab;
	} else {
		resource = ResourceLoader::get_resource_ref_override(local_path);
		if (resource.is_null()) {
			resource = _claim_for_replace(local_path, res_type);
		}
		if (resource.is_null()) {
			resource = _instantiate(res_type, target.missing);
			if (resource.is_null()) {
				return error;
			}
		}
		target.resource = resource;
	}
	return _load_main_properties(target);
}

void TextResourceReader::_publish(const Ref<Resource> &in_resource) const {
	if (settings.cache_mode == ResourceFormatLoader::CACHE_MODE_IGNORE) {
		in_resource->set_path_cache(local_path);
		return;
	}
	if (!ResourceCache::has(local_path)) {
		in_resource->set_path(local_path);
	}
	in_resource->set_as_translation_remapped(false);
}

Error TextResourceReader::_load_main_properties(Target &io_target) {
	while (true) {
		String name;
		Variant value;
		error = VariantParser::parse_tag_assign_eof(&stream, lines, error_text, next_tag, name, value, &parser);
		if (error == ERR_FILE_EOF) {
			if (is_scene) {
				return _fail(ERR_FILE_CORRUPT, "Scene files need to have at least one node. None was found.");
			}
			error = OK;
			_publish(resource);
			break;
		}
		if (error != OK) {
			PRINT_ERROR(_get_error_string());
			return error;
		}

		if (!name.is_empty()) {
			io_target.set(name, value);
		} else if (!is_scene && !next_tag.name.is_empty()) {
			return _fail(ERR_FILE_CORRUPT, "Extra tag found when parsing main resource file");
		} else {
			break;
		}
	}

	_advance_progress();
	io_target.finish();
	return OK;
}

// Whatever follows the sub resources of a scene is its node tree.
Error TextResourceReader::_load_root_nodes() {
	if (next_tag.name != "node") {
		return _fail(ERR_FILE_CORRUPT, vformat("Unknown tag '%s' in file", next_tag.name));
	}
	if (!is_scene) {
		return _fail(ERR_FILE_CORRUPT, "Unexpected 'node' tag in a resource file");
	}

	prefab = _parse_node_tags(prefab);
	if (prefab.is_null()) {
		return error;
	}

	error = OK;
	resource = prefab;
	if (settings.cache_mode != ResourceFormatLoader::CACHE_MODE_IGNORE) {
		if (!ResourceCache::has(local_path)) {
			prefab->set_path(local_path);
		}
	} else {
		prefab->get_state()->set_path(local_path);
		prefab->set_path_cache(local_path);
	}
	_advance_progress();
	return error;
}
