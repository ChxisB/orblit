/**************************************************************************/
/*  text_resource_node_reader.cpp                                         */

#include "core/error/error_macros.h"
#include "scene/resources/text_resource_reader.h"
#include "scene/stage/entity.h"

// The unique id path written beside a node path, empty when there is none.
static PackedInt32Array text_id_path(const VariantParser::Tag &p_tag, const char *p_field) {
	PackedInt32Array ids;
	if (const Variant *written = p_tag.fields.getptr(p_field)) {
		ids = *written;
	}
	return ids;
}

// Reads the node, connection and editable tags of one prefab, which is either
// the file itself or a prefab nested as a sub resource.
Ref<Prefab> TextResourceReader::_parse_node_tags(const Ref<Prefab> &in_scene) {
	const Ref<SceneState> state = in_scene->get_state();
	Step step = Step::NEXT;
	while (step == Step::NEXT) {
		if (next_tag.name == "node") {
			step = _parse_node(state);
		} else if (next_tag.name == "connection") {
			step = _parse_connection(state);
		} else if (next_tag.name == "editable") {
			step = _parse_editable(state);
		} else if (in_scene != prefab && (next_tag.name == "sub_resource" || next_tag.name == "resource")) {
			// A nested prefab ends where the resources that follow it begin.
			step = Step::DONE;
		} else {
			_fail(ERR_FILE_CORRUPT, vformat("Unknown tag '%s' in file", next_tag.name));
			step = Step::FAILED;
		}
	}
	return step == Step::DONE ? in_scene : Ref<Prefab>();
}

TextResourceReader::Step TextResourceReader::_parse_node(const Ref<SceneState> &in_state) {
	const int node = _add_node(in_state);
	if (node < 0) {
		return Step::FAILED;
	}
	_add_node_groups(in_state, node);
	return _parse_node_properties(in_state, node);
}

// Adds the current `node` tag. The order of the calls on the state fixes the
// order of the bundled tables, so it must not change.
int TextResourceReader::_add_node(const Ref<SceneState> &in_state) {
	if (!next_tag.fields.has("name")) {
		_fail(ERR_FILE_CORRUPT, "Missing 'name' field from node tag");
		return -1;
	}
	const int name = in_state->add_name(next_tag.fields["name"]);

	int parent = -1;
	if (const Variant *written = next_tag.fields.getptr("parent")) {
		EntityPath parent_path = *written;
		parent_path.prepend_period();
		parent = in_state->add_node_path(parent_path, text_id_path(next_tag, "parent_id_path"));
	}
	const int unique_id = _field_or("unique_id", Entity::UNIQUE_SCENE_ID_UNASSIGNED);
	// A node without a type comes from an instanced prefab.
	const int type = next_tag.fields.has("type") ? in_state->add_name(next_tag.fields["type"]) : int(SceneState::TYPE_INSTANTIATED);
	int instance = -1;
	if (_add_instance(in_state, parent, instance) != OK) {
		return -1;
	}

	// Without an owner field, a child belongs to the root. An override of an
	// instanced node has no owner.
	int owner = -1;
	if (next_tag.fields.has("owner")) {
		const PackedInt32Array ids = text_id_path(next_tag, "owner_uid_path");
		owner = in_state->add_node_path(next_tag.fields["owner"], ids);
	} else if (parent != -1 && !(type == SceneState::TYPE_INSTANTIATED && instance == -1)) {
		owner = 0;
	}

	const int index = _field_or("index", -1);
	return in_state->add_node(parent, owner, type, name, instance, index, unique_id);
}

Error TextResourceReader::_add_instance(const Ref<SceneState> &in_state, int in_parent, int &out_instance) {
	out_instance = -1;
	if (const Variant *instanced = next_tag.fields.getptr("instance")) {
		out_instance = in_state->add_value(*instanced);
		// The root of an inherited scene instances its base instead of a node.
		if (in_state->get_entity_count() == 0 && in_parent == -1) {
			in_state->set_base_scene(out_instance);
			out_instance = -1;
		}
	}
	if (const Variant *placeholder = next_tag.fields.getptr("instance_placeholder")) {
		const String path = *placeholder;
		const int value = in_state->add_value(path);
		if (in_state->get_entity_count() == 0) {
			return _fail(ERR_FILE_CORRUPT, "Instance Placeholder can't be used for inheritance");
		}
		out_instance = value | SceneState::FLAG_INSTANCE_IS_PLACEHOLDER;
	}
	return OK;
}

void TextResourceReader::_add_node_groups(const Ref<SceneState> &in_state, int in_node) {
	if (const Variant *written = next_tag.fields.getptr("groups")) {
		const Array groups = *written;
		for (const Variant &group : groups) {
			in_state->add_node_group(in_node, in_state->add_name(group));
		}
	}
}

TextResourceReader::Step TextResourceReader::_parse_node_properties(const Ref<SceneState> &in_state, int in_node) {
	// Node paths resolve once the whole tree exists, so their properties are
	// marked. Read the list now, while the current tag is still the node.
	HashSet<StringName> deferred;
	if (const Variant *written = next_tag.fields.getptr("node_paths")) {
		const Vector<String> paths = *written;
		for (const String &path : paths) {
			deferred.insert(path);
		}
	}

	while (true) {
		String name;
		Variant value;
		error = VariantParser::parse_tag_assign_eof(&stream, lines, error_text, next_tag, name, value, &parser);
		// A dependency that failed to load costs a property, not the scene.
		if (error != OK && error != ERR_FILE_MISSING_DEPENDENCIES) {
			RETURN_VALUE_IF_MSG(error != ERR_FILE_EOF, Step::FAILED, vformat("Parse Error: %s. [Resource file %s:%d]", error_names[error], local_path, lines));
			error = OK;
			return Step::DONE;
		}
		if (!name.is_empty()) {
			const StringName property = name;
			const int name_index = in_state->add_name(property);
			in_state->add_node_property(in_node, name_index, in_state->add_value(value), deferred.has(property));
		} else if (!next_tag.name.is_empty()) {
			return Step::NEXT;
		}
	}
}

TextResourceReader::Step TextResourceReader::_parse_connection(const Ref<SceneState> &in_state) {
	if (const char *field = _missing_field({ "from", "to", "signal", "method" })) {
		_fail(ERR_FILE_CORRUPT, vformat("Missing '%s' field from connection tag", field));
		return Step::FAILED;
	}
	const EntityPath from = next_tag.fields["from"];
	const EntityPath to = next_tag.fields["to"];
	const StringName method = next_tag.fields["method"];
	const StringName signal = next_tag.fields["signal"];
	const int flags = _field_or("flags", int(Object::CONNECT_PERSIST));
	const int unbinds = _field_or("unbinds", 0);

	Vector<int> binds;
	if (const Variant *written = next_tag.fields.getptr("binds")) {
		const Array values = *written;
		for (const Variant &bind : values) {
			binds.push_back(in_state->add_value(bind));
		}
	}

	// Separate statements, because the order fills the bundled tables.
	const int from_path = in_state->add_node_path(from.simplified(), text_id_path(next_tag, "from_uid_path"));
	const int to_path = in_state->add_node_path(to.simplified(), text_id_path(next_tag, "to_uid_path"));
	const int signal_name = in_state->add_name(signal);
	const int method_name = in_state->add_name(method);
	in_state->add_connection(from_path, to_path, signal_name, method_name, flags, unbinds, binds);
	return _read_following_tag();
}

TextResourceReader::Step TextResourceReader::_parse_editable(const Ref<SceneState> &in_state) {
	if (!next_tag.fields.has("path")) {
		_fail(ERR_FILE_CORRUPT, "Missing 'path' field from editable tag");
		return Step::FAILED;
	}
	const EntityPath path = next_tag.fields["path"];
	in_state->add_editable_instance(path.simplified());
	return _read_following_tag();
}

// Connection and editable tags carry no properties, so the next tag follows.
TextResourceReader::Step TextResourceReader::_read_following_tag() {
	error = VariantParser::parse_tag(&stream, lines, error_text, next_tag, &parser);
	if (error == OK) {
		return Step::NEXT;
	}
	RETURN_VALUE_IF_MSG(error != ERR_FILE_EOF, Step::FAILED, _get_error_string());
	error = OK;
	return Step::DONE;
}
