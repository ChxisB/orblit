/**************************************************************************/
/*  animation_timeline_math.cpp                                           */

#include "animation_timeline_math.h"

#include "core/math/math_funcs.h"

namespace AnimationTimelineMath {

float get_zoom_scale(double in_zoom_value, double in_zoom_max) {
	float distance = in_zoom_max - in_zoom_value;
	if (distance < 1) {
		const float widened = 1.0 - distance;
		return Math::pow(1.0f + widened, 8.0f) * 100;
	}
	return 1.0 / Math::pow(distance, 8.0f) * 100;
}

float get_fit_zoom_value(float in_content_seconds, int in_width_px, const ZoomRange &in_range) {
	float candidate = in_range.max;
	// Walk down from the widest view with the same scale function the slider uses, so a fit always matches a slider position.
	while (true) {
		const double scale = get_zoom_scale(candidate, in_range.max);
		if (in_content_seconds * scale <= in_width_px) {
			return candidate;
		}
		candidate -= in_range.step;
		if (candidate <= in_range.min) {
			return in_range.min;
		}
	}
}

ZoomAnchor get_pointer_zoom_anchor(const ZoomView &in_view, double in_pointer_fraction) {
	const double fraction = MAX(in_pointer_fraction, 0);
	return { in_view.left + in_view.width_before * fraction, in_view.width_after * fraction };
}

ZoomAnchor get_playhead_zoom_anchor(const ZoomView &in_view, double in_playhead) {
	const double right = in_view.left + in_view.width_before;
	const double center = in_view.left + in_view.width_before / 2.0;
	const double half_after = in_view.width_after / 2.0;
	const bool zooming_in = in_view.width_after < in_view.width_before;

	if (in_playhead < in_view.left || in_playhead > right || in_playhead == center) {
		return { center, half_after };
	}

	// The playhead sits right of center when zooming in, or left of it when zooming out: the right edge anchors.
	if ((in_playhead > center) == zooming_in) {
		const bool reaches_center = (in_playhead < right - half_after) == zooming_in;
		// A tiny nudge keeps the playhead on its own side of the center.
		const double nudge = CMP_EPSILON * (zooming_in ? 1 : -1);
		return { reaches_center ? in_playhead : right, reaches_center ? half_after + nudge : in_view.width_after };
	}

	if ((in_playhead <= center) == zooming_in) {
		const bool reaches_center = (in_playhead > in_view.left + half_after) == zooming_in;
		const double nudge = CMP_EPSILON * (zooming_in ? -1 : 1);
		return { reaches_center ? in_playhead : in_view.left, reaches_center ? half_after + nudge : 0 };
	}
	return {};
}

TimeBounds get_key_extent(const Animation &in_anim) {
	TimeBounds bounds;
	bounds.max = in_anim.get_length();
	for (int track = 0; track < in_anim.get_track_count(); track++) {
		const int count = in_anim.track_get_key_count(track);
		if (count == 0) {
			continue;
		}
		const float first = in_anim.track_get_key_time(track, 0);
		const float last = in_anim.track_get_key_time(track, count - 1);
		bounds.min = MIN(bounds.min, first);
		bounds.max = MAX(bounds.max, last);
	}
	return bounds;
}

TimeBounds get_content_bounds(const Animation &in_anim) {
	TimeBounds bounds = get_key_extent(in_anim);

	const PackedStringArray markers = in_anim.get_marker_names();
	if (markers.size() > 0) {
		bounds.min = MIN(bounds.min, float(in_anim.get_marker_time(markers[0])));
		bounds.max = MAX(bounds.max, float(in_anim.get_marker_time(markers[markers.size() - 1])));
	}
	return bounds;
}

RulerStep get_ruler_step(float in_scale, const RulerLabelMetrics &in_metrics) {
	static const int MULTIPLES[3] = { 1, 2, 5 };

	RulerStep result;
	while (true) {
		int needed = in_metrics.widest_label;
		if (result.decimals > 0) {
			needed += Math::ceil(in_metrics.period_width + in_metrics.max_digit_width * result.decimals);
		}
		needed += in_metrics.margin * 2;

		for (const int multiple : MULTIPLES) {
			result.step = multiple * result.decade;
			if (result.step * in_scale / RULER_UNITS_PER_SECOND > needed) {
				return result;
			}
		}
		result.decade *= 10;
		result.decimals = MAX(result.decimals - 1, 0);
	}
}

float get_goto_step(float in_animation_step, bool in_precise) {
	const float step = in_animation_step == 0.0 ? 1.0 : in_animation_step;
	return in_precise ? step * 0.25 : step;
}

float get_next_step_position(float in_position, float in_step, double in_length) {
	float position = Math::snapped(in_position + in_step, in_step);
	if (position > in_length) {
		position = in_length;
	}
	return position;
}

float get_previous_step_position(float in_position, float in_step) {
	const float position = Math::snapped(in_position - in_step, in_step);
	return position < 0.0 ? 0.0 : position;
}

double get_step_field_value(double in_step, bool in_fps_mode) {
	if (!in_fps_mode || in_step == 0.0) {
		return in_step;
	}
	return 1.0 / in_step;
}

double get_step_from_field(double in_field, bool in_fps_mode) {
	if (!in_fps_mode || in_field == 0.0) {
		return in_field;
	}
	return 1.0 / MIN(1000.0, in_field);
}

SnapUnit get_snap_unit(double in_field, bool in_fps_mode, bool in_fps_compat) {
	SnapUnit unit;
	if (in_field <= 0) {
		return unit;
	}
	if (in_fps_mode) {
		unit.seconds = 1.0 / in_field;
		return unit;
	}

	unit.seconds = in_fps_compat ? CLAMP(in_field, 0.0, 1.0) : in_field;
	if (in_fps_compat && !Math::is_zero_approx(unit.seconds)) {
		const real_t frames = Math::round(1.0 / unit.seconds);
		unit.nearest_fps = int(frames);
		unit.seconds = 1.0 / frames;
	}
	return unit;
}

float get_snapped_time(float in_time, double in_unit, const SnapOptions &in_options) {
	const double unit = in_options.precise ? in_unit * 0.25 : in_unit;
	if (!in_options.relative) {
		return Math::snapped(in_time, unit);
	}
	const double shift = Math::fmod(in_options.grid_offset, unit);
	return Math::snapped(in_time + shift, unit) - shift;
}

} //namespace AnimationTimelineMath
