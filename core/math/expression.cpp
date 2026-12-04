/**************************************************************************/
/*  expression.cpp                                                        */

#include "expression.h"

#include "core/containers/local_vector.h"
#include "core/containers/span.h"
#include "core/object/class_registry.h"
#include "core/string/char_utils.h"

#include <limits>
#include <utility>

/// A parsed expression: a flat array of nodes that refer to each other by position.
/// Children are always added before their parent, so the root is the last node.
class ExpressionProgram final {
public:
	static constexpr int kNoNode = -1;

	enum class NodeKind {
		Input,
		Constant,
		Self,
		Operator,
		Index,
		NamedIndex,
		Array,
		Dictionary,
		Constructor,
		BuiltinFunc,
		Call,
	};

	struct Node {
		explicit Node(NodeKind in_kind) :
				kind(in_kind) {}

		NodeKind kind;
		Variant value; // Constant: the value.
		StringName name; // NamedIndex: the member. Call and BuiltinFunc: the function.
		Variant::Operator op = Variant::OP_MAX; // Operator.
		Variant::Type type = Variant::NIL; // Constructor: the type to build.
		int input_index = 0; // Input: which entry of the input array to read.

		// Operator: the operands. `second` is none for a unary operator.
		// Index: `first` is the indexed value and `second` the key.
		// NamedIndex and Call: `first` is the value that is read or called.
		int first = kNoNode;
		int second = kNoNode;

		// Array: the items. Dictionary: alternating keys and values.
		// Constructor, BuiltinFunc and Call: the arguments.
		LocalVector<int, int> children;
	};

	LocalVector<Node, int> nodes;
	int root = kNoNode;

	int add(Node in_node) {
		nodes.push_back(std::move(in_node));
		return nodes.size() - 1;
	}
};

namespace expression_parts {

using NodeKind = ExpressionProgram::NodeKind;
using Node = ExpressionProgram::Node;
constexpr int kNoNode = ExpressionProgram::kNoNode;

enum class TokenKind {
	End,
	Error,
	BraceOpen,
	BraceClose,
	BracketOpen,
	BracketClose,
	ParenOpen,
	ParenClose,
	Colon,
	Comma,
	Period,
	Skipped, // Only inside the lexer: text that reads as blank space.
	Identifier, // `value` is the name.
	BuiltinFunc, // `value` is the function name.
	BasicType, // `value` is the `Variant::Type` as an int.
	Self,
	Constant, // `value` is the constant.
	Input, // `value` is the input number from `$N`.
	Operator, // `op` is the operator.
};

struct Token {
	TokenKind kind = TokenKind::End;
	Variant value;
	Variant::Operator op = Variant::OP_MAX;
};

/// What the lexer does when a symbol matches.
enum class SymbolAction {
	EmitToken, // Return a token of the entry's kind.
	Skip, // Read the symbol as blank space.
	Fail, // Report the entry's error message.
	ReadString, // The symbol opens a quoted string.
	ReadInput, // The symbol opens an input reference such as `$2`.
	ReadDot, // A member access dot, or the start of a number such as `.5`.
};

struct SymbolEntry {
	const char *text;
	SymbolAction action;
	TokenKind kind;
	Variant::Operator op;
	const char *error;
};

constexpr SymbolEntry operator_symbol(const char *in_text, Variant::Operator in_op) {
	return { in_text, SymbolAction::EmitToken, TokenKind::Operator, in_op, nullptr };
}

constexpr SymbolEntry punctuation(const char *in_text, TokenKind in_kind) {
	return { in_text, SymbolAction::EmitToken, in_kind, Variant::OP_MAX, nullptr };
}

constexpr SymbolEntry special_symbol(const char *in_text, SymbolAction in_action, const char *in_error = nullptr) {
	return { in_text, in_action, TokenKind::Error, Variant::OP_MAX, in_error };
}

// A two-character symbol must come before the one-character symbol it starts with,
// so that `>=` is never read as `>` and `=`.
constexpr SymbolEntry kFullSymbols[] = {
	operator_symbol("==", Variant::OP_EQUAL),
	operator_symbol("!=", Variant::OP_NOT_EQUAL),
	operator_symbol(">=", Variant::OP_GREATER_EQUAL),
	operator_symbol(">>", Variant::OP_SHIFT_RIGHT),
	operator_symbol("<=", Variant::OP_LESS_EQUAL),
	operator_symbol("<<", Variant::OP_SHIFT_LEFT),
	operator_symbol("**", Variant::OP_POWER),
	operator_symbol("&&", Variant::OP_AND),
	operator_symbol("||", Variant::OP_OR),
	special_symbol("=", SymbolAction::Fail, "Expected '='"),
	punctuation("{", TokenKind::BraceOpen),
	punctuation("}", TokenKind::BraceClose),
	punctuation("[", TokenKind::BracketOpen),
	punctuation("]", TokenKind::BracketClose),
	punctuation("(", TokenKind::ParenOpen),
	punctuation(")", TokenKind::ParenClose),
	punctuation(",", TokenKind::Comma),
	punctuation(":", TokenKind::Colon),
	special_symbol(".", SymbolAction::ReadDot),
	special_symbol("$", SymbolAction::ReadInput),
	special_symbol("'", SymbolAction::ReadString),
	special_symbol("\"", SymbolAction::ReadString),
	operator_symbol("!", Variant::OP_NOT),
	operator_symbol(">", Variant::OP_GREATER),
	operator_symbol("<", Variant::OP_LESS),
	operator_symbol("+", Variant::OP_ADD),
	operator_symbol("-", Variant::OP_SUBTRACT),
	operator_symbol("*", Variant::OP_MULTIPLY),
	operator_symbol("/", Variant::OP_DIVIDE),
	operator_symbol("%", Variant::OP_MODULE),
	operator_symbol("&", Variant::OP_BIT_AND),
	operator_symbol("|", Variant::OP_BIT_OR),
	operator_symbol("^", Variant::OP_BIT_XOR),
	operator_symbol("~", Variant::OP_BIT_NEGATE),
};

// Conditions have no bitwise xor or invert. Those two characters have always read as
// blank space there, so a stray one does not turn a working condition into an error.
constexpr SymbolEntry kConditionSymbols[] = {
	operator_symbol("==", Variant::OP_EQUAL),
	operator_symbol("!=", Variant::OP_NOT_EQUAL),
	operator_symbol(">=", Variant::OP_GREATER_EQUAL),
	operator_symbol(">>", Variant::OP_SHIFT_RIGHT),
	operator_symbol("<=", Variant::OP_LESS_EQUAL),
	operator_symbol("<<", Variant::OP_SHIFT_LEFT),
	operator_symbol("&&", Variant::OP_AND),
	operator_symbol("||", Variant::OP_OR),
	special_symbol("=", SymbolAction::Fail, "Expected '='."),
	punctuation("(", TokenKind::ParenOpen),
	punctuation(")", TokenKind::ParenClose),
	operator_symbol("!", Variant::OP_NOT),
	operator_symbol(">", Variant::OP_GREATER),
	operator_symbol("<", Variant::OP_LESS),
	operator_symbol("+", Variant::OP_ADD),
	operator_symbol("-", Variant::OP_SUBTRACT),
	operator_symbol("*", Variant::OP_MULTIPLY),
	operator_symbol("/", Variant::OP_DIVIDE),
	operator_symbol("%", Variant::OP_MODULE),
	operator_symbol("&", Variant::OP_BIT_AND),
	operator_symbol("|", Variant::OP_BIT_OR),
	special_symbol("^", SymbolAction::Skip),
	special_symbol("~", SymbolAction::Skip),
};

struct KeywordEntry {
	const char *word;
	TokenKind kind;
	Variant::Operator op;
};

constexpr KeywordEntry kKeywords[] = {
	{ "in", TokenKind::Operator, Variant::OP_IN },
	{ "not", TokenKind::Operator, Variant::OP_NOT },
	{ "or", TokenKind::Operator, Variant::OP_OR },
	{ "and", TokenKind::Operator, Variant::OP_AND },
	{ "self", TokenKind::Self, Variant::OP_MAX },
};

struct NamedConstant {
	const char *word;
	Variant::Type type; // `NIL`, `BOOL` or `FLOAT`.
	double number; // Ignored for `NIL`. For `BOOL`, non-zero means true.
};

// The two boolean constants come first: conditions accept only those.
constexpr NamedConstant kNamedConstants[] = {
	{ "true", Variant::BOOL, 1.0 },
	{ "false", Variant::BOOL, 0.0 },
	{ "null", Variant::NIL, 0.0 },
	{ "PI", Variant::FLOAT, Math::PI },
	{ "TAU", Variant::FLOAT, Math::TAU },
	{ "INF", Variant::FLOAT, Math::INF },
	{ "NAN", Variant::FLOAT, Math::NaN },
};

constexpr int kBooleanConstantCount = 2;
constexpr const char *kConditionFloatError = "Floating-point number operations are not supported by the shader preprocessor.";

constexpr const char *kUnterminatedString = "Unterminated String";
constexpr const char *kUnpairedLead = "Invalid UTF-16 sequence in string, unpaired lead surrogate";
constexpr const char *kUnpairedTrail = "Invalid UTF-16 sequence in string, unpaired trail surrogate";

Variant make_named_constant(const NamedConstant &in_constant) {
	switch (in_constant.type) {
		case Variant::NIL:
			return Variant();
		case Variant::BOOL:
			return Variant(in_constant.number != 0.0);
		default:
			return Variant(in_constant.number);
	}
}

struct EscapeEntry {
	char32_t letter;
	char32_t code;
};

constexpr EscapeEntry kSimpleEscapes[] = { { 'b', 8 }, { 't', 9 }, { 'n', 10 }, { 'f', 12 }, { 'r', 13 } };

/// Any other escaped letter stands for itself, so `\"` is a quote.
char32_t decode_simple_escape(char32_t in_letter) {
	for (const EscapeEntry &entry : kSimpleEscapes) {
		if (entry.letter == in_letter) {
			return entry.code;
		}
	}
	return in_letter;
}

char32_t hex_digit_value(char32_t in_digit) {
	if (is_digit(in_digit)) {
		return in_digit - '0';
	}
	return (in_digit | 0x20) - 'a' + 10;
}

constexpr bool is_lead_surrogate(char32_t in_code) {
	return (in_code & 0xfffffc00) == 0xd800;
}

constexpr bool is_trail_surrogate(char32_t in_code) {
	return (in_code & 0xfffffc00) == 0xdc00;
}

constexpr char32_t combine_surrogates(char32_t in_lead, char32_t in_trail) {
	return 0x10000 + ((in_lead - 0xd800) << 10) + (in_trail - 0xdc00);
}

/// The words, symbols and literals the lexer accepts for one syntax.
struct LexerRules {
	Span<SymbolEntry> symbols;
	Span<KeywordEntry> keywords;
	Span<NamedConstant> constants;
	/// Reported for a float literal. Null when float literals are allowed.
	const char *float_error;
	/// Whether type names such as `Vector2` and utility functions such as `max` are recognized.
	/// When not, they read as plain identifiers.
	bool names_types_and_functions;
};

const LexerRules &get_lexer_rules(ExpressionSyntax in_syntax) {
	static const LexerRules full = { kFullSymbols, kKeywords, kNamedConstants, nullptr, true };
	static const LexerRules conditions = { kConditionSymbols, {}, { kNamedConstants, kBooleanConstantCount }, kConditionFloatError, false };
	return in_syntax == ExpressionSyntax::Full ? full : conditions;
}

/// Decides where a number literal ends. The first character is always accepted.
class NumberScan {
public:
	explicit NumberScan(char32_t in_char_after_first) :
			char_after_first(in_char_after_first) {}

	/// Takes the character into the literal if it belongs there. Returns whether it did.
	bool take(char32_t in_char) {
		const bool is_first = at_first;
		at_first = false;
		switch (part) {
			case Part::Integer:
				return take_integer_char(in_char, is_first);
			case Part::Binary:
				return take_prefixed_char(in_char, 'b', is_binary_digit(in_char), saw_binary_prefix);
			case Part::Hex:
				return take_prefixed_char(in_char, 'x', is_hex_digit(in_char), saw_hex_prefix);
			case Part::Fraction:
				return take_fraction_char(in_char);
			case Part::Exponent:
				return take_exponent_char(in_char);
		}
		return false;
	}

	bool is_float_literal() const { return is_float; }

	Variant value_of(const String &in_digits) const {
		if (is_float) {
			return in_digits.to_float();
		}
		if (saw_binary_prefix) {
			return in_digits.bin_to_int();
		}
		if (saw_hex_prefix) {
			return in_digits.hex_to_int();
		}
		return in_digits.to_int();
	}

private:
	enum class Part { Integer,
		Binary,
		Hex,
		Fraction,
		Exponent };

	static bool is_letter(char32_t in_char, char32_t in_lower) {
		return in_char == in_lower || in_char == (in_lower & ~0x20u);
	}

	bool take_integer_char(char32_t in_char, bool in_is_first) {
		if (is_digit(in_char)) {
			if (in_is_first && in_char == '0') {
				// `0b` and `0x` start a binary or hex literal.
				if (is_letter(char_after_first, 'b')) {
					part = Part::Binary;
				} else if (is_letter(char_after_first, 'x')) {
					part = Part::Hex;
				}
			}
			return true;
		}
		if (in_char == '.') {
			part = Part::Fraction;
			is_float = true;
			return true;
		}
		if (is_letter(in_char, 'e')) {
			part = Part::Exponent;
			is_float = true;
			return true;
		}
		return false;
	}

	// Binary and hex literals share one rule: once the prefix letter is in, only digits follow.
	static bool take_prefixed_char(char32_t in_char, char32_t in_prefix_letter, bool in_is_digit, bool &io_saw_prefix) {
		if (io_saw_prefix && !in_is_digit) {
			return false;
		}
		if (is_letter(in_char, in_prefix_letter)) {
			io_saw_prefix = true;
		}
		return true;
	}

	bool take_fraction_char(char32_t in_char) {
		if (is_letter(in_char, 'e')) {
			part = Part::Exponent;
			return true;
		}
		return is_digit(in_char);
	}

	bool take_exponent_char(char32_t in_char) {
		if (is_digit(in_char)) {
			saw_exponent_digit = true;
			return true;
		}
		const bool is_sign = in_char == '-' || in_char == '+';
		if (is_sign && !saw_exponent_sign && !saw_exponent_digit) {
			saw_exponent_sign = true;
			return true;
		}
		return false;
	}

	Part part = Part::Integer;
	const char32_t char_after_first;
	bool at_first = true;
	bool is_float = false;
	bool saw_binary_prefix = false;
	bool saw_hex_prefix = false;
	bool saw_exponent_sign = false;
	bool saw_exponent_digit = false;
};

/// Cuts expression text into tokens. Reading never runs past the end: the end of the
/// text reads as character 0. Only the first error is kept, later ones are ignored.
class TokenStream {
public:
	TokenStream(const String &in_text, const LexerRules &in_rules) :
			text(in_text), length(in_text.length()), rules(in_rules) {}

	/// Consumes and returns the next token. A lexical error gives a token of kind `Error`.
	Token next();

	int mark() const { return pos; }
	void rewind(int in_mark) { pos = in_mark; }

	bool failed() const { return has_error; }
	const String &error() const { return error_text; }

	/// Keeps the message if it is the first one. Always returns false so callers can `return fail(...)`.
	bool fail(const String &in_message) {
		if (!has_error) {
			error_text = in_message;
			has_error = true;
		}
		return false;
	}

private:
	char32_t peek() const { return pos < length ? text[pos] : 0; }
	char32_t read() { return pos < length ? text[pos++] : 0; }

	const SymbolEntry *find_symbol(char32_t in_first) const;
	Token scan_token(char32_t in_first);
	Token scan_symbol(const SymbolEntry &in_symbol, char32_t in_first);
	Token scan_input();
	Token scan_number(char32_t in_first);
	Token scan_word(char32_t in_first);
	Token scan_string(char32_t in_quote);
	bool read_escape(char32_t &r_code);
	bool read_hex_escape(int in_digits, char32_t &r_code);
	bool append_escaped(String &r_content, char32_t &r_pending_lead, char32_t in_code);
	bool append_plain(String &r_content, char32_t in_pending_lead, char32_t in_char);

	Token error_token(const String &in_message) {
		fail(in_message);
		return Token{ TokenKind::Error, Variant(), Variant::OP_MAX };
	}

	String text;
	int length;
	const LexerRules &rules;
	int pos = 0;
	String error_text;
	bool has_error = false;
};

Token TokenStream::next() {
	while (true) {
		char32_t c = read();
		while (c != 0 && c <= 32) {
			c = read();
		}
		const Token token = scan_token(c);
		if (token.kind != TokenKind::Skipped) {
			return token;
		}
	}
}

const SymbolEntry *TokenStream::find_symbol(char32_t in_first) const {
	for (const SymbolEntry &symbol : rules.symbols) {
		const bool second_matches = symbol.text[1] == 0 || char32_t(symbol.text[1]) == peek();
		if (char32_t(symbol.text[0]) == in_first && second_matches) {
			return &symbol;
		}
	}
	return nullptr;
}

Token TokenStream::scan_token(char32_t in_first) {
	if (in_first == 0) {
		return Token{ TokenKind::End, Variant(), Variant::OP_MAX };
	}
	if (const SymbolEntry *symbol = find_symbol(in_first)) {
		return scan_symbol(*symbol, in_first);
	}
	if (is_digit(in_first)) {
		return scan_number(in_first);
	}
	if (is_unicode_identifier_start(in_first)) {
		return scan_word(in_first);
	}
	return error_token("Unexpected character.");
}

Token TokenStream::scan_symbol(const SymbolEntry &in_symbol, char32_t in_first) {
	if (in_symbol.text[1] != 0) {
		pos++;
	}
	switch (in_symbol.action) {
		case SymbolAction::EmitToken:
			return Token{ in_symbol.kind, Variant(), in_symbol.op };
		case SymbolAction::Skip:
			return Token{ TokenKind::Skipped, Variant(), Variant::OP_MAX };
		case SymbolAction::Fail:
			return error_token(in_symbol.error);
		case SymbolAction::ReadString:
			return scan_string(in_first);
		case SymbolAction::ReadInput:
			return scan_input();
		case SymbolAction::ReadDot:
			return is_digit(peek()) ? scan_number(in_first) : Token{ TokenKind::Period, Variant(), Variant::OP_MAX };
	}
	return error_token("Unexpected character.");
}

Token TokenStream::scan_input() {
	if (!is_digit(peek())) {
		return error_token("Expected number after '$'");
	}
	// Unsigned arithmetic so that a very long number wraps instead of overflowing.
	uint32_t number = 0;
	while (is_digit(peek())) {
		number = number * 10 + uint32_t(read() - '0');
	}
	return Token{ TokenKind::Input, Variant(int(number)), Variant::OP_MAX };
}

Token TokenStream::scan_number(char32_t in_first) {
	NumberScan scan(peek());
	String digits;
	scan.take(in_first);
	digits += in_first;
	while (scan.take(peek())) {
		digits += read();
	}
	if (scan.is_float_literal() && rules.float_error) {
		return error_token(rules.float_error);
	}
	return Token{ TokenKind::Constant, scan.value_of(digits), Variant::OP_MAX };
}

Token TokenStream::scan_word(char32_t in_first) {
	String word = String::chr(in_first);
	while (is_unicode_identifier_continue(peek())) {
		word += read();
	}
	// A word that ends the text steps back one character, so that last character is
	// read again as the start of the next token. Results such as the one for `a not`
	// depend on this, so it stays.
	if (pos == length) {
		pos--;
	}

	for (const KeywordEntry &keyword : rules.keywords) {
		if (word == keyword.word) {
			return Token{ keyword.kind, Variant(), keyword.op };
		}
	}
	for (const NamedConstant &constant : rules.constants) {
		if (word == constant.word) {
			return Token{ TokenKind::Constant, make_named_constant(constant), Variant::OP_MAX };
		}
	}
	if (rules.names_types_and_functions) {
		const Variant::Type type = Variant::get_type_by_name(word);
		if (type < Variant::VARIANT_MAX) {
			return Token{ TokenKind::BasicType, Variant(int(type)), Variant::OP_MAX };
		}
		if (Variant::has_utility_function(word)) {
			return Token{ TokenKind::BuiltinFunc, Variant(word), Variant::OP_MAX };
		}
	}
	return Token{ TokenKind::Identifier, Variant(word), Variant::OP_MAX };
}

Token TokenStream::scan_string(char32_t in_quote) {
	String content;
	// A lead surrogate escape waits here for the trail surrogate that must follow it.
	char32_t pending_lead = 0;
	while (true) {
		const char32_t c = read();
		if (c == 0) {
			return error_token(kUnterminatedString);
		}
		if (c == in_quote) {
			break;
		}
		bool ok = true;
		if (c == '\\') {
			char32_t code = 0;
			ok = read_escape(code) && append_escaped(content, pending_lead, code);
		} else {
			ok = append_plain(content, pending_lead, c);
		}
		if (!ok) {
			return Token{ TokenKind::Error, Variant(), Variant::OP_MAX };
		}
	}
	if (pending_lead != 0) {
		return error_token(kUnpairedLead);
	}
	return Token{ TokenKind::Constant, Variant(content), Variant::OP_MAX };
}

bool TokenStream::read_escape(char32_t &r_code) {
	const char32_t letter = read();
	if (letter == 0) {
		return fail(kUnterminatedString);
	}
	if (letter == 'u' || letter == 'U') {
		return read_hex_escape(letter == 'U' ? 6 : 4, r_code);
	}
	r_code = decode_simple_escape(letter);
	return true;
}

bool TokenStream::read_hex_escape(int in_digits, char32_t &r_code) {
	char32_t code = 0;
	for (int i = 0; i < in_digits; i++) {
		const char32_t c = read();
		if (c == 0) {
			return fail(kUnterminatedString);
		}
		if (!is_hex_digit(c)) {
			return fail("Malformed hex constant in string");
		}
		code = (code << 4) | hex_digit_value(c);
	}
	r_code = code;
	return true;
}

bool TokenStream::append_escaped(String &r_content, char32_t &r_pending_lead, char32_t in_code) {
	char32_t code = in_code;
	if (is_lead_surrogate(code)) {
		if (r_pending_lead != 0) {
			return fail(kUnpairedLead);
		}
		r_pending_lead = code;
		return true;
	}
	if (is_trail_surrogate(code)) {
		if (r_pending_lead == 0) {
			return fail(kUnpairedTrail);
		}
		code = combine_surrogates(r_pending_lead, code);
		r_pending_lead = 0;
	} else if (r_pending_lead != 0) {
		return fail(kUnpairedLead);
	}
	r_content += code;
	return true;
}

bool TokenStream::append_plain(String &r_content, char32_t in_pending_lead, char32_t in_char) {
	if (in_pending_lead != 0) {
		return fail(kUnpairedLead);
	}
	r_content += in_char;
	return true;
}

/// How tightly an operator binds. A lower rank binds tighter.
struct Precedence {
	Variant::Operator op;
	int rank;
	bool is_unary;
};

constexpr Precedence kPrecedence[] = {
	{ Variant::OP_POWER, 0, false },
	{ Variant::OP_BIT_NEGATE, 1, true },
	{ Variant::OP_NEGATE, 2, true },
	{ Variant::OP_MULTIPLY, 3, false },
	{ Variant::OP_DIVIDE, 3, false },
	{ Variant::OP_MODULE, 3, false },
	{ Variant::OP_ADD, 4, false },
	{ Variant::OP_SUBTRACT, 4, false },
	{ Variant::OP_SHIFT_LEFT, 5, false },
	{ Variant::OP_SHIFT_RIGHT, 5, false },
	{ Variant::OP_BIT_AND, 6, false },
	{ Variant::OP_BIT_XOR, 7, false },
	{ Variant::OP_BIT_OR, 8, false },
	{ Variant::OP_LESS, 9, false },
	{ Variant::OP_LESS_EQUAL, 9, false },
	{ Variant::OP_GREATER, 9, false },
	{ Variant::OP_GREATER_EQUAL, 9, false },
	{ Variant::OP_EQUAL, 9, false },
	{ Variant::OP_NOT_EQUAL, 9, false },
	{ Variant::OP_IN, 11, false },
	{ Variant::OP_NOT, 12, true },
	{ Variant::OP_AND, 13, false },
	{ Variant::OP_OR, 14, false },
};

const Precedence *find_precedence(Variant::Operator in_op) {
	for (const Precedence &entry : kPrecedence) {
		if (entry.op == in_op) {
			return &entry;
		}
	}
	return nullptr;
}

/// A `-` or `not` in front of an operand is a prefix operator. Returns `OP_MAX` for any other token.
Variant::Operator find_prefix_operator(const Token &in_token) {
	if (in_token.kind != TokenKind::Operator) {
		return Variant::OP_MAX;
	}
	if (in_token.op == Variant::OP_SUBTRACT) {
		return Variant::OP_NEGATE;
	}
	return in_token.op == Variant::OP_NOT ? Variant::OP_NOT : Variant::OP_MAX;
}

/// One entry of the flat operand and operator sequence that `Parser::reduce()` folds into a tree.
struct Term {
	bool is_operator = false;
	Variant::Operator op = Variant::OP_MAX;
	int node = kNoNode;

	static Term operand(int in_node) {
		Term term;
		term.node = in_node;
		return term;
	}

	static Term operator_term(Variant::Operator in_op) {
		Term term;
		term.is_operator = true;
		term.op = in_op;
		return term;
	}
};

using TermList = LocalVector<Term, int>;
using NodeList = LocalVector<int, int>;

class Parser {
public:
	Parser(const String &in_text, const LexerRules &in_rules, const Vector<String> &in_input_names, ExpressionProgram &r_program) :
			stream(in_text, in_rules), input_names(in_input_names), program(r_program) {}

	/// Parses the whole text into the program. Returns false and keeps the reason in `error()` on failure.
	bool run() {
		program.root = parse_expression();
		return program.root != kNoNode && !stream.failed();
	}

	const String &error() const { return stream.error(); }

private:
	int parse_expression();
	int parse_operand(const Token &in_token);
	int parse_postfix(int in_operand);
	int parse_dictionary();
	int parse_array();
	int parse_group();
	int parse_identifier(const Token &in_token);
	int parse_constructor(const Token &in_token);
	int parse_builtin_call(const Token &in_token);
	int parse_index(int in_base);
	int parse_member(int in_base);
	int parse_call(int in_base, const StringName &in_method);
	bool parse_item(NodeList &r_children);
	bool parse_entry(NodeList &r_children);

	template <typename ParseItem>
	bool parse_list(TokenKind in_close, const char *in_separator_error, ParseItem in_parse_item);

	int find_input(const String &in_name) const;
	int add_leaf(NodeKind in_kind);

	int reduce(TermList &r_terms);
	bool fold_next(TermList &r_terms);
	int fold_unary(TermList &r_terms, int in_at);
	bool fold_binary(TermList &r_terms, int in_at);

	TokenStream stream;
	const Vector<String> &input_names;
	ExpressionProgram &program;
};

int Parser::parse_expression() {
	TermList terms;
	while (true) {
		Token token = stream.next();
		if (stream.failed()) {
			return kNoNode;
		}

		const Variant::Operator prefix = find_prefix_operator(token);
		if (prefix != Variant::OP_MAX) {
			terms.push_back(Term::operator_term(prefix));
			continue;
		}

		int operand = parse_operand(token);
		if (operand != kNoNode) {
			operand = parse_postfix(operand);
		}
		if (operand == kNoNode) {
			return kNoNode;
		}
		terms.push_back(Term::operand(operand));

		// An operator continues the expression. Anything else belongs to the caller.
		const int after_operand = stream.mark();
		token = stream.next();
		if (stream.failed()) {
			return kNoNode;
		}
		if (token.kind != TokenKind::Operator) {
			stream.rewind(after_operand);
			break;
		}
		terms.push_back(Term::operator_term(token.op));
	}
	return reduce(terms);
}

int Parser::parse_operand(const Token &in_token) {
	switch (in_token.kind) {
		case TokenKind::BraceOpen:
			return parse_dictionary();
		case TokenKind::BracketOpen:
			return parse_array();
		case TokenKind::ParenOpen:
			return parse_group();
		case TokenKind::Identifier:
			return parse_identifier(in_token);
		case TokenKind::Input: {
			Node node(NodeKind::Input);
			node.input_index = in_token.value;
			return program.add(std::move(node));
		}
		case TokenKind::Self:
			return add_leaf(NodeKind::Self);
		case TokenKind::Constant: {
			Node node(NodeKind::Constant);
			node.value = in_token.value;
			return program.add(std::move(node));
		}
		case TokenKind::BasicType:
			return parse_constructor(in_token);
		case TokenKind::BuiltinFunc:
			return parse_builtin_call(in_token);
		default:
			stream.fail("Expected expression.");
			return kNoNode;
	}
}

int Parser::add_leaf(NodeKind in_kind) {
	return program.add(Node(in_kind));
}

/// Reads any number of `[key]`, `.member` and `.method(args)` suffixes after an operand.
int Parser::parse_postfix(int in_operand) {
	int operand = in_operand;
	while (true) {
		const int before = stream.mark();
		const Token token = stream.next();
		if (stream.failed()) {
			return kNoNode;
		}
		if (token.kind == TokenKind::BracketOpen) {
			operand = parse_index(operand);
		} else if (token.kind == TokenKind::Period) {
			operand = parse_member(operand);
		} else {
			stream.rewind(before);
			return operand;
		}
		if (operand == kNoNode) {
			return kNoNode;
		}
	}
}

bool Parser::parse_item(NodeList &r_children) {
	const int item = parse_expression();
	if (item == kNoNode) {
		return false;
	}
	r_children.push_back(item);
	return true;
}

bool Parser::parse_entry(NodeList &r_children) {
	if (!parse_item(r_children)) {
		return false;
	}
	if (stream.next().kind != TokenKind::Colon) {
		return stream.fail("Expected ':'");
	}
	return parse_item(r_children);
}

/// Parses `item, item, ...` up to and including the closing token. A trailing comma is allowed.
template <typename ParseItem>
bool Parser::parse_list(TokenKind in_close, const char *in_separator_error, ParseItem in_parse_item) {
	while (true) {
		const int item_start = stream.mark();
		if (stream.next().kind == in_close) {
			return true;
		}
		if (stream.failed()) {
			return false;
		}
		stream.rewind(item_start);
		if (!in_parse_item()) {
			return false;
		}

		const TokenKind separator = stream.next().kind;
		if (separator == in_close) {
			return true;
		}
		if (separator != TokenKind::Comma) {
			return stream.fail(in_separator_error);
		}
	}
}

int Parser::parse_dictionary() {
	Node node(NodeKind::Dictionary);
	if (!parse_list(TokenKind::BraceClose, "Expected ',' or '}'", [&] { return parse_entry(node.children); })) {
		return kNoNode;
	}
	return program.add(std::move(node));
}

int Parser::parse_array() {
	Node node(NodeKind::Array);
	if (!parse_list(TokenKind::BracketClose, "Expected ',' or ']'", [&] { return parse_item(node.children); })) {
		return kNoNode;
	}
	return program.add(std::move(node));
}

int Parser::parse_group() {
	const int inner = parse_expression();
	if (inner == kNoNode) {
		return kNoNode;
	}
	if (stream.next().kind != TokenKind::ParenClose) {
		stream.fail("Expected ')'");
		return kNoNode;
	}
	return inner;
}

int Parser::find_input(const String &in_name) const {
	for (int i = 0; i < input_names.size(); i++) {
		if (input_names[i] == in_name) {
			return i;
		}
	}
	return -1;
}

/// A bare name is a call on the base object when `(` follows, else an input or a member of the base object.
int Parser::parse_identifier(const Token &in_token) {
	const String name = in_token.value;
	const int after_name = stream.mark();
	const Token lookahead = stream.next();
	if (stream.failed()) {
		return kNoNode;
	}
	if (lookahead.kind == TokenKind::ParenOpen) {
		return parse_call(add_leaf(NodeKind::Self), name);
	}
	stream.rewind(after_name);

	const int input = find_input(name);
	if (input != -1) {
		Node node(NodeKind::Input);
		node.input_index = input;
		return program.add(std::move(node));
	}
	Node node(NodeKind::NamedIndex);
	node.first = add_leaf(NodeKind::Self);
	node.name = name;
	return program.add(std::move(node));
}

int Parser::parse_constructor(const Token &in_token) {
	const Variant::Type type = Variant::Type(int(in_token.value));
	if (stream.next().kind != TokenKind::ParenOpen) {
		stream.fail("Expected '('");
		return kNoNode;
	}
	Node node(NodeKind::Constructor);
	node.type = type;
	if (!parse_list(TokenKind::ParenClose, "Expected ',' or ')'", [&] { return parse_item(node.children); })) {
		return kNoNode;
	}
	return program.add(std::move(node));
}

int Parser::parse_builtin_call(const Token &in_token) {
	const StringName function = in_token.value;
	if (stream.next().kind != TokenKind::ParenOpen) {
		stream.fail("Expected '('");
		return kNoNode;
	}
	Node node(NodeKind::BuiltinFunc);
	node.name = function;
	if (!parse_list(TokenKind::ParenClose, "Expected ',' or ')'", [&] { return parse_item(node.children); })) {
		return kNoNode;
	}

	if (!Variant::is_utility_function_vararg(function)) {
		const int expected = Variant::get_utility_function_argument_count(function);
		if (expected != node.children.size()) {
			stream.fail("Builtin func '" + String(function) + "' expects " + itos(expected) + " argument(s).");
			return kNoNode;
		}
	}
	return program.add(std::move(node));
}

int Parser::parse_index(int in_base) {
	const int key = parse_expression();
	if (key == kNoNode) {
		return kNoNode;
	}
	if (stream.next().kind != TokenKind::BracketClose) {
		stream.fail("Expected ']' at end of index.");
		return kNoNode;
	}
	Node node(NodeKind::Index);
	node.first = in_base;
	node.second = key;
	return program.add(std::move(node));
}

int Parser::parse_member(int in_base) {
	const Token name_token = stream.next();
	if (name_token.kind != TokenKind::Identifier && name_token.kind != TokenKind::BuiltinFunc) {
		stream.fail("Expected identifier after '.'");
		return kNoNode;
	}
	const StringName name = name_token.value;

	const int after_name = stream.mark();
	const Token lookahead = stream.next();
	if (stream.failed()) {
		return kNoNode;
	}
	if (lookahead.kind == TokenKind::ParenOpen) {
		return parse_call(in_base, name);
	}
	stream.rewind(after_name);

	Node node(NodeKind::NamedIndex);
	node.first = in_base;
	node.name = name;
	return program.add(std::move(node));
}

/// Parses the arguments after the `(` of a method call on `in_base`.
int Parser::parse_call(int in_base, const StringName &in_method) {
	Node node(NodeKind::Call);
	node.first = in_base;
	node.name = in_method;
	if (!parse_list(TokenKind::ParenClose, "Expected ',' or ')'", [&] { return parse_item(node.children); })) {
		return kNoNode;
	}
	return program.add(std::move(node));
}

/// Folds the flat operand and operator sequence into one tree, binding the tightest operator first.
int Parser::reduce(TermList &r_terms) {
	while (r_terms.size() > 1) {
		if (!fold_next(r_terms)) {
			return kNoNode;
		}
	}
	return r_terms[0].node;
}

bool Parser::fold_next(TermList &r_terms) {
	int tightest = -1;
	int best_rank = std::numeric_limits<int>::max();
	bool is_unary = false;
	for (int i = 0; i < r_terms.size(); i++) {
		if (!r_terms[i].is_operator) {
			continue;
		}
		const Precedence *precedence = find_precedence(r_terms[i].op);
		if (!precedence) {
			return stream.fail("Parser bug, invalid operator in expression: " + itos(r_terms[i].op));
		}
		// Strict comparison, so the leftmost of equally tight operators folds first.
		if (precedence->rank < best_rank) {
			tightest = i;
			best_rank = precedence->rank;
			is_unary = precedence->is_unary;
		}
	}
	if (tightest == -1) {
		stream.fail("Yet another parser bug....");
		RETURN_VALUE_AFTER_ERROR(false);
	}
	return is_unary ? fold_unary(r_terms, tightest) != kNoNode : fold_binary(r_terms, tightest);
}

/// Applies the run of prefix operators that starts at `in_at` to the operand after the run.
int Parser::fold_unary(TermList &r_terms, int in_at) {
	int operand_at = in_at;
	while (r_terms[operand_at].is_operator) {
		operand_at++;
		if (operand_at == r_terms.size()) {
			stream.fail("Unexpected end of expression...");
			return kNoNode;
		}
	}

	// The operator closest to the operand applies first.
	for (int i = operand_at - 1; i >= in_at; i--) {
		Node node(NodeKind::Operator);
		node.op = r_terms[i].op;
		node.first = r_terms[i + 1].node;
		r_terms[i] = Term::operand(program.add(std::move(node)));
		r_terms.remove_at(i + 1);
	}
	return r_terms[in_at].node;
}

bool Parser::fold_binary(TermList &r_terms, int in_at) {
	if (in_at < 1 || in_at >= r_terms.size() - 1) {
		stream.fail("Parser bug...");
		RETURN_VALUE_AFTER_ERROR(false);
	}
	if (r_terms[in_at - 1].is_operator) {
		stream.fail("Parser bug...");
		RETURN_VALUE_AFTER_ERROR(false);
	}
	// An operator cannot be followed by a prefix operator here. Prefix operators bind
	// tighter than the binary ones, so they were folded away before we got this far.
	if (r_terms[in_at + 1].is_operator) {
		return stream.fail("Unexpected two consecutive operators.");
	}

	Node node(NodeKind::Operator);
	node.op = r_terms[in_at].op;
	node.first = r_terms[in_at - 1].node;
	node.second = r_terms[in_at + 1].node;
	r_terms[in_at - 1] = Term::operand(program.add(std::move(node)));
	r_terms.remove_at(in_at);
	r_terms.remove_at(in_at);
	return true;
}

/// Evaluated argument values, with a pointer array in the shape that `Variant` calls expect.
struct Arguments {
	LocalVector<Variant, int> values;
	LocalVector<const Variant *, int> pointers;
};

class Evaluator {
public:
	Evaluator(const ExpressionProgram &in_program, const Array &in_inputs, Object *in_base, bool in_const_calls_only) :
			program(in_program), inputs(in_inputs), base(in_base), const_calls_only(in_const_calls_only) {}

	/// Evaluates one node into `r_value`. Returns false and keeps the reason in `error()` on failure.
	bool evaluate(int in_node, Variant &r_value);

	const String &error() const { return error_text; }

private:
	bool evaluate_input(const Node &in_node, Variant &r_value);
	bool evaluate_self(Variant &r_value);
	bool evaluate_operator(const Node &in_node, Variant &r_value);
	bool evaluate_index(const Node &in_node, Variant &r_value);
	bool evaluate_named_index(const Node &in_node, Variant &r_value);
	bool evaluate_array(const Node &in_node, Variant &r_value);
	bool evaluate_dictionary(const Node &in_node, Variant &r_value);
	bool evaluate_constructor(const Node &in_node, Variant &r_value);
	bool evaluate_builtin_func(const Node &in_node, Variant &r_value);
	bool evaluate_call(const Node &in_node, Variant &r_value);
	bool evaluate_arguments(const NodeList &in_nodes, Arguments &r_arguments);

	const ExpressionProgram &program;
	const Array &inputs;
	Object *base;
	bool const_calls_only;
	String error_text;
};

bool Evaluator::evaluate(int in_node, Variant &r_value) {
	const Node &node = program.nodes[in_node];
	switch (node.kind) {
		case NodeKind::Input:
			return evaluate_input(node, r_value);
		case NodeKind::Constant:
			r_value = node.value;
			return true;
		case NodeKind::Self:
			return evaluate_self(r_value);
		case NodeKind::Operator:
			return evaluate_operator(node, r_value);
		case NodeKind::Index:
			return evaluate_index(node, r_value);
		case NodeKind::NamedIndex:
			return evaluate_named_index(node, r_value);
		case NodeKind::Array:
			return evaluate_array(node, r_value);
		case NodeKind::Dictionary:
			return evaluate_dictionary(node, r_value);
		case NodeKind::Constructor:
			return evaluate_constructor(node, r_value);
		case NodeKind::BuiltinFunc:
			return evaluate_builtin_func(node, r_value);
		case NodeKind::Call:
			return evaluate_call(node, r_value);
	}
	return false;
}

bool Evaluator::evaluate_input(const Node &in_node, Variant &r_value) {
	if (in_node.input_index < 0 || in_node.input_index >= inputs.size()) {
		error_text = vformat(RTR("Invalid input %d (not passed) in expression"), in_node.input_index);
		return false;
	}
	r_value = inputs[in_node.input_index];
	return true;
}

bool Evaluator::evaluate_self(Variant &r_value) {
	if (!base) {
		error_text = RTR("self can't be used because instance is null (not passed)");
		return false;
	}
	r_value = base;
	return true;
}

bool Evaluator::evaluate_operator(const Node &in_node, Variant &r_value) {
	Variant left;
	if (!evaluate(in_node.first, left)) {
		return false;
	}
	Variant right;
	if (in_node.second != kNoNode && !evaluate(in_node.second, right)) {
		return false;
	}

	bool valid = true;
	Variant::evaluate(in_node.op, left, right, r_value, valid);
	if (!valid) {
		error_text = vformat(RTR("Invalid operands to operator %s, %s and %s."), Variant::get_operator_name(in_node.op), Variant::get_type_name(left.get_type()), Variant::get_type_name(right.get_type()));
		return false;
	}
	return true;
}

bool Evaluator::evaluate_index(const Node &in_node, Variant &r_value) {
	Variant indexed;
	if (!evaluate(in_node.first, indexed)) {
		return false;
	}
	Variant key;
	if (!evaluate(in_node.second, key)) {
		return false;
	}

	bool valid = false;
	r_value = indexed.get(key, &valid);
	if (!valid) {
		error_text = vformat(RTR("Invalid index of type %s for base type %s"), Variant::get_type_name(key.get_type()), Variant::get_type_name(indexed.get_type()));
		return false;
	}
	return true;
}

bool Evaluator::evaluate_named_index(const Node &in_node, Variant &r_value) {
	Variant owner;
	if (!evaluate(in_node.first, owner)) {
		return false;
	}

	bool valid = false;
	r_value = owner.get_named(in_node.name, valid);
	if (!valid) {
		error_text = vformat(RTR("Invalid named index '%s' for base type %s"), String(in_node.name), Variant::get_type_name(owner.get_type()));
		return false;
	}
	return true;
}

bool Evaluator::evaluate_array(const Node &in_node, Variant &r_value) {
	Array array;
	array.resize(in_node.children.size());
	for (int i = 0; i < in_node.children.size(); i++) {
		Variant item;
		if (!evaluate(in_node.children[i], item)) {
			return false;
		}
		array[i] = item;
	}
	r_value = array;
	return true;
}

bool Evaluator::evaluate_dictionary(const Node &in_node, Variant &r_value) {
	Dictionary dictionary;
	for (int i = 0; i < in_node.children.size(); i += 2) {
		Variant key;
		Variant value;
		if (!evaluate(in_node.children[i], key) || !evaluate(in_node.children[i + 1], value)) {
			return false;
		}
		dictionary[key] = value;
	}
	r_value = dictionary;
	return true;
}

bool Evaluator::evaluate_arguments(const NodeList &in_nodes, Arguments &r_arguments) {
	r_arguments.values.resize(in_nodes.size());
	r_arguments.pointers.resize(in_nodes.size());
	for (int i = 0; i < in_nodes.size(); i++) {
		if (!evaluate(in_nodes[i], r_arguments.values[i])) {
			return false;
		}
		r_arguments.pointers[i] = &r_arguments.values[i];
	}
	return true;
}

bool Evaluator::evaluate_constructor(const Node &in_node, Variant &r_value) {
	Arguments arguments;
	if (!evaluate_arguments(in_node.children, arguments)) {
		return false;
	}

	Callable::CallError call_error;
	Variant::construct(in_node.type, r_value, arguments.pointers.ptr(), arguments.pointers.size(), call_error);
	if (call_error.error != Callable::CallError::CALL_OK) {
		error_text = vformat(RTR("Invalid arguments to construct '%s'"), Variant::get_type_name(in_node.type));
		return false;
	}
	return true;
}

bool Evaluator::evaluate_builtin_func(const Node &in_node, Variant &r_value) {
	Arguments arguments;
	if (!evaluate_arguments(in_node.children, arguments)) {
		return false;
	}

	// Some utility functions return nothing, so start from an empty value.
	r_value = Variant();
	Callable::CallError call_error;
	Variant::call_utility_function(in_node.name, &r_value, arguments.pointers.ptr(), arguments.pointers.size(), call_error);
	if (call_error.error != Callable::CallError::CALL_OK) {
		error_text = "Builtin call failed: " + Variant::get_call_error_text(in_node.name, arguments.pointers.ptr(), arguments.pointers.size(), call_error);
		return false;
	}
	return true;
}

bool Evaluator::evaluate_call(const Node &in_node, Variant &r_value) {
	Variant callee;
	if (!evaluate(in_node.first, callee)) {
		return false;
	}
	Arguments arguments;
	if (!evaluate_arguments(in_node.children, arguments)) {
		return false;
	}

	Callable::CallError call_error;
	if (const_calls_only) {
		callee.call_const(in_node.name, arguments.pointers.ptr(), arguments.pointers.size(), r_value, call_error);
	} else {
		callee.callp(in_node.name, arguments.pointers.ptr(), arguments.pointers.size(), r_value, call_error);
	}
	if (call_error.error != Callable::CallError::CALL_OK) {
		error_text = vformat(RTR("On call to '%s':"), String(in_node.name));
		return false;
	}
	return true;
}

} // namespace expression_parts

Expression::Expression() = default;

Expression::Expression(ExpressionSyntax in_syntax) :
		syntax(in_syntax) {}

Expression::~Expression() = default;

Error Expression::parse(const String &in_expression, const Vector<String> &in_input_names) {
	program.reset();
	error_text = String();

	auto parsed = std::make_unique<ExpressionProgram>();
	expression_parts::Parser parser(in_expression, expression_parts::get_lexer_rules(syntax), in_input_names, *parsed);
	if (!parser.run()) {
		error_text = parser.error();
		has_parse_error = true;
		return ERR_INVALID_PARAMETER;
	}

	program = std::move(parsed);
	has_parse_error = false;
	return OK;
}

Variant Expression::execute(const Array &in_inputs, Object *in_base, bool in_show_error, bool in_const_calls_only) {
	RETURN_VALUE_IF_MSG(has_parse_error, Variant(), vformat("There was previously a parse error: %s.", error_text));

	execution_failed = false;
	Variant output;
	expression_parts::Evaluator evaluator(*program, in_inputs, in_base, in_const_calls_only);
	if (!evaluator.evaluate(program->root, output)) {
		execution_failed = true;
		error_text = evaluator.error();
		RETURN_VALUE_IF_MSG(in_show_error, Variant(), error_text);
	}
	return output;
}

bool Expression::has_execute_failed() const {
	return execution_failed;
}

String Expression::get_error_text() const {
	return error_text;
}

void Expression::register_members() {
	ClassRegistry::bind_method(D_METHOD("parse", "expression", "input_names"), &Expression::parse, DEFVAL(Vector<String>()));
	ClassRegistry::bind_method(D_METHOD("execute", "inputs", "base_instance", "show_error", "const_calls_only"), &Expression::execute, DEFVAL(Array()), DEFVAL(Variant()), DEFVAL(true), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("has_execute_failed"), &Expression::has_execute_failed);
	ClassRegistry::bind_method(D_METHOD("get_error_text"), &Expression::get_error_text);
}
