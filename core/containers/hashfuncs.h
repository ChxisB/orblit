/**************************************************************************/
/*  hashfuncs.h                                                           */

#pragma once

#include "core/math/math_defs.h"
#include "core/math/math_funcs.h"
#include "core/typedefs.h"

#ifdef _MSC_VER
#include <intrin.h> // Needed for `__umulh` below.
#endif

template <typename F, typename S>
struct Pair;

/**
 * Hashing functions
 */

/**
 * DJB2 Hash function
 * @param C String
 * @return 32-bits hashcode
 */
_FORCE_INLINE_ uint32_t hash_djb2(const char *in_cstr) {
	const unsigned char *chr = (const unsigned char *)in_cstr;
	uint32_t hash = 5381;
	uint32_t c = *chr++;

	while (c) {
		hash = ((hash << 5) + hash) ^ c; /* hash * 33 ^ c */
		c = *chr++;
	}

	return hash;
}

_FORCE_INLINE_ uint32_t hash_djb2_buffer(const uint8_t *in_buff_arg, int in_len_arg, uint32_t in_prev = 5381) {
	uint32_t hash = in_prev;

	for (int i = 0; i < in_len_arg; i++) {
		hash = ((hash << 5) + hash) ^ in_buff_arg[i]; /* hash * 33 + c */
	}

	return hash;
}

_FORCE_INLINE_ uint32_t hash_djb2_one_32(uint32_t in_in, uint32_t in_prev = 5381) {
	return ((in_prev << 5) + in_prev) ^ in_in;
}

/**
 * Thomas Wang's 64-bit to 32-bit Hash function:
 * https://web.archive.org/web/20071223173210/https:/www.concentric.net/~Ttwang/tech/inthash.htm
 *
 * @param in_int - 64-bit unsigned integer key to be hashed
 * @return unsigned 32-bit value representing hashcode
 */
_FORCE_INLINE_ uint32_t hash_one_uint64(const uint64_t in_int) {
	uint64_t v = in_int;
	v = (~v) + (v << 18); // v = (v << 18) - v - 1;
	v = v ^ (v >> 31);
	v = v * 21; // v = (v + (v << 2)) + (v << 4);
	v = v ^ (v >> 11);
	v = v + (v << 6);
	v = v ^ (v >> 22);
	return uint32_t(v);
}

_FORCE_INLINE_ uint64_t hash64_murmur3_64(uint64_t in_key, uint64_t in_seed) {
	in_key ^= in_seed;
	in_key ^= in_key >> 33;
	in_key *= 0xff51afd7ed558ccd;
	in_key ^= in_key >> 33;
	in_key *= 0xc4ceb9fe1a85ec53;
	in_key ^= in_key >> 33;
	return in_key;
}

#define HASH_MURMUR3_SEED 0x7F07C65
// Murmurhash3 32-bit version.
// All MurmurHash versions are public domain software, and the author disclaims all copyright to their code.

_FORCE_INLINE_ uint32_t hash_murmur3_one_32(uint32_t in_in, uint32_t in_seed = HASH_MURMUR3_SEED) {
	in_in *= 0xcc9e2d51;
	in_in = (in_in << 15) | (in_in >> 17);
	in_in *= 0x1b873593;

	in_seed ^= in_in;
	in_seed = (in_seed << 13) | (in_seed >> 19);
	in_seed = in_seed * 5 + 0xe6546b64;

	return in_seed;
}

_FORCE_INLINE_ uint32_t hash_murmur3_one_64(uint64_t in_in, uint32_t in_seed = HASH_MURMUR3_SEED) {
	in_seed = hash_murmur3_one_32(in_in & 0xFFFFFFFF, in_seed);
	return hash_murmur3_one_32(in_in >> 32, in_seed);
}

uint32_t hash_murmur3_one_float(float in_in, uint32_t in_seed = HASH_MURMUR3_SEED);
uint32_t hash_murmur3_one_double(double in_in, uint32_t in_seed = HASH_MURMUR3_SEED);

_FORCE_INLINE_ uint32_t hash_murmur3_one_real(real_t in_in, uint32_t in_seed = HASH_MURMUR3_SEED) {
#ifdef REAL_T_IS_DOUBLE
	return hash_murmur3_one_double(in_in, in_seed);
#else
	return hash_murmur3_one_float(in_in, in_seed);
#endif
}

_FORCE_INLINE_ uint32_t hash_rotl32(uint32_t in_x_arg, int8_t in_r_arg) {
	return (in_x_arg << in_r_arg) | (in_x_arg >> (32 - in_r_arg));
}

_FORCE_INLINE_ uint32_t hash_fmix32(uint32_t in_h_arg) {
	in_h_arg ^= in_h_arg >> 16;
	in_h_arg *= 0x85ebca6b;
	in_h_arg ^= in_h_arg >> 13;
	in_h_arg *= 0xc2b2ae35;
	in_h_arg ^= in_h_arg >> 16;

	return in_h_arg;
}

uint32_t hash_murmur3_buffer(const void *in_key, int in_length_arg, uint32_t in_seed = HASH_MURMUR3_SEED);

uint32_t hash_djb2_one_float(double in_in, uint32_t in_prev = 5381);
uint64_t hash_djb2_one_float_64(double in_in, uint64_t in_prev = 5381);

_FORCE_INLINE_ uint64_t hash_djb2_one_64(uint64_t in_in, uint64_t in_prev = 5381) {
	return ((in_prev << 5) + in_prev) ^ in_in;
}

template <typename, typename = std::void_t<>>
struct has_hash_method : std::false_type {};

template <typename T>
struct has_hash_method<T, std::enable_if_t<std::is_same_v<decltype(std::declval<const T>().hash()), uint32_t>>> : std::true_type {};

template <typename T>
constexpr bool has_hash_method_v = has_hash_method<T>::value;

template <typename T, typename = void>
struct HashMapHasherDefaultImpl {
};

struct HashMapHasherDefault {
	template <typename T>
	static _FORCE_INLINE_ uint32_t hash(const T &in_type_arg) {
		return HashMapHasherDefaultImpl<std::decay_t<T>>::hash(in_type_arg);
	}
};

template <typename T>
struct HashMapHasherDefaultImpl<T, std::enable_if_t<has_hash_method_v<T>>> {
	// For self hashing types.
	static _FORCE_INLINE_ uint32_t hash(const T &in_value) {
		return in_value.hash();
	}
};

template <typename T>
struct HashMapHasherDefaultImpl<T *> {
	// For pointer types.
	static _FORCE_INLINE_ uint32_t hash(const T *in_pointer) { return hash_one_uint64((uint64_t)in_pointer); }
};

template <typename T>
struct HashMapHasherDefaultImpl<T, std::enable_if_t<std::is_enum_v<T>>> {
	// For all enums.
	static _FORCE_INLINE_ uint32_t hash(T in_value) {
		return HashMapHasherDefaultImpl<std::underlying_type_t<T>>::hash(static_cast<std::underlying_type_t<T>>(in_value));
	}
};

template <>
struct HashMapHasherDefaultImpl<char *> {
	// A null pointer is a valid key, because the comparator only compares addresses.
	static _FORCE_INLINE_ uint32_t hash(const char *in_cstr) { return in_cstr ? hash_djb2(in_cstr) : 0; }
};

template <>
struct HashMapHasherDefaultImpl<const char *> : HashMapHasherDefaultImpl<char *> {};

template <>
struct HashMapHasherDefaultImpl<wchar_t> {
	static _FORCE_INLINE_ uint32_t hash(const wchar_t in_wchar) { return hash_fmix32(uint32_t(in_wchar)); }
};

template <>
struct HashMapHasherDefaultImpl<char16_t> {
	static _FORCE_INLINE_ uint32_t hash(const char16_t in_uchar) { return hash_fmix32(uint32_t(in_uchar)); }
};

template <>
struct HashMapHasherDefaultImpl<char32_t> {
	static _FORCE_INLINE_ uint32_t hash(const char32_t in_uchar) { return hash_fmix32(uint32_t(in_uchar)); }
};

template <>
struct HashMapHasherDefaultImpl<uint64_t> {
	static _FORCE_INLINE_ uint32_t hash(const uint64_t in_int) { return hash_one_uint64(in_int); }
};

template <>
struct HashMapHasherDefaultImpl<int64_t> {
	static _FORCE_INLINE_ uint32_t hash(const int64_t in_int) { return hash_one_uint64(uint64_t(in_int)); }
};

template <>
struct HashMapHasherDefaultImpl<float> {
	static _FORCE_INLINE_ uint32_t hash(const float in_float) { return hash_murmur3_one_float(in_float); }
};

template <>
struct HashMapHasherDefaultImpl<double> {
	static _FORCE_INLINE_ uint32_t hash(const double in_double) { return hash_murmur3_one_double(in_double); }
};

template <>
struct HashMapHasherDefaultImpl<uint32_t> {
	static _FORCE_INLINE_ uint32_t hash(const uint32_t in_int) { return hash_fmix32(in_int); }
};

template <>
struct HashMapHasherDefaultImpl<int32_t> {
	static _FORCE_INLINE_ uint32_t hash(const int32_t in_int) { return hash_fmix32(uint32_t(in_int)); }
};

template <>
struct HashMapHasherDefaultImpl<uint16_t> {
	static _FORCE_INLINE_ uint32_t hash(const uint16_t in_int) { return hash_fmix32(uint32_t(in_int)); }
};

template <>
struct HashMapHasherDefaultImpl<int16_t> {
	static _FORCE_INLINE_ uint32_t hash(const int16_t in_int) { return hash_fmix32(uint32_t(in_int)); }
};

template <>
struct HashMapHasherDefaultImpl<uint8_t> {
	static _FORCE_INLINE_ uint32_t hash(const uint8_t in_int) { return hash_fmix32(uint32_t(in_int)); }
};

template <>
struct HashMapHasherDefaultImpl<int8_t> {
	static _FORCE_INLINE_ uint32_t hash(const int8_t in_int) { return hash_fmix32(uint32_t(in_int)); }
};

template <typename F, typename S>
struct HashMapHasherDefaultImpl<Pair<F, S>> {
	static _FORCE_INLINE_ uint32_t hash(const Pair<F, S> &in_pair) {
		uint64_t h1 = HashMapHasherDefault::hash(in_pair.first);
		uint64_t h2 = HashMapHasherDefault::hash(in_pair.second);
		return hash_one_uint64((h1 << 32) | h2);
	}
};

template <typename, typename = std::void_t<>>
struct has_is_same_method : std::false_type {};

template <typename T>
struct has_is_same_method<T, std::enable_if_t<std::is_same_v<decltype(std::declval<const T>().is_same(std::declval<const T>())), bool>>> : std::true_type {};

template <typename T>
constexpr bool has_is_same_method_v = has_is_same_method<T>::value;

struct HashHasher {
	static _FORCE_INLINE_ uint32_t hash(const int32_t in_hash) { return in_hash; }
	static _FORCE_INLINE_ uint32_t hash(const uint32_t in_hash) { return in_hash; }
	static _FORCE_INLINE_ uint64_t hash(const int64_t in_hash) { return in_hash; }
	static _FORCE_INLINE_ uint64_t hash(const uint64_t in_hash) { return in_hash; }
};

template <typename T, typename = void>
struct HashMapComparatorDefault {
	static bool compare(const T &in_lhs, const T &in_rhs) {
		return in_lhs == in_rhs;
	}
};

template <>
struct HashMapComparatorDefault<float> {
	static bool compare(const float &in_lhs, const float &in_rhs) {
		return Math::is_same(in_lhs, in_rhs);
	}
};

template <>
struct HashMapComparatorDefault<double> {
	static bool compare(const double &in_lhs, const double &in_rhs) {
		return Math::is_same(in_lhs, in_rhs);
	}
};

template <typename T>
struct HashMapComparatorDefault<T, std::enable_if_t<has_is_same_method_v<T>>> {
	// For self comparing types.
	static bool compare(const T &in_lhs, const T &in_rhs) {
		return in_lhs.is_same(in_rhs);
	}
};

constexpr uint32_t HASH_TABLE_SIZE_MAX = 29;

inline constexpr uint32_t hash_table_size_primes[HASH_TABLE_SIZE_MAX] = {
	5,
	13,
	23,
	47,
	97,
	193,
	389,
	769,
	1543,
	3079,
	6151,
	12289,
	24593,
	49157,
	98317,
	196613,
	393241,
	786433,
	1572869,
	3145739,
	6291469,
	12582917,
	25165843,
	50331653,
	100663319,
	201326611,
	402653189,
	805306457,
	1610612741,
};

// Computed with elem_i = UINT64_C (0 x FFFFFFFF FFFFFFFF ) / d_i + 1, where d_i is the i-th element of the above array.
inline constexpr uint64_t hash_table_size_primes_inv[HASH_TABLE_SIZE_MAX] = {
	3689348814741910324,
	1418980313362273202,
	802032351030850071,
	392483916461905354,
	190172619316593316,
	95578984837873325,
	47420935922132524,
	23987963684927896,
	11955116055547344,
	5991147799191151,
	2998982941588287,
	1501077717772769,
	750081082979285,
	375261795343686,
	187625172388393,
	93822606204624,
	46909513691883,
	23456218233098,
	11728086747027,
	5864041509391,
	2932024948977,
	1466014921160,
	733007198436,
	366503839517,
	183251896093,
	91625960335,
	45812983922,
	22906489714,
	11453246088
};

/**
 * Fastmod computes ( n mod d ) given the precomputed c much faster than n % d.
 * The implementation of fastmod is based on the following paper by Daniel Lemire et al.
 * Faster Remainder by Direct Computation: Applications to Compilers and Software Libraries
 * https://arxiv.org/abs/1902.01961
 */
static _FORCE_INLINE_ uint32_t fastmod(const uint32_t in_n, const uint64_t in_c, const uint32_t in_d) {
#if defined(_MSC_VER)
	// Returns the upper 64 bits of the product of two 64-bit unsigned integers.
	// This intrinsic function is required since MSVC does not support unsigned 128-bit integers.
#if defined(_M_X64) || defined(_M_ARM64)
	return __umulh(in_c * in_n, in_d);
#else
	// Fallback to the slower method for 32-bit platforms.
	return in_n % in_d;
#endif // _M_X64 || _M_ARM64
#else
#ifdef __SIZEOF_INT128__
	// Prevent compiler warning, because we know what we are doing.
	uint64_t lowbits = in_c * in_n;
	__extension__ typedef unsigned __int128 uint128;
	return static_cast<uint64_t>(((uint128)lowbits * in_d) >> 64);
#else
	// Fallback to the slower method if no 128-bit unsigned integer type is available.
	return in_n % in_d;
#endif // __SIZEOF_INT128__
#endif // _MSC_VER
}
