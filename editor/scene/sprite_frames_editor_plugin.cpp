/**************************************************************************/
/*  sprite_frames_editor_plugin.cpp                                       */

#include "sprite_frames_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/scene/sprite_frames_editor_rules.h"
#include "editor/themes/editor_scale.h"
#include "scene/planar/animated_sprite_planar.h"
#include "scene/spatial/sprite_spatial.h"
#include "scene/stage/stage.h"

void SpriteFramesEditor::register_members() {
	ClassRegistry::bind_method(D_METHOD("_update_library", "skipsel"), &SpriteFramesEditor::_update_library, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("_select_animation", "name", "update_node"), &SpriteFramesEditor::_select_animation, DEFVAL(true));
}

void SpriteFramesEditor::_refresh_theme() {
	autoplay_icon = get_editor_theme_icon(CACHED_NAME("AutoPlay"));
	stop_icon = get_editor_theme_icon(CACHED_NAME("Stop"));
	pause_icon = get_editor_theme_icon(CACHED_NAME("Pause"));
	_update_stop_icon();
	_update_anim_loop_button();

	const struct {
		Button *button;
		const char *icon;
	} icons[] = {
		{ playback.autoplay, "AutoPlay" },
		{ playback.play, "PlayStart" },
		{ playback.play_from, "Play" },
		{ playback.play_bw, "PlayStartBackwards" },
		{ playback.play_bw_from, "PlayBackwards" },
		{ frame_tools.load, "Load" },
		{ frame_tools.load_sheet, "SpriteSheet" },
		{ frame_tools.copy, "ActionCopy" },
		{ frame_tools.paste, "ActionPaste" },
		{ frame_tools.empty_before, "InsertBefore" },
		{ frame_tools.empty_after, "InsertAfter" },
		{ frame_tools.move_up, "MoveLeft" },
		{ frame_tools.move_down, "MoveRight" },
		{ frame_tools.remove, "Remove" },
		{ frame_tools.zoom_out, "ZoomLess" },
		{ frame_tools.zoom_reset, "ZoomReset" },
		{ frame_tools.zoom_in, "ZoomMore" },
		{ anim_tools.add, "New" },
		{ anim_tools.duplicate, "Duplicate" },
		{ anim_tools.cut, "ActionCut" },
		{ anim_tools.copy, "ActionCopy" },
		{ anim_tools.paste, "ActionPaste" },
		{ anim_tools.remove, "Remove" },
		{ sheet.zoom_out, "ZoomLess" },
		{ sheet.zoom_in, "ZoomMore" },
		{ sheet.zoom_fit, "DistractionFree" },
	};
	for (const auto &entry : icons) {
		entry.button->set_button_icon(get_editor_theme_icon(entry.icon));
	}

	anim_tools.search->set_right_icon(get_editor_theme_icon(CACHED_NAME("Search")));
	sheet.scroll->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(SCENE_NAME(panel), CACHED_NAME("Tree")));
	_update_show_settings();
}

void SpriteFramesEditor::_retranslate() {
	_update_show_settings();
	anim_tools.speed->set_format("%s FPS");
	if (frames.is_null()) {
		return;
	}

	// Only the captions of empty frames hold translated text. Other captions are rebuilt by `_rebuild_frame_list()`.
	for (int i = 0; i < frames->get_frame_count(edited_anim); i++) {
		if (frames->get_frame_texture(edited_anim, i).is_null()) {
			frame_tools.list->set_item_text(i, SpriteFramesRules::frame_caption(i, Ref<Texture2D>(), frames->get_frame_duration(edited_anim, i)));
		}
	}
}

void SpriteFramesEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			get_stage()->connect("entity_removed", member_callable(this, &SpriteFramesEditor::_node_removed));
			_refresh_theme();
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			_refresh_theme();
		} break;

		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED: {
			_update_show_settings();
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED: {
			_retranslate();
		} break;

		case NOTIFICATION_START: {
			add_theme_constant_override("autohide", 1); // Fixes the dragger always showing up.
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			get_stage()->disconnect("entity_removed", member_callable(this, &SpriteFramesEditor::_node_removed));
		} break;
	}
}

void SpriteFramesEditor::_node_removed(Entity *in_node_arg) {
	if (animated_sprite && animated_sprite == in_node_arg) {
		_remove_sprite_node();
	}
}

void SpriteFramesEditor::_apply_read_only() {
	Button *const buttons[] = {
		anim_tools.add, anim_tools.duplicate, anim_tools.cut, anim_tools.copy, anim_tools.paste, anim_tools.remove, anim_tools.loop,
		frame_tools.load, frame_tools.load_sheet, frame_tools.copy, frame_tools.paste,
		frame_tools.empty_before, frame_tools.empty_after, frame_tools.move_up, frame_tools.move_down, frame_tools.remove
	};
	for (Button *button : buttons) {
		button->set_disabled(read_only);
	}
	anim_tools.speed->set_editable(!read_only);
}

void SpriteFramesEditor::edit(Ref<SpriteFrames> in_frames) {
	_update_stop_icon();

	if (in_frames.is_null()) {
		frames.unref();
		_remove_sprite_node();
		close();
		return;
	}

	frames = in_frames;
	read_only = EditorNode::get_singleton()->is_resource_read_only(in_frames);
	if (!in_frames->has_animation(edited_anim)) {
		edited_anim = SpriteFramesRules::first_animation(*in_frames.ptr());
	}

	_update_library();
	// A new resource starts without a sheet texture and with the default thumbnail zoom.
	sheet.preview->set_texture(Ref<Texture2D>());
	_zoom_reset();
	_apply_read_only();

	_fetch_sprite_node(); // The node is matched against the frames, so they must be set first.
}

Ref<SpriteFrames> SpriteFramesEditor::get_sprite_frames() const {
	return frames;
}

Ref<ClipboardAnimation> ClipboardAnimation::from_sprite_frames(const Ref<SpriteFrames> &in_frames, const String &in_anim) {
	Ref<ClipboardAnimation> copy;
	copy.instantiate();
	copy->name = in_anim;
	copy->speed = in_frames->get_animation_speed(in_anim);
	copy->loop = in_frames->get_animation_loop_mode(in_anim);
	for (int i = 0; i < in_frames->get_frame_count(in_anim); ++i) {
		copy->frames.push_back({ in_frames->get_frame_texture(in_anim, i), in_frames->get_frame_duration(in_anim, i) });
	}
	return copy;
}

void SpriteFramesEditorPlugin::edit(Object *in_object) {
	Ref<SpriteFrames> shown;
	if (AnimatedSprite2D *planar = Object::cast_to<AnimatedSprite2D>(in_object)) {
		shown = planar->get_sprite_frames();
	} else if (AnimatedSprite3D *spatial = Object::cast_to<AnimatedSprite3D>(in_object)) {
		shown = spatial->get_sprite_frames();
	} else {
		shown = in_object;
	}
	frames_editor->edit(shown);
}

bool SpriteFramesEditorPlugin::handles(Object *in_object) const {
	AnimatedSprite2D *planar = Object::cast_to<AnimatedSprite2D>(in_object);
	if (planar && *planar->get_sprite_frames()) {
		return true;
	}
	AnimatedSprite3D *spatial = Object::cast_to<AnimatedSprite3D>(in_object);
	if (spatial && *spatial->get_sprite_frames()) {
		return true;
	}
	// A bare resource is taken only when the editor is idle or already shows that resource.
	SpriteFrames *resource = Object::cast_to<SpriteFrames>(in_object);
	return resource && (frames_editor->get_sprite_frames().is_null() || frames_editor->get_sprite_frames() == resource);
}

void SpriteFramesEditorPlugin::make_visible(bool in_visible) {
	if (in_visible) {
		frames_editor->make_visible();
	} else {
		frames_editor->close();
	}
}

SpriteFramesEditorPlugin::SpriteFramesEditorPlugin() {
	frames_editor = heap_new(SpriteFramesEditor);
	frames_editor->set_custom_minimum_size(Size2(0, 300) * EDSCALE);
	EditorDockManager::get_singleton()->add_dock(frames_editor);
	frames_editor->close();
}
