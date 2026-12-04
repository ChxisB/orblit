/**************************************************************************/
/*  property_array_logic.h                                                */

#pragma once

#include "core/containers/vector.h"
#include "core/math/vector2i.h"
#include "core/string/ustring.h"
#include "core/variant/array.h"

namespace property_array {

// Neighbor swaps that carry the element at in_from to in_to. Each entry is one swap, in call order.
[[nodiscard]] Vector<Vector2i> swap_path(int in_from, int in_to);

// Edits a list of element dictionaries. A negative in_element adds an element at in_to, and a negative
// in_to removes the element at in_element. Anything else moves the element in front of in_to.
void apply_move(Array &io_elements, int in_element, int in_to);

// Number of ASCII digits at the start of in_text. An element key such as "0/name" has one.
[[nodiscard]] int leading_digit_count(const String &in_text);

// Settings an array property carries in the comma separated class name of its property info.
struct Options {
	int page_size = 5;
	bool movable = true;
	bool is_const = false;
	bool numbered = false;
	bool foldable = true;
	String add_button_text = "Add Element";
	String swap_method;
};

// Reads the settings from in_parts, starting at in_first. Unknown parts are ignored.
[[nodiscard]] Options parse_options(const Vector<String> &in_parts, int in_first, bool in_foldable);

} // namespace property_array
