/**************************************************************************/
/*  math_funcs_binary.h                                                   */

#pragma once

#include "core/typedefs.h"

namespace Math {

/* Functions to handle powers of 2 and shifting. */

// Returns `true` if a positive integer is a power of 2, `false` otherwise.
template <typename T>
constexpr bool is_power_of_2(const T in_x_arg) {
	return in_x_arg && ((in_x_arg & (in_x_arg - 1)) == 0);
}

// Function to find the next power of 2 to an integer.
constexpr uint64_t next_power_of_2(uint64_t in_number) {
	if (in_number == 0) {
		return 0;
	}

	--in_number;
	in_number |= in_number >> 1;
	in_number |= in_number >> 2;
	in_number |= in_number >> 4;
	in_number |= in_number >> 8;
	in_number |= in_number >> 16;
	in_number |= in_number >> 32;

	return ++in_number;
}

constexpr uint32_t next_power_of_2(uint32_t in_number) {
	if (in_number == 0) {
		return 0;
	}

	--in_number;
	in_number |= in_number >> 1;
	in_number |= in_number >> 2;
	in_number |= in_number >> 4;
	in_number |= in_number >> 8;
	in_number |= in_number >> 16;

	return ++in_number;
}

// Function to find the previous power of 2 to an integer.
constexpr uint64_t previous_power_of_2(uint64_t in_number) {
	in_number |= in_number >> 1;
	in_number |= in_number >> 2;
	in_number |= in_number >> 4;
	in_number |= in_number >> 8;
	in_number |= in_number >> 16;
	in_number |= in_number >> 32;
	return in_number - (in_number >> 1);
}

constexpr uint32_t previous_power_of_2(uint32_t in_number) {
	in_number |= in_number >> 1;
	in_number |= in_number >> 2;
	in_number |= in_number >> 4;
	in_number |= in_number >> 8;
	in_number |= in_number >> 16;
	return in_number - (in_number >> 1);
}

// Function to find the closest power of 2 to an integer.
constexpr uint64_t closest_power_of_2(uint64_t in_number) {
	uint64_t nx = next_power_of_2(in_number);
	uint64_t px = previous_power_of_2(in_number);
	return (nx - in_number) > (in_number - px) ? px : nx;
}

constexpr uint32_t closest_power_of_2(uint32_t in_number) {
	uint32_t nx = next_power_of_2(in_number);
	uint32_t px = previous_power_of_2(in_number);
	return (nx - in_number) > (in_number - px) ? px : nx;
}

// Get a shift value from a power of 2.
constexpr int32_t get_shift_from_power_of_2(uint64_t in_bits_arg) {
	for (uint64_t i = 0; i < (uint64_t)64; i++) {
		if (in_bits_arg == (uint64_t)((uint64_t)1 << i)) {
			return i;
		}
	}

	return -1;
}

constexpr int32_t get_shift_from_power_of_2(uint32_t in_bits_arg) {
	for (uint32_t i = 0; i < (uint32_t)32; i++) {
		if (in_bits_arg == (uint32_t)((uint32_t)1 << i)) {
			return i;
		}
	}

	return -1;
}

template <typename T>
constexpr T nearest_power_of_2_templated(T in_number) {
	--in_number;

	// The number of operations on x is the base two logarithm
	// of the number of bits in the type. Add three to account
	// for sizeof(T) being in bytes.
	constexpr size_t shift_steps = get_shift_from_power_of_2((uint64_t)sizeof(T)) + 3;

	// If the compiler is smart, it unrolls this loop.
	// If it's dumb, this is a bit slow.
	for (size_t i = 0; i < shift_steps; i++) {
		in_number |= in_number >> (1 << i);
	}

	return ++in_number;
}

// Function to find the nearest (bigger) power of 2 to an integer.
constexpr uint64_t nearest_shift(uint64_t in_number) {
	uint64_t i = 63;
	do {
		i--;
		if (in_number & ((uint64_t)1 << i)) {
			return i + (uint64_t)1;
		}
	} while (i != 0);

	return 0;
}

constexpr uint32_t nearest_shift(uint32_t in_number) {
	uint32_t i = 31;
	do {
		i--;
		if (in_number & ((uint32_t)1 << i)) {
			return i + (uint32_t)1;
		}
	} while (i != 0);

	return 0;
}

// constexpr function to find the floored log2 of a number
template <typename T>
constexpr T floor_log2(T in_x_arg) {
	return in_x_arg < 2 ? in_x_arg : 1 + floor_log2(in_x_arg >> 1);
}

// Get the number of bits needed to represent the number.
// IE, if you pass in 8, you will get 4.
// If you want to know how many bits are needed to store 8 values however, pass in (8 - 1).
template <typename T>
constexpr T get_num_bits(T in_x_arg) {
	return floor_log2(in_x_arg);
}

} //namespace Math
