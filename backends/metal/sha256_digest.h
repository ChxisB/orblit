/**************************************************************************/
/*  sha256_digest.h                                                       */

#pragma once

#include "core/containers/hashfuncs.h"
#include "core/containers/local_vector.h"

#include <CommonCrypto/CommonDigest.h>
#include <simd/simd.h>
#include <zlib.h>

struct SHA256Digest {
	unsigned char data[CC_SHA256_DIGEST_LENGTH];

	static constexpr size_t serialized_size() { return CC_SHA256_DIGEST_LENGTH; }

	uint32_t hash() const {
		uint32_t c = crc32(0, data, CC_SHA256_DIGEST_LENGTH);
		return c;
	}

	SHA256Digest() {
		bzero(data, CC_SHA256_DIGEST_LENGTH);
	}

	SHA256Digest(const char *in_hash) {
		memcpy(data, in_hash, CC_SHA256_DIGEST_LENGTH);
	}

	SHA256Digest(const char *in_data_arg, size_t in_length_arg) {
		CC_SHA256(in_data_arg, (CC_LONG)in_length_arg, data);
	}

	_FORCE_INLINE_ uint32_t short_sha() const {
		return __builtin_bswap32(*(uint32_t *)&data[0]);
	}

	LocalVector<uint8_t> serialize() const {
		LocalVector<uint8_t> result;
		result.resize(CC_SHA256_DIGEST_LENGTH);
		memcpy(result.ptr(), data, CC_SHA256_DIGEST_LENGTH);
		return result;
	}

	static SHA256Digest deserialize(LocalVector<uint8_t> in_ser) {
		return SHA256Digest((const char *)in_ser.ptr());
	}
};

template <>
struct HashMapComparatorDefault<SHA256Digest> {
	static bool compare(const SHA256Digest &in_lhs, const SHA256Digest &in_rhs) {
		return memcmp(in_lhs.data, in_rhs.data, CC_SHA256_DIGEST_LENGTH) == 0;
	}
};
