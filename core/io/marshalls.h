/**************************************************************************/
/*  marshalls.h                                                           */

#pragma once

#include "core/math/math_defs.h"
#include "core/object/ref_counted.h"
#include "core/typedefs.h"
#include "core/variant/variant.h"

// uintr_t is only for pairing with real_t, and we only need it in here.
#ifdef REAL_T_IS_DOUBLE
typedef uint64_t uintr_t;
#else
typedef uint32_t uintr_t;
#endif

/**
 * Miscellaneous helpers for marshaling data types, and encoding
 * in an endian independent way
 */

union MarshallFloat {
	uint32_t i; ///< int
	float f; ///< float
};

union MarshallDouble {
	uint64_t l; ///< long long
	double d; ///< double
};

// Behaves like one of the above, depending on compilation setting.
union MarshallReal {
	uintr_t i;
	real_t r;
};

static inline unsigned int encode_uint16(uint16_t in_uint, uint8_t *in_arr) {
	for (int i = 0; i < 2; i++) {
		*in_arr = in_uint & 0xFF;
		in_arr++;
		in_uint >>= 8;
	}

	return sizeof(uint16_t);
}

static inline unsigned int encode_uint32(uint32_t in_uint, uint8_t *in_arr) {
	for (int i = 0; i < 4; i++) {
		*in_arr = in_uint & 0xFF;
		in_arr++;
		in_uint >>= 8;
	}

	return sizeof(uint32_t);
}

static inline unsigned int encode_half(float in_float, uint8_t *in_arr) {
	encode_uint16(Math::make_half_float(in_float), in_arr);

	return sizeof(uint16_t);
}

static inline unsigned int encode_float(float in_float, uint8_t *in_arr) {
	MarshallFloat mf;
	mf.f = in_float;
	encode_uint32(mf.i, in_arr);

	return sizeof(uint32_t);
}

static inline unsigned int encode_uint64(uint64_t in_uint, uint8_t *in_arr) {
	for (int i = 0; i < 8; i++) {
		*in_arr = in_uint & 0xFF;
		in_arr++;
		in_uint >>= 8;
	}

	return sizeof(uint64_t);
}

static inline unsigned int encode_double(double in_double, uint8_t *in_arr) {
	MarshallDouble md;
	md.d = in_double;
	encode_uint64(md.l, in_arr);

	return sizeof(uint64_t);
}

static inline unsigned int encode_uintr(uintr_t in_uint, uint8_t *in_arr) {
	for (size_t i = 0; i < sizeof(uintr_t); i++) {
		*in_arr = in_uint & 0xFF;
		in_arr++;
		in_uint >>= 8;
	}

	return sizeof(uintr_t);
}

static inline unsigned int encode_real(real_t in_real, uint8_t *in_arr) {
	MarshallReal mr;
	mr.r = in_real;
	encode_uintr(mr.i, in_arr);

	return sizeof(uintr_t);
}

static inline int encode_cstring(const char *in_string_arg, uint8_t *in_data_arg) {
	int len = 0;

	while (*in_string_arg) {
		if (in_data_arg) {
			*in_data_arg = (uint8_t)*in_string_arg;
			in_data_arg++;
		}
		in_string_arg++;
		len++;
	}

	if (in_data_arg) {
		*in_data_arg = 0;
	}
	return len + 1;
}

static inline uint16_t decode_uint16(const uint8_t *in_arr) {
	uint16_t u = 0;

	for (int i = 0; i < 2; i++) {
		uint16_t b = *in_arr;
		b <<= (i * 8);
		u |= b;
		in_arr++;
	}

	return u;
}

static inline uint32_t decode_uint32(const uint8_t *in_arr) {
	uint32_t u = 0;

	for (int i = 0; i < 4; i++) {
		uint32_t b = *in_arr;
		b <<= (i * 8);
		u |= b;
		in_arr++;
	}

	return u;
}

static inline float decode_half(const uint8_t *in_arr) {
	return Math::half_to_float(decode_uint16(in_arr));
}

static inline float decode_float(const uint8_t *in_arr) {
	MarshallFloat mf;
	mf.i = decode_uint32(in_arr);
	return mf.f;
}

static inline uint64_t decode_uint64(const uint8_t *in_arr) {
	uint64_t u = 0;

	for (int i = 0; i < 8; i++) {
		uint64_t b = (*in_arr) & 0xFF;
		b <<= (i * 8);
		u |= b;
		in_arr++;
	}

	return u;
}

static inline double decode_double(const uint8_t *in_arr) {
	MarshallDouble md;
	md.l = decode_uint64(in_arr);
	return md.d;
}

class EncodedObjectAsID : public RefCounted {
	ORBLIT_CLASS(EncodedObjectAsID, RefCounted);

	ObjectID id;

protected:
	static void register_members();

public:
	void set_object_id(ObjectID in_id_arg);
	ObjectID get_object_id() const;
};

Error decode_variant(Variant &out_variant, const uint8_t *in_buffer_arg, int in_len_arg, int *out_len_arg = nullptr, bool in_allow_objects = false, int in_depth = 0);
Error encode_variant(const Variant &in_variant, uint8_t *out_buffer_arg, int &out_len_arg, bool in_full_objects = false, int in_depth = 0);

Vector<float> vector3_to_float32_array(const Vector3 *in_vecs, size_t in_count);
