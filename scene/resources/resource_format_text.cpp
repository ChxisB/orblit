/**************************************************************************/
/*  resource_format_text.cpp                                              */

#include "resource_format_text.h"

#include "core/config/project_settings.h"
#include "core/error/error_macros.h"
#include "core/io/dir_access.h"
#include "core/io/missing_resource.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "scene/property_utils.h"
#include "scene/resources/prefab.h"

String ResourceLoaderText::_get_error_string() {
	return vformat("%s:%d - Parse Error: %s.", res_path, lines, error_text);
}

Ref<Resource> ResourceLoaderText::get_resource() {
	return resource;
}

Error ResourceLoaderText::_parse_sub_resource_dummy(DummyReadData *in_data_arg, VariantParser::Stream *in_stream, Ref<Resource> &out_res, int &line, String &out_err_str) {
	VariantParser::Token token;
	VariantParser::get_token(in_stream, token, line, out_err_str);
	if (token.type != VariantParser::TK_NUMBER && token.type != VariantParser::TK_STRING) {
		out_err_str = "Expected number (old style) or string (sub-resource index)";
		return ERR_PARSE_ERROR;
	}

	if (in_data_arg->no_placeholders) {
		out_res.unref();
	} else {
		String unique_id = token.value;

		if (!in_data_arg->resource_map.has(unique_id)) {
			out_err_str = "Found unique_id reference before mapping, sub-resources stored out of order in resource file";
			return ERR_PARSE_ERROR;
		}

		out_res = in_data_arg->resource_map[unique_id];
	}

	VariantParser::get_token(in_stream, token, line, out_err_str);
	if (token.type != VariantParser::TK_PARENTHESIS_CLOSE) {
		out_err_str = "Expected ')'";
		return ERR_PARSE_ERROR;
	}

	return OK;
}

Error ResourceLoaderText::_parse_ext_resource_dummy(DummyReadData *in_data_arg, VariantParser::Stream *in_stream, Ref<Resource> &out_res, int &line, String &out_err_str) {
	VariantParser::Token token;
	VariantParser::get_token(in_stream, token, line, out_err_str);
	if (token.type != VariantParser::TK_NUMBER && token.type != VariantParser::TK_STRING) {
		out_err_str = "Expected number (old style sub-resource index) or String (ext-resource ID)";
		return ERR_PARSE_ERROR;
	}

	if (in_data_arg->no_placeholders) {
		out_res.unref();
	} else {
		String id = token.value;

		RETURN_VALUE_IF(!in_data_arg->rev_external_resources.has(id), ERR_PARSE_ERROR);

		out_res = in_data_arg->rev_external_resources[id];
	}

	VariantParser::get_token(in_stream, token, line, out_err_str);
	if (token.type != VariantParser::TK_PARENTHESIS_CLOSE) {
		out_err_str = "Expected ')'";
		return ERR_PARSE_ERROR;
	}

	return OK;
}

Error ResourceLoaderText::_parse_sub_resource(VariantParser::Stream *in_stream, Ref<Resource> &out_res, int &line, String &out_err_str) {
	VariantParser::Token token;
	VariantParser::get_token(in_stream, token, line, out_err_str);
	if (token.type != VariantParser::TK_NUMBER && token.type != VariantParser::TK_STRING) {
		out_err_str = "Expected number (old style sub-resource index) or string";
		return ERR_PARSE_ERROR;
	}

	String id = token.value;
	RETURN_VALUE_IF(!int_resources.has(id), ERR_INVALID_PARAMETER);
	out_res = int_resources[id];

	VariantParser::get_token(in_stream, token, line, out_err_str);
	if (token.type != VariantParser::TK_PARENTHESIS_CLOSE) {
		out_err_str = "Expected ')'";
		return ERR_PARSE_ERROR;
	}

	return OK;
}

Error ResourceLoaderText::_parse_ext_resource(VariantParser::Stream *in_stream, Ref<Resource> &out_res, int &line, String &out_err_str) {
	VariantParser::Token token;
	VariantParser::get_token(in_stream, token, line, out_err_str);
	if (token.type != VariantParser::TK_NUMBER && token.type != VariantParser::TK_STRING) {
		out_err_str = "Expected number (old style sub-resource index) or String (ext-resource ID)";
		return ERR_PARSE_ERROR;
	}

	String id = token.value;
	Error err = OK;

	if (!ignore_resource_parsing) {
		if (!ext_resources.has(id)) {
			out_err_str = "Can't load cached ext-resource id: " + id;
			return ERR_PARSE_ERROR;
		}

		String path = ext_resources[id].path;
		String type = ext_resources[id].type;
		Ref<ResourceLoader::LoadToken> &load_token = ext_resources[id].load_token;

		if (load_token.is_valid()) { // If not valid, it's OK since then we know this load accepts broken dependencies.
			Ref<Resource> res = ResourceLoader::_load_complete(*load_token.ptr(), &err);
			if (res.is_null()) {
				if (!ResourceLoader::is_cleaning_tasks()) {
					if (ResourceLoader::get_abort_on_missing_resources()) {
						error = ERR_FILE_MISSING_DEPENDENCIES;
						error_text = "[ext_resource] referenced non-existent resource at: " + path;
						PRINT_ERROR(_get_error_string());
						err = error;
					} else {
						ResourceLoader::notify_dependency_error(local_path, path, type);
					}
				}
			} else {
				out_res = res;
			}
		} else {
			out_res = Ref<Resource>();
		}
#ifdef TOOLS_ENABLED
		if (out_res.is_null()) {
			// Hack to allow checking original path.
			out_res.instantiate();
			out_res->set_meta("__load_path__", ext_resources[id].path);
		}
#endif
	}

	VariantParser::get_token(in_stream, token, line, out_err_str);
	if (token.type != VariantParser::TK_PARENTHESIS_CLOSE) {
		out_err_str = "Expected ')'";
		return ERR_PARSE_ERROR;
	}

	return err;
}

Ref<Prefab> ResourceLoaderText::_parse_node_tag(const Ref<Prefab> &in_current_scene, VariantParser::ResourceParser &in_parser) {
	while (true) {
		if (next_tag.name == "node") {
			int parent = -1;
			int owner = -1;
			int type = -1;
			int name = -1;
			int instance = -1;
			int index = -1;
			int unique_id = Entity::UNIQUE_SCENE_ID_UNASSIGNED;

			if (next_tag.fields.has("name")) {
				name = in_current_scene->get_state()->add_name(next_tag.fields["name"]);
			} else {
				error = ERR_FILE_CORRUPT;
				error_text = "Missing 'name' field from node tag";
				RETURN_VALUE_AFTER_ERROR_MSG(Ref<Prefab>(), _get_error_string());
			}

			if (next_tag.fields.has("parent")) {
				EntityPath np = next_tag.fields["parent"];
				np.prepend_period();
				PackedInt32Array np_id;
				if (next_tag.fields.has("parent_id_path")) {
					np_id = next_tag.fields["parent_id_path"];
				}
				parent = in_current_scene->get_state()->add_node_path(np, np_id);
			}
			if (next_tag.fields.has("unique_id")) {
				unique_id = next_tag.fields["unique_id"];
			}

			if (next_tag.fields.has("type")) {
				type = in_current_scene->get_state()->add_name(next_tag.fields["type"]);
			} else {
				type = SceneState::TYPE_INSTANTIATED; //no type? assume this was instantiated
			}

			HashSet<StringName> path_properties;

			if (next_tag.fields.has("node_paths")) {
				Vector<String> paths = next_tag.fields["node_paths"];
				for (int i = 0; i < paths.size(); i++) {
					path_properties.insert(paths[i]);
				}
			}

			if (next_tag.fields.has("instance")) {
				instance = in_current_scene->get_state()->add_value(next_tag.fields["instance"]);

				if (in_current_scene->get_state()->get_entity_count() == 0 && parent == -1) {
					in_current_scene->get_state()->set_base_scene(instance);
					instance = -1;
				}
			}

			if (next_tag.fields.has("instance_placeholder")) {
				String path = next_tag.fields["instance_placeholder"];

				int path_v = in_current_scene->get_state()->add_value(path);

				if (in_current_scene->get_state()->get_entity_count() == 0) {
					error = ERR_FILE_CORRUPT;
					error_text = "Instance Placeholder can't be used for inheritance";
					RETURN_VALUE_AFTER_ERROR_MSG(Ref<Prefab>(), _get_error_string());
				}

				instance = path_v | SceneState::FLAG_INSTANCE_IS_PLACEHOLDER;
			}

			if (next_tag.fields.has("owner")) {
				PackedInt32Array np_id;
				if (next_tag.fields.has("owner_uid_path")) {
					np_id = next_tag.fields["owner_uid_path"];
				}
				owner = in_current_scene->get_state()->add_node_path(next_tag.fields["owner"], np_id);
			} else {
				if (parent != -1 && !(type == SceneState::TYPE_INSTANTIATED && instance == -1)) {
					owner = 0; //if no owner, owner is root
				}
			}

			if (next_tag.fields.has("index")) {
				index = next_tag.fields["index"];
			}

			int node_id = in_current_scene->get_state()->add_node(parent, owner, type, name, instance, index, unique_id);

			if (next_tag.fields.has("groups")) {
				Array groups = next_tag.fields["groups"];
				for (const Variant &group : groups) {
					in_current_scene->get_state()->add_node_group(node_id, in_current_scene->get_state()->add_name(group));
				}
			}

			while (true) {
				String assign;
				Variant value;

				error = VariantParser::parse_tag_assign_eof(&stream, lines, error_text, next_tag, assign, value, &in_parser);

				// ERR_FILE_MISSING_DEPENDENCIES = Resource loading error, just skip it.
				if (error && error != ERR_FILE_MISSING_DEPENDENCIES) {
					RETURN_VALUE_IF_MSG(
							error != ERR_FILE_EOF,
							Ref<Prefab>(),
							vformat("Parse Error: %s. [Resource file %s:%d]", error_names[error], res_path, lines));

					error = OK;
					return in_current_scene;
				}

				if (!assign.is_empty()) {
					StringName assign_name = assign;
					int nameidx = in_current_scene->get_state()->add_name(assign_name);
					int valueidx = in_current_scene->get_state()->add_value(value);
					in_current_scene->get_state()->add_node_property(node_id, nameidx, valueidx, path_properties.has(assign_name));
					//it's assignment
				} else if (!next_tag.name.is_empty()) {
					break;
				}
			}
		} else if (next_tag.name == "connection") {
			if (!next_tag.fields.has("from")) {
				error = ERR_FILE_CORRUPT;
				error_text = "Missing 'from' field from connection tag";
				RETURN_VALUE_AFTER_ERROR_MSG(Ref<Prefab>(), _get_error_string());
			}

			if (!next_tag.fields.has("to")) {
				error = ERR_FILE_CORRUPT;
				error_text = "Missing 'to' field from connection tag";
				RETURN_VALUE_AFTER_ERROR_MSG(Ref<Prefab>(), _get_error_string());
			}

			if (!next_tag.fields.has("signal")) {
				error = ERR_FILE_CORRUPT;
				error_text = "Missing 'signal' field from connection tag";
				RETURN_VALUE_AFTER_ERROR_MSG(Ref<Prefab>(), _get_error_string());
			}

			if (!next_tag.fields.has("method")) {
				error = ERR_FILE_CORRUPT;
				error_text = "Missing 'method' field from connection tag";
				RETURN_VALUE_AFTER_ERROR_MSG(Ref<Prefab>(), _get_error_string());
			}

			EntityPath from = next_tag.fields["from"];
			EntityPath to = next_tag.fields["to"];
			StringName method = next_tag.fields["method"];
			StringName signal = next_tag.fields["signal"];
			int flags = Object::CONNECT_PERSIST;
			int unbinds = 0;
			Array binds;

			PackedInt32Array from_id;
			if (next_tag.fields.has("from_uid_path")) {
				from_id = next_tag.fields["from_uid_path"];
			}

			PackedInt32Array to_id;
			if (next_tag.fields.has("to_uid_path")) {
				to_id = next_tag.fields["to_uid_path"];
			}

			if (next_tag.fields.has("flags")) {
				flags = next_tag.fields["flags"];
			}

			if (next_tag.fields.has("binds")) {
				binds = next_tag.fields["binds"];
			}

			if (next_tag.fields.has("unbinds")) {
				unbinds = next_tag.fields["unbinds"];
			}

			Vector<int> bind_ints;
			for (const Variant &bind : binds) {
				bind_ints.push_back(in_current_scene->get_state()->add_value(bind));
			}

			in_current_scene->get_state()->add_connection(
					in_current_scene->get_state()->add_node_path(from.simplified(), from_id),
					in_current_scene->get_state()->add_node_path(to.simplified(), to_id),
					in_current_scene->get_state()->add_name(signal),
					in_current_scene->get_state()->add_name(method),
					flags,
					unbinds,
					bind_ints);

			error = VariantParser::parse_tag(&stream, lines, error_text, next_tag, &in_parser);

			if (error) {
				RETURN_VALUE_IF_MSG(error != ERR_FILE_EOF, Ref<Prefab>(), _get_error_string());
				error = OK;
				return in_current_scene;
			}
		} else if (next_tag.name == "editable") {
			if (!next_tag.fields.has("path")) {
				error = ERR_FILE_CORRUPT;
				error_text = "Missing 'path' field from editable tag";
				RETURN_VALUE_AFTER_ERROR_MSG(Ref<Prefab>(), _get_error_string());
			}

			EntityPath path = next_tag.fields["path"];

			in_current_scene->get_state()->add_editable_instance(path.simplified());

			error = VariantParser::parse_tag(&stream, lines, error_text, next_tag, &in_parser);

			if (error) {
				RETURN_VALUE_IF_MSG(error != ERR_FILE_EOF, Ref<Prefab>(), _get_error_string());
				error = OK;
				return in_current_scene;
			}
			// If it's a nested prefab, and there's a resource after, we return without errors.
		} else if (in_current_scene != prefab && (next_tag.name == "sub_resource" || next_tag.name == "resource")) {
			return in_current_scene;
		} else {
			error = ERR_FILE_CORRUPT;
			error_text = vformat("Unknown tag '%s' in file", next_tag.name);
			RETURN_VALUE_AFTER_ERROR_MSG(Ref<Prefab>(), _get_error_string());
		}
	}
}

static int64_t skip_blanks(const uint8_t *in_text, int64_t in_size_arg, int64_t in_at) {
	while (in_at < in_size_arg && (in_text[in_at] == ' ' || in_text[in_at] == '\t')) {
		in_at++;
	}
	return in_at;
}

static int64_t next_line_start(const uint8_t *in_text, int64_t in_size_arg, int64_t in_at) {
	while (in_at < in_size_arg && in_text[in_at] != '\n' && in_text[in_at] != '\r') {
		in_at++;
	}
	return in_at + 1;
}

static bool has_prefix_at(const uint8_t *in_text, int64_t in_size_arg, int64_t in_at, const char *in_prefix) {
	const int64_t length = strlen(in_prefix);
	return in_at + length <= in_size_arg && memcmp(in_text + in_at, in_prefix, length) == 0;
}

// Each sub resource counts one. The nodes parse together into one Prefab, so they and the main resource count one between them. Ext resources load apart and do not count.
static int count_progress_units(const Vector<uint8_t> &in_text) {
	const uint8_t *text = in_text.ptr();
	const int64_t size = in_text.size();

	int total = 0;
	bool has_main_resource = false;
	int64_t at = 0;
	while (at < size) {
		const int64_t start = skip_blanks(text, size, at);
		if (has_prefix_at(text, size, start, "[sub_resource ")) {
			total++;
		} else if (!has_main_resource && (has_prefix_at(text, size, start, "[resource]") || has_prefix_at(text, size, start, "[node "))) {
			total++;
			has_main_resource = true;
		}
		at = next_line_start(text, size, start);
	}
	return total;
}

void ResourceLoaderText::_count_resources() {
	Ref<FileAccess> scan_f = FileAccess::open(f->get_path(), FileAccess::READ);
	if (scan_f.is_null()) {
		return;
	}

	// A line reader costs a locked stdio call for every byte, so the file is read once.
	resources_total = count_progress_units(scan_f->get_buffer(scan_f->get_length()));
	resource_current = 0;
}

Error ResourceLoaderText::load() {
	if (error != OK) {
		return error;
	}

	if (progress) {
		_count_resources();
	}

	while (true) {
		if (next_tag.name != "ext_resource") {
			break;
		}

		if (!next_tag.fields.has("path")) {
			error = ERR_FILE_CORRUPT;
			error_text = "Missing 'path' in external resource tag";
			RETURN_VALUE_AFTER_ERROR_MSG(error, _get_error_string());
		}

		if (!next_tag.fields.has("type")) {
			error = ERR_FILE_CORRUPT;
			error_text = "Missing 'type' in external resource tag";
			RETURN_VALUE_AFTER_ERROR_MSG(error, _get_error_string());
		}

		if (!next_tag.fields.has("id")) {
			error = ERR_FILE_CORRUPT;
			error_text = "Missing 'id' in external resource tag";
			RETURN_VALUE_AFTER_ERROR_MSG(error, _get_error_string());
		}

		String path = next_tag.fields["path"];
		String type = next_tag.fields["type"];
		String id = next_tag.fields["id"];

		if (next_tag.fields.has("uid")) {
			String uidt = next_tag.fields["uid"];
			ResourceUID::ID uid = ResourceUID::get_singleton()->text_to_id(uidt);
			if (uid != ResourceUID::INVALID_ID && ResourceUID::get_singleton()->has_id(uid)) {
				// If a UID is found and the path is valid, it will be used, otherwise, it falls back to the path.
				path = ResourceUID::get_singleton()->get_id_path(uid);
			} else {
#ifdef TOOLS_ENABLED
				// Silence a warning that can happen during the initial filesystem scan due to cache being regenerated.
				if (ResourceLoader::get_resource_uid(path) != uid) {
					PRINT_WARNING(String(res_path + ":" + itos(lines) + " - ext_resource, invalid UID: " + uidt + " - using text path instead: " + path).utf8().get_data());
				}
#else
				PRINT_WARNING(String(res_path + ":" + itos(lines) + " - ext_resource, invalid UID: " + uidt + " - using text path instead: " + path).utf8().get_data());
#endif
			}
		}

		if (!path.contains("://") && path.is_relative_path()) {
			// path is relative to file being loaded, so convert to a resource path
			path = ProjectSettings::get_singleton()->localize_path(local_path.get_base_dir().path_join(path));
		}

		if (remaps.has(path)) {
			path = remaps[path];
		}

		ext_resources[id].path = path;
		ext_resources[id].type = type;
		ext_resources[id].load_token = ResourceLoader::_load_start(path, type, use_sub_threads ? ResourceLoader::LOAD_THREAD_DISTRIBUTE : ResourceLoader::LOAD_THREAD_FROM_CURRENT, cache_mode_for_external);
		if (ext_resources[id].load_token.is_null()) {
			if (ResourceLoader::get_abort_on_missing_resources()) {
				error = ERR_FILE_CORRUPT;
				error_text = "[ext_resource] referenced non-existent resource at: " + path;
				RETURN_VALUE_AFTER_ERROR_MSG(error, _get_error_string());
			} else {
				ResourceLoader::notify_dependency_error(local_path, path, type);
			}
		}

		error = VariantParser::parse_tag(&stream, lines, error_text, next_tag, &rp);

		RETURN_VALUE_IF_MSG(error, error, _get_error_string());
	}

#ifdef TOOLS_ENABLED
	for (const KeyValue<String, ExtResource> &E : ext_resources) {
		// Remember ID for saving.
		Resource::set_resource_id_for_path(local_path, E.value.path, E.key);
	}
#endif

	while (true) {
		if (next_tag.name != "sub_resource") {
			break;
		}

		if (!next_tag.fields.has("type")) {
			error = ERR_FILE_CORRUPT;
			error_text = "Missing 'type' in external resource tag";
			RETURN_VALUE_AFTER_ERROR_MSG(error, _get_error_string());
		}

		if (!next_tag.fields.has("id")) {
			error = ERR_FILE_CORRUPT;
			error_text = "Missing 'id' in external resource tag";
			RETURN_VALUE_AFTER_ERROR_MSG(error, _get_error_string());
		}

		String type = next_tag.fields["type"];
		String id = next_tag.fields["id"];

		String path = local_path + "::" + id;

		Ref<Resource> res;
		bool do_assign = false;

		if (cache_mode == ResourceFormatLoader::CACHE_MODE_REPLACE && ResourceCache::has(path)) {
			//reuse existing
			Ref<Resource> cache = ResourceCache::get_ref(path);
			if (cache.is_valid() && cache->get_class() == type) {
				res = cache;
				res->reset_state();
				do_assign = true;
			}
		}

		Ref<MissingResource> missing_resource;

		if (res.is_null()) { //not reuse
			Ref<Resource> cache = ResourceCache::get_ref(path);
			if (cache_mode != ResourceFormatLoader::CACHE_MODE_IGNORE && cache.is_valid()) { //only if it doesn't exist
				//cached, do not assign
				res = cache;
			} else {
				//create

				Object *obj = ClassRegistry::instantiate(type);
				if (!obj) {
					if (ResourceLoader::is_creating_missing_resources_if_class_unavailable_enabled()) {
						missing_resource = heap_new(MissingResource);
						missing_resource->set_original_class(type);
						missing_resource->set_recording_properties(true);
						obj = missing_resource.ptr();
					} else {
						error_text = vformat("Can't create sub resource of type '%s'", type);
						PRINT_ERROR(_get_error_string());
						error = ERR_FILE_CORRUPT;
						return error;
					}
				}

				Resource *r = Object::cast_to<Resource>(obj);
				if (!r) {
					error_text = vformat("Can't create sub resource of type '%s' as it's not a resource type", type);
					PRINT_ERROR(_get_error_string());
					error = ERR_FILE_CORRUPT;
					return error;
				}

				res = Ref<Resource>(r);
				do_assign = true;
			}
		}

		resource_current++;

		if (progress && resources_total > 0) {
			*progress = resource_current / float(resources_total);
		}

		int_resources[id] = res; // Always assign int resources.
		if (do_assign) {
			if (cache_mode != ResourceFormatLoader::CACHE_MODE_IGNORE) {
				res->set_path(path, cache_mode == ResourceFormatLoader::CACHE_MODE_REPLACE);
			} else {
				res->set_path_cache(path);
			}
			res->set_scene_unique_id(id);
		}

		Dictionary missing_resource_properties;

		// A prefab that stores `_bundled` keeps its nodes there, so the node tags that follow are not its own.
		bool has_bundled = false;
		while (true) {
			String assign;
			Variant value;

			error = VariantParser::parse_tag_assign_eof(&stream, lines, error_text, next_tag, assign, value, &rp);

			RETURN_VALUE_IF_MSG(error, error, _get_error_string());

			if (assign == "_bundled") {
				has_bundled = true;
			}

			if (!assign.is_empty()) {
				if (do_assign) {
					bool set_valid = true;

					if (value.get_type() == Variant::OBJECT && missing_resource.is_null() && ResourceLoader::is_creating_missing_resources_if_class_unavailable_enabled()) {
						// If the property being set is a missing resource (and the parent is not),
						// then setting it will most likely not work.
						// Instead, save it as metadata.

						Ref<MissingResource> mr = value;
						if (mr.is_valid()) {
							missing_resource_properties[assign] = mr;
							set_valid = false;
						}
					}

					if (value.get_type() == Variant::ARRAY) {
						Array set_array = value;
						bool is_get_valid = false;
						Variant get_value = res->get(assign, &is_get_valid);
						if (is_get_valid && get_value.get_type() == Variant::ARRAY) {
							Array get_array = get_value;
							if (!set_array.is_same_typed(get_array)) {
								value = Array(set_array, get_array.get_element_type());
							}
						}
					}

					if (value.get_type() == Variant::DICTIONARY) {
						Dictionary set_dict = value;
						bool is_get_valid = false;
						Variant get_value = res->get(assign, &is_get_valid);
						if (is_get_valid && get_value.get_type() == Variant::DICTIONARY) {
							Dictionary get_dict = get_value;
							if (!set_dict.is_same_typed(get_dict)) {
								value = Dictionary(set_dict, get_dict.get_key_type(), get_dict.get_value_type());
							}
						}
					}

					if (set_valid) {
						res->set(assign, value);
					}
				}
				//it's assignment
			} else if (!next_tag.name.is_empty()) {
				if (type == "Prefab" && !has_bundled && next_tag.name == "node") {
					res = _parse_node_tag(res, rp);
				}

				error = OK;
				break;
			} else {
				error = ERR_FILE_CORRUPT;
				error_text = "Premature end of file while parsing [sub_resource]";
				RETURN_VALUE_AFTER_ERROR_MSG(error, _get_error_string());
			}
		}

		if (missing_resource.is_valid()) {
			missing_resource->set_recording_properties(false);
		}

		if (!missing_resource_properties.is_empty()) {
			res->set_meta(META_MISSING_RESOURCES, missing_resource_properties);
		}
	}

	if (is_scene) {
		prefab = ResourceLoader::get_resource_ref_override(local_path);
		if (prefab.is_null()) {
			prefab.instantiate();
		}
	}

	while (true) {
		if (next_tag.name != "resource") {
			break;
		}

		Ref<MissingResource> missing_resource;
		if (!is_scene) {
			resource = ResourceLoader::get_resource_ref_override(local_path);
			if (resource.is_null()) {
				Ref<Resource> cache = ResourceCache::get_ref(local_path);
				if (cache_mode == ResourceFormatLoader::CACHE_MODE_REPLACE && cache.is_valid() && cache->get_class() == res_type) {
					cache->reset_state();
					resource = cache;
				}

				if (resource.is_null()) {
					Object *obj = ClassRegistry::instantiate(res_type);
					if (!obj) {
						if (ResourceLoader::is_creating_missing_resources_if_class_unavailable_enabled()) {
							missing_resource = heap_new(MissingResource);
							missing_resource->set_original_class(res_type);
							missing_resource->set_recording_properties(true);
							obj = missing_resource.ptr();
						} else {
							error_text = vformat("Can't create sub resource of type '%s'", res_type);
							PRINT_ERROR(_get_error_string());
							error = ERR_FILE_CORRUPT;
							return error;
						}
					}

					Resource *r = Object::cast_to<Resource>(obj);
					if (!r) {
						error_text = vformat("Can't create sub resource of type '%s' as it's not a resource type", res_type);
						PRINT_ERROR(_get_error_string());
						error = ERR_FILE_CORRUPT;
						return error;
					}

					resource = Ref<Resource>(r);
				}
			}
		}

		Dictionary missing_resource_properties;

		while (true) {
			String assign;
			Variant value;

			error = VariantParser::parse_tag_assign_eof(&stream, lines, error_text, next_tag, assign, value, &rp);

			bool empty_assign = assign.is_empty();
			if (error) {
				if (error == ERR_FILE_EOF) {
					if (is_scene) {
						error_text = "Scene files need to have at least one node. None was found.";
						error = ERR_FILE_CORRUPT;
						PRINT_ERROR(_get_error_string());
						return error;
					}

				} else {
					PRINT_ERROR(_get_error_string());
					return error;
				}
				// EOF, Done parsing.
				error = OK;
				if (cache_mode != ResourceFormatLoader::CACHE_MODE_IGNORE) {
					if (!ResourceCache::has(res_path)) {
						resource->set_path(res_path);
					}
					resource->set_as_translation_remapped(translation_remapped);
				} else {
					resource->set_path_cache(res_path);
				}
				break;
			}

			if (!empty_assign) {
				bool set_valid = true;

				if (value.get_type() == Variant::OBJECT && missing_resource.is_null() && ResourceLoader::is_creating_missing_resources_if_class_unavailable_enabled()) {
					// If the property being set is a missing resource (and the parent is not),
					// then setting it will most likely not work.
					// Instead, save it as metadata.

					Ref<MissingResource> mr = value;
					if (mr.is_valid()) {
						missing_resource_properties[assign] = mr;
						set_valid = false;
					}
				}

				if (value.get_type() == Variant::ARRAY) {
					Array set_array = value;
					bool is_get_valid = false;
					Variant get_value = resource->get(assign, &is_get_valid);
					if (is_get_valid && get_value.get_type() == Variant::ARRAY) {
						Array get_array = get_value;
						if (!set_array.is_same_typed(get_array)) {
							value = Array(set_array, get_array.get_element_type());
						}
					}
				}

				if (value.get_type() == Variant::DICTIONARY) {
					Dictionary set_dict = value;
					bool is_get_valid = false;
					Variant get_value = resource->get(assign, &is_get_valid);
					if (is_get_valid && get_value.get_type() == Variant::DICTIONARY) {
						Dictionary get_dict = get_value;
						if (!set_dict.is_same_typed(get_dict)) {
							value = Dictionary(set_dict, get_dict.get_key_type(), get_dict.get_value_type());
						}
					}
				}

				if (set_valid) {
					if (is_scene) {
						prefab->set(assign, value);
					} else {
						resource->set(assign, value);
					}
				}
				//it's assignment
			} else if (!is_scene && !next_tag.name.is_empty()) {
				error = ERR_FILE_CORRUPT;
				error_text = "Extra tag found when parsing main resource file";
				RETURN_VALUE_AFTER_ERROR_MSG(error, _get_error_string());
			} else {
				break;
			}
		}

		resource_current++;

		if (progress && resources_total > 0) {
			*progress = resource_current / float(resources_total);
		}

		if (missing_resource.is_valid()) {
			missing_resource->set_recording_properties(false);
		}

		if (!missing_resource_properties.is_empty()) {
			if (is_scene) {
				prefab->set_meta(META_MISSING_RESOURCES, missing_resource_properties);
			} else {
				resource->set_meta(META_MISSING_RESOURCES, missing_resource_properties);
			}
		}

		if (!is_scene) {
			error = OK;
			return error;
		}
	}

	//for scene files

	if (next_tag.name == "node") {
		if (!is_scene) {
			error_text = "Unexpected 'node' tag in a resource file";
			PRINT_ERROR(_get_error_string());
			error = ERR_FILE_CORRUPT;
			return error;
		}

		prefab = _parse_node_tag(prefab, rp);

		if (prefab.is_null()) {
			return error;
		}

		error = OK;
		//get it here
		resource = prefab;
		if (cache_mode != ResourceFormatLoader::CACHE_MODE_IGNORE) {
			if (!ResourceCache::has(res_path)) {
				prefab->set_path(res_path);
			}
		} else {
			prefab->get_state()->set_path(res_path);
			prefab->set_path_cache(res_path);
		}

		resource_current++;

		if (progress && resources_total > 0) {
			*progress = resource_current / float(resources_total);
		}

		return error;
	} else {
		error_text = vformat("Unknown tag '%s' in file", next_tag.name);
		PRINT_ERROR(_get_error_string());
		error = ERR_FILE_CORRUPT;
		return error;
	}
}

int ResourceLoaderText::get_stage() const {
	return resource_current;
}

int ResourceLoaderText::get_stage_count() const {
	return resources_total; //+ext_resources;
}

void ResourceLoaderText::set_translation_remapped(bool in_remapped) {
	translation_remapped = in_remapped;
}

ResourceLoaderText::ResourceLoaderText(bool in_readahead) :
		stream(in_readahead), format_version(FORMAT_VERSION) {}

void ResourceLoaderText::get_dependencies(Ref<FileAccess> in_f, List<String> *in_dependencies, bool in_add_types) {
	open(in_f);
	ignore_resource_parsing = true;
	RETURN_IF(error != OK);

	while (next_tag.name == "ext_resource") {
		if (!next_tag.fields.has("type")) {
			error = ERR_FILE_CORRUPT;
			error_text = "Missing 'type' in external resource tag";
			PRINT_ERROR(_get_error_string());
			return;
		}

		if (!next_tag.fields.has("id")) {
			error = ERR_FILE_CORRUPT;
			error_text = "Missing 'id' in external resource tag";
			PRINT_ERROR(_get_error_string());
			return;
		}

		String path = next_tag.fields["path"];
		String type = next_tag.fields["type"];
		String fallback_path;

		bool using_uid = false;
		if (next_tag.fields.has("uid")) {
			// If uid exists, return uid in text format, not the path.
			String uidt = next_tag.fields["uid"];
			ResourceUID::ID uid = ResourceUID::get_singleton()->text_to_id(uidt);
			if (uid != ResourceUID::INVALID_ID) {
				fallback_path = path; // Used by Dependency Editor, in case uid path fails.
				path = ResourceUID::get_singleton()->id_to_text(uid);
				using_uid = true;
			}
		}

		if (!using_uid && !path.contains("://") && path.is_relative_path()) {
			// Path is relative to file being loaded, so convert to a resource path.
			path = ProjectSettings::get_singleton()->localize_path(local_path.get_base_dir().path_join(path));
		}

		if (in_add_types) {
			path += "::" + type;
		}
		if (!fallback_path.is_empty()) {
			if (!in_add_types) {
				path += "::"; // Ensure that path comes third, even if there is no type.
			}
			path += "::" + fallback_path;
		}

		in_dependencies->push_back(path);

		Error err = VariantParser::parse_tag(&stream, lines, error_text, next_tag, &rp);

		if (err) {
			print_line(error_text + " - " + itos(lines));
			error_text = "Unexpected end of file";
			PRINT_ERROR(_get_error_string());
			error = ERR_FILE_CORRUPT;
			return;
		}
	}
}

Error ResourceLoaderText::rename_dependencies(Ref<FileAccess> in_f, const String &in_path, const HashMap<String, String> &in_map) {
	open(in_f, true);
	RETURN_VALUE_IF(error != OK, error);
	ignore_resource_parsing = true;
	//FileAccess

	Ref<FileAccess> fw;

	String base_path = local_path.get_base_dir();

	uint64_t tag_end = f->get_position();

	while (true) {
		Error err = VariantParser::parse_tag(&stream, lines, error_text, next_tag, &rp);

		if (err != OK) {
			error = ERR_FILE_CORRUPT;
			PRINT_ERROR(_get_error_string());
			RETURN_VALUE_AFTER_ERROR(error);
		}

		if (next_tag.name != "ext_resource") {
			//nothing was done
			if (fw.is_null()) {
				return OK;
			}

			break;

		} else {
			if (fw.is_null()) {
				fw = FileAccess::open(in_path + ".depren", FileAccess::WRITE);

				if (res_uid == ResourceUID::INVALID_ID) {
					res_uid = ResourceSaver::get_resource_id_for_path(in_path);
				}

				String uid_text = "";
				if (res_uid != ResourceUID::INVALID_ID) {
					uid_text = " uid=\"" + ResourceUID::get_singleton()->id_to_text(res_uid) + "\"";
				}

				if (is_scene) {
					fw->store_line("[orb_scene format=" + itos(format_version) + uid_text + "]\n");
				} else {
					String script_res_text;
					if (!script_class.is_empty()) {
						script_res_text = "script_class=\"" + script_class + "\" ";
					}
					fw->store_line("[orb_resource type=\"" + res_type + "\" " + script_res_text + "format=" + itos(format_version) + uid_text + "]\n");
				}
			}

			if (!next_tag.fields.has("path") || !next_tag.fields.has("id") || !next_tag.fields.has("type")) {
				error = ERR_FILE_CORRUPT;
				RETURN_VALUE_AFTER_ERROR(error);
			}

			String path = next_tag.fields["path"];
			String id = next_tag.fields["id"];
			String type = next_tag.fields["type"];

			if (next_tag.fields.has("uid")) {
				String uidt = next_tag.fields["uid"];
				ResourceUID::ID uid = ResourceUID::get_singleton()->text_to_id(uidt);
				if (uid != ResourceUID::INVALID_ID && ResourceUID::get_singleton()->has_id(uid)) {
					// If a UID is found and the path is valid, it will be used, otherwise, it falls back to the path.
					path = ResourceUID::get_singleton()->get_id_path(uid);
				}
			}
			bool relative = false;
			if (!path.begins_with("res://")) {
				path = base_path.path_join(path).simplify_path();
				relative = true;
			}

			if (in_map.has(path)) {
				path = in_map[path];
			}

			if (relative) {
				//restore relative
				path = base_path.path_to_file(path);
			}

			String s = "[ext_resource type=\"" + type + "\"";

			ResourceUID::ID uid = ResourceSaver::get_resource_id_for_path(path);
			if (uid != ResourceUID::INVALID_ID) {
				s += " uid=\"" + ResourceUID::get_singleton()->id_to_text(uid) + "\"";
			}
			s += " path=\"" + path + "\" id=\"" + id + "\"]";
			fw->store_line(s); // Bundled.

			tag_end = f->get_position();
		}
	}

	f->seek(tag_end);

	const uint32_t buffer_size = 2048;
	uint8_t *buffer = (uint8_t *)alloca(buffer_size);
	uint32_t num_read;

	num_read = f->get_buffer(buffer, buffer_size);
	RETURN_VALUE_IF_MSG(num_read == UINT32_MAX, ERR_CANT_CREATE, "Failed to allocate memory for buffer.");
	RETURN_VALUE_IF(num_read == 0, ERR_FILE_CORRUPT);

	if (*buffer == '\n') {
		// Skip first newline character since we added one.
		if (num_read > 1) {
			fw->store_buffer(buffer + 1, num_read - 1);
		}
	} else {
		fw->store_buffer(buffer, num_read);
	}

	while (!f->eof_reached()) {
		num_read = f->get_buffer(buffer, buffer_size);
		fw->store_buffer(buffer, num_read);
	}

	bool all_ok = fw->get_error() == OK;

	if (!all_ok) {
		return ERR_CANT_CREATE;
	}

	return OK;
}

void ResourceLoaderText::open(Ref<FileAccess> in_f, bool in_skip_first_tag) {
	error = OK;

	lines = 1;
	f = in_f;

	// Skip UTF-8 BOM.
	{
		uint64_t pos = f->get_position();
		if (pos == 0 && f->get_length() > 3) {
			uint8_t bom[3] = {};
			if (f->get_buffer(&bom[0], 3) != 3 || bom[0] != 0xef || bom[1] != 0xbb || bom[2] != 0xbf) {
				f->seek(pos); // Wasn't a BOM; reset position.
			}
		}
	}

	stream.f = f;
	is_scene = false;
	ignore_resource_parsing = false;

	VariantParser::Tag tag;
	error = VariantParser::parse_tag(&stream, lines, error_text, tag);

	RETURN_IF_MSG(error, _get_error_string());

	if (tag.fields.has("format")) {
		format_version = tag.fields["format"];
		if (format_version > FORMAT_VERSION) {
			error_text = "Saved with newer format version";
			PRINT_ERROR(_get_error_string());
			error = ERR_FILE_UNRECOGNIZED;
			return;
		}
	} else {
		format_version = FORMAT_VERSION;
	}

	if (tag.name == "orb_scene") {
		is_scene = true;

	} else if (tag.name == "orb_resource") {
		if (!tag.fields.has("type")) {
			error_text = "Missing 'type' field in 'orb_resource' tag";
			PRINT_ERROR(_get_error_string());
			error = ERR_PARSE_ERROR;
			return;
		}

		if (tag.fields.has("script_class")) {
			script_class = tag.fields["script_class"];
		}

		res_type = tag.fields["type"];

	} else {
		error_text = vformat("Unrecognized file type '%s'", tag.name);
		PRINT_ERROR(_get_error_string());
		error = ERR_PARSE_ERROR;
		return;
	}

	if (tag.fields.has("uid")) {
		res_uid = ResourceUID::get_singleton()->text_to_id(tag.fields["uid"]);
	} else {
		res_uid = ResourceUID::INVALID_ID;
	}

	if (!in_skip_first_tag) {
		error = VariantParser::parse_tag(&stream, lines, error_text, next_tag, &rp);

		if (error) {
			error_text = "Unexpected end of file";
			PRINT_ERROR(_get_error_string());
			error = ERR_FILE_CORRUPT;
		}
	}

	rp.ext_func = _parse_ext_resources;
	rp.sub_func = _parse_sub_resources;
	rp.userdata = this;
}

Error ResourceLoaderText::get_classes_used(HashSet<StringName> *out_classes) {
	if (error) {
		return error;
	}

	ignore_resource_parsing = true;

	DummyReadData dummy_read;
	dummy_read.no_placeholders = true;
	VariantParser::ResourceParser rp_new;
	rp_new.ext_func = _parse_ext_resource_dummys;
	rp_new.sub_func = _parse_sub_resource_dummys;
	rp_new.userdata = &dummy_read;

	while (next_tag.name == "ext_resource") {
		error = VariantParser::parse_tag(&stream, lines, error_text, next_tag, &rp_new);

		RETURN_VALUE_IF_MSG(error, error, _get_error_string());
	}

	while (next_tag.name == "sub_resource" || next_tag.name == "resource") {
		if (next_tag.name == "sub_resource") {
			if (!next_tag.fields.has("type")) {
				error = ERR_FILE_CORRUPT;
				error_text = "Missing 'type' in external resource tag";
				RETURN_VALUE_AFTER_ERROR_MSG(error, _get_error_string());
			}

			out_classes->insert(next_tag.fields["type"]);

		} else {
			out_classes->insert(next_tag.fields["res_type"]);
		}

		while (true) {
			String assign;
			Variant value;

			error = VariantParser::parse_tag_assign_eof(&stream, lines, error_text, next_tag, assign, value, &rp_new);

			if (error) {
				RETURN_VALUE_IF_MSG(error != ERR_FILE_EOF, error, _get_error_string());

				return OK;
			}

			if (!assign.is_empty()) {
				continue;
			} else if (!next_tag.name.is_empty()) {
				error = OK;
				break;
			} else {
				error = ERR_FILE_CORRUPT;
				error_text = "Premature end of file while parsing [sub_resource]";
				RETURN_VALUE_AFTER_ERROR_MSG(error, _get_error_string());
			}
		}
	}

	while (next_tag.name == "node") {
		// This is a node, must save one more!

		if (!is_scene) {
			error = ERR_FILE_CORRUPT;
			error_text = "Unexpected 'node' tag in a resource file";
			RETURN_VALUE_AFTER_ERROR_MSG(error, _get_error_string());
		}

		if (next_tag.fields.has("type")) {
			out_classes->insert(next_tag.fields["type"]);
		}

		while (true) {
			String assign;
			Variant value;

			error = VariantParser::parse_tag_assign_eof(&stream, lines, error_text, next_tag, assign, value, &rp_new);

			// ERR_FILE_MISSING_DEPENDENCIES = Resource loading error, just skip it.
			if (error && error != ERR_FILE_MISSING_DEPENDENCIES) {
				RETURN_VALUE_IF_MSG(error != ERR_FILE_EOF, error, _get_error_string());

				return OK;
			}

			if (!assign.is_empty()) {
				continue;
			} else if (!next_tag.name.is_empty()) {
				error = OK;
				break;
			} else {
				error = ERR_FILE_CORRUPT;
				error_text = "Premature end of file while parsing [sub_resource]";
				RETURN_VALUE_AFTER_ERROR_MSG(error, _get_error_string());
			}
		}
	}

	return OK;
}

String ResourceLoaderText::recognize_script_class(Ref<FileAccess> in_f) {
	error = OK;

	lines = 1;
	f = in_f;

	stream.f = f;

	ignore_resource_parsing = true;

	VariantParser::Tag tag;
	Error err = VariantParser::parse_tag(&stream, lines, error_text, tag);

	RETURN_VALUE_IF_MSG(err, "", _get_error_string());

	if (tag.fields.has("format")) {
		int fmt = tag.fields["format"];
		if (fmt > FORMAT_VERSION) {
			error_text = "Saved with newer format version";
			RETURN_VALUE_AFTER_ERROR_MSG("", _get_error_string());
		}
	}

	if (tag.name != "orb_resource") {
		return "";
	}

	if (tag.fields.has("script_class")) {
		return tag.fields["script_class"];
	}

	return "";
}

String ResourceLoaderText::recognize(Ref<FileAccess> in_f) {
	error = OK;

	lines = 1;
	f = in_f;

	stream.f = f;

	ignore_resource_parsing = true;

	VariantParser::Tag tag;
	Error err = VariantParser::parse_tag(&stream, lines, error_text, tag);

	RETURN_VALUE_IF_MSG(err, "", _get_error_string());

	if (tag.fields.has("format")) {
		int fmt = tag.fields["format"];
		if (fmt > FORMAT_VERSION) {
			error_text = "Saved with newer format version";
			RETURN_VALUE_AFTER_ERROR_MSG("", _get_error_string());
		}
	}

	if (tag.name == "orb_scene") {
		return "Prefab";
	}

	if (tag.name != "orb_resource") {
		return "";
	}

	if (!tag.fields.has("type")) {
		error_text = "Missing 'type' field in 'orb_resource' tag";
		RETURN_VALUE_AFTER_ERROR_MSG("", _get_error_string());
	}

	return tag.fields["type"];
}

ResourceUID::ID ResourceLoaderText::get_uid(Ref<FileAccess> in_f) {
	error = OK;

	lines = 1;
	f = in_f;

	stream.f = f;

	ignore_resource_parsing = true;

	VariantParser::Tag tag;
	Error err = VariantParser::parse_tag(&stream, lines, error_text, tag);

	RETURN_VALUE_IF_MSG(err, ResourceUID::INVALID_ID, _get_error_string());

	if (tag.fields.has("uid")) { //field is optional
		String uidt = tag.fields["uid"];
		return ResourceUID::get_singleton()->text_to_id(uidt);
	}

	return ResourceUID::INVALID_ID;
}

/////////////////////

Ref<Resource> ResourceFormatLoaderText::load(const String &in_path, const String &in_original_path, Error *out_error_arg, bool in_use_sub_threads, float *out_progress, CacheMode in_cache_mode) {
	if (out_error_arg) {
		*out_error_arg = ERR_CANT_OPEN;
	}

	Error err;

	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ, &err);

	RETURN_VALUE_IF_MSG(err != OK, Ref<Resource>(), "Cannot open file '" + in_path + "'.");

	ResourceLoaderText loader;
	String path = !in_original_path.is_empty() ? in_original_path : in_path;
	switch (in_cache_mode) {
		case CACHE_MODE_IGNORE:
		case CACHE_MODE_REUSE:
		case CACHE_MODE_REPLACE:
			loader.cache_mode = in_cache_mode;
			loader.cache_mode_for_external = CACHE_MODE_REUSE;
			break;
		case CACHE_MODE_IGNORE_DEEP:
			loader.cache_mode = ResourceFormatLoader::CACHE_MODE_IGNORE;
			loader.cache_mode_for_external = in_cache_mode;
			break;
		case CACHE_MODE_REPLACE_DEEP:
			loader.cache_mode = ResourceFormatLoader::CACHE_MODE_REPLACE;
			loader.cache_mode_for_external = in_cache_mode;
			break;
	}
	loader.use_sub_threads = in_use_sub_threads;
	loader.local_path = ProjectSettings::get_singleton()->localize_path(path);
	loader.progress = out_progress;
	loader.res_path = loader.local_path;
	loader.open(f);
	err = loader.load();
	if (out_error_arg) {
		*out_error_arg = err;
	}
	if (err == OK) {
		return loader.get_resource();
	} else {
		return Ref<Resource>();
	}
}

void ResourceFormatLoaderText::get_recognized_extensions_for_type(const String &in_type_arg, List<String> *in_extensions) const {
	if (in_type_arg.is_empty()) {
		get_recognized_extensions(in_extensions);
		return;
	}

	if (ClassRegistry::is_parent_class("Prefab", in_type_arg)) {
		in_extensions->push_back("oscn");
	}

	if (ClassRegistry::is_parent_class("GraphScript", in_type_arg)) {
		in_extensions->push_back("ograph");
	}

	// Don't allow .ores for Prefabs or NativeExtension.
	if (in_type_arg != "Prefab" && in_type_arg != "NativeExtension") {
		in_extensions->push_back("ores");
	}
}

void ResourceFormatLoaderText::get_recognized_extensions(List<String> *in_extensions) const {
	in_extensions->push_back("oscn");
	in_extensions->push_back("ores");
	in_extensions->push_back("ograph");
}

bool ResourceFormatLoaderText::handles_type(const String &in_type_arg) const {
	return true;
}

void ResourceFormatLoaderText::get_classes_used(const String &in_path, HashSet<StringName> *out_classes) {
	const String type = get_resource_type(in_path);
	if (!type.is_empty()) {
		out_classes->insert(type);
	}

	// ...for anything else must test...

	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ);
	if (f.is_null()) {
		return; // Could not read.
	}

	ResourceLoaderText loader;
	loader.local_path = ProjectSettings::get_singleton()->localize_path(in_path);
	loader.res_path = loader.local_path;
	loader.open(f);
	loader.get_classes_used(out_classes);
}

String ResourceFormatLoaderText::get_resource_type(const String &in_path) const {
	const String ext = in_path.get_extension().to_lower();
	if (ext == "oscn") {
		return "Prefab";
	} else if (ext == "ograph") {
		return "GraphScript";
	} else if (ext != "ores") {
		return String();
	}

	// ...for anything else must test...

	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ);
	if (f.is_null()) {
		return ""; //could not read
	}

	ResourceLoaderText loader;
	loader.local_path = ProjectSettings::get_singleton()->localize_path(in_path);
	loader.res_path = loader.local_path;
	String r = loader.recognize(f);
	return r;
}

String ResourceFormatLoaderText::get_resource_script_class(const String &in_path) const {
	if (!in_path.has_extension("ores")) {
		return String();
	}

	// ...for anything else must test...

	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ);
	if (f.is_null()) {
		return ""; //could not read
	}

	ResourceLoaderText loader;
	loader.local_path = ProjectSettings::get_singleton()->localize_path(in_path);
	loader.res_path = loader.local_path;
	return loader.recognize_script_class(f);
}

ResourceUID::ID ResourceFormatLoaderText::get_resource_uid(const String &in_path) const {
	const String ext = in_path.get_extension().to_lower();
	if (ext != "oscn" && ext != "ores" && ext != "ograph") {
		return ResourceUID::INVALID_ID;
	}

	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ);
	if (f.is_null()) {
		return ResourceUID::INVALID_ID; //could not read
	}

	ResourceLoaderText loader;
	loader.local_path = ProjectSettings::get_singleton()->localize_path(in_path);
	loader.res_path = loader.local_path;
	return loader.get_uid(f);
}

bool ResourceFormatLoaderText::has_custom_uid_support() const {
	return true;
}

void ResourceFormatLoaderText::get_dependencies(const String &in_path, List<String> *in_dependencies, bool in_add_types) {
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ);
	if (f.is_null()) {
		RETURN_AFTER_ERROR();
	}

	ResourceLoaderText loader;
	loader.local_path = ProjectSettings::get_singleton()->localize_path(in_path);
	loader.res_path = loader.local_path;
	loader.get_dependencies(f, in_dependencies, in_add_types);
}

Error ResourceFormatLoaderText::rename_dependencies(const String &in_path, const HashMap<String, String> &in_map) {
	Error err = OK;
	{
		Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::READ);
		if (f.is_null()) {
			RETURN_VALUE_AFTER_ERROR(ERR_CANT_OPEN);
		}

		// The rewrite copies the rest of the file from the file's own position, so the stream must not read ahead.
		ResourceLoaderText loader(false);
		loader.local_path = ProjectSettings::get_singleton()->localize_path(in_path);
		loader.res_path = loader.local_path;
		err = loader.rename_dependencies(f, in_path, in_map);
	}

	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	if (err == OK && da->file_exists(in_path + ".depren")) {
		da->remove(in_path);
		da->rename(in_path + ".depren", in_path);
	}

	return err;
}

ResourceFormatLoaderText *ResourceFormatLoaderText::singleton = nullptr;

/*****************************************************************************************************/

String ResourceFormatSaverTextInstance::_write_resources(void *ud, const Ref<Resource> &in_resource) {
	ResourceFormatSaverTextInstance *rsi = static_cast<ResourceFormatSaverTextInstance *>(ud);
	return rsi->_write_resource(in_resource);
}

String ResourceFormatSaverTextInstance::_write_resource(const Ref<Resource> &res) {
	if (res->get_meta(CACHED_NAME("_skip_save_"), false)) {
		return "null";
	}

	if (external_resources.has(res)) {
		return "ExtResource(\"" + external_resources[res] + "\")";
	} else {
		if (internal_resources.has(res)) {
			return "SubResource(\"" + internal_resources[res] + "\")";
		} else if (!res->is_built_in()) {
			if (res->get_path() == local_path) { //circular reference attempt
				return "null";
			}
			//external resource
			String path = relative_paths ? local_path.path_to_file(res->get_path()) : res->get_path();
			return "Resource(\"" + path + "\")";
		} else {
			RETURN_VALUE_AFTER_ERROR_MSG("null", "Resource was not pre cached for the resource section, bug?");
			//internal resource
		}
	}
}

void ResourceFormatSaverTextInstance::_find_resources(const Variant &in_variant, bool in_main) {
	switch (in_variant.get_type()) {
		case Variant::OBJECT: {
			Ref<Resource> res = in_variant;

			if (res.is_null() || external_resources.has(res) || res->get_meta(CACHED_NAME("_skip_save_"), false)) {
				return;
			}

			if (!in_main && (!bundle_resources) && !res->is_built_in()) {
				if (res->get_path() == local_path) {
					PRINT_ERROR("Circular reference to resource being saved found: '" + local_path + "' will be null next time it's loaded.");
					return;
				}

				// Use a numeric ID as a base, because they are sorted in natural order before saving.
				// This increases the chances of thread loading to fetch them first.
				String id = itos(external_resources.size() + 1) + "_" + Resource::generate_scene_unique_id();
				external_resources[res] = id;
				return;
			}

			if (resource_set.has(res)) {
				return;
			}

			resource_set.insert(res);

			List<PropertyInfo> property_list;

			res->get_property_list(&property_list);
			property_list.sort();

			List<PropertyInfo>::Element *I = property_list.front();

			while (I) {
				PropertyInfo pi = I->get();

				if (pi.usage & PROPERTY_USAGE_STORAGE) {
					Variant v = res->get(I->get().name);

					if (pi.usage & PROPERTY_USAGE_RESOURCE_NOT_PERSISTENT) {
						NonPersistentKey npk;
						npk.base = res;
						npk.property = pi.name;
						non_persistent_map[npk] = v;

						Ref<Resource> sres = v;
						if (sres.is_valid()) {
							resource_set.insert(sres);
							saved_resources.push_back(sres);
						} else {
							_find_resources(v);
						}
					} else {
						_find_resources(v);
					}
				}

				I = I->next();
			}

			saved_resources.push_back(res); // Saved after, so the children it needs are available when loaded

		} break;
		case Variant::ARRAY: {
			Array varray = in_variant;
			_find_resources(varray.get_typed_script());
			for (const Variant &var : varray) {
				_find_resources(var);
			}

		} break;
		case Variant::DICTIONARY: {
			Dictionary d = in_variant;
			_find_resources(d.get_typed_key_script());
			_find_resources(d.get_typed_value_script());
			for (const KeyValue<Variant, Variant> &kv : d) {
				// A resource can be a key, so keys are searched too. The binary writer does the same in BinaryResourceWriter::find_resources.
				_find_resources(kv.key);
				_find_resources(kv.value);
			}
		} break;
		case Variant::PACKED_BYTE_ARRAY: {
			// Balance between compatibility and performance.
			if (use_compat && in_variant.operator PackedByteArray().size() > 64) {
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

static String _resource_get_class(Ref<Resource> in_resource) {
	Ref<MissingResource> missing_resource = in_resource;
	if (missing_resource.is_valid()) {
		return missing_resource->get_original_class();
	} else {
		return in_resource->get_class();
	}
}

void ResourceFormatSaverTextInstance::_parse_nodes(const Ref<Prefab> &curr_scene, const Ref<FileAccess> &in_file) {
	// If this is a scene, save nodes and connections!
	Ref<SceneState> state = curr_scene->get_state();
	for (int i = 0; i < state->get_entity_count(); i++) {
		StringName type = state->get_entity_type(i);
		StringName name = state->get_entity_name(i);
		int index = state->get_entity_index(i);
		int unique_id = state->get_node_unique_id(i);
		EntityPath parent_path = state->get_entity_path(i, true);
		PackedInt32Array parent_id_path = state->get_node_parent_id_path(i);
		PackedInt32Array owner_id_path = state->get_node_owner_id_path(i);
		EntityPath owner = state->get_entity_owner_path(i);
		Ref<Prefab> instance = state->get_entity_instance(i);
		String instance_placeholder = state->get_entity_instance_placeholder(i);
		Vector<StringName> groups = state->get_entity_groups(i);
		Vector<String> deferred_node_paths = state->get_node_deferred_nodepath_properties(i);

		String header = "[node";
		header += " name=\"" + String(name).c_escape() + "\"";
		if (type != StringName()) {
			header += " type=\"" + String(type) + "\"";
		}
		if (parent_path != EntityPath()) {
			header += " parent=\"" + String(parent_path.simplified()).c_escape() + "\"";
			if (parent_id_path.size()) {
				header += " parent_id_path=" + Variant(parent_id_path).get_construct_string();
			}
		}

		if (owner != EntityPath() && owner != EntityPath(".")) {
			header += " owner=\"" + String(owner.simplified()).c_escape() + "\"";
			if (owner_id_path.size()) {
				header += " owner_uid_path=" + Variant(owner_id_path).get_construct_string();
			}
		}
		if (index >= 0) {
			header += " index=\"" + itos(index) + "\"";
		}

		if (unique_id != Entity::UNIQUE_SCENE_ID_UNASSIGNED) {
			header += " unique_id=" + itos(unique_id) + "";
		}

		if (deferred_node_paths.size()) {
			header += " node_paths=" + Variant(deferred_node_paths).get_construct_string();
		}

		if (groups.size()) {
			// Write all groups on the same line as they're part of a section header.
			// This improves readability while not impacting VCS friendliness too much,
			// since it's rare to have more than 5 groups assigned to a single node.
			groups.sort_custom<StringName::AlphCompare>();
			String sgroups = " groups=[";
			for (int j = 0; j < groups.size(); j++) {
				sgroups += "\"" + String(groups[j]).c_escape() + "\"";
				if (j < groups.size() - 1) {
					sgroups += ", ";
				}
			}
			sgroups += "]";
			header += sgroups;
		}

		in_file->store_string(header);

		if (!instance_placeholder.is_empty()) {
			String vars;
			in_file->store_string(" instance_placeholder=");
			VariantWriter::write_to_string(instance_placeholder, vars, true, _write_resources, this, use_compat);
			in_file->store_string(vars);
		}

		if (instance.is_valid()) {
			String vars;
			in_file->store_string(" instance=");
			VariantWriter::write_to_string(instance, vars, true, _write_resources, this, use_compat);
			in_file->store_string(vars);
		}

		in_file->store_line("]");

		for (int j = 0; j < state->get_entity_property_count(i); j++) {
			String vars;
			VariantWriter::write_to_string(state->get_entity_property_value(i, j), vars, true, _write_resources, this, use_compat);

			in_file->store_string(String(state->get_entity_property_name(i, j)).property_name_encode() + " = " + vars + "\n");
		}

		if (i < state->get_entity_count() - 1) {
			in_file->store_line(String());
		}
	}

	for (int i = 0; i < state->get_connection_count(); i++) {
		if (i == 0) {
			in_file->store_line("");
		}

		String connstr = "[connection";
		connstr += " signal=\"" + String(state->get_connection_signal(i)).c_escape() + "\"";
		connstr += " from=\"" + String(state->get_connection_source(i).simplified()).c_escape() + "\"";
		connstr += " to=\"" + String(state->get_connection_target(i).simplified()).c_escape() + "\"";
		connstr += " method=\"" + String(state->get_connection_method(i)).c_escape() + "\"";
		int flags = state->get_connection_flags(i);
		if (flags != Object::CONNECT_PERSIST) {
			connstr += " flags=" + itos(flags);
		}

		{
			PackedInt32Array from_idp = state->get_connection_source_id_path(i);
			if (from_idp.size()) {
				connstr += " from_uid_path=" + Variant(from_idp).get_construct_string();
			}
		}

		{
			PackedInt32Array to_idp = state->get_connection_target_id_path(i);
			if (to_idp.size()) {
				connstr += " to_uid_path=" + Variant(to_idp).get_construct_string();
			}
		}

		int unbinds = state->get_connection_unbinds(i);
		if (unbinds > 0) {
			connstr += " unbinds=" + itos(unbinds);
		}

		Array binds = state->get_connection_binds(i);
		in_file->store_string(connstr);
		if (binds.size()) {
			String vars;
			VariantWriter::write_to_string(binds, vars, true, _write_resources, this, use_compat);
			in_file->store_string(" binds= " + vars);
		}

		in_file->store_line("]");
	}

	Vector<EntityPath> editable_instances = state->get_editable_instances();
	for (int i = 0; i < editable_instances.size(); i++) {
		if (i == 0) {
			in_file->store_line("");
		}
		in_file->store_line("[editable path=\"" + editable_instances[i].operator String().c_escape() + "\"]");
	}
}

Error ResourceFormatSaverTextInstance::save(const String &in_path, const Ref<Resource> &in_resource, uint32_t in_flags_arg) {
	Resource::seed_scene_unique_id(in_path.hash()); // Seeding for save path should make it deterministic for importers.

	if (in_path.ends_with(".oscn")) {
		prefab = in_resource;
	}

	Error err;
	Ref<FileAccess> f = FileAccess::open(in_path, FileAccess::WRITE, &err);
	RETURN_VALUE_IF_MSG(err, ERR_CANT_OPEN, "Cannot save file '" + in_path + "'.");
	Ref<FileAccess> _fref(f);

	local_path = ProjectSettings::get_singleton()->localize_path(in_path);

	relative_paths = in_flags_arg & ResourceSaver::FLAG_RELATIVE_PATHS;
	skip_editor = in_flags_arg & ResourceSaver::FLAG_OMIT_EDITOR_PROPERTIES;
	bundle_resources = in_flags_arg & ResourceSaver::FLAG_BUNDLE_RESOURCES;
	takeover_paths = in_flags_arg & ResourceSaver::FLAG_REPLACE_SUBRESOURCE_PATHS;
	if (!in_path.begins_with("res://")) {
		takeover_paths = false;
	}

	// Save resources.
	use_compat = true; // _find_resources() changes this.
	_find_resources(in_resource, true);

	if (prefab.is_valid()) {
		// Add instances to external resources if saving a prefab.
		for (int i = 0; i < prefab->get_state()->get_entity_count(); i++) {
			if (prefab->get_state()->is_entity_instance_placeholder(i)) {
				continue;
			}

			Ref<Prefab> instance = prefab->get_state()->get_entity_instance(i);
			if (instance.is_valid() && !external_resources.has(instance)) {
				int index = external_resources.size() + 1;
				external_resources[instance] = itos(index) + "_" + Resource::generate_scene_unique_id(); // Keep the order for improved thread loading performance.
			}
		}
	}

	{
		String title = prefab.is_valid() ? "[orb_scene " : "[orb_resource ";
		if (prefab.is_null()) {
			title += "type=\"" + _resource_get_class(in_resource) + "\" ";
			Ref<Script> script = in_resource->get_script();
			if (script.is_valid() && script->get_global_name()) {
				title += "script_class=\"" + String(script->get_global_name()) + "\" ";
			}
		}

		title += "format=" + itos(use_compat ? ResourceLoaderText::FORMAT_VERSION_COMPAT : ResourceLoaderText::FORMAT_VERSION) + "";

		ResourceUID::ID uid = ResourceSaver::get_resource_id_for_path(local_path, true);

		if (uid != ResourceUID::INVALID_ID) {
			title += " uid=\"" + ResourceUID::get_singleton()->id_to_text(uid) + "\"";
		}

		f->store_string(title);
		f->store_line("]\n"); // One empty line.
	}

#ifdef TOOLS_ENABLED
	// Keep order from cached ids.
	HashSet<String> cached_ids_found;
	for (KeyValue<Ref<Resource>, String> &E : external_resources) {
		String cached_id = E.key->get_id_for_path(local_path);
		if (cached_id.is_empty() || cached_ids_found.has(cached_id)) {
			int sep_pos = E.value.find_char('_');
			if (sep_pos != -1) {
				E.value = E.value.substr(0, sep_pos + 1); // Keep the order found, for improved thread loading performance.
			} else {
				E.value = "";
			}

		} else {
			E.value = cached_id;
			cached_ids_found.insert(cached_id);
		}
	}
	// Create IDs for non cached resources.
	for (KeyValue<Ref<Resource>, String> &E : external_resources) {
		if (cached_ids_found.has(E.value)) { // Already cached, go on.
			continue;
		}

		String attempt;
		while (true) {
			attempt = E.value + Resource::generate_scene_unique_id();
			if (!cached_ids_found.has(attempt)) {
				break;
			}
		}

		cached_ids_found.insert(attempt);
		E.value = attempt;
		// Update also in resource.
		Ref<Resource> res = E.key;
		res->set_id_for_path(local_path, attempt);
	}
#else
	// Make sure to start from one, as it makes format more readable.
	int counter = 1;
	for (KeyValue<Ref<Resource>, String> &E : external_resources) {
		E.value = itos(counter++);
	}
#endif

	Vector<ResourceSort> sorted_er;

	for (const KeyValue<Ref<Resource>, String> &E : external_resources) {
		ResourceSort rs;
		rs.resource = E.key;
		rs.id = E.value;
		sorted_er.push_back(rs);
	}

	sorted_er.sort();

	for (int i = 0; i < sorted_er.size(); i++) {
		String p = sorted_er[i].resource->get_path();

		String s = "[ext_resource type=\"" + sorted_er[i].resource->get_save_class() + "\"";

		ResourceUID::ID uid = ResourceSaver::get_resource_id_for_path(p, false);
		if (uid != ResourceUID::INVALID_ID) {
			s += " uid=\"" + ResourceUID::get_singleton()->id_to_text(uid) + "\"";
		}
		s += " path=\"" + p + "\" id=\"" + sorted_er[i].id + "\"]\n";
		f->store_string(s); // Bundled.
	}

	if (external_resources.size()) {
		f->store_line(String()); // Separate.
	}

	HashSet<String> used_unique_ids;

	for (List<Ref<Resource>>::Element *E = saved_resources.front(); E; E = E->next()) {
		Ref<Resource> res = E->get();
		if (E->next() && res->is_built_in()) {
			if (!res->get_scene_unique_id().is_empty()) {
				if (used_unique_ids.has(res->get_scene_unique_id())) {
					res->set_scene_unique_id(""); // Repeated.
				} else {
					used_unique_ids.insert(res->get_scene_unique_id());
				}
			}
		}
	}

	bool first_meta = true;
	bool has_nested_scene = false;
	for (List<Ref<Resource>>::Element *E = saved_resources.front(); E; E = E->next()) {
		Ref<Resource> res = E->get();
		CONTINUE_IF(!resource_set.has(res));
		bool main = (E->next() == nullptr);

		bool is_scene = res->is_class("Prefab");
		if (main && !is_scene) {
			f->store_line("[resource]");
		} else if (!main) {
			String line = "[sub_resource ";
			if (res->get_scene_unique_id().is_empty()) {
				String new_id;
				while (true) {
					new_id = _resource_get_class(res) + "_" + Resource::generate_scene_unique_id();

					if (!used_unique_ids.has(new_id)) {
						break;
					}
				}

				res->set_scene_unique_id(new_id);
				used_unique_ids.insert(new_id);
			}

			String id = res->get_scene_unique_id();
			line += "type=\"" + _resource_get_class(res) + "\" id=\"" + id;
			f->store_line(line + "\"]");
			if (takeover_paths) {
				res->set_path(in_path + "::" + id, true);
			}

			internal_resources[res] = id;
#ifdef TOOLS_ENABLED
			res->set_edited(false);
#endif
		}

		Dictionary missing_resource_properties = res->get_meta(META_MISSING_RESOURCES, Dictionary());

		List<PropertyInfo> property_list;
		res->get_property_list(&property_list);
		for (const PropertyInfo &pi : property_list) {
			String name = pi.name;
			if (skip_editor && name.begins_with("__editor")) {
				continue;
			}

			if (name == META_PROPERTY_MISSING_RESOURCES) {
				continue;
			}

			if (is_scene && name == "_bundled") {
				continue;
			}

			if (pi.usage & PROPERTY_USAGE_STORAGE || missing_resource_properties.has(pi.name)) {
				Variant value;
				if (pi.usage & PROPERTY_USAGE_RESOURCE_NOT_PERSISTENT) {
					NonPersistentKey npk;
					npk.base = res;
					npk.property = name;
					if (non_persistent_map.has(npk)) {
						value = non_persistent_map[npk];
					}
				} else {
					value = res->get(name);
				}

				if (pi.type == Variant::OBJECT && missing_resource_properties.has(pi.name)) {
					// Was this missing resource overridden? If so do not save the old value.
					Ref<Resource> ures = value;
					if (ures.is_null()) {
						value = missing_resource_properties[pi.name];
					}
				}

				bool is_script = name == CoreStringName(script);
				Variant default_value = is_script ? Variant() : PropertyUtils::get_property_default_value(res.ptr(), name);

				if (default_value.get_type() != Variant::NIL && bool(Variant::evaluate(Variant::OP_EQUAL, value, default_value))) {
					continue;
				}

				if (pi.type == Variant::OBJECT && value.is_zero() && !(pi.usage & PROPERTY_USAGE_STORE_IF_NULL)) {
					continue;
				}

				String vars;
				VariantWriter::write_to_string(value, vars, true, _write_resources, this, use_compat);

				// This is here to avoid a change in all old scenes that didn't have have metadata support
				// The scenes only need to have a resource tag if they have metadata
				if (is_scene && main && first_meta) {
					f->store_line("[resource]");
					first_meta = false;
				}
				f->store_string(name.property_name_encode() + " = " + vars + "\n");
			}
		}

		if (!main && is_scene && res.is_valid()) {
			_parse_nodes(res, f);
			has_nested_scene = true;
		}

		if (is_scene && main && first_meta && has_nested_scene) {
			f->store_line("[resource]");
			first_meta = false;
		}

		if (E->next()) {
			f->store_line(String());
		}
	}

	if (!first_meta) {
		f->store_string("\n");
	}

	if (prefab.is_valid()) {
		_parse_nodes(prefab, f);
	}

	if (f->get_error() != OK && f->get_error() != ERR_FILE_EOF) {
		return ERR_CANT_CREATE;
	}

	return OK;
}

Error ResourceLoaderText::set_uid(Ref<FileAccess> in_f, ResourceUID::ID in_uid) {
	open(in_f, true);
	RETURN_VALUE_IF(error != OK, error);
	ignore_resource_parsing = true;

	Ref<FileAccess> fw;

	fw = FileAccess::open(local_path + ".uidren", FileAccess::WRITE);
	if (is_scene) {
		fw->store_string("[orb_scene format=" + itos(format_version) + " uid=\"" + ResourceUID::get_singleton()->id_to_text(in_uid) + "\"]");
	} else {
		String script_res_text;
		if (!script_class.is_empty()) {
			script_res_text = "script_class=\"" + script_class + "\" ";
		}

		fw->store_string("[orb_resource type=\"" + res_type + "\" " + script_res_text + "format=" + itos(format_version) + " uid=\"" + ResourceUID::get_singleton()->id_to_text(in_uid) + "\"]");
	}

	uint8_t c = f->get_8();
	while (!f->eof_reached()) {
		fw->store_8(c);
		c = f->get_8();
	}

	bool all_ok = fw->get_error() == OK;

	if (!all_ok) {
		return ERR_CANT_CREATE;
	}

	return OK;
}

Error ResourceFormatSaverText::save(const Ref<Resource> &in_resource, const String &in_path, uint32_t in_flags_arg) {
	if (in_path.ends_with(".oscn") && Ref<Prefab>(in_resource).is_null()) {
		return ERR_FILE_UNRECOGNIZED;
	}
	if (in_path.ends_with(".ograph") && !in_resource->is_class("GraphScript")) {
		return ERR_FILE_UNRECOGNIZED;
	}

	ResourceFormatSaverTextInstance saver;
	return saver.save(in_path, in_resource, in_flags_arg);
}

Error ResourceFormatSaverText::set_uid(const String &in_path, ResourceUID::ID in_uid) {
	String lc = in_path.to_lower();
	if (!lc.ends_with(".oscn") && !lc.ends_with(".ores") && !lc.ends_with(".ograph")) {
		return ERR_FILE_UNRECOGNIZED;
	}

	String local_path = ProjectSettings::get_singleton()->localize_path(in_path);
	Error err = OK;
	{
		Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::READ);
		if (file.is_null()) {
			RETURN_VALUE_AFTER_ERROR(ERR_CANT_OPEN);
		}

		ResourceLoaderText loader;
		loader.local_path = local_path;
		loader.res_path = loader.local_path;
		err = loader.set_uid(file, in_uid);
	}

	if (err == OK) {
		Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_RESOURCES);
		da->remove(local_path);
		da->rename(local_path + ".uidren", local_path);
	}

	return err;
}

bool ResourceFormatSaverText::recognize(const Ref<Resource> &in_resource) const {
	return true; // All resources recognized!
}

void ResourceFormatSaverText::get_recognized_extensions(const Ref<Resource> &in_resource, List<String> *in_extensions) const {
	if (Ref<Prefab>(in_resource).is_valid()) {
		in_extensions->push_back("oscn"); // Text scene.
	} else if (in_resource.is_valid() && in_resource->is_class("GraphScript")) {
		in_extensions->push_back("ograph"); // Text graph script.
	} else {
		in_extensions->push_back("ores"); // Text resource.
	}
}

ResourceFormatSaverText *ResourceFormatSaverText::singleton = nullptr;
ResourceFormatSaverText::ResourceFormatSaverText() {
	singleton = this;
}
