/**************************************************************************/
/*  entity_network.cpp                                                    */

#include "core/object/class_registry.h"
#include "scene/stage/entity.h"
#include "scene/stage/multiplayer_api.h"
#include "scene/stage/stage.h"

void Entity::set_multiplayer_authority(int in_peer_id, bool in_recursive) {
	RETURN_IF_WRONG_THREAD
	data.multiplayer_authority = in_peer_id;
	if (!in_recursive) {
		return;
	}
	for (const KeyValue<StringName, Entity *> &entry : data.children) {
		entry.value->set_multiplayer_authority(in_peer_id, true);
	}
}

int Entity::get_multiplayer_authority() const {
	return data.multiplayer_authority;
}

bool Entity::is_multiplayer_authority() const {
	RETURN_VALUE_IF(!is_inside_stage(), false);

	const Ref<MultiplayerAPI> api = get_multiplayer();
	return api.is_valid() && api->get_unique_id() == data.multiplayer_authority;
}

// The config maps method names to their settings. A nil value removes a method.
void Entity::rpc_config(const StringName &in_method, const Variant &in_config) {
	RETURN_IF_WRONG_THREAD
	if (data.rpc_config.get_type() != Variant::DICTIONARY) {
		data.rpc_config = Dictionary();
	}
	// The dictionary is shared with the variant, so edits land in place.
	Dictionary methods = data.rpc_config;
	if (in_config.get_type() == Variant::NIL) {
		methods.erase(in_method);
		return;
	}
	RETURN_IF(in_config.get_type() != Variant::DICTIONARY);
	methods[in_method] = in_config;
}

const Variant Entity::get_entity_rpc_config() const {
	return data.rpc_config;
}

// The two helpers below report a bad script call in the shape the script layer expects.
static Error entity_refuse_argument_count(Callable::CallError &out_error_arg, int in_minimum) {
	out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
	out_error_arg.expected = in_minimum;
	return ERR_INVALID_PARAMETER;
}

static Error entity_refuse_argument(Callable::CallError &out_error_arg, int in_argument, Variant::Type in_expected) {
	out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
	out_error_arg.argument = in_argument;
	out_error_arg.expected = in_expected;
	return ERR_INVALID_PARAMETER;
}

// `in_args` starts at the method name. A send that fails is still a well formed script call.
Error Entity::_rpc_forward(int in_peer_id, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	const StringName method = (*in_args[0]).operator StringName();
	const Error err = rpcp(in_peer_id, method, &in_args[1], in_argcount - 1);
	out_error_arg.error = Callable::CallError::CALL_OK;
	return err;
}

// The script form `rpc(method, ...)`, which sends to every peer.
Error Entity::_rpc_bind(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	if (in_argcount < 1) {
		return entity_refuse_argument_count(out_error_arg, 1);
	}
	if (!in_args[0]->is_string()) {
		return entity_refuse_argument(out_error_arg, 0, Variant::STRING_NAME);
	}
	return _rpc_forward(0, in_args, in_argcount, out_error_arg);
}

// The script form `rpc_id(peer, method, ...)`.
Error Entity::_rpc_id_bind(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	if (in_argcount < 2) {
		return entity_refuse_argument_count(out_error_arg, 2);
	}
	if (in_args[0]->get_type() != Variant::INT) {
		return entity_refuse_argument(out_error_arg, 0, Variant::INT);
	}
	if (!in_args[1]->is_string()) {
		return entity_refuse_argument(out_error_arg, 1, Variant::STRING_NAME);
	}
	return _rpc_forward(*in_args[0], &in_args[1], in_argcount - 1, out_error_arg);
}

Error Entity::rpcp(int in_peer_id, const StringName &in_method, const Variant **in_arg, int in_argcount) {
	RETURN_VALUE_IF(!is_inside_stage(), ERR_UNCONFIGURED);

	const Ref<MultiplayerAPI> api = get_multiplayer();
	if (api.is_null()) {
		return ERR_UNCONFIGURED;
	}
	return api->rpcp(this, in_peer_id, in_method, in_arg, in_argcount);
}

// Each branch of the stage may have its own API, picked by path.
Ref<MultiplayerAPI> Entity::get_multiplayer() const {
	if (!is_inside_stage()) {
		return Ref<MultiplayerAPI>();
	}
	return data.tree->get_multiplayer(get_path());
}
