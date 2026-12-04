/**************************************************************************/
/*  sprite_frames_editor_rules.h                                          */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"
#include "scene/resources/atlas_texture.h"
#include "scene/resources/sprite_frames.h"

// Rules of the sprite frames editor that need no widgets.
namespace SpriteFramesRules {

[[nodiscard]] String fresh_animation_name(const SpriteFrames &frames);
// Appends or bumps a numeric suffix until no animation has the name.
[[nodiscard]] String unique_animation_name(const SpriteFrames &frames, const String &base);
// The editor edits names in a tree and in comma separated lists, so those characters go.
[[nodiscard]] String sanitize_animation_name(const String &requested);

struct Rename {
	String name;
	// The requested name leads back to the animation that is being renamed.
	bool is_current = false;
};
[[nodiscard]] Rename resolve_rename(const SpriteFrames &frames, const String &requested, const StringName &current);

// The first animation in alphabetical order. Empty when there is none.
[[nodiscard]] StringName first_animation(const SpriteFrames &frames);
// The animation to show once `removed` is gone. Empty when fewer than two animations exist.
[[nodiscard]] StringName neighbor_animation(const SpriteFrames &frames, const StringName &removed);
[[nodiscard]] SpriteFrames::LoopMode next_loop_mode(SpriteFrames::LoopMode mode);

// Drops ids that are unset and pulls ids past the end back to the last frame.
[[nodiscard]] Vector<int> clamp_selection(const Vector<int> &selection, int frame_count);

struct MoveStep {
	// Frame `from` is copied into `slot`.
	int slot;
	int from;
};
struct FrameMove {
	Vector<MoveStep> steps;
	Vector<int> selection;
};
// `selected` must be ascending. `delta` is -1 to move toward the start and 1 toward the end.
[[nodiscard]] bool can_move(const Vector<int> &selected, int frame_count, int delta);
[[nodiscard]] FrameMove plan_move(const Vector<int> &selected, int delta);

[[nodiscard]] String frame_caption(int index, const Ref<Texture2D> &texture, float duration);
// The texture path followed by the paths of the atlases it is cut from.
[[nodiscard]] Vector<String> atlas_chain(const Ref<Texture2D> &texture);
[[nodiscard]] String frame_tooltip(const Ref<Texture2D> &texture);
[[nodiscard]] String source_path(const Ref<Texture2D> &texture);

} // namespace SpriteFramesRules
