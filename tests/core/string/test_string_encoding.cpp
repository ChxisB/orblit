/**************************************************************************/
/*  test_string_encoding.cpp                                              */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_string_encoding)

#include "core/string/ustring.h"

namespace TestStringEncoding {

// Four characters that take one, two, three and four bytes in UTF-8: A, e acute, euro sign and a G clef.
const char32_t SAMPLE_POINTS[] = { 0x41, 0xE9, 0x20AC, 0x1D11E, 0 };
const uint8_t SAMPLE_UTF8[] = { 0x41, 0xC3, 0xA9, 0xE2, 0x82, 0xAC, 0xF0, 0x9D, 0x84, 0x9E, 0 };
const char16_t SAMPLE_UTF16[] = { 0x41, 0xE9, 0x20AC, 0xD834, 0xDD1E, 0 };

// Compares code point by code point, which also works for text that holds lone surrogates.
bool has_code_points(const String &in_text, const Vector<char32_t> &in_expected) {
	if (in_text.length() != in_expected.size()) {
		return false;
	}
	for (int i = 0; i < in_expected.size(); i++) {
		if (in_text[i] != in_expected[i]) {
			return false;
		}
	}
	return true;
}

template <class Unit>
Vector<uint8_t> bytes_of(const CharStringT<Unit> &in_encoded) {
	Vector<uint8_t> bytes;
	for (int i = 0; i < in_encoded.length(); i++) {
		bytes.push_back(uint8_t(in_encoded[i]));
	}
	return bytes;
}

struct Decoded {
	Error error = OK;
	String text;
	// The static constructor reads the same bytes and must agree with the appending one.
	String from_static;
};

Decoded decode_utf8(const Vector<uint8_t> &in_bytes) {
	Vector<char> terminated;
	for (const uint8_t byte : in_bytes) {
		terminated.push_back(char(byte));
	}
	terminated.push_back(0);

	Decoded decoded;
	decoded.error = decoded.text.append_utf8(terminated.ptr());
	decoded.from_static = String::utf8(terminated.ptr());
	return decoded;
}

Decoded decode_utf16(const Vector<char16_t> &in_units) {
	Vector<char16_t> terminated = in_units;
	terminated.push_back(0);

	Decoded decoded;
	decoded.error = decoded.text.append_utf16(terminated.ptr());
	decoded.from_static = String::utf16(terminated.ptr());
	return decoded;
}

TEST_CASE("[String] Every literal type converts to the same code points") {
	const Vector<char32_t> hello({ 'H', 'e', 'l', 'l', 'o' });

	String assigned_narrow;
	assigned_narrow = "Hello";
	String assigned_wide;
	assigned_wide = L"Hello";
	String assigned_utf32;
	assigned_utf32 = U"Hello";
	CHECK(has_code_points(assigned_narrow, hello));
	CHECK(has_code_points(assigned_wide, hello));
	CHECK(has_code_points(assigned_utf32, hello));

	CHECK(has_code_points(String("Hello"), hello));
	CHECK(has_code_points(String(L"Hello"), hello));
	CHECK(has_code_points(String(U"Hello"), hello));

	// A span cuts the Latin-1 text at its own length, not at the terminator.
	CHECK(String::latin1(Span("Sheep", 3)) == "She");
}

TEST_CASE("[String] UTF-8 encodes each width and reads it back") {
	const String text = SAMPLE_POINTS;
	Vector<uint8_t> widths;
	const Vector<uint8_t> encoded = bytes_of(text.utf8(&widths));

	CHECK(encoded == Vector<uint8_t>({ 0x41, 0xC3, 0xA9, 0xE2, 0x82, 0xAC, 0xF0, 0x9D, 0x84, 0x9E }));
	CHECK(widths == Vector<uint8_t>({ 1, 2, 3, 4 }));

	const Decoded decoded = decode_utf8(encoded);
	CHECK(decoded.error == OK);
	CHECK(decoded.text == SAMPLE_POINTS);
	CHECK(decoded.from_static == SAMPLE_POINTS);

	String from_span;
	CHECK(from_span.append_utf8(Span<char>((const char *)SAMPLE_UTF8, 10)) == OK);
	CHECK(from_span == SAMPLE_POINTS);
}

TEST_CASE("[String] UTF-8 skips a leading byte order mark") {
	Vector<uint8_t> bytes({ 0xEF, 0xBB, 0xBF });
	bytes.append_array(Vector<uint8_t>({ 0xE2, 0x82, 0xAC, 0x41 }));

	const Decoded decoded = decode_utf8(bytes);
	CHECK(decoded.error == OK);
	CHECK(has_code_points(decoded.text, Vector<char32_t>({ 0x20AC, 0x41 })));
	CHECK(decoded.from_static == decoded.text);
}

TEST_CASE("[String] UTF-8 turns every ill-formed byte into a replacement character") {
	// The rows are the examples in tables 3.8 to 3.11 of the Unicode standard, plus a lead byte that is too high.
	struct Row {
		const char *rule;
		Vector<uint8_t> bytes;
		Vector<char32_t> expected;
	};
	const Row rows[] = {
		{ "overlong forms", Vector<uint8_t>({ 0xC0, 0xAF, 0xE0, 0x80, 0xBF, 0xF0, 0x81, 0x82, 0x41 }),
				Vector<char32_t>({ 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0x41 }) },
		{ "encoded surrogates", Vector<uint8_t>({ 0xED, 0xA0, 0x80, 0xED, 0xBF, 0xBF, 0xED, 0xAF, 0x41 }),
				Vector<char32_t>({ 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0x41 }) },
		{ "stray bytes", Vector<uint8_t>({ 0xF4, 0x91, 0x92, 0x93, 0xFF, 0x41, 0x80, 0xBF, 0x42 }),
				Vector<char32_t>({ 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0x41, 0xFFFD, 0xFFFD, 0x42 }) },
		{ "truncated sequences", Vector<uint8_t>({ 0xE1, 0x80, 0xE2, 0xF0, 0x91, 0x92, 0xF1, 0xBF, 0x41 }),
				Vector<char32_t>({ 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0x41 }) },
		{ "lead byte above U+10FFFF", Vector<uint8_t>({ 0xF5, 0x80, 0x80, 0x80, 0x41 }),
				Vector<char32_t>({ 0xFFFD, 0xFFFD, 0xFFFD, 0xFFFD, 0x41 }) },
	};

	MUTE_ERROR_PRINTING
	for (const Row &row : rows) {
		INFO(row.rule);
		const Decoded decoded = decode_utf8(row.bytes);
		CHECK(decoded.error == ERR_INVALID_DATA);
		CHECK(has_code_points(decoded.text, row.expected));
		CHECK(decoded.from_static == decoded.text);
	}
	UNMUTE_ERROR_PRINTING
}

TEST_CASE("[String] UTF-8 encoder writes the old long forms and replaces what it cannot hold") {
	MUTE_ERROR_PRINTING
	String text;
	text.resize_uninitialized(5);
	char32_t *points = text.ptrw();
	points[0] = 0x41;
	points[1] = 0x3FFFFFF; // The largest five byte value.
	points[2] = 0x7FFFFFFF; // The largest six byte value.
	points[3] = 0xFFFFFFFF; // Beyond even that, so it becomes U+FFFD.
	points[4] = 0;

	Vector<uint8_t> widths;
	const Vector<uint8_t> encoded = bytes_of(text.utf8(&widths));
	CHECK(encoded == Vector<uint8_t>({ 0x41, 0xFB, 0xBF, 0xBF, 0xBF, 0xBF, 0xFD, 0xBF, 0xBF, 0xBF, 0xBF, 0xBF, 0xEF, 0xBF, 0xBD }));
	CHECK(widths == Vector<uint8_t>({ 1, 5, 6, 3 }));
	UNMUTE_ERROR_PRINTING
}

TEST_CASE("[String] UTF-16 encodes surrogate pairs and reads them back") {
	const String text = SAMPLE_POINTS;
	const Char16String encoded = text.utf16();
	CHECK(encoded.length() == 5);
	CHECK(memcmp(encoded.get_data(), SAMPLE_UTF16, 5 * sizeof(char16_t)) == 0);

	const Decoded decoded = decode_utf16(Vector<char16_t>({ 0x41, 0xE9, 0x20AC, 0xD834, 0xDD1E }));
	CHECK(decoded.error == OK);
	CHECK(decoded.text == SAMPLE_POINTS);
	CHECK(decoded.from_static == SAMPLE_POINTS);

	String from_span;
	CHECK(from_span.append_utf16(Span(SAMPLE_UTF16, 5)) == OK);
	CHECK(from_span == SAMPLE_POINTS);
	CHECK(String::utf16(Span(SAMPLE_UTF16, 5)) == SAMPLE_POINTS);
}

TEST_CASE("[String] UTF-16 takes its byte order from a leading mark") {
	const Vector<char32_t> expected({ 0x41, 0xE9, 0x20AC, 0x1D11E });

	const Decoded little = decode_utf16(Vector<char16_t>({ 0xFEFF, 0x41, 0xE9, 0x20AC, 0xD834, 0xDD1E }));
	CHECK(little.error == OK);
	CHECK(has_code_points(little.text, expected));
	CHECK(little.from_static == little.text);

	// The same units with their bytes swapped, as a big-endian file would hold them.
	const Decoded big = decode_utf16(Vector<char16_t>({ 0xFFFE, 0x4100, 0xE900, 0xAC20, 0x34D8, 0x1EDD }));
	CHECK(big.error == OK);
	CHECK(has_code_points(big.text, expected));
	CHECK(big.from_static == big.text);
}

TEST_CASE("[String] UTF-16 keeps a lone surrogate and reports it") {
	struct Row {
		const char *rule;
		Vector<char16_t> units;
	};
	const Row rows[] = {
		{ "trail surrogate on its own", Vector<char16_t>({ 0x45, 0x304A, 0xDFA4 }) },
		{ "lead surrogate before an ordinary character", Vector<char16_t>({ 0x45, 0xD83C, 0x46 }) },
	};

	MUTE_ERROR_PRINTING
	for (const Row &row : rows) {
		INFO(row.rule);
		const Decoded decoded = decode_utf16(row.units);
		CHECK(decoded.error == ERR_PARSE_ERROR);
		Vector<char32_t> kept;
		for (const char16_t unit : row.units) {
			kept.push_back(unit);
		}
		CHECK(has_code_points(decoded.text, kept));
		CHECK(decoded.from_static == decoded.text);
	}
	UNMUTE_ERROR_PRINTING
}

TEST_CASE("[String] UTF-16 encoder splits the top of the range and replaces what is beyond it") {
	MUTE_ERROR_PRINTING
	String text;
	text.resize_uninitialized(5);
	char32_t *points = text.ptrw();
	points[0] = 0x41;
	points[1] = 0x10000; // The first value that needs a pair.
	points[2] = 0x10FFFF; // The last value that has one.
	points[3] = 0x110000; // Beyond Unicode, so it becomes U+FFFD.
	points[4] = 0;

	const Char16String encoded = text.utf16();
	const char16_t expected[] = { 0x41, 0xD800, 0xDC00, 0xDBFF, 0xDFFF, 0xFFFD };
	CHECK(encoded.length() == 6);
	if (encoded.length() == 6) {
		CHECK(memcmp(encoded.get_data(), expected, sizeof(expected)) == 0);
	}
	UNMUTE_ERROR_PRINTING
}

TEST_CASE("[String] Plain text survives the ASCII round trip") {
	const String text = U"Primero Leche";
	CHECK(String(text.ascii(false).get_data()) == text);
	CHECK(String(text.ascii(true).get_data()) == text);
}

} // namespace TestStringEncoding
