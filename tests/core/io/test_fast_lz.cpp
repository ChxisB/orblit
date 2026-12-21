/**************************************************************************/
/*  test_fast_lz.cpp                                                      */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_fast_lz)

#include "core/containers/local_vector.h"
#include "core/io/fast_lz.h"
#include "core/math/random_pcg.h"

namespace TestFastLZ {

using Bytes = LocalVector<uint8_t>;

// Literal runs and repeats from near and far, to reach every instruction.
static Bytes make_data(uint32_t in_size, uint32_t in_alphabet, RandomPCG &io_random) {
	Bytes data;
	while (data.size() < in_size) {
		if (data.size() > 8 && io_random.rand(3) == 0) {
			const uint32_t reach = io_random.rand(4) == 0 ? 80000 : 300;
			const uint32_t back = 1 + io_random.rand(MIN(data.size(), reach));
			const uint32_t length = 3 + io_random.rand(io_random.rand(10) == 0 ? 2000 : 20);
			for (uint32_t i = 0; i < length; i++) {
				const uint8_t byte = data[data.size() - back];
				data.push_back(byte);
			}
		} else {
			for (uint32_t i = 1 + io_random.rand(60); i > 0; i--) {
				data.push_back(io_random.rand(in_alphabet));
			}
		}
	}
	data.resize(in_size);
	return data;
}

static bool is_same(const Bytes &in_left, const Bytes &in_right) {
	return in_left.size() == in_right.size() && memcmp(in_left.ptr(), in_right.ptr(), in_left.size()) == 0;
}

static bool comes_back(const Bytes &in_data) {
	const uint32_t bound = in_data.size() + in_data.size() / 32 + 1;
	Bytes packed;
	packed.resize(bound);
	const int32_t packed_size = FastLZ::compress(in_data.ptr(), in_data.size(), packed.ptr());
	Bytes unpacked;
	unpacked.resize(in_data.size());
	const int32_t size = FastLZ::decompress(packed.ptr(), packed_size, unpacked.ptr(), unpacked.size());
	return uint32_t(packed_size) <= bound && uint32_t(size) == in_data.size() && is_same(unpacked, in_data);
}

TEST_CASE("[FastLZ] Blocks of every shape come back as they were") {
	RandomPCG random(11);
	for (const uint32_t size : { 1, 3, 16, 33, 300, 8193, 65535, 65536, 200000 }) {
		for (const uint32_t alphabet : { 1, 2, 16, 256 }) {
			CAPTURE(size);
			CAPTURE(alphabet);
			CHECK(comes_back(make_data(size, alphabet, random)));
		}
	}
}

static Bytes unpack(const Bytes &in_block, uint32_t in_room) {
	Bytes out;
	out.resize(in_room);
	const int32_t size = FastLZ::decompress(in_block.ptr(), in_block.size(), out.ptr(), in_room);
	out.resize(size);
	return out;
}

static Bytes make_bytes(const char *in_text) {
	Bytes bytes;
	for (const char *at = in_text; *at; at++) {
		bytes.push_back(*at);
	}
	return bytes;
}

TEST_CASE("[FastLZ] Reads each instruction of a level 1 block") {
	// Three literals, a short repeat, a long repeat and a last literal.
	const Bytes block = { 0x02, 'a', 'b', 'c', 0x20, 0x02, 0xe0, 0x00, 0x00, 0x00, 'd' };
	CHECK(is_same(unpack(block, 32), make_bytes("abcabccccccccccd")));
}

TEST_CASE("[FastLZ] Reads chained lengths and far distances in a level 2 block") {
	// "ab", then 9000 bytes repeated from 2 back.
	Bytes block = { 0x21, 'a', 'b', 0xe0 };
	for (int i = 0; i < 35; i++) {
		block.push_back(255);
	}
	// The end of that length, its distance, then 3 bytes from 8201 back.
	for (const uint8_t byte : { 66, 0x01, 0x3f, 0xff, 0x00, 0x09, 0x00, int('q') }) {
		block.push_back(byte);
	}

	const Bytes out = unpack(block, 10000);
	REQUIRE(out.size() == 9006);
	CHECK(out[9001] == 'b');
	CHECK(out[9002] == 'b');
	CHECK(out[9003] == 'a');
	CHECK(out[9004] == 'b');
	CHECK(out[9005] == 'q');
}

TEST_CASE("[FastLZ] Damaged blocks are refused") {
	CHECK(unpack(Bytes(), 16).is_empty());
	// A level that does not exist.
	CHECK(unpack({ 0x42, 'a', 'b', 'c' }, 16).is_empty());
	// A literal run longer than the block.
	CHECK(unpack({ 0x05, 'a', 'b' }, 16).is_empty());
	// A repeat from before the first byte.
	CHECK(unpack({ 0x00, 'a', 0x20, 0x01 }, 16).is_empty());
	// A repeat cut off before its distance.
	CHECK(unpack({ 0x00, 'a', 0x20 }, 16).is_empty());
	// More output than there is room for.
	CHECK(unpack({ 0x00, 'a', 0xe0, 0x20, 0x00 }, 16).is_empty());
}

} // namespace TestFastLZ
