/**************************************************************************/
/*  property_list_helper.h                                                */

#pragma once

#include "core/object/method_bind.h"
#include "core/object/object.h"

class PropertyListHelper {
	struct Property {
		PropertyInfo info;
		Variant default_value;
		MethodBind *setter = nullptr;
		MethodBind *getter = nullptr;
	};

	static HashMap<StringName, Vector<PropertyListHelper *>> base_helpers;

	String prefix;
	MethodBind *array_length_getter = nullptr;
	MethodBind *property_filter = nullptr;
	HashMap<String, Property> property_list;
	Object *object = nullptr;

	bool allow_oob_assign = false;

	const Property *_get_property(const String &in_property, int *out_index_arg, bool in_allow_oob = false) const;
	void _call_setter(const MethodBind *in_setter, int in_index, const Variant &in_value) const;
	Variant _call_getter(const Property *in_property, int in_index) const;
	int _call_array_length_getter() const;

public:
	static void clear_base_helpers();
	static void register_base_helper(const StringName &in_class_name, PropertyListHelper *in_helper);

	static Vector<PropertyListHelper *> get_helpers_for_class(const StringName &in_class_name);

	void set_prefix(const String &in_prefix);
	template <typename G>
	void set_array_length_getter(G in_array_length_getter) {
		array_length_getter = create_method_bind(in_array_length_getter);
	}
	template <typename F>
	void set_property_filter(F in_property_filter) {
		property_filter = create_method_bind(in_property_filter);
	}

	// Register property without setter/getter. Only use when you don't need PropertyListHelper for _set/_get logic.
	void register_property(const PropertyInfo &in_info, const Variant &in_default);

	template <typename S, typename G>
	void register_property(const PropertyInfo &in_info, const Variant &in_default, S in_setter, G in_getter) {
		Property property;
		property.info = in_info;
		property.default_value = in_default;
		property.setter = create_method_bind(in_setter);
		property.getter = create_method_bind(in_getter);

		property_list[in_info.name] = property;
	}

	bool is_initialized() const;
	void setup_for_instance(const PropertyListHelper &in_base, Object *in_object);
	bool is_property_valid(const String &in_property, int *out_index_arg = nullptr) const;
	void add_properties_for_index(int in_index, List<PropertyInfo> *in_list_arg) const;

	void get_property_list(List<PropertyInfo> *in_list_arg) const;
	bool property_get_value(const String &in_property, Variant &out_ret) const;
	bool property_set_value(const String &in_property, const Variant &in_value) const;
	bool property_can_revert(const String &in_property) const;
	bool property_get_revert(const String &in_property, Variant &out_value_arg) const;

#ifdef TOOLS_ENABLED
	void documentation_get_property_list(List<PropertyInfo> *out_list) const;
	bool documentation_has_property(const String &in_property) const;
	Variant documentation_get_default_value(const String &in_property) const;
#endif

	void enable_out_of_bounds_assign() { allow_oob_assign = true; }

	void clear();
};
