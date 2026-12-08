/**************************************************************************/
/*  mote_id.h                                                             */

#pragma once

#include "core/containers/hashfuncs.h"
#include "core/typedefs.h"

// A handle to one mote. The low half is a slot in the world's table. The high half counts how many motes
// have used that slot, so a handle to a destroyed mote never reaches the one that took its place. The
// zero value is invalid, which is why a generation starts at one.
class MoteId final {
	uint64_t bits = 0;

public:
	constexpr MoteId() = default;
	constexpr MoteId(uint32_t in_index, uint32_t in_generation) :
			bits((uint64_t(in_generation) << 32) | in_index) {}

	[[nodiscard]] static constexpr MoteId from_bits(uint64_t in_bits_arg) {
		MoteId id;
		id.bits = in_bits_arg;
		return id;
	}
	// The generation that follows `in_generation`. Zero is skipped so a handle never turns invalid.
	[[nodiscard]] static constexpr uint32_t next_generation(uint32_t in_generation) {
		return in_generation == UINT32_MAX ? 1 : in_generation + 1;
	}

	[[nodiscard]] constexpr uint32_t get_index() const { return uint32_t(bits); }
	[[nodiscard]] constexpr uint32_t get_generation() const { return uint32_t(bits >> 32); }
	[[nodiscard]] constexpr uint64_t get_bits() const { return bits; }
	[[nodiscard]] constexpr bool is_valid() const { return get_generation() != 0; }

	constexpr bool operator==(const MoteId &in_other) const { return bits == in_other.bits; }
	constexpr bool operator!=(const MoteId &in_other) const { return bits != in_other.bits; }
	[[nodiscard]] uint32_t hash() const { return hash_one_uint64(bits); }
};
