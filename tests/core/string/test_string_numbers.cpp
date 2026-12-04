/**************************************************************************/
/*  test_string_numbers.cpp                                               */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_string_numbers)

#include "core/string/ustring.h"
#include "tests/test_tools.h"

namespace TestStringNumbers {

struct ParseRow {
	const char *text;
	int64_t expected;
};

template <class Parse>
void expect_parsed(std::initializer_list<ParseRow> in_rows, Parse in_parse) {
	for (const ParseRow &row : in_rows) {
		INFO(row.text);
		CHECK(in_parse(String(row.text)) == row.expected);
	}
}

struct NumRow {
	double value;
	int decimals;
	const char *expected;
};

void expect_num_rows(std::initializer_list<NumRow> in_rows) {
	for (const NumRow &row : in_rows) {
		INFO(vformat("%s with %d decimals", String::num_scientific(row.value), row.decimals));
		CHECK(String::num(row.value, row.decimals) == row.expected);
	}
}

TEST_CASE("[String] num trims trailing zeros and signs a zero") {
	expect_num_rows({
			{ 0.0, -1, "0.0" },
			{ -0.0, -1, "-0.0" },
			{ 3.141593, -1, "3.141593" },
			{ 3.141593, 3, "3.142" },
			{ 42.100023, 4, "42.1" },
	});
}

TEST_CASE("[String] num keeps 14 decimals by default and rounds the last one") {
	expect_num_rows({
			{ 0.0000012345432123454321, -1, "0.00000123454321" },
			{ -0.0000012345432123454321, -1, "-0.00000123454321" },
			{ -10000.0000012345432123454321, -1, "-10000.0000012345" },
			{ 0.0000000000012345432123454321, -1, "0.00000000000123" },
			{ 0.0000000000012345432123454321, 3, "0.0" },
			// Rounding the last kept digit up can also remove a trailing zero.
			{ 0.0000056789876567898765, -1, "0.00000567898766" },
			{ 10000.000005678999999999, -1, "10000.000005679" },
			{ 42.12999999, 6, "42.13" },
	});
}

TEST_CASE("[String] num never prints more than 32 decimals") {
	const double tiny = 0.00000123456789987654321123456789987654321;
	// The exact digits past 17 are noise, so only the length is checked: "0." and 32 decimals.
	CHECK(String::num(tiny, 32).length() == 34);
	CHECK(String::num(tiny, 42).length() == 34);
	CHECK(String::num(10000.00000123456789987654321123456789987654321, 42).length() == 38);
}

TEST_CASE("[String] num_int64 and num_uint64 write other bases") {
	struct Row {
		uint64_t magnitude;
		int base;
		bool capitals;
		const char *expected;
	};
	const Row rows[] = {
		{ 2718281, 10, false, "2718281" },
		{ 0xBEEF42, 16, false, "beef42" },
		{ 0xBEEF42, 16, true, "BEEF42" },
		{ 255, 2, false, "11111111" },
		{ 511, 8, false, "777" },
		{ 35, 36, false, "z" },
		{ 35, 36, true, "Z" },
	};
	for (const Row &row : rows) {
		INFO(row.expected);
		CHECK(String::num_uint64(row.magnitude, row.base, row.capitals) == row.expected);
		CHECK(String::num_int64(int64_t(row.magnitude), row.base, row.capitals) == row.expected);
		CHECK(String::num_int64(-int64_t(row.magnitude), row.base, row.capitals) == String("-") + row.expected);
	}
	CHECK(String::num_uint64(3000000000) == "3000000000");

	MUTE_ERROR_PRINTING
	for (const int bad_base : { 1, 37 }) {
		INFO(bad_base);
		CHECK(String::num_int64(3141593, bad_base) == "");
		CHECK(String::num_uint64(4294967295, bad_base) == "");
	}
	UNMUTE_ERROR_PRINTING
}

TEST_CASE("[String] num_scientific prints the shortest text that reads back the same") {
	struct Row {
		double value;
		const char *expected;
	};
	const Row rows[] = {
		{ 45000000.0, "45000000" },
		{ 9876543210.0, "9876543210" },
		{ 5e120, "5e+120" },
		{ 4e-120, "4e-120" },
		{ Math::PI, "3.141592653589793" },
		{ 3.0, "3" },
		{ 0.0, "0" },
		{ -0.0, "-0" },
		{ Math::INF, "inf" },
		{ -Math::INF, "-inf" },
		{ Math::NaN, "nan" },
	};
	for (const Row &row : rows) {
		INFO(row.expected);
		CHECK(String::num_scientific(row.value) == row.expected);
	}
}

TEST_CASE("[String] num_real drops the zero after the point on request") {
	CHECK(String::num_real(4.0) == "4.0");
	CHECK(String::num_real(4.0, false) == "4");
	for (const char *text : { "7.7", "7.77", "7.777", "7.7777", "2.718281", "2.718" }) {
		INFO(text);
		CHECK(String::num_real(String(text).to_float()) == text);
	}
}

TEST_CASE("[String] num_real prints only the digits that real_t can hold") {
	struct Row {
		real_t value;
		const char *expected;
	};
#ifdef REAL_T_IS_DOUBLE
	// A 32-bit float widened to double shows its extra digits.
	const Row rows[] = {
		{ real_t(123.456789), "123.456789" },
		{ real_t(-123.456789), "-123.456789" },
		{ real_t(Math::PI), "3.14159265358979" },
		{ real_t(3.1415f), "3.1414999961853" },
	};
#else
	const Row rows[] = {
		{ real_t(123.456789), "123.4568" },
		{ real_t(-123.456789), "-123.4568" },
		{ real_t(Math::PI), "3.141593" },
		{ real_t(3.1415f), "3.1415" },
	};
#endif // REAL_T_IS_DOUBLE
	for (const Row &row : rows) {
		INFO(row.expected);
		CHECK(String::num_real(row.value) == row.expected);
	}
}

TEST_CASE("[String] to_int reads digits in base 10 and skips everything else") {
	expect_parsed({
						  { "1237461283", 1237461283 },
						  { "0", 0 },
						  { "", 0 },
						  { "-0", 0 },
						  { "007", 7 },
						  { "- 22", -22 },
						  { " - 1123412", -1123412 },
						  { "10_000_000", 10000000 },
						  { "-1_2_3_4", -1234 },
						  { "10__000", 10000 },
						  { "  1  2  34 ", 1234 },
						  // Only the last sign before the first digit counts, and every sign flips the result.
						  { "--45", 45 },
						  { "---46", -46 },
						  { "-7-2", -72 },
						  // Prefixes are not recognized, so the letters are skipped.
						  { "0b1011", 1011 },
						  { "0B1011", 1011 },
						  { "0x1012", 1012 },
						  { "0X1012", 1012 },
				  },
			[](const String &in_text) { return in_text.to_int(); });
}

TEST_CASE("[String] hex_to_int accepts a sign and an optional 0x prefix") {
	expect_parsed({
						  { "0xFFAE", 0xFFAE },
						  { "0XFFAE", 0xFFAE },
						  { "0xaA", 0xAA },
						  { "22", 0x22 },
						  { "AADDAD", 0xAADDAD },
						  { "000f", 0xF },
						  { "000", 0 },
						  { "0", 0 },
						  { "", 0 },
						  { "-", 0 },
						  { "-0xf", -0xF },
						  { "-ff", -0xFF },
						  { "0x7FFFFFFFFFFFFFFF", INT64_MAX },
				  },
			[](const String &in_text) { return in_text.hex_to_int(); });
}

TEST_CASE("[String] hex_to_int gives zero for text that is not hex") {
	MUTE_ERROR_PRINTING
	expect_parsed({
						  { "qwerty", 0 },
						  { "QWERTY", 0 },
						  { "0xqwerty", 0 },
						  { "0x00qwerty", 0 },
						  { "qwerty00", 0 },
						  { "0x", 0 },
						  { "0x__", 0 },
						  { "__", 0 },
						  { "x12", 0 },
						  { "+", 0 },
						  { "+ff", 0 },
						  { " ff", 0 },
						  { "ff ", 0 },
						  { "f f", 0 },
						  { "--0x78", 0 },
				  },
			[](const String &in_text) { return in_text.hex_to_int(); });
	UNMUTE_ERROR_PRINTING
}

TEST_CASE("[String] bin_to_int accepts a sign and an optional 0b prefix") {
	expect_parsed({
						  { "", 0 },
						  { "0", 0 },
						  { "0b0", 0 },
						  { "0b", 0 },
						  { "1", 1 },
						  { "0b1", 1 },
						  { "0b1010", 10 },
						  { "0B1010", 10 },
						  { "-1010", -10 },
						  { "-0b11", -3 },
						  { "0b0111111111111111111111111111111111111111111111111111111111111111", INT64_MAX },
				  },
			[](const String &in_text) { return in_text.bin_to_int(); });
}

TEST_CASE("[String] bin_to_int gives zero for text that is not binary") {
	expect_parsed({
						  { "qwerty", 0 },
						  { "QWERTY", 0 },
						  { "0bqwerty", 0 },
						  { "0b00qwerty", 0 },
						  { "qwerty00", 0 },
						  { "0x__", 0 },
						  { "0b__", 0 },
						  { "__", 0 },
						  { "b12", 0 },
						  { "+", 0 },
						  { "-", 0 },
						  { "0x12ab", 0 },
						  { " 11", 0 },
						  { "11 ", 0 },
						  { "1 1", 0 },
						  { "--0b11", 0 },
				  },
			[](const String &in_text) { return in_text.bin_to_int(); });
}

TEST_CASE("[String] Integers too large for 64 bits are clamped") {
	MUTE_ERROR_PRINTING
	expect_parsed({
						  { "9223372036854775807", INT64_MAX },
						  { "9223372036854775808", INT64_MAX },
						  { "9999999999999999999", INT64_MAX },
						  { "999999999999999999999999999999999999999999999999999999999", INT64_MAX },
						  { "-9223372036854775808", INT64_MIN },
						  { "-9223372036854775809", INT64_MIN },
						  { "-9999999999999999999", INT64_MIN },
						  { "-999999999999999999999999999999999999999999999999999999999", INT64_MIN },
				  },
			[](const String &in_text) { return in_text.to_int(); });
	expect_parsed({
						  { "0x7fffffffffffffff", INT64_MAX },
						  { "0x8000000000000000", INT64_MAX },
						  { "0xFFFFFFFFFFFFFFFFFFFFFFF", INT64_MAX },
						  { "-0x8000000000000000", INT64_MIN },
						  { "-0x8000000000000001", INT64_MIN },
						  { "-0xFFFFFFFFFFFFFFFFFFFFFFF", INT64_MIN },
				  },
			[](const String &in_text) { return in_text.hex_to_int(); });
	expect_parsed({
						  { "0b111111111111111111111111111111111111111111111111111111111111111111111111111111111", INT64_MAX },
						  { "-0b111111111111111111111111111111111111111111111111111111111111111111111111111111111", INT64_MIN },
				  },
			[](const String &in_text) { return in_text.bin_to_int(); });
	UNMUTE_ERROR_PRINTING
}

TEST_CASE("[String] The wide to_int clamps the same way") {
	MUTE_ERROR_PRINTING
	CHECK(String::to_int(U"9223372036854775807", -1, true) == INT64_MAX);
	CHECK(String::to_int(U"9223372036854775808", -1, true) == INT64_MAX);
	CHECK(String::to_int(U"-9223372036854775808", -1, true) == INT64_MIN);
	CHECK(String::to_int(U"-9223372036854775809", -1, true) == INT64_MIN);
	UNMUTE_ERROR_PRINTING
}

TEST_CASE("[String] An overflow is reported once and only when it happens") {
	ErrorDetector detector;
	MUTE_ERROR_PRINTING
	CHECK(String("9223372036854775807").to_int() == INT64_MAX);
	CHECK_FALSE(detector.has_error);
	CHECK(String("9223372036854775808").to_int() == INT64_MAX);
	CHECK(detector.has_error);
	UNMUTE_ERROR_PRINTING
}

TEST_CASE("[String] hex_decode turns pairs of digits into bytes") {
	CHECK(String("00ff10Ab").hex_decode() == Vector<uint8_t>({ 0x00, 0xFF, 0x10, 0xAB }));
	CHECK(String().hex_decode().is_empty());

	MUTE_ERROR_PRINTING
	for (const char *bad : { "abc", "0g", "00 1" }) {
		INFO(bad);
		CHECK(String(bad).hex_decode().is_empty());
	}
	UNMUTE_ERROR_PRINTING
}

TEST_CASE("[String] to_float reads decimals and ignores trailing text") {
	const struct {
		const char *text;
		double expected;
	} rows[] = {
		{ "-12348298412.2", -12348298412.2 },
		{ "0.05", 0.05 },
		{ "2.0002", 2.0002 },
		{ " -0.0001", -0.0001 },
		{ "0", 0.0 },
		{ "000", 0.0 },
		{ "123", 123.0 },
		{ "0.0", 0.0 },
		{ "000.000", 0.0 },
		{ "000.007", 0.007 },
		{ "234__", 234.0 },
		{ "3..14", 3.0 },
	};
	for (const auto &row : rows) {
		INFO(row.text);
		CHECK(Math::abs(String(row.text).to_float() - row.expected) <= 0.00001);
	}
}

TEST_CASE("[String] to_float gives zero when the text does not start with a number") {
	for (const char *text : { "qwerty", "qwerty123", "0xffff", "0b1010", "--3.13", "__345" }) {
		INFO(text);
		CHECK(String(text).to_float() == 0);
	}
}

TEST_CASE("[String] to_float turns a huge exponent into infinity") {
	CHECK(String("1e308").to_float() == 1e308);
	CHECK(String("-1e308").to_float() == -1e308);
	for (const char *text : { "2e308", "3e400", "1e511" }) {
		INFO(text);
		CHECK(String(text).to_float() == Math::INF);
		CHECK(String(String("-") + text).to_float() == -Math::INF);
	}

	// From 512 up the reader also prints a warning.
	MUTE_ERROR_PRINTING
	CHECK(String("1e512").to_float() == Math::INF);
	CHECK(String("-1e512").to_float() == -Math::INF);
	UNMUTE_ERROR_PRINTING
}

} // namespace TestStringNumbers
