/**************************************************************************/
/*  animation_player_rules.cpp                                            */

#include "animation_player_rules.h"

#include "core/math/math_funcs.h"

namespace AnimationPlayerRules {

String get_library_prefix(const String &in_path) {
	return in_path.contains_char('/') ? in_path.get_slicec('/', 0) + "/" : String();
}

String get_bare_name(const String &in_path) {
	return in_path.contains_char('/') ? in_path.get_slicec('/', 1) : in_path;
}

String get_path_prefix(const String &in_library) {
	return in_library.is_empty() ? String() : in_library + "/";
}

String split_copy_name(const String &in_name, int &out_count) {
	PackedStringArray parts = in_name.split("_");
	const int last = parts.size() - 1;
	if (last <= 0 || !parts[last].is_valid_int() || parts[last].to_int() < 0) {
		return in_name;
	}
	out_count = parts[last].to_int();
	parts.remove_at(last);
	return String("_").join(parts);
}

namespace {

// Keys sit exactly on the probe time otherwise, and the search would find the same key again.
double keys_probe_time(double in_time, bool in_backward) {
	const double nudge = MAX(CMP_EPSILON * 2, in_time * CMP_EPSILON * 2);
	return in_time + (in_backward ? -nudge : nudge);
}

} //namespace

float get_nearest_key_time(const Animation &in_anim, const Vector<int> &in_tracks, const KeySearch &in_search) {
	const double probe = keys_probe_time(in_search.time, in_search.backward);
	float nearest = in_search.backward ? 0 : in_anim.get_length();

	const int count = in_tracks.is_empty() ? in_anim.get_track_count() : in_tracks.size();
	for (int n = 0; n < count; n++) {
		const int track = in_tracks.is_empty() ? n : in_tracks[n];
		if (in_search.bezier_only && in_anim.track_get_type(track) != Animation::TYPE_BEZIER) {
			continue;
		}
		const int key = in_anim.track_find_key(track, probe, Animation::FIND_MODE_NEAREST, false, !in_search.backward);
		if (key == -1) {
			continue;
		}
		const double key_time = in_anim.track_get_key_time(track, key);
		const bool closer = in_search.backward ? key_time > nearest : key_time < nearest;
		if (closer) {
			nearest = key_time;
		}
	}
	return nearest;
}

double get_seek_position(double in_length, double in_value, double in_max, double in_snap_step) {
	const double position = Math::snapped(CLAMP(in_length * (in_value / in_max), 0, in_length), in_snap_step);
	// Staying a little short of the end keeps fposmod away from the loop point of linear loops.
	return CLAMP(position, 0, in_length - CMP_EPSILON2);
}

uint32_t get_capture_count(bool in_past, bool in_future, uint32_t in_steps, bool in_differences_only) {
	const uint32_t directions = in_past && in_future ? 2 * in_steps : in_steps;
	return directions + (in_differences_only ? 1 : 0);
}

LocalVector<float> get_onion_alphas(bool in_past, bool in_future, uint32_t in_steps) {
	LocalVector<float> alphas;
	const float step = 1.0 / (in_steps + 1);
	if (in_past) {
		float alpha = 0.0f;
		for (uint32_t i = 0; i < in_steps; i++) {
			alpha += step;
			alphas.push_back(alpha);
		}
	}
	if (in_future) {
		float alpha = 1.0f;
		for (uint32_t i = 0; i < in_steps; i++) {
			alpha -= step;
			alphas.push_back(alpha);
		}
	}
	return alphas;
}

Dictionary get_calm_spatial_state(const Dictionary &in_state, bool in_include_gizmos) {
	Dictionary saved = in_state; // Shares the storage with the caller.
	Dictionary calm = saved.duplicate();
	calm["show_grid"] = false;
	calm["show_origin"] = false;

	// The editor has four viewports.
	const Array saved_views = saved["viewports"];
	Array views;
	views.resize(4);
	for (int i = 0; i < views.size(); i++) {
		Dictionary view = ((Dictionary)saved_views[i]).duplicate();
		view["use_environment"] = false;
		view["doppler"] = false;
		view["listener"] = false;
		view["gizmos"] = in_include_gizmos ? view["gizmos"] : Variant(false);
		view["information"] = false;
		views[i] = view;
	}
	calm["viewports"] = views;
	return calm;
}

Dictionary get_calm_canvas_state(const Dictionary &in_state, bool in_include_gizmos) {
	Dictionary calm = in_state.duplicate();
	for (const char *shown : { "show_origin", "show_grid", "show_rulers", "show_guides", "show_helpers", "show_zoom_control", "show_edit_locks" }) {
		calm[shown] = false;
	}
	calm["grid_visibility"] = 2; // The value of the hidden grid in the canvas editor, which does not export it.
	calm["show_transformation_gizmos"] = in_include_gizmos ? calm["gizmos"] : Variant(false);
	return calm;
}

} //namespace AnimationPlayerRules
