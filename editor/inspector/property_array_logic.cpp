/**************************************************************************/
/*  property_array_logic.cpp                                              */

#include "property_array_logic.h"

#include "core/variant/dictionary.h"
#include "core/variant/variant.h"

namespace property_array {

Vector<Vector2i> swap_path(int in_from, int in_to) {
	Vector<Vector2i> path;
	const int step = in_from > in_to ? -1 : 1;
	for (int at = in_from; at != in_to; at += step) {
		path.push_back(Vector2i(at, at + step));
	}
	return path;
}

int leading_digit_count(const String &in_text) {
	int digits = 0;
	while (digits < in_text.length() && is_digit(in_text[digits])) {
		digits++;
	}
	return digits;
}

Options parse_options(const Vector<String> &in_parts, int in_first, bool in_foldable) {
	Options options;
	options.foldable = in_foldable;
	for (int i = in_first; i < in_parts.size(); i++) {
		const String &part = in_parts[i];
		const bool has_value = part.get_slice_count("=") == 2;
		const String value = has_value ? part.get_slicec('=', 1) : String();
		if (has_value && part.begins_with("page_size")) {
			options.page_size = value.to_int();
		} else if (has_value && part.begins_with("add_button_text")) {
			options.add_button_text = value.strip_edges();
		} else if (has_value && part.begins_with("swap_method")) {
			options.swap_method = value.strip_edges();
		} else if (part == "static") {
			options.movable = false;
		} else if (part == "const") {
			options.is_const = true;
		} else if (part == "numbered") {
			options.numbered = true;
		} else if (part == "unfoldable") {
			options.foldable = false;
		}
	}
	return options;
}

namespace {

// A new element copies the layout of the first one, with every value reset. Otherwise an element
// inserted in the middle would keep the values of the one that sat at that position.
Dictionary blank_element(const Array &in_elements) {
	Dictionary blank;
	if (in_elements.is_empty()) {
		return blank;
	}
	blank = Dictionary(in_elements[0]).duplicate();
	for (const Variant &key : blank.keys()) {
		blank[key].zero();
	}
	return blank;
}

} // namespace

void apply_move(Array &io_elements, int in_element, int in_to) {
	if (in_element < 0) {
		const int slot = in_to < 0 ? int(io_elements.size()) : in_to;
		io_elements.insert(slot, blank_element(io_elements));
		return;
	}
	if (in_to < 0) {
		io_elements.remove_at(in_element);
		return;
	}
	io_elements.insert(in_to, io_elements[in_element].duplicate());
	io_elements.remove_at(in_to < in_element ? in_element + 1 : in_element);
}

} // namespace property_array
