/**************************************************************************/
/*  animation_library_folding.h                                           */

#pragma once

#include "scene/animation/animation_mixer.h"

// Which libraries are folded, kept per scene and mixer in a project settings
// file. A mixer that moved or was renamed is found again by what it holds.
namespace animation_library_folding {

struct Entry {
	String file;
	String key;
};

// The libraries and animations of a mixer, as one hash.
[[nodiscard]] String signature(const AnimationMixer *p_mixer);
// The folded library names. Takes over the entry of a mixer that moved.
[[nodiscard]] Vector<String> restore(const Entry &p_entry, const AnimationMixer *p_mixer);
void store(const Entry &p_entry, const AnimationMixer *p_mixer, const String &p_library, bool p_folded);

} // namespace animation_library_folding
