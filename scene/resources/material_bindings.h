/**************************************************************************/
/*  material_bindings.h                                                   */

#pragma once

// Helpers the material classes use to bind their members and to hide the ones
// that do not apply.

#include "core/object/bind_lists.h"
#include "core/object/class_registry.h"

// Binds the set_ and get_ pair of one value of the class being registered.
#define BIND_MATERIAL_VALUE(m_name, m_argument) \
	ClassRegistry::bind_method(D_METHOD("set_" #m_name, m_argument), &self_type::set_##m_name); \
	ClassRegistry::bind_method(D_METHOD("get_" #m_name), &self_type::get_##m_name)

#define BIND_MATERIAL_ENUM(m_enum, ...) BIND_ENUM_LIST(m_enum, __VA_ARGS__)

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
