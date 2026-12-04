/**************************************************************************/
/*  collection_property_rules.h                                           */

#pragma once

#include "core/object/object.h"
#include "core/string/ustring.h"
#include "core/variant/variant.h"

// The rules of the array, dictionary and translation properties that need no widgets.
namespace collection_rules {

// What the hint of a collection says about one side of it: its elements, keys or values.
struct ElementType {
	Variant::Type type = Variant::NIL;
	PropertyHint hint = PROPERTY_HINT_NONE;
	String hint_string;
};

// Reads "type/hint:hint_string", where the hint string of a nested collection has the same form.
// A bare type or class name is also accepted. Empty text means any type.
[[nodiscard]] ElementType parse_element_type(const String &in_text);

// The name shown inside the brackets of "Array[...]".
[[nodiscard]] String display_name(const ElementType &in_type);

// The engine class a typed collection is created with. Script classes have none.
[[nodiscard]] StringName native_class(const ElementType &in_type);

// The text of a header button: the collection type, then what precedes a one line preview.
struct Labels {
	String name;
	String suffix;
};

// A preview keeps the type name short and moves the element types in front of the contents.
[[nodiscard]] Labels make_labels(const String &in_base_name, const String &in_element_names, bool in_preview);

// Cuts the type from a construct string so that only the contents are left.
[[nodiscard]] String array_preview(const String &in_constructed, const String &in_type_name, bool in_typed);
[[nodiscard]] String dictionary_preview(const String &in_constructed, bool in_typed);

[[nodiscard]] int last_page(int in_size, int in_page_length);

// How far a dragged row moves for the mouse travel so far, and the travel left over.
struct DragStep {
	int direction = 0;
	float travel_left = 0.0f;
};

[[nodiscard]] DragStep drag_step(float in_travel, int in_target, int in_size, float in_row_height);

} // namespace collection_rules
