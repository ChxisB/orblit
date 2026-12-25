/**************************************************************************/
/*  animation_starters.h                                                  */
/**************************************************************************/

#pragma once

#include "scene/resources/animation.h"

class Entity;

enum class AnimationStarter {
	FLICKER,
	FADE_IN,
	SWING,
	BOUNCE,
};

// Ready made moves for a node with nothing animated yet.
namespace AnimationStarters {

inline constexpr int COUNT = 4;

[[nodiscard]] const char *get_title(AnimationStarter in_starter);
[[nodiscard]] const char *get_animation_name(AnimationStarter in_starter);
[[nodiscard]] bool can_take(const Entity *in_node, AnimationStarter in_starter);

// One track that moves the node from its present value, or null when it cannot.
// The path is the node's, seen from the player's root.
[[nodiscard]] Ref<Animation> make(const Entity *in_node, const String &in_path, AnimationStarter in_starter);

// The RESET animation that holds the present value of what a starter moves, so saving the
// scene does not keep a value from half way through.
[[nodiscard]] Ref<Animation> make_reset(const Entity *in_node, const Ref<Animation> &in_anim);

// A copy of a RESET animation with the tracks of another that it does not hold yet.
[[nodiscard]] Ref<Animation> merge_reset(const Ref<Animation> &in_reset, const Ref<Animation> &in_added);

} // namespace AnimationStarters
