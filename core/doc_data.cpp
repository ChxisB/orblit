/**************************************************************************/
/*  doc_data.cpp                                                          */

#include "doc_data.h"

#include "core/object/method_info.h"
#include "core/object/property_info.h"

String DocData::get_default_value_string(const Variant &in_value) {
	const Variant::Type type = in_value.get_type();
	if (type == Variant::ARRAY) {
		return Variant(Array(in_value, 0, StringName(), Variant())).get_construct_string().replace_char('\n', ' ');
	} else if (type == Variant::DICTIONARY) {
		return Variant(Dictionary(in_value, 0, StringName(), Variant(), 0, StringName(), Variant())).get_construct_string().replace_char('\n', ' ');
	} else if (type == Variant::INT) {
		return itos(in_value);
	} else if (type == Variant::FLOAT) {
		// Since some values are 32-bit internally, use 32-bit for all
		// documentation values to avoid garbage digits at the end.
		const String s = String::num_scientific((float)in_value);
		// Use float literals for floats in the documentation for clarity.
		if (s != "inf" && s != "-inf" && s != "nan") {
			if (!s.contains_char('.') && !s.contains_char('e')) {
				return s + ".0";
			}
		}
		return s;
	} else {
		return in_value.get_construct_string().replace_char('\n', ' ');
	}
}

void DocData::return_doc_from_retinfo(DocData::MethodDoc &in_method, const PropertyInfo &in_retinfo) {
	if (in_retinfo.type == Variant::INT && in_retinfo.hint == PROPERTY_HINT_INT_IS_POINTER) {
		in_method.return_type = in_retinfo.hint_string;
		if (in_method.return_type.is_empty()) {
			in_method.return_type = "void*";
		} else {
			in_method.return_type += "*";
		}
	} else if (in_retinfo.type == Variant::INT && in_retinfo.usage & (PROPERTY_USAGE_CLASS_IS_ENUM | PROPERTY_USAGE_CLASS_IS_BITFIELD)) {
		in_method.return_enum = in_retinfo.class_name;
		if (in_method.return_enum.begins_with("_")) { //proxy class
			in_method.return_enum = in_method.return_enum.substr(1);
		}
		in_method.return_is_bitfield = in_retinfo.usage & PROPERTY_USAGE_CLASS_IS_BITFIELD;
		in_method.return_type = "int";
	} else if (in_retinfo.class_name != StringName()) {
		in_method.return_type = in_retinfo.class_name;
	} else if (in_retinfo.type == Variant::ARRAY && in_retinfo.hint == PROPERTY_HINT_ARRAY_TYPE) {
		in_method.return_type = in_retinfo.hint_string + "[]";
	} else if (in_retinfo.type == Variant::DICTIONARY && in_retinfo.hint == PROPERTY_HINT_DICTIONARY_TYPE) {
		in_method.return_type = "Dictionary[" + in_retinfo.hint_string.replace(";", ", ") + "]";
	} else if (in_retinfo.hint == PROPERTY_HINT_RESOURCE_TYPE) {
		in_method.return_type = in_retinfo.hint_string;
	} else if (in_retinfo.type == Variant::NIL && in_retinfo.usage & PROPERTY_USAGE_NIL_IS_VARIANT) {
		in_method.return_type = "Variant";
	} else if (in_retinfo.type == Variant::NIL) {
		in_method.return_type = "void";
	} else {
		in_method.return_type = Variant::get_type_name(in_retinfo.type);
	}
}

void DocData::argument_doc_from_arginfo(DocData::ArgumentDoc &in_argument, const PropertyInfo &in_arginfo) {
	in_argument.name = in_arginfo.name;

	if (in_arginfo.type == Variant::INT && in_arginfo.hint == PROPERTY_HINT_INT_IS_POINTER) {
		in_argument.type = in_arginfo.hint_string;
		if (in_argument.type.is_empty()) {
			in_argument.type = "void*";
		} else {
			in_argument.type += "*";
		}
	} else if (in_arginfo.type == Variant::INT && in_arginfo.usage & (PROPERTY_USAGE_CLASS_IS_ENUM | PROPERTY_USAGE_CLASS_IS_BITFIELD)) {
		in_argument.enumeration = in_arginfo.class_name;
		if (in_argument.enumeration.begins_with("_")) { //proxy class
			in_argument.enumeration = in_argument.enumeration.substr(1);
		}
		in_argument.is_bitfield = in_arginfo.usage & PROPERTY_USAGE_CLASS_IS_BITFIELD;
		in_argument.type = "int";
	} else if (in_arginfo.class_name != StringName()) {
		in_argument.type = in_arginfo.class_name;
	} else if (in_arginfo.type == Variant::ARRAY && in_arginfo.hint == PROPERTY_HINT_ARRAY_TYPE) {
		in_argument.type = in_arginfo.hint_string + "[]";
	} else if (in_arginfo.type == Variant::DICTIONARY && in_arginfo.hint == PROPERTY_HINT_DICTIONARY_TYPE) {
		in_argument.type = "Dictionary[" + in_arginfo.hint_string.replace(";", ", ") + "]";
	} else if (in_arginfo.hint == PROPERTY_HINT_RESOURCE_TYPE) {
		in_argument.type = in_arginfo.hint_string;
	} else if (in_arginfo.type == Variant::NIL) {
		// Parameters cannot be void, so PROPERTY_USAGE_NIL_IS_VARIANT is not necessary
		in_argument.type = "Variant";
	} else {
		in_argument.type = Variant::get_type_name(in_arginfo.type);
	}
}

void DocData::method_doc_from_methodinfo(DocData::MethodDoc &in_method, const MethodInfo &in_methodinfo, const String &in_desc_arg) {
	in_method.name = in_methodinfo.name;
	in_method.description = in_desc_arg;

	if (in_methodinfo.flags & METHOD_FLAG_VIRTUAL) {
		in_method.qualifiers = "virtual";
	}

	if (in_methodinfo.flags & METHOD_FLAG_VIRTUAL_REQUIRED) {
		if (!in_method.qualifiers.is_empty()) {
			in_method.qualifiers += " ";
		}
		in_method.qualifiers += "required";
	}

	if (in_methodinfo.flags & METHOD_FLAG_CONST) {
		if (!in_method.qualifiers.is_empty()) {
			in_method.qualifiers += " ";
		}
		in_method.qualifiers += "const";
	}

	if (in_methodinfo.flags & METHOD_FLAG_VARARG) {
		if (!in_method.qualifiers.is_empty()) {
			in_method.qualifiers += " ";
		}
		in_method.qualifiers += "vararg";
	}

	if (in_methodinfo.flags & METHOD_FLAG_STATIC) {
		if (!in_method.qualifiers.is_empty()) {
			in_method.qualifiers += " ";
		}
		in_method.qualifiers += "static";
	}

	return_doc_from_retinfo(in_method, in_methodinfo.return_val);

	for (int64_t i = 0; i < in_methodinfo.arguments.size(); ++i) {
		DocData::ArgumentDoc argument;
		argument_doc_from_arginfo(argument, in_methodinfo.arguments[i]);
		int64_t default_arg_index = i - (in_methodinfo.arguments.size() - in_methodinfo.default_arguments.size());
		if (default_arg_index >= 0) {
			Variant default_arg = in_methodinfo.default_arguments[default_arg_index];
			argument.default_value = get_default_value_string(default_arg);
		}
		in_method.arguments.push_back(argument);
	}
}
