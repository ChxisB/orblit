/**************************************************************************/
/*  test_string_checks.cpp                                                */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_string_checks)

#include "core/string/ustring.h"
#include "core/variant/variant.h"

namespace TestStringChecks {

// One row per text. Each flag is the answer of the matching is_* function.
struct ShapeRow {
	const char *text;
	bool numeric;
	bool integer;
	bool hex;
	bool prefixed_hex;
	bool floating;
	bool ascii_identifier;
	bool unicode_identifier;
};

const ShapeRow SHAPE_ROWS[] = {
	{ "-7", true, true, true, false, true, false, false },
	{ "250", true, true, true, false, true, false, false },
	{ "3.5", true, false, false, false, true, false, false },
	{ "3,5", false, false, false, false, false, false, false },
	{ "2e3", false, false, true, false, true, false, false },
	{ "2e-3", false, false, false, false, true, false, false },
	{ "2e3e4", false, false, true, false, false, false, false },
	{ "0x1F", false, false, false, true, false, false, false },
	{ "CD", false, false, true, false, false, true, true },
	{ "Mesh2", false, false, false, false, false, true, true },
	{ "2Mesh", false, false, false, false, false, false, false },
	{ "Mesh*2", false, false, false, false, false, false, false },
	{ "文字", false, false, false, false, false, false, true },
	{ "2E3", false, false, true, false, true, false, false },
	{ "2E-3", false, false, false, false, true, false, false },
};

TEST_CASE("[String] number checks read the shape of the text") {
	for (const ShapeRow &row : SHAPE_ROWS) {
		const String text = String::utf8(row.text);
		CHECK_MESSAGE((text.is_numeric() == row.numeric), row.text);
		CHECK_MESSAGE((text.is_valid_int() == row.integer), row.text);
		CHECK_MESSAGE((text.is_valid_hex_number(false) == row.hex), row.text);
		CHECK_MESSAGE((text.is_valid_hex_number(true) == row.prefixed_hex), row.text);
		CHECK_MESSAGE((text.is_valid_float() == row.floating), row.text);
	}
}

TEST_CASE("[String] identifier checks accept letters and digits that do not lead") {
	for (const ShapeRow &row : SHAPE_ROWS) {
		const String text = String::utf8(row.text);
		CHECK_MESSAGE((text.is_valid_ascii_identifier() == row.ascii_identifier), row.text);
		CHECK_MESSAGE((text.is_valid_unicode_identifier() == row.unicode_identifier), row.text);
	}
}

struct SizeRow {
	uint64_t bytes;
	const char *expected;
};

TEST_CASE("[String] humanize_size picks the unit and cuts the decimals off without rounding") {
	const SizeRow rows[] = {
		{ 512, "512 B" },
		{ 2048, "2.00 KiB" },
		{ 3500000, "3.33 MiB" },
		{ 3221225472, "3.00 GiB" },
		{ 1649267441664, "1.50 TiB" },
	};
	for (const SizeRow &row : rows) {
		INFO(row.expected);
		CHECK(String::humanize_size(row.bytes) == String(row.expected));
	}
}

struct NameRow {
	const char16_t *name;
	const char16_t *expected;
};

TEST_CASE("[String] validate_node_name replaces only the characters a node name cannot hold") {
	const NameRow rows[] = {
		{ u"4096", u"4096" },
		{ u"Left Arm", u"Left Arm" },
		{ u"Pack ゲーム", u"Pack ゲーム" },
		{ u"Bad:name.with@marks%gone", u"Bad_name_with_marks_gone" },
		{ u"a/b\"c", u"a_b_c" },
	};
	for (const NameRow &row : rows) {
		const String name = String::utf16(row.name);
		CHECK((name.validate_node_name() == String::utf16(row.expected)));
	}
}

TEST_CASE("[String] validate_ascii_identifier writes an underscore for anything it cannot keep") {
	CHECK(String("").validate_ascii_identifier() == "_");
	CHECK(String("9lives").validate_ascii_identifier() == "_9lives");
	CHECK(String("two words").validate_ascii_identifier() == "two_words");
	CHECK(String(U"Mesh:@*#&世界").validate_ascii_identifier() == "Mesh_______");
}

TEST_CASE("[String] validate_unicode_identifier keeps letters from every script") {
	CHECK(String("").validate_unicode_identifier() == "_");
	CHECK(String("9lives").validate_unicode_identifier() == "_9lives");
	CHECK(String("two words").validate_unicode_identifier() == "two_words");
	CHECK(String(U"Mesh:@*#&世界").validate_unicode_identifier() == U"Mesh_____世界");
}

TEST_CASE("[String] the hash of equal text is equal and differs for other text") {
	const String first_copy = "Lantern";
	const String second_copy = "Lantern";
	const String other = "Lantern2";
	CHECK(first_copy.hash() == second_copy.hash());
	CHECK(first_copy.hash() != other.hash());
	CHECK(first_copy.hash64() == second_copy.hash64());
	CHECK(first_copy.hash64() != other.hash64());
}

TEST_CASE("[String] md5, sha1 and sha256 give the published digest of a sentence") {
	const String sentence = "A quiet river runs through the engine";
	CHECK(sentence.md5_text() == "95a67531d20873737397637d2172ff20");
	CHECK(sentence.sha1_text() == "efc623dc895379c005f716bf7a3e9b64a7eb2354");
	CHECK(sentence.sha256_text() == "4892691cb6923a15ea74a31b2edd9b7dbe071b2f74d6769a692e3e8ef26298d0");

	const Vector<uint8_t> md5 = {
		0x95, 0xA6, 0x75, 0x31, 0xD2, 0x08, 0x73, 0x73, 0x73, 0x97, 0x63, 0x7D, 0x21, 0x72, 0xFF, 0x20
	};
	const Vector<uint8_t> sha1 = {
		0xEF, 0xC6, 0x23, 0xDC, 0x89, 0x53, 0x79, 0xC0, 0x05, 0xF7,
		0x16, 0xBF, 0x7A, 0x3E, 0x9B, 0x64, 0xA7, 0xEB, 0x23, 0x54
	};
	const Vector<uint8_t> sha256 = {
		0x48, 0x92, 0x69, 0x1C, 0xB6, 0x92, 0x3A, 0x15, 0xEA, 0x74, 0xA3, 0x1B, 0x2E, 0xDD, 0x9B, 0x7D,
		0xBE, 0x07, 0x1B, 0x2F, 0x74, 0xD6, 0x76, 0x9A, 0x69, 0x2E, 0x3E, 0x8E, 0xF2, 0x62, 0x98, 0xD0
	};
	CHECK(sentence.md5_buffer() == md5);
	CHECK(sentence.sha1_buffer() == sha1);
	CHECK(sentence.sha256_buffer() == sha256);
}

TEST_CASE("[String] a character of a String variant is read by index through every accessor") {
	Variant text = String("abcd");

	bool valid = false;
	bool out_of_bounds = true;
	CHECK(text.get_indexed(2, valid, out_of_bounds) == String("c"));
	CHECK(valid);
	CHECK_FALSE(out_of_bounds);

	const Variant::ValidatedIndexedGetter validated = Variant::get_member_validated_indexed_getter(Variant::STRING);
	Variant from_validated;
	out_of_bounds = true;
	validated(&text, 2, &from_validated, &out_of_bounds);
	CHECK_FALSE(out_of_bounds);
	CHECK(from_validated == String("c"));

	const String plain = "abcd";
	const Variant::PTRIndexedGetter pointer = Variant::get_member_ptr_indexed_getter(Variant::STRING);
	String from_pointer;
	pointer(&plain, 2, &from_pointer);
	CHECK(from_pointer == String("c"));
}

TEST_CASE("[String] a character of a String variant is written by index through every accessor") {
	Variant text = String("abcd");

	bool valid = false;
	bool out_of_bounds = true;
	text.set_indexed(2, String("x"), valid, out_of_bounds);
	CHECK(valid);
	CHECK_FALSE(out_of_bounds);
	CHECK(text == String("abxd"));

	const Variant::ValidatedIndexedSetter validated = Variant::get_member_validated_indexed_setter(Variant::STRING);
	const Variant replacement = String("y");
	out_of_bounds = true;
	validated(&text, 0, &replacement, &out_of_bounds);
	CHECK_FALSE(out_of_bounds);
	CHECK(text == String("ybxd"));

	String plain = "abcd";
	const Variant::PTRIndexedSetter pointer = Variant::get_member_ptr_indexed_setter(Variant::STRING);
	const String single = "z";
	pointer(&plain, 3, &single);
	CHECK(plain == String("abcz"));
}

} // namespace TestStringChecks
