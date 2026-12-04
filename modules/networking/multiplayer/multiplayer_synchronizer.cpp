/**************************************************************************/
/*  multiplayer_synchronizer.cpp                                          */

#include "multiplayer_synchronizer.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "scene/stage/multiplayer_api.h"

Object *MultiplayerSynchronizer::_get_prop_target(Object *in_obj, const EntityPath &in_path) {
	if (in_path.get_name_count() == 0) {
		return in_obj;
	}
	Entity *node = Object::cast_to<Entity>(in_obj);
	RETURN_VALUE_IF_MSG(!node || !node->has_entity(in_path), nullptr, vformat("Entity '%s' not found.", in_path));
	return node->get_entity(in_path);
}

void MultiplayerSynchronizer::_stop() {
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
#endif
	root_node_cache = ObjectID();
	Entity *node = is_inside_stage() ? get_entity_or_null(root_path) : nullptr;
	if (node) {
		get_multiplayer()->object_configuration_remove(node, this);
	}
	reset();
}

void MultiplayerSynchronizer::_start() {
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
#endif
	root_node_cache = ObjectID();
	reset();
	Entity *node = is_inside_stage() ? get_entity_or_null(root_path) : nullptr;
	if (node) {
		root_node_cache = node->get_instance_id();
		get_multiplayer()->object_configuration_add(node, this);
		_update_process();
	}
}

void MultiplayerSynchronizer::_update_process() {
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
#endif
	Entity *node = is_inside_stage() ? get_entity_or_null(root_path) : nullptr;
	if (!node) {
		return;
	}
	set_internal_frame_enabled(false);
	set_internal_step_enabled(false);
	if (!visibility_filters.size()) {
		return;
	}
	switch (visibility_update_mode) {
		case VISIBILITY_PROCESS_IDLE:
			set_internal_frame_enabled(true);
			break;
		case VISIBILITY_PROCESS_PHYSICS:
			set_internal_step_enabled(true);
			break;
		case VISIBILITY_PROCESS_NONE:
			break;
	}
}

Entity *MultiplayerSynchronizer::get_root_node() {
	return root_node_cache.is_valid() ? ObjectRegistry::get_instance<Entity>(root_node_cache) : nullptr;
}

void MultiplayerSynchronizer::reset() {
	net_id = 0;
	last_sync_usec = 0;
	last_inbound_sync = 0;
	last_watch_usec = 0;
	sync_started = false;
	watchers.clear();
}

uint32_t MultiplayerSynchronizer::get_net_id() const {
	return net_id;
}

void MultiplayerSynchronizer::set_net_id(uint32_t in_net_id) {
	net_id = in_net_id;
}

bool MultiplayerSynchronizer::update_outbound_sync_time(uint64_t in_usec) {
	if (last_sync_usec == in_usec) {
		// last_sync_usec has been updated in this frame.
		return true;
	}
	if (in_usec < last_sync_usec + sync_interval_usec) {
		// Too soon, should skip this synchronization frame.
		return false;
	}
	last_sync_usec = in_usec;
	return true;
}

bool MultiplayerSynchronizer::update_inbound_sync_time(uint16_t in_network_time) {
	if (!sync_started) {
		sync_started = true;
	} else if (in_network_time <= last_inbound_sync && last_inbound_sync - in_network_time < 32767) {
		return false;
	}
	last_inbound_sync = in_network_time;
	return true;
}

PackedStringArray MultiplayerSynchronizer::get_configuration_warnings() const {
	PackedStringArray warnings = Entity::get_configuration_warnings();

	if (root_path.is_empty() || !has_entity(root_path)) {
		warnings.push_back(RTR("A valid NodePath must be set in the \"Root Path\" property in order for MultiplayerSynchronizer to be able to synchronize properties."));
	}

	return warnings;
}

Error MultiplayerSynchronizer::get_state(const List<EntityPath> &in_properties, Object *in_obj, Vector<Variant> &out_variant, Vector<const Variant *> &out_variant_ptrs) {
	RETURN_VALUE_IF_NULL(in_obj, ERR_INVALID_PARAMETER);
	out_variant.resize(in_properties.size());
	out_variant_ptrs.resize(out_variant.size());
	int i = 0;
	for (const EntityPath &prop : in_properties) {
		bool valid = false;
		const Object *obj = _get_prop_target(in_obj, prop);
		RETURN_VALUE_IF_NULL(obj, FAILED);
		out_variant.write[i] = obj->get_indexed(prop.get_subnames(), &valid);
		out_variant_ptrs.write[i] = &out_variant[i];
		RETURN_VALUE_IF_MSG(!valid, ERR_INVALID_DATA, vformat("Property '%s' not found.", prop));
		i++;
	}
	return OK;
}

Error MultiplayerSynchronizer::set_state(const List<EntityPath> &in_properties, Object *in_obj, const Vector<Variant> &in_state_arg) {
	RETURN_VALUE_IF_NULL(in_obj, ERR_INVALID_PARAMETER);
	int i = 0;
	for (const EntityPath &prop : in_properties) {
		Object *obj = _get_prop_target(in_obj, prop);
		RETURN_VALUE_IF_NULL(obj, FAILED);
		obj->set_indexed(prop.get_subnames(), in_state_arg[i]);
		i += 1;
	}
	return OK;
}

bool MultiplayerSynchronizer::is_visibility_public() const {
	return peer_visibility.has(0);
}

void MultiplayerSynchronizer::set_visibility_public(bool in_visible) {
	set_visibility_for(0, in_visible);
}

bool MultiplayerSynchronizer::is_visible_to(int in_peer) {
	if (visibility_filters.size()) {
		Variant arg = in_peer;
		const Variant *argv[1] = { &arg };
		for (Callable filter : visibility_filters) {
			Variant ret;
			Callable::CallError err;
			filter.callp(argv, 1, ret, err);
			RETURN_VALUE_IF(err.error != Callable::CallError::CALL_OK || ret.get_type() != Variant::BOOL, false);
			if (!ret.operator bool()) {
				return false;
			}
		}
	}
	return peer_visibility.has(0) || peer_visibility.has(in_peer);
}

void MultiplayerSynchronizer::add_visibility_filter(Callable in_callback) {
	visibility_filters.insert(in_callback);
	_update_process();
}

void MultiplayerSynchronizer::remove_visibility_filter(Callable in_callback) {
	visibility_filters.erase(in_callback);
	_update_process();
}

void MultiplayerSynchronizer::set_visibility_for(int in_peer, bool in_visible) {
	if (peer_visibility.has(in_peer) == in_visible) {
		return;
	}
	if (in_visible) {
		peer_visibility.insert(in_peer);
	} else {
		peer_visibility.erase(in_peer);
	}
	update_visibility(in_peer);
}

bool MultiplayerSynchronizer::get_visibility_for(int in_peer) const {
	return peer_visibility.has(in_peer);
}

void MultiplayerSynchronizer::set_visibility_update_mode(VisibilityUpdateMode in_mode) {
	visibility_update_mode = in_mode;
	_update_process();
}

MultiplayerSynchronizer::VisibilityUpdateMode MultiplayerSynchronizer::get_visibility_update_mode() const {
	return visibility_update_mode;
}

void MultiplayerSynchronizer::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_root_path", "path"), &MultiplayerSynchronizer::set_root_path);
	ClassRegistry::bind_method(D_METHOD("get_root_path"), &MultiplayerSynchronizer::get_root_path);

	ClassRegistry::bind_method(D_METHOD("set_replication_interval", "milliseconds"), &MultiplayerSynchronizer::set_replication_interval);
	ClassRegistry::bind_method(D_METHOD("get_replication_interval"), &MultiplayerSynchronizer::get_replication_interval);

	ClassRegistry::bind_method(D_METHOD("set_delta_interval", "milliseconds"), &MultiplayerSynchronizer::set_delta_interval);
	ClassRegistry::bind_method(D_METHOD("get_delta_interval"), &MultiplayerSynchronizer::get_delta_interval);

	ClassRegistry::bind_method(D_METHOD("set_replication_config", "config"), &MultiplayerSynchronizer::set_replication_config);
	ClassRegistry::bind_method(D_METHOD("get_replication_config"), &MultiplayerSynchronizer::get_replication_config);

	ClassRegistry::bind_method(D_METHOD("set_visibility_update_mode", "mode"), &MultiplayerSynchronizer::set_visibility_update_mode);
	ClassRegistry::bind_method(D_METHOD("get_visibility_update_mode"), &MultiplayerSynchronizer::get_visibility_update_mode);
	ClassRegistry::bind_method(D_METHOD("update_visibility", "for_peer"), &MultiplayerSynchronizer::update_visibility, DEFVAL(0));

	ClassRegistry::bind_method(D_METHOD("set_visibility_public", "visible"), &MultiplayerSynchronizer::set_visibility_public);
	ClassRegistry::bind_method(D_METHOD("is_visibility_public"), &MultiplayerSynchronizer::is_visibility_public);

	ClassRegistry::bind_method(D_METHOD("add_visibility_filter", "filter"), &MultiplayerSynchronizer::add_visibility_filter);
	ClassRegistry::bind_method(D_METHOD("remove_visibility_filter", "filter"), &MultiplayerSynchronizer::remove_visibility_filter);
	ClassRegistry::bind_method(D_METHOD("set_visibility_for", "peer", "visible"), &MultiplayerSynchronizer::set_visibility_for);
	ClassRegistry::bind_method(D_METHOD("get_visibility_for", "peer"), &MultiplayerSynchronizer::get_visibility_for);

	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "root_path"), "set_root_path", "get_root_path");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "replication_interval", PROPERTY_HINT_RANGE, "0,5,0.001,suffix:s"), "set_replication_interval", "get_replication_interval");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "delta_interval", PROPERTY_HINT_RANGE, "0,5,0.001,suffix:s"), "set_delta_interval", "get_delta_interval");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "replication_config", PROPERTY_HINT_RESOURCE_TYPE, SceneReplicationConfig::get_static_class_name(), PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_EDITOR_INSTANTIATE_OBJECT), "set_replication_config", "get_replication_config");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "visibility_update_mode", PROPERTY_HINT_ENUM, "Idle,Physics,None"), "set_visibility_update_mode", "get_visibility_update_mode");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "public_visibility"), "set_visibility_public", "is_visibility_public");

	BIND_ENUM_VALUE(VISIBILITY_PROCESS_IDLE);
	BIND_ENUM_VALUE(VISIBILITY_PROCESS_PHYSICS);
	BIND_ENUM_VALUE(VISIBILITY_PROCESS_NONE);

	ADD_SIGNAL(MethodInfo("synchronized"));
	ADD_SIGNAL(MethodInfo("delta_synchronized"));
	ADD_SIGNAL(MethodInfo("visibility_changed", PropertyInfo(Variant::INT, "for_peer")));
}

void MultiplayerSynchronizer::_notification(int in_what) {
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
#endif
	if (root_path.is_empty()) {
		return;
	}

	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			_start();
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			_stop();
		} break;

		case NOTIFICATION_INTERNAL_FRAME:
		case NOTIFICATION_INTERNAL_STEP: {
			update_visibility(0);
		} break;
	}
}

void MultiplayerSynchronizer::set_replication_interval(double in_interval) {
	RETURN_IF_MSG(in_interval < 0, "Interval must be greater or equal to 0 (where 0 means default)");
	sync_interval_usec = uint64_t(in_interval * 1000 * 1000);
}

double MultiplayerSynchronizer::get_replication_interval() const {
	return double(sync_interval_usec) / 1000.0 / 1000.0;
}

void MultiplayerSynchronizer::set_delta_interval(double in_interval) {
	RETURN_IF_MSG(in_interval < 0, "Interval must be greater or equal to 0 (where 0 means default)");
	delta_interval_usec = uint64_t(in_interval * 1000 * 1000);
}

double MultiplayerSynchronizer::get_delta_interval() const {
	return double(delta_interval_usec) / 1000.0 / 1000.0;
}

void MultiplayerSynchronizer::set_replication_config(Ref<SceneReplicationConfig> in_config) {
	replication_config = in_config;
}

Ref<SceneReplicationConfig> MultiplayerSynchronizer::get_replication_config() {
	return replication_config;
}

void MultiplayerSynchronizer::update_visibility(int in_for_peer) {
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
#endif
	Entity *node = is_inside_stage() ? get_entity_or_null(root_path) : nullptr;
	if (node && get_multiplayer()->has_multiplayer_peer() && is_multiplayer_authority()) {
		emit_signal(SCENE_NAME(visibility_changed), in_for_peer);
	}
}

void MultiplayerSynchronizer::set_root_path(const EntityPath &in_path) {
	if (in_path == root_path) {
		return;
	}
	_stop();
	root_path = in_path;
	_start();
	update_configuration_warnings();
}

EntityPath MultiplayerSynchronizer::get_root_path() const {
	return root_path;
}

void MultiplayerSynchronizer::set_multiplayer_authority(int in_peer_id, bool in_recursive) {
	if (get_multiplayer_authority() == in_peer_id) {
		return;
	}
	_stop();
	Entity::set_multiplayer_authority(in_peer_id, in_recursive);
	_start();
}

Error MultiplayerSynchronizer::_watch_changes(uint64_t in_usec) {
	RETURN_VALUE_IF(replication_config.is_null(), FAILED);
	const List<EntityPath> props(replication_config->get_watch_properties());
	if (props.size() != watchers.size()) {
		watchers.resize(props.size());
	}
	if (props.is_empty()) {
		return OK;
	}
	Entity *node = get_root_node();
	RETURN_VALUE_IF_NULL(node, FAILED);
	int idx = -1;
	Watcher *ptr = watchers.ptrw();
	for (const EntityPath &prop : props) {
		idx++;
		bool valid = false;
		const Object *obj = _get_prop_target(node, prop);
		CONTINUE_IF_MSG(!obj, vformat("Entity not found for property '%s'.", prop));
		Variant v = obj->get_indexed(prop.get_subnames(), &valid);
		CONTINUE_IF_MSG(!valid, vformat("Property '%s' not found.", prop));
		Watcher &w = ptr[idx];
		if (w.prop != prop) {
			w.prop = prop;
			w.value = v.duplicate(true);
			w.last_change_usec = in_usec;
		} else if (!w.value.hash_compare(v)) {
			w.value = v.duplicate(true);
			w.last_change_usec = in_usec;
		}
	}
	return OK;
}

List<Variant> MultiplayerSynchronizer::get_delta_state(uint64_t in_cur_usec, uint64_t in_last_usec, uint64_t &out_indexes) {
	out_indexes = 0;
	List<Variant> out;

	if (last_watch_usec == in_cur_usec) {
		// We already watched for changes in this frame.

	} else if (in_cur_usec < in_last_usec + delta_interval_usec) {
		// Too soon skip delta synchronization.
		return out;

	} else {
		// Watch for changes.
		Error err = _watch_changes(in_cur_usec);
		RETURN_VALUE_IF(err != OK, out);
		last_watch_usec = in_cur_usec;
	}

	const Watcher *ptr = watchers.size() ? watchers.ptr() : nullptr;
	for (int i = 0; i < watchers.size(); i++) {
		const Watcher &w = ptr[i];
		if (w.last_change_usec <= in_last_usec) {
			continue;
		}
		out.push_back(w.value);
		out_indexes |= 1ULL << i;
	}
	return out;
}

List<EntityPath> MultiplayerSynchronizer::get_delta_properties(uint64_t in_indexes) {
	List<EntityPath> out;
	RETURN_VALUE_IF(replication_config.is_null(), out);
	const List<EntityPath> watch_props(replication_config->get_watch_properties());
	int idx = 0;
	for (const EntityPath &prop : watch_props) {
		if ((in_indexes & (1ULL << idx++)) == 0) {
			continue;
		}
		out.push_back(prop);
	}
	return out;
}

SceneReplicationConfig *MultiplayerSynchronizer::get_replication_config_ptr() const {
	return replication_config.ptr();
}

MultiplayerSynchronizer::MultiplayerSynchronizer() {
	// Publicly visible by default.
	peer_visibility.insert(0);
}
