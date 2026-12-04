/**************************************************************************/
/*  animation_key_ops.cpp                                                 */

#include "animation_key_ops.h"

namespace AnimationKeyOps {

namespace {

// Keeps the generated keys clear of the next key.
constexpr double KEY_GAP = UNIT_EPSILON;

} //namespace

KeySnapshot snapshot_key(const Animation &in_anim, int in_track, int in_key, float in_time) {
	KeySnapshot key;
	key.track = in_track;
	key.time = in_time;
	key.value = in_anim.track_get_key_value(in_track, in_key);
	key.transition = in_anim.track_get_key_transition(in_track, in_key);
	key.bezier = in_anim.track_get_type(in_track) == Animation::TYPE_BEZIER;
	if (key.bezier) {
		key.handle_mode = in_anim.bezier_track_get_key_handle_mode(in_track, in_key);
	}
	return key;
}

float get_scaled_time(float in_time, const KeyScale &in_scale) {
	const float mirrored = in_scale.from + (in_scale.length - (in_time - in_scale.from));
	const float source = in_scale.factor > 0 ? in_time : mirrored;
	return (source - in_scale.pivot) * Math::abs(in_scale.factor) + in_scale.pivot;
}

float get_overlap_probe_time(float in_time, const KeyScale &in_scale) {
	return (in_time - in_scale.from) * in_scale.factor + in_scale.from;
}

bool is_angle_interpolation(Animation::InterpolationType in_type) {
	return in_type == Animation::INTERPOLATION_LINEAR_ANGLE || in_type == Animation::INTERPOLATION_CUBIC_ANGLE || in_type == Animation::INTERPOLATION_MAKIMA_ANGLE;
}

void append_easing_keys(double in_from_time, double in_to_time, const Variant &in_from_value, const Variant &in_to_value, const EaseSettings &in_settings, Vector<TimedValue> &out_keys) {
	Variant to_value = in_to_value;
	if (in_settings.angles) {
		const real_t a = in_from_value;
		const real_t b = in_to_value;
		const real_t to_diff = std::fmod(b - a, Math::TAU);
		to_value = a + std::fmod(2.0 * to_diff, Math::TAU) - to_diff;
	}

	const Variant delta = Animation::subtract_variant(to_value, in_from_value);
	const double duration = in_to_time - in_from_time;
	const double usable = duration - KEY_GAP;
	for (double elapsed = in_settings.step; elapsed < usable; elapsed += in_settings.step) {
		TimedValue key;
		key.time = in_from_time + elapsed;
		key.value = Tween::interpolate_variant(in_from_value, delta, elapsed, duration, in_settings.transition, in_settings.ease);
		out_keys.append(key);
	}
}

Vector<double> get_bake_times(double in_end, double in_step, bool in_include_end) {
	Vector<double> times;
	for (double t = 0.0; in_include_end ? t <= in_end : t < in_end; t += in_step) {
		times.append(t);
	}
	return times;
}

OffsetChange get_start_offset_change(double in_stream_length, double in_end_offset, real_t in_start_offset, double in_key_time, float in_cursor) {
	const double usable = in_stream_length - in_end_offset;
	const float diff = in_start_offset + in_cursor - in_key_time;

	OffsetChange change;
	change.offset = diff;
	change.time = in_cursor - MIN(0, diff);
	change.fits = !(diff >= usable);
	return change;
}

OffsetChange get_end_offset_change(double in_stream_length, double in_start_offset, double in_key_time, float in_cursor) {
	const double usable = in_stream_length - in_start_offset;
	const float diff = in_key_time + usable - in_cursor;

	OffsetChange change;
	change.offset = diff;
	change.time = in_key_time;
	change.fits = !(diff >= usable);
	return change;
}

} //namespace AnimationKeyOps
