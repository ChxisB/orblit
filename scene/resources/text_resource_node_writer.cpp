/**************************************************************************/
/*  text_resource_node_writer.cpp                                         */

#include "scene/resources/text_resource_writer.h"
#include "scene/stage/entity.h"

static String text_quoted(const String &p_text) {
	return "\"" + p_text.c_escape() + "\"";
}

// A node path attribute, followed by the unique id path when there is one.
static String text_path_attribute(const char *p_prefix, const EntityPath &p_path, const char *p_ids_prefix, const PackedInt32Array &p_ids) {
	String text = p_prefix + text_quoted(String(p_path.simplified()));
	if (!p_ids.is_empty()) {
		text += p_ids_prefix + Variant(p_ids).get_construct_string();
	}
	return text;
}

// All on one line, as part of the tag. A node rarely has enough groups for
// that to make a diff hard to read.
static String text_groups_attribute(Vector<StringName> p_groups) {
	p_groups.sort_custom<StringName::AlphCompare>();
	String list;
	for (const StringName &group : p_groups) {
		if (!list.is_empty()) {
			list += ", ";
		}
		list += text_quoted(String(group));
	}
	return " groups=[" + list + "]";
}

// The `[node]` tag up to the attributes that may name a resource.
static String text_node_header(const Ref<SceneState> &p_state, int p_node) {
	String header = "[node name=" + text_quoted(String(p_state->get_entity_name(p_node)));
	const StringName type = p_state->get_entity_type(p_node);
	if (type != StringName()) {
		header += " type=\"" + String(type) + "\"";
	}
	const EntityPath parent = p_state->get_entity_path(p_node, true);
	if (parent != EntityPath()) {
		header += text_path_attribute(" parent=", parent, " parent_id_path=", p_state->get_node_parent_id_path(p_node));
	}
	const EntityPath owner = p_state->get_entity_owner_path(p_node);
	if (owner != EntityPath() && owner != EntityPath(".")) {
		header += text_path_attribute(" owner=", owner, " owner_uid_path=", p_state->get_node_owner_id_path(p_node));
	}

	const int index = p_state->get_entity_index(p_node);
	if (index >= 0) {
		header += " index=\"" + itos(index) + "\"";
	}
	const int unique_id = p_state->get_node_unique_id(p_node);
	if (unique_id != Entity::UNIQUE_SCENE_ID_UNASSIGNED) {
		header += " unique_id=" + itos(unique_id);
	}
	const Vector<String> deferred = p_state->get_node_deferred_nodepath_properties(p_node);
	if (!deferred.is_empty()) {
		header += " node_paths=" + Variant(deferred).get_construct_string();
	}
	const Vector<StringName> groups = p_state->get_entity_groups(p_node);
	if (!groups.is_empty()) {
		header += text_groups_attribute(groups);
	}
	return header;
}

// The `[connection]` tag up to the binds.
static String text_connection_header(const Ref<SceneState> &p_state, int p_index) {
	String header = "[connection signal=" + text_quoted(String(p_state->get_connection_signal(p_index)));
	header += " from=" + text_quoted(String(p_state->get_connection_source(p_index).simplified()));
	header += " to=" + text_quoted(String(p_state->get_connection_target(p_index).simplified()));
	header += " method=" + text_quoted(String(p_state->get_connection_method(p_index)));

	const int flags = p_state->get_connection_flags(p_index);
	if (flags != Object::CONNECT_PERSIST) {
		header += " flags=" + itos(flags);
	}
	const PackedInt32Array from_ids = p_state->get_connection_source_id_path(p_index);
	if (!from_ids.is_empty()) {
		header += " from_uid_path=" + Variant(from_ids).get_construct_string();
	}
	const PackedInt32Array to_ids = p_state->get_connection_target_id_path(p_index);
	if (!to_ids.is_empty()) {
		header += " to_uid_path=" + Variant(to_ids).get_construct_string();
	}
	const int unbinds = p_state->get_connection_unbinds(p_index);
	if (unbinds > 0) {
		header += " unbinds=" + itos(unbinds);
	}
	return header;
}

static void text_write_editables(const Ref<SceneState> &p_state, const Ref<FileAccess> &p_file) {
	const Vector<EntityPath> paths = p_state->get_editable_instances();
	if (!paths.is_empty()) {
		p_file->store_line(String());
	}
	for (const EntityPath &path : paths) {
		p_file->store_line("[editable path=" + text_quoted(String(path)) + "]");
	}
}

void TextResourceWriter::_write_nodes(const Ref<Prefab> &in_scene, const Ref<FileAccess> &in_file) {
	const Ref<SceneState> state = in_scene->get_state();
	const int count = state->get_entity_count();
	for (int i = 0; i < count; i++) {
		_write_node(state, i, in_file);
		if (i < count - 1) {
			in_file->store_line(String());
		}
	}
	_write_connections(state, in_file);
	text_write_editables(state, in_file);
}

void TextResourceWriter::_write_node(const Ref<SceneState> &in_state, int in_node, const Ref<FileAccess> &in_file) {
	in_file->store_string(text_node_header(in_state, in_node));
	const String placeholder = in_state->get_entity_instance_placeholder(in_node);
	if (!placeholder.is_empty()) {
		in_file->store_string(" instance_placeholder=");
		in_file->store_string(_encode(placeholder));
	}
	const Ref<Prefab> instance = in_state->get_entity_instance(in_node);
	if (instance.is_valid()) {
		in_file->store_string(" instance=");
		in_file->store_string(_encode(instance));
	}
	in_file->store_line("]");

	for (int i = 0; i < in_state->get_entity_property_count(in_node); i++) {
		const String value = _encode(in_state->get_entity_property_value(in_node, i));
		const String name = in_state->get_entity_property_name(in_node, i);
		in_file->store_string(name.property_name_encode() + " = " + value + "\n");
	}
}

void TextResourceWriter::_write_connections(const Ref<SceneState> &in_state, const Ref<FileAccess> &in_file) {
	const int count = in_state->get_connection_count();
	if (count > 0) {
		in_file->store_line(String());
	}
	for (int i = 0; i < count; i++) {
		in_file->store_string(text_connection_header(in_state, i));
		const Array binds = in_state->get_connection_binds(i);
		if (!binds.is_empty()) {
			in_file->store_string(" binds= " + _encode(binds));
		}
		in_file->store_line("]");
	}
}
