/**************************************************************************/
/*  animation_library_rules.h                                             */

#pragma once

#include "core/string/ustring.h"
#include "scene/animation/animation_mixer.h"

// What the animation library dialog decides without any widget.
namespace animation_library_rules {

// Where a library or animation is kept, as the storage column tells it.
enum class Storage {
	BUILT_IN,
	FOREIGN, // Built into a scene other than the edited one.
	IMPORTED,
	ON_DISK,
};

// Why a resource can't be saved to a file of its own.
enum class SaveBlock {
	NONE,
	NOT_OWNED,
	IMPORTED,
};

[[nodiscard]] Storage storage_of(const String &p_path, const String &p_scene_path);
[[nodiscard]] SaveBlock save_block(const String &p_path, const String &p_scene_path);
// A resource with a file of its own is saved over that file.
[[nodiscard]] bool has_own_file(const String &p_path);

// Empty when the name can be used.
[[nodiscard]] String animation_name_error(const Ref<AnimationLibrary> &p_library, const String &p_name);
[[nodiscard]] String library_name_error(const AnimationMixer *p_mixer, const String &p_name);
// A file name may hold characters that a name can't, so those are swapped.
[[nodiscard]] String name_from_file(const String &p_path);
// Any of these would break the "library/animation" path.
[[nodiscard]] bool has_path_characters(const String &p_name);

[[nodiscard]] bool mixer_holds(const AnimationMixer *p_mixer, const Ref<AnimationLibrary> &p_library);
[[nodiscard]] bool library_holds(const Ref<AnimationLibrary> &p_library, const Ref<Animation> &p_animation);

// The first free name: p_first, then p_prefix, a number from 2 and p_suffix.
template <typename Taken>
[[nodiscard]] String free_name(const String &p_first, const String &p_prefix, const String &p_suffix, const Taken &p_taken) {
	String name = p_first;
	for (int number = 2; p_taken(name); number++) {
		name = p_prefix + itos(number) + p_suffix;
	}
	return name;
}

} // namespace animation_library_rules
