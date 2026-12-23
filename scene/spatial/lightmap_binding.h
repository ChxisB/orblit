/**************************************************************************/
/*  lightmap_binding.h                                                    */

#pragma once

#include "core/object/class_registry.h"

// Binding helpers shared by the lightmap classes.
namespace LightmapBinding {

// Binds a property's setter, then its getter. D_METHOD yields a plain literal
// in release builds, so the two name types differ.
template <typename SetterName, typename Setter, typename GetterName, typename Getter>
void bind_accessors(const SetterName &in_setter_name, Setter in_setter, const GetterName &in_getter_name, Getter in_getter) {
	ClassRegistry::bind_method(in_setter_name, in_setter);
	ClassRegistry::bind_method(in_getter_name, in_getter);
}

struct PropertyRow {
	PropertyInfo info;
	const char *setter = nullptr;
	const char *getter = nullptr;
};

template <int N>
void add_properties(const StringName &in_class, const PropertyRow (&in_rows)[N]) {
	for (const PropertyRow &row : in_rows) {
		ClassRegistry::add_property(in_class, row.info, StringName(row.setter), StringName(row.getter));
	}
}

} // namespace LightmapBinding
