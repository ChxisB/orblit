/**************************************************************************/
/*  sprite_frames_editor_library.cpp                                      */

#include "core/object/callable_mp.h"
#include "editor/scene/sprite_frames_editor_plugin.h"
#include "editor/scene/sprite_frames_editor_rules.h"

void SpriteFramesEditor::_update_library(bool in_skip_selector) {
	if (!in_skip_selector) {
		animations_dirty = true;
	}
	if (pending_update) {
		return;
	}
	// Several edits in one frame share a single rebuild.
	pending_update = true;
	member_callable(this, &SpriteFramesEditor::_update_library_impl).call_deferred();
}

void SpriteFramesEditor::_update_library_impl() {
	pending_update = false;
	if (frames.is_null()) {
		return;
	}

	updating = true;
	frame_tools.duration->set_value_no_signal(1.0);

	if (animations_dirty) {
		animations_dirty = false;
		if (!_rebuild_animation_list()) {
			updating = false;
			return;
		}
	}
	_sync_autoplay_button();

	frame_tools.list->clear();
	if (frames->has_animation(edited_anim)) {
		_rebuild_frame_list();
	}
	updating = false;
}

bool SpriteFramesEditor::_rebuild_animation_list() {
	anim_tools.list->clear();
	TreeItem *root = anim_tools.list->create_item();

	List<StringName> names;
	frames->get_animation_list(&names);
	names.sort_custom<StringName::AlphCompare>();
	if (names.is_empty()) {
		missing_anim_label->show();
		anim_frames_vb->hide();
		return false;
	}
	missing_anim_label->hide();
	anim_frames_vb->show();

	const bool filtering = !anim_tools.search->get_text().is_empty();
	const String needle = anim_tools.search->get_text().to_lower();
	const String autoplay_name = animated_sprite ? String(animated_sprite->call("get_autoplay")) : String();

	TreeItem *current = nullptr;
	for (const StringName &entry : names) {
		const String name = entry;
		if (filtering && !name.to_lower().contains(needle)) {
			continue;
		}

		TreeItem *item = anim_tools.list->create_item(root);
		item->set_metadata(0, name);
		item->set_text(0, name);
		item->set_editable(0, true);
		if (animated_sprite && name == autoplay_name) {
			item->set_icon(0, autoplay_icon);
		}
		if (entry == edited_anim) {
			item->select(0);
			current = item;
		}
	}
	if (current) {
		anim_tools.list->scroll_to_item(current);
	}
	return true;
}

void SpriteFramesEditor::_sync_autoplay_button() {
	if (!animated_sprite) {
		return;
	}
	const String autoplay_name = animated_sprite->call("get_autoplay");
	playback.autoplay->set_pressed_no_signal(!autoplay_name.is_empty() && String(edited_anim) == autoplay_name);
}

void SpriteFramesEditor::_rebuild_frame_list() {
	const int count = frames->get_frame_count(edited_anim);
	selection = SpriteFramesRules::clamp_selection(selection, count);
	if (selection.is_empty() && count > 0) {
		selection.push_back(0);
	}

	// The captions of empty frames are also refreshed in `_retranslate()`, which has to match what is written here.
	bool is_first_selected = true;
	for (int i = 0; i < count; i++) {
		const Ref<Texture2D> texture = frames->get_frame_texture(edited_anim, i);
		const float duration = frames->get_frame_duration(edited_anim, i);
		const Ref<Texture2D> icon = texture.is_null() ? empty_icon : texture;

		frame_tools.list->add_item(SpriteFramesRules::frame_caption(i, texture, duration), icon);
		frame_tools.list->set_item_tooltip(-1, SpriteFramesRules::frame_tooltip(icon));
		if (!selection.has(i)) {
			continue;
		}
		frame_tools.list->select(frame_tools.list->get_item_count() - 1, is_first_selected);
		if (is_first_selected) {
			frame_tools.duration->set_value_no_signal(duration);
		}
		is_first_selected = false;
	}

	anim_tools.speed->set_value_no_signal(frames->get_animation_speed(edited_anim));
	_update_anim_loop_button();
}

void SpriteFramesEditor::_animation_selected() {
	if (updating) {
		return;
	}

	TreeItem *item = anim_tools.list->get_selected();
	RETURN_IF_NULL(item);
	edited_anim = item->get_text(0);

	if (animated_sprite) {
		sprite_node_updating = true;
		animated_sprite->call("set_animation", edited_anim);
		sprite_node_updating = false;
	}
	_update_library(true);
}

void SpriteFramesEditor::_select_animation(const String &in_name_arg, bool in_update_node) {
	if (frames.is_null() || !frames->has_animation(in_name_arg)) {
		return;
	}
	edited_anim = in_name_arg;

	if (animated_sprite && in_update_node) {
		animated_sprite->call("set_animation", edited_anim);
	}
	_update_library();
}

void SpriteFramesEditor::_sync_animation() {
	if (!animated_sprite || sprite_node_updating) {
		return;
	}
	_select_animation(animated_sprite->call("get_animation"), false);
	_update_stop_icon();
}

void SpriteFramesEditor::_update_anim_loop_button() {
	if (frames.is_null()) {
		anim_tools.loop->set_button_icon(get_editor_theme_icon(CACHED_NAME("Loop")));
		return;
	}

	const SpriteFrames::LoopMode mode = frames->get_animation_loop_mode(edited_anim);
	anim_tools.loop->set_pressed_no_signal(mode != SpriteFrames::LOOP_NONE);
	anim_tools.loop->set_button_icon(get_editor_theme_icon(mode == SpriteFrames::LOOP_PINGPONG ? CACHED_NAME("PingPongLoop") : CACHED_NAME("Loop")));
}

void SpriteFramesEditor::_update_stop_icon() {
	const bool is_playing = animated_sprite && bool(animated_sprite->call("is_playing"));
	playback.stop->set_button_icon(is_playing ? pause_icon : stop_icon);
}
