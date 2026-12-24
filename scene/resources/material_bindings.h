/**************************************************************************/
/*  material_bindings.h                                                   */

#pragma once

// Helpers the material classes use to bind their members and to hide the ones
// that do not apply.

#include "core/object/class_registry.h"

// Binds the set_ and get_ pair of one value of the class being registered.
#define BIND_MATERIAL_VALUE(m_name, m_argument) \
	ClassRegistry::bind_method(D_METHOD("set_" #m_name, m_argument), &self_type::set_##m_name); \
	ClassRegistry::bind_method(D_METHOD("get_" #m_name), &self_type::get_##m_name)

// One list gives both the bound name and the value, so the two cannot drift apart.
#define BIND_MATERIAL_ENUM(m_enum, ...) \
	material_bind_constants<m_enum>(get_class_descriptor_static_mutable(), #__VA_ARGS__, __VA_ARGS__)

template <typename Enum, typename... Values>
inline void material_bind_constants(ClassDescriptor &in_descriptor, const char *in_names, Values... in_values) {
	const Vector<String> names = String(in_names).split(",");
	const Enum values[] = { in_values... };
	for (int i = 0; i < names.size(); i++) {
		const CharString name = names[i].strip_edges().utf8();
		in_descriptor.bind_integer_constant_raw(GetTypeInfo<Enum>::enum_qualified_name, name.get_data(), static_cast<int64_t>(values[i]), false);
	}
}

template <size_t COUNT>
inline bool material_name_starts_with(const String &in_name, const char *const (&in_prefixes)[COUNT]) {
	for (const char *prefix : in_prefixes) {
		if (in_name.begins_with(prefix)) {
			return true;
		}
	}
	return false;
}

struct MaterialPropertyRule {
	const char *name;
	bool applies;
};

template <size_t COUNT>
inline bool material_rule_applies(const String &in_name, const MaterialPropertyRule (&in_rules)[COUNT]) {
	for (const MaterialPropertyRule &rule : in_rules) {
		if (in_name == rule.name) {
			return rule.applies;
		}
	}
	return false;
}
