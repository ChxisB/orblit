/**************************************************************************/
/*  audio_frame.h                                                         */

#pragma once

#include "core/math/vector2.h"
#include "core/typedefs.h"

static _FORCE_INLINE_ float undenormalize(float in_value) {
	union {
		uint32_t i;
		float f;
	} v;

	v.f = in_value;

	// original: return (v.i & 0x7f800000) == 0 ? 0.0f : f;
	// version from Tim Blechmann:
	return (v.i & 0x7f800000) < 0x08000000 ? 0.0f : in_value;
}

struct AudioFrame {
	// Left and right samples.
	float left = 0.0f;
	float right = 0.0f;

	constexpr float &operator[](int in_idx_arg) {
		// The pointer math below assumes that the elements are placed back-to-back, like an array.
		// This is always true in practice, but technically not guaranteed; we safety-check it here.
		static_assert(offsetof(AudioFrame, left) == 0 * sizeof(float));
		static_assert(offsetof(AudioFrame, right) == 1 * sizeof(float));
		static_assert(sizeof(AudioFrame) == 2 * sizeof(float));

		ASSERT_IN_DEV_BUILD((unsigned int)in_idx_arg < 2);
		return (&left)[in_idx_arg];
	}
	constexpr const float &operator[](int in_idx_arg) const {
		ASSERT_IN_DEV_BUILD((unsigned int)in_idx_arg < 2);
		return (&left)[in_idx_arg];
	}

	constexpr AudioFrame operator+(const AudioFrame &in_frame_arg) const { return AudioFrame(left + in_frame_arg.left, right + in_frame_arg.right); }
	constexpr AudioFrame operator-(const AudioFrame &in_frame_arg) const { return AudioFrame(left - in_frame_arg.left, right - in_frame_arg.right); }
	constexpr AudioFrame operator*(const AudioFrame &in_frame_arg) const { return AudioFrame(left * in_frame_arg.left, right * in_frame_arg.right); }
	constexpr AudioFrame operator/(const AudioFrame &in_frame_arg) const { return AudioFrame(left / in_frame_arg.left, right / in_frame_arg.right); }

	constexpr AudioFrame operator+(float in_sample) const { return AudioFrame(left + in_sample, right + in_sample); }
	constexpr AudioFrame operator-(float in_sample) const { return AudioFrame(left - in_sample, right - in_sample); }
	constexpr AudioFrame operator*(float in_sample) const { return AudioFrame(left * in_sample, right * in_sample); }
	constexpr AudioFrame operator/(float in_sample) const { return AudioFrame(left / in_sample, right / in_sample); }

	constexpr void operator+=(const AudioFrame &in_frame_arg) {
		left += in_frame_arg.left;
		right += in_frame_arg.right;
	}
	constexpr void operator-=(const AudioFrame &in_frame_arg) {
		left -= in_frame_arg.left;
		right -= in_frame_arg.right;
	}
	constexpr void operator*=(const AudioFrame &in_frame_arg) {
		left *= in_frame_arg.left;
		right *= in_frame_arg.right;
	}
	constexpr void operator/=(const AudioFrame &in_frame_arg) {
		left /= in_frame_arg.left;
		right /= in_frame_arg.right;
	}

	constexpr void operator+=(float in_sample) {
		left += in_sample;
		right += in_sample;
	}
	constexpr void operator-=(float in_sample) {
		left -= in_sample;
		right -= in_sample;
	}
	constexpr void operator*=(float in_sample) {
		left *= in_sample;
		right *= in_sample;
	}
	constexpr void operator/=(float in_sample) {
		left /= in_sample;
		right /= in_sample;
	}

	_ALWAYS_INLINE_ void undenormalize() {
		left = ::undenormalize(left);
		right = ::undenormalize(right);
	}

	_FORCE_INLINE_ AudioFrame lerp(const AudioFrame &in_b_arg, float in_t) const {
		AudioFrame res = *this;

		res.left += (in_t * (in_b_arg.left - left));
		res.right += (in_t * (in_b_arg.right - right));

		return res;
	}

	constexpr explicit operator Vector2() const {
		return Vector2(left, right);
	}

	constexpr AudioFrame() = default;

	constexpr AudioFrame(float in_left_arg, float in_right_arg) :
			left(in_left_arg), right(in_right_arg) {}
	constexpr explicit AudioFrame(const Vector2 &in_v2) :
			left(in_v2.x), right(in_v2.y) {}
};

constexpr AudioFrame operator*(float in_scalar, const AudioFrame &in_frame_arg) {
	return AudioFrame(in_frame_arg.left * in_scalar, in_frame_arg.right * in_scalar);
}

constexpr AudioFrame operator*(int32_t in_scalar, const AudioFrame &in_frame_arg) {
	return AudioFrame(in_frame_arg.left * in_scalar, in_frame_arg.right * in_scalar);
}

constexpr AudioFrame operator*(int64_t in_scalar, const AudioFrame &in_frame_arg) {
	return AudioFrame(in_frame_arg.left * in_scalar, in_frame_arg.right * in_scalar);
}

template <>
struct is_zero_constructible<AudioFrame> : std::true_type {};
