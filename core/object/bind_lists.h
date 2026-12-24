/**************************************************************************/
/*  bind_lists.h                                                          */

#pragma once

#include "core/object/class_registry.h"

#include <initializer_list>

// Helpers for register_members() that binds many constants or properties at once.

// One list gives both the bound name and the value, so the two cannot drift apart.
#define BIND_ENUM_LIST(m_enum, ...) \
	bind_constant_list(get_class_descriptor_static_mutable(), GetTypeInfo<m_enum>::enum_qualified_name, #__VA_ARGS__, { __VA_ARGS__ })

// For the constants of an unnamed enum, such as notifications.
#define BIND_CONSTANT_LIST(...) \
	bind_constant_list(get_class_descriptor_static_mutable(), "", #__VA_ARGS__, { __VA_ARGS__ })

inline void bind_constant_list(ClassDescriptor &in_descriptor, const char *in_enum_name, const char *in_names, std::initializer_list<int64_t> in_values) {
	const Vector<String> names = String(in_names).split(",");
	int index = 0;
	for (const int64_t value : in_values) {
		const CharString name = names[index++].strip_edges().utf8();
		in_descriptor.bind_integer_constant_raw(in_enum_name, name.get_data(), value, false);
	}
}

struct BoundProperty {
	PropertyInfo info;
	const char *setter;
	const char *getter;
};

// Adds a property group and its properties, in the order the inspector lists them.
inline void add_bound_group(const StringName &in_class, const char *in_group, const char *in_prefix, std::initializer_list<BoundProperty> in_properties) {
	ClassRegistry::add_property_group(in_class, in_group, in_prefix);
	for (const BoundProperty &property : in_properties) {
		ClassRegistry::add_property(in_class, property.info, StringName(property.setter), StringName(property.getter));
	}
}
