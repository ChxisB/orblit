/**************************************************************************/
/*  missing_resource.cpp                                                  */

#include "missing_resource.h"

#include "core/object/class_registry.h"

bool MissingResource::_set(const StringName &in_name_arg, const Variant &in_value) {
	if (is_recording_properties()) {
		properties.insert(in_name_arg, in_value);
		return true; //always valid to set (add)
	} else {
		if (!properties.has(in_name_arg)) {
			return false;
		}

		properties[in_name_arg] = in_value;
		return true;
	}
}

bool MissingResource::_get(const StringName &in_name_arg, Variant &out_ret) const {
	if (!properties.has(in_name_arg)) {
		return false;
	}
	out_ret = properties[in_name_arg];
	return true;
}

void MissingResource::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	for (const KeyValue<StringName, Variant> &E : properties) {
		in_list_arg->push_back(PropertyInfo(E.value.get_type(), E.key));
	}
}

void MissingResource::set_original_class(const String &in_class) {
	original_class = in_class;
}

String MissingResource::get_original_class() const {
	return original_class;
}

void MissingResource::set_recording_properties(bool in_enable) {
	recording_properties = in_enable;
}

bool MissingResource::is_recording_properties() const {
	return recording_properties;
}

String MissingResource::get_save_class() const {
	return original_class;
}

void MissingResource::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_original_class", "name"), &MissingResource::set_original_class);
	ClassRegistry::bind_method(D_METHOD("get_original_class"), &MissingResource::get_original_class);

	ClassRegistry::bind_method(D_METHOD("set_recording_properties", "enable"), &MissingResource::set_recording_properties);
	ClassRegistry::bind_method(D_METHOD("is_recording_properties"), &MissingResource::is_recording_properties);

	// Expose, but not save.
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "original_class", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_original_class", "get_original_class");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "recording_properties", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_recording_properties", "is_recording_properties");
}
