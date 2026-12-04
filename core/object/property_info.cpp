/**************************************************************************/
/*  property_info.cpp                                                     */

#include "property_info.h"

#include "core/variant/dictionary.h"
#include "core/variant/typed_array.h"

PropertyInfo::operator Dictionary() const {
	Dictionary d;
	d["name"] = name;
	d["class_name"] = class_name;
	d["type"] = type;
	d["hint"] = hint;
	d["hint_string"] = hint_string;
	d["usage"] = usage;
	return d;
}

PropertyInfo PropertyInfo::from_dict(const Dictionary &in_dict_arg) {
	PropertyInfo pi;

	if (in_dict_arg.has("type")) {
		pi.type = Variant::Type(int(in_dict_arg["type"]));
	}

	if (in_dict_arg.has("name")) {
		pi.name = in_dict_arg["name"];
	}

	if (in_dict_arg.has("class_name")) {
		pi.class_name = in_dict_arg["class_name"];
	}

	if (in_dict_arg.has("hint")) {
		pi.hint = PropertyHint(int(in_dict_arg["hint"]));
	}

	if (in_dict_arg.has("hint_string")) {
		pi.hint_string = in_dict_arg["hint_string"];
	}

	if (in_dict_arg.has("usage")) {
		pi.usage = in_dict_arg["usage"];
	}

	return pi;
}

TypedArray<Dictionary> convert_property_list(const List<PropertyInfo> *in_list_arg) {
	TypedArray<Dictionary> va;
	for (const List<PropertyInfo>::Element *E = in_list_arg->front(); E; E = E->next()) {
		va.push_back(Dictionary(E->get()));
	}

	return va;
}

TypedArray<Dictionary> convert_property_list(const Vector<PropertyInfo> &in_vector) {
	TypedArray<Dictionary> va;
	for (const PropertyInfo &E : in_vector) {
		va.push_back(Dictionary(E));
	}

	return va;
}
