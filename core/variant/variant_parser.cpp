/**************************************************************************/
/*  variant_parser.cpp                                                    */

#include "variant_parser.h"

#include "core/crypto/crypto_core.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_uid.h"
#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "core/string/string_buffer.h"
#include "core/variant/container_type_validate.h"

char32_t VariantParser::Stream::get_char() {
	// is within buffer?
	if (readahead_pointer < readahead_filled) {
		return readahead_buffer[readahead_pointer++];
	}

	// attempt to readahead
	readahead_filled = _read_buffer(readahead_buffer, readahead_enabled ? READAHEAD_SIZE : 1);
	if (readahead_filled) {
		readahead_pointer = 0;
	} else {
		// EOF
		readahead_pointer = 1;
		eof = true;
		return 0;
	}
	return get_char();
}

bool VariantParser::Stream::is_eof() const {
	if (readahead_enabled) {
		return eof;
	}
	return _is_eof();
}

bool VariantParser::StreamFile::is_utf8() const {
	return true;
}

bool VariantParser::StreamFile::_is_eof() const {
	return f->eof_reached();
}

uint32_t VariantParser::StreamFile::_read_buffer(char32_t *in_buffer_arg, uint32_t in_num_chars) {
	// The buffer is assumed to include at least one character (for null terminator)
	RETURN_VALUE_IF(!in_num_chars, 0);

	uint8_t *temp = (uint8_t *)alloca(in_num_chars);
	uint64_t num_read = f->get_buffer(temp, in_num_chars);
	RETURN_VALUE_IF(num_read == UINT64_MAX, 0);

	// translate to wchar
	for (uint32_t n = 0; n < num_read; n++) {
		in_buffer_arg[n] = temp[n];
	}

	// could be less than in_num_chars, or zero
	return num_read;
}

bool VariantParser::StreamString::is_utf8() const {
	return false;
}

bool VariantParser::StreamString::_is_eof() const {
	return pos > s.length();
}

uint32_t VariantParser::StreamString::_read_buffer(char32_t *in_buffer_arg, uint32_t in_num_chars) {
	// The buffer is assumed to include at least one character (for null terminator)
	RETURN_VALUE_IF(!in_num_chars, 0);
	RETURN_VALUE_IF_NULL(in_buffer_arg, 0);

	int available = MAX(s.length() - pos, 0);
	if (available >= (int)in_num_chars) {
		const char32_t *src = s.ptr();
		src += pos;
		memcpy(in_buffer_arg, src, in_num_chars * sizeof(char32_t));
		pos += in_num_chars;

		return in_num_chars;
	}

	// going to reach EOF
	if (available) {
		const char32_t *src = s.ptr();
		src += pos;
		memcpy(in_buffer_arg, src, available * sizeof(char32_t));
		pos += available;
	}

	// add a zero
	in_buffer_arg[available] = 0;

	return available;
}

/////////////////////////////////////////////////////////////////////////////////////////////////

const char *VariantParser::tk_name[TK_MAX] = {
	"'{'",
	"'}'",
	"'['",
	"']'",
	"'('",
	"')'",
	"identifier",
	"string",
	"string_name",
	"number",
	"color",
	"':'",
	"','",
	"'.'",
	"'='",
	"EOF",
	"ERROR"
};

static double stor_fix(const String &in_str) {
	if (in_str == "inf") {
		return Math::INF;
	} else if (in_str == "-inf" || in_str == "inf_neg") {
		// inf_neg kept for compatibility.
		return -Math::INF;
	} else if (in_str == "nan") {
		return Math::NaN;
	}
	return -1;
}

Error VariantParser::get_token(Stream *in_stream, Token &out_token_arg, int &out_line_arg, String &out_err_str) {
	bool string_name = false;

	while (true) {
		char32_t cchar;
		if (in_stream->saved) {
			cchar = in_stream->saved;
			in_stream->saved = 0;
		} else {
			cchar = in_stream->get_char();
			if (in_stream->is_eof()) {
				out_token_arg.type = TK_EOF;
				return OK;
			}
		}

		switch (cchar) {
			case '\n': {
				out_line_arg++;
				break;
			}
			case 0: {
				out_token_arg.type = TK_EOF;
				return OK;
			} break;
			case '{': {
				out_token_arg.type = TK_CURLY_BRACKET_OPEN;
				return OK;
			}
			case '}': {
				out_token_arg.type = TK_CURLY_BRACKET_CLOSE;
				return OK;
			}
			case '[': {
				out_token_arg.type = TK_BRACKET_OPEN;
				return OK;
			}
			case ']': {
				out_token_arg.type = TK_BRACKET_CLOSE;
				return OK;
			}
			case '(': {
				out_token_arg.type = TK_PARENTHESIS_OPEN;
				return OK;
			}
			case ')': {
				out_token_arg.type = TK_PARENTHESIS_CLOSE;
				return OK;
			}
			case ':': {
				out_token_arg.type = TK_COLON;
				return OK;
			}
			case ';': {
				while (true) {
					char32_t ch = in_stream->get_char();
					if (in_stream->is_eof()) {
						out_token_arg.type = TK_EOF;
						return OK;
					}
					if (ch == '\n') {
						out_line_arg++;
						break;
					}
				}

				break;
			}
			case ',': {
				out_token_arg.type = TK_COMMA;
				return OK;
			}
			case '.': {
				out_token_arg.type = TK_PERIOD;
				return OK;
			}
			case '=': {
				out_token_arg.type = TK_EQUAL;
				return OK;
			}
			case '#': {
				StringBuffer<> color_str;
				color_str += '#';
				while (true) {
					char32_t ch = in_stream->get_char();
					if (in_stream->is_eof()) {
						out_token_arg.type = TK_EOF;
						return OK;
					} else if (is_hex_digit(ch)) {
						color_str += ch;

					} else {
						in_stream->saved = ch;
						break;
					}
				}

				out_token_arg.value = Color::html(color_str.as_string());
				out_token_arg.type = TK_COLOR;
				return OK;
			}
			case '&': { // StringName.
				cchar = in_stream->get_char();
				if (cchar != '"') {
					out_err_str = "Expected '\"' after '&'";
					out_token_arg.type = TK_ERROR;
					return ERR_PARSE_ERROR;
				}

				string_name = true;
				[[fallthrough]];
			}
			case '"': {
				String str;
				char32_t prev = 0;
				while (true) {
					char32_t ch = in_stream->get_char();

					if (ch == 0) {
						out_err_str = "Unterminated string";
						out_token_arg.type = TK_ERROR;
						return ERR_PARSE_ERROR;
					} else if (ch == '"') {
						break;
					} else if (ch == '\\') {
						//escaped characters...
						char32_t next = in_stream->get_char();
						if (next == 0) {
							out_err_str = "Unterminated string";
							out_token_arg.type = TK_ERROR;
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
							case 'U':
							case 'u': {
								// Hexadecimal sequence.
								int hex_len = (next == 'U') ? 6 : 4;
								for (int j = 0; j < hex_len; j++) {
									char32_t c = in_stream->get_char();

									if (c == 0) {
										out_err_str = "Unterminated string";
										out_token_arg.type = TK_ERROR;
										return ERR_PARSE_ERROR;
									}
									if (!is_hex_digit(c)) {
										out_err_str = "Malformed hex constant in string";
										out_token_arg.type = TK_ERROR;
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

							} break;
							default: {
								res = next;
							} break;
						}

						// Parse UTF-16 pair.
						if ((res & 0xfffffc00) == 0xd800) {
							if (prev == 0) {
								prev = res;
								continue;
							} else {
								out_err_str = "Invalid UTF-16 sequence in string, unpaired lead surrogate";
								out_token_arg.type = TK_ERROR;
								return ERR_PARSE_ERROR;
							}
						} else if ((res & 0xfffffc00) == 0xdc00) {
							if (prev == 0) {
								out_err_str = "Invalid UTF-16 sequence in string, unpaired trail surrogate";
								out_token_arg.type = TK_ERROR;
								return ERR_PARSE_ERROR;
							} else {
								res = (prev << 10UL) + res - ((0xd800 << 10UL) + 0xdc00 - 0x10000);
								prev = 0;
							}
						}
						if (prev != 0) {
							out_err_str = "Invalid UTF-16 sequence in string, unpaired lead surrogate";
							out_token_arg.type = TK_ERROR;
							return ERR_PARSE_ERROR;
						}
						str += res;
					} else {
						if (prev != 0) {
							out_err_str = "Invalid UTF-16 sequence in string, unpaired lead surrogate";
							out_token_arg.type = TK_ERROR;
							return ERR_PARSE_ERROR;
						}
						if (ch == '\n') {
							out_line_arg++;
						}
						str += ch;
					}
				}
				if (prev != 0) {
					out_err_str = "Invalid UTF-16 sequence in string, unpaired lead surrogate";
					out_token_arg.type = TK_ERROR;
					return ERR_PARSE_ERROR;
				}

				if (in_stream->is_utf8()) {
					// Re-interpret the string we built as ascii.
					CharString string_as_ascii = str.ascii(true);
					str.clear();
					str.append_utf8(string_as_ascii);
				}
				if (string_name) {
					out_token_arg.type = TK_STRING_NAME;
					out_token_arg.value = StringName(str);
				} else {
					out_token_arg.type = TK_STRING;
					out_token_arg.value = str;
				}
				return OK;

			} break;
			default: {
				if (cchar <= 32) {
					break;
				}
				StringBuffer<> token_text;
				if (cchar == '-') {
					token_text += '-';
					cchar = in_stream->get_char();
				}
				if (cchar >= '0' && cchar <= '9') {
					//a number
#define READING_SIGN 0
#define READING_INT 1
#define READING_DEC 2
#define READING_EXP 3
#define READING_DONE 4
					int reading = READING_INT;

					char32_t c = cchar;
					bool exp_sign = false;
					bool exp_beg = false;
					bool is_float = false;

					while (true) {
						switch (reading) {
							case READING_INT: {
								if (is_digit(c)) {
									//pass
								} else if (c == '.') {
									reading = READING_DEC;
									is_float = true;
								} else if (c == 'e' || c == 'E') {
									reading = READING_EXP;
									is_float = true;
								} else {
									reading = READING_DONE;
								}

							} break;
							case READING_DEC: {
								if (is_digit(c)) {
								} else if (c == 'e' || c == 'E') {
									reading = READING_EXP;
								} else {
									reading = READING_DONE;
								}

							} break;
							case READING_EXP: {
								if (is_digit(c)) {
									exp_beg = true;

								} else if ((c == '-' || c == '+') && !exp_sign && !exp_beg) {
									exp_sign = true;

								} else {
									reading = READING_DONE;
								}
							} break;
						}

						if (reading == READING_DONE) {
							break;
						}
						token_text += c;
						c = in_stream->get_char();
					}

					in_stream->saved = c;

					out_token_arg.type = TK_NUMBER;

					if (is_float) {
						out_token_arg.value = token_text.as_double();
					} else {
						out_token_arg.value = token_text.as_int();
					}
					return OK;
				} else if (is_ascii_alphabet_char(cchar) || is_underscore(cchar)) {
					bool first = true;

					while (is_ascii_alphabet_char(cchar) || is_underscore(cchar) || (!first && is_digit(cchar))) {
						token_text += cchar;
						cchar = in_stream->get_char();
						first = false;
					}

					in_stream->saved = cchar;

					out_token_arg.type = TK_IDENTIFIER;
					out_token_arg.value = token_text.as_string();
					return OK;
				} else {
					out_err_str = "Unexpected character";
					out_token_arg.type = TK_ERROR;
					return ERR_PARSE_ERROR;
				}
			}
		}
	}

	out_err_str = "Unknown error getting token";
	out_token_arg.type = TK_ERROR;
	return ERR_PARSE_ERROR;
}

Error VariantParser::_parse_enginecfg(Stream *in_stream, Vector<String> &out_strings, int &out_line_arg, String &out_err_str) {
	Token token;
	get_token(in_stream, token, out_line_arg, out_err_str);
	if (token.type != TK_PARENTHESIS_OPEN) {
		out_err_str = "Expected '(' in old-style project.orblit construct";
		return ERR_PARSE_ERROR;
	}

	String accum;

	while (true) {
		char32_t c = in_stream->get_char();

		if (in_stream->is_eof()) {
			out_err_str = "Unexpected EOF while parsing old-style project.orblit construct";
			return ERR_PARSE_ERROR;
		}

		if (c == ',') {
			out_strings.push_back(accum.strip_edges());
			accum = String();
		} else if (c == ')') {
			out_strings.push_back(accum.strip_edges());
			return OK;
		} else if (c == '\n') {
			out_line_arg++;
		}
	}
}

template <typename T>
Error VariantParser::_parse_construct(Stream *in_stream, Vector<T> &out_construct, int &out_line_arg, String &out_err_str) {
	Token token;
	get_token(in_stream, token, out_line_arg, out_err_str);
	if (token.type != TK_PARENTHESIS_OPEN) {
		out_err_str = "Expected '(' in constructor";
		return ERR_PARSE_ERROR;
	}

	bool first = true;
	while (true) {
		if (!first) {
			get_token(in_stream, token, out_line_arg, out_err_str);
			if (token.type == TK_COMMA) {
				//do none
			} else if (token.type == TK_PARENTHESIS_CLOSE) {
				break;
			} else {
				out_err_str = "Expected ',' or ')' in constructor";
				return ERR_PARSE_ERROR;
			}
		}
		get_token(in_stream, token, out_line_arg, out_err_str);

		if (first && token.type == TK_PARENTHESIS_CLOSE) {
			break;
		} else if (token.type != TK_NUMBER) {
			bool valid = false;
			if (token.type == TK_IDENTIFIER) {
				double real = stor_fix(token.value);
				if (real != -1) {
					token.type = TK_NUMBER;
					token.value = real;
					valid = true;
				}
			}
			if (!valid) {
				out_err_str = "Expected float in constructor";
				return ERR_PARSE_ERROR;
			}
		}

		out_construct.push_back(token.value);
		first = false;
	}

	return OK;
}

Error VariantParser::_parse_byte_array(Stream *in_stream, Vector<uint8_t> &out_construct, int &out_line_arg, String &out_err_str) {
	Token token;
	get_token(in_stream, token, out_line_arg, out_err_str);
	if (token.type != TK_PARENTHESIS_OPEN) {
		out_err_str = "Expected '(' in constructor";
		return ERR_PARSE_ERROR;
	}

	get_token(in_stream, token, out_line_arg, out_err_str);
	if (token.type == TK_STRING) {
		// Base64 encoded array.
		String base64_encoded_string = token.value;
		int strlen = base64_encoded_string.length();
		CharString cstr = base64_encoded_string.ascii();

		size_t arr_len = 0;
		out_construct.resize(strlen / 4 * 3 + 1);
		uint8_t *w = out_construct.ptrw();
		Error err = CryptoCore::b64_decode(&w[0], out_construct.size(), &arr_len, (unsigned char *)cstr.get_data(), strlen);
		if (err) {
			out_err_str = "Invalid base64-encoded string";
			return ERR_PARSE_ERROR;
		}
		out_construct.resize(arr_len);

		get_token(in_stream, token, out_line_arg, out_err_str);
		if (token.type != TK_PARENTHESIS_CLOSE) {
			out_err_str = "Expected ')' in constructor";
			return ERR_PARSE_ERROR;
		}

	} else if (token.type == TK_NUMBER || token.type == TK_IDENTIFIER) {
		// Individual elements.
		while (true) {
			if (token.type != TK_NUMBER) {
				bool valid = false;
				if (token.type == TK_IDENTIFIER) {
					double real = stor_fix(token.value);
					if (real != -1) {
						token.type = TK_NUMBER;
						token.value = real;
						valid = true;
					}
				}
				if (!valid) {
					out_err_str = "Expected number in constructor";
					return ERR_PARSE_ERROR;
				}
			}

			out_construct.push_back(token.value);

			get_token(in_stream, token, out_line_arg, out_err_str);

			if (token.type == TK_COMMA) {
				//do none
			} else if (token.type == TK_PARENTHESIS_CLOSE) {
				break;
			} else {
				out_err_str = "Expected ',' or ')' in constructor";
				return ERR_PARSE_ERROR;
			}

			get_token(in_stream, token, out_line_arg, out_err_str);
		}
	} else if (token.type == TK_PARENTHESIS_CLOSE) {
		// Empty array.
		return OK;
	} else {
		out_err_str = "Expected base64 string, or list of numbers in constructor";
		return ERR_PARSE_ERROR;
	}

	return OK;
}

Error VariantParser::parse_value(Token &out_token_arg, Variant &out_value_arg, Stream *in_stream, int &out_line_arg, String &out_err_str, ResourceParser *in_res_parser) {
	if (out_token_arg.type == TK_CURLY_BRACKET_OPEN) {
		Dictionary d;
		RETURN_IF_ERROR(_parse_dictionary(d, in_stream, out_line_arg, out_err_str, in_res_parser));
		out_value_arg = d;
		return OK;
	} else if (out_token_arg.type == TK_BRACKET_OPEN) {
		Array a;
		RETURN_IF_ERROR(_parse_array(a, in_stream, out_line_arg, out_err_str, in_res_parser));
		out_value_arg = a;
		return OK;
	} else if (out_token_arg.type == TK_IDENTIFIER) {
		String id = out_token_arg.value;
		if (id == "true") {
			out_value_arg = true;
		} else if (id == "false") {
			out_value_arg = false;
		} else if (id == "null" || id == "nil") {
			out_value_arg = Variant();
		} else if (id == "inf") {
			out_value_arg = Math::INF;
		} else if (id == "-inf" || id == "inf_neg") {
			// inf_neg kept for compatibility.
			out_value_arg = -Math::INF;
		} else if (id == "nan") {
			out_value_arg = Math::NaN;
		} else if (id == "Vector2") {
			Vector<real_t> args;
			RETURN_IF_ERROR(_parse_construct<real_t>(in_stream, args, out_line_arg, out_err_str));

			if (args.size() != 2) {
				out_err_str = "Expected 2 arguments for constructor";
				return ERR_PARSE_ERROR;
			}

			out_value_arg = Vector2(args[0], args[1]);
		} else if (id == "Vector2i") {
			Vector<int32_t> args;
			RETURN_IF_ERROR(_parse_construct<int32_t>(in_stream, args, out_line_arg, out_err_str));

			if (args.size() != 2) {
				out_err_str = "Expected 2 arguments for constructor";
				return ERR_PARSE_ERROR;
			}

			out_value_arg = Vector2i(args[0], args[1]);
		} else if (id == "Rect2") {
			Vector<real_t> args;
			RETURN_IF_ERROR(_parse_construct<real_t>(in_stream, args, out_line_arg, out_err_str));

			if (args.size() != 4) {
				out_err_str = "Expected 4 arguments for constructor";
				return ERR_PARSE_ERROR;
			}

			out_value_arg = Rect2(args[0], args[1], args[2], args[3]);
		} else if (id == "Rect2i") {
			Vector<int32_t> args;
			RETURN_IF_ERROR(_parse_construct<int32_t>(in_stream, args, out_line_arg, out_err_str));

			if (args.size() != 4) {
				out_err_str = "Expected 4 arguments for constructor";
				return ERR_PARSE_ERROR;
			}

			out_value_arg = Rect2i(args[0], args[1], args[2], args[3]);
		} else if (id == "Vector3") {
			Vector<real_t> args;
			RETURN_IF_ERROR(_parse_construct<real_t>(in_stream, args, out_line_arg, out_err_str));

			if (args.size() != 3) {
				out_err_str = "Expected 3 arguments for constructor";
				return ERR_PARSE_ERROR;
			}

			out_value_arg = Vector3(args[0], args[1], args[2]);
		} else if (id == "Vector3i") {
			Vector<int32_t> args;
			RETURN_IF_ERROR(_parse_construct<int32_t>(in_stream, args, out_line_arg, out_err_str));

			if (args.size() != 3) {
				out_err_str = "Expected 3 arguments for constructor";
				return ERR_PARSE_ERROR;
			}

			out_value_arg = Vector3i(args[0], args[1], args[2]);
		} else if (id == "Vector4") {
			Vector<real_t> args;
			RETURN_IF_ERROR(_parse_construct<real_t>(in_stream, args, out_line_arg, out_err_str));

			if (args.size() != 4) {
				out_err_str = "Expected 4 arguments for constructor";
				return ERR_PARSE_ERROR;
			}

			out_value_arg = Vector4(args[0], args[1], args[2], args[3]);
		} else if (id == "Vector4i") {
			Vector<int32_t> args;
			RETURN_IF_ERROR(_parse_construct<int32_t>(in_stream, args, out_line_arg, out_err_str));

			if (args.size() != 4) {
				out_err_str = "Expected 4 arguments for constructor";
				return ERR_PARSE_ERROR;
			}

			out_value_arg = Vector4i(args[0], args[1], args[2], args[3]);
		} else if (id == "Transform2D" || id == "Matrix32") { //compatibility
			Vector<real_t> args;
			RETURN_IF_ERROR(_parse_construct<real_t>(in_stream, args, out_line_arg, out_err_str));

			if (args.size() != 6) {
				out_err_str = "Expected 6 arguments for constructor";
				return ERR_PARSE_ERROR;
			}

			Transform2D m;
			m[0] = Vector2(args[0], args[1]);
			m[1] = Vector2(args[2], args[3]);
			m[2] = Vector2(args[4], args[5]);
			out_value_arg = m;
		} else if (id == "Plane") {
			Vector<real_t> args;
			RETURN_IF_ERROR(_parse_construct<real_t>(in_stream, args, out_line_arg, out_err_str));

			if (args.size() != 4) {
				out_err_str = "Expected 4 arguments for constructor";
				return ERR_PARSE_ERROR;
			}

			out_value_arg = Plane(args[0], args[1], args[2], args[3]);
		} else if (id == "Quaternion" || id == "Quat") { // "Quat" kept for compatibility
			Vector<real_t> args;
			RETURN_IF_ERROR(_parse_construct<real_t>(in_stream, args, out_line_arg, out_err_str));

			if (args.size() != 4) {
				out_err_str = "Expected 4 arguments for constructor";
				return ERR_PARSE_ERROR;
			}

			out_value_arg = Quaternion(args[0], args[1], args[2], args[3]);
		} else if (id == "AABB" || id == "Rect3") {
			Vector<real_t> args;
			RETURN_IF_ERROR(_parse_construct<real_t>(in_stream, args, out_line_arg, out_err_str));

			if (args.size() != 6) {
				out_err_str = "Expected 6 arguments for constructor";
				return ERR_PARSE_ERROR;
			}

			out_value_arg = AABB(Vector3(args[0], args[1], args[2]), Vector3(args[3], args[4], args[5]));
		} else if (id == "Basis" || id == "Matrix3") { //compatibility
			Vector<real_t> args;
			RETURN_IF_ERROR(_parse_construct<real_t>(in_stream, args, out_line_arg, out_err_str));

			if (args.size() != 9) {
				out_err_str = "Expected 9 arguments for constructor";
				return ERR_PARSE_ERROR;
			}

			out_value_arg = Basis(args[0], args[1], args[2], args[3], args[4], args[5], args[6], args[7], args[8]);
		} else if (id == "Transform3D" || id == "Transform") { // "Transform" kept for compatibility with Orblit <4.
			Vector<real_t> args;
			RETURN_IF_ERROR(_parse_construct<real_t>(in_stream, args, out_line_arg, out_err_str));

			if (args.size() != 12) {
				out_err_str = "Expected 12 arguments for constructor";
				return ERR_PARSE_ERROR;
			}

			out_value_arg = Transform3D(Basis(args[0], args[1], args[2], args[3], args[4], args[5], args[6], args[7], args[8]), Vector3(args[9], args[10], args[11]));
		} else if (id == "Projection") { // "Transform" kept for compatibility with Orblit <4.
			Vector<real_t> args;
			RETURN_IF_ERROR(_parse_construct<real_t>(in_stream, args, out_line_arg, out_err_str));

			if (args.size() != 16) {
				out_err_str = "Expected 16 arguments for constructor";
				return ERR_PARSE_ERROR;
			}

			out_value_arg = Projection(Vector4(args[0], args[1], args[2], args[3]), Vector4(args[4], args[5], args[6], args[7]), Vector4(args[8], args[9], args[10], args[11]), Vector4(args[12], args[13], args[14], args[15]));
		} else if (id == "Color") {
			Vector<float> args;
			RETURN_IF_ERROR(_parse_construct<float>(in_stream, args, out_line_arg, out_err_str));

			if (args.size() != 4) {
				out_err_str = "Expected 4 arguments for constructor";
				return ERR_PARSE_ERROR;
			}

			out_value_arg = Color(args[0], args[1], args[2], args[3]);
		} else if (id == "EntityPath") {
			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
			if (out_token_arg.type != TK_PARENTHESIS_OPEN) {
				out_err_str = "Expected '('";
				return ERR_PARSE_ERROR;
			}

			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
			if (out_token_arg.type != TK_STRING) {
				out_err_str = "Expected string as argument for EntityPath()";
				return ERR_PARSE_ERROR;
			}

			out_value_arg = EntityPath(String(out_token_arg.value));

			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
			if (out_token_arg.type != TK_PARENTHESIS_CLOSE) {
				out_err_str = "Expected ')'";
				return ERR_PARSE_ERROR;
			}
		} else if (id == "RID") {
			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
			if (out_token_arg.type != TK_PARENTHESIS_OPEN) {
				out_err_str = "Expected '('";
				return ERR_PARSE_ERROR;
			}

			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
			// Permit empty RID.
			if (out_token_arg.type == TK_PARENTHESIS_CLOSE) {
				out_value_arg = RID();
				return OK;
			} else if (out_token_arg.type != TK_NUMBER) {
				out_err_str = "Expected number as argument or ')'";
				return ERR_PARSE_ERROR;
			}

			out_value_arg = RID::from_uint64(out_token_arg.value);

			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
			if (out_token_arg.type != TK_PARENTHESIS_CLOSE) {
				out_err_str = "Expected ')'";
				return ERR_PARSE_ERROR;
			}
		} else if (id == "Signal") {
			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
			if (out_token_arg.type != TK_PARENTHESIS_OPEN) {
				out_err_str = "Expected '('";
				return ERR_PARSE_ERROR;
			}

			// Load as empty.
			out_value_arg = Signal();

			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
			if (out_token_arg.type != TK_PARENTHESIS_CLOSE) {
				out_err_str = "Expected ')'";
				return ERR_PARSE_ERROR;
			}
		} else if (id == "Callable") {
			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
			if (out_token_arg.type != TK_PARENTHESIS_OPEN) {
				out_err_str = "Expected '('";
				return ERR_PARSE_ERROR;
			}

			// Load as empty.
			out_value_arg = Callable();

			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
			if (out_token_arg.type != TK_PARENTHESIS_CLOSE) {
				out_err_str = "Expected ')'";
				return ERR_PARSE_ERROR;
			}
		} else if (id == "Object") {
			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
			if (out_token_arg.type != TK_PARENTHESIS_OPEN) {
				out_err_str = "Expected '('";
				return ERR_PARSE_ERROR;
			}

			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);

			if (out_token_arg.type != TK_IDENTIFIER) {
				out_err_str = "Expected identifier with type of object";
				return ERR_PARSE_ERROR;
			}

			String type = out_token_arg.value;

			Object *obj = ClassRegistry::instantiate(type);

			if (!obj) {
				out_err_str = vformat("Can't instantiate Object() of type '%s'", type);
				return ERR_PARSE_ERROR;
			}

			Ref<RefCounted> ref = Ref<RefCounted>(Object::cast_to<RefCounted>(obj));

			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
			if (out_token_arg.type != TK_COMMA) {
				out_err_str = "Expected ',' after object type";
				return ERR_PARSE_ERROR;
			}

			bool at_key = true;
			String key;
			bool need_comma = false;

			while (true) {
				if (in_stream->is_eof()) {
					out_err_str = "Unexpected EOF while parsing Object()";
					return ERR_FILE_CORRUPT;
				}

				if (at_key) {
					RETURN_IF_ERROR(get_token(in_stream, out_token_arg, out_line_arg, out_err_str));

					if (out_token_arg.type == TK_PARENTHESIS_CLOSE) {
						out_value_arg = ref.is_valid() ? Variant(ref) : Variant(obj);
						return OK;
					}

					if (need_comma) {
						if (out_token_arg.type != TK_COMMA) {
							out_err_str = "Expected '}' or ','";
							return ERR_PARSE_ERROR;
						} else {
							need_comma = false;
							continue;
						}
					}

					if (out_token_arg.type != TK_STRING) {
						out_err_str = "Expected property name as string";
						return ERR_PARSE_ERROR;
					}

					key = out_token_arg.value;

					RETURN_IF_ERROR(get_token(in_stream, out_token_arg, out_line_arg, out_err_str));
					if (out_token_arg.type != TK_COLON) {
						out_err_str = "Expected ':'";
						return ERR_PARSE_ERROR;
					}
					at_key = false;
				} else {
					RETURN_IF_ERROR(get_token(in_stream, out_token_arg, out_line_arg, out_err_str));

					Variant v;
					RETURN_IF_ERROR(parse_value(out_token_arg, v, in_stream, out_line_arg, out_err_str, in_res_parser));
					obj->set(key, v);
					need_comma = true;
					at_key = true;
				}
			}
		} else if (id == "Resource" || id == "SubResource" || id == "ExtResource") {
			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
			if (out_token_arg.type != TK_PARENTHESIS_OPEN) {
				out_err_str = "Expected '('";
				return ERR_PARSE_ERROR;
			}

			if (in_res_parser && id == "Resource" && in_res_parser->func) {
				Ref<Resource> res;
				RETURN_IF_ERROR(in_res_parser->func(in_res_parser->userdata, in_stream, res, out_line_arg, out_err_str));

				out_value_arg = res;
			} else if (in_res_parser && id == "ExtResource" && in_res_parser->ext_func) {
				Ref<Resource> res;
				Error err = in_res_parser->ext_func(in_res_parser->userdata, in_stream, res, out_line_arg, out_err_str);
				if (err) {
					// If the file is missing, the error can be ignored.
					if (err != ERR_FILE_NOT_FOUND && err != ERR_CANT_OPEN && err != ERR_FILE_CANT_OPEN) {
						return err;
					}
				}

				out_value_arg = res;
			} else if (in_res_parser && id == "SubResource" && in_res_parser->sub_func) {
				Ref<Resource> res;
				RETURN_IF_ERROR(in_res_parser->sub_func(in_res_parser->userdata, in_stream, res, out_line_arg, out_err_str));

				out_value_arg = res;
			} else {
				get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
				if (out_token_arg.type == TK_STRING) {
					String path = out_token_arg.value;
					String uid_string;

					get_token(in_stream, out_token_arg, out_line_arg, out_err_str);

					if (path.begins_with("uid://")) {
						uid_string = path;
						path = "";
					}
					if (out_token_arg.type == TK_COMMA) {
						get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
						if (out_token_arg.type != TK_STRING) {
							out_err_str = "Expected string in Resource reference";
							return ERR_PARSE_ERROR;
						}
						String extra_path = out_token_arg.value;
						if (extra_path.begins_with("uid://")) {
							if (!uid_string.is_empty()) {
								out_err_str = "Two uid:// paths in one Resource reference";
								return ERR_PARSE_ERROR;
							}
							uid_string = extra_path;
						} else {
							if (!path.is_empty()) {
								out_err_str = "Two non-uid paths in one Resource reference";
								return ERR_PARSE_ERROR;
							}
							path = extra_path;
						}
						get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
					}

					Ref<Resource> res;
					if (!uid_string.is_empty()) {
						ResourceUID::ID uid = ResourceUID::get_singleton()->text_to_id(uid_string);
						if (uid != ResourceUID::INVALID_ID && ResourceUID::get_singleton()->has_id(uid)) {
							const String id_path = ResourceUID::get_singleton()->get_id_path(uid);
							if (!id_path.is_empty()) {
								res = ResourceLoader::load(id_path);
							}
						}
					}
					if (res.is_null() && !path.is_empty()) {
						res = ResourceLoader::load(path);
					}
					if (res.is_null()) {
						out_err_str = "Can't load resource at path: " + path + " with uid: " + uid_string;
						return ERR_PARSE_ERROR;
					}

					if (out_token_arg.type != TK_PARENTHESIS_CLOSE) {
						out_err_str = "Expected ')'";
						return ERR_PARSE_ERROR;
					}

					out_value_arg = res;
				} else {
					out_err_str = "Expected string as argument for Resource()";
					return ERR_PARSE_ERROR;
				}
			}
		} else if (id == "Dictionary") {
			Error err = OK;

			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
			if (out_token_arg.type != TK_BRACKET_OPEN) {
				out_err_str = "Expected '['";
				return ERR_PARSE_ERROR;
			}

			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
			if (out_token_arg.type != TK_IDENTIFIER) {
				out_err_str = "Expected type identifier for key";
				return ERR_PARSE_ERROR;
			}

			static HashMap<StringName, Variant::Type> builtin_types;
			if (builtin_types.is_empty()) {
				for (int i = 1; i < Variant::VARIANT_MAX; i++) {
					builtin_types[Variant::get_type_name((Variant::Type)i)] = (Variant::Type)i;
				}
			}

			Dictionary dict;
			Variant::Type key_type = Variant::NIL;
			StringName key_class_name;
			Variant key_script;
			bool got_comma_token = false;
			if (builtin_types.has(out_token_arg.value)) {
				key_type = builtin_types.get(out_token_arg.value);
			} else if (out_token_arg.value == "Resource" || out_token_arg.value == "SubResource" || out_token_arg.value == "ExtResource") {
				Variant resource;
				err = parse_value(out_token_arg, resource, in_stream, out_line_arg, out_err_str, in_res_parser);
				if (err) {
					if (out_token_arg.value == "Resource" && err == ERR_PARSE_ERROR && out_err_str == "Expected '('" && out_token_arg.type == TK_COMMA) {
						err = OK;
						out_err_str = String();
						key_type = Variant::OBJECT;
						key_class_name = out_token_arg.value;
						got_comma_token = true;
					} else {
						return err;
					}
				} else {
					Ref<Script> script = resource;
					if (script.is_valid() && script->is_script_valid()) {
						key_type = Variant::OBJECT;
						key_class_name = script->get_instance_base_type();
						key_script = script;
					}
				}
			} else if (ClassRegistry::class_exists(out_token_arg.value)) {
				key_type = Variant::OBJECT;
				key_class_name = out_token_arg.value;
			}

			if (!got_comma_token) {
				get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
				if (out_token_arg.type != TK_COMMA) {
					out_err_str = "Expected ',' after key type";
					return ERR_PARSE_ERROR;
				}
			}

			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
			if (out_token_arg.type != TK_IDENTIFIER) {
				out_err_str = "Expected type identifier for value";
				return ERR_PARSE_ERROR;
			}

			Variant::Type value_type = Variant::NIL;
			StringName value_class_name;
			Variant value_script;
			bool got_bracket_token = false;
			if (builtin_types.has(out_token_arg.value)) {
				value_type = builtin_types.get(out_token_arg.value);
			} else if (out_token_arg.value == "Resource" || out_token_arg.value == "SubResource" || out_token_arg.value == "ExtResource") {
				Variant resource;
				err = parse_value(out_token_arg, resource, in_stream, out_line_arg, out_err_str, in_res_parser);
				if (err) {
					if (out_token_arg.value == "Resource" && err == ERR_PARSE_ERROR && out_err_str == "Expected '('" && out_token_arg.type == TK_BRACKET_CLOSE) {
						err = OK;
						out_err_str = String();
						value_type = Variant::OBJECT;
						value_class_name = out_token_arg.value;
						got_bracket_token = true;
					} else {
						return err;
					}
				} else {
					Ref<Script> script = resource;
					if (script.is_valid() && script->is_script_valid()) {
						value_type = Variant::OBJECT;
						value_class_name = script->get_instance_base_type();
						value_script = script;
					}
				}
			} else if (ClassRegistry::class_exists(out_token_arg.value)) {
				value_type = Variant::OBJECT;
				value_class_name = out_token_arg.value;
			}

			if (key_type != Variant::NIL || value_type != Variant::NIL) {
				dict.set_typed(key_type, key_class_name, key_script, value_type, value_class_name, value_script);
			}

			if (!got_bracket_token) {
				get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
				if (out_token_arg.type != TK_BRACKET_CLOSE) {
					out_err_str = "Expected ']'";
					return ERR_PARSE_ERROR;
				}
			}

			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
			if (out_token_arg.type != TK_PARENTHESIS_OPEN) {
				out_err_str = "Expected '('";
				return ERR_PARSE_ERROR;
			}

			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
			if (out_token_arg.type != TK_CURLY_BRACKET_OPEN) {
				out_err_str = "Expected '{'";
				return ERR_PARSE_ERROR;
			}

			Dictionary values;
			err = _parse_dictionary(values, in_stream, out_line_arg, out_err_str, in_res_parser);
			if (err) {
				return err;
			}

			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
			if (out_token_arg.type != TK_PARENTHESIS_CLOSE) {
				out_err_str = "Expected ')'";
				return ERR_PARSE_ERROR;
			}

			dict.assign(values);

			out_value_arg = dict;
		} else if (id == "Array") {
			Error err = OK;

			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
			if (out_token_arg.type != TK_BRACKET_OPEN) {
				out_err_str = "Expected '['";
				return ERR_PARSE_ERROR;
			}

			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
			if (out_token_arg.type != TK_IDENTIFIER) {
				out_err_str = "Expected type identifier";
				return ERR_PARSE_ERROR;
			}

			static HashMap<String, Variant::Type> builtin_types;
			if (builtin_types.is_empty()) {
				for (int i = 1; i < Variant::VARIANT_MAX; i++) {
					builtin_types[Variant::get_type_name((Variant::Type)i)] = (Variant::Type)i;
				}
			}

			Array array = Array();
			bool got_bracket_token = false;
			if (builtin_types.has(out_token_arg.value)) {
				array.set_typed(builtin_types.get(out_token_arg.value), StringName(), Variant());
			} else if (out_token_arg.value == "Resource" || out_token_arg.value == "SubResource" || out_token_arg.value == "ExtResource") {
				Variant resource;
				err = parse_value(out_token_arg, resource, in_stream, out_line_arg, out_err_str, in_res_parser);
				if (err) {
					if (out_token_arg.value == "Resource" && err == ERR_PARSE_ERROR && out_err_str == "Expected '('" && out_token_arg.type == TK_BRACKET_CLOSE) {
						err = OK;
						out_err_str = String();
						array.set_typed(Variant::OBJECT, out_token_arg.value, Variant());
						got_bracket_token = true;
					} else {
						return err;
					}
				} else {
					Ref<Script> script = resource;
					if (script.is_valid() && script->is_script_valid()) {
						array.set_typed(Variant::OBJECT, script->get_instance_base_type(), script);
					}
				}
			} else if (ClassRegistry::class_exists(out_token_arg.value)) {
				array.set_typed(Variant::OBJECT, out_token_arg.value, Variant());
			}

			if (!got_bracket_token) {
				get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
				if (out_token_arg.type != TK_BRACKET_CLOSE) {
					out_err_str = "Expected ']'";
					return ERR_PARSE_ERROR;
				}
			}

			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
			if (out_token_arg.type != TK_PARENTHESIS_OPEN) {
				out_err_str = "Expected '('";
				return ERR_PARSE_ERROR;
			}

			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
			if (out_token_arg.type != TK_BRACKET_OPEN) {
				out_err_str = "Expected '['";
				return ERR_PARSE_ERROR;
			}

			Array values;
			err = _parse_array(values, in_stream, out_line_arg, out_err_str, in_res_parser);
			if (err) {
				return err;
			}

			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
			if (out_token_arg.type != TK_PARENTHESIS_CLOSE) {
				out_err_str = "Expected ')'";
				return ERR_PARSE_ERROR;
			}

			array.assign(values);

			out_value_arg = array;
		} else if (id == "PackedByteArray" || id == "PoolByteArray" || id == "ByteArray") {
			Vector<uint8_t> args;
			RETURN_IF_ERROR(_parse_byte_array(in_stream, args, out_line_arg, out_err_str));

			Vector<uint8_t> arr;
			{
				int len = args.size();
				arr.resize(len);
				uint8_t *w = arr.ptrw();
				for (int i = 0; i < len; i++) {
					w[i] = args[i];
				}
			}

			out_value_arg = arr;
		} else if (id == "PackedInt32Array" || id == "PackedIntArray" || id == "PoolIntArray" || id == "IntArray") {
			Vector<int32_t> args;
			RETURN_IF_ERROR(_parse_construct<int32_t>(in_stream, args, out_line_arg, out_err_str));

			Vector<int32_t> arr;
			{
				int32_t len = args.size();
				arr.resize(len);
				int32_t *w = arr.ptrw();
				for (int32_t i = 0; i < len; i++) {
					w[i] = int32_t(args[i]);
				}
			}

			out_value_arg = arr;
		} else if (id == "PackedInt64Array") {
			Vector<int64_t> args;
			RETURN_IF_ERROR(_parse_construct<int64_t>(in_stream, args, out_line_arg, out_err_str));

			Vector<int64_t> arr;
			{
				int64_t len = args.size();
				arr.resize(len);
				int64_t *w = arr.ptrw();
				for (int64_t i = 0; i < len; i++) {
					w[i] = int64_t(args[i]);
				}
			}

			out_value_arg = arr;
		} else if (id == "PackedFloat32Array" || id == "PackedRealArray" || id == "PoolRealArray" || id == "FloatArray") {
			Vector<float> args;
			RETURN_IF_ERROR(_parse_construct<float>(in_stream, args, out_line_arg, out_err_str));

			Vector<float> arr;
			{
				int len = args.size();
				arr.resize(len);
				float *w = arr.ptrw();
				for (int i = 0; i < len; i++) {
					w[i] = args[i];
				}
			}

			out_value_arg = arr;
		} else if (id == "PackedFloat64Array") {
			Vector<double> args;
			RETURN_IF_ERROR(_parse_construct<double>(in_stream, args, out_line_arg, out_err_str));

			Vector<double> arr;
			{
				int len = args.size();
				arr.resize(len);
				double *w = arr.ptrw();
				for (int i = 0; i < len; i++) {
					w[i] = args[i];
				}
			}

			out_value_arg = arr;
		} else if (id == "PackedStringArray" || id == "PoolStringArray" || id == "StringArray") {
			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
			if (out_token_arg.type != TK_PARENTHESIS_OPEN) {
				out_err_str = "Expected '('";
				return ERR_PARSE_ERROR;
			}

			Vector<String> cs;

			bool first = true;
			while (true) {
				if (!first) {
					get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
					if (out_token_arg.type == TK_COMMA) {
						//do none
					} else if (out_token_arg.type == TK_PARENTHESIS_CLOSE) {
						break;
					} else {
						out_err_str = "Expected ',' or ')'";
						return ERR_PARSE_ERROR;
					}
				}
				get_token(in_stream, out_token_arg, out_line_arg, out_err_str);

				if (out_token_arg.type == TK_PARENTHESIS_CLOSE) {
					break;
				} else if (out_token_arg.type != TK_STRING) {
					out_err_str = "Expected string";
					return ERR_PARSE_ERROR;
				}

				first = false;
				cs.push_back(out_token_arg.value);
			}

			Vector<String> arr;
			{
				int len = cs.size();
				arr.resize(len);
				String *w = arr.ptrw();
				for (int i = 0; i < len; i++) {
					w[i] = cs[i];
				}
			}

			out_value_arg = arr;
		} else if (id == "PackedVector2Array" || id == "PoolVector2Array" || id == "Vector2Array") {
			Vector<real_t> args;
			RETURN_IF_ERROR(_parse_construct<real_t>(in_stream, args, out_line_arg, out_err_str));

			Vector<Vector2> arr;
			{
				int len = args.size() / 2;
				arr.resize(len);
				Vector2 *w = arr.ptrw();
				for (int i = 0; i < len; i++) {
					w[i] = Vector2(args[i * 2 + 0], args[i * 2 + 1]);
				}
			}

			out_value_arg = arr;
		} else if (id == "PackedVector3Array" || id == "PoolVector3Array" || id == "Vector3Array") {
			Vector<real_t> args;
			RETURN_IF_ERROR(_parse_construct<real_t>(in_stream, args, out_line_arg, out_err_str));

			Vector<Vector3> arr;
			{
				int len = args.size() / 3;
				arr.resize(len);
				Vector3 *w = arr.ptrw();
				for (int i = 0; i < len; i++) {
					w[i] = Vector3(args[i * 3 + 0], args[i * 3 + 1], args[i * 3 + 2]);
				}
			}

			out_value_arg = arr;
		} else if (id == "PackedVector4Array" || id == "PoolVector4Array" || id == "Vector4Array") {
			Vector<real_t> args;
			RETURN_IF_ERROR(_parse_construct<real_t>(in_stream, args, out_line_arg, out_err_str));

			Vector<Vector4> arr;
			{
				int len = args.size() / 4;
				arr.resize(len);
				Vector4 *w = arr.ptrw();
				for (int i = 0; i < len; i++) {
					w[i] = Vector4(args[i * 4 + 0], args[i * 4 + 1], args[i * 4 + 2], args[i * 4 + 3]);
				}
			}

			out_value_arg = arr;
		} else if (id == "PackedColorArray" || id == "PoolColorArray" || id == "ColorArray") {
			Vector<float> args;
			RETURN_IF_ERROR(_parse_construct<float>(in_stream, args, out_line_arg, out_err_str));

			Vector<Color> arr;
			{
				int len = args.size() / 4;
				arr.resize(len);
				Color *w = arr.ptrw();
				for (int i = 0; i < len; i++) {
					w[i] = Color(args[i * 4 + 0], args[i * 4 + 1], args[i * 4 + 2], args[i * 4 + 3]);
				}
			}

			out_value_arg = arr;
		} else {
			out_err_str = vformat("Unexpected identifier '%s'", id);
			return ERR_PARSE_ERROR;
		}

		// All above branches end up here unless they had an early return.
		return OK;
	} else if (out_token_arg.type == TK_NUMBER) {
		out_value_arg = out_token_arg.value;
		return OK;
	} else if (out_token_arg.type == TK_STRING) {
		out_value_arg = out_token_arg.value;
		return OK;
	} else if (out_token_arg.type == TK_STRING_NAME) {
		out_value_arg = out_token_arg.value;
		return OK;
	} else if (out_token_arg.type == TK_COLOR) {
		out_value_arg = out_token_arg.value;
		return OK;
	} else {
		out_err_str = vformat("Expected value, got '%s'", String(tk_name[out_token_arg.type]));
		return ERR_PARSE_ERROR;
	}
}

Error VariantParser::_parse_array(Array &out_array, Stream *in_stream, int &out_line_arg, String &out_err_str, ResourceParser *in_res_parser) {
	Token token;
	bool need_comma = false;

	while (true) {
		if (in_stream->is_eof()) {
			out_err_str = "Unexpected EOF while parsing array";
			return ERR_FILE_CORRUPT;
		}

		RETURN_IF_ERROR(get_token(in_stream, token, out_line_arg, out_err_str));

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
		RETURN_IF_ERROR(parse_value(token, v, in_stream, out_line_arg, out_err_str, in_res_parser));

		out_array.push_back(v);
		need_comma = true;
	}
}

Error VariantParser::_parse_dictionary(Dictionary &out_object, Stream *in_stream, int &out_line_arg, String &out_err_str, ResourceParser *in_res_parser) {
	bool at_key = true;
	Variant key;
	Token token;
	bool need_comma = false;

	while (true) {
		if (in_stream->is_eof()) {
			out_err_str = "Unexpected EOF while parsing dictionary";
			return ERR_FILE_CORRUPT;
		}

		if (at_key) {
			RETURN_IF_ERROR(get_token(in_stream, token, out_line_arg, out_err_str));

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

			RETURN_IF_ERROR(parse_value(token, key, in_stream, out_line_arg, out_err_str, in_res_parser));

			RETURN_IF_ERROR(get_token(in_stream, token, out_line_arg, out_err_str));
			if (token.type != TK_COLON) {
				out_err_str = "Expected ':'";
				return ERR_PARSE_ERROR;
			}
			at_key = false;
		} else {
			RETURN_IF_ERROR(get_token(in_stream, token, out_line_arg, out_err_str));

			Variant v;
			Error err = parse_value(token, v, in_stream, out_line_arg, out_err_str, in_res_parser);
			if (err && err != ERR_FILE_MISSING_DEPENDENCIES) {
				return err;
			}
			out_object[key] = v;
			need_comma = true;
			at_key = true;
		}
	}
}

Error VariantParser::_parse_tag(Token &out_token_arg, Stream *in_stream, int &out_line_arg, String &out_err_str, Tag &out_tag, ResourceParser *in_res_parser, bool in_simple_tag) {
	out_tag.fields.clear();

	if (out_token_arg.type != TK_BRACKET_OPEN) {
		out_err_str = "Expected '['";
		return ERR_PARSE_ERROR;
	}

	if (in_simple_tag) {
		out_tag.name = "";
		out_tag.fields.clear();
		bool escaping = false;

		if (in_stream->is_utf8()) {
			CharString cs;
			while (true) {
				char c = in_stream->get_char();
				if (in_stream->is_eof()) {
					out_err_str = "Unexpected EOF while parsing simple tag";
					return ERR_PARSE_ERROR;
				}
				if (c == ']') {
					if (escaping) {
						escaping = false;
					} else {
						break;
					}
				} else if (c == '\\') {
					escaping = true;
				} else {
					escaping = false;
				}
				cs += c;
			}
			out_tag.name.clear();
			out_tag.name.append_utf8(cs.get_data(), cs.length());
		} else {
			while (true) {
				char32_t c = in_stream->get_char();
				if (in_stream->is_eof()) {
					out_err_str = "Unexpected EOF while parsing simple tag";
					return ERR_PARSE_ERROR;
				}
				if (c == ']') {
					if (escaping) {
						escaping = false;
					} else {
						break;
					}
				} else if (c == '\\') {
					escaping = true;
				} else {
					escaping = false;
				}
				out_tag.name += c;
			}
		}

		out_tag.name = out_tag.name.strip_edges();

		return OK;
	}

	get_token(in_stream, out_token_arg, out_line_arg, out_err_str);

	if (out_token_arg.type != TK_IDENTIFIER) {
		out_err_str = "Expected identifier (tag name)";
		return ERR_PARSE_ERROR;
	}

	out_tag.name = out_token_arg.value;
	bool parsing_tag = true;

	while (true) {
		if (in_stream->is_eof()) {
			out_err_str = vformat("Unexpected EOF while parsing tag '%s'", out_tag.name);
			return ERR_FILE_CORRUPT;
		}

		get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
		if (out_token_arg.type == TK_BRACKET_CLOSE) {
			break;
		}

		if (parsing_tag && out_token_arg.type == TK_PERIOD) {
			out_tag.name += "."; //support tags such as [someprop.Android] for specific platforms
			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
		} else if (parsing_tag && out_token_arg.type == TK_COLON) {
			out_tag.name += ":"; //support tags such as [someprop.Android] for specific platforms
			get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
		} else {
			parsing_tag = false;
		}

		if (out_token_arg.type != TK_IDENTIFIER) {
			out_err_str = "Expected identifier";
			return ERR_PARSE_ERROR;
		}

		String id = out_token_arg.value;

		if (parsing_tag) {
			out_tag.name += id;
			continue;
		}

		get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
		if (out_token_arg.type != TK_EQUAL) {
			out_err_str = "Expected '=' after identifier";
			return ERR_PARSE_ERROR;
		}

		get_token(in_stream, out_token_arg, out_line_arg, out_err_str);
		Variant value;
		RETURN_IF_ERROR(parse_value(out_token_arg, value, in_stream, out_line_arg, out_err_str, in_res_parser));

		out_tag.fields[id] = value;
	}

	return OK;
}

Error VariantParser::parse_tag(Stream *in_stream, int &out_line_arg, String &out_err_str, Tag &out_tag, ResourceParser *in_res_parser, bool in_simple_tag) {
	Token token;
	get_token(in_stream, token, out_line_arg, out_err_str);

	if (token.type == TK_EOF) {
		return ERR_FILE_EOF;
	}

	if (token.type != TK_BRACKET_OPEN) {
		out_err_str = "Expected '['";
		return ERR_PARSE_ERROR;
	}

	return _parse_tag(token, in_stream, out_line_arg, out_err_str, out_tag, in_res_parser, in_simple_tag);
}

Error VariantParser::parse_tag_assign_eof(Stream *in_stream, int &out_line_arg, String &out_err_str, Tag &out_tag, String &out_assign, Variant &out_value_arg, ResourceParser *in_res_parser, bool in_simple_tag) {
	//assign..
	out_assign = "";
	String what;

	while (true) {
		char32_t c;
		if (in_stream->saved) {
			c = in_stream->saved;
			in_stream->saved = 0;

		} else {
			c = in_stream->get_char();
		}

		if (in_stream->is_eof()) {
			return ERR_FILE_EOF;
		}

		if (c == ';') { //comment
			while (true) {
				char32_t ch = in_stream->get_char();
				if (in_stream->is_eof()) {
					return ERR_FILE_EOF;
				}
				if (ch == '\n') {
					out_line_arg++;
					break;
				}
			}
			continue;
		}

		if (c == '[' && what.length() == 0) {
			//it's a tag!
			in_stream->saved = '['; //go back one

			Error err = parse_tag(in_stream, out_line_arg, out_err_str, out_tag, in_res_parser, in_simple_tag);

			return err;
		}

		if (c > 32) {
			if (c == '"') { //quoted
				in_stream->saved = '"';
				Token tk;
				RETURN_IF_ERROR(get_token(in_stream, tk, out_line_arg, out_err_str));
				if (tk.type != TK_STRING) {
					out_err_str = "Error reading quoted string";
					return ERR_INVALID_DATA;
				}

				what = tk.value;

			} else if (c != '=') {
				what += c;
			} else {
				out_assign = what;
				Token token;
				get_token(in_stream, token, out_line_arg, out_err_str);
				Error err = parse_value(token, out_value_arg, in_stream, out_line_arg, out_err_str, in_res_parser);
				return err;
			}
		} else if (c == '\n') {
			out_line_arg++;
		}
	}
}

Error VariantParser::parse(Stream *in_stream, Variant &out_ret, String &out_err_str, int &out_err_line, ResourceParser *in_res_parser) {
	Token token;
	RETURN_IF_ERROR(get_token(in_stream, token, out_err_line, out_err_str));

	if (token.type == TK_EOF) {
		return ERR_FILE_EOF;
	}

	return parse_value(token, out_ret, in_stream, out_err_line, out_err_str, in_res_parser);
}

//////////////////////////////////////////////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////////

// These two functions serialize floats or doubles using num_scientific to ensure
// it can be read back in the same way, except collapsing -0 to 0, collapsing
// NaN values, handling old inf_neg for compatibility, and collapsing doubles
// that match their 32-bit float representation to avoid serializing garbage
// digits when the underlying float is 32-bit.
static String rtos_fix(double in_value, bool in_compat) {
	if (in_value == 0.0) {
		return "0"; // Avoid negative zero (-0) being written, which may annoy git, svn, etc. for changes when they don't exist.
	} else if (in_compat) {
		// Write old inf_neg for compatibility.
		if (std::isinf(in_value) && in_value < 0.0) {
			return "inf_neg";
		}
	}
	// Hack to avoid garbage digits when the underlying float is 32-bit.
	if ((double)(float)in_value == in_value) {
		return String::num_scientific((float)in_value);
	}
	return String::num_scientific(in_value);
}

static String encode_resource_reference(const String &in_path) {
	ResourceUID::ID uid = ResourceLoader::get_resource_uid(in_path);
	if (uid != ResourceUID::INVALID_ID) {
		return "Resource(\"" + ResourceUID::get_singleton()->id_to_text(uid) +
				"\", \"" + in_path.c_escape_multiline() + "\")";
	} else {
		return "Resource(\"" + in_path.c_escape_multiline() + "\")";
	}
}

Error VariantWriter::write(const Variant &in_variant, StoreStringFunc in_store_string_func, void *in_store_string_ud, EncodeResourceFunc in_encode_res_func, void *in_encode_res_ud, bool in_pretty_print, int in_recursion_count, bool in_compat) {
	switch (in_variant.get_type()) {
		case Variant::NIL: {
			in_store_string_func(in_store_string_ud, "null");
		} break;
		case Variant::BOOL: {
			in_store_string_func(in_store_string_ud, in_variant.operator bool() ? "true" : "false");
		} break;
		case Variant::INT: {
			in_store_string_func(in_store_string_ud, itos(in_variant.operator int64_t()));
		} break;
		case Variant::FLOAT: {
			const double value = in_variant.operator double();
			String s = rtos_fix(value, in_compat);
			// Append ".0" to floats to ensure they are float literals.
			if (s != "inf" && s != "-inf" && s != "nan" && !s.contains_char('.') && !s.contains_char('e') && !s.contains_char('E')) {
				s += ".0";
			}
			in_store_string_func(in_store_string_ud, s);
		} break;
		case Variant::STRING: {
			String str = in_variant;
			str = "\"" + str.c_escape_multiline() + "\"";
			in_store_string_func(in_store_string_ud, str);
		} break;

		// Math types.
		case Variant::VECTOR2: {
			Vector2 v = in_variant;
			in_store_string_func(in_store_string_ud, "Vector2(" + rtos_fix(v.x, in_compat) + ", " + rtos_fix(v.y, in_compat) + ")");
		} break;
		case Variant::VECTOR2I: {
			Vector2i v = in_variant;
			in_store_string_func(in_store_string_ud, "Vector2i(" + itos(v.x) + ", " + itos(v.y) + ")");
		} break;
		case Variant::RECT2: {
			Rect2 aabb = in_variant;
			in_store_string_func(in_store_string_ud, "Rect2(" + rtos_fix(aabb.position.x, in_compat) + ", " + rtos_fix(aabb.position.y, in_compat) + ", " + rtos_fix(aabb.size.x, in_compat) + ", " + rtos_fix(aabb.size.y, in_compat) + ")");
		} break;
		case Variant::RECT2I: {
			Rect2i aabb = in_variant;
			in_store_string_func(in_store_string_ud, "Rect2i(" + itos(aabb.position.x) + ", " + itos(aabb.position.y) + ", " + itos(aabb.size.x) + ", " + itos(aabb.size.y) + ")");
		} break;
		case Variant::VECTOR3: {
			Vector3 v = in_variant;
			in_store_string_func(in_store_string_ud, "Vector3(" + rtos_fix(v.x, in_compat) + ", " + rtos_fix(v.y, in_compat) + ", " + rtos_fix(v.z, in_compat) + ")");
		} break;
		case Variant::VECTOR3I: {
			Vector3i v = in_variant;
			in_store_string_func(in_store_string_ud, "Vector3i(" + itos(v.x) + ", " + itos(v.y) + ", " + itos(v.z) + ")");
		} break;
		case Variant::VECTOR4: {
			Vector4 v = in_variant;
			in_store_string_func(in_store_string_ud, "Vector4(" + rtos_fix(v.x, in_compat) + ", " + rtos_fix(v.y, in_compat) + ", " + rtos_fix(v.z, in_compat) + ", " + rtos_fix(v.w, in_compat) + ")");
		} break;
		case Variant::VECTOR4I: {
			Vector4i v = in_variant;
			in_store_string_func(in_store_string_ud, "Vector4i(" + itos(v.x) + ", " + itos(v.y) + ", " + itos(v.z) + ", " + itos(v.w) + ")");
		} break;
		case Variant::PLANE: {
			Plane p = in_variant;
			in_store_string_func(in_store_string_ud, "Plane(" + rtos_fix(p.normal.x, in_compat) + ", " + rtos_fix(p.normal.y, in_compat) + ", " + rtos_fix(p.normal.z, in_compat) + ", " + rtos_fix(p.d, in_compat) + ")");
		} break;
		case Variant::AABB: {
			AABB aabb = in_variant;
			in_store_string_func(in_store_string_ud, "AABB(" + rtos_fix(aabb.position.x, in_compat) + ", " + rtos_fix(aabb.position.y, in_compat) + ", " + rtos_fix(aabb.position.z, in_compat) + ", " + rtos_fix(aabb.size.x, in_compat) + ", " + rtos_fix(aabb.size.y, in_compat) + ", " + rtos_fix(aabb.size.z, in_compat) + ")");
		} break;
		case Variant::QUATERNION: {
			Quaternion quaternion = in_variant;
			in_store_string_func(in_store_string_ud, "Quaternion(" + rtos_fix(quaternion.x, in_compat) + ", " + rtos_fix(quaternion.y, in_compat) + ", " + rtos_fix(quaternion.z, in_compat) + ", " + rtos_fix(quaternion.w, in_compat) + ")");
		} break;
		case Variant::TRANSFORM2D: {
			String s = "Transform2D(";
			Transform2D m3 = in_variant;
			for (int i = 0; i < 3; i++) {
				for (int j = 0; j < 2; j++) {
					if (i != 0 || j != 0) {
						s += ", ";
					}
					s += rtos_fix(m3.columns[i][j], in_compat);
				}
			}

			in_store_string_func(in_store_string_ud, s + ")");
		} break;
		case Variant::BASIS: {
			String s = "Basis(";
			Basis m3 = in_variant;
			for (int i = 0; i < 3; i++) {
				for (int j = 0; j < 3; j++) {
					if (i != 0 || j != 0) {
						s += ", ";
					}
					s += rtos_fix(m3.rows[i][j], in_compat);
				}
			}

			in_store_string_func(in_store_string_ud, s + ")");
		} break;
		case Variant::TRANSFORM3D: {
			String s = "Transform3D(";
			Transform3D t = in_variant;
			Basis &m3 = t.basis;
			for (int i = 0; i < 3; i++) {
				for (int j = 0; j < 3; j++) {
					if (i != 0 || j != 0) {
						s += ", ";
					}
					s += rtos_fix(m3.rows[i][j], in_compat);
				}
			}

			s = s + ", " + rtos_fix(t.origin.x, in_compat) + ", " + rtos_fix(t.origin.y, in_compat) + ", " + rtos_fix(t.origin.z, in_compat);

			in_store_string_func(in_store_string_ud, s + ")");
		} break;
		case Variant::PROJECTION: {
			String s = "Projection(";
			Projection t = in_variant;
			for (int i = 0; i < 4; i++) {
				for (int j = 0; j < 4; j++) {
					if (i != 0 || j != 0) {
						s += ", ";
					}
					s += rtos_fix(t.columns[i][j], in_compat);
				}
			}

			in_store_string_func(in_store_string_ud, s + ")");
		} break;

		// Misc types.
		case Variant::COLOR: {
			Color c = in_variant;
			in_store_string_func(in_store_string_ud, "Color(" + rtos_fix(c.r, in_compat) + ", " + rtos_fix(c.g, in_compat) + ", " + rtos_fix(c.b, in_compat) + ", " + rtos_fix(c.a, in_compat) + ")");
		} break;
		case Variant::STRING_NAME: {
			String str = in_variant;
			str = "&\"" + str.c_escape() + "\"";
			in_store_string_func(in_store_string_ud, str);
		} break;
		case Variant::ENTITY_PATH: {
			String str = in_variant;
			str = "EntityPath(\"" + str.c_escape() + "\")";
			in_store_string_func(in_store_string_ud, str);
		} break;
		case Variant::RID: {
			RID rid = in_variant;
			if (rid == RID()) {
				in_store_string_func(in_store_string_ud, "RID()");
			} else {
				in_store_string_func(in_store_string_ud, "RID(" + itos(rid.get_id()) + ")");
			}
		} break;

		// Do not really store these, but ensure that assignments are not empty.
		case Variant::SIGNAL: {
			in_store_string_func(in_store_string_ud, "Signal()");
		} break;
		case Variant::CALLABLE: {
			in_store_string_func(in_store_string_ud, "Callable()");
		} break;

		case Variant::OBJECT: {
			if (unlikely(in_recursion_count > MAX_RECURSION)) {
				PRINT_ERROR("Max recursion reached");
				in_store_string_func(in_store_string_ud, "null");
				return OK;
			}

			Object *obj = in_variant.get_validated_object();

			if (!obj) {
				in_store_string_func(in_store_string_ud, "null");
				break; // don't save it
			}

			Ref<Resource> res = in_variant;
			if (res.is_valid()) {
				String res_text;

				// Try external function.
				if (in_encode_res_func) {
					res_text = in_encode_res_func(in_encode_res_ud, res);
				}

				// Try path, because it's a file.
				if (res_text.is_empty() && res->get_path().is_resource_file()) {
					// External resource.
					String path = res->get_path();
					res_text = encode_resource_reference(path);
				}

				// Could come up with some sort of text.
				if (!res_text.is_empty()) {
					in_store_string_func(in_store_string_ud, res_text);
					break;
				}
			}

			// pretty print has new lines
			const String value_prefix = in_pretty_print ? " " : "";
			const String value_suffix = in_pretty_print ? ",\n" : ",";
			const String object_start_suffix = in_pretty_print ? "\n" : "";
			const String object_end_prefix = in_pretty_print ? "\n" : "";
			const String object_end_suffix = in_pretty_print ? "" : "\n";

			//store as generic object
			in_store_string_func(in_store_string_ud, "Object(" + obj->get_class() + "," + object_start_suffix);

			List<PropertyInfo> props;
			obj->get_property_list(&props);
			bool first = true;
			for (const PropertyInfo &prop : props) {
				if (prop.usage & PROPERTY_USAGE_STORAGE || prop.usage & PROPERTY_USAGE_SCRIPT_VARIABLE) {
					if (!first) {
						in_store_string_func(in_store_string_ud, value_suffix);
					}
					first = false;
					in_store_string_func(in_store_string_ud, "\"" + prop.name + "\":" + value_prefix);

					write(obj->get(prop.name), in_store_string_func, in_store_string_ud, in_encode_res_func, in_encode_res_ud, in_pretty_print, in_recursion_count + 1, in_compat);
				}
			}

			in_store_string_func(in_store_string_ud, object_end_prefix + ")" + object_end_suffix);
		} break;

		case Variant::DICTIONARY: {
			Dictionary dict = in_variant;

			if (dict.is_typed()) {
				in_store_string_func(in_store_string_ud, "Dictionary[");

				write_container_type(dict.get_key_type(), in_store_string_func, in_store_string_ud, in_encode_res_func, in_encode_res_ud);

				in_store_string_func(in_store_string_ud, ", ");

				write_container_type(dict.get_value_type(), in_store_string_func, in_store_string_ud, in_encode_res_func, in_encode_res_ud);

				in_store_string_func(in_store_string_ud, "](");
			}

			if (unlikely(in_recursion_count > MAX_RECURSION)) {
				PRINT_ERROR("Max recursion reached");
				in_store_string_func(in_store_string_ud, "{}");
			} else {
				LocalVector<Variant> keys = dict.get_key_list();
				keys.sort_custom<StringLikeVariantOrder>();

				if (keys.is_empty()) {
					// Avoid unnecessary line break.
					in_store_string_func(in_store_string_ud, "{}");
				} else {
					in_store_string_func(in_store_string_ud, "{\n");

					for (uint32_t i = 0; i < keys.size(); i++) {
						const Variant &key = keys[i];
						write(key, in_store_string_func, in_store_string_ud, in_encode_res_func, in_encode_res_ud, in_pretty_print, in_recursion_count + 1, in_compat);
						in_store_string_func(in_store_string_ud, ": ");
						write(dict[key], in_store_string_func, in_store_string_ud, in_encode_res_func, in_encode_res_ud, in_pretty_print, in_recursion_count + 1, in_compat);
						if (i + 1 < keys.size()) {
							in_store_string_func(in_store_string_ud, ",\n");
						} else {
							in_store_string_func(in_store_string_ud, "\n");
						}
					}

					in_store_string_func(in_store_string_ud, "}");
				}
			}

			if (dict.is_typed()) {
				in_store_string_func(in_store_string_ud, ")");
			}
		} break;

		case Variant::ARRAY: {
			Array array = in_variant;

			if (array.is_typed()) {
				in_store_string_func(in_store_string_ud, "Array[");

				write_container_type(array.get_element_type(), in_store_string_func, in_store_string_ud, in_encode_res_func, in_encode_res_ud);

				in_store_string_func(in_store_string_ud, "](");
			}

			if (unlikely(in_recursion_count > MAX_RECURSION)) {
				PRINT_ERROR("Max recursion reached");
				in_store_string_func(in_store_string_ud, "[]");
			} else {
				in_store_string_func(in_store_string_ud, "[");

				bool first = true;
				for (const Variant &var : array) {
					if (first) {
						first = false;
					} else {
						in_store_string_func(in_store_string_ud, ", ");
					}
					write(var, in_store_string_func, in_store_string_ud, in_encode_res_func, in_encode_res_ud, in_pretty_print, in_recursion_count + 1, in_compat);
				}

				in_store_string_func(in_store_string_ud, "]");
			}

			if (array.is_typed()) {
				in_store_string_func(in_store_string_ud, ")");
			}
		} break;

		case Variant::PACKED_BYTE_ARRAY: {
			in_store_string_func(in_store_string_ud, "PackedByteArray(");
			Vector<uint8_t> data = in_variant;
			if (in_compat) {
				int len = data.size();
				const uint8_t *ptr = data.ptr();
				for (int i = 0; i < len; i++) {
					if (i > 0) {
						in_store_string_func(in_store_string_ud, ", ");
					}
					in_store_string_func(in_store_string_ud, itos(ptr[i]));
				}
			} else if (data.size() > 0) {
				in_store_string_func(in_store_string_ud, "\"");
				in_store_string_func(in_store_string_ud, CryptoCore::b64_encode_str(data.ptr(), data.size()));
				in_store_string_func(in_store_string_ud, "\"");
			}
			in_store_string_func(in_store_string_ud, ")");
		} break;
		case Variant::PACKED_INT32_ARRAY: {
			in_store_string_func(in_store_string_ud, "PackedInt32Array(");
			Vector<int32_t> data = in_variant;
			int32_t len = data.size();
			const int32_t *ptr = data.ptr();

			for (int32_t i = 0; i < len; i++) {
				if (i > 0) {
					in_store_string_func(in_store_string_ud, ", ");
				}

				in_store_string_func(in_store_string_ud, itos(ptr[i]));
			}

			in_store_string_func(in_store_string_ud, ")");
		} break;
		case Variant::PACKED_INT64_ARRAY: {
			in_store_string_func(in_store_string_ud, "PackedInt64Array(");
			Vector<int64_t> data = in_variant;
			int64_t len = data.size();
			const int64_t *ptr = data.ptr();

			for (int64_t i = 0; i < len; i++) {
				if (i > 0) {
					in_store_string_func(in_store_string_ud, ", ");
				}

				in_store_string_func(in_store_string_ud, itos(ptr[i]));
			}

			in_store_string_func(in_store_string_ud, ")");
		} break;
		case Variant::PACKED_FLOAT32_ARRAY: {
			in_store_string_func(in_store_string_ud, "PackedFloat32Array(");
			Vector<float> data = in_variant;
			int len = data.size();
			const float *ptr = data.ptr();

			for (int i = 0; i < len; i++) {
				if (i > 0) {
					in_store_string_func(in_store_string_ud, ", ");
				}
				in_store_string_func(in_store_string_ud, rtos_fix(ptr[i], in_compat));
			}

			in_store_string_func(in_store_string_ud, ")");
		} break;
		case Variant::PACKED_FLOAT64_ARRAY: {
			in_store_string_func(in_store_string_ud, "PackedFloat64Array(");
			Vector<double> data = in_variant;
			int len = data.size();
			const double *ptr = data.ptr();

			for (int i = 0; i < len; i++) {
				if (i > 0) {
					in_store_string_func(in_store_string_ud, ", ");
				}
				in_store_string_func(in_store_string_ud, rtos_fix(ptr[i], in_compat));
			}

			in_store_string_func(in_store_string_ud, ")");
		} break;
		case Variant::PACKED_STRING_ARRAY: {
			in_store_string_func(in_store_string_ud, "PackedStringArray(");
			Vector<String> data = in_variant;
			int len = data.size();
			const String *ptr = data.ptr();

			for (int i = 0; i < len; i++) {
				if (i > 0) {
					in_store_string_func(in_store_string_ud, ", ");
				}
				in_store_string_func(in_store_string_ud, "\"" + ptr[i].c_escape() + "\"");
			}

			in_store_string_func(in_store_string_ud, ")");
		} break;
		case Variant::PACKED_VECTOR2_ARRAY: {
			in_store_string_func(in_store_string_ud, "PackedVector2Array(");
			Vector<Vector2> data = in_variant;
			int len = data.size();
			const Vector2 *ptr = data.ptr();

			for (int i = 0; i < len; i++) {
				if (i > 0) {
					in_store_string_func(in_store_string_ud, ", ");
				}
				in_store_string_func(in_store_string_ud, rtos_fix(ptr[i].x, in_compat) + ", " + rtos_fix(ptr[i].y, in_compat));
			}

			in_store_string_func(in_store_string_ud, ")");
		} break;
		case Variant::PACKED_VECTOR3_ARRAY: {
			in_store_string_func(in_store_string_ud, "PackedVector3Array(");
			Vector<Vector3> data = in_variant;
			int len = data.size();
			const Vector3 *ptr = data.ptr();

			for (int i = 0; i < len; i++) {
				if (i > 0) {
					in_store_string_func(in_store_string_ud, ", ");
				}
				in_store_string_func(in_store_string_ud, rtos_fix(ptr[i].x, in_compat) + ", " + rtos_fix(ptr[i].y, in_compat) + ", " + rtos_fix(ptr[i].z, in_compat));
			}

			in_store_string_func(in_store_string_ud, ")");
		} break;
		case Variant::PACKED_COLOR_ARRAY: {
			in_store_string_func(in_store_string_ud, "PackedColorArray(");
			Vector<Color> data = in_variant;
			int len = data.size();
			const Color *ptr = data.ptr();

			for (int i = 0; i < len; i++) {
				if (i > 0) {
					in_store_string_func(in_store_string_ud, ", ");
				}
				in_store_string_func(in_store_string_ud, rtos_fix(ptr[i].r, in_compat) + ", " + rtos_fix(ptr[i].g, in_compat) + ", " + rtos_fix(ptr[i].b, in_compat) + ", " + rtos_fix(ptr[i].a, in_compat));
			}

			in_store_string_func(in_store_string_ud, ")");
		} break;
		case Variant::PACKED_VECTOR4_ARRAY: {
			in_store_string_func(in_store_string_ud, "PackedVector4Array(");
			Vector<Vector4> data = in_variant;
			int len = data.size();
			const Vector4 *ptr = data.ptr();

			for (int i = 0; i < len; i++) {
				if (i > 0) {
					in_store_string_func(in_store_string_ud, ", ");
				}
				in_store_string_func(in_store_string_ud, rtos_fix(ptr[i].x, in_compat) + ", " + rtos_fix(ptr[i].y, in_compat) + ", " + rtos_fix(ptr[i].z, in_compat) + ", " + rtos_fix(ptr[i].w, in_compat));
			}

			in_store_string_func(in_store_string_ud, ")");
		} break;

		default: {
			PRINT_ERROR("Unknown variant type");
			return ERR_BUG;
		}
	}

	return OK;
}

void VariantWriter::write_container_type(const ContainerType &in_type_arg, StoreStringFunc in_store_string_func, void *in_store_string_ud,
		EncodeResourceFunc in_encode_res_func, void *in_encode_res_ud) {
	if (in_type_arg.script.is_valid()) {
		String resource_text;
		if (in_encode_res_func) {
			resource_text = in_encode_res_func(in_encode_res_ud, in_type_arg.script);
		}
		if (resource_text.is_empty() && in_type_arg.script->get_path().is_resource_file()) {
			resource_text = encode_resource_reference(in_type_arg.script->get_path());
		}

		if (!resource_text.is_empty()) {
			in_store_string_func(in_store_string_ud, resource_text);
		} else {
			PRINT_ERROR("Failed to encode a path to a custom script for a container type.");
			in_store_string_func(in_store_string_ud, in_type_arg.class_name);
		}
	} else if (in_type_arg.class_name != StringName()) {
		in_store_string_func(in_store_string_ud, in_type_arg.class_name);
	} else if (in_type_arg.variant_type == Variant::NIL) {
		in_store_string_func(in_store_string_ud, "Variant");
	} else {
		in_store_string_func(in_store_string_ud, Variant::get_type_name(in_type_arg.variant_type));
	}
}

static Error _write_to_str(void *in_ud, const String &in_string_arg) {
	String *str = (String *)in_ud;
	(*str) += in_string_arg;
	return OK;
}

Error VariantWriter::write_to_string(const Variant &in_variant, String &out_string, bool in_pretty_print, EncodeResourceFunc in_encode_res_func, void *in_encode_res_ud, bool in_compat) {
	out_string = String();

	return write(in_variant, _write_to_str, &out_string, in_encode_res_func, in_encode_res_ud, in_pretty_print, 0, in_compat);
}
