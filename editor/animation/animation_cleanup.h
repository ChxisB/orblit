/**************************************************************************/
/*  animation_cleanup.h                                                   */

#pragma once

#include "scene/resources/animation.h"

// The key trimming of the animation clean up dialog. Each call edits one track in place.
namespace AnimationCleanup {

// Removes keys before time zero. An audio key that starts before zero and still plays at zero
// is moved to zero and its start offset is advanced, unless a key already sits at zero.
void trim_before_start(Animation &in_anim, int in_track);

// Removes keys after the animation length. The last audio key that starts inside the animation
// gets an end offset, so its stream stops at the end.
void trim_past_end(Animation &in_anim, int in_track);

// Removes value keys that cannot be converted to the type of the animated property.
void remove_unconvertible_keys(Animation &in_anim, int in_track, Variant::Type in_property_type);

} //namespace AnimationCleanup
