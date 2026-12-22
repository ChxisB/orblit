/**************************************************************************/
/*  sprite_frames_editor_rules.cpp                                        */

#include "sprite_frames_editor_rules.h"

#include "core/string/translation_system.h"

namespace SpriteFramesRules {

namespace {

constexpr const char *BASE_ANIMATION_NAME = "new_animation";

Vector<StringName> sorted_names(const SpriteFrames &frames) {
	List<StringName> names;
	frames.get_animation_list(&names);
	names.sort_custom<StringName::AlphCompare>();

	Vector<StringName> result;
	for (const StringName &name : names) {
		result.push_back(name);
	}
	return result;
}

} // namespace

String fresh_animation_name(const SpriteFrames &frames) {
	String name = BASE_ANIMATION_NAME;
	for (int attempt = 1; frames.has_animation(name); attempt++) {
		name = vformat("%s_%d", BASE_ANIMATION_NAME, attempt);
	}
	return name;
}

String unique_animation_name(const SpriteFrames &frames, const String &base) {
	if (!frames.has_animation(base)) {
		return base;
	}

	int next = 2;
	String stem = base;
	PackedStringArray parts = base.split("_");
	const int tail = parts.size() - 1;
	if (tail > 0 && parts[tail].is_valid_int() && parts[tail].to_int() >= 0) {
		next = parts[tail].to_int();
		parts.remove_at(tail);
		stem = String("_").join(parts);
	}

	String candidate = stem + vformat("_%d", next);
	while (frames.has_animation(candidate)) {
		next++;
		candidate = stem + vformat("_%d", next);
	}
	return candidate;
}

String sanitize_animation_name(const String &requested) {
	const String name = requested.is_empty() ? String(BASE_ANIMATION_NAME) : requested;
	return name.replace_char('/', '_').replace_char(',', ' ');
}

Rename resolve_rename(const SpriteFrames &frames, const String &requested, const StringName &current) {
	const String stem = sanitize_animation_name(requested);
	Rename result;
	result.name = stem;
	for (int suffix = 1; frames.has_animation(result.name); suffix++) {
		if (result.name == String(current)) {
			result.is_current = true;
			break;
		}
		result.name = stem + "_" + itos(suffix);
	}
	return result;
}

StringName first_animation(const SpriteFrames &frames) {
	const Vector<StringName> names = sorted_names(frames);
	return names.is_empty() ? StringName() : names[0];
}

StringName neighbor_animation(const SpriteFrames &frames, const StringName &removed) {
	const Vector<StringName> names = sorted_names(frames);
	if (names.size() < 2) {
		return StringName();
	}
	return names[0] == removed ? names[1] : names[0];
}

SpriteFrames::LoopMode next_loop_mode(SpriteFrames::LoopMode mode) {
	switch (mode) {
		case SpriteFrames::LOOP_NONE:
			return SpriteFrames::LOOP_LINEAR;
		case SpriteFrames::LOOP_LINEAR:
			return SpriteFrames::LOOP_PINGPONG;
		case SpriteFrames::LOOP_PINGPONG:
			return SpriteFrames::LOOP_NONE;
	}
	return SpriteFrames::LOOP_NONE;
}

Vector<int> clamp_selection(const Vector<int> &selection, int frame_count) {
	Vector<int> result;
	if (frame_count == 0) {
		return result;
	}

	for (const int id : selection) {
		if (id == -1) {
			continue;
		}
		// The ids ascend, so the first one past the end makes the rest redundant.
		if (id >= frame_count) {
			result.push_back(frame_count - 1);
			return result;
		}
		result.push_back(id);
	}
	return result;
}

bool can_move(const Vector<int> &selected, int frame_count, int delta) {
	if (selected.is_empty()) {
		return false;
	}
	const int edge = delta < 0 ? selected[0] : selected[selected.size() - 1];
	return edge + delta >= 0 && edge + delta < frame_count;
}

FrameMove plan_move(const Vector<int> &selected, int delta) {
	FrameMove move;
	int run_first = -1;
	for (int i = 0; i < selected.size(); i++) {
		const int from = selected[i];
		run_first = run_first == -1 ? from : run_first;
		move.steps.push_back({ from + delta, from });
		move.selection.push_back(from + delta);

		const bool run_continues = i + 1 < selected.size() && selected[i + 1] == from + 1;
		if (run_continues) {
			continue;
		}
		// The run slid by one, so the frame it slid over wraps to the other end of the run.
		if (delta < 0) {
			move.steps.push_back({ from, run_first + delta });
		} else {
			move.steps.push_back({ run_first, from + delta });
		}
		run_first = -1;
	}
	return move;
}

String frame_caption(int index, const Ref<Texture2D> &texture, float duration) {
	String caption = itos(index);
	if (texture.is_null()) {
		caption += ": " + TTR("(empty)");
	} else if (!texture->get_name().is_empty()) {
		caption += ": " + texture->get_name();
	}
	if (duration != 1.0f) {
		caption += String::utf8(" [× ") + String::num(duration, 2) + "]";
	}
	return caption;
}

Vector<String> atlas_chain(const Ref<Texture2D> &texture) {
	Vector<String> chain;
	chain.push_back(texture->get_path());
	Ref<AtlasTexture> atlas = texture;
	while (atlas.is_valid() && atlas->get_atlas().is_valid()) {
		chain.push_back(atlas->get_atlas()->get_path());
		atlas = atlas->get_atlas();
	}
	return chain;
}

String frame_tooltip(const Ref<Texture2D> &texture) {
	// A frame is often an AtlasTexture inside a scene file, so its own path says little.
	// The tooltip walks down to the image files the user is after.
	const Vector<String> chain = atlas_chain(texture);
	String tooltip = chain[0];
	String prefix = U"┖╴";
	for (int i = 1; i < chain.size(); i++) {
		tooltip += "\n" + prefix + chain[i];
		prefix = "    " + prefix;
	}
	return tooltip;
}

String source_path(const Ref<Texture2D> &texture) {
	const Vector<String> chain = atlas_chain(texture);
	return chain[chain.size() - 1];
}

} // namespace SpriteFramesRules
