/**************************************************************************/
/*  json.cpp                                                              */

#include "json.h"

#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "core/variant/container_type_validate.h"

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

#define TYPE "type"
#define ELEM_TYPE "elem_type"
#define KEY_TYPE "key_type"
#define VALUE_TYPE "value_type"
#define ARGS "args"
#define PROPS "props"

static bool _encode_container_type(Dictionary &out_dict, const String &in_key, const ContainerType &in_type_arg, bool in_full_objects) {
	if (in_type_arg.variant_type != Variant::NIL) {
		if (in_type_arg.script.is_valid()) {
			RETURN_VALUE_IF(!in_full_objects, false);
			const String path = in_type_arg.script->get_path();
			RETURN_VALUE_IF_MSG(path.is_empty() || !path.begins_with("res://"), false, "Failed to encode a path to a custom script for a container type.");
			out_dict[in_key] = path;
		} else if (in_type_arg.class_name != StringName()) {
			RETURN_VALUE_IF(!in_full_objects, false);
			out_dict[in_key] = String(in_type_arg.class_name);
		} else {
			// No need to check `in_full_objects` since `class_name` should be non-empty for `builtin_type == Variant::OBJECT`.
			out_dict[in_key] = Variant::get_type_name(in_type_arg.variant_type);
		}
	}
	return true;
}

Variant JSON::_from_native(const Variant &in_variant, bool in_full_objects, int in_depth) {
#define RETURN_ARGS \
	Dictionary ret; \
	ret[TYPE] = Variant::get_type_name(in_variant.get_type()); \
	ret[ARGS] = args; \
	return ret

	switch (in_variant.get_type()) {
		case Variant::NIL:
		case Variant::BOOL: {
			return in_variant;
		} break;

		case Variant::INT: {
			return "i:" + String(in_variant);
		} break;
		case Variant::FLOAT: {
			return "f:" + String(in_variant);
		} break;
		case Variant::STRING: {
			return "s:" + String(in_variant);
		} break;
		case Variant::STRING_NAME: {
			return "sn:" + String(in_variant);
		} break;
		case Variant::ENTITY_PATH: {
			return "np:" + String(in_variant);
		} break;

		case Variant::RID:
		case Variant::CALLABLE:
		case Variant::SIGNAL: {
			Dictionary ret;
			ret[TYPE] = Variant::get_type_name(in_variant.get_type());
			return ret;
		} break;

		case Variant::VECTOR2: {
			const Vector2 v = in_variant;
			Array args = { v.x, v.y };
			RETURN_ARGS;
		} break;
		case Variant::VECTOR2I: {
			const Vector2i v = in_variant;
			Array args = { v.x, v.y };
			RETURN_ARGS;
		} break;
		case Variant::RECT2: {
			const Rect2 r = in_variant;
			Array args = { r.position.x, r.position.y, r.size.width, r.size.height };
			RETURN_ARGS;
		} break;
		case Variant::RECT2I: {
			const Rect2i r = in_variant;
			Array args = { r.position.x, r.position.y, r.size.width, r.size.height };
			RETURN_ARGS;
		} break;
		case Variant::VECTOR3: {
			const Vector3 v = in_variant;
			Array args = { v.x, v.y, v.z };
			RETURN_ARGS;
		} break;
		case Variant::VECTOR3I: {
			const Vector3i v = in_variant;
			Array args = { v.x, v.y, v.z };
			RETURN_ARGS;
		} break;
		case Variant::TRANSFORM2D: {
			const Transform2D t = in_variant;
			Array args = { t[0].x, t[0].y, t[1].x, t[1].y, t[2].x, t[2].y };
			RETURN_ARGS;
		} break;
		case Variant::VECTOR4: {
			const Vector4 v = in_variant;
			Array args = { v.x, v.y, v.z, v.w };
			RETURN_ARGS;
		} break;
		case Variant::VECTOR4I: {
			const Vector4i v = in_variant;
			Array args = { v.x, v.y, v.z, v.w };
			RETURN_ARGS;
		} break;
		case Variant::PLANE: {
			const Plane p = in_variant;
			Array args = { p.normal.x, p.normal.y, p.normal.z, p.d };
			RETURN_ARGS;
		} break;
		case Variant::QUATERNION: {
			const Quaternion q = in_variant;
			Array args = { q.x, q.y, q.z, q.w };
			RETURN_ARGS;
		} break;
		case Variant::AABB: {
			const AABB aabb = in_variant;
			Array args = { aabb.position.x, aabb.position.y, aabb.position.z, aabb.size.x, aabb.size.y, aabb.size.z };
			RETURN_ARGS;
		} break;
		case Variant::BASIS: {
			const Basis b = in_variant;

			Array args = { b.get_column(0).x, b.get_column(0).y, b.get_column(0).z,
				b.get_column(1).x, b.get_column(1).y, b.get_column(1).z,
				b.get_column(2).x, b.get_column(2).y, b.get_column(2).z };

			RETURN_ARGS;
		} break;
		case Variant::TRANSFORM3D: {
			const Transform3D t = in_variant;

			Array args = { t.basis.get_column(0).x, t.basis.get_column(0).y, t.basis.get_column(0).z,
				t.basis.get_column(1).x, t.basis.get_column(1).y, t.basis.get_column(1).z,
				t.basis.get_column(2).x, t.basis.get_column(2).y, t.basis.get_column(2).z,
				t.origin.x, t.origin.y, t.origin.z };

			RETURN_ARGS;
		} break;
		case Variant::PROJECTION: {
			const Projection p = in_variant;

			Array args = { p[0].x, p[0].y, p[0].z, p[0].w,
				p[1].x, p[1].y, p[1].z, p[1].w,
				p[2].x, p[2].y, p[2].z, p[2].w,
				p[3].x, p[3].y, p[3].z, p[3].w };

			RETURN_ARGS;
		} break;
		case Variant::COLOR: {
			const Color c = in_variant;
			Array args = { c.r, c.g, c.b, c.a };
			RETURN_ARGS;
		} break;

		case Variant::OBJECT: {
			RETURN_VALUE_IF(!in_full_objects, Variant());

			RETURN_VALUE_IF_MSG(in_depth > Variant::MAX_RECURSION_DEPTH, Variant(), "Variant is too deep. Bailing.");

			const Object *obj = in_variant.get_validated_object();
			if (obj == nullptr) {
				return Variant();
			}

			RETURN_VALUE_IF(!ClassRegistry::can_instantiate(obj->get_class()), Variant());

			List<PropertyInfo> prop_list;
			obj->get_property_list(&prop_list);

			Array props;
			for (const PropertyInfo &pi : prop_list) {
				if (!(pi.usage & PROPERTY_USAGE_STORAGE)) {
					continue;
				}

				Variant value;
				if (pi.name == CoreStringName(script)) {
					const Ref<Script> script = obj->get_script();
					if (script.is_valid()) {
						const String path = script->get_path();
						RETURN_VALUE_IF_MSG(path.is_empty() || !path.begins_with("res://"), Variant(), "Failed to encode a path to a custom script.");
						value = path;
					}
				} else {
					value = obj->get(pi.name);
				}

				props.push_back(pi.name);
				props.push_back(_from_native(value, in_full_objects, in_depth + 1));
			}

			Dictionary ret;
			ret[TYPE] = obj->get_class();
			ret[PROPS] = props;
			return ret;
		} break;

		case Variant::DICTIONARY: {
			const Dictionary dict = in_variant;

			Array args;

			Dictionary ret;
			ret[TYPE] = Variant::get_type_name(in_variant.get_type());
			if (!_encode_container_type(ret, KEY_TYPE, dict.get_key_type(), in_full_objects)) {
				return Variant();
			}
			if (!_encode_container_type(ret, VALUE_TYPE, dict.get_value_type(), in_full_objects)) {
				return Variant();
			}
			ret[ARGS] = args;

			RETURN_VALUE_IF_MSG(in_depth > Variant::MAX_RECURSION_DEPTH, ret, "Variant is too deep. Bailing.");

			for (const KeyValue<Variant, Variant> &kv : dict) {
				args.push_back(_from_native(kv.key, in_full_objects, in_depth + 1));
				args.push_back(_from_native(kv.value, in_full_objects, in_depth + 1));
			}

			return ret;
		} break;

		case Variant::ARRAY: {
			const Array arr = in_variant;

			Variant ret;
			Array args;

			if (arr.is_typed()) {
				Dictionary d;
				d[TYPE] = Variant::get_type_name(in_variant.get_type());
				if (!_encode_container_type(d, ELEM_TYPE, arr.get_element_type(), in_full_objects)) {
					return Variant();
				}
				d[ARGS] = args;
				ret = d;
			} else {
				ret = args;
			}

			RETURN_VALUE_IF_MSG(in_depth > Variant::MAX_RECURSION_DEPTH, ret, "Variant is too deep. Bailing.");

			for (int i = 0; i < arr.size(); i++) {
				args.push_back(_from_native(arr[i], in_full_objects, in_depth + 1));
			}

			return ret;
		} break;

		case Variant::PACKED_BYTE_ARRAY: {
			const PackedByteArray arr = in_variant;

			Array args;
			for (int i = 0; i < arr.size(); i++) {
				args.push_back(arr[i]);
			}

			RETURN_ARGS;
		} break;
		case Variant::PACKED_INT32_ARRAY: {
			const PackedInt32Array arr = in_variant;

			Array args;
			for (int i = 0; i < arr.size(); i++) {
				args.push_back(arr[i]);
			}

			RETURN_ARGS;
		} break;
		case Variant::PACKED_INT64_ARRAY: {
			const PackedInt64Array arr = in_variant;

			Array args;
			for (int i = 0; i < arr.size(); i++) {
				args.push_back(arr[i]);
			}

			RETURN_ARGS;
		} break;
		case Variant::PACKED_FLOAT32_ARRAY: {
			const PackedFloat32Array arr = in_variant;

			Array args;
			for (int i = 0; i < arr.size(); i++) {
				args.push_back(arr[i]);
			}

			RETURN_ARGS;
		} break;
		case Variant::PACKED_FLOAT64_ARRAY: {
			const PackedFloat64Array arr = in_variant;

			Array args;
			for (int i = 0; i < arr.size(); i++) {
				args.push_back(arr[i]);
			}

			RETURN_ARGS;
		} break;
		case Variant::PACKED_STRING_ARRAY: {
			const PackedStringArray arr = in_variant;

			Array args;
			for (int i = 0; i < arr.size(); i++) {
				args.push_back(arr[i]);
			}

			RETURN_ARGS;
		} break;
		case Variant::PACKED_VECTOR2_ARRAY: {
			const PackedVector2Array arr = in_variant;

			Array args;
			for (int i = 0; i < arr.size(); i++) {
				Vector2 v = arr[i];
				args.push_back(v.x);
				args.push_back(v.y);
			}

			RETURN_ARGS;
		} break;
		case Variant::PACKED_VECTOR3_ARRAY: {
			const PackedVector3Array arr = in_variant;

			Array args;
			for (int i = 0; i < arr.size(); i++) {
				Vector3 v = arr[i];
				args.push_back(v.x);
				args.push_back(v.y);
				args.push_back(v.z);
			}

			RETURN_ARGS;
		} break;
		case Variant::PACKED_COLOR_ARRAY: {
			const PackedColorArray arr = in_variant;

			Array args;
			for (int i = 0; i < arr.size(); i++) {
				Color v = arr[i];
				args.push_back(v.r);
				args.push_back(v.g);
				args.push_back(v.b);
				args.push_back(v.a);
			}

			RETURN_ARGS;
		} break;
		case Variant::PACKED_VECTOR4_ARRAY: {
			const PackedVector4Array arr = in_variant;

			Array args;
			for (int i = 0; i < arr.size(); i++) {
				Vector4 v = arr[i];
				args.push_back(v.x);
				args.push_back(v.y);
				args.push_back(v.z);
				args.push_back(v.w);
			}

			RETURN_ARGS;
		} break;

		case Variant::VARIANT_MAX: {
			// Nothing to do.
		} break;
	}

#undef RETURN_ARGS

	RETURN_VALUE_AFTER_ERROR_MSG(Variant(), vformat(R"(Unhandled Variant type "%s".)", Variant::get_type_name(in_variant.get_type())));
}

static bool _decode_container_type(const Dictionary &in_dict_arg, const String &in_key, ContainerType &out_type_arg, bool in_allow_objects) {
	if (!in_dict_arg.has(in_key)) {
		return true;
	}

	const String type_name = in_dict_arg[in_key];

	const Variant::Type builtin_type = Variant::get_type_by_name(type_name);
	if (builtin_type < Variant::VARIANT_MAX && builtin_type != Variant::OBJECT) {
		out_type_arg.variant_type = builtin_type;
		return true;
	}

	if (ClassRegistry::class_exists(type_name)) {
		RETURN_VALUE_IF(!in_allow_objects, false);

		out_type_arg.variant_type = Variant::OBJECT;
		out_type_arg.class_name = type_name;
		return true;
	}

	if (type_name.begins_with("res://")) {
		RETURN_VALUE_IF(!in_allow_objects, false);

		RETURN_VALUE_IF_MSG(!ResourceLoader::exists(type_name, "Script"), false, vformat(R"(Invalid script path "%s".)", type_name));
		const Ref<Script> script = ResourceLoader::load(type_name, "Script");
		RETURN_VALUE_IF_MSG(script.is_null(), false, vformat(R"(Can't load script at path "%s".)", type_name));

		out_type_arg.variant_type = Variant::OBJECT;
		out_type_arg.class_name = script->get_instance_base_type();
		out_type_arg.script = script;
		return true;
	}

	RETURN_VALUE_AFTER_ERROR_MSG(false, vformat(R"(Invalid type "%s".)", type_name));
}

Variant JSON::_to_native(const Variant &in_json, bool in_allow_objects, int in_depth) {
	switch (in_json.get_type()) {
		case Variant::NIL:
		case Variant::BOOL: {
			return in_json;
		} break;

		case Variant::STRING: {
			const String s = in_json;

			if (s.begins_with("i:")) {
				return s.substr(2).to_int();
			} else if (s.begins_with("f:")) {
				const String sub = s.substr(2);
				if (sub == "inf") {
					return Math::INF;
				} else if (sub == "-inf") {
					return -Math::INF;
				} else if (sub == "nan") {
					return Math::NaN;
				}
				return sub.to_float();
			} else if (s.begins_with("s:")) {
				return s.substr(2);
			} else if (s.begins_with("sn:")) {
				return StringName(s.substr(3));
			} else if (s.begins_with("np:")) {
				return EntityPath(s.substr(3));
			}

			RETURN_VALUE_AFTER_ERROR_MSG(Variant(), "Invalid string, the type prefix is not recognized.");
		} break;

		case Variant::DICTIONARY: {
			const Dictionary dict = in_json;

			RETURN_VALUE_IF(!dict.has(TYPE), Variant());

#define LOAD_ARGS() \
	RETURN_VALUE_IF(!dict.has(ARGS), Variant()); \
	const Array args = dict[ARGS]

#define LOAD_ARGS_CHECK_SIZE(m_size) \
	RETURN_VALUE_IF(!dict.has(ARGS), Variant()); \
	const Array args = dict[ARGS]; \
	RETURN_VALUE_IF(args.size() != (m_size), Variant())

#define LOAD_ARGS_CHECK_FACTOR(m_factor) \
	RETURN_VALUE_IF(!dict.has(ARGS), Variant()); \
	const Array args = dict[ARGS]; \
	RETURN_VALUE_IF(args.size() % (m_factor) != 0, Variant())

			switch (Variant::get_type_by_name(dict[TYPE])) {
				case Variant::NIL:
				case Variant::BOOL: {
					RETURN_VALUE_AFTER_ERROR_MSG(Variant(), vformat(R"(Unexpected "%s": Variant type "%s" is JSON-compliant.)", TYPE, dict[TYPE]));
				} break;

				case Variant::INT:
				case Variant::FLOAT:
				case Variant::STRING:
				case Variant::STRING_NAME:
				case Variant::ENTITY_PATH: {
					RETURN_VALUE_AFTER_ERROR_MSG(Variant(), vformat(R"(Unexpected "%s": Variant type "%s" must be represented as a string.)", TYPE, dict[TYPE]));
				} break;

				case Variant::RID: {
					return RID();
				} break;
				case Variant::CALLABLE: {
					return Callable();
				} break;
				case Variant::SIGNAL: {
					return Signal();
				} break;

				case Variant::VECTOR2: {
					LOAD_ARGS_CHECK_SIZE(2);

					Vector2 v;
					v.x = args[0];
					v.y = args[1];

					return v;
				} break;
				case Variant::VECTOR2I: {
					LOAD_ARGS_CHECK_SIZE(2);

					Vector2i v;
					v.x = args[0];
					v.y = args[1];

					return v;
				} break;
				case Variant::RECT2: {
					LOAD_ARGS_CHECK_SIZE(4);

					Rect2 r;
					r.position = Point2(args[0], args[1]);
					r.size = Size2(args[2], args[3]);

					return r;
				} break;
				case Variant::RECT2I: {
					LOAD_ARGS_CHECK_SIZE(4);

					Rect2i r;
					r.position = Point2i(args[0], args[1]);
					r.size = Size2i(args[2], args[3]);

					return r;
				} break;
				case Variant::VECTOR3: {
					LOAD_ARGS_CHECK_SIZE(3);

					Vector3 v;
					v.x = args[0];
					v.y = args[1];
					v.z = args[2];

					return v;
				} break;
				case Variant::VECTOR3I: {
					LOAD_ARGS_CHECK_SIZE(3);

					Vector3i v;
					v.x = args[0];
					v.y = args[1];
					v.z = args[2];

					return v;
				} break;
				case Variant::TRANSFORM2D: {
					LOAD_ARGS_CHECK_SIZE(6);

					Transform2D t;
					t[0] = Vector2(args[0], args[1]);
					t[1] = Vector2(args[2], args[3]);
					t[2] = Vector2(args[4], args[5]);

					return t;
				} break;
				case Variant::VECTOR4: {
					LOAD_ARGS_CHECK_SIZE(4);

					Vector4 v;
					v.x = args[0];
					v.y = args[1];
					v.z = args[2];
					v.w = args[3];

					return v;
				} break;
				case Variant::VECTOR4I: {
					LOAD_ARGS_CHECK_SIZE(4);

					Vector4i v;
					v.x = args[0];
					v.y = args[1];
					v.z = args[2];
					v.w = args[3];

					return v;
				} break;
				case Variant::PLANE: {
					LOAD_ARGS_CHECK_SIZE(4);

					Plane p;
					p.normal = Vector3(args[0], args[1], args[2]);
					p.d = args[3];

					return p;
				} break;
				case Variant::QUATERNION: {
					LOAD_ARGS_CHECK_SIZE(4);

					Quaternion q;
					q.x = args[0];
					q.y = args[1];
					q.z = args[2];
					q.w = args[3];

					return q;
				} break;
				case Variant::AABB: {
					LOAD_ARGS_CHECK_SIZE(6);

					AABB aabb;
					aabb.position = Vector3(args[0], args[1], args[2]);
					aabb.size = Vector3(args[3], args[4], args[5]);

					return aabb;
				} break;
				case Variant::BASIS: {
					LOAD_ARGS_CHECK_SIZE(9);

					Basis b;
					b.set_column(0, Vector3(args[0], args[1], args[2]));
					b.set_column(1, Vector3(args[3], args[4], args[5]));
					b.set_column(2, Vector3(args[6], args[7], args[8]));

					return b;
				} break;
				case Variant::TRANSFORM3D: {
					LOAD_ARGS_CHECK_SIZE(12);

					Transform3D t;
					t.basis.set_column(0, Vector3(args[0], args[1], args[2]));
					t.basis.set_column(1, Vector3(args[3], args[4], args[5]));
					t.basis.set_column(2, Vector3(args[6], args[7], args[8]));
					t.origin = Vector3(args[9], args[10], args[11]);

					return t;
				} break;
				case Variant::PROJECTION: {
					LOAD_ARGS_CHECK_SIZE(16);

					Projection p;
					p[0] = Vector4(args[0], args[1], args[2], args[3]);
					p[1] = Vector4(args[4], args[5], args[6], args[7]);
					p[2] = Vector4(args[8], args[9], args[10], args[11]);
					p[3] = Vector4(args[12], args[13], args[14], args[15]);

					return p;
				} break;
				case Variant::COLOR: {
					LOAD_ARGS_CHECK_SIZE(4);

					Color c;
					c.r = args[0];
					c.g = args[1];
					c.b = args[2];
					c.a = args[3];

					return c;
				} break;

				case Variant::OBJECT: {
					// Nothing to do at this stage. `Object` should be treated as a class, not as a built-in type.
				} break;

				case Variant::DICTIONARY: {
					LOAD_ARGS_CHECK_FACTOR(2);

					ContainerType key_type;
					if (!_decode_container_type(dict, KEY_TYPE, key_type, in_allow_objects)) {
						return Variant();
					}

					ContainerType value_type;
					if (!_decode_container_type(dict, VALUE_TYPE, value_type, in_allow_objects)) {
						return Variant();
					}

					Dictionary ret;

					if (key_type.variant_type != Variant::NIL || value_type.variant_type != Variant::NIL) {
						ret.set_typed(key_type, value_type);
					}

					RETURN_VALUE_IF_MSG(in_depth > Variant::MAX_RECURSION_DEPTH, ret, "Variant is too deep. Bailing.");

					for (int i = 0; i < args.size() / 2; i++) {
						ret[_to_native(args[i * 2 + 0], in_allow_objects, in_depth + 1)] = _to_native(args[i * 2 + 1], in_allow_objects, in_depth + 1);
					}

					return ret;
				} break;

				case Variant::ARRAY: {
					LOAD_ARGS();

					ContainerType elem_type;
					if (!_decode_container_type(dict, ELEM_TYPE, elem_type, in_allow_objects)) {
						return Variant();
					}

					Array ret;

					if (elem_type.variant_type != Variant::NIL) {
						ret.set_typed(elem_type);
					}

					RETURN_VALUE_IF_MSG(in_depth > Variant::MAX_RECURSION_DEPTH, ret, "Variant is too deep. Bailing.");

					ret.resize(args.size());
					for (int i = 0; i < args.size(); i++) {
						ret[i] = _to_native(args[i], in_allow_objects, in_depth + 1);
					}

					return ret;
				} break;

				case Variant::PACKED_BYTE_ARRAY: {
					LOAD_ARGS();

					PackedByteArray arr;
					arr.resize(args.size());
					for (int i = 0; i < arr.size(); i++) {
						arr.write[i] = args[i];
					}

					return arr;
				} break;
				case Variant::PACKED_INT32_ARRAY: {
					LOAD_ARGS();

					PackedInt32Array arr;
					arr.resize(args.size());
					for (int i = 0; i < arr.size(); i++) {
						arr.write[i] = args[i];
					}

					return arr;
				} break;
				case Variant::PACKED_INT64_ARRAY: {
					LOAD_ARGS();

					PackedInt64Array arr;
					arr.resize(args.size());
					for (int i = 0; i < arr.size(); i++) {
						arr.write[i] = args[i];
					}

					return arr;
				} break;
				case Variant::PACKED_FLOAT32_ARRAY: {
					LOAD_ARGS();

					PackedFloat32Array arr;
					arr.resize(args.size());
					for (int i = 0; i < arr.size(); i++) {
						arr.write[i] = args[i];
					}

					return arr;
				} break;
				case Variant::PACKED_FLOAT64_ARRAY: {
					LOAD_ARGS();

					PackedFloat64Array arr;
					arr.resize(args.size());
					for (int i = 0; i < arr.size(); i++) {
						arr.write[i] = args[i];
					}

					return arr;
				} break;
				case Variant::PACKED_STRING_ARRAY: {
					LOAD_ARGS();

					PackedStringArray arr;
					arr.resize(args.size());
					for (int i = 0; i < arr.size(); i++) {
						arr.write[i] = args[i];
					}

					return arr;
				} break;
				case Variant::PACKED_VECTOR2_ARRAY: {
					LOAD_ARGS_CHECK_FACTOR(2);

					PackedVector2Array arr;
					arr.resize(args.size() / 2);
					for (int i = 0; i < arr.size(); i++) {
						arr.write[i] = Vector2(args[i * 2 + 0], args[i * 2 + 1]);
					}

					return arr;
				} break;
				case Variant::PACKED_VECTOR3_ARRAY: {
					LOAD_ARGS_CHECK_FACTOR(3);

					PackedVector3Array arr;
					arr.resize(args.size() / 3);
					for (int i = 0; i < arr.size(); i++) {
						arr.write[i] = Vector3(args[i * 3 + 0], args[i * 3 + 1], args[i * 3 + 2]);
					}

					return arr;
				} break;
				case Variant::PACKED_COLOR_ARRAY: {
					LOAD_ARGS_CHECK_FACTOR(4);

					PackedColorArray arr;
					arr.resize(args.size() / 4);
					for (int i = 0; i < arr.size(); i++) {
						arr.write[i] = Color(args[i * 4 + 0], args[i * 4 + 1], args[i * 4 + 2], args[i * 4 + 3]);
					}

					return arr;
				} break;
				case Variant::PACKED_VECTOR4_ARRAY: {
					LOAD_ARGS_CHECK_FACTOR(4);

					PackedVector4Array arr;
					arr.resize(args.size() / 4);
					for (int i = 0; i < arr.size(); i++) {
						arr.write[i] = Vector4(args[i * 4 + 0], args[i * 4 + 1], args[i * 4 + 2], args[i * 4 + 3]);
					}

					return arr;
				} break;

				case Variant::VARIANT_MAX: {
					// Nothing to do.
				} break;
			}

#undef LOAD_ARGS
#undef LOAD_ARGS_CHECK_SIZE
#undef LOAD_ARGS_CHECK_FACTOR

			if (ClassRegistry::class_exists(dict[TYPE])) {
				RETURN_VALUE_IF(!in_allow_objects, Variant());

				RETURN_VALUE_IF_MSG(in_depth > Variant::MAX_RECURSION_DEPTH, Variant(), "Variant is too deep. Bailing.");

				RETURN_VALUE_IF(!dict.has(PROPS), Variant());
				const Array props = dict[PROPS];
				RETURN_VALUE_IF(props.size() % 2 != 0, Variant());

				RETURN_VALUE_IF(!ClassRegistry::can_instantiate(dict[TYPE]), Variant());

				Object *obj = ClassRegistry::instantiate(dict[TYPE]);
				RETURN_VALUE_IF_NULL(obj, Variant());

				// Avoid premature free `RefCounted`. This must be done before properties are initialized,
				// since script functions (setters, implicit initializer) may be called. See GH-68666.
				Variant variant;
				if (Object::cast_to<RefCounted>(obj)) {
					const Ref<RefCounted> ref = Ref<RefCounted>(Object::cast_to<RefCounted>(obj));
					variant = ref;
				} else {
					variant = obj;
				}

				for (int i = 0; i < props.size() / 2; i++) {
					const StringName name = props[i * 2 + 0];
					const Variant value = _to_native(props[i * 2 + 1], in_allow_objects, in_depth + 1);

					if (name == CoreStringName(script) && value.get_type() != Variant::NIL) {
						const String path = value;
						RETURN_VALUE_IF_MSG(path.is_empty() || !path.begins_with("res://") || !ResourceLoader::exists(path, "Script"),
								Variant(),
								vformat(R"(Invalid script path "%s".)", path));

						const Ref<Script> script = ResourceLoader::load(path, "Script");
						RETURN_VALUE_IF_MSG(script.is_null(), Variant(), vformat(R"(Can't load script at path "%s".)", path));

						obj->set_script(script);
					} else {
						obj->set(name, value);
					}
				}

				return variant;
			}

			RETURN_VALUE_AFTER_ERROR_MSG(Variant(), vformat(R"(Invalid type "%s".)", dict[TYPE]));
		} break;

		case Variant::ARRAY: {
			RETURN_VALUE_IF_MSG(in_depth > Variant::MAX_RECURSION_DEPTH, Array(), "Variant is too deep. Bailing.");

			const Array arr = in_json;

			Array ret;
			ret.resize(arr.size());
			for (int i = 0; i < arr.size(); i++) {
				ret[i] = _to_native(arr[i], in_allow_objects, in_depth + 1);
			}

			return ret;
		} break;

		default: {
			// Nothing to do.
		} break;
	}

	RETURN_VALUE_AFTER_ERROR_MSG(Variant(), vformat(R"(Variant type "%s" is not JSON-compliant.)", Variant::get_type_name(in_json.get_type())));
}

#undef TYPE
#undef ELEM_TYPE
#undef KEY_TYPE
#undef VALUE_TYPE
#undef ARGS
#undef PROPS
