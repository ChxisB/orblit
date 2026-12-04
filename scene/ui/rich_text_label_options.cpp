/**************************************************************************/
/*  rich_text_label_options.cpp                                           */

#include "core/string/regex.h"
#include "scene/ui/rich_text_label.h"

namespace rich_text_options {

/* The shapes that a value of a tag option can take, tried in this order. */
struct ValuePatterns {
	RegEx color{ "^#([A-Fa-f0-9]{6}|[A-Fa-f0-9]{3})$" };
	RegEx entity_path{ "^\\$" };
	RegEx boolean{ "^(true|false)$" };
	RegEx integer{ "^[-+]?\\d+$" };
	RegEx decimal{ "^[+-]?\\d*(\\.\\d*)?([eE][+-]?\\d+)?$" };
};

/* Appends a value as the type it looks like. Text that fits none of the
 * shapes is kept as text. */
static void append_value(Array &io_values, const String &in_value, const ValuePatterns &in_patterns) {
	if (in_patterns.color.search(in_value).is_valid()) {
		io_values.append(Color::html(in_value));
	} else if (in_patterns.entity_path.search(in_value).is_valid()) {
		io_values.append(EntityPath(in_value.substr(1)));
	} else if (in_patterns.boolean.search(in_value).is_valid()) {
		if (in_value == "true") {
			io_values.append(true);
		} else if (in_value == "false") {
			io_values.append(false);
		}
	} else if (in_patterns.integer.search(in_value).is_valid()) {
		io_values.append(in_value.to_int());
	} else if (in_patterns.decimal.search(in_value).is_valid()) {
		io_values.append(in_value.to_float());
	} else {
		io_values.append(in_value);
	}
}

} // namespace rich_text_options

/* Reads options of the form `name=value` or `name=a,b,c`. A name with one
 * value maps to that value, a name with several maps to an array. The first
 * option that is not of this form ends the list. */
Dictionary RichTextLabel::parse_expressions_for_values(Vector<String> in_expressions) {
	Dictionary options;
	if (in_expressions.is_empty()) {
		return options;
	}

	const rich_text_options::ValuePatterns patterns;
	for (const String &expression : in_expressions) {
		const Vector<String> parts = expression.split("=", true);
		if (parts.size() != 2) {
			return options;
		}

		const Vector<String> item_owner = parts[1].split(",", false);
		Array values;
		for (const String &item : item_owner) {
			rich_text_options::append_value(values, item, patterns);
		}

		if (item_owner.size() > 1) {
			options[parts[0]] = values;
		} else if (item_owner.size() == 1) {
			options[parts[0]] = values[0];
		}
	}
	return options;
}
