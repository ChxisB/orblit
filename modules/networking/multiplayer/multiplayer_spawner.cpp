/**************************************************************************/
/*  multiplayer_spawner.cpp                                               */

#include "multiplayer_spawner.h"

#include "core/config/engine.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/stage/multiplayer_api.h"

#ifdef TOOLS_ENABLED
/* This is editor only */
bool MultiplayerSpawner::_set(const StringName &in_name_arg, const Variant &in_value) {
	if (in_name_arg == "_spawnable_scene_count") {
		spawnable_scenes.resize(in_value);
		notify_property_list_changed();
		return true;
	} else {
		String ns = in_name_arg;
		if (ns.begins_with("scenes/")) {
			uint32_t index = ns.get_slicec('/', 1).to_int();
			RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(index, spawnable_scenes.size(), false);
			spawnable_scenes[index].path = ResourceUID::ensure_path(in_value);
			return true;
		}
	}
	return false;
}

bool MultiplayerSpawner::_get(const StringName &in_name_arg, Variant &out_ret) const {
	if (in_name_arg == "_spawnable_scene_count") {
		out_ret = spawnable_scenes.size();
		return true;
	} else {
		String ns = in_name_arg;
		if (ns.begins_with("scenes/")) {
			uint32_t index = ns.get_slicec('/', 1).to_int();
			RETURN_VALUE_IF_BAD_UNSIGNED_INDEX(index, spawnable_scenes.size(), false);
			out_ret = ResourceUID::path_to_uid(spawnable_scenes[index].path);
			return true;
		}
	}
	return false;
}

void MultiplayerSpawner::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	in_list_arg->push_back(PropertyInfo(Variant::INT, "_spawnable_scene_count", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_ARRAY, "Auto Spawn List,scenes/"));
	List<String> exts;
	ResourceLoader::get_recognized_extensions_for_type("Prefab", &exts);
	String ext_hint;
	for (const String &E : exts) {
		if (!ext_hint.is_empty()) {
			ext_hint += ",";
		}
		ext_hint += "*." + E;
	}
	for (uint32_t i = 0; i < spawnable_scenes.size(); i++) {
		in_list_arg->push_back(PropertyInfo(Variant::STRING, "scenes/" + itos(i), PROPERTY_HINT_FILE, ext_hint, PROPERTY_USAGE_EDITOR));
	}
}
#endif

PackedStringArray MultiplayerSpawner::get_configuration_warnings() const {
	PackedStringArray warnings = Entity::get_configuration_warnings();

	if (spawn_path.is_empty() || !has_entity(spawn_path)) {
		warnings.push_back(RTR("A valid NodePath must be set in the \"Spawn Path\" property in order for MultiplayerSpawner to be able to spawn Nodes."));
	}
	return warnings;
}

void MultiplayerSpawner::add_spawnable_scene(const String &in_path) {
	SpawnableScene sc;
	sc.path = ResourceUID::ensure_path(in_path);
	if (Engine::get_singleton()->is_editor_hint()) {
		RETURN_IF(!ResourceLoader::exists(sc.path));
	}
	spawnable_scenes.push_back(sc);
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
#endif
	Entity *node = get_spawn_node();
	if (spawnable_scenes.size() == 1 && node && !node->is_connected("child_entered_stage", member_callable(this, &MultiplayerSpawner::_node_added))) {
		node->connect("child_entered_stage", member_callable(this, &MultiplayerSpawner::_node_added));
	}
}

int MultiplayerSpawner::get_spawnable_scene_count() const {
	return spawnable_scenes.size();
}

String MultiplayerSpawner::get_spawnable_scene(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, (int)spawnable_scenes.size(), "");
	return spawnable_scenes[in_idx_arg].path;
}

void MultiplayerSpawner::clear_spawnable_scenes() {
	spawnable_scenes.clear();
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
#endif
	Entity *node = get_spawn_node();
	if (node && node->is_connected("child_entered_stage", member_callable(this, &MultiplayerSpawner::_node_added))) {
		node->disconnect("child_entered_stage", member_callable(this, &MultiplayerSpawner::_node_added));
	}
}

Vector<String> MultiplayerSpawner::_get_spawnable_scenes() const {
	Vector<String> ss;
	ss.resize(spawnable_scenes.size());
	for (int i = 0; i < ss.size(); i++) {
		ss.write[i] = ResourceUID::path_to_uid(spawnable_scenes[i].path);
	}
	return ss;
}

void MultiplayerSpawner::_set_spawnable_scenes(const Vector<String> &in_scenes) {
	clear_spawnable_scenes();
	for (int i = 0; i < in_scenes.size(); i++) {
		add_spawnable_scene(in_scenes[i]);
	}
}

void MultiplayerSpawner::register_members() {
	ClassRegistry::bind_method(D_METHOD("add_spawnable_scene", "path"), &MultiplayerSpawner::add_spawnable_scene);
	ClassRegistry::bind_method(D_METHOD("get_spawnable_scene_count"), &MultiplayerSpawner::get_spawnable_scene_count);
	ClassRegistry::bind_method(D_METHOD("get_spawnable_scene", "index"), &MultiplayerSpawner::get_spawnable_scene);
	ClassRegistry::bind_method(D_METHOD("clear_spawnable_scenes"), &MultiplayerSpawner::clear_spawnable_scenes);

	ClassRegistry::bind_method(D_METHOD("_get_spawnable_scenes"), &MultiplayerSpawner::_get_spawnable_scenes);
	ClassRegistry::bind_method(D_METHOD("_set_spawnable_scenes", "scenes"), &MultiplayerSpawner::_set_spawnable_scenes);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "_spawnable_scenes", PROPERTY_HINT_NONE, "", (PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_INTERNAL)), "_set_spawnable_scenes", "_get_spawnable_scenes");

	ClassRegistry::bind_method(D_METHOD("spawn", "data"), &MultiplayerSpawner::spawn, DEFVAL(Variant()));

	ClassRegistry::bind_method(D_METHOD("get_spawn_path"), &MultiplayerSpawner::get_spawn_path);
	ClassRegistry::bind_method(D_METHOD("set_spawn_path", "path"), &MultiplayerSpawner::set_spawn_path);
	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "spawn_path", PROPERTY_HINT_NONE, ""), "set_spawn_path", "get_spawn_path");

	ClassRegistry::bind_method(D_METHOD("get_spawn_limit"), &MultiplayerSpawner::get_spawn_limit);
	ClassRegistry::bind_method(D_METHOD("set_spawn_limit", "limit"), &MultiplayerSpawner::set_spawn_limit);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "spawn_limit", PROPERTY_HINT_RANGE, "0,1024,1,or_greater"), "set_spawn_limit", "get_spawn_limit");

	ClassRegistry::bind_method(D_METHOD("get_spawn_function"), &MultiplayerSpawner::get_spawn_function);
	ClassRegistry::bind_method(D_METHOD("set_spawn_function", "spawn_function"), &MultiplayerSpawner::set_spawn_function);
	ADD_PROPERTY(PropertyInfo(Variant::CALLABLE, "spawn_function", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_spawn_function", "get_spawn_function");

	ADD_SIGNAL(MethodInfo("despawned", PropertyInfo(Variant::OBJECT, "node", PROPERTY_HINT_RESOURCE_TYPE, Entity::get_static_class_name())));
	ADD_SIGNAL(MethodInfo("spawned", PropertyInfo(Variant::OBJECT, "node", PROPERTY_HINT_RESOURCE_TYPE, Entity::get_static_class_name())));
}

void MultiplayerSpawner::_update_spawn_node() {
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
#endif
	if (spawn_node.is_valid()) {
		Entity *node = ObjectRegistry::get_instance<Entity>(spawn_node);
		if (node && node->is_connected("child_entered_stage", member_callable(this, &MultiplayerSpawner::_node_added))) {
			node->disconnect("child_entered_stage", member_callable(this, &MultiplayerSpawner::_node_added));
		}
	}
	Entity *node = spawn_path.is_empty() && is_inside_stage() ? nullptr : get_entity_or_null(spawn_path);
	if (node) {
		spawn_node = node->get_instance_id();
		if (get_spawnable_scene_count()) {
			node->connect("child_entered_stage", member_callable(this, &MultiplayerSpawner::_node_added));
		}
	} else {
		spawn_node = ObjectID();
	}
}

void MultiplayerSpawner::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_POST_ENTER_STAGE: {
			_update_spawn_node();
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			_update_spawn_node();

			for (const KeyValue<ObjectID, SpawnInfo> &E : tracked_nodes) {
				Entity *node = ObjectRegistry::get_instance<Entity>(E.key);
				CONTINUE_IF(!node);
				node->disconnect(SCENE_NAME(stage_exiting), member_callable(this, &MultiplayerSpawner::_node_exit));
				get_multiplayer()->object_configuration_remove(node, this);
			}
			tracked_nodes.clear();
		} break;
	}
}

void MultiplayerSpawner::_node_added(Entity *in_node_arg) {
	if (!get_multiplayer()->has_multiplayer_peer() || !is_multiplayer_authority()) {
		return;
	}
	if (tracked_nodes.has(in_node_arg->get_instance_id())) {
		return;
	}
	const Entity *parent = get_spawn_node();
	if (!parent || in_node_arg->get_parent() != parent) {
		return;
	}
	int id = find_spawnable_scene_index_from_path(in_node_arg->get_scene_file_path());
	if (id == INVALID_ID) {
		return;
	}
	const String name = in_node_arg->get_name();
	RETURN_IF_MSG(name.validate_node_name() != name, vformat("Unable to auto-spawn node with reserved name: %s. Make sure to add your replicated scenes via 'add_child(node, true)' to produce valid names.", name));
	_track(in_node_arg, Variant(), id);
}

EntityPath MultiplayerSpawner::get_spawn_path() const {
	return spawn_path;
}

void MultiplayerSpawner::set_spawn_path(const EntityPath &in_path) {
	spawn_path = in_path;
	_update_spawn_node();
	update_configuration_warnings();
}

void MultiplayerSpawner::_track(Entity *in_node_arg, const Variant &in_argument, int in_scene_id) {
	ObjectID oid = in_node_arg->get_instance_id();
	if (!tracked_nodes.has(oid)) {
		tracked_nodes[oid] = SpawnInfo(in_argument.duplicate(true), in_scene_id);
		in_node_arg->connect(SCENE_NAME(stage_exiting), member_callable(this, &MultiplayerSpawner::_node_exit).bind(in_node_arg->get_instance_id()), CONNECT_ONE_SHOT);
		_spawn_notify(in_node_arg->get_instance_id());
	}
}

void MultiplayerSpawner::_spawn_notify(ObjectID in_id_arg) {
	get_multiplayer()->object_configuration_add(ObjectRegistry::get_instance(in_id_arg), this);
}

void MultiplayerSpawner::_node_exit(ObjectID in_id_arg) {
	Entity *node = ObjectRegistry::get_instance<Entity>(in_id_arg);
	RETURN_IF_NULL(node);
	if (tracked_nodes.has(in_id_arg)) {
		tracked_nodes.erase(in_id_arg);
		get_multiplayer()->object_configuration_remove(node, this);
	}
}

int MultiplayerSpawner::find_spawnable_scene_index_from_path(const String &in_scene_arg) const {
	for (uint32_t i = 0; i < spawnable_scenes.size(); i++) {
		if (spawnable_scenes[i].path == in_scene_arg) {
			return i;
		}
	}
	return INVALID_ID;
}

int MultiplayerSpawner::find_spawnable_scene_index_from_object(const ObjectID &in_id_arg) const {
	const SpawnInfo *info = tracked_nodes.getptr(in_id_arg);
	return info ? info->id : INVALID_ID;
}

const Variant MultiplayerSpawner::get_spawn_argument(const ObjectID &in_id_arg) const {
	const SpawnInfo *info = tracked_nodes.getptr(in_id_arg);
	return info ? info->args : Variant();
}

Entity *MultiplayerSpawner::instantiate_scene(int in_id_arg) {
	RETURN_VALUE_IF_MSG(spawn_limit && spawn_limit <= tracked_nodes.size(), nullptr, "Spawn limit reached!");
	RETURN_VALUE_IF_BAD_UNSIGNED_INDEX((uint32_t)in_id_arg, spawnable_scenes.size(), nullptr);
	SpawnableScene &sc = spawnable_scenes[in_id_arg];
	if (sc.cache.is_null()) {
		sc.cache = ResourceLoader::load(sc.path);
	}
	RETURN_VALUE_IF_MSG(sc.cache.is_null(), nullptr, "Invalid spawnable scene: " + sc.path);
	return sc.cache->instantiate();
}

Entity *MultiplayerSpawner::instantiate_custom(const Variant &in_data_arg) {
	RETURN_VALUE_IF_MSG(spawn_limit && spawn_limit <= tracked_nodes.size(), nullptr, "Spawn limit reached!");
	RETURN_VALUE_IF_MSG(!spawn_function.is_valid(), nullptr, "Custom spawn requires a valid 'spawn_function'.");
	const Variant *argv[1] = { &in_data_arg };
	Variant ret;
	Callable::CallError ce;
	spawn_function.callp(argv, 1, ret, ce);
	RETURN_VALUE_IF_MSG(ce.error != Callable::CallError::CALL_OK, nullptr, "Failed to call spawn function.");
	RETURN_VALUE_IF_MSG(ret.get_type() != Variant::OBJECT, nullptr, "The spawn function must return a Entity.");
	return Object::cast_to<Entity>(ret.operator Object *());
}

Entity *MultiplayerSpawner::spawn(const Variant &in_data_arg) {
	RETURN_VALUE_IF(!is_inside_stage() || !get_multiplayer()->has_multiplayer_peer() || !is_multiplayer_authority(), nullptr);
	RETURN_VALUE_IF_MSG(spawn_limit && spawn_limit <= tracked_nodes.size(), nullptr, "Spawn limit reached!");
	RETURN_VALUE_IF_MSG(!spawn_function.is_valid(), nullptr, "Custom spawn requires the 'spawn_function' property to be a valid callable.");

	Entity *parent = get_spawn_node();
	RETURN_VALUE_IF_NULL_MSG(parent, nullptr, "Cannot find spawn node.");

	Entity *node = instantiate_custom(in_data_arg);
	RETURN_VALUE_IF_NULL_MSG(node, nullptr, "The 'spawn_function' callable must return a valid node.");

	_track(node, in_data_arg);
	parent->add_child(node, true);
	return node;
}
