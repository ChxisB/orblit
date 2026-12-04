/**************************************************************************/
/*  script_instance.cpp                                                   */

#include "script_instance.h"

#include "core/object/script_language.h"

int ScriptInstance::get_method_argument_count(const StringName &in_method, bool *out_is_valid) const {
	// Default implementation simply traverses hierarchy.
	Ref<Script> script = get_script();
	while (script.is_valid()) {
		bool valid = false;
		int ret = script->get_script_method_argument_count(in_method, &valid);
		if (valid) {
			if (out_is_valid) {
				*out_is_valid = true;
			}
			return ret;
		}

		script = script->get_base_script();
	}

	if (out_is_valid) {
		*out_is_valid = false;
	}
	return 0;
}

Variant ScriptInstance::call_const(const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) {
	return callp(in_method, in_args, in_argcount, out_error_arg);
}

void ScriptInstance::get_property_state(List<Pair<StringName, Variant>> &out_state_arg) {
	List<PropertyInfo> pinfo;
	get_property_list(&pinfo);
	for (const PropertyInfo &E : pinfo) {
		if (E.usage & PROPERTY_USAGE_STORAGE) {
			Pair<StringName, Variant> p;
			p.first = E.name;
			if (get(p.first, p.second)) {
				out_state_arg.push_back(p);
			}
		}
	}
}

void ScriptInstance::property_set_fallback(const StringName &, const Variant &, bool *out_valid) {
	if (out_valid) {
		*out_valid = false;
	}
}

Variant ScriptInstance::property_get_fallback(const StringName &, bool *out_valid) {
	if (out_valid) {
		*out_valid = false;
	}
	return Variant();
}

const Variant ScriptInstance::get_rpc_config() const {
	return get_script()->get_rpc_config();
}
