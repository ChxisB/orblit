/**************************************************************************/
/*  prefab.cpp                                                            */

// Reading and building a SceneState, and the Prefab resource that holds one.
// Packing, instancing and the bundle format have their own files.

#include "prefab.h"

#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"

#ifdef TOOLS_ENABLED
SceneState::InstantiationWarningNotify SceneState::instantiation_warn_notify = nullptr;
#endif

bool SceneState::disable_placeholders = false;

void SceneState::set_disable_placeholders(bool in_disable) {
	disable_placeholders = in_disable;
}

bool SceneState::_is_root(const NodeData &in_node) {
	return in_node.parent < 0 || in_node.parent == NO_PARENT_SAVED;
}

bool SceneState::_has_local_resource(const Array &in_array) {
	for (int i = 0; i < in_array.size(); i++) {
		const Ref<Resource> resource = in_array[i];
		if (resource.is_valid() && resource->is_local_to_scene()) {
			return true;
		}
	}
	return false;
}

// Drops pins of properties the node no longer stores.
Array SceneState::_sanitize_pinned_properties(Entity *in_node) {
	Array pinned = in_node->get_meta("_edit_pinned_properties_", Array());
	if (pinned.is_empty()) {
		return pinned;
	}
	HashSet<StringName> storable;
	in_node->get_storable_properties(storable);
	for (int i = pinned.size() - 1; i >= 0; i--) {
		if (!storable.has(pinned[i])) {
			pinned.remove_at(i);
		}
	}
	if (pinned.is_empty()) {
		in_node->remove_meta("_edit_pinned_properties_");
	}
	return pinned;
}

bool SceneState::can_instantiate() const {
	return nodes.size() > 0;
}

void SceneState::set_path(const String &in_path) {
	path = in_path;
}

String SceneState::get_path() const {
	return path;
}

void SceneState::clear() {
	names.clear();
	variants.clear();
	nodes.clear();
	connections.clear();
	node_path_cache.clear();
	node_paths.clear();
	editable_instances.clear();
	ids.clear();
	id_paths.clear();
	base_scene_idx = -1;
}

Error SceneState::copy_from(const Ref<SceneState> &in_scene_state) {
	RETURN_VALUE_IF(in_scene_state.is_null(), ERR_INVALID_PARAMETER);

	clear();

	names = in_scene_state->names;
	variants = in_scene_state->variants;
	nodes = in_scene_state->nodes;
	connections = in_scene_state->connections;
	for (const KeyValue<EntityPath, int> &pair : in_scene_state->node_path_cache) {
		node_path_cache.insert(pair.key, pair.value);
	}
	node_paths = in_scene_state->node_paths;
	id_paths = in_scene_state->id_paths;
	editable_instances = in_scene_state->editable_instances;
	base_scene_idx = in_scene_state->base_scene_idx;
	return OK;
}

Ref<SceneState> SceneState::get_base_scene_state() const {
	if (base_scene_idx >= 0) {
		const Ref<Prefab> base = variants[base_scene_idx];
		if (base.is_valid()) {
			return base->get_state();
		}
	}
	return Ref<SceneState>();
}

int SceneState::_find_base_scene_node_remap_key(int in_idx) const {
	for (const KeyValue<int, int> &pair : base_scene_node_remap) {
		if (pair.value == in_idx) {
			return pair.key;
		}
	}
	return -1;
}

// A path that only a base scene knows gets an index past this state's own
// nodes, so later lookups can follow it there.
int SceneState::find_node_by_path(const EntityPath &in_path) const {
	RETURN_VALUE_IF_MSG(node_path_cache.is_empty(), -1, "This operation requires the node cache to have been built.");

	const Ref<SceneState> base = get_base_scene_state();
	const int *cached = node_path_cache.getptr(in_path);
	if (!cached) {
		const int in_base = base.is_valid() ? base->find_node_by_path(in_path) : -1;
		if (in_base == -1) {
			return -1;
		}
		int key = _find_base_scene_node_remap_key(in_base);
		if (key == -1) {
			key = nodes.size() + base_scene_node_remap.size();
			base_scene_node_remap[key] = in_base;
		}
		return key;
	}

	const int index = *cached;
	// A node saved here may still take properties and groups from the base.
	if (base.is_valid() && !base_scene_node_remap.has(index)) {
		const int in_base = base->find_node_by_path(in_path);
		if (in_base != -1) {
			base_scene_node_remap[index] = in_base;
		}
	}
	return index;
}

Variant SceneState::get_property_value(int in_node, const StringName &in_property, bool &out_found, bool &out_node_deferred) const {
	out_found = false;
	out_node_deferred = false;
	RETURN_VALUE_IF(in_node < 0, Variant());

	if (in_node < nodes.size()) {
		for (const NodeData::Property &property : nodes[in_node].properties) {
			if (names[property.name & FLAG_PROP_NAME_MASK] == in_property) {
				out_found = true;
				out_node_deferred = property.name & FLAG_PATH_PROPERTY_IS_NODE;
				return variants[property.value];
			}
		}
	}

	if (const int *in_base = base_scene_node_remap.getptr(in_node)) {
		return get_base_scene_state()->get_property_value(*in_base, in_property, out_found, out_node_deferred);
	}
	return Variant();
}

bool SceneState::is_node_in_group(int in_node, const StringName &in_group) const {
	RETURN_VALUE_IF(in_node < 0, false);

	if (in_node < nodes.size()) {
		for (const int group : nodes[in_node].groups) {
			if (names[group] == in_group) {
				return true;
			}
		}
	}

	if (const int *in_base = base_scene_node_remap.getptr(in_node)) {
		return get_base_scene_state()->is_node_in_group(*in_base, in_group);
	}
	return false;
}

bool SceneState::is_connection(int in_node, const StringName &in_signal, int in_to_node, const StringName &in_to_method) const {
	RETURN_VALUE_IF(in_node < 0, false);
	RETURN_VALUE_IF(in_to_node < 0, false);

	if (in_node < nodes.size() && in_to_node < nodes.size()) {
		int signal = -1;
		int method = -1;
		for (int i = 0; i < names.size(); i++) {
			if (names[i] == in_signal) {
				signal = i;
			} else if (names[i] == in_to_method) {
				method = i;
			}
		}
		for (const ConnectionData &connection : connections) {
			if (connection.from == in_node && connection.to == in_to_node && connection.signal == signal && connection.method == method) {
				return true;
			}
		}
	}

	const int *from_in_base = base_scene_node_remap.getptr(in_node);
	const int *to_in_base = base_scene_node_remap.getptr(in_to_node);
	if (from_in_base && to_in_base) {
		return get_base_scene_state()->is_connection(*from_in_base, in_signal, *to_in_base, in_to_method);
	}
	return false;
}

bool SceneState::has_connection(const EntityPath &in_node_from, const StringName &in_signal, const EntityPath &in_node_to, const StringName &in_method, bool in_no_inheritance) {
	// Walking the bases takes a Ref to this state, so this cannot be const.
	Ref<SceneState> state = this;
	do {
		for (const ConnectionData &connection : state->connections) {
			if (state->_path_for_id(connection.from) == in_node_from && state->names[connection.signal] == in_signal && state->_path_for_id(connection.to) == in_node_to && state->names[connection.method] == in_method) {
				return true;
			}
		}
		if (in_no_inheritance) {
			break;
		}
		state = state->get_base_scene_state();
	} while (state.is_valid());
	return false;
}

// Looks for the node of an id in a state and then in its base scenes.
const SceneState *SceneState::_find_state_with_id(const SceneState *in_state, int32_t in_id, int &r_index) {
	const SceneState *state = in_state;
	r_index = state->ids.find(in_id);
	while (r_index == -1 && state->base_scene_idx >= 0) {
		const Ref<Prefab> base = state->variants[state->base_scene_idx];
		if (base.is_null() || base->get_state().is_null()) {
			return nullptr;
		}
		state = base->get_state().ptr();
		r_index = state->ids.find(in_id);
	}
	return r_index == -1 ? nullptr : state;
}

// Follows a node's ids when its path is gone. Each id but the last is an
// instance, whose own state holds the next.
Entity *SceneState::_recover_node_path_index(Entity *in_base, int in_idx) const {
	if (in_idx >= id_paths.size()) {
		return nullptr;
	}
	const PackedInt32Array &id_path = id_paths[in_idx];

	Vector<StringName> full_path;
	const SceneState *state = this;
	for (int i = 0; i < id_path.size(); i++) {
		int index = -1;
		state = _find_state_with_id(state, id_path[i], index);
		if (!state) {
			return nullptr;
		}
		RETURN_VALUE_IF(index >= state->nodes.size(), nullptr);
		full_path.append_array(state->get_entity_path(index).get_names());
		if (i == id_path.size() - 1) {
			break;
		}

		const NodeData &node = state->nodes[index];
		RETURN_VALUE_IF(node.instance < 0, nullptr);
		RETURN_VALUE_IF(node.instance & FLAG_INSTANCE_IS_PLACEHOLDER, nullptr);
		const Ref<Prefab> prefab = state->variants[node.instance & FLAG_MASK];
		RETURN_VALUE_IF(prefab.is_null(), nullptr);
		state = prefab->get_state().ptr();
	}
	return in_base->get_entity_or_null(EntityPath(full_path, false));
}

int SceneState::get_entity_count() const {
	return nodes.size();
}

StringName SceneState::get_entity_type(int in_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx, nodes.size(), StringName());
	return nodes[in_idx].type == TYPE_INSTANTIATED ? StringName() : names[nodes[in_idx].type];
}

StringName SceneState::get_entity_name(int in_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx, nodes.size(), StringName());
	return names[nodes[in_idx].name];
}

int SceneState::get_entity_index(int in_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx, nodes.size(), -1);
	return nodes[in_idx].index;
}

int32_t SceneState::get_node_unique_id(int in_idx) const {
	return in_idx < ids.size() ? ids[in_idx] : Entity::UNIQUE_SCENE_ID_UNASSIGNED;
}

bool SceneState::is_entity_instance_placeholder(int in_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx, nodes.size(), false);
	return nodes[in_idx].instance >= 0 && (nodes[in_idx].instance & FLAG_INSTANCE_IS_PLACEHOLDER);
}

Ref<Prefab> SceneState::get_entity_instance(int in_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx, nodes.size(), Ref<Prefab>());

	const NodeData &node = nodes[in_idx];
	if (node.instance >= 0) {
		if (node.instance & FLAG_INSTANCE_IS_PLACEHOLDER) {
			return Ref<Prefab>();
		}
		return variants[node.instance & FLAG_MASK];
	}
	// The root of an inherited scene is an instance of its base.
	if (_is_root(node) && base_scene_idx >= 0) {
		return variants[base_scene_idx];
	}
	return Ref<Prefab>();
}

String SceneState::get_entity_instance_placeholder(int in_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx, nodes.size(), String());
	return is_entity_instance_placeholder(in_idx) ? String(variants[nodes[in_idx].instance & FLAG_MASK]) : String();
}

Vector<StringName> SceneState::get_entity_groups(int in_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx, nodes.size(), Vector<StringName>());
	Vector<StringName> groups;
	for (const int group : nodes[in_idx].groups) {
		groups.push_back(names[group]);
	}
	return groups;
}

Vector<String> SceneState::_get_node_groups(int in_idx) const {
	Vector<String> groups;
	for (const StringName &group : get_entity_groups(in_idx)) {
		groups.push_back(group);
	}
	return groups;
}

EntityPath SceneState::get_entity_path(int in_idx, bool in_for_parent) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx, nodes.size(), EntityPath());
	if (_is_root(nodes[in_idx])) {
		return in_for_parent ? EntityPath() : EntityPath(".");
	}

	// Collected from the node up to the root or to a saved path.
	Vector<StringName> names_up;
	EntityPath base_path;
	int at = in_idx;
	while (true) {
		if (_is_root(nodes[at])) {
			names_up.push_back(".");
			break;
		}
		if (!in_for_parent || at != in_idx) {
			names_up.push_back(names[nodes[at].name]);
		}
		if (nodes[at].parent & FLAG_ID_IS_PATH) {
			base_path = node_paths[nodes[at].parent & FLAG_MASK];
			break;
		}
		at = nodes[at].parent & FLAG_MASK;
	}
	names_up.reverse();

	Vector<StringName> full_path = base_path.get_names();
	full_path.append_array(names_up);
	return full_path.is_empty() ? EntityPath(".") : EntityPath(full_path, false);
}

EntityPath SceneState::_path_for_id(int in_id) const {
	if (in_id & FLAG_ID_IS_PATH) {
		return node_paths[in_id & FLAG_MASK];
	}
	return get_entity_path(in_id & FLAG_MASK);
}

PackedInt32Array SceneState::_id_path_for_id(int in_id) const {
	if (in_id >= 0 && (in_id & FLAG_ID_IS_PATH) && (in_id & FLAG_MASK) < id_paths.size()) {
		return id_paths[in_id & FLAG_MASK];
	}
	return PackedInt32Array();
}

PackedInt32Array SceneState::get_node_parent_id_path(int in_idx) const {
	return _is_root(nodes[in_idx]) ? PackedInt32Array() : _id_path_for_id(nodes[in_idx].parent);
}

PackedInt32Array SceneState::get_node_owner_id_path(int in_idx) const {
	return _id_path_for_id(nodes[in_idx].owner);
}

PackedInt32Array SceneState::get_node_id_path(int in_idx) const {
	PackedInt32Array id_path = get_node_parent_id_path(in_idx);
	if (id_path.is_empty() || in_idx >= ids.size()) {
		return PackedInt32Array();
	}
	id_path.push_back(ids[in_idx]);
	return id_path;
}

EntityPath SceneState::get_entity_owner_path(int in_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx, nodes.size(), EntityPath());
	const int owner = nodes[in_idx].owner;
	return owner < 0 || owner == NO_PARENT_SAVED ? EntityPath() : _path_for_id(owner);
}

int SceneState::get_entity_property_count(int in_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx, nodes.size(), -1);
	return nodes[in_idx].properties.size();
}

StringName SceneState::get_entity_property_name(int in_idx, int in_prop) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx, nodes.size(), StringName());
	RETURN_VALUE_IF_BAD_INDEX(in_prop, nodes[in_idx].properties.size(), StringName());
	return names[nodes[in_idx].properties[in_prop].name & FLAG_PROP_NAME_MASK];
}

Variant SceneState::get_entity_property_value(int in_idx, int in_prop) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx, nodes.size(), Variant());
	RETURN_VALUE_IF_BAD_INDEX(in_prop, nodes[in_idx].properties.size(), Variant());
	return variants[nodes[in_idx].properties[in_prop].value];
}

Vector<String> SceneState::get_node_deferred_nodepath_properties(int in_idx) const {
	Vector<String> result;
	RETURN_VALUE_IF(in_idx < 0, result);

	if (in_idx < nodes.size()) {
		for (const NodeData::Property &property : nodes[in_idx].properties) {
			if (property.name & FLAG_PATH_PROPERTY_IS_NODE) {
				result.push_back(names[property.name & FLAG_PROP_NAME_MASK]);
			}
		}
		return result;
	}

	if (const int *in_base = base_scene_node_remap.getptr(in_idx)) {
		return get_base_scene_state()->get_node_deferred_nodepath_properties(*in_base);
	}
	return result;
}

int SceneState::get_connection_count() const {
	return connections.size();
}

EntityPath SceneState::get_connection_source(int in_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx, connections.size(), EntityPath());
	return _path_for_id(connections[in_idx].from);
}

EntityPath SceneState::get_connection_target(int in_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx, connections.size(), EntityPath());
	return _path_for_id(connections[in_idx].to);
}

StringName SceneState::get_connection_signal(int in_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx, connections.size(), StringName());
	return names[connections[in_idx].signal];
}

StringName SceneState::get_connection_method(int in_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx, connections.size(), StringName());
	return names[connections[in_idx].method];
}

// The bound is checked against the flagged value, so a path end never passes
// and both of these return empty. Masking it would change what gets saved.
PackedInt32Array SceneState::get_connection_source_id_path(int in_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx, connections.size(), PackedInt32Array());
	const int from = connections[in_idx].from;
	return (from & FLAG_ID_IS_PATH) && from < id_paths.size() ? id_paths[from] : PackedInt32Array();
}

PackedInt32Array SceneState::get_connection_target_id_path(int in_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx, connections.size(), PackedInt32Array());
	const int to = connections[in_idx].to;
	return (to & FLAG_ID_IS_PATH) && to < id_paths.size() ? id_paths[to] : PackedInt32Array();
}

int SceneState::get_connection_flags(int in_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx, connections.size(), -1);
	return connections[in_idx].flags;
}

int SceneState::get_connection_unbinds(int in_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx, connections.size(), -1);
	return connections[in_idx].unbinds;
}

Array SceneState::get_connection_binds(int in_idx) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx, connections.size(), Array());
	Array binds;
	for (const int bind : connections[in_idx].binds) {
		binds.push_back(variants[bind]);
	}
	return binds;
}

Vector<EntityPath> SceneState::get_editable_instances() const {
	return editable_instances;
}

Ref<Resource> SceneState::get_sub_resource(const String &in_path) {
	for (const Variant &value : variants) {
		const Ref<Resource> resource = value;
		if (resource.is_valid() && resource->get_path() == in_path) {
			return resource;
		}
	}
	return Ref<Resource>();
}

// The resources saved inside this scene's own file.
Vector<Ref<Resource>> SceneState::get_sub_resources() {
	const String prefix = get_path() + "::";
	Vector<Ref<Resource>> result;
	for (const Variant &value : variants) {
		const Ref<Resource> resource = value;
		if (resource.is_valid() && resource->get_path().begins_with(prefix)) {
			result.push_back(resource);
		}
	}
	return result;
}

int SceneState::add_name(const StringName &in_name) {
	names.push_back(in_name);
	return names.size() - 1;
}

int SceneState::add_value(const Variant &in_value) {
	variants.push_back(in_value);
	return variants.size() - 1;
}

int SceneState::add_node_path(const EntityPath &in_path, const PackedInt32Array &in_uid_path) {
	node_paths.push_back(in_path);
	id_paths.push_back(in_uid_path);
	return (node_paths.size() - 1) | FLAG_ID_IS_PATH;
}

int SceneState::add_node(int in_parent, int in_owner, int in_type, int in_name, int in_instance, int in_index, int32_t in_unique_id) {
	NodeData node;
	node.parent = in_parent;
	node.owner = in_owner;
	node.type = in_type;
	node.name = in_name;
	node.instance = in_instance;
	node.index = in_index;
	nodes.push_back(node);
	ids.push_back(in_unique_id);
	return nodes.size() - 1;
}

void SceneState::add_node_property(int in_node, int in_name, int in_value, bool in_deferred_node_path) {
	RETURN_IF_BAD_INDEX(in_node, nodes.size());
	RETURN_IF_BAD_INDEX(in_name, names.size());
	RETURN_IF_BAD_INDEX(in_value, variants.size());

	NodeData::Property property;
	property.name = in_deferred_node_path ? in_name | FLAG_PATH_PROPERTY_IS_NODE : in_name;
	property.value = in_value;
	nodes.write[in_node].properties.push_back(property);
}

void SceneState::add_node_group(int in_node, int in_group) {
	RETURN_IF_BAD_INDEX(in_node, nodes.size());
	RETURN_IF_BAD_INDEX(in_group, names.size());
	nodes.write[in_node].groups.push_back(in_group);
}

void SceneState::set_base_scene(int in_idx) {
	RETURN_IF_BAD_INDEX(in_idx, variants.size());
	base_scene_idx = in_idx;
}

void SceneState::add_connection(int in_from, int in_to, int in_signal, int in_method, int in_flags, int in_unbinds, const Vector<int> &in_binds) {
	RETURN_IF_BAD_INDEX(in_signal, names.size());
	RETURN_IF_BAD_INDEX(in_method, names.size());
	for (const int bind : in_binds) {
		RETURN_IF_BAD_INDEX(bind, variants.size());
	}

	ConnectionData connection;
	connection.from = in_from;
	connection.to = in_to;
	connection.signal = in_signal;
	connection.method = in_method;
	connection.flags = in_flags;
	connection.unbinds = in_unbinds;
	connection.binds = in_binds;
	connections.push_back(connection);
}

void SceneState::add_editable_instance(const EntityPath &in_path) {
	editable_instances.push_back(in_path);
}

bool SceneState::remove_group_references(const StringName &in_name) {
	bool edited = false;
	for (NodeData &node : nodes) {
		for (int i = 0; i < node.groups.size(); i++) {
			if (names[node.groups[i]] == in_name) {
				node.groups.remove_at(i);
				edited = true;
				break;
			}
		}
	}
	return edited;
}

// Nodes share the name table, so renaming the entry renames it everywhere.
bool SceneState::rename_group_references(const StringName &in_old_name, const StringName &in_new_name) {
	bool edited = false;
	for (const NodeData &node : nodes) {
		for (const int group : node.groups) {
			if (names[group] == in_old_name) {
				names.write[group] = in_new_name;
				edited = true;
				break;
			}
		}
	}
	return edited;
}

HashSet<StringName> SceneState::get_all_groups() {
	HashSet<StringName> groups;
	for (const NodeData &node : nodes) {
		for (const int group : node.groups) {
			groups.insert(names[group]);
		}
	}
	return groups;
}

void SceneState::register_members() {
	//unbuild API

	ClassRegistry::bind_method(D_METHOD("get_path"), &SceneState::get_path);
	ClassRegistry::bind_method(D_METHOD("get_base_scene_state"), &SceneState::get_base_scene_state);
	ClassRegistry::bind_method(D_METHOD("get_entity_count"), &SceneState::get_entity_count);
	ClassRegistry::bind_method(D_METHOD("get_entity_type", "idx"), &SceneState::get_entity_type);
	ClassRegistry::bind_method(D_METHOD("get_entity_name", "idx"), &SceneState::get_entity_name);
	ClassRegistry::bind_method(D_METHOD("get_entity_path", "idx", "for_parent"), &SceneState::get_entity_path, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("get_entity_owner_path", "idx"), &SceneState::get_entity_owner_path);
	ClassRegistry::bind_method(D_METHOD("is_entity_instance_placeholder", "idx"), &SceneState::is_entity_instance_placeholder);
	ClassRegistry::bind_method(D_METHOD("get_entity_instance_placeholder", "idx"), &SceneState::get_entity_instance_placeholder);
	ClassRegistry::bind_method(D_METHOD("get_entity_instance", "idx"), &SceneState::get_entity_instance);
	ClassRegistry::bind_method(D_METHOD("get_entity_groups", "idx"), &SceneState::_get_node_groups);
	ClassRegistry::bind_method(D_METHOD("get_entity_index", "idx"), &SceneState::get_entity_index);
	ClassRegistry::bind_method(D_METHOD("get_entity_property_count", "idx"), &SceneState::get_entity_property_count);
	ClassRegistry::bind_method(D_METHOD("get_entity_property_name", "idx", "prop_idx"), &SceneState::get_entity_property_name);
	ClassRegistry::bind_method(D_METHOD("get_entity_property_value", "idx", "prop_idx"), &SceneState::get_entity_property_value);
	ClassRegistry::bind_method(D_METHOD("get_connection_count"), &SceneState::get_connection_count);
	ClassRegistry::bind_method(D_METHOD("get_connection_source", "idx"), &SceneState::get_connection_source);
	ClassRegistry::bind_method(D_METHOD("get_connection_signal", "idx"), &SceneState::get_connection_signal);
	ClassRegistry::bind_method(D_METHOD("get_connection_target", "idx"), &SceneState::get_connection_target);
	ClassRegistry::bind_method(D_METHOD("get_connection_method", "idx"), &SceneState::get_connection_method);
	ClassRegistry::bind_method(D_METHOD("get_connection_flags", "idx"), &SceneState::get_connection_flags);
	ClassRegistry::bind_method(D_METHOD("get_connection_binds", "idx"), &SceneState::get_connection_binds);
	ClassRegistry::bind_method(D_METHOD("get_connection_unbinds", "idx"), &SceneState::get_connection_unbinds);

	BIND_ENUM_VALUE(GEN_EDIT_STATE_DISABLED);
	BIND_ENUM_VALUE(GEN_EDIT_STATE_INSTANCE);
	BIND_ENUM_VALUE(GEN_EDIT_STATE_MAIN);
	BIND_ENUM_VALUE(GEN_EDIT_STATE_MAIN_INHERITED);
}

SceneState::SceneState() {
}

void Prefab::_set_bundled_scene(const Dictionary &in_scene) {
	state->set_bundled_scene(in_scene);
}

Dictionary Prefab::_get_bundled_scene() const {
	return state->get_bundled_scene();
}

Error Prefab::pack(Entity *in_scene) {
	return state->pack(in_scene);
}

void Prefab::clear() {
	state->clear();
}

void Prefab::reload_from_file() {
	const String path = get_path();
	if (!path.is_resource_file()) {
		return;
	}
	const Ref<Prefab> fresh = ResourceLoader::load(ResourceLoader::path_remap(path), get_class(), ResourceFormatLoader::CACHE_MODE_IGNORE);
	if (fresh.is_null()) {
		return;
	}

	// copy_from takes over the loaded resource and then resets it, which
	// clears its state. It is given a spare one so the nodes survive.
	const Ref<SceneState> loaded = fresh->get_state();
	fresh->recreate_state();
	copy_from(fresh);
	state->copy_from(loaded);
}

bool Prefab::can_instantiate() const {
	return state->can_instantiate();
}

Entity *Prefab::instantiate(GenEditState in_edit_state) const {
	return _instantiate(in_edit_state, nullptr);
}

Entity *Prefab::_instantiate(GenEditState in_edit_state, LocalVector<SceneState::DeferredEntityPathProperties> *out_parent_deferred_node_paths) const {
#ifndef TOOLS_ENABLED
	RETURN_VALUE_IF_MSG(in_edit_state != GEN_EDIT_STATE_DISABLED, nullptr, "Edit state is only for editors, does not work without tools compiled.");
#endif

	Entity *root = state->_instantiate((SceneState::GenEditState)in_edit_state, out_parent_deferred_node_paths);
	if (!root) {
		return nullptr;
	}
	if (in_edit_state != GEN_EDIT_STATE_DISABLED) {
		root->set_scene_instance_state(state);
	}
	if (!is_built_in()) {
		root->set_scene_file_path(get_path());
	}
	root->notification(Entity::NOTIFICATION_SCENE_INSTANTIATED);
	return root;
}

void Prefab::replace_state(Ref<SceneState> in_state) {
	state = in_state;
	state->set_path(get_path());
#ifdef TOOLS_ENABLED
	state->set_last_modified_time(get_last_modified_time());
#endif
}

void Prefab::recreate_state() {
	Ref<SceneState> fresh;
	fresh.instantiate();
	replace_state(fresh);
}

#ifdef TOOLS_ENABLED
// Reads the quoted names out of a node line's groups list.
static void _add_groups_in_line(const String &in_line, HashSet<StringName> &r_groups) {
	int at = in_line.find("groups=[");
	if (at == -1) {
		return;
	}
	const int end = in_line.find_char(']', at);
	while (at < end) {
		const int open = in_line.find_char('"', at);
		if (open == -1) {
			return;
		}
		const int close = in_line.find_char('"', open + 1);
		if (close == -1) {
			return;
		}
		r_groups.insert(in_line.substr(open + 1, close - open - 1));
		at = close + 1;
	}
}

// A text scene is scanned line by line, which avoids loading it.
static HashSet<StringName> _scan_scene_groups(const String &in_path) {
	const Ref<FileAccess> file = FileAccess::open(in_path, FileAccess::READ);
	RETURN_VALUE_IF(file.is_null(), HashSet<StringName>());

	HashSet<StringName> groups;
	while (!file->eof_reached()) {
		const String line = file->get_line();
		if (line.begins_with("[node")) {
			_add_groups_in_line(line, groups);
		}
	}
	return groups;
}

HashSet<StringName> Prefab::get_scene_groups(const String &in_path) {
	const Ref<Prefab> cached = ResourceCache::get_ref(in_path);
	if (cached.is_valid()) {
		return cached->get_state()->get_all_groups();
	}
	if (in_path.get_extension() == "oscn") {
		return _scan_scene_groups(in_path);
	}
	const Ref<Prefab> loaded = ResourceLoader::load(in_path);
	RETURN_VALUE_IF(loaded.is_null(), HashSet<StringName>());
	return loaded->get_state()->get_all_groups();
}
#endif // TOOLS_ENABLED

Ref<SceneState> Prefab::get_state() const {
	return state;
}

void Prefab::set_path(const String &in_path, bool in_take_over) {
	state->set_path(in_path);
	Resource::set_path(in_path, in_take_over);
}

void Prefab::set_path_cache(const String &in_path) {
	state->set_path(in_path);
	Resource::set_path_cache(in_path);
}

void Prefab::reset_state() {
	clear();
}

void Prefab::register_members() {
	ClassRegistry::bind_method(D_METHOD("pack", "path"), &Prefab::pack);
	ClassRegistry::bind_method(D_METHOD("instantiate", "edit_state"), &Prefab::instantiate, DEFVAL(GEN_EDIT_STATE_DISABLED));
	ClassRegistry::bind_method(D_METHOD("can_instantiate"), &Prefab::can_instantiate);
	ClassRegistry::bind_method(D_METHOD("_set_bundled_scene", "scene"), &Prefab::_set_bundled_scene);
	ClassRegistry::bind_method(D_METHOD("_get_bundled_scene"), &Prefab::_get_bundled_scene);
	ClassRegistry::bind_method(D_METHOD("get_state"), &Prefab::get_state);

	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "_bundled", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_INTERNAL), "_set_bundled_scene", "_get_bundled_scene");

	BIND_ENUM_VALUE(GEN_EDIT_STATE_DISABLED);
	BIND_ENUM_VALUE(GEN_EDIT_STATE_INSTANCE);
	BIND_ENUM_VALUE(GEN_EDIT_STATE_MAIN);
	BIND_ENUM_VALUE(GEN_EDIT_STATE_MAIN_INHERITED);
}

Prefab::Prefab() {
	state.instantiate();
}
