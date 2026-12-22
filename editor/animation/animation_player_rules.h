/**************************************************************************/
/*  animation_player_rules.h                                              */

#pragma once

#include "core/containers/local_vector.h"
#include "core/containers/vector.h"
#include "core/variant/dictionary.h"
#include "scene/resources/animation.h"

// The rules of the animation player editor that need no editor around them:
// animation names, the nearest key, the seek position and the onion skin fades.
namespace AnimationPlayerRules {

// An animation of a library is listed as "library/name". The global library has no prefix.
[[nodiscard]] String get_library_prefix(const String &in_path);
[[nodiscard]] String get_bare_name(const String &in_path);

// "library/" for a named library, and nothing for the global one.
[[nodiscard]] String get_path_prefix(const String &in_library);

// The first name "base", "base_2", "base_3" and so on that `in_taken` does not know under `in_prefix`.
template <typename Taken>
[[nodiscard]] String get_new_name(const String &in_base, const String &in_prefix, const Taken &in_taken) {
	String name = in_base;
	for (int count = 2; in_taken(in_prefix + name); count++) {
		name = in_base + vformat("_%d", count);
	}
	return name;
}

// The name of a copy: a trailing number counts up, and the library prefix is dropped.
[[nodiscard]] String split_copy_name(const String &in_name, int &out_count);

template <typename Taken>
[[nodiscard]] String get_copy_name(const String &in_name, const Taken &in_taken) {
	int count = 2;
	const String stem = split_copy_name(in_name, count);
	String name = stem + vformat("_%d", count);
	while (in_taken(name)) {
		name = stem + vformat("_%d", ++count);
	}
	return get_bare_name(name);
}

struct KeySearch {
	double time = 0.0;
	bool backward = false;
	bool bezier_only = false;
};

// The time of the key next to `time` in the given direction. An empty track list means all tracks.
// With no key in that direction the result is the start or the end of the animation.
[[nodiscard]] float get_nearest_key_time(const Animation &in_anim, const Vector<int> &in_tracks, const KeySearch &in_search);

// Where the timeline value `in_value` of `in_max` lands in an animation of `in_length`.
// A snap step of zero does not snap.
[[nodiscard]] double get_seek_position(double in_length, double in_value, double in_max, double in_snap_step);

// Captures needed for the onion skin: the past and future steps, and the present one for differences.
[[nodiscard]] uint32_t get_capture_count(bool in_past, bool in_future, uint32_t in_steps, bool in_differences_only);

// The opacity of every capture, in capture order. The past fades in towards the present,
// the future fades out away from it.
[[nodiscard]] LocalVector<float> get_onion_alphas(bool in_past, bool in_future, uint32_t in_steps);

// The state of an editor viewport without what would clutter the onion layers: grids, rulers,
// guides, helpers, environment and information. Gizmos stay when `in_include_gizmos` is set.
// A missing "viewports" or "gizmos" entry is added to the dictionary that was passed in, which
// is how a plain read of a dictionary behaves.
[[nodiscard]] Dictionary get_calm_spatial_state(const Dictionary &in_state, bool in_include_gizmos);
[[nodiscard]] Dictionary get_calm_canvas_state(const Dictionary &in_state, bool in_include_gizmos);

} //namespace AnimationPlayerRules
