/**************************************************************************/
/*  method_info.h                                                         */

#pragma once

#include "core/object/property_info.h"
#include "core/variant/variant.h"

enum MethodFlags {
	METHOD_FLAG_NORMAL = 1,
	METHOD_FLAG_EDITOR = 2,
	METHOD_FLAG_CONST = 4,
	METHOD_FLAG_VIRTUAL = 8,
	METHOD_FLAG_VARARG = 16,
	METHOD_FLAG_STATIC = 32,
	METHOD_FLAG_OBJECT_CORE = 64,
	METHOD_FLAG_VIRTUAL_REQUIRED = 128,
	METHOD_FLAGS_DEFAULT = METHOD_FLAG_NORMAL,
};

struct MethodInfo {
	String name;
	PropertyInfo return_val;
	uint32_t flags = METHOD_FLAGS_DEFAULT;
	int id = 0;
	Vector<PropertyInfo> arguments;
	Vector<Variant> default_arguments;
	int return_val_metadata = 0;
	Vector<int> arguments_metadata;

	int get_argument_meta(int in_arg) const {
		RETURN_VALUE_IF(in_arg < -1 || in_arg > arguments.size(), 0);
		if (in_arg == -1) {
			return return_val_metadata;
		}
		return arguments_metadata.size() > in_arg ? arguments_metadata[in_arg] : 0;
	}

	inline bool operator==(const MethodInfo &in_method) const { return id == in_method.id && name == in_method.name; }
	inline bool operator<(const MethodInfo &in_method) const { return id == in_method.id ? (name < in_method.name) : (id < in_method.id); }

	operator Dictionary() const;

	static MethodInfo from_dict(const Dictionary &in_dict_arg);

	uint32_t get_method_hash() const;

	MethodInfo() {}

	explicit MethodInfo(const NativeExtensionMethodInfo &in_info) :
			name(*reinterpret_cast<StringName *>(in_info.name)),
			return_val(PropertyInfo(in_info.return_value)),
			flags(in_info.flags),
			id(in_info.id) {
		for (uint32_t i = 0; i < in_info.argument_count; i++) {
			arguments.push_back(PropertyInfo(in_info.arguments[i]));
		}
		const Variant *def_values = (const Variant *)in_info.default_arguments;
		for (uint32_t j = 0; j < in_info.default_argument_count; j++) {
			default_arguments.push_back(def_values[j]);
		}
	}

	MethodInfo(const String &in_name_arg) { name = in_name_arg; }

	template <typename... VarArgs>
	MethodInfo(const String &in_name_arg, VarArgs... in_params) {
		name = in_name_arg;
		arguments = Vector<PropertyInfo>{ in_params... };
	}

	MethodInfo(Variant::Type in_ret) { return_val.type = in_ret; }
	MethodInfo(Variant::Type in_ret, const String &in_name_arg) {
		return_val.type = in_ret;
		name = in_name_arg;
	}

	template <typename... VarArgs>
	MethodInfo(Variant::Type in_ret, const String &in_name_arg, VarArgs... in_params) {
		name = in_name_arg;
		return_val.type = in_ret;
		arguments = Vector<PropertyInfo>{ in_params... };
	}

	MethodInfo(const PropertyInfo &in_ret, const String &in_name_arg) {
		return_val = in_ret;
		name = in_name_arg;
	}

	template <typename... VarArgs>
	MethodInfo(const PropertyInfo &in_ret, const String &in_name_arg, VarArgs... in_params) {
		return_val = in_ret;
		name = in_name_arg;
		arguments = Vector<PropertyInfo>{ in_params... };
	}

	// Need to be declared because ~MethodInfo is specified.
	MethodInfo(const MethodInfo &) = default;
	MethodInfo(MethodInfo &&) = default;
	MethodInfo &operator=(const MethodInfo &) = default;
	MethodInfo &operator=(MethodInfo &&) = default;

	// This is _NO_INLINE_ to save on binary size.
	_NO_INLINE_ ~MethodInfo() = default;
};
