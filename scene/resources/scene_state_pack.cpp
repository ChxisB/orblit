/**************************************************************************/
/*  scene_state_pack.cpp                                                  */

#include "core/config/engine.h"
#include "core/io/missing_resource.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/script_language.h"
#include "core/variant/callable_bind.h"
#include "scene/property_utils.h"
#include "scene/resources/prefab.h"
#include "scene/stage/missing_node.h"

// One pack of a tree into a state: the name and value tables being filled
// and where each node landed.
class SceneState::Packer {
	// A node being packed and what it is compared against.
	struct Source {
		Entity *node = nullptr;
		const Vector<PackState> &inherited;
		Array pinned;
		Dictionary missing_resources;
	};

	// A connection's callable with its binds taken off.
	struct Unwrapped {
		Callable base;
		Vector<Variant> binds;
		int unbinds = 0;
	};

	SceneState &scene;
	Entity *const owner;
	HashMap<StringName, int> name_ids;
	HashMap<Variant, int> value_ids;
	HashMap<Entity *, int> node_ids; // Index in the node table.
	HashMap<Entity *, int> path_ids; // Index in the path table.
	HashSet<int32_t> unique_ids;

	int _name(const StringName &in_name);
	int _value(const Variant &in_value);
	int _path_id(Entity *in_node);
	int _node_id(Entity *in_node);

	bool _is_part_of_scene(const Entity *in_node) const;
	int _saved_index(const Entity *in_node) const;
	int32_t _new_unique_id() const;

	Error _pack_node(Entity *in_node, int in_parent);
	Error _pack_instance(Entity *in_node, NodeData &r_data);
	void _pack_properties(Entity *in_node, const Vector<PackState> &in_inherited, NodeData &r_data);
	void _pack_property(const Source &in_source, const PropertyInfo &in_info, NodeData &r_data);
	void _pack_groups(Entity *in_node, const Vector<PackState> &in_inherited, NodeData &r_data);
	int _append_node(Entity *in_node, NodeData &r_data, int in_parent, bool in_needs_id);

	void _pack_connections(Entity *in_node);
	void _pack_connection(Entity *in_node, const Entity::Connection &in_connection);
	bool _is_held_by_owner_chain(Entity *in_from, Entity *in_to, Entity *in_holder, const StringName &in_signal, const StringName &in_method) const;
	bool _is_held_above(Entity *in_from, Entity *in_to, const StringName &in_signal, const StringName &in_method) const;

	void _store_tables();
	void _store_node_paths();
	PackedInt32Array _id_path(Entity *in_node) const;

public:
	Packer(SceneState &in_scene, Entity *in_owner) :
			scene(in_scene), owner(in_owner) {}

	Error run();
};

// A typed container's hint reads "type/hint:class" for each element, with a
// ';' between a dictionary's key and value.
static bool _hint_names_node(const String &in_hint_string, int in_from) {
	String subtype = in_hint_string.substr(in_from, in_hint_string.find_char(':', in_from) - in_from);
	PropertyHint hint = PROPERTY_HINT_NONE;
	const int slash = subtype.find_char('/');
	if (slash >= 0) {
		hint = PropertyHint(subtype.get_slicec('/', 1).to_int());
		subtype = subtype.substr(0, slash);
	}
	return Variant::Type(subtype.to_int()) == Variant::OBJECT && hint == PROPERTY_HINT_ENTITY_TYPE;
}

// Nodes are stored as paths from the node that holds them.
static Variant _as_path(Entity *in_holder, const Variant &in_value) {
	if (in_value.get_type() == Variant::OBJECT) {
		if (Entity *node = Object::cast_to<Entity>(in_value)) {
			return in_holder->get_path_to(node);
		}
	}
	return in_value;
}

static void _paths_in_array(Entity *in_holder, const String &in_hint_string, Variant &r_value, bool &r_holds_paths) {
	if (in_hint_string.find_char(':') < 0 || !_hint_names_node(in_hint_string, 0)) {
		return;
	}
	r_holds_paths = true;
	const Array nodes = r_value;
	Array paths;
	for (int i = 0; i < nodes.size(); i++) {
		paths.push_back(_as_path(in_holder, nodes[i]));
	}
	r_value = paths;
}

static void _paths_in_dictionary(Entity *in_holder, const String &in_hint_string, Variant &r_value, bool &r_holds_paths) {
	const int separator = in_hint_string.find_char(';');
	if (separator < 0) {
		return;
	}
	const bool node_keys = _hint_names_node(in_hint_string, 0);
	const bool node_values = _hint_names_node(in_hint_string, separator + 1);
	if (!node_keys && !node_values) {
		return;
	}
	r_holds_paths = true;
	const Dictionary nodes = r_value;
	Dictionary paths;
	for (const KeyValue<Variant, Variant> &pair : nodes) {
		const Variant key = node_keys ? _as_path(in_holder, pair.key) : pair.key;
		const Variant value = node_values ? _as_path(in_holder, pair.value) : pair.value;
		paths[key] = value;
	}
	r_value = paths;
}

// Turns a property value into its saved form. Returns false for a node
// reference that was never set, which is not saved at all.
static bool _to_saved_value(Entity *in_node, const PropertyInfo &in_info, const Dictionary &in_missing_resources, Variant &r_value, bool &r_holds_paths) {
	if (in_info.type == Variant::OBJECT && in_info.hint == PROPERTY_HINT_ENTITY_TYPE) {
		if (r_value.get_type() == Variant::OBJECT) {
			r_value = _as_path(in_node, r_value);
			r_holds_paths = true;
		}
		return r_value.get_type() == Variant::ENTITY_PATH;
	}
	if (in_info.type == Variant::OBJECT && in_missing_resources.has(in_info.name)) {
		// The missing resource is kept unless something replaced it.
		const Ref<Resource> replacement = r_value;
		if (replacement.is_null()) {
			r_value = in_missing_resources[in_info.name];
		}
	} else if (in_info.type == Variant::ARRAY && in_info.hint == PROPERTY_HINT_TYPE_STRING) {
		_paths_in_array(in_node, in_info.hint_string, r_value, r_holds_paths);
	} else if (in_info.type == Variant::DICTIONARY && in_info.hint == PROPERTY_HINT_TYPE_STRING) {
		_paths_in_dictionary(in_node, in_info.hint_string, r_value, r_holds_paths);
	}
	return true;
}

static bool _is_group_inherited(const Vector<SceneState::PackState> &in_inherited, const StringName &in_group) {
	for (const SceneState::PackState &level : in_inherited) {
		if (level.state->is_node_in_group(level.node, in_group)) {
			return true;
		}
	}
	return false;
}

int SceneState::Packer::_name(const StringName &in_name) {
	if (const int *id = name_ids.getptr(in_name)) {
		return *id;
	}
	const int id = name_ids.size();
	name_ids[in_name] = id;
	return id;
}

int SceneState::Packer::_value(const Variant &in_value) {
	if (const int *id = value_ids.getptr(in_value)) {
		return *id;
	}
	const int id = value_ids.size();
	value_ids[in_value] = id;
	return id;
}

int SceneState::Packer::_path_id(Entity *in_node) {
	if (const int *id = path_ids.getptr(in_node)) {
		return *id;
	}
	const int id = path_ids.size();
	path_ids[in_node] = id;
	return id;
}

// A node in this scene's table is named by index, any other by path.
int SceneState::Packer::_node_id(Entity *in_node) {
	if (const int *id = node_ids.getptr(in_node)) {
		return *id;
	}
	return FLAG_ID_IS_PATH | _path_id(in_node);
}

// The owner's own nodes are saved, and those of the instances it edits.
bool SceneState::Packer::_is_part_of_scene(const Entity *in_node) const {
	return in_node == owner || in_node->get_owner() == owner || owner->is_editable_instance(in_node->get_owner());
}

// The index matters only where another scene placed the node or its parent.
int SceneState::Packer::_saved_index(const Entity *in_node) const {
	if (in_node == owner) {
		return -1;
	}
	const bool plain = owner->get_scene_inherited_state().is_null() && in_node->get_owner() == owner && (in_node->get_parent() == owner || in_node->get_parent()->get_owner() == owner);
	return plain ? -1 : in_node->get_index();
}

int32_t SceneState::Packer::_new_unique_id() const {
	// Instancing one scene twice repeats its ids, so a clash draws again.
	while (true) {
		int32_t id = ResourceUID::get_singleton()->create_id() & 0x7FFFFFFF;
		if (id == Entity::UNIQUE_SCENE_ID_UNASSIGNED) {
			id = 1;
		}
		if (!unique_ids.has(id)) {
			return id;
		}
	}
}

Error SceneState::Packer::_pack_instance(Entity *in_node, NodeData &r_data) {
	if (in_node->get_scene_instance_load_placeholder()) {
		r_data.instance = _value(in_node->get_scene_file_path()) | FLAG_INSTANCE_IS_PLACEHOLDER;
		return OK;
	}
	const Ref<Prefab> prefab = ResourceLoader::load(in_node->get_scene_file_path());
	if (prefab.is_null()) {
		return ERR_CANT_OPEN;
	}
	r_data.instance = _value(prefab);
	return OK;
}

void SceneState::Packer::_pack_property(const Source &in_source, const PropertyInfo &in_info, NodeData &r_data) {
	if (!(in_info.usage & PROPERTY_USAGE_STORAGE) && !in_source.missing_resources.has(in_info.name)) {
		return;
	}
	if (in_info.name == META_PROPERTY_MISSING_RESOURCES) {
		return;
	}
	if (!in_source.inherited.is_empty() && (in_info.usage & PROPERTY_USAGE_NO_INSTANCE_STATE)) {
		return;
	}

	const StringName name = in_info.name;
	Variant value = in_source.node->get(name);
	bool holds_paths = false;
	if (!_to_saved_value(in_source.node, in_info, in_source.missing_resources, value, holds_paths)) {
		return;
	}

	// A value left at its default is not saved, unless it is pinned or holds
	// local-to-scene resources.
	if (!in_source.pinned.has(name)) {
		bool valid = false;
		const Variant standard = PropertyUtils::get_property_default_value(in_source.node, name, &valid, &in_source.inherited, true);
		if (valid && !PropertyUtils::is_property_value_different(in_source.node, value, standard)) {
			bool local = value.get_type() == Variant::ARRAY && _has_local_resource(value);
			if (value.get_type() == Variant::DICTIONARY) {
				const Dictionary dictionary = value;
				local = _has_local_resource(dictionary.values()) || _has_local_resource(dictionary.keys());
			}
			if (!local) {
				return;
			}
		}
	}

	NodeData::Property property;
	property.name = _name(name);
	property.value = _value(value);
	if (holds_paths) {
		property.name |= FLAG_PATH_PROPERTY_IS_NODE;
	}
	r_data.properties.push_back(property);
}

void SceneState::Packer::_pack_properties(Entity *in_node, const Vector<PackState> &in_inherited, NodeData &r_data) {
	List<PropertyInfo> properties;
	in_node->get_property_list(&properties);
	const Source source = { in_node, in_inherited, _sanitize_pinned_properties(in_node), in_node->get_meta(META_MISSING_RESOURCES, Dictionary()) };
	for (const PropertyInfo &info : properties) {
		_pack_property(source, info, r_data);
	}
}

// Groups that an inherited level already adds are not saved again.
void SceneState::Packer::_pack_groups(Entity *in_node, const Vector<PackState> &in_inherited, NodeData &r_data) {
	List<Entity::GroupInfo> groups;
	in_node->get_groups(&groups);
	for (const Entity::GroupInfo &group : groups) {
		if (group.persistent && !_is_group_inherited(in_inherited, group.name)) {
			r_data.groups.push_back(_name(group.name));
		}
	}
}

int SceneState::Packer::_append_node(Entity *in_node, NodeData &r_data, int in_parent, bool in_needs_id) {
	const int index = scene.nodes.size();
	node_ids[in_node] = index;
	// A parent that was not saved here is found by its path.
	r_data.parent = in_parent == NO_PARENT_SAVED ? int(FLAG_ID_IS_PATH) | _path_id(in_node->get_parent()) : in_parent;

	int32_t id = in_node->get_unique_scene_id();
	if (in_needs_id && (id == Entity::UNIQUE_SCENE_ID_UNASSIGNED || unique_ids.has(id))) {
		id = _new_unique_id();
		in_node->set_unique_scene_id(id);
	}
	unique_ids.insert(id);
	scene.ids.push_back(id);
	scene.nodes.push_back(r_data);
	return index;
}

Error SceneState::Packer::_pack_node(Entity *in_node, int in_parent) {
	if (!_is_part_of_scene(in_node)) {
		return OK;
	}

	// Instances marked editable are listed, so loading restores the mark.
	const bool editable_root = in_node != owner && in_node->is_instance() && owner->is_editable_instance(in_node);
	if (editable_root) {
		scene.editable_instances.push_back(owner->get_path_to(in_node));
	}
	const Entity *node_owner = in_node->get_owner();
	const bool editable = editable_root || (node_owner && owner->is_ancestor_of(node_owner) && owner->is_editable_instance(node_owner));

	NodeData data;
	data.name = _name(in_node->get_name());
	data.instance = -1;
	data.index = _saved_index(in_node);

	// What the instanced or inherited scenes already hold for this node.
	bool instanced_by_owner = false;
	const Vector<PackState> inherited = PropertyUtils::get_node_states_stack(in_node, owner, &instanced_by_owner);

	if (in_node->is_instance() && in_node->get_owner() == owner && instanced_by_owner) {
		RETURN_IF_ERROR(_pack_instance(in_node, data));
	}
	_pack_properties(in_node, inherited, data);
	_pack_groups(in_node, inherited, data);

	// Nodes of instanced scenes have no owner of their own here.
	data.owner = in_node != owner && in_node->get_owner() == owner ? 0 : -1;
	if (inherited.is_empty() && !editable) {
		const MissingNode *missing = Object::cast_to<MissingNode>(in_node);
		data.type = _name(missing ? StringName(missing->get_original_class()) : StringName(in_node->get_class()));
	} else {
		data.type = TYPE_INSTANTIATED;
	}

	// A node of an instance is saved only when something changed on it.
	const bool made_here = in_node == owner || (in_node->get_owner() == owner && instanced_by_owner);
	int parent = NO_PARENT_SAVED;
	if (made_here || data.properties.size() || data.groups.size()) {
		parent = _append_node(in_node, data, in_parent, made_here);
	}

	for (int i = 0; i < in_node->get_child_count(); i++) {
		RETURN_IF_ERROR(_pack_node(in_node->get_child(i), parent));
	}
	return OK;
}

// Whether an instance or a base scene, from the two nodes' common parent up,
// already makes this connection.
bool SceneState::Packer::_is_held_by_owner_chain(Entity *in_from, Entity *in_to, Entity *in_holder, const StringName &in_signal, const StringName &in_method) const {
	for (Entity *holder = in_holder; holder; holder = holder->get_owner()) {
		const Ref<SceneState> state = holder == owner ? holder->get_scene_inherited_state() : holder->get_scene_instance_state();
		if (state.is_valid() && state->has_connection(holder->get_path_to(in_from), in_signal, holder->get_path_to(in_to), in_method)) {
			return true;
		}
		if (holder == owner) {
			break;
		}
	}
	return false;
}

// The same question, asked of every state from the source node up, by node
// index so that base scenes answer too.
bool SceneState::Packer::_is_held_above(Entity *in_from, Entity *in_to, const StringName &in_signal, const StringName &in_method) const {
	for (Entity *holder = in_from; holder; holder = holder == owner ? nullptr : holder->get_owner()) {
		Ref<SceneState> state;
		if (holder == owner) {
			state = holder->get_scene_inherited_state();
		} else if (holder->is_instance()) {
			state = holder->get_scene_instance_state();
		}
		if (state.is_null()) {
			continue;
		}
		const int from = state->find_node_by_path(holder->get_path_to(in_from));
		const int to = state->find_node_by_path(holder->get_path_to(in_to));
		if (from >= 0 && to >= 0 && state->is_connection(from, in_signal, to, in_method)) {
			return true;
		}
	}
	return false;
}

void SceneState::Packer::_pack_connection(Entity *in_node, const Entity::Connection &in_connection) {
	if (!(in_connection.flags & CONNECT_PERSIST)) {
		return;
	}
	const Callable &callable = in_connection.callable;
	Entity *target = Object::cast_to<Entity>(callable.get_object());
	if (!target) {
		return;
	}

	Unwrapped call;
	if (!callable.is_custom()) {
		call.base = callable;
	} else if (CallableCustomBind *bound = dynamic_cast<CallableCustomBind *>(callable.get_custom())) {
		call = { bound->get_callable(), bound->get_binds(), bound->get_unbound_arguments_count() };
	} else if (CallableCustomUnbind *unbound = dynamic_cast<CallableCustomUnbind *>(callable.get_custom())) {
		unbound->get_bound_arguments(call.binds);
		call.unbinds = unbound->get_unbinds();
		call.base = unbound->get_callable();
	}
	const StringName signal = in_connection.signal.get_name();
	const StringName method = call.base.get_method();

	Entity *common = target->find_common_parent_with(in_node);
	RETURN_IF(!common);
	if (common != owner && !common->is_instance()) {
		common = common->get_owner();
	}
	if (_is_held_by_owner_chain(in_node, target, common, signal, method) || _is_held_above(in_node, target, signal, method)) {
		return;
	}

	ConnectionData data;
	data.from = _node_id(in_node);
	data.to = _node_id(target);
	data.method = _name(method);
	data.signal = _name(signal);
	data.flags = in_connection.flags & ~CONNECT_INHERITED;
	data.unbinds = call.unbinds;
	for (const Variant &bind : call.binds) {
		data.binds.push_back(_value(bind));
	}
	scene.connections.push_back(data);
}

void SceneState::Packer::_pack_connections(Entity *in_node) {
	// Connections inside a scene instance belong to that scene.
	if (in_node->get_owner() && !_is_part_of_scene(in_node)) {
		return;
	}

	// Sorted, so saving the same tree writes the same file.
	List<MethodInfo> signals;
	in_node->get_signal_list(&signals);
	signals.sort();
	for (const MethodInfo &signal : signals) {
		List<Entity::Connection> outgoing;
		in_node->get_signal_connection_list(signal.name, &outgoing);
		outgoing.sort();
		for (const Entity::Connection &connection : outgoing) {
			_pack_connection(in_node, connection);
		}
	}

	for (int i = 0; i < in_node->get_child_count(); i++) {
		_pack_connections(in_node->get_child(i));
	}
}

// The ids from the owner down to a node, which find it again when its path
// no longer leads anywhere. Empty when the chain has a gap.
PackedInt32Array SceneState::Packer::_id_path(Entity *in_node) const {
	PackedInt32Array id_path;
	Entity *node = in_node;
	while (node && node->get_unique_scene_id() != Entity::UNIQUE_SCENE_ID_UNASSIGNED) {
		id_path.push_back(node->get_unique_scene_id());
		node = node->get_owner();
		if (node == owner) {
			id_path.reverse();
			return id_path;
		}
	}
	return PackedInt32Array();
}

void SceneState::Packer::_store_node_paths() {
	scene.node_paths.resize(path_ids.size());
	scene.id_paths.resize(path_ids.size());
	for (const KeyValue<Entity *, int> &pair : path_ids) {
		scene.node_paths.write[pair.value] = owner->get_path_to(pair.key);
		scene.id_paths.write[pair.value] = _id_path(pair.key);
	}
}

void SceneState::Packer::_store_tables() {
	scene.names.resize(name_ids.size());
	for (const KeyValue<StringName, int> &pair : name_ids) {
		scene.names.write[pair.value] = pair.key;
	}
	scene.variants.resize(value_ids.size());
	for (const KeyValue<Variant, int> &pair : value_ids) {
		scene.variants.write[pair.value] = pair.key;
	}
	_store_node_paths();
	// Only the editor looks nodes up by path in a freshly packed state.
	if (Engine::get_singleton()->is_editor_hint()) {
		for (const KeyValue<Entity *, int> &pair : node_ids) {
			scene.node_path_cache[owner->get_path_to(pair.key)] = pair.value;
		}
	}
}

Error SceneState::Packer::run() {
	const Ref<SceneState> base = owner->get_scene_inherited_state();
	if (base.is_valid()) {
		const Ref<Prefab> prefab = ResourceLoader::load(base->get_path());
		if (prefab.is_valid()) {
			scene.base_scene_idx = _value(prefab);
		}
	}

	RETURN_IF_ERROR(_pack_node(owner, -1));
	_pack_connections(owner);
	_store_tables();
	return OK;
}

Error SceneState::pack(Entity *in_scene) {
	RETURN_VALUE_IF_NULL(in_scene, ERR_INVALID_PARAMETER);

	clear();
	const Error error = Packer(*this, in_scene).run();
	if (error != OK) {
		clear();
		RETURN_VALUE_AFTER_ERROR(error);
	}
	return OK;
}
