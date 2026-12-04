/**************************************************************************/
/*  script_instance.h                                                     */

#pragma once

#include "core/variant/variant.h"

class Script;
class ScriptLanguage;

class ScriptInstance {
public:
	virtual bool set(const StringName &in_name_arg, const Variant &in_value) = 0;
	virtual bool get(const StringName &in_name_arg, Variant &out_ret) const = 0;
	virtual void get_property_list(List<PropertyInfo> *out_properties) const = 0;
	virtual Variant::Type get_property_type(const StringName &in_name_arg, bool *out_is_valid = nullptr) const = 0;
	virtual void validate_property(PropertyInfo &in_property) const = 0;

	virtual bool property_can_revert(const StringName &in_name_arg) const = 0;
	virtual bool property_get_revert(const StringName &in_name_arg, Variant &out_ret) const = 0;

	virtual Object *get_owner() { return nullptr; }
	virtual void get_property_state(List<Pair<StringName, Variant>> &out_state_arg);

	virtual void get_method_list(List<MethodInfo> *out_list) const = 0;
	virtual bool has_method(const StringName &in_method) const = 0;

	virtual int get_method_argument_count(const StringName &in_method, bool *out_is_valid = nullptr) const;

	virtual Variant callp(const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg) = 0;

	template <typename... VarArgs>
	Variant call(const StringName &in_method, VarArgs... in_args) {
		Variant args[sizeof...(in_args) + 1] = { in_args..., Variant() }; // +1 makes sure zero sized arrays are also supported.
		const Variant *argptrs[sizeof...(in_args) + 1];
		for (uint32_t i = 0; i < sizeof...(in_args); i++) {
			argptrs[i] = &args[i];
		}
		Callable::CallError cerr;
		return callp(in_method, sizeof...(in_args) == 0 ? nullptr : (const Variant **)argptrs, sizeof...(in_args), cerr);
	}

	virtual Variant call_const(const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg); // implement if language supports const functions
	virtual void notification(int in_notification, bool in_reversed = false) = 0;
	virtual String to_string(bool *out_valid) {
		if (out_valid) {
			*out_valid = false;
		}
		return String();
	}

	//this is used by script languages that keep a reference counter of their own
	//you can make Ref<> not die when it reaches zero, so deleting the reference
	//depends entirely from the script

	virtual void refcount_incremented() {}
	virtual bool refcount_decremented() { return true; } //return true if it can die

	virtual Script *get_script() const = 0;

	virtual bool is_placeholder() const { return false; }

	virtual void property_set_fallback(const StringName &in_name_arg, const Variant &in_value, bool *out_valid);
	virtual Variant property_get_fallback(const StringName &in_name_arg, bool *out_valid);

	virtual const Variant get_rpc_config() const;

	virtual ScriptLanguage *get_language() = 0;
	virtual ~ScriptInstance() {}
};
