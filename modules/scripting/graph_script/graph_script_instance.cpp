/**************************************************************************/
/*  graph_script_instance.cpp                                             */

#include "graph_script_instance.h"

#include "graph_call.h"
#include "graph_script_language.h"

#include "core/config/project_settings.h"
#include "scene/stage/entity.h"

namespace {

// Converts the arguments of a call to the types the function declares. Returns false and sets
// the error when the count or a type is wrong.
bool convert_arguments(const GraphSignature &in_signature, const Variant **in_args, int in_argcount, Vector<Variant> &out_arguments, Callable::CallError &out_error_arg) {
	const int expected = in_signature.arguments.size();
	if (in_argcount != expected) {
		out_error_arg.error = in_argcount < expected ? Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS : Callable::CallError::CALL_ERROR_TOO_MANY_ARGUMENTS;
		out_error_arg.expected = expected;
		return false;
	}
	for (int i = 0; i < expected; i++) {
		Variant converted;
		if (!GraphSignatures::convert(in_signature.arguments[i].type, *in_args[i], converted)) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = i;
			out_error_arg.expected = in_signature.arguments[i].type;
			return false;
		}
		out_arguments.push_back(converted);
	}
	return true;
}

} // namespace

GraphScriptInstance::GraphScriptInstance(const Ref<GraphScript> &in_script, Object *in_owner) :
		script(in_script), owner(in_owner) {
	random.instantiate();
	for (const GraphVariable &variable : script->get_declared_variables()) {
		// An array or dictionary default must not be shared between instances.
		values[variable.name] = variable.default_value.duplicate(true);
	}
	script->add_instance(this);
}

GraphScriptInstance::~GraphScriptInstance() {
	_drop_waiting();
	script->remove_instance(this);
}

void GraphScriptInstance::_drop_waiting() {
	// A drop never touches the list, so it is safe to walk it.
	for (const Ref<GraphCall> &call : waiting) {
		call->drop();
	}
	waiting.clear();
}

void GraphScriptInstance::add_waiting(const Ref<GraphCall> &in_call) {
	waiting.push_back(in_call);
}

void GraphScriptInstance::remove_waiting(const GraphCall *in_call) {
	for (int i = 0; i < waiting.size(); i++) {
		if (waiting[i].ptr() == in_call) {
			waiting.remove_at(i);
			return;
		}
	}
}

void GraphScriptInstance::drop_waiting_calls() {
	if (waiting.is_empty()) {
		return;
	}
	GraphScriptLanguage::get_singleton()->report_error(vformat("The script changed while %d calls were waiting. The calls are dropped.", waiting.size()));
	_drop_waiting();
}

void GraphScriptInstance::refresh() {
	HashMap<StringName, Variant> kept;
	for (const GraphVariable &variable : script->get_declared_variables()) {
		const HashMap<StringName, Variant>::ConstIterator found = values.find(variable.name);
		// The type nil holds any value.
		const bool keeps = found && (variable.type == Variant::NIL || found->value.get_type() == variable.type);
		kept[variable.name] = keeps ? found->value : variable.default_value.duplicate(true);
	}
	values = kept;
}

void GraphScriptInstance::list_members(List<String> *out_names, List<Variant> *out_values) const {
	for (const GraphVariable &variable : script->get_declared_variables()) {
		Variant value;
		get(variable.name, value);
		out_names->push_back(variable.name);
		out_values->push_back(value);
	}
}

bool GraphScriptInstance::set(const StringName &in_name_arg, const Variant &in_value) {
	const GraphVariable *variable = script->get_variable(in_name_arg);
	Variant converted;
	if (!variable || !GraphSignatures::convert(variable->type, in_value, converted)) {
		return false;
	}
	values[in_name_arg] = converted;
	return true;
}

bool GraphScriptInstance::get(const StringName &in_name_arg, Variant &out_ret) const {
	const GraphVariable *variable = script->get_variable(in_name_arg);
	if (!variable) {
		return false;
	}
	const HashMap<StringName, Variant>::ConstIterator found = values.find(in_name_arg);
	out_ret = found ? found->value : variable->default_value;
	return true;
}

void GraphScriptInstance::get_property_list(List<PropertyInfo> *out_properties) const {
	script->get_script_property_list(out_properties);
}

Variant::Type GraphScriptInstance::get_property_type(const StringName &in_name_arg, bool *out_is_valid) const {
	const GraphVariable *variable = script->get_variable(in_name_arg);
	if (out_is_valid) {
		*out_is_valid = variable != nullptr;
	}
	return variable ? variable->type : Variant::NIL;
}

bool GraphScriptInstance::property_can_revert(const StringName &in_name_arg) const {
	return script->get_variable(in_name_arg) != nullptr;
}

bool GraphScriptInstance::property_get_revert(const StringName &in_name_arg, Variant &out_ret) const {
	return script->get_property_default_value(in_name_arg, out_ret);
}

void GraphScriptInstance::get_method_list(List<MethodInfo> *out_list) const {
	script->get_script_method_list(out_list);
}

bool GraphScriptInstance::has_method(const StringName &in_method) const {
	return script->has_method(in_method);
}

Variant GraphScriptInstance::callp(const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	const GraphCompiledFunction *function = script->get_compiled(in_method);
	if (!function) {
		out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_METHOD;
		return Variant();
	}
	out_error_arg.error = Callable::CallError::CALL_OK;
	if (!function->error.is_empty()) {
		GraphScriptLanguage::get_singleton()->report_error(function->error);
		return Variant();
	}
	Vector<Variant> arguments;
	if (!convert_arguments(function->signature, in_args, in_argcount, arguments, out_error_arg)) {
		return Variant();
	}
	if (too_deep || depth >= MAX_CALL_DEPTH) {
		if (!too_deep) {
			GraphScriptLanguage::get_singleton()->report_error(vformat("Function '%s' calls itself deeper than %d levels. The call is dropped.", in_method, MAX_CALL_DEPTH));
		}
		too_deep = true;
		return Variant();
	}
	depth++;
	Ref<GraphCall> call;
	call.instantiate(this, function, GET_PROJECT_SETTING_CACHED(int64_t, "graph_script/runtime/step_budget"));
	const Variant result = call->run(arguments);
	depth--;
	too_deep = too_deep && depth > 0;
	// A call that waits goes to its caller. The caller may await it, and the instance keeps it.
	return call->is_waiting() ? Variant(call) : result;
}

// A function that starts at a signal received step listens from the moment the entity starts.
// shortcut: it connects once and never again, so an emitter that appears later is not heard.
// Add a retry when the entity enters the stage again, if someone needs a late emitter.
void GraphScriptInstance::_connect_receiver(Entity *in_owner, const GraphCompiledFunction &in_function) {
	const GraphSignature &signature = in_function.signature;
	Object *emitter = in_owner;
	if (!signature.target.is_empty()) {
		emitter = in_owner->get_entity_or_null(EntityPath(signature.target));
	}
	if (!emitter || !emitter->has_signal(signature.signal)) {
		GraphScriptLanguage::get_singleton()->report_error(vformat("Function '%s' listens to the signal '%s', which its emitter does not have.", in_function.name, signature.signal));
		return;
	}
	const Callable receiver(in_owner, in_function.name);
	if (!emitter->is_connected(signature.signal, receiver)) {
		emitter->connect(signature.signal, receiver);
	}
}

void GraphScriptInstance::notification(int in_notification, bool in_reversed) {
	Entity *entity = Object::cast_to<Entity>(owner);
	if (in_notification != Entity::NOTIFICATION_START || !entity) {
		return;
	}
	for (const GraphCompiledFunction &function : script->get_compiled_functions()) {
		if (!function.signature.signal.is_empty()) {
			_connect_receiver(entity, function);
		}
	}
}

ScriptLanguage *GraphScriptInstance::get_language() {
	return GraphScriptLanguage::get_singleton();
}
