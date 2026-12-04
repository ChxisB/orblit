/**************************************************************************/
/*  gltf_animation_sampling.h                                             */

#pragma once

#include "structures/gltf_animation.h"

// Reading values out of glTF animation samplers at arbitrary times.
namespace gltf_sampling {

// Indexed by GLTFAnimation::Interpolation.
inline constexpr const char *INTERPOLATION_NAMES[] = { "LINEAR", "STEP", "CATMULLROMSPLINE", "CUBICSPLINE" };

template <typename T>
[[nodiscard]] T blend_linear(const T &in_from, const T &in_to, float in_weight) {
	return in_from + (in_to - in_from) * in_weight;
}

[[nodiscard]] inline Quaternion blend_linear(const Quaternion &in_from, const Quaternion &in_to, float in_weight) {
	RETURN_VALUE_IF_MSG(!in_from.is_normalized(), Quaternion(), vformat("The quaternion \"a\" %s must be normalized.", in_from));
	RETURN_VALUE_IF_MSG(!in_to.is_normalized(), Quaternion(), vformat("The quaternion \"b\" %s must be normalized.", in_to));
	return in_from.slerp(in_to, in_weight).normalized();
}

template <typename T>
[[nodiscard]] T blend_catmull_rom(const T &p0, const T &p1, const T &p2, const T &p3, float t) {
	const float t2 = t * t;
	const float t3 = t2 * t;
	return 0.5f * ((2.0f * p1) + (-p0 + p2) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 + (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3);
}

// Rotations blend between the two middle keys only.
[[nodiscard]] inline Quaternion blend_catmull_rom(const Quaternion &, const Quaternion &p1, const Quaternion &p2, const Quaternion &, float t) {
	RETURN_VALUE_IF_MSG(!p1.is_normalized(), Quaternion(), vformat("The quaternion \"p1\" (%s) must be normalized.", p1));
	RETURN_VALUE_IF_MSG(!p2.is_normalized(), Quaternion(), vformat("The quaternion \"p2\" (%s) must be normalized.", p2));
	return p1.slerp(p2, t).normalized();
}

// The cubic Hermite spline of the glTF 2.0 specification.
template <typename T>
[[nodiscard]] T blend_hermite(const T &in_from, const T &in_from_tangent, const T &in_to, const T &in_to_tangent, float t) {
	const real_t t2 = t * t;
	const real_t t3 = t2 * t;
	const real_t h00 = 2.0 * t3 - 3.0 * t2 + 1.0;
	const real_t h10 = t3 - 2.0 * t2 + t;
	const real_t h01 = -2.0 * t3 + 3.0 * t2;
	const real_t h11 = t3 - t2;
	return in_from * h00 + in_from_tangent * h10 + in_to * h01 + in_to_tangent * h11;
}

[[nodiscard]] inline Quaternion blend_hermite(const Quaternion &in_from, const Quaternion &, const Quaternion &in_to, const Quaternion &, float t) {
	RETURN_VALUE_IF_MSG(!in_from.is_normalized(), Quaternion(), vformat("The start quaternion %s must be normalized.", in_from));
	RETURN_VALUE_IF_MSG(!in_to.is_normalized(), Quaternion(), vformat("The end quaternion %s must be normalized.", in_to));
	return in_from.slerp(in_to, t).normalized();
}

// The value of a channel at `in_time`, holding the first and last keys outside
// the keyed range. A cubic spline key is stored as in-tangent, value,
// out-tangent. Malformed files can list too few values, so reads are clamped.
template <typename T>
[[nodiscard]] T sample(const Vector<double> &in_times, const Vector<T> &in_values, float in_time, GLTFAnimation::Interpolation in_interpolation) {
	RETURN_VALUE_IF(in_values.is_empty(), T());
	const bool is_cubic = in_interpolation == GLTFAnimation::INTERP_CUBIC_SPLINE;
	if (in_times.size() != in_values.size() / (is_cubic ? 3 : 1)) {
		PRINT_ERROR_ONCE("The interpolated values are not corresponding to its times.");
		return in_values[0];
	}
	const auto value = [&in_values](int64_t in_index) -> const T & {
		return in_values[CLAMP(in_index, 0, in_values.size() - 1)];
	};
	// The key at or before `in_time`, or -1 before the first one.
	const int64_t key = in_times.bsearch(in_time, false) - 1;
	const int64_t last = in_times.size() - 1;
	const bool is_spline = is_cubic || in_interpolation == GLTFAnimation::INTERP_CATMULLROMSPLINE;
	if (key == -1) {
		return value(is_spline ? 1 : 0);
	}
	if (key >= last) {
		return value(is_cubic ? last * 3 + 1 : (is_spline ? last + 1 : last));
	}
	if (in_interpolation == GLTFAnimation::INTERP_STEP) {
		return value(key);
	}
	const float span = in_times[key + 1] - in_times[key];
	const float weight = is_cubic ? (in_time - in_times[key]) / span : (in_time - in_times[key]) / (in_times[key + 1] - in_times[key]);
	if (is_cubic) {
		const T from_tangent = span * value(key * 3 + 2);
		const T to_tangent = span * value(key * 3 + 3);
		return blend_hermite(value(key * 3 + 1), from_tangent, value(key * 3 + 4), to_tangent, weight);
	}
	if (in_interpolation == GLTFAnimation::INTERP_CATMULLROMSPLINE) {
		return blend_catmull_rom(value(key - 1), value(key), value(key + 1), value(key + 3), weight);
	}
	return blend_linear(value(key), value(key + 1), weight);
}

// Calls `in_visit` at `in_from`, then every `in_step` after it, and last at
// `in_to`, which is how animations are baked at a fixed rate.
template <typename Visit>
void for_each_step(double in_from, double in_to, double in_step, Visit in_visit) {
	double time = in_from;
	bool is_last = false;
	while (true) {
		in_visit(time);
		if (is_last) {
			return;
		}
		time += in_step;
		if (time >= in_to) {
			is_last = true;
			time = in_to;
		}
	}
}

} // namespace gltf_sampling
