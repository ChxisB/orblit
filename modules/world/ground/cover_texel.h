/**************************************************************************/
/*  cover_texel.h                                                         */

#pragma once

#include "core/error/error_macros.h"
#include "core/typedefs.h"

#include <cstring>

static_assert(sizeof(float) == sizeof(uint32_t), "A cover texel is stored in a 32 bit float image.");

// One texel of the cover map. This class is the only code that knows which
// bit means what. The word lives in a float image, so it is carried as raw
// bits and never converted by value.
class CoverTexel final {
	static constexpr uint32_t BASE_SHIFT = 27;
	static constexpr uint32_t OVERLAY_SHIFT = 22;
	static constexpr uint32_t BLEND_SHIFT = 14;
	static constexpr uint32_t UV_ANGLE_SHIFT = 10;
	static constexpr uint32_t UV_SCALE_SHIFT = 7;
	static constexpr uint32_t HOLE_BIT = 1u << 2;
	static constexpr uint32_t NAVIGATION_BIT = 1u << 1;
	static constexpr uint32_t AUTO_BIT = 1u << 0;

	uint32_t bits = 0;

	// The reserved bits stay as they are, so an edit never drops them.
	CoverTexel with_field(uint32_t in_shift, uint32_t in_max, uint32_t in_value) const {
		return from_bits((bits & ~(in_max << in_shift)) | ((in_value & in_max) << in_shift));
	}

	CoverTexel with_bit(uint32_t in_bit, bool in_on) const {
		return from_bits(in_on ? (bits | in_bit) : (bits & ~in_bit));
	}

public:
	static constexpr uint32_t BASE_MAX = 31;
	static constexpr uint32_t OVERLAY_MAX = 31;
	static constexpr uint32_t BLEND_MAX = 255;
	static constexpr uint32_t UV_ANGLE_MAX = 15;
	static constexpr uint32_t UV_SCALE_MAX = 7;

	struct Fields {
		uint32_t base = 0;
		uint32_t overlay = 0;
		uint32_t blend = 0;
		uint32_t uv_angle = 0;
		uint32_t uv_scale = 0;
		bool hole = false;
		bool navigation = false;
		bool automatic = false;
	};

	static bool is_valid(const Fields &in_fields) {
		return in_fields.base <= BASE_MAX && in_fields.overlay <= OVERLAY_MAX && in_fields.blend <= BLEND_MAX &&
				in_fields.uv_angle <= UV_ANGLE_MAX && in_fields.uv_scale <= UV_SCALE_MAX;
	}

	// A field out of range gives an error and an empty texel.
	static CoverTexel make(const Fields &in_fields) {
		RETURN_VALUE_IF_MSG(!is_valid(in_fields), CoverTexel(), "Cover field out of range.");
		CoverTexel texel;
		texel.bits = (in_fields.base << BASE_SHIFT) | (in_fields.overlay << OVERLAY_SHIFT) |
				(in_fields.blend << BLEND_SHIFT) | (in_fields.uv_angle << UV_ANGLE_SHIFT) |
				(in_fields.uv_scale << UV_SCALE_SHIFT) | (in_fields.hole ? HOLE_BIT : 0) |
				(in_fields.navigation ? NAVIGATION_BIT : 0) | (in_fields.automatic ? AUTO_BIT : 0);
		return texel;
	}

	// Bits 3 to 6 are reserved and are kept as they are.
	static CoverTexel from_bits(uint32_t in_bits_arg) {
		CoverTexel texel;
		texel.bits = in_bits_arg;
		return texel;
	}

	// memcpy keeps a NaN bit pattern intact. A cast by value would not.
	static CoverTexel from_float(float in_value) {
		CoverTexel texel;
		memcpy(&texel.bits, &in_value, sizeof(bits));
		return texel;
	}

	uint32_t to_bits() const { return bits; }

	float to_float() const {
		float value;
		memcpy(&value, &bits, sizeof(value));
		return value;
	}

	uint32_t get_base() const { return bits >> BASE_SHIFT; }
	uint32_t get_overlay() const { return (bits >> OVERLAY_SHIFT) & OVERLAY_MAX; }
	uint32_t get_blend() const { return (bits >> BLEND_SHIFT) & BLEND_MAX; }
	uint32_t get_uv_angle() const { return (bits >> UV_ANGLE_SHIFT) & UV_ANGLE_MAX; }
	uint32_t get_uv_scale() const { return (bits >> UV_SCALE_SHIFT) & UV_SCALE_MAX; }
	bool is_hole() const { return bits & HOLE_BIT; }
	bool is_navigation() const { return bits & NAVIGATION_BIT; }
	bool is_automatic() const { return bits & AUTO_BIT; }

	// A value above the field's maximum is cut to the bits that fit.
	CoverTexel with_base(uint32_t in_id_arg) const { return with_field(BASE_SHIFT, BASE_MAX, in_id_arg); }
	CoverTexel with_overlay(uint32_t in_id_arg) const { return with_field(OVERLAY_SHIFT, OVERLAY_MAX, in_id_arg); }
	CoverTexel with_blend(uint32_t in_blend) const { return with_field(BLEND_SHIFT, BLEND_MAX, in_blend); }
	CoverTexel with_hole(bool in_on) const { return with_bit(HOLE_BIT, in_on); }
	CoverTexel with_navigation(bool in_on) const { return with_bit(NAVIGATION_BIT, in_on); }
	CoverTexel with_automatic(bool in_on) const { return with_bit(AUTO_BIT, in_on); }

	bool operator==(const CoverTexel &in_other) const { return bits == in_other.bits; }
};
