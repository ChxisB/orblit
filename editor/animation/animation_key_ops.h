/**************************************************************************/
/*  animation_key_ops.h                                                   */

#pragma once

#include "core/containers/vector.h"
#include "core/variant/variant.h"
#include "scene/animation/tween.h"
#include "scene/resources/animation.h"

// Arithmetic behind the key operations of the animation editor: scale, ease,
// bake and audio offsets. Nothing here changes an animation or the undo history.
namespace AnimationKeyOps {

// A key as it is stored, with what is needed to insert it again.
struct KeySnapshot {
	int track = 0;
	float time = 0;
	Variant value;
	float transition = 0;
	bool bezier = false;
	// Only read from the key when the track is a bezier track.
	Animation::HandleMode handle_mode = Animation::HANDLE_MODE_FREE;
};

// Reads a key. The time is passed in because a selection remembers its own times.
KeySnapshot snapshot_key(const Animation &in_anim, int in_track, int in_key, float in_time);

// Maps the selected key times for the Scale Selection and Scale From Cursor actions.
struct KeyScale {
	// The first selected key time.
	float from = 0;
	// The span between the first and the last selected key time.
	float length = 0;
	float pivot = 0;
	// A negative factor flips the selection.
	float factor = 1;
};

float get_scaled_time(float in_time, const KeyScale &in_scale);

// Where an existing key is looked up that the scaled key could overlap. This is not
// the landing time: it scales about the first key and ignores the pivot and the flip.
float get_overlap_probe_time(float in_time, const KeyScale &in_scale);

struct TimedValue {
	real_t time = 0;
	Variant value;
};

struct EaseSettings {
	Tween::TransitionType transition = Tween::TRANS_LINEAR;
	Tween::EaseType ease = Tween::EASE_IN;
	// Seconds between two generated keys.
	double step = 0;
	// Angle interpolation takes the short way round the circle.
	bool angles = false;
};

// Adds the in-between keys of one segment. A key that would sit on the next key is left out.
void append_easing_keys(double in_from_time, double in_to_time, const Variant &in_from_value, const Variant &in_to_value, const EaseSettings &in_settings, Vector<TimedValue> &out_keys);

bool is_angle_interpolation(Animation::InterpolationType in_type);

// The sample times of a bake. Times are summed one step at a time, as the baked keys have always been.
Vector<double> get_bake_times(double in_end, double in_step, bool in_include_end);

struct OffsetChange {
	// The new start or end offset of the audio key.
	float offset = 0;
	// The new key time. Only a start offset moves the key.
	float time = 0;
	// False when the new offset would use up the whole stream.
	bool fits = false;
};

OffsetChange get_start_offset_change(double in_stream_length, double in_end_offset, real_t in_start_offset, double in_key_time, float in_cursor);
OffsetChange get_end_offset_change(double in_stream_length, double in_start_offset, double in_key_time, float in_cursor);

} //namespace AnimationKeyOps
