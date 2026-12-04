/**************************************************************************/
/*  test_marshalls.cpp                                                    */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_marshalls)

#include "core/io/marshalls.h"
#include "core/object/script_language.h"

namespace TestMarshalls {

struct VariantEncoding {
	Variant value;
	const char *hex;
};

// Writes `value` with `encode`, checks the bytes against `hex` (lowest byte
// first, two digits per byte) and reads them back with `decode`.
template <typename Value>
void check_layout(Value value, const String &hex, unsigned int (*encode)(Value, uint8_t *), Value (*decode)(const uint8_t *)) {
	const unsigned int width = hex.length() / 2;
	uint8_t bytes[8] = {};
	CHECK(encode(value, bytes) == width);
	CHECK(String::hex_encode_buffer(bytes, width) == hex);
	CHECK(decode(bytes) == value);
}

String encoded_hex(const Variant &value) {
	uint8_t buffer[64] = {};
	int length = 0;
	CHECK(encode_variant(value, buffer, length) == OK);
	return String::hex_encode_buffer(buffer, length);
}

// Decodes `hex` and checks the decoder consumed every byte.
Variant decoded_from_hex(const String &hex) {
	const Vector<uint8_t> bytes = hex.hex_decode();
	Variant value;
	int consumed = 0;
	CHECK(decode_variant(value, bytes.ptr(), bytes.size(), &consumed) == OK);
	CHECK(consumed == bytes.size());
	return value;
}

TEST_CASE("[Marshalls] 16 bit integers are stored lowest byte first") {
	check_layout<uint16_t>(0x1234, "3412", encode_uint16, decode_uint16);
	check_layout<uint16_t>(0x00ff, "ff00", encode_uint16, decode_uint16);
	check_layout<uint16_t>(0, "0000", encode_uint16, decode_uint16);
	check_layout<uint16_t>(0xffff, "ffff", encode_uint16, decode_uint16);
}

TEST_CASE("[Marshalls] 32 bit integers are stored lowest byte first") {
	check_layout<uint32_t>(0x12345678, "78563412", encode_uint32, decode_uint32);
	check_layout<uint32_t>(0x000000ff, "ff000000", encode_uint32, decode_uint32);
	check_layout<uint32_t>(0xff000000, "000000ff", encode_uint32, decode_uint32);
}

TEST_CASE("[Marshalls] 64 bit integers are stored lowest byte first") {
	check_layout<uint64_t>(0x0f123456789abcdef, "efcdab89674523f1", encode_uint64, decode_uint64);
	check_layout<uint64_t>(1, "0100000000000000", encode_uint64, decode_uint64);
	check_layout<uint64_t>(0x8000000000000000, "0000000000000080", encode_uint64, decode_uint64);
}

TEST_CASE("[Marshalls] Floating point numbers use the IEEE 754 layouts") {
	// 0.33325195 is 0x3555 as a half: sign 0, exponent 01101, fraction 0101010101.
	check_layout<float>(0.33325195f, "5535", encode_half, decode_half);
	check_layout<float>(1.0f, "003c", encode_half, decode_half);
	check_layout<float>(-2.0f, "00c0", encode_half, decode_half);

	// 0.15625 is 0x3e200000 as a single.
	check_layout<float>(0.15625f, "0000203e", encode_float, decode_float);
	check_layout<float>(1.0f, "0000803f", encode_float, decode_float);
	check_layout<float>(-0.5f, "000000bf", encode_float, decode_float);

	// One third is 0x3fd5555555555555 as a double.
	check_layout<double>(1.0 / 3.0, "555555555555d53f", encode_double, decode_double);
	check_layout<double>(-2.0, "00000000000000c0", encode_double, decode_double);
	check_layout<double>(1.0, "000000000000f03f", encode_double, decode_double);
}

TEST_CASE("[Marshalls] C strings are stored with their terminating zero") {
	uint8_t data[8] = {};
	CHECK(encode_cstring("Orblit", data) == 7);
	CHECK(String::hex_encode_buffer(data, 7) == "4f72626c697400");

	CHECK(encode_cstring("", data) == 1);
	CHECK(data[0] == 0);
}

TEST_CASE("[Marshalls] Scalar variants encode to a header and a value") {
	const VariantEncoding cases[] = {
		{ Variant(), "00000000" },
		{ true, "0100000001000000" },
		{ false, "0100000000000000" },
		{ 0x12345678, "0200000078563412" },
		{ -1, "02000000ffffffff" },
		{ uint64_t(0x0f123456789abcdef), "02000100efcdab89674523f1" },
		{ int64_t(1) << 40, "02000100"
							"0000000000010000" },
		{ 0.15625f, "030000000000203e" },
		{ 0.33333333333333333, "03000100555555555555d53f" },
	};
	for (const VariantEncoding &item : cases) {
		CHECK_MESSAGE(encoded_hex(item.value) == item.hex, vformat("Encoding %s.", item.value));
	}
}

TEST_CASE("[Marshalls] Scalar variants decode back to their value") {
	const VariantEncoding cases[] = {
		{ Variant(), "00000000" },
		{ true, "0100000001000000" },
		{ 0x12345678, "0200000078563412" },
		{ -1, "02000000ffffffff" },
		{ uint64_t(0x0f123456789abcdef), "02000100efcdab89674523f1" },
		{ 0.15625f, "030000000000203e" },
		{ 0.33333333333333333, "03000100555555555555d53f" },
	};
	for (const VariantEncoding &item : cases) {
		const Variant decoded = decoded_from_hex(item.hex);
		CHECK_MESSAGE(decoded.get_type() == item.value.get_type(), vformat("Type of %s.", item.hex));
		CHECK_MESSAGE(decoded == item.value, vformat("Value of %s.", item.hex));
	}
}

TEST_CASE("[Marshalls] Strings are padded to a multiple of four bytes") {
	const VariantEncoding cases[] = {
		{ "", "0400000000000000" },
		{ "a", "040000000100000061000000" },
		{ "abcd", "0400000004000000"
				  "61626364" },
		{ "abcde", "0400000005000000"
				   "6162636465000000" },
	};
	for (const VariantEncoding &item : cases) {
		CHECK_MESSAGE(encoded_hex(item.value) == item.hex, vformat("Encoding %s.", item.value));
		CHECK_MESSAGE(decoded_from_hex(item.hex) == item.value, vformat("Decoding %s.", item.hex));
	}
}

TEST_CASE("[Marshalls] An untyped array lists its elements after the count") {
	const String hex = "1c000000"
					   "02000000"
					   "0200000007000000"
					   "0100000001000000";
	CHECK(encoded_hex(Array({ 7, true })) == hex);

	const Array decoded = decoded_from_hex(hex);
	CHECK(decoded == Array({ 7, true }));
	CHECK(decoded.get_typed_builtin() == Variant::NIL);
}

TEST_CASE("[Marshalls] A typed array states the element type before its size") {
	Array array;
	array.set_typed(Variant::INT, StringName(), Ref<Script>());
	array.push_back(Variant(uint64_t(0x0f123456789abcdef)));

	// Header with the built-in kind flag, element type, count, then one wide integer.
	const String hex = "1c000100"
					   "02000000"
					   "01000000"
					   "02000100efcdab89674523f1";
	CHECK(encoded_hex(array) == hex);

	const Array decoded = decoded_from_hex(hex);
	CHECK(decoded.get_typed_builtin() == Variant::INT);
	CHECK(decoded.size() == 1);
	CHECK(decoded[0] == Variant(uint64_t(0x0f123456789abcdef)));
}

TEST_CASE("[Marshalls] A typed dictionary states key and value types before its size") {
	const Variant wide_int(uint64_t(0x0f123456789abcdef));
	Dictionary dictionary;
	dictionary.set_typed(Variant::INT, StringName(), Ref<Script>(), Variant::INT, StringName(), Ref<Script>());
	dictionary[wide_int] = wide_int;

	// The built-in kind flag is set for both the key and the value.
	const String hex = "1b000500"
					   "02000000"
					   "02000000"
					   "01000000"
					   "02000100efcdab89674523f1"
					   "02000100efcdab89674523f1";
	CHECK(encoded_hex(dictionary) == hex);

	const Dictionary decoded = decoded_from_hex(hex);
	CHECK(decoded.get_typed_key_builtin() == Variant::INT);
	CHECK(decoded.get_typed_value_builtin() == Variant::INT);
	CHECK(decoded.size() == 1);
	CHECK(decoded.has(wide_int));
	CHECK(decoded[wide_int] == wide_int);
}

TEST_CASE("[Marshalls] Decoding rejects a header that is too short or names an unknown type") {
	MUTE_ERROR_PRINTING;
	for (const String hex : { "00", "000000", "ff000000" }) {
		const Vector<uint8_t> bytes = hex.hex_decode();
		Variant value;
		int consumed = 0;
		CHECK_MESSAGE(decode_variant(value, bytes.ptr(), bytes.size(), &consumed) == ERR_INVALID_DATA, hex);
		CHECK_MESSAGE(consumed == 0, hex);
	}
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Marshalls] Decoding rejects a body that stops early") {
	MUTE_ERROR_PRINTING;
	// An integer with half its value, a string longer than its data and an array missing its elements.
	for (const String hex : { "0200000078", "04000000ffffff7f", "1c00000002000000" }) {
		const Vector<uint8_t> bytes = hex.hex_decode();
		Variant value;
		CHECK_MESSAGE(decode_variant(value, bytes.ptr(), bytes.size()) != OK, hex);
	}
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Marshalls] Decoding drops a typed dictionary entry with a value of the wrong type") {
	const String header = "1b000500"
						  "04000000"
						  "02000000"
						  "01000000"
						  "04000000010000006b000000";
	MUTE_ERROR_PRINTING;
	const Dictionary decoded = decoded_from_hex(header + "040000000100000078000000");
	UNMUTE_ERROR_PRINTING;
	CHECK(decoded.is_empty());
}

TEST_CASE("[Marshalls] Decoding rejects padding and counts that do not add up") {
	// A byte array without its padding, a negative string count and a path
	// whose two name counts overflow 32 bits when added.
	MUTE_ERROR_PRINTING;
	for (const String hex : { "1d0000000100000005", "22000000ffffffff", "16000000ffffffff0100008000000000" }) {
		const Vector<uint8_t> bytes = hex.hex_decode();
		Variant value;
		CHECK_MESSAGE(decode_variant(value, bytes.ptr(), bytes.size()) != OK, hex);
	}
	UNMUTE_ERROR_PRINTING;
}

TEST_CASE("[Marshalls] Decoding frees an object whose properties stop early") {
	// An "Object" that announces one property and then ends.
	const Vector<uint8_t> bytes = String("18000000060000004f626a656374000001000000").hex_decode();
	const int objects_before = ObjectRegistry::get_object_count();

	Variant value;
	MUTE_ERROR_PRINTING;
	CHECK(decode_variant(value, bytes.ptr(), bytes.size(), nullptr, true) != OK);
	UNMUTE_ERROR_PRINTING;

	CHECK(ObjectRegistry::get_object_count() == objects_before);
}

} // namespace TestMarshalls
