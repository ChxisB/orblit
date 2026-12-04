/**************************************************************************/
/*  scene_state_bundle.cpp                                                */

// The bundle is the dictionary a state is saved as: the name and value
// tables, then nodes and connections packed into int arrays. The order of the
// ints and of the keys is the file format.

#include "scene/resources/prefab.h"

#define PACKED_SCENE_VERSION 3

namespace {

// Reads a packed int array in order. Past the end it reads zero, so a damaged
// file cannot make a load read outside the array.
struct PackedIntReader {
	const Vector<int> &ints;
	int at = 0;

	int next() {
		return at < ints.size() ? ints[at++] : 0;
	}
};

template <typename T>
Array to_array(const Vector<T> &in_items) {
	Array array;
	array.resize(in_items.size());
	for (int i = 0; i < in_items.size(); i++) {
		array[i] = in_items[i];
	}
	return array;
}

template <typename T>
void from_array(const Array &in_array, Vector<T> &r_items) {
	r_items.resize(in_array.size());
	for (int i = 0; i < in_array.size(); i++) {
		r_items.write[i] = in_array[i];
	}
}

} // namespace

void SceneState::set_bundled_scene(const Dictionary &in_dictionary) {
	for (const char *key : { "names", "variants", "node_count", "nodes", "conn_count", "conns" }) {
		RETURN_IF(!in_dictionary.has(key));
	}
	const int version = in_dictionary.get("version", 1);
	RETURN_IF_MSG(version > PACKED_SCENE_VERSION, "Save format version too new.");

	const int node_count = in_dictionary["node_count"];
	const Vector<int> node_ints = in_dictionary["nodes"];
	RETURN_IF(node_ints.size() < node_count);
	const int connection_count = in_dictionary["conn_count"];
	const Vector<int> connection_ints = in_dictionary["conns"];
	RETURN_IF(connection_ints.size() < connection_count);

	// Whatever the dictionary leaves out stays as it was.
	const Vector<String> new_names = in_dictionary["names"];
	if (new_names.size()) {
		names.resize(new_names.size());
		for (int i = 0; i < new_names.size(); i++) {
			names.write[i] = new_names[i];
		}
	}
	from_array(in_dictionary["variants"], variants);

	PackedIntReader node_reader = { node_ints };
	nodes.resize(node_count);
	for (int i = 0; i < node_count; i++) {
		NodeData &node = nodes.write[i];
		node.parent = node_reader.next();
		node.owner = node_reader.next();
		node.type = node_reader.next();
		const uint32_t name_and_index = node_reader.next();
		node.name = name_and_index & NAME_MASK;
		node.index = int(name_and_index >> NAME_INDEX_BITS) - 1; // Stored as one more, zero for none.
		node.instance = node_reader.next();
		node.properties.resize(node_reader.next());
		for (int j = 0; j < node.properties.size(); j++) {
			node.properties.write[j].name = node_reader.next();
			node.properties.write[j].value = node_reader.next();
		}
		node.groups.resize(node_reader.next());
		for (int j = 0; j < node.groups.size(); j++) {
			node.groups.write[j] = node_reader.next();
		}
	}

	PackedIntReader connection_reader = { connection_ints };
	connections.resize(connection_count);
	for (int i = 0; i < connection_count; i++) {
		ConnectionData &connection = connections.write[i];
		connection.from = connection_reader.next();
		connection.to = connection_reader.next();
		connection.signal = connection_reader.next();
		connection.method = connection_reader.next();
		connection.flags = connection_reader.next();
		connection.binds.resize(connection_reader.next());
		for (int j = 0; j < connection.binds.size(); j++) {
			connection.binds.write[j] = connection_reader.next();
		}
		// Unbinds arrived in version 3.
		if (version >= 3) {
			connection.unbinds = connection_reader.next();
		}
	}

	if (in_dictionary.has("node_ids")) {
		ids = in_dictionary["node_ids"];
	}
	from_array(in_dictionary.get("node_paths", Array()), node_paths);
	// Id paths are no use without ids.
	from_array(ids.size() ? Array(in_dictionary.get("id_paths", Array())) : Array(), id_paths);
	if (in_dictionary.has("base_scene")) {
		base_scene_idx = in_dictionary["base_scene"];
	}
	from_array(in_dictionary.get("editable_instances", Array()), editable_instances);
}

Dictionary SceneState::get_bundled_scene() const {
	Vector<String> name_strings;
	for (const StringName &name : names) {
		name_strings.push_back(name);
	}

	Vector<int> node_ints;
	for (const NodeData &node : nodes) {
		node_ints.push_back(node.parent);
		node_ints.push_back(node.owner);
		node_ints.push_back(node.type);
		uint32_t name_and_index = node.name;
		// An index too large for its bits is left out.
		if (node.index < (1 << (32 - NAME_INDEX_BITS)) - 1) {
			name_and_index |= uint32_t(node.index + 1) << NAME_INDEX_BITS;
		}
		node_ints.push_back(name_and_index);
		node_ints.push_back(node.instance);
		node_ints.push_back(node.properties.size());
		for (const NodeData::Property &property : node.properties) {
			node_ints.push_back(property.name);
			node_ints.push_back(property.value);
		}
		node_ints.push_back(node.groups.size());
		node_ints.append_array(node.groups);
	}

	Vector<int> connection_ints;
	for (const ConnectionData &connection : connections) {
		connection_ints.push_back(connection.from);
		connection_ints.push_back(connection.to);
		connection_ints.push_back(connection.signal);
		connection_ints.push_back(connection.method);
		connection_ints.push_back(connection.flags);
		connection_ints.push_back(connection.binds.size());
		connection_ints.append_array(connection.binds);
		connection_ints.push_back(connection.unbinds);
	}

	Dictionary bundle;
	bundle["names"] = name_strings;
	bundle["variants"] = variants;
	bundle["node_count"] = nodes.size();
	bundle["nodes"] = node_ints;
	bundle["node_ids"] = ids;
	bundle["conn_count"] = connections.size();
	bundle["conns"] = connection_ints;
	bundle["node_paths"] = to_array(node_paths);
	bundle["id_paths"] = to_array(id_paths);
	bundle["editable_instances"] = to_array(editable_instances);
	if (base_scene_idx >= 0) {
		bundle["base_scene"] = base_scene_idx;
	}
	bundle["version"] = PACKED_SCENE_VERSION;
	return bundle;
}
