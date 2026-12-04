/**************************************************************************/
/*  test_stream_peer.cpp                                                  */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_stream_peer)

#include "core/io/stream_peer.h"

#include <limits>

namespace TestStreamPeer {

// Both byte orders must give the same values back.
static const bool BYTE_ORDERS[] = { false, true };

static Ref<StreamPeerBuffer> make_peer(bool in_big_endian) {
	Ref<StreamPeerBuffer> peer;
	peer.instantiate();
	peer->set_big_endian(in_big_endian);
	return peer;
}

// Writes each value with the put function, rewinds, and reads it back with
// the get function.
template <class Value>
static void check_round_trip(bool in_big_endian, void (StreamPeer::*in_put)(Value), Value (StreamPeer::*in_get)(), std::initializer_list<Value> in_values) {
	for (const Value &value : in_values) {
		const Ref<StreamPeerBuffer> peer = make_peer(in_big_endian);
		(peer.ptr()->*in_put)(value);
		peer->seek(0);
		CAPTURE(value);
		CHECK((peer.ptr()->*in_get)() == value);
		CHECK(peer->get_available_bytes() == 0);
	}
}

template <class Integer>
static Integer lowest() {
	return std::numeric_limits<Integer>::lowest();
}

template <class Integer>
static Integer highest() {
	return std::numeric_limits<Integer>::max();
}

TEST_CASE("[StreamPeer] a new buffer is empty and little endian") {
	const Ref<StreamPeerBuffer> peer = make_peer(false);
	CHECK_FALSE(peer->is_big_endian_enabled());
	CHECK(peer->get_size() == 0);
	CHECK(peer->get_position() == 0);
}

TEST_CASE("[StreamPeer] integers of every width come back unchanged in both byte orders") {
	for (const bool big_endian : BYTE_ORDERS) {
		CAPTURE(big_endian);
		check_round_trip<int8_t>(big_endian, &StreamPeer::put_8, &StreamPeer::get_8, { lowest<int8_t>(), -1, 0, 42, highest<int8_t>() });
		check_round_trip<uint8_t>(big_endian, &StreamPeer::put_u8, &StreamPeer::get_u8, { 0, 42, highest<uint8_t>() });
		check_round_trip<int16_t>(big_endian, &StreamPeer::put_16, &StreamPeer::get_16, { lowest<int16_t>(), -1, 0, 42, highest<int16_t>() });
		check_round_trip<uint16_t>(big_endian, &StreamPeer::put_u16, &StreamPeer::get_u16, { 0, 42, highest<uint16_t>() });
		check_round_trip<int32_t>(big_endian, &StreamPeer::put_32, &StreamPeer::get_32, { lowest<int32_t>(), -1, 0, 42, highest<int32_t>() });
		check_round_trip<uint32_t>(big_endian, &StreamPeer::put_u32, &StreamPeer::get_u32, { 0, 42, highest<uint32_t>() });
		check_round_trip<int64_t>(big_endian, &StreamPeer::put_64, &StreamPeer::get_64, { lowest<int64_t>(), -1, 0, 42, highest<int64_t>() });
		check_round_trip<uint64_t>(big_endian, &StreamPeer::put_u64, &StreamPeer::get_u64, { 0, 42, highest<uint64_t>() });
	}
}

TEST_CASE("[StreamPeer] floats and doubles come back unchanged in both byte orders") {
	for (const bool big_endian : BYTE_ORDERS) {
		CAPTURE(big_endian);
		check_round_trip<float>(big_endian, &StreamPeer::put_float, &StreamPeer::get_float, { 42.0f, -0.5f, 3.1415927f, highest<float>() });
		check_round_trip<double>(big_endian, &StreamPeer::put_double, &StreamPeer::get_double, { 42.0, -0.5, 3.141592653589793, highest<double>() });
	}
}

TEST_CASE("[StreamPeer] a half float keeps about three decimal digits") {
	for (const bool big_endian : BYTE_ORDERS) {
		const Ref<StreamPeerBuffer> peer = make_peer(big_endian);
		peer->put_half(3.1415927f);
		peer->put_half(0.5f);
		peer->seek(0);
		CHECK(peer->get_half() == doctest::Approx(3.14062f));
		CHECK(peer->get_half() == 0.5f);
		CHECK(peer->get_size() == 4);
	}
}

TEST_CASE("[StreamPeer] the byte order decides which byte of a number comes first") {
	const Vector<uint8_t> little_endian_bytes = { 0x04, 0x03, 0x02, 0x01, 0x08, 0x07 };
	const Vector<uint8_t> big_endian_bytes = { 0x01, 0x02, 0x03, 0x04, 0x07, 0x08 };

	for (const bool big_endian : BYTE_ORDERS) {
		const Ref<StreamPeerBuffer> peer = make_peer(big_endian);
		peer->put_u32(0x01020304);
		peer->put_u16(0x0708);
		CHECK(peer->get_data_array() == (big_endian ? big_endian_bytes : little_endian_bytes));
	}
}

TEST_CASE("[StreamPeer] strings and variants come back unchanged") {
	const Array array_value = { "Hello, World!", 42 };
	const Ref<StreamPeerBuffer> peer = make_peer(false);

	peer->put_string("Hello, World!");
	peer->put_utf8_string(String::utf8("Hello✩, World✩!"));
	peer->put_var(array_value);
	peer->put_var(Vector3(1, 2, 3));
	peer->seek(0);

	CHECK(peer->get_string() == "Hello, World!");
	CHECK(peer->get_utf8_string() == String::utf8("Hello✩, World✩!"));
	CHECK(peer->get_var() == Variant(array_value));
	CHECK(peer->get_var() == Variant(Vector3(1, 2, 3)));
	CHECK(peer->get_available_bytes() == 0);
}

TEST_CASE("[StreamPeer] values of different types are read back in the order they were written") {
	const Ref<StreamPeerBuffer> peer = make_peer(true);
	// Clearing drops what was written before.
	peer->put_u8(99);
	peer->clear();
	CHECK(peer->get_size() == 0);

	peer->put_u8(7);
	peer->put_double(2.5);
	peer->put_32(-9);
	peer->seek(0);
	CHECK(peer->get_u8() == 7);
	CHECK(peer->get_double() == 2.5);
	CHECK(peer->get_32() == -9);
}

TEST_CASE("[StreamPeer] reading a string from an empty buffer fails with an empty string") {
	const Ref<StreamPeerBuffer> peer = make_peer(false);

	MUTE_ERROR_PRINTING;
	CHECK(peer->get_string().is_empty());
	CHECK(peer->get_utf8_string().is_empty());
	UNMUTE_ERROR_PRINTING;
}

} // namespace TestStreamPeer
