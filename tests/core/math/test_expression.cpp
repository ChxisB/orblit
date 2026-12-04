/**************************************************************************/
/*  test_expression.cpp                                                   */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_expression)

#include "core/math/expression.h"
#include "systems/rendering/shader_expression.h"

namespace TestExpression {

struct IntegerCase {
	const char *text;
	int64_t expected;
};

struct FloatCase {
	const char *text;
	double expected;
};

struct TruthCase {
	const char *text;
	bool expected;
};

struct ErrorCase {
	const char *text;
	const char *message;
};

struct InputCase {
	const char *text;
	PackedStringArray names;
	Array values;
	int64_t expected;
};

// Parses `in_text` and runs it without inputs. A parse failure fails the test and yields nil.
Variant run(Expression &in_expression, const char *in_text) {
	CHECK_MESSAGE(in_expression.parse(in_text) == OK, vformat("`%s` should parse.", in_text));
	return in_expression.execute();
}

void check_integers(Expression &in_expression, Span<IntegerCase> in_cases) {
	for (const IntegerCase &test : in_cases) {
		CHECK_MESSAGE(int64_t(run(in_expression, test.text)) == test.expected, vformat("`%s` should be %d.", test.text, test.expected));
	}
}

void check_floats(Expression &in_expression, Span<FloatCase> in_cases) {
	for (const FloatCase &test : in_cases) {
		CHECK_MESSAGE(double(run(in_expression, test.text)) == doctest::Approx(test.expected), vformat("`%s` should be %f.", test.text, test.expected));
	}
}

void check_truths(Expression &in_expression, Span<TruthCase> in_cases) {
	for (const TruthCase &test : in_cases) {
		CHECK_MESSAGE(bool(run(in_expression, test.text)) == test.expected, vformat("`%s` should be %s.", test.text, test.expected ? "true" : "false"));
	}
}

void check_parse_fails(Expression &in_expression, Span<const char *> in_texts) {
	for (const char *text : in_texts) {
		CHECK_MESSAGE(in_expression.parse(text) == ERR_INVALID_PARAMETER, vformat("`%s` should not parse.", text));
	}
}

void check_error_texts(Expression &in_expression, Span<ErrorCase> in_cases) {
	for (const ErrorCase &test : in_cases) {
		CHECK_MESSAGE(in_expression.parse(test.text) == ERR_INVALID_PARAMETER, vformat("`%s` should not parse.", test.text));
		CHECK_MESSAGE(in_expression.get_error_text() == test.message, vformat("`%s` should report \"%s\".", test.text, test.message));
	}
}

void check_inputs(Expression &in_expression, Span<InputCase> in_cases) {
	for (const InputCase &test : in_cases) {
		CHECK_MESSAGE(in_expression.parse(test.text, test.names) == OK, vformat("`%s` should parse.", test.text));
		CHECK_MESSAGE(int64_t(in_expression.execute(test.values)) == test.expected, vformat("`%s` should be %d.", test.text, test.expected));
	}
}

TEST_CASE("[Expression] Integer arithmetic") {
	Expression expression;
	IntegerCase cases[] = {
		{ "-123456", -123456 },
		{ "2 + 3", 5 },
		{ "999999999999 + 999999999999", 1'999'999'999'998 },
		{ "25 / 10", 2 },
		{ "2 * (6 + 14) / 2 - 5", 15 },
	};
	check_integers(expression, cases);
}

TEST_CASE("[Expression] Floating-point arithmetic") {
	Expression expression;
	FloatCase cases[] = {
		{ "-123.456", -123.456 },
		{ "2.0 + 3.0", 5 },
		{ "3.0 / 10", 0.3 },
		{ "3 / 10.0", 0.3 },
		{ "3.0 / 10.0", 0.3 },
		{ "2.5 * (6.0 + 14.25) / 2.0 - 5.12345", 20.18905 },
	};
	check_floats(expression, cases);
}

TEST_CASE("[Expression] Floating-point notation") {
	Expression expression;
	// A dot may lead or trail the digits.
	FloatCase cases[] = {
		{ "2.", 2.0 },
		{ "(2.)", 2.0 },
		{ ".3", 0.3 },
		{ "2.+5.", 7.0 },
		{ ".3-.8", -0.5 },
		{ "2.+.2", 2.2 },
		{ ".0*0.", 0.0 },
	};
	check_floats(expression, cases);
}

TEST_CASE("[Expression] Scientific notation") {
	Expression expression;
	// A letter `e` without a dot in front of it is read as part of the number all the same.
	// An `e` followed by a dot ends the exponent early, so `2e.5` is just 2.
	FloatCase cases[] = {
		{ "2.e5", 200'000 },
		{ "2.E5", 200'000 },
		{ "2e5", 2e5 },
		{ "2e.5", 2 },
	};
	check_floats(expression, cases);
}

TEST_CASE("[Expression] Number bases") {
	Expression expression;
	IntegerCase cases[] = {
		{ "0xff", 255 },
		{ "0XFF", 255 },
		{ "0b101", 5 },
		{ "0B101", 5 },
	};
	check_integers(expression, cases);
}

TEST_CASE("[Expression] Underscores in numbers") {
	Expression expression;
	// An underscore is not a digit separator. It ends the number and the rest of the
	// text is dropped, so these all parse but only keep the digits before the first one.
	IntegerCase cases[] = {
		{ "1_000_000", 1 },
		{ "0xff_99_00", 255 },
		{ "0Xff_99_00", 255 },
		{ "0b10_11_00", 2 },
		{ "0B10_11_00", 2 },
	};
	check_integers(expression, cases);
	CHECK_MESSAGE(expression.parse("1_000.000") == OK, "`1_000.000` should parse.");
}

TEST_CASE("[Expression] Built-in functions") {
	Expression expression;
	FloatCase cases[] = {
		{ "sqrt(pow(3, 2) + pow(4, 2))", 5 },
		{ "snapped(sin(0.5), 0.01)", 0.48 },
	};
	check_floats(expression, cases);

	// The result underflows towards zero instead of failing.
	CHECK_MESSAGE(Math::is_zero_approx(double(run(expression, "pow(2.0, -2500)"))), "`pow(2.0, -2500)` should be asymptotically zero.");
}

TEST_CASE("[Expression] Boolean expressions") {
	Expression expression;
	TruthCase cases[] = {
		{ "24 >= 12", true },
		{ "1.0 < 1.25 && 1.25 < 2.0", true },
		{ "!2", false },
		{ "!!2", true },
		{ "!0", true },
		{ "!!0", false },
		{ "2 && 5", true },
		{ "0 || 0", false },
		{ "(2 <= 4) && (2 > 5)", false },
	};
	check_truths(expression, cases);
}

TEST_CASE("[Expression] Expressions with variables") {
	Expression expression;
	InputCase working[] = {
		{ "foo + bar + 50", { "foo", "bar" }, { 60, 20 }, 130 },
		// Values beyond the last name are ignored.
		{ "foo + bar + 50", { "foo", "bar" }, { 60, 20, 110 }, 130 },
	};
	check_inputs(expression, working);

	// These parse, then fail while running, and fall back to nil.
	InputCase failing[] = {
		// "bar" has no value because the second name is "baz".
		{ "foo + bar + 50", { "foo", "baz" }, { 60, 20 }, 0 },
		// "baz" has a name but no value.
		{ "foo + bar + baz + 50", { "foo", "bar", "baz" }, { 60, 20 }, 0 },
	};
	MUTE_ERROR_PRINTING;
	check_inputs(expression, failing);
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Expression] Invalid expressions") {
	Expression expression;
	const char *texts[] = { "\\", "0++", "()", "()()", "() - ()", "() * 12345", "123'456", "123\"456" };
	check_parse_fails(expression, texts);
}

TEST_CASE("[Expression] Unusual expressions") {
	Expression expression;

	// Redundant parentheses are fine as long as they match.
	CHECK_MESSAGE(expression.parse("(((((((((((((((666)))))))))))))))") == OK, "Nested parentheses should parse.");

	// An unknown identifier or a missing input is only an error when the expression runs.
	MUTE_ERROR_PRINTING;
	IntegerCase failing[] = {
		{ "hello + hello", 0 },
		{ "$1.00 + ???5", 0 },
		{ "0 / 0", 0 },
	};
	check_integers(expression, failing);
	UNMUTE_ERROR_PRINTING;

	// Only the first expression is read. Whatever follows it is dropped.
	IntegerCase trailing[] = {
		{ "123,456", 123 },
		{ "123 456", 123 },
		{ "1 2", 1 },
	};
	check_integers(expression, trailing);

	MUTE_ERROR_PRINTING;
	CHECK_MESSAGE(Math::is_inf(double(run(expression, "-25.4 / 0"))), "`-25.4 / 0` should be infinite.");
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Expression] Parse error texts") {
	Expression expression;
	ErrorCase cases[] = {
		{ "\\", "Unexpected character." },
		{ "()", "Expected expression." },
		{ "(1", "Expected ')'" },
		{ "[1 2]", "Expected ',' or ']'" },
		{ "\"open", "Unterminated String" },
		{ "$x", "Expected number after '$'" },
		// A binary operator that has no prefix form leaves nothing to fold.
		{ "1 ~ 2", "Yet another parser bug...." },
		// The first problem found is the one reported.
		{ "1 + \\", "Unexpected character." },
	};
	// The operator fold reports its internal failure through the error log as well.
	MUTE_ERROR_PRINTING;
	check_error_texts(expression, cases);
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Expression] Run state") {
	Expression expression;

	// An expression that was never parsed has nothing to run.
	MUTE_ERROR_PRINTING;
	CHECK(expression.execute().get_type() == Variant::NIL);
	UNMUTE_ERROR_PRINTING;
	CHECK(expression.get_error_text().is_empty());
	CHECK_FALSE(expression.has_execute_failed());

	CHECK(expression.parse("0 / 0") == OK);
	CHECK(int64_t(expression.execute(Array(), nullptr, false)) == 0);
	CHECK(expression.has_execute_failed());
	CHECK_FALSE(expression.get_error_text().is_empty());

	// Parsing does not clear the failure flag. Only the next run does.
	CHECK(expression.parse("1 + 1") == OK);
	CHECK(expression.has_execute_failed());
	CHECK(int64_t(expression.execute()) == 2);
	CHECK_FALSE(expression.has_execute_failed());
}

TEST_CASE("[Expression] Input indices") {
	Expression expression;

	// `$` reads an input by position.
	CHECK(expression.parse("$0 * 10 + $1") == OK);
	CHECK(int64_t(expression.execute({ 4, 2 })) == 42);

	// The index is a 32-bit number, so a very long one wraps around.
	CHECK(expression.parse("$99999999999") == OK);
	CHECK(expression.execute({ 1 }, nullptr, false).get_type() == Variant::NIL);
	CHECK(expression.get_error_text() == vformat("Invalid input %d (not passed) in expression", 1215752191));
}

TEST_CASE("[Expression] Words at the end of the text") {
	Expression expression;

	// The last character of a word that ends the text is read a second time.
	// `1 or` therefore reads as `1 or r`. This behavior is kept on purpose.
	CHECK(expression.parse("1 or", { "r" }) == OK);
	CHECK(bool(expression.execute({ 0 })));
	CHECK(expression.parse("0 or", { "r" }) == OK);
	CHECK_FALSE(bool(expression.execute({ 0 })));
}

TEST_CASE("[Expression] Conditions syntax") {
	ShaderExpression condition;

	IntegerCase integers[] = {
		{ "1 + 2 * 3", 7 },
		{ "(1 + 2) * 3", 9 },
		{ "10 % 4", 2 },
		// `^` and `~` are skipped, so only the first number is left.
		{ "1 ^ 2", 1 },
		{ "1 ~ 2", 1 },
	};
	check_integers(condition, integers);

	TruthCase truths[] = {
		{ "1 < 2 && 2 < 3", true },
		{ "true && false", false },
		{ "false || true", true },
		{ "!0", true },
		{ "3 == 3", true },
		{ "3 != 3", false },
	};
	check_truths(condition, truths);

	const char *float_error = "Floating-point number operations are not supported by the shader preprocessor.";
	ErrorCase errors[] = {
		{ "1.5", float_error },
		{ "{", "Unexpected character." },
		{ "$1", "Unexpected character." },
		{ "\"text\"", "Unexpected character." },
		{ "=", "Expected '='." },
		{ "()", "Expected expression." },
	};
	check_error_texts(condition, errors);
}

} // namespace TestExpression
