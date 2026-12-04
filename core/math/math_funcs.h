/**************************************************************************/
/*  math_funcs.h                                                          */

#pragma once

#include "core/error/error_macros.h"
#include "core/math/math_defs.h"
#include "core/typedefs.h"

#include <cmath>

namespace Math {

_ALWAYS_INLINE_ double sin(double in_x_arg) {
	return std::sin(in_x_arg);
}
_ALWAYS_INLINE_ float sin(float in_x_arg) {
	return std::sin(in_x_arg);
}

_ALWAYS_INLINE_ double cos(double in_x_arg) {
	return std::cos(in_x_arg);
}
_ALWAYS_INLINE_ float cos(float in_x_arg) {
	return std::cos(in_x_arg);
}

_ALWAYS_INLINE_ double tan(double in_x_arg) {
	return std::tan(in_x_arg);
}
_ALWAYS_INLINE_ float tan(float in_x_arg) {
	return std::tan(in_x_arg);
}

_ALWAYS_INLINE_ double sinh(double in_x_arg) {
	return std::sinh(in_x_arg);
}
_ALWAYS_INLINE_ float sinh(float in_x_arg) {
	return std::sinh(in_x_arg);
}

_ALWAYS_INLINE_ double sinc(double in_x_arg) {
	return in_x_arg == 0 ? 1 : sin(in_x_arg) / in_x_arg;
}
_ALWAYS_INLINE_ float sinc(float in_x_arg) {
	return in_x_arg == 0 ? 1 : sin(in_x_arg) / in_x_arg;
}

_ALWAYS_INLINE_ double sincn(double in_x_arg) {
	return sinc(PI * in_x_arg);
}
_ALWAYS_INLINE_ float sincn(float in_x_arg) {
	return sinc((float)PI * in_x_arg);
}

_ALWAYS_INLINE_ double cosh(double in_x_arg) {
	return std::cosh(in_x_arg);
}
_ALWAYS_INLINE_ float cosh(float in_x_arg) {
	return std::cosh(in_x_arg);
}

_ALWAYS_INLINE_ double tanh(double in_x_arg) {
	return std::tanh(in_x_arg);
}
_ALWAYS_INLINE_ float tanh(float in_x_arg) {
	return std::tanh(in_x_arg);
}

// Always does clamping so always safe to use.
_ALWAYS_INLINE_ double asin(double in_x_arg) {
	return in_x_arg < -1 ? (-PI / 2) : (in_x_arg > 1 ? (PI / 2) : std::asin(in_x_arg));
}
_ALWAYS_INLINE_ float asin(float in_x_arg) {
	return in_x_arg < -1 ? (-(float)PI / 2) : (in_x_arg > 1 ? ((float)PI / 2) : std::asin(in_x_arg));
}

// Always does clamping so always safe to use.
_ALWAYS_INLINE_ double acos(double in_x_arg) {
	return in_x_arg < -1 ? PI : (in_x_arg > 1 ? 0 : std::acos(in_x_arg));
}
_ALWAYS_INLINE_ float acos(float in_x_arg) {
	return in_x_arg < -1 ? (float)PI : (in_x_arg > 1 ? 0 : std::acos(in_x_arg));
}

_ALWAYS_INLINE_ double atan(double in_x_arg) {
	return std::atan(in_x_arg);
}
_ALWAYS_INLINE_ float atan(float in_x_arg) {
	return std::atan(in_x_arg);
}

_ALWAYS_INLINE_ double atan2(double in_y_arg, double in_x_arg) {
	return std::atan2(in_y_arg, in_x_arg);
}
_ALWAYS_INLINE_ float atan2(float in_y_arg, float in_x_arg) {
	return std::atan2(in_y_arg, in_x_arg);
}

_ALWAYS_INLINE_ double asinh(double in_x_arg) {
	return std::asinh(in_x_arg);
}
_ALWAYS_INLINE_ float asinh(float in_x_arg) {
	return std::asinh(in_x_arg);
}

// Always does clamping so always safe to use.
_ALWAYS_INLINE_ double acosh(double in_x_arg) {
	return in_x_arg < 1 ? 0 : std::acosh(in_x_arg);
}
_ALWAYS_INLINE_ float acosh(float in_x_arg) {
	return in_x_arg < 1 ? 0 : std::acosh(in_x_arg);
}

// Always does clamping so always safe to use.
_ALWAYS_INLINE_ double atanh(double in_x_arg) {
	return in_x_arg <= -1 ? -INF : (in_x_arg >= 1 ? INF : std::atanh(in_x_arg));
}
_ALWAYS_INLINE_ float atanh(float in_x_arg) {
	return in_x_arg <= -1 ? (float)-INF : (in_x_arg >= 1 ? (float)INF : std::atanh(in_x_arg));
}

_ALWAYS_INLINE_ double sqrt(double in_x_arg) {
	return std::sqrt(in_x_arg);
}
_ALWAYS_INLINE_ float sqrt(float in_x_arg) {
	return std::sqrt(in_x_arg);
}

_ALWAYS_INLINE_ double fmod(double in_x_arg, double in_y_arg) {
	return std::fmod(in_x_arg, in_y_arg);
}
_ALWAYS_INLINE_ float fmod(float in_x_arg, float in_y_arg) {
	return std::fmod(in_x_arg, in_y_arg);
}

_ALWAYS_INLINE_ double modf(double in_x_arg, double *out_y_arg) {
	return std::modf(in_x_arg, out_y_arg);
}
_ALWAYS_INLINE_ float modf(float in_x_arg, float *out_y_arg) {
	return std::modf(in_x_arg, out_y_arg);
}

_ALWAYS_INLINE_ double floor(double in_x_arg) {
	return std::floor(in_x_arg);
}
_ALWAYS_INLINE_ float floor(float in_x_arg) {
	return std::floor(in_x_arg);
}

_ALWAYS_INLINE_ double ceil(double in_x_arg) {
	return std::ceil(in_x_arg);
}
_ALWAYS_INLINE_ float ceil(float in_x_arg) {
	return std::ceil(in_x_arg);
}

_ALWAYS_INLINE_ double pow(double in_x_arg, double in_y_arg) {
	return std::pow(in_x_arg, in_y_arg);
}
_ALWAYS_INLINE_ float pow(float in_x_arg, float in_y_arg) {
	return std::pow(in_x_arg, in_y_arg);
}

_ALWAYS_INLINE_ double log(double in_x_arg) {
	return std::log(in_x_arg);
}
_ALWAYS_INLINE_ float log(float in_x_arg) {
	return std::log(in_x_arg);
}

_ALWAYS_INLINE_ double log1p(double in_x_arg) {
	return std::log1p(in_x_arg);
}
_ALWAYS_INLINE_ float log1p(float in_x_arg) {
	return std::log1p(in_x_arg);
}

_ALWAYS_INLINE_ double log2(double in_x_arg) {
	return std::log2(in_x_arg);
}
_ALWAYS_INLINE_ float log2(float in_x_arg) {
	return std::log2(in_x_arg);
}

_ALWAYS_INLINE_ double exp(double in_x_arg) {
	return std::exp(in_x_arg);
}
_ALWAYS_INLINE_ float exp(float in_x_arg) {
	return std::exp(in_x_arg);
}

constexpr double abs(double in_value) {
	return in_value == 0 ? 0.0 : (in_value < 0 ? -in_value : in_value);
}
constexpr float abs(float in_value) {
	return in_value == 0 ? 0.0 : (in_value < 0 ? -in_value : in_value);
}
constexpr int8_t abs(int8_t in_value) {
	return in_value > 0 ? in_value : -in_value;
}
constexpr int16_t abs(int16_t in_value) {
	return in_value > 0 ? in_value : -in_value;
}
constexpr int32_t abs(int32_t in_value) {
	return in_value > 0 ? in_value : -in_value;
}
constexpr int64_t abs(int64_t in_value) {
	return in_value > 0 ? in_value : -in_value;
}

constexpr bool is_nan(double in_val) {
	return in_val != in_val;
}
constexpr bool is_nan(float in_val) {
	return in_val != in_val;
}

constexpr bool is_inf(double in_val) {
	return abs(in_val) == INF;
}
constexpr bool is_inf(float in_val) {
	return abs(in_val) == (float)INF;
}

// These methods assume (in_num + in_den) doesn't overflow.
constexpr int32_t division_round_up(int32_t in_num, int32_t in_den) {
	int32_t offset = (in_num < 0 && in_den < 0) ? 1 : -1;
	return (in_num + in_den + offset) / in_den;
}
constexpr uint32_t division_round_up(uint32_t in_num, uint32_t in_den) {
	return (in_num + in_den - 1) / in_den;
}
constexpr int64_t division_round_up(int64_t in_num, int64_t in_den) {
	int32_t offset = (in_num < 0 && in_den < 0) ? 1 : -1;
	return (in_num + in_den + offset) / in_den;
}
constexpr uint64_t division_round_up(uint64_t in_num, uint64_t in_den) {
	return (in_num + in_den - 1) / in_den;
}
ORBLIT_MSVC_WARNING_PUSH_AND_IGNORE(4146) // Unary minus operator applied to unsigned type, result still unsigned
constexpr int32_t division_no_overflow(int32_t in_num, int32_t in_den) {
	if (unlikely(in_den == -1)) {
		return int32_t(-uint32_t(in_num));
	}
	return in_num / in_den;
}
constexpr int64_t division_no_overflow(int64_t in_num, int64_t in_den) {
	if (unlikely(in_den == -1)) {
		return int64_t(-uint64_t(in_num));
	}
	return in_num / in_den;
}
ORBLIT_MSVC_WARNING_POP
constexpr int32_t modulo_no_overflow(int32_t in_num, int32_t in_den) {
	if (unlikely(in_den == -1)) {
		return 0;
	}
	return in_num % in_den;
}
constexpr int64_t modulo_no_overflow(int64_t in_num, int64_t in_den) {
	if (unlikely(in_den == -1)) {
		return 0;
	}
	return in_num % in_den;
}

constexpr bool is_finite(double in_val) {
	return !is_nan(in_val) && !is_inf(in_val);
}
constexpr bool is_finite(float in_val) {
	return !is_nan(in_val) && !is_inf(in_val);
}

_ALWAYS_INLINE_ double fposmod(double in_x_arg, double in_y_arg) {
	double value = fmod(in_x_arg, in_y_arg);
	if (((value < 0) && (in_y_arg > 0)) || ((value > 0) && (in_y_arg < 0))) {
		value += in_y_arg;
	}
	value += 0.0;
	return value;
}
_ALWAYS_INLINE_ float fposmod(float in_x_arg, float in_y_arg) {
	float value = fmod(in_x_arg, in_y_arg);
	if (((value < 0) && (in_y_arg > 0)) || ((value > 0) && (in_y_arg < 0))) {
		value += in_y_arg;
	}
	value += 0.0f;
	return value;
}

_ALWAYS_INLINE_ double fposmodp(double in_x_arg, double in_y_arg) {
	double value = fmod(in_x_arg, in_y_arg);
	if (value < 0) {
		value += in_y_arg;
	}
	value += 0.0;
	return value;
}
_ALWAYS_INLINE_ float fposmodp(float in_x_arg, float in_y_arg) {
	float value = fmod(in_x_arg, in_y_arg);
	if (value < 0) {
		value += in_y_arg;
	}
	value += 0.0f;
	return value;
}

_ALWAYS_INLINE_ int64_t posmod(int64_t in_x_arg, int64_t in_y_arg) {
	RETURN_VALUE_IF_MSG(in_y_arg == 0, 0, "Division by zero in posmod is undefined. Returning 0 as fallback.");
	int64_t value = in_x_arg % in_y_arg;
	if (((value < 0) && (in_y_arg > 0)) || ((value > 0) && (in_y_arg < 0))) {
		value += in_y_arg;
	}
	return value;
}

constexpr double deg_to_rad(double in_y_arg) {
	return in_y_arg * (PI / 180.0);
}
constexpr float deg_to_rad(float in_y_arg) {
	return in_y_arg * ((float)PI / 180.0f);
}

constexpr double rad_to_deg(double in_y_arg) {
	return in_y_arg * (180.0 / PI);
}
constexpr float rad_to_deg(float in_y_arg) {
	return in_y_arg * (180.0f / (float)PI);
}

constexpr double lerp(double in_from, double in_to, double in_weight) {
	return in_from + (in_to - in_from) * in_weight;
}
constexpr float lerp(float in_from, float in_to, float in_weight) {
	return in_from + (in_to - in_from) * in_weight;
}

constexpr double cubic_interpolate(double in_from, double in_to, double in_pre, double in_post, double in_weight) {
	return 0.5 *
			((in_from * 2.0) +
					(-in_pre + in_to) * in_weight +
					(2.0 * in_pre - 5.0 * in_from + 4.0 * in_to - in_post) * (in_weight * in_weight) +
					(-in_pre + 3.0 * in_from - 3.0 * in_to + in_post) * (in_weight * in_weight * in_weight));
}
constexpr float cubic_interpolate(float in_from, float in_to, float in_pre, float in_post, float in_weight) {
	return 0.5f *
			((in_from * 2.0f) +
					(-in_pre + in_to) * in_weight +
					(2.0f * in_pre - 5.0f * in_from + 4.0f * in_to - in_post) * (in_weight * in_weight) +
					(-in_pre + 3.0f * in_from - 3.0f * in_to + in_post) * (in_weight * in_weight * in_weight));
}

_ALWAYS_INLINE_ double cubic_interpolate_angle(double in_from, double in_to, double in_pre, double in_post, double in_weight) {
	double from_rot = fmod(in_from, TAU);

	double pre_diff = fmod(in_pre - from_rot, TAU);
	double pre_rot = from_rot + fmod(2.0 * pre_diff, TAU) - pre_diff;

	double to_diff = fmod(in_to - from_rot, TAU);
	double to_rot = from_rot + fmod(2.0 * to_diff, TAU) - to_diff;

	double post_diff = fmod(in_post - to_rot, TAU);
	double post_rot = to_rot + fmod(2.0 * post_diff, TAU) - post_diff;

	return cubic_interpolate(from_rot, to_rot, pre_rot, post_rot, in_weight);
}

_ALWAYS_INLINE_ float cubic_interpolate_angle(float in_from, float in_to, float in_pre, float in_post, float in_weight) {
	float from_rot = fmod(in_from, (float)TAU);

	float pre_diff = fmod(in_pre - from_rot, (float)TAU);
	float pre_rot = from_rot + fmod(2.0f * pre_diff, (float)TAU) - pre_diff;

	float to_diff = fmod(in_to - from_rot, (float)TAU);
	float to_rot = from_rot + fmod(2.0f * to_diff, (float)TAU) - to_diff;

	float post_diff = fmod(in_post - to_rot, (float)TAU);
	float post_rot = to_rot + fmod(2.0f * post_diff, (float)TAU) - post_diff;

	return cubic_interpolate(from_rot, to_rot, pre_rot, post_rot, in_weight);
}

constexpr double cubic_interpolate_in_time(double in_from, double in_to, double in_pre, double in_post, double in_weight,
		double in_to_t, double in_pre_t, double in_post_t) {
	/* Barry-Goldman method */
	double t = lerp(0.0, in_to_t, in_weight);
	double a1 = lerp(in_pre, in_from, in_pre_t == 0 ? 0.0 : (t - in_pre_t) / -in_pre_t);
	double a2 = lerp(in_from, in_to, in_to_t == 0 ? 0.5 : t / in_to_t);
	double a3 = lerp(in_to, in_post, in_post_t - in_to_t == 0 ? 1.0 : (t - in_to_t) / (in_post_t - in_to_t));
	double b1 = lerp(a1, a2, in_to_t - in_pre_t == 0 ? 0.0 : (t - in_pre_t) / (in_to_t - in_pre_t));
	double b2 = lerp(a2, a3, in_post_t == 0 ? 1.0 : t / in_post_t);
	return lerp(b1, b2, in_to_t == 0 ? 0.5 : t / in_to_t);
}
constexpr float cubic_interpolate_in_time(float in_from, float in_to, float in_pre, float in_post, float in_weight,
		float in_to_t, float in_pre_t, float in_post_t) {
	/* Barry-Goldman method */
	float t = lerp(0.0f, in_to_t, in_weight);
	float a1 = lerp(in_pre, in_from, in_pre_t == 0 ? 0.0f : (t - in_pre_t) / -in_pre_t);
	float a2 = lerp(in_from, in_to, in_to_t == 0 ? 0.5f : t / in_to_t);
	float a3 = lerp(in_to, in_post, in_post_t - in_to_t == 0 ? 1.0f : (t - in_to_t) / (in_post_t - in_to_t));
	float b1 = lerp(a1, a2, in_to_t - in_pre_t == 0 ? 0.0f : (t - in_pre_t) / (in_to_t - in_pre_t));
	float b2 = lerp(a2, a3, in_post_t == 0 ? 1.0f : t / in_post_t);
	return lerp(b1, b2, in_to_t == 0 ? 0.5f : t / in_to_t);
}

_ALWAYS_INLINE_ double cubic_interpolate_angle_in_time(double in_from, double in_to, double in_pre, double in_post, double in_weight,
		double in_to_t, double in_pre_t, double in_post_t) {
	double from_rot = fmod(in_from, TAU);

	double pre_diff = fmod(in_pre - from_rot, TAU);
	double pre_rot = from_rot + fmod(2.0 * pre_diff, TAU) - pre_diff;

	double to_diff = fmod(in_to - from_rot, TAU);
	double to_rot = from_rot + fmod(2.0 * to_diff, TAU) - to_diff;

	double post_diff = fmod(in_post - to_rot, TAU);
	double post_rot = to_rot + fmod(2.0 * post_diff, TAU) - post_diff;

	return cubic_interpolate_in_time(from_rot, to_rot, pre_rot, post_rot, in_weight, in_to_t, in_pre_t, in_post_t);
}
_ALWAYS_INLINE_ float cubic_interpolate_angle_in_time(float in_from, float in_to, float in_pre, float in_post, float in_weight,
		float in_to_t, float in_pre_t, float in_post_t) {
	float from_rot = fmod(in_from, (float)TAU);

	float pre_diff = fmod(in_pre - from_rot, (float)TAU);
	float pre_rot = from_rot + fmod(2.0f * pre_diff, (float)TAU) - pre_diff;

	float to_diff = fmod(in_to - from_rot, (float)TAU);
	float to_rot = from_rot + fmod(2.0f * to_diff, (float)TAU) - to_diff;

	float post_diff = fmod(in_post - to_rot, (float)TAU);
	float post_rot = to_rot + fmod(2.0f * post_diff, (float)TAU) - post_diff;

	return cubic_interpolate_in_time(from_rot, to_rot, pre_rot, post_rot, in_weight, in_to_t, in_pre_t, in_post_t);
}

constexpr double bezier_interpolate(double in_start, double in_control_1, double in_control_2, double in_end_arg, double in_t) {
	/* Formula from Wikipedia article on Bezier curves. */
	double omt = (1.0 - in_t);
	double omt2 = omt * omt;
	double omt3 = omt2 * omt;
	double t2 = in_t * in_t;
	double t3 = t2 * in_t;

	return in_start * omt3 + in_control_1 * omt2 * in_t * 3.0 + in_control_2 * omt * t2 * 3.0 + in_end_arg * t3;
}
constexpr float bezier_interpolate(float in_start, float in_control_1, float in_control_2, float in_end_arg, float in_t) {
	/* Formula from Wikipedia article on Bezier curves. */
	float omt = (1.0f - in_t);
	float omt2 = omt * omt;
	float omt3 = omt2 * omt;
	float t2 = in_t * in_t;
	float t3 = t2 * in_t;

	return in_start * omt3 + in_control_1 * omt2 * in_t * 3.0f + in_control_2 * omt * t2 * 3.0f + in_end_arg * t3;
}

constexpr double bezier_derivative(double in_start, double in_control_1, double in_control_2, double in_end_arg, double in_t) {
	/* Formula from Wikipedia article on Bezier curves. */
	double omt = (1.0 - in_t);
	double omt2 = omt * omt;
	double t2 = in_t * in_t;

	double d = (in_control_1 - in_start) * 3.0 * omt2 + (in_control_2 - in_control_1) * 6.0 * omt * in_t + (in_end_arg - in_control_2) * 3.0 * t2;
	return d;
}
constexpr float bezier_derivative(float in_start, float in_control_1, float in_control_2, float in_end_arg, float in_t) {
	/* Formula from Wikipedia article on Bezier curves. */
	float omt = (1.0f - in_t);
	float omt2 = omt * omt;
	float t2 = in_t * in_t;

	float d = (in_control_1 - in_start) * 3.0f * omt2 + (in_control_2 - in_control_1) * 6.0f * omt * in_t + (in_end_arg - in_control_2) * 3.0f * t2;
	return d;
}

_ALWAYS_INLINE_ double angle_difference(double in_from, double in_to) {
	double difference = fmod(in_to - in_from, TAU);
	return fmod(2.0 * difference, TAU) - difference;
}
_ALWAYS_INLINE_ float angle_difference(float in_from, float in_to) {
	float difference = fmod(in_to - in_from, (float)TAU);
	return fmod(2.0f * difference, (float)TAU) - difference;
}

_ALWAYS_INLINE_ double lerp_angle(double in_from, double in_to, double in_weight) {
	return in_from + angle_difference(in_from, in_to) * in_weight;
}
_ALWAYS_INLINE_ float lerp_angle(float in_from, float in_to, float in_weight) {
	return in_from + angle_difference(in_from, in_to) * in_weight;
}

constexpr double inverse_lerp(double in_from, double in_to, double in_value) {
	return (in_value - in_from) / (in_to - in_from);
}
constexpr float inverse_lerp(float in_from, float in_to, float in_value) {
	return (in_value - in_from) / (in_to - in_from);
}

constexpr double remap(double in_value, double in_istart, double in_istop, double in_ostart, double in_ostop) {
	return lerp(in_ostart, in_ostop, inverse_lerp(in_istart, in_istop, in_value));
}
constexpr float remap(float in_value, float in_istart, float in_istop, float in_ostart, float in_ostop) {
	return lerp(in_ostart, in_ostop, inverse_lerp(in_istart, in_istop, in_value));
}

constexpr bool is_equal_approx(double in_left_arg, double in_right_arg, double in_tolerance) {
	// Check for exact equality first, required to handle "infinity" values.
	if (in_left_arg == in_right_arg) {
		return true;
	}
	// Then check for approximate equality.
	return abs(in_left_arg - in_right_arg) < in_tolerance;
}
constexpr bool is_equal_approx(float in_left_arg, float in_right_arg, float in_tolerance) {
	// Check for exact equality first, required to handle "infinity" values.
	if (in_left_arg == in_right_arg) {
		return true;
	}
	// Then check for approximate equality.
	return abs(in_left_arg - in_right_arg) < in_tolerance;
}

constexpr bool is_equal_approx(double in_left_arg, double in_right_arg) {
	// Check for exact equality first, required to handle "infinity" values.
	if (in_left_arg == in_right_arg) {
		return true;
	}
	// Then check for approximate equality.
	double tolerance = CMP_EPSILON * abs(in_left_arg);
	if (tolerance < CMP_EPSILON) {
		tolerance = CMP_EPSILON;
	}
	return abs(in_left_arg - in_right_arg) < tolerance;
}
constexpr bool is_equal_approx(float in_left_arg, float in_right_arg) {
	// Check for exact equality first, required to handle "infinity" values.
	if (in_left_arg == in_right_arg) {
		return true;
	}
	// Then check for approximate equality.
	float tolerance = (float)CMP_EPSILON * abs(in_left_arg);
	if (tolerance < (float)CMP_EPSILON) {
		tolerance = (float)CMP_EPSILON;
	}
	return abs(in_left_arg - in_right_arg) < tolerance;
}

constexpr bool is_zero_approx(double in_value) {
	return abs(in_value) < CMP_EPSILON;
}
constexpr bool is_zero_approx(float in_value) {
	return abs(in_value) < (float)CMP_EPSILON;
}

constexpr bool is_same(double in_left_arg, double in_right_arg) {
	return (in_left_arg == in_right_arg) || (is_nan(in_left_arg) && is_nan(in_right_arg));
}
constexpr bool is_same(float in_left_arg, float in_right_arg) {
	return (in_left_arg == in_right_arg) || (is_nan(in_left_arg) && is_nan(in_right_arg));
}

constexpr double smoothstep(double in_from, double in_to, double in_s) {
	if (is_equal_approx(in_from, in_to)) {
		if (likely(in_from <= in_to)) {
			return in_s <= in_from ? 0.0 : 1.0;
		} else {
			return in_s <= in_to ? 1.0 : 0.0;
		}
	}
	double s = CLAMP((in_s - in_from) / (in_to - in_from), 0.0, 1.0);
	return s * s * (3.0 - 2.0 * s);
}
constexpr float smoothstep(float in_from, float in_to, float in_s) {
	if (is_equal_approx(in_from, in_to)) {
		if (likely(in_from <= in_to)) {
			return in_s <= in_from ? 0.0f : 1.0f;
		} else {
			return in_s <= in_to ? 1.0f : 0.0f;
		}
	}
	float s = CLAMP((in_s - in_from) / (in_to - in_from), 0.0f, 1.0f);
	return s * s * (3.0f - 2.0f * s);
}

constexpr double move_toward(double in_from, double in_to, double in_delta_arg) {
	return abs(in_to - in_from) <= in_delta_arg ? in_to : in_from + SIGN(in_to - in_from) * in_delta_arg;
}
constexpr float move_toward(float in_from, float in_to, float in_delta_arg) {
	return abs(in_to - in_from) <= in_delta_arg ? in_to : in_from + SIGN(in_to - in_from) * in_delta_arg;
}

_ALWAYS_INLINE_ double rotate_toward(double in_from, double in_to, double in_delta_arg) {
	double difference = angle_difference(in_from, in_to);
	double abs_difference = abs(difference);
	// When `in_delta_arg < 0` move no further than to PI radians away from `in_to` (as PI is the max possible angle distance).
	return in_from + CLAMP(in_delta_arg, abs_difference - PI, abs_difference) * (difference >= 0.0 ? 1.0 : -1.0);
}
_ALWAYS_INLINE_ float rotate_toward(float in_from, float in_to, float in_delta_arg) {
	float difference = angle_difference(in_from, in_to);
	float abs_difference = abs(difference);
	// When `in_delta_arg < 0` move no further than to PI radians away from `in_to` (as PI is the max possible angle distance).
	return in_from + CLAMP(in_delta_arg, abs_difference - (float)PI, abs_difference) * (difference >= 0.0f ? 1.0f : -1.0f);
}

// A level below zero is as silent as zero, so it maps to negative infinity and not to NaN.
_ALWAYS_INLINE_ double linear_to_db(double in_linear) {
	return in_linear < 0.0 ? -INF : log(in_linear) * 8.6858896380650365530225783783321;
}
_ALWAYS_INLINE_ float linear_to_db(float in_linear) {
	return in_linear < 0.0f ? -(float)INF : log(in_linear) * (float)8.6858896380650365530225783783321;
}

_ALWAYS_INLINE_ double db_to_linear(double in_db) {
	return exp(in_db * 0.11512925464970228420089957273422);
}
_ALWAYS_INLINE_ float db_to_linear(float in_db) {
	return exp(in_db * (float)0.11512925464970228420089957273422);
}

_ALWAYS_INLINE_ double round(double in_val) {
	return std::round(in_val);
}
_ALWAYS_INLINE_ float round(float in_val) {
	return std::round(in_val);
}

_ALWAYS_INLINE_ double wrapf(double in_value, double in_min, double in_max) {
	double range = in_max - in_min;
	if (is_zero_approx(range)) {
		return in_min;
	}
	double result = in_value - (range * floor((in_value - in_min) / range));
	if (is_equal_approx(result, in_max)) {
		return in_min;
	}
	return result;
}
_ALWAYS_INLINE_ float wrapf(float in_value, float in_min, float in_max) {
	float range = in_max - in_min;
	if (is_zero_approx(range)) {
		return in_min;
	}
	float result = in_value - (range * floor((in_value - in_min) / range));
	if (is_equal_approx(result, in_max)) {
		return in_min;
	}
	return result;
}

constexpr int64_t wrapi(int64_t in_value, int64_t in_min, int64_t in_max) {
	int64_t range = in_max - in_min;
	return range == 0 ? in_min : in_min + ((((in_value - in_min) % range) + range) % range);
}

_ALWAYS_INLINE_ double fract(double in_value) {
	return in_value - floor(in_value);
}
_ALWAYS_INLINE_ float fract(float in_value) {
	return in_value - floor(in_value);
}

_ALWAYS_INLINE_ double pingpong(double in_value, double in_length_arg) {
	return (in_length_arg != 0.0) ? abs(fract((in_value - in_length_arg) / (in_length_arg * 2.0)) * in_length_arg * 2.0 - in_length_arg) : 0.0;
}
_ALWAYS_INLINE_ float pingpong(float in_value, float in_length_arg) {
	return (in_length_arg != 0.0f) ? abs(fract((in_value - in_length_arg) / (in_length_arg * 2.0f)) * in_length_arg * 2.0f - in_length_arg) : 0.0f;
}

// double only, as these functions are mainly used by the editor and not performance-critical,
double ease(double in_x_arg, double in_c);
int step_decimals(double in_step_arg);
int range_step_decimals(double in_step_arg); // For editor use only.
double snapped(double in_value, double in_step_arg);

uint32_t larger_prime(uint32_t in_val);

void seed(uint64_t in_seed);
void randomize();
uint32_t rand_from_seed(uint64_t *in_seed);
uint32_t rand();
_ALWAYS_INLINE_ double randd() {
	return (double)rand() / (double)UINT32_MAX;
}
_ALWAYS_INLINE_ float randf() {
	return (float)rand() / (float)UINT32_MAX;
}
double randfn(double in_mean, double in_deviation);

double random(double in_from, double in_to);
float random(float in_from, float in_to);
int random(int in_from, int in_to);

// This function should be as fast as possible and rounding mode should not matter.
_ALWAYS_INLINE_ int fast_ftoi(float in_value) {
	return std::rint(in_value);
}

constexpr uint32_t halfbits_to_floatbits(uint16_t in_half) {
	uint16_t h_exp = (in_half & 0x7c00u);
	uint32_t f_sgn = ((uint32_t)in_half & 0x8000u) << 16;
	switch (h_exp) {
		case 0x0000u: { /* 0 or subnormal */
			uint16_t h_sig = (in_half & 0x03ffu);
			/* Signed zero */
			if (h_sig == 0) {
				return f_sgn;
			}
			/* Subnormal */
			h_sig <<= 1;
			while ((h_sig & 0x0400u) == 0) {
				h_sig <<= 1;
				h_exp++;
			}
			uint32_t f_exp = ((uint32_t)(127 - 15 - h_exp)) << 23;
			uint32_t f_sig = ((uint32_t)(h_sig & 0x03ffu)) << 13;
			return f_sgn + f_exp + f_sig;
		} break;
		case 0x7c00u: /* inf or NaN */
			/* All-ones exponent and a copy of the significand */
			return f_sgn + 0x7f800000u + (((uint32_t)(in_half & 0x03ffu)) << 13);
		default: /* normalized */
			/* Just need to adjust the exponent and shift */
			return f_sgn + (((uint32_t)(in_half & 0x7fffu) + 0x1c000u) << 13);
	}
}

_ALWAYS_INLINE_ float halfptr_to_float(const uint16_t *in_half) {
	union {
		uint32_t u32;
		float f32;
	} u;

	u.u32 = halfbits_to_floatbits(*in_half);
	return u.f32;
}

_ALWAYS_INLINE_ float half_to_float(const uint16_t in_half) {
	return halfptr_to_float(&in_half);
}

_ALWAYS_INLINE_ uint16_t make_half_float(float in_value) {
	union {
		float fv;
		uint32_t ui;
	} ci;
	ci.fv = in_value;

	uint32_t x = ci.ui;
	uint32_t sign = (unsigned short)(x >> 31);
	uint32_t mantissa;
	uint32_t exponent;
	uint16_t hf;

	// get mantissa
	mantissa = x & ((1 << 23) - 1);
	// get exponent bits
	exponent = x & (0xFF << 23);
	if (exponent >= 0x47800000) {
		// check if the original single precision float number is a NaN
		if (mantissa && (exponent == (0xFF << 23))) {
			// we have a single precision NaN
			mantissa = (1 << 23) - 1;
		} else {
			// 16-bit half-float representation stores number as Inf
			mantissa = 0;
		}
		hf = (((uint16_t)sign) << 15) | (uint16_t)((0x1F << 10)) |
				(uint16_t)(mantissa >> 13);
	}
	// check if exponent is <= -15
	else if (exponent <= 0x38000000) {
		/*
		// store a denorm half-float value or zero
		exponent = (0x38000000 - exponent) >> 23;
		mantissa >>= (14 + exponent);

		hf = (((uint16_t)sign) << 15) | (uint16_t)(mantissa);
		*/
		hf = 0; //denormals do not work for 3D, convert to zero
	} else {
		hf = (((uint16_t)sign) << 15) |
				(uint16_t)((exponent - 0x38000000) >> 13) |
				(uint16_t)(mantissa >> 13);
	}

	return hf;
}

_ALWAYS_INLINE_ float snap_scalar(float in_offset_arg, float in_step_arg, float in_target) {
	return in_step_arg != 0 ? snapped(in_target - in_offset_arg, in_step_arg) + in_offset_arg : in_target;
}

_ALWAYS_INLINE_ float snap_scalar_separation(float in_offset_arg, float in_step_arg, float in_target, float in_separation) {
	if (in_step_arg != 0) {
		float a = snapped(in_target - in_offset_arg, in_step_arg + in_separation) + in_offset_arg;
		float b = a;
		if (in_target >= 0) {
			b -= in_separation;
		} else {
			b += in_step_arg;
		}
		return (abs(in_target - a) < abs(in_target - b)) ? a : b;
	}
	return in_target;
}

}; // namespace Math
