/**************************************************************************/
/*  script_text_editor_color_rules.cpp                                    */

#include "script_text_editor_color_rules.h"

#include "core/string/char_utils.h"

namespace ScriptColorRules {

static constexpr int COLOR_WORD_LENGTH = 5;

static bool color_is_inside_longer_word(const String &in_line, int in_at) {
	if (in_at == 0) {
		return false;
	}
	return ('_' + in_line.substr(in_at - 1, 1)).is_valid_ascii_identifier();
}

// A named constant such as Color.RED has no brackets. It runs to the next symbol, or to the end of the
// line when no symbol follows.
static bool read_named_constant(const String &in_line, int in_word_end, Literal &out_literal) {
	if (in_word_end + 1 >= in_line.size() || in_line[in_word_end] != '.') {
		return false;
	}
	int name_end = in_line.size() - 1;
	for (int i = in_word_end + 1; i < in_line.size(); i++) {
		if (is_symbol(in_line[i])) {
			name_end = i;
			break;
		}
	}
	const int index = Color::find_named_color(in_line.substr(in_word_end, name_end - in_word_end));
	if (index < 0) {
		return false;
	}
	out_literal.color = Color::get_named_color(index);
	out_literal.form = Form::COMPONENTS;
	out_literal.last_column = name_end - 1;
	return true;
}

static bool read_quoted(const String &in_text, Literal &out_literal) {
	const char32_t quote = in_text[0];
	if (in_text[in_text.length() - 1] != quote) {
		return false;
	}
	const String inner = in_text.substr(1, in_text.length() - 2);
	if (inner.contains_char(quote)) {
		return false;
	}
	out_literal.color = Color::from_string(inner, Color());
	out_literal.form = Form::STRING;
	return true;
}

static bool read_hex(const String &in_text, Literal &out_literal) {
	const String digits = in_text.substr(2);
	if (!digits.is_valid_hex_number(false)) {
		return false;
	}
	out_literal.color = Color::from_string(digits, Color());
	out_literal.form = Form::HEX;
	return true;
}

// The forms that Color() takes with one argument, or none.
static bool read_single_argument(const String &in_args, Literal &out_literal) {
	const String text = in_args.strip_edges(true, true);
	const bool starts_quoted = text.length() > 1 && (text[0] == '"' || text[0] == '\'');
	if (starts_quoted) {
		return read_quoted(text, out_literal);
	}
	if (text.length() == 10 && text.begins_with("0x")) {
		return read_hex(text, out_literal);
	}
	if (text.is_empty()) {
		out_literal.color = Color();
		out_literal.form = Form::COMPONENTS;
		return true;
	}
	return false;
}

static bool read_numbers(const Vector<double> &in_numbers, const String &in_function, Literal &out_literal) {
	const double *n = in_numbers.ptr();
	if (in_function == ".from_ok_hsl") {
		out_literal.color = Color::from_ok_hsl(n[0], n[1], n[2], n[3]);
		out_literal.form = Form::OK_HSL;
	} else if (in_function == ".from_hsv") {
		out_literal.color = Color::from_hsv(n[0], n[1], n[2], n[3]);
		out_literal.form = Form::HSV;
	} else if (in_function == ".from_rgba8") {
		out_literal.color = Color::from_rgba8(int(n[0]), int(n[1]), int(n[2]), int(n[3]));
		out_literal.form = Form::BYTES;
	} else if (in_function.is_empty()) {
		out_literal.color = Color(n[0], n[1], n[2], n[3]);
		out_literal.form = Form::COMPONENTS;
	} else {
		return false;
	}
	return true;
}

// Three numbers get the default alpha of the form: opaque, or 255 for bytes.
static bool read_number_list(const String &in_function, const String &in_args, Literal &out_literal) {
	if (in_args.size() == 0) {
		return false;
	}
	Vector<double> numbers;
	for (const String &part : in_args.split(",", false, 4)) {
		if (!part.strip_edges().is_valid_float()) {
			return false;
		}
		numbers.push_back(part.to_float());
	}
	if (numbers.size() == 3) {
		numbers.push_back(in_function == ".from_rgba8" ? 255 : 1.0);
	}
	return numbers.size() == 4 && read_numbers(numbers, in_function, out_literal);
}

// The bracket that calls the word or its method, or -1. A later bracket belongs to another call.
static int find_call_open(const String &in_line, int in_from) {
	int at = in_from;
	while (at < in_line.length() && (in_line[at] == '.' || is_ascii_identifier_char(in_line[at]))) {
		at++;
	}
	while (at < in_line.length() && (in_line[at] == ' ' || in_line[at] == '\t')) {
		at++;
	}
	return at < in_line.length() && in_line[at] == '(' ? at : -1;
}

static bool read_literal(const String &in_line, int in_at, Literal &out_literal) {
	const int word_end = in_at + COLOR_WORD_LENGTH;
	const int open = find_call_open(in_line, word_end);
	const int close = open == -1 ? -1 : in_line.find_char(')', open);
	if (close == -1) {
		return read_named_constant(in_line, word_end, out_literal);
	}
	out_literal.last_column = close;
	const String function = in_line.substr(word_end, open - word_end).strip_edges();
	const String args = in_line.substr(open + 1, close - open - 1);
	if (function.is_empty() && read_single_argument(args, out_literal)) {
		return true;
	}
	return read_number_list(function, args, out_literal);
}

Vector<Literal> find_literals(const String &in_line) {
	Vector<Literal> found;
	for (int at = in_line.find("Color"); at != -1; at = in_line.find("Color", at + 1)) {
		if (color_is_inside_longer_word(in_line, at)) {
			continue;
		}
		Literal literal;
		literal.column = at;
		if (read_literal(in_line, at, literal)) {
			found.push_back(literal);
		}
	}
	return found;
}

static String call_text(const String &in_prefix, const Vector<String> &in_args) {
	return in_prefix + "(" + String(", ").join(in_args) + ")";
}

static String three_places(float in_value) {
	return String::num(in_value, 3);
}

Vector<String> constructor_texts(const Color &in_color) {
	const String alpha = three_places(in_color.a);
	Vector<String> texts;
	texts.push_back(call_text("Color", { three_places(in_color.r), three_places(in_color.g), three_places(in_color.b), alpha }));
	texts.push_back(call_text("Color", { "\"" + in_color.to_html() + "\"" }));
	texts.push_back(call_text("Color.from_hsv", { three_places(in_color.get_h()), three_places(in_color.get_s()), three_places(in_color.get_v()), alpha }));
	texts.push_back(call_text("Color.from_ok_hsl", { three_places(in_color.get_ok_hsl_h()), three_places(in_color.get_ok_hsl_s()), three_places(in_color.get_ok_hsl_l()), alpha }));
	texts.push_back(call_text("Color.from_rgba8", { itos(in_color.get_r8()), itos(in_color.get_g8()), itos(in_color.get_b8()), itos(in_color.get_a8()) }));
	texts.push_back(call_text("Color", { "0x" + in_color.to_html() }));
	return texts;
}

} // namespace ScriptColorRules
