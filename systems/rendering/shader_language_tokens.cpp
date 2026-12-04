/**************************************************************************/
/*  shader_language_tokens.cpp                                            */

#include "core/string/char_utils.h"
#include "systems/rendering/shader_language.h"

namespace shader_tokens {

/* Which characters may still extend a numeric literal depends on what was read so far. */
enum NumberPhase {
	PHASE_ANY,
	PHASE_AFTER_HEX_OR_PERIOD,
	PHASE_EXPONENT,
	PHASE_AFTER_EXPONENT_SIGN,
	PHASE_SUFFIX_READ,
};

enum NumberStep {
	STEP_TAKE,
	STEP_STOP,
	STEP_BAD,
};

struct NumberScan {
	String text;
	NumberPhase phase = PHASE_ANY;
	bool hexa = false;
	bool period = false;
	bool exponent = false;
	bool float_suffix = false;
	bool uint_suffix = false;
	bool suffix_read = false;
	bool digit_after_exponent = false;

	bool is_float() const { return period || exponent || float_suffix; }
};

struct NumberResult {
	String error;
	ShaderLanguage::TokenType type = ShaderLanguage::TK_INT_CONSTANT;
	double value = 0.0;
	int consumed = 0;
};

struct OperatorSpelling {
	const char *text;
	ShaderLanguage::TokenType token;
};

/* Longer spellings come first so that "<<=" wins over "<<" and "<". */
static const OperatorSpelling operator_spellings[] = {
	{ "<<=", ShaderLanguage::TK_OP_ASSIGN_SHIFT_LEFT },
	{ ">>=", ShaderLanguage::TK_OP_ASSIGN_SHIFT_RIGHT },
	{ "==", ShaderLanguage::TK_OP_EQUAL },
	{ "!=", ShaderLanguage::TK_OP_NOT_EQUAL },
	{ "<=", ShaderLanguage::TK_OP_LESS_EQUAL },
	{ ">=", ShaderLanguage::TK_OP_GREATER_EQUAL },
	{ "<<", ShaderLanguage::TK_OP_SHIFT_LEFT },
	{ ">>", ShaderLanguage::TK_OP_SHIFT_RIGHT },
	{ "&&", ShaderLanguage::TK_OP_AND },
	{ "||", ShaderLanguage::TK_OP_OR },
	{ "&=", ShaderLanguage::TK_OP_ASSIGN_BIT_AND },
	{ "|=", ShaderLanguage::TK_OP_ASSIGN_BIT_OR },
	{ "^=", ShaderLanguage::TK_OP_ASSIGN_BIT_XOR },
	{ "*=", ShaderLanguage::TK_OP_ASSIGN_MUL },
	{ "/=", ShaderLanguage::TK_OP_ASSIGN_DIV },
	{ "+=", ShaderLanguage::TK_OP_ASSIGN_ADD },
	{ "-=", ShaderLanguage::TK_OP_ASSIGN_SUB },
	{ "%=", ShaderLanguage::TK_OP_ASSIGN_MOD },
	{ "++", ShaderLanguage::TK_OP_INCREMENT },
	{ "--", ShaderLanguage::TK_OP_DECREMENT },
	{ "=", ShaderLanguage::TK_OP_ASSIGN },
	{ "<", ShaderLanguage::TK_OP_LESS },
	{ ">", ShaderLanguage::TK_OP_GREATER },
	{ "!", ShaderLanguage::TK_OP_NOT },
	{ "^", ShaderLanguage::TK_OP_BIT_XOR },
	{ "~", ShaderLanguage::TK_OP_BIT_INVERT },
	{ "&", ShaderLanguage::TK_OP_BIT_AND },
	{ "|", ShaderLanguage::TK_OP_BIT_OR },
	{ "*", ShaderLanguage::TK_OP_MUL },
	{ "/", ShaderLanguage::TK_OP_DIV },
	{ "+", ShaderLanguage::TK_OP_ADD },
	{ "-", ShaderLanguage::TK_OP_SUB },
	{ "%", ShaderLanguage::TK_OP_MOD },
	{ "{", ShaderLanguage::TK_CURLY_BRACKET_OPEN },
	{ "}", ShaderLanguage::TK_CURLY_BRACKET_CLOSE },
	{ "[", ShaderLanguage::TK_BRACKET_OPEN },
	{ "]", ShaderLanguage::TK_BRACKET_CLOSE },
	{ "(", ShaderLanguage::TK_PARENTHESIS_OPEN },
	{ ")", ShaderLanguage::TK_PARENTHESIS_CLOSE },
	{ ",", ShaderLanguage::TK_COMMA },
	{ ";", ShaderLanguage::TK_SEMICOLON },
	{ "?", ShaderLanguage::TK_QUESTION },
	{ ":", ShaderLanguage::TK_COLON },
};

static bool continues_number(NumberPhase in_phase, char32_t in_symbol) {
	switch (in_phase) {
		case PHASE_ANY:
			return in_symbol == '.' || in_symbol == 'x' || in_symbol == 'e' || in_symbol == 'f' || in_symbol == 'u' || in_symbol == '-' || in_symbol == '+';
		case PHASE_AFTER_HEX_OR_PERIOD:
			return in_symbol == 'e' || in_symbol == 'f' || in_symbol == 'u';
		case PHASE_EXPONENT:
			return in_symbol == 'f' || in_symbol == '-' || in_symbol == '+';
		case PHASE_AFTER_EXPONENT_SIGN:
			return in_symbol == 'f';
		case PHASE_SUFFIX_READ:
			return false;
	}
	return false;
}

/* Handles a symbol that may extend the literal: the "x", ".", "e", "f", "u" and sign characters. */
static NumberStep take_special_symbol(NumberScan &io_scan, char32_t in_symbol) {
	if (in_symbol == 'x') {
		io_scan.hexa = true;
		io_scan.phase = PHASE_AFTER_HEX_OR_PERIOD;
	} else if (in_symbol == '.') {
		io_scan.period = true;
		io_scan.phase = PHASE_AFTER_HEX_OR_PERIOD;
	} else if (in_symbol == 'e' && !io_scan.hexa) {
		io_scan.exponent = true;
		io_scan.phase = PHASE_EXPONENT;
	} else if (in_symbol == 'f' && !io_scan.hexa) {
		io_scan.float_suffix = true;
		io_scan.suffix_read = true;
		const bool had_float_shape = io_scan.period || io_scan.exponent;
		io_scan.phase = PHASE_SUFFIX_READ;
		return had_float_shape ? STEP_TAKE : STEP_BAD;
	} else if (in_symbol == 'u') {
		io_scan.uint_suffix = true;
		io_scan.suffix_read = true;
		io_scan.phase = PHASE_SUFFIX_READ;
	} else if (in_symbol == '-' || in_symbol == '+') {
		if (!io_scan.exponent) {
			return STEP_STOP;
		}
		io_scan.phase = PHASE_AFTER_EXPONENT_SIGN;
	}
	return STEP_TAKE;
}

static NumberStep step_number(NumberScan &io_scan, char32_t in_symbol) {
	if (is_digit(in_symbol)) {
		io_scan.digit_after_exponent = io_scan.digit_after_exponent || io_scan.exponent;
		return io_scan.suffix_read ? STEP_BAD : STEP_TAKE;
	}
	if (continues_number(io_scan.phase, in_symbol)) {
		return take_special_symbol(io_scan, in_symbol);
	}
	if (io_scan.hexa && is_hex_digit(in_symbol)) {
		return STEP_TAKE;
	}
	return is_ascii_identifier_char(in_symbol) ? STEP_BAD : STEP_STOP;
}

static String bad_number_message(const NumberScan &in_scan) {
	if (in_scan.hexa) {
		return "Invalid (hexadecimal) numeric constant";
	}
	if (in_scan.is_float()) {
		return "Invalid (float) numeric constant";
	}
	if (in_scan.uint_suffix) {
		return "Invalid (unsigned integer) numeric constant";
	}
	return "Invalid (integer) numeric constant";
}

static void strip_suffix(NumberScan &io_scan, NumberResult &io_result) {
	io_scan.text = io_scan.text.left(io_scan.text.length() - 1);
	io_result.consumed += 1;
}

static bool is_well_formed_float(const NumberScan &in_scan) {
	const char32_t last = in_scan.text[in_scan.text.length() - 1];
	const bool exponent_has_digits = !in_scan.exponent || (in_scan.digit_after_exponent && (is_digit(last) || last == 'f'));
	const bool tail_is_valid = in_scan.float_suffix ? last == 'f' : (!in_scan.period || last == '.' || is_digit(last));
	return exponent_has_digits && tail_is_valid;
}

/* Strips the suffix from the text and reports the cursor adjustment through the result. */
static bool finish_number_text(NumberScan &io_scan, NumberResult &io_result) {
	if (io_scan.hexa) {
		if (io_scan.uint_suffix) {
			strip_suffix(io_scan, io_result);
		}
		// "0x" plus eight digits is the longest 32 bit literal.
		return io_scan.text.length() <= 10 && io_scan.text.is_valid_hex_number(true);
	}
	if (io_scan.is_float()) {
		if (!is_well_formed_float(io_scan)) {
			return false;
		}
		if (io_scan.float_suffix) {
			strip_suffix(io_scan, io_result);
		}
		return io_scan.text.is_valid_float();
	}
	if (io_scan.uint_suffix) {
		strip_suffix(io_scan, io_result);
	}
	return io_scan.text.is_valid_int();
}

static NumberResult scan_number(const String &in_code, int in_start) {
	NumberResult result;
	NumberScan scan;
	for (int i = in_start; i <= in_code.length(); i++) {
		const char32_t symbol = String::char_lowercase(i < in_code.length() ? in_code[i] : char32_t(0));
		const NumberStep step = step_number(scan, symbol);
		if (step == STEP_STOP) {
			break;
		}
		if (step == STEP_BAD) {
			result.error = bad_number_message(scan);
			return result;
		}
		scan.text += symbol;
	}
	if (!finish_number_text(scan, result)) {
		result.error = bad_number_message(scan);
		return result;
	}
	result.consumed += scan.text.length();
	result.value = scan.hexa ? double(scan.text.hex_to_int()) : scan.text.to_float();
	if (scan.is_float()) {
		result.type = ShaderLanguage::TK_FLOAT_CONSTANT;
	} else if (scan.uint_suffix) {
		result.type = ShaderLanguage::TK_UINT_CONSTANT;
	}
	return result;
}

} // namespace shader_tokens

char32_t ShaderLanguage::_char_at(int in_offset) const {
	const int index = char_idx + in_offset;
	return index < code.length() ? code[index] : char32_t(0);
}

ShaderLanguage::Token ShaderLanguage::_get_token() {
	Token token;
	while (!_scan_step(token)) {
	}
	return token;
}

bool ShaderLanguage::_scan_step(Token &out_token) {
	char_idx++;
	switch (_char_at(-1)) {
		case 0:
			out_token = _make_token(TK_EOF);
			return true;
		case 0xFFFF:
			// Marks the completion position.
			out_token = _make_token(TK_CURSOR);
			return true;
		case '\n':
			tk_line++;
			return false;
		case ' ':
		case '\t':
		case '\r':
			return false;
		case '"':
			out_token = _scan_string_constant();
			return true;
		case '@':
			return _scan_include_hint(out_token);
		case '/': {
			bool reached_end = false;
			if (_skip_comment(reached_end)) {
				if (reached_end) {
					out_token = _make_token(TK_EOF);
				}
				return reached_end;
			}
			break;
		}
		default:
			break;
	}
	if (!_scan_operator(out_token)) {
		out_token = _scan_word_or_number();
	}
	return true;
}

bool ShaderLanguage::_skip_comment(bool &out_reached_end) {
	// The slash is consumed already, so the cursor sits on the character after it.
	const char32_t kind = _char_at(0);
	out_reached_end = false;
	if (kind == '*') {
		char_idx++;
		while (_char_at(0) != 0) {
			if (_char_at(0) == '*' && _char_at(1) == '/') {
				char_idx += 2;
				return true;
			}
			tk_line += _char_at(0) == '\n' ? 1 : 0;
			char_idx++;
		}
	} else if (kind == '/') {
		while (_char_at(0) != 0) {
			const bool at_newline = _char_at(0) == '\n';
			char_idx++;
			if (at_newline) {
				tk_line++;
				return true;
			}
		}
	} else {
		return false;
	}
	out_reached_end = true;
	return true;
}

bool ShaderLanguage::_scan_operator(Token &out_token) {
	// The first character is consumed already, so it sits one place behind the cursor.
	for (const shader_tokens::OperatorSpelling &spelling : shader_tokens::operator_spellings) {
		int length = 0;
		while (spelling.text[length] != '\0' && _char_at(length - 1) == char32_t(spelling.text[length])) {
			length++;
		}
		if (spelling.text[length] == '\0') {
			char_idx += length - 1;
			out_token = _make_token(spelling.token);
			return true;
		}
	}
	return false;
}

ShaderLanguage::Token ShaderLanguage::_scan_string_constant() {
	String content;
	bool after_backslash = false;
	while (true) {
		const char32_t c = _char_at(0);
		if (c == 0) {
			return _make_token(TK_ERROR, "EOF reached before string termination.");
		}
		if (c == '\n') {
			return _make_token(TK_ERROR, "Unexpected end of string.");
		}
		bool ended = false;
		if (c == '"') {
			if (after_backslash) {
				content += '"';
			}
			ended = !after_backslash;
			after_backslash = false;
		} else if (c == '\\') {
			if (after_backslash) {
				content += '\\';
			}
			after_backslash = !after_backslash;
		} else if (after_backslash) {
			return _make_token(TK_ERROR, "Only \\\" and \\\\ escape characters supported.");
		} else {
			content += c;
		}
		char_idx++;
		if (ended) {
			return _make_token(TK_STRING_CONSTANT, content);
		}
	}
}

String ShaderLanguage::_read_include_path() {
	String path;
	while (_char_at(0) != '\n' && _char_at(0) != 0) {
		path += _char_at(0);
		char_idx++;
	}
	return path;
}

void ShaderLanguage::_enter_include(const String &in_path) {
	include_positions.write[include_positions.size() - 1].line = tk_line;

	const String marker = ">>" + in_path;
	if (include_markers_handled.has(marker)) {
		return;
	}
	include_markers_handled.insert(marker);

	FilePosition entered;
	entered.file = in_path;
	entered.line = 0;
	tk_line = 0;
	include_positions.push_back(entered);
}

String ShaderLanguage::_exit_include(const String &in_path) {
	const String marker = "<<" + in_path;
	if (!include_markers_handled.has(marker)) {
		include_markers_handled.insert(marker);
		if (include_positions.size() == 1) {
			return "Invalid include exit hint @@< without matching enter hint.";
		}
		include_positions.resize(include_positions.size() - 1);
	}
	tk_line = include_positions[include_positions.size() - 1].line - 1;
	return String();
}

bool ShaderLanguage::_scan_include_hint(Token &out_token) {
	const bool is_enter = _char_at(0) == '@' && _char_at(1) == '>';
	const bool is_exit = _char_at(0) == '@' && _char_at(1) == '<';
	String error;
	if (!is_enter && !is_exit) {
		error = "Invalid include enter/exit hint token (@@> and @@<)";
	} else {
		char_idx += 2;
		const String path = _read_include_path();
		if (is_enter) {
			_enter_include(path);
		} else {
			error = _exit_include(path);
		}
	}
	if (error.is_empty()) {
		return false;
	}
	out_token = _make_token(TK_ERROR, error);
	return true;
}

ShaderLanguage::Token ShaderLanguage::_scan_word_or_number() {
	// Not an operator, so give back the character that was consumed.
	char_idx--;
	const char32_t first = _char_at(0);
	if (is_digit(first) || (first == '.' && is_digit(_char_at(1)))) {
		return _scan_number();
	}
	if (first == '.') {
		char_idx++;
		return _make_token(TK_PERIOD);
	}
	if (is_ascii_identifier_char(first)) {
		return _scan_identifier();
	}
	if (first > 32) {
		return _make_token(TK_ERROR, "Tokenizer: Unknown character #" + itos(first) + ": '" + String::chr(first) + "'");
	}
	return _make_token(TK_ERROR, "Tokenizer: Unknown character #" + itos(first));
}

ShaderLanguage::Token ShaderLanguage::_scan_number() {
	const shader_tokens::NumberResult number = shader_tokens::scan_number(code, char_idx);
	char_idx += number.consumed;
	if (!number.error.is_empty()) {
		return _make_token(TK_ERROR, number.error);
	}
	Token token;
	token.type = number.type;
	token.constant = number.value;
	token.line = tk_line;
	return token;
}

ShaderLanguage::Token ShaderLanguage::_scan_identifier() {
	String name;
	while (is_ascii_identifier_char(_char_at(0))) {
		name += _char_at(0);
		char_idx++;
	}
	for (const KeyWord *keyword = keyword_list; keyword->text; keyword++) {
		if (name == keyword->text) {
			return _make_token(keyword->token);
		}
	}
	// Every "dus_" inside an identifier is read as "_".
	return _make_token(TK_IDENTIFIER, name.replace("dus_", "_"));
}
