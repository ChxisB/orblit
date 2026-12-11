/**************************************************************************/
/*  font_dictionary_objects.cpp                                           */

#include "editor/scene/ui/font_dictionary_objects.h"

#include "editor/scene/ui/font_config_rules.h"

bool EditorPropertyFontMetaObject::_set(const StringName &in_name_arg, const Variant &in_value) {
	const String property = in_name_arg;
	if (!FontConfigRules::is_row_property(property)) {
		return false;
	}
	overrides[FontConfigRules::row_key(property)] = in_value;
	return true;
}

bool EditorPropertyFontMetaObject::_get(const StringName &in_name_arg, Variant &out_ret) const {
	const String property = in_name_arg;
	if (!FontConfigRules::is_row_property(property)) {
		return false;
	}
	out_ret = overrides[FontConfigRules::row_key(property)];
	return true;
}

int EditorPropertyFontOTObject::_tag_of(const String &in_property) {
	return FontConfigRules::row_key(in_property).to_int();
}

bool EditorPropertyFontOTObject::_set(const StringName &in_name_arg, const Variant &in_value) {
	const String property = in_name_arg;
	if (!FontConfigRules::is_row_property(property)) {
		return false;
	}
	values[_tag_of(property)] = in_value;
	return true;
}

bool EditorPropertyFontOTObject::_get(const StringName &in_name_arg, Variant &out_ret) const {
	const String property = in_name_arg;
	if (!FontConfigRules::is_row_property(property)) {
		return false;
	}
	out_ret = values[_tag_of(property)];
	return true;
}

bool EditorPropertyFontOTObject::_property_can_revert(const StringName &in_name_arg) const {
	const String property = in_name_arg;
	if (!FontConfigRules::is_row_property(property)) {
		return false;
	}
	const int tag = _tag_of(property);
	return axes.has(tag) && values.has(tag);
}

bool EditorPropertyFontOTObject::_property_get_revert(const StringName &in_name_arg, Variant &out_property) const {
	const String property = in_name_arg;
	if (!FontConfigRules::is_row_property(property) || !axes.has(_tag_of(property))) {
		return false;
	}
	const Vector3i axis = axes[_tag_of(property)];
	out_property = axis.z;
	return true;
}
