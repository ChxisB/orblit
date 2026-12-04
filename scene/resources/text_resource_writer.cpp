/**************************************************************************/
/*  text_resource_writer.cpp                                              */

#include "text_resource_writer.h"

#include "core/config/project_settings.h"
#include "core/error/error_macros.h"
#include "core/io/missing_resource.h"
#include "core/io/resource_saver.h"
#include "core/object/script_language.h"
#include "core/variant/variant_parser.h"
#include "scene/property_utils.h"
#include "scene/resources/text_resource_format.h"

// A stand-in for a missing class is saved under the class it stands for.
static String text_saved_class(const Ref<Resource> &p_resource) {
	const Ref<MissingResource> stand_in = p_resource;
	return stand_in.is_valid() ? stand_in->get_original_class() : p_resource->get_class();
}

// True when a load gives this value even if the file does not hold it.
static bool text_is_implied(const Ref<Resource> &p_resource, const PropertyInfo &p_property, const Variant &p_value) {
	const Variant default_value = p_property.name == CoreStringName(script) ? Variant() : PropertyUtils::get_property_default_value(p_resource.ptr(), p_property.name);
	if (default_value.get_type() != Variant::NIL && bool(Variant::evaluate(Variant::OP_EQUAL, p_value, default_value))) {
		return true;
	}
	return p_property.type == Variant::OBJECT && p_value.is_zero() && !(p_property.usage & PROPERTY_USAGE_STORE_IF_NULL);
}

Error TextResourceWriter::save(const String &in_path, const Ref<Resource> &in_resource, uint32_t in_flags) {
	// Ids are seeded from the path, so an importer writes the same file each run.
	Resource::seed_scene_unique_id(in_path.hash());
	if (in_path.get_extension().nocasecmp_to("oscn") == 0) {
		prefab = in_resource;
	}

	Error err;
	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::WRITE, &err);
	RETURN_VALUE_IF_MSG(err, ERR_CANT_OPEN, "Cannot save file '" + in_path + "'.");

	_configure(in_path, in_flags);
	_find_resources(in_resource, true);
	_add_instanced_scenes();

	_write_header(file, in_resource);
	_assign_external_ids();
	_write_ext_resources(file);
	_write_sections(file);
	if (prefab.is_valid()) {
		_write_nodes(prefab, file);
	}

	const Error written = file->get_error();
	return written != OK && written != ERR_FILE_EOF ? ERR_CANT_CREATE : OK;
}

void TextResourceWriter::_configure(const String &in_path, uint32_t in_flags) {
	local_path = ProjectSettings::get_singleton()->localize_path(in_path);
	relative_paths = in_flags & ResourceSaver::FLAG_RELATIVE_PATHS;
	skip_editor = in_flags & ResourceSaver::FLAG_OMIT_EDITOR_PROPERTIES;
	bundle_resources = in_flags & ResourceSaver::FLAG_BUNDLE_RESOURCES;
	if ((in_flags & ResourceSaver::FLAG_REPLACE_SUBRESOURCE_PATHS) && in_path.begins_with("res://")) {
		takeover_prefix = in_path + "::";
	}
}

void TextResourceWriter::_find_resources(const Variant &in_value, bool in_main) {
	switch (in_value.get_type()) {
		case Variant::OBJECT: {
			_find_in_resource(in_value, in_main);
		} break;
		case Variant::ARRAY: {
			const Array array = in_value;
			_find_resources(array.get_typed_script());
			for (const Variant &element : array) {
				_find_resources(element);
			}
		} break;
		case Variant::DICTIONARY: {
			_find_in_dictionary(in_value);
		} break;
		case Variant::PACKED_BYTE_ARRAY: {
			// Version 4 writes these as base64, which only pays off for big ones.
			if (use_compat && in_value.operator PackedByteArray().size() > 64) {
				use_compat = false;
			}
		} break;
		case Variant::PACKED_VECTOR4_ARRAY: {
			use_compat = false;
		} break;
		default: {
		}
	}
}

void TextResourceWriter::_find_in_dictionary(const Dictionary &in_dictionary) {
	_find_resources(in_dictionary.get_typed_key_script());
	_find_resources(in_dictionary.get_typed_value_script());
	for (const KeyValue<Variant, Variant> &entry : in_dictionary) {
		// A resource can be a key. `BinaryResourceWriter` searches keys too.
		_find_resources(entry.key);
		_find_resources(entry.value);
	}
}

void TextResourceWriter::_find_in_resource(const Ref<Resource> &in_resource, bool in_main) {
	if (in_resource.is_null() || external_resources.has(in_resource) || in_resource->get_meta(CACHED_NAME("_skip_save_"), false)) {
		return;
	}

	if (!in_main && !bundle_resources && !in_resource->is_built_in()) {
		if (in_resource->get_path() == local_path) {
			PRINT_ERROR("Circular reference to resource being saved found: '" + local_path + "' will be null next time it's loaded.");
			return;
		}
		_add_external(in_resource);
		return;
	}

	if (resource_set.has(in_resource)) {
		return;
	}
	resource_set.insert(in_resource);
	_find_in_properties(in_resource);
	// Listed after everything it uses, so those are written first.
	saved_resources.push_back(in_resource);
}

void TextResourceWriter::_find_in_properties(const Ref<Resource> &in_resource) {
	List<PropertyInfo> properties;
	in_resource->get_property_list(&properties);
	properties.sort();

	for (const PropertyInfo &property : properties) {
		if (!(property.usage & PROPERTY_USAGE_STORAGE)) {
			continue;
		}
		const Variant value = in_resource->get(property.name);
		if (!(property.usage & PROPERTY_USAGE_RESOURCE_NOT_PERSISTENT)) {
			_find_resources(value);
			continue;
		}

		non_persistent_map[{ in_resource, property.name }] = value;
		const Ref<Resource> made = value;
		if (made.is_valid()) {
			resource_set.insert(made);
			saved_resources.push_back(made);
		} else {
			_find_resources(value);
		}
	}
}

void TextResourceWriter::_add_external(const Ref<Resource> &in_resource) {
	// A numeric base sorts in the order found. A threaded load then starts on
	// the dependencies it will need first.
	const String id = itos(external_resources.size() + 1) + "_" + Resource::generate_scene_unique_id();
	external_resources[in_resource] = id;
}

// An instanced scene is a dependency, though no property holds it.
void TextResourceWriter::_add_instanced_scenes() {
	if (prefab.is_null()) {
		return;
	}
	const Ref<SceneState> state = prefab->get_state();
	for (int i = 0; i < state->get_entity_count(); i++) {
		if (state->is_entity_instance_placeholder(i)) {
			continue;
		}
		const Ref<Prefab> instance = state->get_entity_instance(i);
		if (instance.is_valid() && !external_resources.has(instance)) {
			_add_external(instance);
		}
	}
}

// Each external resource keeps the id it had in this file, so that saving
// again changes as few lines as it can.
void TextResourceWriter::_assign_external_ids() {
#ifdef TOOLS_ENABLED
	HashSet<String> taken;
	for (KeyValue<Ref<Resource>, String> &E : external_resources) {
		const String remembered = E.key->get_id_for_path(local_path);
		if (!remembered.is_empty() && !taken.has(remembered)) {
			E.value = remembered;
			taken.insert(remembered);
		} else {
			// The numeric base stays, which holds the order found.
			E.value = E.value.substr(0, E.value.find_char('_') + 1);
		}
	}

	for (KeyValue<Ref<Resource>, String> &E : external_resources) {
		if (taken.has(E.value)) {
			continue;
		}
		String id = E.value + Resource::generate_scene_unique_id();
		while (taken.has(id)) {
			id = E.value + Resource::generate_scene_unique_id();
		}
		taken.insert(id);
		E.value = id;
		E.key->set_id_for_path(local_path, id);
	}
#else
	// Counting from one keeps the file readable.
	int counter = 1;
	for (KeyValue<Ref<Resource>, String> &E : external_resources) {
		E.value = itos(counter++);
	}
#endif
}

void TextResourceWriter::_write_header(const Ref<FileAccess> &in_file, const Ref<Resource> &in_resource) const {
	String tag = "[orb_scene ";
	if (prefab.is_null()) {
		tag = "[orb_resource type=\"" + text_saved_class(in_resource) + "\" ";
		const Ref<Script> script = in_resource->get_script();
		if (script.is_valid() && script->get_global_name()) {
			tag += "script_class=\"" + String(script->get_global_name()) + "\" ";
		}
	}

	const int version = use_compat ? TextResourceFormat::COMPAT_VERSION : TextResourceFormat::VERSION;
	const ResourceUID::ID uid = ResourceSaver::get_resource_id_for_path(local_path, true);
	in_file->store_string(tag + "format=" + itos(version) + TextResourceFormat::uid_attribute(uid));
	in_file->store_line("]\n");
}

void TextResourceWriter::_write_ext_resources(const Ref<FileAccess> &in_file) const {
	struct Declared {
		Ref<Resource> resource;
		String id;

		bool operator<(const Declared &in_other) const { return id.naturalnocasecmp_to(in_other.id) < 0; }
	};

	Vector<Declared> declared;
	for (const KeyValue<Ref<Resource>, String> &E : external_resources) {
		declared.push_back({ E.key, E.value });
	}
	declared.sort();

	for (const Declared &entry : declared) {
		const String path = entry.resource->get_path();
		const String uid = TextResourceFormat::uid_attribute(ResourceSaver::get_resource_id_for_path(path, false));
		in_file->store_string("[ext_resource type=\"" + entry.resource->get_save_class() + "\"" + uid + " path=\"" + path + "\" id=\"" + entry.id + "\"]\n");
	}
	if (!declared.is_empty()) {
		in_file->store_line(String());
	}
}

// A copied sub resource keeps the id of the original. Only the first one found
// may keep it.
void TextResourceWriter::_drop_repeated_ids(HashSet<String> &out_used) const {
	for (const List<Ref<Resource>>::Element *E = saved_resources.front(); E; E = E->next()) {
		const Ref<Resource> resource = E->get();
		// The last one is the main resource, which has no id in the file.
		if (!E->next() || !resource->is_built_in() || resource->get_scene_unique_id().is_empty()) {
			continue;
		}
		if (out_used.has(resource->get_scene_unique_id())) {
			resource->set_scene_unique_id("");
		} else {
			out_used.insert(resource->get_scene_unique_id());
		}
	}
}

// Every sub resource, then the main resource.
void TextResourceWriter::_write_sections(const Ref<FileAccess> &in_file) {
	HashSet<String> used_ids;
	_drop_repeated_ids(used_ids);

	bool has_nested_scene = false;
	for (const List<Ref<Resource>>::Element *E = saved_resources.front(); E; E = E->next()) {
		const Ref<Resource> resource = E->get();
		CONTINUE_IF(!resource_set.has(resource));
		if (!E->next()) {
			_write_main_resource(in_file, resource, has_nested_scene);
		} else if (_write_sub_resource(in_file, resource, used_ids)) {
			has_nested_scene = true;
		}
	}
}

// Returns true for a scene, whose nodes are written with it.
bool TextResourceWriter::_write_sub_resource(const Ref<FileAccess> &in_file, const Ref<Resource> &in_resource, HashSet<String> &io_used) {
	_write_sub_resource_tag(in_file, in_resource, io_used);
	_write_properties(in_file, in_resource, false);
	const bool is_scene = in_resource->is_class("Prefab");
	if (is_scene) {
		_write_nodes(in_resource, in_file);
	}
	in_file->store_line(String());
	return is_scene;
}

void TextResourceWriter::_write_main_resource(const Ref<FileAccess> &in_file, const Ref<Resource> &in_resource, bool in_has_nested_scene) {
	if (!in_resource->is_class("Prefab")) {
		in_file->store_line("[resource]");
		_write_properties(in_file, in_resource, false);
		return;
	}

	// A scene gets a `[resource]` tag only when something goes under it, so
	// that scenes without metadata stay as they were.
	bool tagged = _write_properties(in_file, in_resource, true);
	if (!tagged && in_has_nested_scene) {
		in_file->store_line("[resource]");
		tagged = true;
	}
	if (tagged) {
		in_file->store_string("\n");
	}
}

void TextResourceWriter::_write_sub_resource_tag(const Ref<FileAccess> &in_file, const Ref<Resource> &in_resource, HashSet<String> &io_used) {
	const String type = text_saved_class(in_resource);
	if (in_resource->get_scene_unique_id().is_empty()) {
		String fresh = type + "_" + Resource::generate_scene_unique_id();
		while (io_used.has(fresh)) {
			fresh = type + "_" + Resource::generate_scene_unique_id();
		}
		in_resource->set_scene_unique_id(fresh);
		io_used.insert(fresh);
	}

	const String id = in_resource->get_scene_unique_id();
	in_file->store_line("[sub_resource type=\"" + type + "\" id=\"" + id + "\"]");
	if (!takeover_prefix.is_empty()) {
		in_resource->set_path(takeover_prefix + id, true);
	}
	internal_resources[in_resource] = id;
#ifdef TOOLS_ENABLED
	in_resource->set_edited(false);
#endif
}

bool TextResourceWriter::_is_left_out(const String &in_name, bool in_is_scene) const {
	// The kept stand-ins are written through the properties they belong to,
	// and the nodes of a scene are written as tags.
	return (skip_editor && in_name.begins_with("__editor")) || in_name == META_PROPERTY_MISSING_RESOURCES || (in_is_scene && in_name == "_bundled");
}

Variant TextResourceWriter::_saved_value(const Ref<Resource> &in_resource, const PropertyInfo &in_property, const Dictionary &in_missing) const {
	Variant value;
	if (in_property.usage & PROPERTY_USAGE_RESOURCE_NOT_PERSISTENT) {
		if (const RBMap<PropertyKey, Variant>::Element *seen = non_persistent_map.find({ in_resource, in_property.name })) {
			value = seen->value();
		}
	} else {
		value = in_resource->get(in_property.name);
	}

	// A stand-in is written back unless the property has been set since.
	if (in_property.type == Variant::OBJECT && in_missing.has(in_property.name) && Ref<Resource>(value).is_null()) {
		value = in_missing[in_property.name];
	}
	return value;
}

// Writes `[resource]` before the first property when `in_needs_heading`, and
// returns whether it did.
bool TextResourceWriter::_write_properties(const Ref<FileAccess> &in_file, const Ref<Resource> &in_resource, bool in_needs_heading) {
	const bool is_scene = in_resource->is_class("Prefab");
	const Dictionary missing = in_resource->get_meta(META_MISSING_RESOURCES, Dictionary());
	bool wrote_heading = false;

	List<PropertyInfo> properties;
	in_resource->get_property_list(&properties);
	for (const PropertyInfo &property : properties) {
		const bool is_stored = (property.usage & PROPERTY_USAGE_STORAGE) || missing.has(property.name);
		if (!is_stored || _is_left_out(property.name, is_scene)) {
			continue;
		}
		const Variant value = _saved_value(in_resource, property, missing);
		if (text_is_implied(in_resource, property, value)) {
			continue;
		}

		const String text = _encode(value);
		if (in_needs_heading && !wrote_heading) {
			in_file->store_line("[resource]");
			wrote_heading = true;
		}
		in_file->store_string(property.name.property_name_encode() + " = " + text + "\n");
	}
	return wrote_heading;
}

String TextResourceWriter::_encode(const Variant &in_value) {
	String text;
	VariantWriter::write_to_string(in_value, text, true, _encode_reference, this, use_compat);
	return text;
}

String TextResourceWriter::_encode_reference(void *in_self, const Ref<Resource> &in_resource) {
	return static_cast<const TextResourceWriter *>(in_self)->_write_reference(in_resource);
}

String TextResourceWriter::_write_reference(const Ref<Resource> &in_resource) const {
	if (in_resource->get_meta(CACHED_NAME("_skip_save_"), false)) {
		return "null";
	}
	if (const String *id = external_resources.getptr(in_resource)) {
		return "ExtResource(\"" + *id + "\")";
	}
	if (const String *id = internal_resources.getptr(in_resource)) {
		return "SubResource(\"" + *id + "\")";
	}
	if (in_resource->is_built_in()) {
		RETURN_VALUE_AFTER_ERROR_MSG("null", "Resource was not pre cached for the resource section, bug?");
	}

	const String path = in_resource->get_path();
	// A reference to the file being saved would be circular.
	if (path == local_path) {
		return "null";
	}
	return "Resource(\"" + (relative_paths ? local_path.path_to_file(path) : path) + "\")";
}
