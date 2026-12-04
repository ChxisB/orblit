/**************************************************************************/
/*  test_string_split_format.cpp                                          */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_string_split_format)

#include "core/string/ustring.h"
#include "core/variant/dictionary.h"
#include "tests/core/string/text_forms.h"

namespace TestStringSplitFormat {

template <class Real>
void expect_floats(const Vector<Real> &in_actual, std::initializer_list<double> in_expected) {
	CHECK(in_actual.size() == int(in_expected.size()));
	int index = 0;
	for (const double expected : in_expected) {
		if (index < in_actual.size()) {
			CHECK(Math::abs(in_actual[index] - expected) <= 0.00001);
		}
		index++;
	}
}

void expect_ints(const Vector<int> &in_actual, std::initializer_list<int> in_expected) {
	CHECK(in_actual.size() == int(in_expected.size()));
	int index = 0;
	for (const int expected : in_expected) {
		if (index < in_actual.size()) {
			CHECK(in_actual[index] == expected);
		}
		index++;
	}
}

TEST_CASE("[String] split cuts the text at each splitter") {
	const String colors = "red,green,blue,amber";
	const Vector<String> all({ "red", "green", "blue", "amber" });
	FOR_EACH_TEXT_FORM(",", CHECK(colors.split(text) == all));
	FOR_EACH_TEXT_FORM(",", CHECK(colors.rsplit(text) == all));
}

TEST_CASE("[String] split stops after a number of cuts and leaves the rest whole") {
	const String colors = "red,green,blue,amber";
	const Vector<String> from_front({ "red", "green", "blue,amber" });
	const Vector<String> from_back({ "red,green", "blue", "amber" });
	FOR_EACH_TEXT_FORM(",", CHECK(colors.split(text, true, 2) == from_front));
	FOR_EACH_TEXT_FORM(",", CHECK(colors.rsplit(text, true, 2) == from_back));
}

TEST_CASE("[String] split keeps empty parts unless told to drop them") {
	const String gaps = ",red,,blue,";
	const Vector<String> kept({ "", "red", "", "blue", "" });
	const Vector<String> dropped({ "red", "blue" });
	FOR_EACH_TEXT_FORM(",", CHECK(gaps.split(text, true) == kept));
	FOR_EACH_TEXT_FORM(",", CHECK(gaps.split(text, false) == dropped));
}

TEST_CASE("[String] split with an empty splitter gives single characters") {
	const String word = "kiln";
	const Vector<String> letters({ "k", "i", "l", "n" });
	FOR_EACH_TEXT_FORM("", CHECK(word.split(text, true) == letters));
}

TEST_CASE("[String] split of an empty text gives one empty part or none") {
	const String nothing;
	FOR_EACH_TEXT_FORM("", CHECK(nothing.split(text, true) == Vector<String>({ "" })));
	FOR_EACH_TEXT_FORM("", CHECK(nothing.split(text, false).is_empty()));
	FOR_EACH_TEXT_FORM(",", CHECK(nothing.split(text, true) == Vector<String>({ "" })));
}

TEST_CASE("[String] split_spaces cuts at runs of whitespace") {
	const String words = "red green blue amber";
	CHECK(words.split_spaces() == Vector<String>({ "red", "green", "blue", "amber" }));
	CHECK(words.split_spaces(1) == Vector<String>({ "red", "green blue amber" }));
	CHECK(String("  red \t green\n").split_spaces() == Vector<String>({ "red", "green" }));
}

TEST_CASE("[String] split_floats reads each part as a number") {
	const String numbers = "1.5;2.25 4.75";
	expect_floats(numbers.split_floats(";"), { 1.5, 2.25 });
	expect_floats(numbers.split_floats_mk(Vector<String>({ ";", " " })), { 1.5, 2.25, 4.75 });
}

TEST_CASE("[String] split_floats turns empty parts into zero") {
	const String gaps = " -1.5   8";
	expect_floats(gaps.split_floats(" "), { 0, -1.5, 0, 0, 8 });
	expect_floats(gaps.split_floats_mk(Vector<String>({ ";", " " })), { 0, -1.5, 0, 0, 8 });
}

TEST_CASE("[String] split_ints reads each part as an integer") {
	const String numbers = "6;8 9";
	expect_ints(numbers.split_ints(";"), { 6, 8 });
	expect_ints(numbers.split_ints_mk(Vector<String>({ ";", " " })), { 6, 8, 9 });
}

TEST_CASE("[String] the number splitters return nothing for an empty text") {
	const String nothing;
	const Vector<String> splitters({ ";", " " });
	CHECK(nothing.split_floats(",").is_empty());
	CHECK(nothing.split_floats(",", false).is_empty());
	CHECK(nothing.split_floats_mk(splitters).is_empty());
	CHECK(nothing.split_ints(",").is_empty());
	CHECK(nothing.split_ints_mk(splitters).is_empty());
}

TEST_CASE("[String] format fills named placeholders from a dictionary") {
	Dictionary values;
	values["w"] = 640;
	values["h"] = 480;
	values["label"] = "scene";
	values["ratio"] = 0.5;
	const String pattern = "size=$w x $h, name=$label, ratio=$ratio";
	CHECK(pattern.format(values, "$_") == "size=640 x 480, name=scene, ratio=0.5");
}

TEST_CASE("[String] format leaves a placeholder without a value as written") {
	Dictionary values;
	values["w"] = 640;
	CHECK(String("$w x $h").format(values, "$_") == "640 x $h");
}

// One row of the sprintf table. The arguments are in the order the format reads them.
struct SprintfRow {
	const char *format;
	Vector<Variant> arguments;
	const char *expected;
};

String run_sprintf(const char *in_format, const Vector<Variant> &in_arguments, bool &out_error) {
	Array arguments;
	for (int i = 0; i < in_arguments.size(); i++) {
		arguments.push_back(in_arguments[i]);
	}
	return String(in_format).sprintf(arguments, &out_error);
}

// A good format fills in the text and reports no error.
void expect_sprintf_rows(std::initializer_list<SprintfRow> in_rows) {
	for (const SprintfRow &row : in_rows) {
		INFO("format ", row.format);
		bool error = true;
		CHECK(run_sprintf(row.format, row.arguments, error) == row.expected);
		CHECK_FALSE(error);
	}
}

// A bad format reports the error and returns the message in place of the text.
void expect_sprintf_failures(std::initializer_list<SprintfRow> in_rows) {
	for (const SprintfRow &row : in_rows) {
		INFO("format ", row.format);
		bool error = false;
		CHECK(run_sprintf(row.format, row.arguments, error) == row.expected);
		CHECK(error);
	}
}

TEST_CASE("[String] sprintf writes a percent sign and integers") {
	expect_sprintf_rows({
			{ "jar %% lid", {}, "jar % lid" },
			{ "jar %d lid", { 7 }, "jar 7 lid" },
			{ "jar %04d lid", { 7 }, "jar 0007 lid" },
			{ "jar %4d lid", { 7 }, "jar    7 lid" },
			{ "jar %-4d lid", { 7 }, "jar 7    lid" },
			{ "jar %+d lid", { 7 }, "jar +7 lid" },
			{ "jar %d lid", { -7 }, "jar -7 lid" },
			{ "jar %4d lid", { -7 }, "jar   -7 lid" },
			{ "jar %04d lid", { -7 }, "jar -007 lid" },
			{ "jar %-4d lid", { -7 }, "jar -7   lid" },
	});
}

TEST_CASE("[String] sprintf ignores a zero flag next to a left-justify flag") {
	// The zero has no meaning there, so sprintf prints a warning that is not under test.
	MUTE_ERROR_PRINTING
	expect_sprintf_rows({
			{ "jar %-04d lid", { -7 }, "jar -7   lid" },
			{ "jar %-010f lid", { -2.5 }, "jar -2.500000  lid" },
	});
	UNMUTE_ERROR_PRINTING
}

TEST_CASE("[String] sprintf writes integers in hexadecimal and octal") {
	expect_sprintf_rows({
			{ "jar %x lid", { 255 }, "jar ff lid" },
			{ "jar %X lid", { 255 }, "jar FF lid" },
			{ "jar %o lid", { 64 }, "jar 100 lid" },
			{ "jar %d lid", { INT64_MAX }, "jar 9223372036854775807 lid" },
			{ "jar %x lid", { INT64_MAX }, "jar 7fffffffffffffff lid" },
			{ "jar %d lid", { INT64_MIN }, "jar -9223372036854775808 lid" },
			{ "jar %x lid", { INT64_MIN }, "jar -8000000000000000 lid" },
			{ "jar %X lid", { INT64_MIN }, "jar -8000000000000000 lid" },
			{ "jar %o lid", { INT64_MIN }, "jar -1000000000000000000000 lid" },
	});
}

TEST_CASE("[String] sprintf writes reals with width, sign and decimals") {
	expect_sprintf_rows({
			{ "jar %f lid", { 2.5 }, "jar 2.500000 lid" },
			{ "jar %f lid", { 3 }, "jar 3.000000 lid" },
			{ "jar %10f lid", { 2.5 }, "jar   2.500000 lid" },
			{ "jar %-10f lid", { 2.5 }, "jar 2.500000   lid" },
			{ "jar %10f lid", { Math::INF }, "jar        inf lid" },
			{ "jar %+f lid", { 2.5 }, "jar +2.500000 lid" },
			{ "jar %+f lid", { 0.0 }, "jar +0.000000 lid" },
			{ "jar %+f lid", { -0.0 }, "jar -0.000000 lid" },
			{ "jar %.1f lid", { 2.96 }, "jar 3.0 lid" },
			{ "jar %.9f lid", { 2.5 }, "jar 2.500000000 lid" },
			{ "jar %.f lid", { 7.9 }, "jar 8 lid" },
	});
}

TEST_CASE("[String] sprintf writes vectors one component at a time") {
	expect_sprintf_rows({
			{ "jar %v lid", { Variant(Vector2(1.5, -2.25)) }, "jar (1.500000, -2.250000) lid" },
			{ "jar %v lid", { Variant(Vector3(1.5, 2, -3.25)) }, "jar (1.500000, 2.000000, -3.250000) lid" },
			{ "jar %v lid", { Variant(Vector4(1, 2, 3, 4.5)) }, "jar (1.000000, 2.000000, 3.000000, 4.500000) lid" },
			{ "jar %v lid", { Variant(Vector3i(4, -1, 2)) }, "jar (4.000000, -1.000000, 2.000000) lid" },
			{ "jar %9v lid", { Variant(Vector3(1.5, 2, -3.25)) }, "jar ( 1.500000,  2.000000, -3.250000) lid" },
			{ "jar %-9v lid", { Variant(Vector3(1.5, 2, -3.25)) }, "jar (1.500000 , 2.000000 , -3.250000) lid" },
			{ "jar %09v lid", { Variant(Vector3(1.5, 2, -3.25)) }, "jar (01.500000, 02.000000, -3.250000) lid" },
			{ "jar %9v lid", { Variant(Vector2(Math::INF, Math::NaN)) }, "jar (      inf,       nan) lid" },
			{ "jar %.1v lid", { Variant(Vector3(1.26, 2.0, -3.74)) }, "jar (1.3, 2.0, -3.7) lid" },
			{ "jar %.9v lid", { Variant(Vector3(1, 2, -3)) }, "jar (1.000000000, 2.000000000, -3.000000000) lid" },
			{ "jar %.v lid", { Variant(Vector3(1.9, 2.0, -3.1)) }, "jar (2, 2, -3) lid" },
	});
}

TEST_CASE("[String] sprintf writes strings and characters") {
	expect_sprintf_rows({
			{ "jar %s lid", { "pear" }, "jar pear lid" },
			{ "jar %8s lid", { "pear" }, "jar     pear lid" },
			{ "jar %-8s lid", { "pear" }, "jar pear     lid" },
			{ "jar %c lid", { "A" }, "jar A lid" },
			{ "jar %c lid", { 66 }, "jar B lid" },
	});
}

TEST_CASE("[String] sprintf takes a width or precision from the arguments") {
	expect_sprintf_rows({
			{ "jar %*s lid", { 8, "pear" }, "jar     pear lid" },
			{ "jar %*d lid", { 6, 42 }, "jar     42 lid" },
			{ "jar %*.*f lid", { 9, 2, 3.14159 }, "jar      3.14 lid" },
	});
}

TEST_CASE("[String] sprintf reads an argument by its position") {
	expect_sprintf_rows({
			{ "%2$d then %1$s", { "first", 5 }, "5 then first" },
	});
}

TEST_CASE("[String] sprintf reports a bad format in place of the text") {
	expect_sprintf_failures({
			{ "jar %s %s lid", { "a" }, "not enough arguments for format string" },
			{ "jar %s lid", { "a", "b" }, "not all arguments converted during string formatting" },
			{ "jar %10", { "a" }, "incomplete format" },
			{ "jar %&f lid", { "a" }, "unsupported format character" },
			{ "jar %2.2.2f lid", { 1.5 }, "too many decimal points in format" },
			{ "jar %*f lid", { "pear", 1.5 }, "* wants number or vector" },
			{ "jar %c lid", { "ab" }, "%c requires number or single-character string" },
			{ "jar %c lid", { Array() }, "%c requires number or single-character string" },
	});
}

} // namespace TestStringSplitFormat
