/**************************************************************************/
/*  collection_property_rules.cpp                                         */

#include "collection_property_rules.h"

#include "core/math/math_funcs.h"
#include "core/object/class_registry.h"

namespace collection_rules {

namespace {

// Drops everything up to the "](" that closes the type list of a typed construct string.
String after_type_list(const String &in_constructed) {
	const int end = in_constructed.find("](");
	return end > 0 ? in_constructed.substr(end + 2) : in_constructed;
}

} // namespace

ElementType parse_element_type(const String &in_text) {
	ElementType element;
	if (in_text.is_empty()) {
		return element;
	}
	const int colon = in_text.find_char(':');
	if (colon < 0) {
		element.type = Variant::get_type_by_name(in_text);
		// An unknown name is a class, so the element is an object restricted to it.
		if (element.type == Variant::VARIANT_MAX) {
			element.type = Variant::OBJECT;
			element.hint = PROPERTY_HINT_RESOURCE_TYPE;
			element.hint_string = in_text;
		}
		return element;
	}
	String head = in_text.substr(0, colon);
	const int slash = head.find_char('/');
	if (slash >= 0) {
		element.hint = PropertyHint(head.substr(slash + 1).to_int());
		head = head.substr(0, slash);
	}
	element.type = Variant::Type(head.to_int());
	element.hint_string = in_text.substr(colon + 1);
	return element;
}

String display_name(const ElementType &in_type) {
	const bool names_class = in_type.hint == PROPERTY_HINT_RESOURCE_TYPE || in_type.hint == PROPERTY_HINT_ENTITY_TYPE;
	if (in_type.type == Variant::OBJECT && names_class) {
		return in_type.hint_string;
	}
	return in_type.type == Variant::NIL ? String("Variant") : Variant::get_type_name(in_type.type);
}

StringName native_class(const ElementType &in_type) {
	if (in_type.type != Variant::OBJECT || in_type.hint_string.is_empty()) {
		return StringName();
	}
	return ClassRegistry::class_exists(in_type.hint_string) ? StringName(in_type.hint_string) : StringName();
}

Labels make_labels(const String &in_base_name, const String &in_element_names, bool in_preview) {
	if (in_element_names.is_empty()) {
		return { in_base_name, String() };
	}
	if (in_preview) {
		return { in_base_name, vformat("[%s] ", in_element_names) };
	}
	return { vformat("%s[%s]", in_base_name, in_element_names), String() };
}

String array_preview(const String &in_constructed, const String &in_type_name, bool in_typed) {
	const String contents = in_constructed.trim_prefix(in_type_name + "(").trim_suffix(")").remove_char('\n');
	return in_typed ? after_type_list(contents) : contents;
}

String dictionary_preview(const String &in_constructed, bool in_typed) {
	const String contents = in_constructed.remove_char('\n');
	// Only a typed dictionary is wrapped in a constructor call.
	if (!in_typed || contents.find("](") <= 0) {
		return contents;
	}
	return after_type_list(contents).trim_suffix(")");
}

int last_page(int in_size, int in_page_length) {
	return MAX(0, in_size - 1) / in_page_length;
}

DragStep drag_step(float in_travel, int in_target, int in_size, float in_row_height) {
	// At either end the extra travel is dropped, so that reversing reacts at once.
	if ((in_target == 0 && in_travel < 0.0f) || (in_target == in_size - 1 && in_travel > 0.0f)) {
		return DragStep();
	}
	if (Math::abs(in_travel) <= in_row_height) {
		return { 0, in_travel };
	}
	const int direction = in_travel > 0.0f ? 1 : -1;
	return { direction, in_travel - in_row_height * direction };
}

} // namespace collection_rules
