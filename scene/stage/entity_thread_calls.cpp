/**************************************************************************/
/*  entity_thread_calls.cpp                                               */

#include "scene/stage/entity.h"
#include "scene/stage/stage.h"

// The script forms pass the method name first and its arguments after it.
[[nodiscard]] static bool entity_has_method_argument(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	if (in_argcount < 1) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS;
		out_error_arg.expected = 1;
		return false;
	}
	if (!in_args[0]->is_string()) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
		out_error_arg.argument = 0;
		out_error_arg.expected = Variant::STRING_NAME;
		return false;
	}
	out_error_arg.error = Callable::CallError::CALL_OK;
	return true;
}

Variant Entity::_call_deferred_thread_group_bind(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	if (entity_has_method_argument(in_args, in_argcount, out_error_arg)) {
		const StringName method = *in_args[0];
		call_deferred_thread_groupp(method, &in_args[1], in_argcount - 1, true);
	}
	return Variant();
}

Variant Entity::_call_thread_safe_bind(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	if (entity_has_method_argument(in_args, in_argcount, out_error_arg)) {
		const StringName method = *in_args[0];
		call_thread_safep(method, &in_args[1], in_argcount - 1, true);
	}
	return Variant();
}

// The three deferred forms queue on the node's process group, which only exists inside a stage.
void Entity::call_deferred_thread_groupp(const StringName &in_method, const Variant **in_args, int in_argcount, bool in_show_error) {
	RETURN_IF(!is_inside_stage());
	static_cast<Stage::ProcessGroup *>(data.process_group)->call_queue.push_callp(this, in_method, in_args, in_argcount, in_show_error);
}

void Entity::set_deferred_thread_group(const StringName &in_property, const Variant &in_value) {
	RETURN_IF(!is_inside_stage());
	static_cast<Stage::ProcessGroup *>(data.process_group)->call_queue.push_set(this, in_property, in_value);
}

void Entity::notify_deferred_thread_group(int in_notification) {
	RETURN_IF(!is_inside_stage());
	static_cast<Stage::ProcessGroup *>(data.process_group)->call_queue.push_notification(this, in_notification);
}

// The thread safe forms act at once where that is allowed and defer everywhere else.
void Entity::call_thread_safep(const StringName &in_method, const Variant **in_args, int in_argcount, bool in_show_error) {
	if (!is_accessible_from_caller_thread()) {
		call_deferred_thread_groupp(in_method, in_args, in_argcount, in_show_error);
		return;
	}
	Callable::CallError call_error;
	callp(in_method, in_args, in_argcount, call_error);
	const bool failed = call_error.error != Callable::CallError::CALL_OK;
	if (in_show_error && failed) {
		RETURN_AFTER_ERROR_MSG("Error calling method from 'call_threadp': " + Variant::get_call_error_text(this, in_method, in_args, in_argcount, call_error) + ".");
	}
}

void Entity::set_thread_safe(const StringName &in_property, const Variant &in_value) {
	if (!is_accessible_from_caller_thread()) {
		set_deferred_thread_group(in_property, in_value);
		return;
	}
	set(in_property, in_value);
}

void Entity::notify_thread_safe(int in_notification) {
	if (!is_accessible_from_caller_thread()) {
		notify_deferred_thread_group(in_notification);
		return;
	}
	notification(in_notification);
}

#ifdef DEBUG_ENABLED
// Debug builds refuse these `Object` calls from a thread that doesn't own the node.
// Most of them only add that check, so they are listed as data.
#define ENTITY_GUARDED_ACTION(m_declaration, m_forward) \
	void Entity::m_declaration { \
		RETURN_IF_WRONG_THREAD; \
		Object::m_forward; \
	}
#define ENTITY_GUARDED_RESULT(m_type, m_declaration, m_forward, m_refusal) \
	m_type Entity::m_declaration { \
		RETURN_VALUE_IF_WRONG_THREAD(m_refusal); \
		return Object::m_forward; \
	}

ENTITY_GUARDED_ACTION(set_script(const Variant &in_script), set_script(in_script))
ENTITY_GUARDED_RESULT(Variant, get_script() const, get_script(), Variant())
ENTITY_GUARDED_RESULT(bool, has_meta(const StringName &in_name_arg) const, has_meta(in_name_arg), false)
ENTITY_GUARDED_RESULT(Variant, get_meta(const StringName &in_name_arg, const Variant &in_default) const, get_meta(in_name_arg, in_default), Variant())
ENTITY_GUARDED_ACTION(get_meta_list(List<StringName> *in_list_arg) const, get_meta_list(in_list_arg))
ENTITY_GUARDED_RESULT(Error, emit_signalp(const StringName &in_name_arg, const Variant **in_args, int in_argcount), emit_signalp(in_name_arg, in_args, in_argcount), ERR_INVALID_PARAMETER)
ENTITY_GUARDED_RESULT(bool, has_signal(const StringName &in_name_arg) const, has_signal(in_name_arg), false)
ENTITY_GUARDED_ACTION(get_signal_list(List<MethodInfo> *in_signals) const, get_signal_list(in_signals))
ENTITY_GUARDED_ACTION(get_signal_connection_list(const StringName &in_signal, List<Connection> *in_connections) const, get_signal_connection_list(in_signal, in_connections))
ENTITY_GUARDED_ACTION(get_all_signal_connections(List<Connection> *in_connections) const, get_all_signal_connections(in_connections))
ENTITY_GUARDED_RESULT(int, get_persistent_signal_connection_count() const, get_persistent_signal_connection_count(), 0)
ENTITY_GUARDED_RESULT(uint32_t, get_signal_connection_flags(const StringName &in_signal, const Callable &in_callable) const, get_signal_connection_flags(in_signal, in_callable), 0)
ENTITY_GUARDED_ACTION(get_signals_connected_to_this(List<Connection> *in_connections) const, get_signals_connected_to_this(in_connections))
ENTITY_GUARDED_RESULT(bool, is_connected(const StringName &in_signal, const Callable &in_callable) const, is_connected(in_signal, in_callable), false)
ENTITY_GUARDED_RESULT(bool, has_connections(const StringName &in_signal) const, has_connections(in_signal), false)

#undef ENTITY_GUARDED_ACTION
#undef ENTITY_GUARDED_RESULT

// Metadata and saved connections are part of the scene, so the editor hears about changes.
void Entity::set_meta(const StringName &in_name_arg, const Variant &in_value) {
	RETURN_IF_WRONG_THREAD;
	Object::set_meta(in_name_arg, in_value);
	_emit_editor_state_changed();
}

void Entity::remove_meta(const StringName &in_name_arg) {
	RETURN_IF_WRONG_THREAD;
	Object::remove_meta(in_name_arg);
	_emit_editor_state_changed();
}

Error Entity::connect(const StringName &in_signal, const Callable &in_callable, uint32_t in_flags_arg) {
	RETURN_VALUE_IF_WRONG_THREAD(ERR_INVALID_PARAMETER);
	const Error result = Object::connect(in_signal, in_callable, in_flags_arg);
#ifdef TOOLS_ENABLED
	if (in_flags_arg & CONNECT_PERSIST) {
		_emit_editor_state_changed();
	}
#endif
	return result;
}

void Entity::disconnect(const StringName &in_signal, const Callable &in_callable) {
	RETURN_IF_WRONG_THREAD;
#ifdef TOOLS_ENABLED
	// Read before the connection goes. The thread is checked already, so the override is skipped.
	const uint32_t flags = Object::get_signal_connection_flags(in_signal, in_callable);
	if (Object::_disconnect(in_signal, in_callable) && (flags & CONNECT_PERSIST)) {
		_emit_editor_state_changed();
	}
#else
	Object::_disconnect(in_signal, in_callable);
#endif
}
#endif
