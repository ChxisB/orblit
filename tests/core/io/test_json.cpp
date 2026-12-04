/**************************************************************************/
/*  test_json.cpp                                                         */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_json)

#include "core/io/json.h"

#include <cfloat>

namespace TestJSON {

struct StringifyCase {
	Variant value;
	const char *expected;
};

struct NumberCase {
	double value;
	const char *expected;
};

struct ParseCase {
	const char *text;
	Variant expected;
};

// The character after the backslash and the character it stands for.
struct EscapeCase {
	char32_t letter;
	char32_t decoded;
};

const EscapeCase SIMPLE_ESCAPES[] = {
	{ '"', '"' },
	{ '\\', '\\' },
	{ '/', '/' },
	{ 'b', '\b' },
	{ 'f', '\f' },
	{ 'n', '\n' },
	{ 'r', '\r' },
	{ 't', '\t' },
};

template <size_t COUNT>
void check_stringify_cases(const StringifyCase (&cases)[COUNT]) {
	for (const StringifyCase &item : cases) {
		CHECK_MESSAGE(JSON::stringify(item.value) == item.expected, vformat("Expected %s.", item.expected));
	}
}

template <size_t COUNT>
void check_number_cases(const NumberCase (&cases)[COUNT], bool full_precision) {
	for (const NumberCase &item : cases) {
		const String text = JSON::stringify(item.value, "", true, full_precision);
		CHECK_MESSAGE(text == item.expected, vformat("Expected %s but got %s.", item.expected, text));
	}
}

Array counting_array(int count) {
	Array result;
	for (int i = 0; i < count; i++) {
		result.push_back(i);
	}
	return result;
}

// Wraps an empty array in `levels` more single-element arrays.
Array nested_array(int levels) {
	Array result;
	for (int i = 0; i < levels; i++) {
		Array outer;
		outer.push_back(result);
		result = outer;
	}
	return result;
}

Dictionary nested_dictionary(int levels) {
	Dictionary result;
	for (int i = 0; i < levels; i++) {
		Dictionary outer;
		outer["key"] = result;
		result = outer;
	}
	return result;
}

// Parses `text` and checks that the parser accepted it.
Variant parse_accepted(const String &text) {
	JSON json;
	const Error err = json.parse(text);
	CHECK_MESSAGE(err == OK, vformat("Parsing %s should succeed.", text));
	return json.get_data();
}

String json_string_with_escape(char32_t letter) {
	String text = "\"\\";
	text += letter;
	text += "\"";
	return text;
}

bool is_simple_escape_letter(char32_t letter) {
	for (const EscapeCase &escape : SIMPLE_ESCAPES) {
		if (escape.letter == letter) {
			return true;
		}
	}
	return false;
}

TEST_CASE("[JSON] Stringify scalars") {
	const StringifyCase cases[] = {
		{ Variant(), "null" },
		{ false, "false" },
		{ true, "true" },
		{ 0, "0" },
		{ -17, "-17" },
		{ 12345, "12345" },
		{ 0.75, "0.75" },
		{ "", "\"\"" },
		{ "test", "\"test\"" },
	};
	check_stringify_cases(cases);
}

TEST_CASE("[JSON] Stringify escapes control characters and quotes") {
	const StringifyCase cases[] = {
		{ "\\", "\"\\\\\"" },
		{ "\b", "\"\\b\"" },
		{ "\f", "\"\\f\"" },
		{ "\n", "\"\\n\"" },
		{ "\r", "\"\\r\"" },
		{ "\t", "\"\\t\"" },
		{ "\v", "\"\\v\"" },
		{ "\"", "\"\\\"\"" },
		{ "a\tb\nc", "\"a\\tb\\nc\"" },
	};
	check_stringify_cases(cases);
}

TEST_CASE("[JSON] Stringify arrays") {
	CHECK(JSON::stringify(Array()) == "[]");
	CHECK(JSON::stringify(counting_array(10)) == "[0,1,2,3,4,5,6,7,8,9]");
	CHECK(JSON::stringify(Array({ "Hello", "World", "!" })) == "[\"Hello\",\"World\",\"!\"]");
	CHECK(JSON::stringify(Array({ Variant(), true, 1.5, "x" })) == "[null,true,1.5,\"x\"]");
}

TEST_CASE("[JSON] Stringify indents nested arrays") {
	Array outer = counting_array(2);
	outer.push_back(counting_array(2));

	CHECK(JSON::stringify(outer, "\t") == "[\n\t0,\n\t1,\n\t[\n\t\t0,\n\t\t1\n\t]\n]");
	CHECK(JSON::stringify(outer, "  ") == "[\n  0,\n  1,\n  [\n    0,\n    1\n  ]\n]");
	CHECK(JSON::stringify(Array(), "\t") == "[]");
}

TEST_CASE("[JSON] Stringify dictionaries") {
	CHECK(JSON::stringify(Dictionary()) == "{}");

	Dictionary single;
	single["key"] = "value";
	CHECK(JSON::stringify(single) == "{\"key\":\"value\"}");

	Dictionary inner;
	inner["key"] = "value";
	Dictionary outer;
	outer["inner"] = inner;
	CHECK(JSON::stringify(outer) == "{\"inner\":{\"key\":\"value\"}}");
}

TEST_CASE("[JSON] Stringify indents dictionaries") {
	Dictionary pair;
	pair["first"] = "one";
	pair["second"] = 2;
	CHECK(JSON::stringify(pair, "\t") == "{\n\t\"first\": \"one\",\n\t\"second\": 2\n}");

	Dictionary with_list;
	with_list["list"] = counting_array(2);
	CHECK(JSON::stringify(with_list, "  ") == "{\n  \"list\": [\n    0,\n    1\n  ]\n}");
}

TEST_CASE("[JSON] Stringify sorts keys only when asked to") {
	Dictionary unordered;
	unordered["b"] = 2;
	unordered["a"] = 1;
	unordered["c"] = 3;

	CHECK(JSON::stringify(unordered, "", true) == "{\"a\":1,\"b\":2,\"c\":3}");
	CHECK(JSON::stringify(unordered, "", false) == "{\"b\":2,\"a\":1,\"c\":3}");
}

TEST_CASE("[JSON] Stringify full precision containers") {
	CHECK(JSON::stringify(Array({ 0.12345678901234568 }), "", true, true) == "[0.12345678901234568]");

	Dictionary precise;
	precise["key"] = 0.12345678901234568;
	CHECK(JSON::stringify(precise, "", true, true) == "{\"key\":0.12345678901234568}");
}

TEST_CASE("[JSON] Non-finite numbers survive a round trip as far as JSON allows") {
	MUTE_ERROR_PRINTING;
	const Array numbers = { Math::INF, -Math::INF, Math::NaN };
	const String text = JSON::stringify(numbers);
	CHECK(text == "[1e99999,-1e99999,null]");

	const Array parsed = JSON::parse_string(text);
	CHECK(parsed[0] == Variant(Math::INF));
	CHECK(parsed[1] == Variant(-Math::INF));
	CHECK(parsed[2].get_type() == Variant::NIL);

	Dictionary named;
	named["-inf"] = -Math::INF;
	named["inf"] = Math::INF;
	named["nan"] = Math::NaN;
	CHECK(JSON::stringify(named) == "{\"-inf\":-1e99999,\"inf\":1e99999,\"nan\":null}");
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[JSON] Stringify stops at containers that contain themselves") {
	MUTE_ERROR_PRINTING;
	Array loop_array;
	loop_array.push_back(loop_array);
	CHECK(JSON::stringify(loop_array) == "[\"[...]\"]");
	loop_array.clear();

	Dictionary loop_dictionary;
	loop_dictionary["key"] = loop_dictionary;
	CHECK(JSON::stringify(loop_dictionary) == "{\"key\":\"{...}\"}");
	loop_dictionary.clear();
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[JSON] Stringify stops at the maximum nesting depth") {
	MUTE_ERROR_PRINTING;
	const int too_deep = Variant::MAX_RECURSION_DEPTH + 1;
	CHECK(JSON::stringify(nested_array(too_deep)).contains("[...]"));
	CHECK(JSON::stringify(nested_dictionary(too_deep)).contains("{...:...}"));
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[JSON] Parse scalar documents") {
	// A lone scalar is a valid document.
	const ParseCase cases[] = {
		{ "null", Variant() },
		{ "true", true },
		{ "false", false },
		{ "123456", 123456 },
		{ "-42", -42 },
		{ "  7  ", 7 },
		{ "\"hello\"", "hello" },
		{ "\"\"", "" },
	};
	for (const ParseCase &item : cases) {
		const Variant data = parse_accepted(item.text);
		CHECK_MESSAGE(data.get_type() == item.expected.get_type(), vformat("Type of %s.", item.text));
		CHECK_MESSAGE(data == item.expected, vformat("Value of %s.", item.text));
	}
}

TEST_CASE("[JSON] Parse picks integer or float by the number's shape") {
	const Array numbers = parse_accepted("[1, -2, 1.0, 2e3, 12345678901234567890]");
	CHECK(numbers.size() == 5);
	if (numbers.size() != 5) {
		return;
	}
	CHECK(numbers[0].get_type() == Variant::INT);
	CHECK(numbers[1].get_type() == Variant::INT);
	CHECK(int64_t(numbers[1]) == -2);
	CHECK(numbers[2].get_type() == Variant::FLOAT);
	CHECK(numbers[3].get_type() == Variant::FLOAT);
	CHECK(double(numbers[3]) == doctest::Approx(2000.0));
	CHECK(numbers[4].get_type() == Variant::FLOAT);

	CHECK(double(parse_accepted("0.123456")) == doctest::Approx(0.123456));
}

TEST_CASE("[JSON] Parse keeps integers exact beyond 2^53") {
	// A double holds integers exactly only up to 2^53, so these must stay integers.
	const Variant beyond_double = parse_accepted("9007199254740993");
	CHECK(int64_t(beyond_double) == 9007199254740993);
	CHECK(JSON::stringify(beyond_double) == "9007199254740993");
}

TEST_CASE("[JSON] Parse arrays") {
	const Array array = parse_accepted(R"([1, "two", [3, [4, []]], {"five": 5}, [[["deep"]]]])");
	CHECK(array.size() == 5);
	if (array.size() != 5) {
		return;
	}
	CHECK(array[0] == Variant(1));
	CHECK(array[1] == Variant("two"));

	const Array third = array[2];
	CHECK(third.size() == 2);
	CHECK(third[0] == Variant(3));
	const Array fourth_level = third[1];
	CHECK(fourth_level.size() == 2);
	CHECK(Array(fourth_level[1]).is_empty());

	CHECK(Dictionary(array[3])["five"] == Variant(5));
	CHECK(Array(Array(Array(array[4])[0])[0])[0] == Variant("deep"));
}

TEST_CASE("[JSON] Parse accepts any whitespace between tokens") {
	const Array spread_out = parse_accepted("[1,\n\t2,\r\n 3 ,\n4]");
	CHECK(spread_out == counting_array(5).slice(1));

	const Dictionary spread_object = parse_accepted("{\n\t\"a\" :\n 1\n}");
	CHECK(spread_object["a"] == Variant(1));
}

TEST_CASE("[JSON] Parse objects") {
	const Dictionary dictionary = parse_accepted(R"({"name": "Orblit Engine", "is_free": true, "bugs": null, "apples": {"red": 500, "green": 0, "blue": -20}, "empty_object": {}})");

	CHECK(dictionary.size() == 5);
	CHECK(dictionary["name"] == Variant("Orblit Engine"));
	CHECK(dictionary["is_free"] == Variant(true));
	CHECK(dictionary.has("bugs"));
	CHECK(dictionary["bugs"].get_type() == Variant::NIL);
	CHECK(Dictionary(dictionary["apples"])["blue"] == Variant(-20));
	CHECK(Dictionary(dictionary["empty_object"]).is_empty());
}

TEST_CASE("[JSON] Parse decodes simple escape sequences") {
	for (const EscapeCase &escape : SIMPLE_ESCAPES) {
		const Variant data = parse_accepted(json_string_with_escape(escape.letter));
		CHECK_MESSAGE(String(data) == String::chr(escape.decoded), vformat("Escape \\%c.", escape.letter));
	}
}

TEST_CASE("[JSON] Parse decodes unicode escape sequences") {
	CHECK(String(parse_accepted("\"\\u0020\"")) == " ");
	CHECK(String(parse_accepted("\"\\u0041\"")) == "A");
	CHECK(String(parse_accepted("\"x\\u00e9y\"")) == String("x") + String::chr(0xe9) + "y");
}

TEST_CASE("[JSON] Parse rejects every other escape sequence") {
	MUTE_ERROR_PRINTING;
	JSON json;
	for (char32_t letter = 0; letter < 128; letter++) {
		if (is_simple_escape_letter(letter)) {
			continue;
		}
		const Error err = json.parse(json_string_with_escape(letter));
		CHECK_MESSAGE(err == ERR_PARSE_ERROR, vformat("Escape with code %d.", int(letter)));
	}
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[JSON] Number formatting at default precision") {
	const NumberCase cases[] = {
		{ 0.0, "0.0" },
		{ 0.5, "0.5" },
		{ -0.25, "-0.25" },
		{ 100.0, "100.0" },
		{ 1000.1234567890123456789, "1000.12345678901" },
		{ -1000.1234567890123456789, "-1000.12345678901" },
		{ double(1LL << 53), "9007199254740992.0" },
		{ -double(1LL << 53), "-9007199254740992.0" },
		{ 0.00000000025, "0.00000000025" },
		{ -0.0000000075, "-0.0000000075" },
		{ 2.0 / 3.0, "0.666666666666667" },
		{ 0.99999999999999, "0.99999999999999" },
		{ 0.9999999999999999, "1.0" },
		{ 1.0000000000000001, "1.0" },
	};
	check_number_cases(cases, false);
}

TEST_CASE("[JSON] Number formatting at full precision") {
	const NumberCase cases[] = {
		{ 0.0, "0.0" },
		{ 0.1, "0.1" },
		{ 1000.1234567890123456789, "1000.1234567890124" },
		{ -1000.1234567890123456789, "-1000.1234567890124" },
		{ DBL_MAX, "1.7976931348623157e+308" },
		{ -DBL_MAX, "-1.7976931348623157e+308" },
		{ double(1LL << 53), "9.007199254740992e+15" },
		{ -double(1LL << 53), "-9.007199254740992e+15" },
		{ 0.00000000025, "2.5e-10" },
		{ -0.0000000075, "-7.5e-09" },
		{ 2.0 / 3.0, "0.6666666666666666" },
		{ 0.99999999999999, "0.99999999999999" },
		{ 0.9999999999999999, "0.9999999999999999" },
		{ 1.0000000000000001, "1.0" },
	};
	check_number_cases(cases, true);
}

TEST_CASE("[JSON] The largest double prints all of its digits at default precision") {
	// DBL_MAX has 309 integer digits, plus the ".0" suffix.
	const String largest = JSON::stringify(DBL_MAX, "", true, false);
	CHECK(largest.length() == 311);
	CHECK(largest.begins_with("17976931348623157"));
	CHECK(largest.ends_with("4124858368.0"));
	CHECK(JSON::stringify(DBL_MAX - 1, "", true, false) == largest);
}

TEST_CASE("[JSON] Integers print exactly") {
	const StringifyCase cases[] = {
		{ int64_t(0), "0" },
		{ int64_t(-1), "-1" },
		{ int64_t(42), "42" },
		{ INT64_MAX, "9223372036854775807" },
		{ INT64_MIN, "-9223372036854775808" },
	};
	for (const StringifyCase &item : cases) {
		CHECK(JSON::stringify(item.value, "", true, true) == item.expected);
	}
}

} // namespace TestJSON
