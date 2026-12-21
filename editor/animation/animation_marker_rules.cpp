/**************************************************************************/
/*  animation_marker_rules.cpp                                            */

#include "animation_marker_rules.h"

#include "core/math/math_funcs.h"

namespace AnimationMarkerRules {

float get_marker_x(double in_time, const MarkerView &in_view) {
	const float seconds_from_left = in_time - in_view.scroll;
	return seconds_from_left * in_view.scale + in_view.name_limit;
}

float get_time_at_x(float in_x, const MarkerView &in_view) {
	return ((in_x - in_view.name_limit) / in_view.scale) + in_view.scroll;
}

int find_marker_at(const Vector<double> &in_times, const Rect2 &in_key_box, const MarkerView &in_view, const Point2 &in_pos, HitOrder in_order, bool in_by_distance) {
	const int count = in_times.size();
	int best = -1;
	float best_distance = 1e20;

	for (int step = 0; step < count; step++) {
		const int i = in_order == HitOrder::FORWARD ? step : count - 1 - step;
		const float x = get_marker_x(in_times[i], in_view);
		Rect2 box = in_key_box;
		box.position.x += x;
		if (!box.has_point(in_pos)) {
			continue;
		}
		if (!in_by_distance) {
			return i;
		}

		const float distance = Math::abs(x - in_pos.x);
		if (best == -1 || distance < best_distance) {
			best = i;
			best_distance = distance;
		}
	}
	return best;
}

SectionEnds get_section_ends(const Vector<double> &in_times) {
	SectionEnds ends;
	if (in_times.size() < 2) {
		return ends;
	}

	double earliest = Math::INF;
	double latest = -Math::INF;
	for (int i = 0; i < in_times.size(); i++) {
		if (in_times[i] < earliest) {
			ends.first = i;
			earliest = in_times[i];
		}
		if (in_times[i] > latest) {
			ends.last = i;
			latest = in_times[i];
		}
	}
	return ends;
}

MoveStep get_move_step(float in_pivot, float in_snapped_time, float in_delta, float in_current_offset) {
	MoveStep step;
	const bool already_moving = Math::abs(in_current_offset) > CMP_EPSILON;
	const bool moved_forward = in_snapped_time > in_pivot && in_delta > CMP_EPSILON;
	const bool moved_back = in_snapped_time < in_pivot && in_delta < -CMP_EPSILON;
	if (already_moving || moved_forward || moved_back) {
		step.offset = in_snapped_time - in_pivot;
		step.effective = true;
	}
	return step;
}

String get_unused_marker_name(const Animation &in_animation) {
	const String base = "new_marker";
	String candidate = base;
	for (int attempt = 2; in_animation.has_marker(candidate); attempt++) {
		candidate = base + vformat("_%d", attempt);
	}
	return candidate;
}

} //namespace AnimationMarkerRules
