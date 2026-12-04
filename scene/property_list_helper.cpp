/**************************************************************************/
/*  property_list_helper.cpp                                              */

#include "property_list_helper.h"

HashMap<StringName, Vector<PropertyListHelper *>> PropertyListHelper::base_helpers; // static

void PropertyListHelper::clear_base_helpers() { // static
	for (KeyValue<StringName, Vector<PropertyListHelper *>> &E : base_helpers) {
		for (PropertyListHelper *helper : E.value) {
			helper->clear();
		}
	}
	base_helpers.clear();
}

void PropertyListHelper::register_base_helper(const StringName &in_class_name, PropertyListHelper *in_helper) { // static
	base_helpers[in_class_name].push_back(in_helper);
}

Vector<PropertyListHelper *> PropertyListHelper::get_helpers_for_class(const StringName &in_class_name) {
	if (base_helpers.has(in_class_name)) {
		return base_helpers[in_class_name];
	} else {
		return Vector<PropertyListHelper *>();
	}
}

const PropertyListHelper::Property *PropertyListHelper::_get_property(const String &in_property, int *out_index_arg, bool in_allow_oob) const {
	const Vector<String> components = in_property.rsplit("/", true, 1);
	if (components.size() < 2 || !components[0].begins_with(prefix)) {
		return nullptr;
	}

	const String index_string = components[0].trim_prefix(prefix);
	if (!index_string.is_valid_int()) {
		return nullptr;
	}

	int index = index_string.to_int();
	if (index < 0 || (!in_allow_oob && index >= _call_array_length_getter())) {
		return nullptr;
	}

	*out_index_arg = index;
	return property_list.getptr(components[1]);
}

void PropertyListHelper::_call_setter(const MethodBind *in_setter, int in_index, const Variant &in_value) const {
	ASSERT_IN_DEV_BUILD(in_setter);
	Variant args[] = { in_index, in_value };
	const Variant *argptrs[] = { &args[0], &args[1] };
	Callable::CallError ce;
	in_setter->call(object, argptrs, 2, ce);
}

Variant PropertyListHelper::_call_getter(const Property *in_property, int in_index) const {
	if (!in_property->getter) {
		return object->get(prefix + itos(in_index) + "/" + in_property->info.name);
	}

	Callable::CallError ce;
	Variant args[] = { in_index };
	const Variant *argptrs[] = { &args[0] };
	return in_property->getter->call(object, argptrs, 1, ce);
}

int PropertyListHelper::_call_array_length_getter() const {
	Callable::CallError ce;
	return array_length_getter->call(object, nullptr, 0, ce);
}

void PropertyListHelper::set_prefix(const String &in_prefix) {
	prefix = in_prefix;
}

void PropertyListHelper::register_property(const PropertyInfo &in_info, const Variant &in_default) {
	Property property;
	property.info = in_info;
	property.default_value = in_default;

	property_list[in_info.name] = property;
}

bool PropertyListHelper::is_initialized() const {
	return !property_list.is_empty();
}

void PropertyListHelper::setup_for_instance(const PropertyListHelper &in_base, Object *in_object) {
	ASSERT_IN_DEV_BUILD(!in_base.prefix.is_empty());
	ASSERT_IN_DEV_BUILD(in_base.array_length_getter != nullptr);
	ASSERT_IN_DEV_BUILD(!in_base.property_list.is_empty());
	ASSERT_IN_DEV_BUILD(in_object != nullptr);

	prefix = in_base.prefix;
	array_length_getter = in_base.array_length_getter;
	property_filter = in_base.property_filter;
	property_list = in_base.property_list;
	object = in_object;
}

bool PropertyListHelper::is_property_valid(const String &in_property, int *out_index_arg) const {
	const Vector<String> components = in_property.rsplit("/", true, 1);
	if (components.size() < 2 || !components[0].begins_with(prefix)) {
		return false;
	}

	{
		const String index_string = components[0].trim_prefix(prefix);
		if (!index_string.is_valid_int()) {
			return false;
		}

		if (out_index_arg) {
			*out_index_arg = index_string.to_int();
		}
	}

	return property_list.has(components[1]);
}

void PropertyListHelper::add_properties_for_index(int in_index, List<PropertyInfo> *in_list_arg) const {
	for (const KeyValue<String, Property> &E : property_list) {
		const Property &property = E.value;
		if (property_filter) {
			Callable::CallError ce;
			Variant args[] = { property.info.name, in_index };
			const Variant *argptrs[] = { &args[0], &args[1] };

			bool property_valid = property_filter->call(object, argptrs, 2, ce);
			if (!property_valid) {
				continue;
			}
		}

		PropertyInfo info = property.info;
		if (!(info.usage & PROPERTY_USAGE_STORE_IF_NULL) && _call_getter(&property, in_index) == property.default_value) {
			info.usage &= (~PROPERTY_USAGE_STORAGE);
		}

		info.name = vformat("%s%d/%s", prefix, in_index, info.name);
		in_list_arg->push_back(info);
	}
}

void PropertyListHelper::get_property_list(List<PropertyInfo> *in_list_arg) const {
	ASSERT_IN_DEV_BUILD(array_length_getter);
	const int property_count = _call_array_length_getter();
	for (int i = 0; i < property_count; i++) {
		add_properties_for_index(i, in_list_arg);
	}
}

#ifdef TOOLS_ENABLED

void PropertyListHelper::documentation_get_property_list(List<PropertyInfo> *out_list) const {
	for (const KeyValue<String, Property> &E : property_list) {
		const Property &property = E.value;

		PropertyInfo info = property.info;
		info.name = vformat("%s{index}/%s", prefix, info.name);
		out_list->push_back(info);
	}
}
bool PropertyListHelper::documentation_has_property(const String &in_property) const {
	String name = in_property.trim_prefix(vformat("%s{index}/", prefix));
	return property_list.has(name);
}

Variant PropertyListHelper::documentation_get_default_value(const String &in_property) const {
	String name = in_property.trim_prefix(vformat("%s{index}/", prefix));
	if (property_list.has(name)) {
		return property_list[name].default_value;
	} else {
		return Variant();
	}
}

#endif

bool PropertyListHelper::property_get_value(const String &in_property, Variant &out_ret) const {
	int index;
	const Property *property = _get_property(in_property, &index, allow_oob_assign);

	if (property) {
		out_ret = _call_getter(property, index);
		return true;
	}
	return false;
}

bool PropertyListHelper::property_set_value(const String &in_property, const Variant &in_value) const {
	int index;
	const Property *property = _get_property(in_property, &index, allow_oob_assign);

	if (property) {
		_call_setter(property->setter, index, in_value);
		return true;
	}
	return false;
}

bool PropertyListHelper::property_can_revert(const String &in_property) const {
	return is_property_valid(in_property);
}

bool PropertyListHelper::property_get_revert(const String &in_property, Variant &out_value_arg) const {
	int index;
	const Property *property = _get_property(in_property, &index);

	if (property) {
		out_value_arg = property->default_value;
		return true;
	}
	return false;
}

void PropertyListHelper::clear() {
	if (is_initialized()) {
		heap_delete(array_length_getter);
		heap_delete(property_filter);

		for (const KeyValue<String, Property> &E : property_list) {
			if (E.value.setter) {
				heap_delete(E.value.setter);
				heap_delete(E.value.getter);
			}
		}
		property_list.clear();
	}
}
