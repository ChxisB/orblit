/**************************************************************************/
/*  json.cpp                                                              */

#include "json.h"

#include "core/object/class_registry.h"

const char *JSON::tk_name[TK_MAX] = {
	"'{'",
	"'}'",
	"'['",
	"']'",
	"identifier",
	"string",
	"number",
	"':'",
	"','",
	"EOF",
};

void JSON::_add_indent(String &out_result, const String &in_indent_arg, int in_size_arg) {
	for (int i = 0; i < in_size_arg; i++) {
		out_result += in_indent_arg;
	}
}

void JSON::_stringify(String &out_result, const Variant &in_var_arg, const String &in_indent_arg, int in_cur_indent, bool in_sort_keys, HashSet<const void *> &in_markers, bool in_full_precision) {
	if (in_cur_indent > Variant::MAX_RECURSION_DEPTH) {
		out_result += "...";
		RETURN_AFTER_ERROR_MSG("JSON structure is too deep. Bailing.");
	}

	const char *colon = in_indent_arg.is_empty() ? ":" : ": ";
	const char *end_statement = in_indent_arg.is_empty() ? "" : "\n";

	switch (in_var_arg.get_type()) {
		case Variant::NIL:
			out_result += "null";
			return;
		case Variant::BOOL:
			out_result += in_var_arg.operator bool() ? "true" : "false";
			return;
		case Variant::INT:
			out_result += itos(in_var_arg);
			return;
		case Variant::FLOAT: {
			const double num = in_var_arg;

			// JSON does not support NaN or Infinity, so use extremely large numbers for infinity.
			if (!Math::is_finite(num)) {
				if (num == Math::INF) {
					out_result += "1e99999";
				} else if (num == -Math::INF) {
					out_result += "-1e99999";
				} else {
					PRINT_WARNING_ONCE("`NaN` (\"Not a Number\") found in argument passed to JSON.stringify(). `NaN` cannot be represented in JSON, so the value has been replaced with `null`. This warning will not be printed for any later NaN occurrences.");
					out_result += "null";
				}
				return;
			}
			// Only for exactly 0. If we have approximately 0 let the user decide how much
			// precision they want.
			if (num == double(0.0)) {
				out_result += "0.0";
				return;
			}

			if (in_full_precision) {
				const String num_sci = String::num_scientific(num);
				if (num_sci.contains_char('.') || num_sci.contains_char('e')) {
					out_result += num_sci;
				} else {
					out_result += num_sci + ".0";
				}
			} else {
				const double magnitude = std::log10(Math::abs(num));
				const int precision = MAX(1, 14 - (int)Math::floor(magnitude));
				out_result += String::num(num, precision);
			}
			return;
		}
		case Variant::PACKED_INT32_ARRAY:
		case Variant::PACKED_INT64_ARRAY:
		case Variant::PACKED_FLOAT32_ARRAY:
		case Variant::PACKED_FLOAT64_ARRAY:
		case Variant::PACKED_STRING_ARRAY:
		case Variant::ARRAY: {
			Array a = in_var_arg;
			if (in_markers.has(a.id())) {
				out_result += "\"[...]\"";
				RETURN_AFTER_ERROR_MSG("Converting circular structure to JSON.");
			}

			if (a.is_empty()) {
				out_result += "[]";
				return;
			}

			out_result += '[';
			out_result += end_statement;

			in_markers.insert(a.id());

			bool first = true;
			for (const Variant &var : a) {
				if (first) {
					first = false;
				} else {
					out_result += ',';
					out_result += end_statement;
				}
				_add_indent(out_result, in_indent_arg, in_cur_indent + 1);
				_stringify(out_result, var, in_indent_arg, in_cur_indent + 1, in_sort_keys, in_markers, in_full_precision);
			}
			out_result += end_statement;
			_add_indent(out_result, in_indent_arg, in_cur_indent);
			out_result += ']';
			in_markers.erase(a.id());
			return;
		}
		case Variant::DICTIONARY: {
			Dictionary d = in_var_arg;
			if (in_markers.has(d.id())) {
				out_result += "\"{...}\"";
				RETURN_AFTER_ERROR_MSG("Converting circular structure to JSON.");
			}

			if (d.is_empty()) {
				out_result += "{}";
				return;
			}

			out_result += '{';
			out_result += end_statement;
			in_markers.insert(d.id());

			LocalVector<Variant> keys = d.get_key_list();

			if (in_sort_keys) {
				keys.sort_custom<StringLikeVariantOrder>();
			}

			bool first_key = true;
			for (const Variant &key : keys) {
				if (first_key) {
					first_key = false;
				} else {
					out_result += ',';
					out_result += end_statement;
				}
				_add_indent(out_result, in_indent_arg, in_cur_indent + 1);
				_stringify(out_result, String(key), in_indent_arg, in_cur_indent + 1, in_sort_keys, in_markers, in_full_precision);
				out_result += colon;
				_stringify(out_result, d[key], in_indent_arg, in_cur_indent + 1, in_sort_keys, in_markers, in_full_precision);
			}

			out_result += end_statement;
			_add_indent(out_result, in_indent_arg, in_cur_indent);
			out_result += '}';
			in_markers.erase(d.id());
			return;
		}
		default:
			out_result += '"';
			out_result += String(in_var_arg).json_escape();
			out_result += '"';
			return;
	}
}

// A number with no fraction or exponent stays an integer, so it is written back as it was read.
// Up to 18 digits always fit in 64 bits. A longer one stays a double rather than overflow.
static bool _is_whole_number(const char32_t *in_text, int in_length_arg) {
	int digits = 0;
	for (int i = 0; i < in_length_arg; i++) {
		if (is_digit(in_text[i])) {
			digits++;
		} else if (i != 0 || in_text[i] != '-') {
			return false;
		}
	}
	return digits > 0 && digits <= 18;
}

Error JSON::_get_token(const char32_t *in_str, int &out_index_arg, int in_len_arg, Token &out_token_arg, int &out_line_arg, String &out_err_str) {
	while (in_len_arg > 0) {
		switch (in_str[out_index_arg]) {
			case '\n': {
				out_line_arg++;
				out_index_arg++;
				break;
			}
			case 0: {
				out_token_arg.type = TK_EOF;
				return OK;
			} break;
			case '{': {
				out_token_arg.type = TK_CURLY_BRACKET_OPEN;
				out_index_arg++;
				return OK;
			}
			case '}': {
				out_token_arg.type = TK_CURLY_BRACKET_CLOSE;
				out_index_arg++;
				return OK;
			}
			case '[': {
				out_token_arg.type = TK_BRACKET_OPEN;
				out_index_arg++;
				return OK;
			}
			case ']': {
				out_token_arg.type = TK_BRACKET_CLOSE;
				out_index_arg++;
				return OK;
			}
			case ':': {
				out_token_arg.type = TK_COLON;
				out_index_arg++;
				return OK;
			}
			case ',': {
				out_token_arg.type = TK_COMMA;
				out_index_arg++;
				return OK;
			}
			case '"': {
				out_index_arg++;
				String str;
				while (true) {
					if (in_str[out_index_arg] == 0) {
						out_err_str = "Unterminated string";
						return ERR_PARSE_ERROR;
					} else if (in_str[out_index_arg] == '"') {
						out_index_arg++;
						break;
					} else if (in_str[out_index_arg] == '\\') {
						//escaped characters...
						out_index_arg++;
						char32_t next = in_str[out_index_arg];
						if (next == 0) {
							out_err_str = "Unterminated string";
							return ERR_PARSE_ERROR;
						}
						char32_t res = 0;

						switch (next) {
							case 'b':
								res = 8;
								break;
							case 't':
								res = 9;
								break;
							case 'n':
								res = 10;
								break;
							case 'f':
								res = 12;
								break;
							case 'r':
								res = 13;
								break;
							case 'u': {
								// hex number
								for (int j = 0; j < 4; j++) {
									char32_t c = in_str[out_index_arg + j + 1];
									if (c == 0) {
										out_err_str = "Unterminated string";
										return ERR_PARSE_ERROR;
									}
									if (!is_hex_digit(c)) {
										out_err_str = "Malformed hex constant in string";
										return ERR_PARSE_ERROR;
									}
									char32_t v;
									if (is_digit(c)) {
										v = c - '0';
									} else if (c >= 'a' && c <= 'f') {
										v = c - 'a';
										v += 10;
									} else if (c >= 'A' && c <= 'F') {
										v = c - 'A';
										v += 10;
									} else {
										PRINT_ERROR("Bug parsing hex constant.");
										v = 0;
									}

									res <<= 4;
									res |= v;
								}
								out_index_arg += 4; //will add at the end anyway

								if ((res & 0xfffffc00) == 0xd800) {
									if (in_str[out_index_arg + 1] != '\\' || in_str[out_index_arg + 2] != 'u') {
										out_err_str = "Invalid UTF-16 sequence in string, unpaired lead surrogate";
										return ERR_PARSE_ERROR;
									}
									out_index_arg += 2;
									char32_t trail = 0;
									for (int j = 0; j < 4; j++) {
										char32_t c = in_str[out_index_arg + j + 1];
										if (c == 0) {
											out_err_str = "Unterminated string";
											return ERR_PARSE_ERROR;
										}
										if (!is_hex_digit(c)) {
											out_err_str = "Malformed hex constant in string";
											return ERR_PARSE_ERROR;
										}
										char32_t v;
										if (is_digit(c)) {
											v = c - '0';
										} else if (c >= 'a' && c <= 'f') {
											v = c - 'a';
											v += 10;
										} else if (c >= 'A' && c <= 'F') {
											v = c - 'A';
											v += 10;
										} else {
											PRINT_ERROR("Bug parsing hex constant.");
											v = 0;
										}

										trail <<= 4;
										trail |= v;
									}
									if ((trail & 0xfffffc00) == 0xdc00) {
										res = (res << 10UL) + trail - ((0xd800 << 10UL) + 0xdc00 - 0x10000);
										out_index_arg += 4; //will add at the end anyway
									} else {
										out_err_str = "Invalid UTF-16 sequence in string, unpaired lead surrogate";
										return ERR_PARSE_ERROR;
									}
								} else if ((res & 0xfffffc00) == 0xdc00) {
									out_err_str = "Invalid UTF-16 sequence in string, unpaired trail surrogate";
									return ERR_PARSE_ERROR;
								}

							} break;
							case '"':
							case '\\':
							case '/': {
								res = next;
							} break;
							default: {
								out_err_str = "Invalid escape sequence";
								return ERR_PARSE_ERROR;
							}
						}

						str += res;

					} else {
						if (in_str[out_index_arg] == '\n') {
							out_line_arg++;
						}
						str += in_str[out_index_arg];
					}
					out_index_arg++;
				}

				out_token_arg.type = TK_STRING;
				out_token_arg.value = str;
				return OK;

			} break;
			default: {
				if (in_str[out_index_arg] <= 32) {
					out_index_arg++;
					break;
				}

				if (in_str[out_index_arg] == '-' || is_digit(in_str[out_index_arg])) {
					//a number
					const char32_t *rptr;
					const char32_t *start = &in_str[out_index_arg];
					const double number = String::to_float(start, &rptr);
					const int length = int(rptr - start);
					out_index_arg += length;
					out_token_arg.type = TK_NUMBER;
					if (_is_whole_number(start, length)) {
						out_token_arg.value = String::to_int(start, length);
					} else {
						out_token_arg.value = number;
					}
					return OK;

				} else if (is_ascii_alphabet_char(in_str[out_index_arg])) {
					String id;

					while (is_ascii_alphabet_char(in_str[out_index_arg])) {
						id += in_str[out_index_arg];
						out_index_arg++;
					}

					out_token_arg.type = TK_IDENTIFIER;
					out_token_arg.value = id;
					return OK;
				} else {
					out_err_str = "Unexpected character";
					return ERR_PARSE_ERROR;
				}
			}
		}
	}

	out_err_str = "Unknown error getting token";
	return ERR_PARSE_ERROR;
}

Error JSON::_parse_value(Variant &out_value_arg, Token &out_token_arg, const char32_t *in_str, int &out_index_arg, int in_len_arg, int &out_line_arg, int in_depth, String &out_err_str) {
	if (in_depth > Variant::MAX_RECURSION_DEPTH) {
		out_err_str = "JSON structure is too deep";
		return ERR_OUT_OF_MEMORY;
	}

	if (out_token_arg.type == TK_CURLY_BRACKET_OPEN) {
		Dictionary d;
		RETURN_IF_ERROR(_parse_object(d, in_str, out_index_arg, in_len_arg, out_line_arg, in_depth + 1, out_err_str));
		out_value_arg = d;
	} else if (out_token_arg.type == TK_BRACKET_OPEN) {
		Array a;
		RETURN_IF_ERROR(_parse_array(a, in_str, out_index_arg, in_len_arg, out_line_arg, in_depth + 1, out_err_str));
		out_value_arg = a;
	} else if (out_token_arg.type == TK_IDENTIFIER) {
		String id = out_token_arg.value;
		if (id == "true") {
			out_value_arg = true;
		} else if (id == "false") {
			out_value_arg = false;
		} else if (id == "null") {
			out_value_arg = Variant();
		} else {
			out_err_str = vformat("Expected 'true', 'false', or 'null', got '%s'", id);
			return ERR_PARSE_ERROR;
		}
	} else if (out_token_arg.type == TK_NUMBER) {
		out_value_arg = out_token_arg.value;
	} else if (out_token_arg.type == TK_STRING) {
		out_value_arg = out_token_arg.value;
	} else {
		out_err_str = vformat("Expected value, got '%s'", String(tk_name[out_token_arg.type]));
		return ERR_PARSE_ERROR;
	}

	return OK;
}

Error JSON::_parse_array(Array &out_array, const char32_t *in_str, int &out_index_arg, int in_len_arg, int &out_line_arg, int in_depth, String &out_err_str) {
	Token token;
	bool need_comma = false;

	while (out_index_arg < in_len_arg) {
		RETURN_IF_ERROR(_get_token(in_str, out_index_arg, in_len_arg, token, out_line_arg, out_err_str));

		if (token.type == TK_BRACKET_CLOSE) {
			return OK;
		}

		if (need_comma) {
			if (token.type != TK_COMMA) {
				out_err_str = "Expected ','";
				return ERR_PARSE_ERROR;
			} else {
				need_comma = false;
				continue;
			}
		}

		Variant v;
		RETURN_IF_ERROR(_parse_value(v, token, in_str, out_index_arg, in_len_arg, out_line_arg, in_depth, out_err_str));

		out_array.push_back(v);
		need_comma = true;
	}

	out_err_str = "Expected ']'";
	return ERR_PARSE_ERROR;
}

Error JSON::_parse_object(Dictionary &out_object, const char32_t *in_str, int &out_index_arg, int in_len_arg, int &out_line_arg, int in_depth, String &out_err_str) {
	bool at_key = true;
	String key;
	Token token;
	bool need_comma = false;

	while (out_index_arg < in_len_arg) {
		if (at_key) {
			RETURN_IF_ERROR(_get_token(in_str, out_index_arg, in_len_arg, token, out_line_arg, out_err_str));

			if (token.type == TK_CURLY_BRACKET_CLOSE) {
				return OK;
			}

			if (need_comma) {
				if (token.type != TK_COMMA) {
					out_err_str = "Expected '}' or ','";
					return ERR_PARSE_ERROR;
				} else {
					need_comma = false;
					continue;
				}
			}

			if (token.type != TK_STRING) {
				out_err_str = "Expected key";
				return ERR_PARSE_ERROR;
			}

			key = token.value;
			RETURN_IF_ERROR(_get_token(in_str, out_index_arg, in_len_arg, token, out_line_arg, out_err_str));
			if (token.type != TK_COLON) {
				out_err_str = "Expected ':'";
				return ERR_PARSE_ERROR;
			}
			at_key = false;
		} else {
			RETURN_IF_ERROR(_get_token(in_str, out_index_arg, in_len_arg, token, out_line_arg, out_err_str));

			Variant v;
			RETURN_IF_ERROR(_parse_value(v, token, in_str, out_index_arg, in_len_arg, out_line_arg, in_depth, out_err_str));
			out_object[key] = v;
			need_comma = true;
			at_key = true;
		}
	}

	out_err_str = "Expected '}'";
	return ERR_PARSE_ERROR;
}

void JSON::set_data(const Variant &in_data_arg) {
	data = in_data_arg;
	text.clear();
}

Error JSON::_parse_string(const String &in_json, Variant &out_ret, String &out_err_str, int &out_err_line) {
	const char32_t *str = in_json.ptr();
	int idx = 0;
	int len = in_json.length();
	Token token;
	out_err_line = 0;

	RETURN_IF_ERROR(_get_token(str, idx, len, token, out_err_line, out_err_str));

	Error err = _parse_value(out_ret, token, str, idx, len, out_err_line, 0, out_err_str);

	// Check if EOF is reached
	// or it's a type of the next token.
	if (err == OK && idx < len) {
		err = _get_token(str, idx, len, token, out_err_line, out_err_str);

		if (err || token.type != TK_EOF) {
			out_err_str = "Expected 'EOF'";
			// Reset return value to empty `Variant`
			out_ret = Variant();
			return ERR_PARSE_ERROR;
		}
	}

	return err;
}

Error JSON::parse(const String &in_json_string, bool in_keep_text) {
	Error err = _parse_string(in_json_string, data, err_str, err_line);
	if (err == Error::OK) {
		err_line = 0;
	}
	if (in_keep_text) {
		text = in_json_string;
	}
	return err;
}

String JSON::get_parsed_text() const {
	return text;
}

String JSON::stringify(const Variant &in_var_arg, const String &in_indent_arg, bool in_sort_keys, bool in_full_precision) {
	String result;
	HashSet<const void *> markers;
	_stringify(result, in_var_arg, in_indent_arg, 0, in_sort_keys, markers, in_full_precision);
	return result;
}

Variant JSON::parse_string(const String &in_json_string) {
	Ref<JSON> json;
	json.instantiate();
	Error error = json->parse(in_json_string);
	RETURN_VALUE_IF_MSG(error != Error::OK, Variant(), vformat("Parse JSON failed. Error at line %d: %s", json->get_error_line(), json->get_error_message()));
	return json->get_data();
}

void JSON::register_members() {
	ClassRegistry::bind_static_method("JSON", D_METHOD("stringify", "data", "indent", "sort_keys", "full_precision"), &JSON::stringify, DEFVAL(""), DEFVAL(true), DEFVAL(false));
	ClassRegistry::bind_static_method("JSON", D_METHOD("parse_string", "json_string"), &JSON::parse_string);
	ClassRegistry::bind_method(D_METHOD("parse", "json_text", "keep_text"), &JSON::parse, DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("get_data"), &JSON::get_data);
	ClassRegistry::bind_method(D_METHOD("set_data", "data"), &JSON::set_data);
	ClassRegistry::bind_method(D_METHOD("get_parsed_text"), &JSON::get_parsed_text);
	ClassRegistry::bind_method(D_METHOD("get_error_line"), &JSON::get_error_line);
	ClassRegistry::bind_method(D_METHOD("get_error_message"), &JSON::get_error_message);

	ClassRegistry::bind_static_method("JSON", D_METHOD("from_native", "variant", "full_objects"), &JSON::from_native, DEFVAL(false));
	ClassRegistry::bind_static_method("JSON", D_METHOD("to_native", "json", "allow_objects"), &JSON::to_native, DEFVAL(false));

	ADD_PROPERTY(PropertyInfo(Variant::NIL, "data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_NIL_IS_VARIANT), "set_data", "get_data"); // Ensures that it can be serialized as binary.
}
