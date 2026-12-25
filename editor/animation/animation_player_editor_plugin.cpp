/**************************************************************************/
/*  animation_player_editor_plugin.cpp                                    */

#include "animation_player_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/docks/inspector_dock.h"
#include "editor/editor_node.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_theme_manager.h"
#include "scene/animation/animation_tree.h"
#include "scene/resources/image_texture.h"
#include "scene/stage/stage.h"

namespace {

// Properties of the mixer that the dummy player must not take over.
bool plugin_keeps_own_value(const String &in_property) {
	return in_property == "script" || in_property == "active" || in_property == "deterministic" || in_property == "root_motion_track";
}

void plugin_copy_settings(AnimationPlayer *in_dummy, const AnimationMixer *in_mixer) {
	// A plain mixer lists exactly the stored properties that an AnimationPlayer shares with it.
	AnimationMixer *defaults = heap_new(AnimationMixer);
	List<PropertyInfo> properties;
	defaults->get_property_list(&properties);
	heap_delete(defaults);

	for (const PropertyInfo &info : properties) {
		if ((info.usage & PROPERTY_USAGE_STORAGE) && !plugin_keeps_own_value(info.name)) {
			in_dummy->set(info.name, in_mixer->get(info.name));
		}
	}
}

// The libraries are added to the property list on demand, so they are copied by hand.
void plugin_copy_libraries(AnimationPlayer *in_dummy, const AnimationMixer *in_mixer) {
	LocalVector<StringName> stale;
	in_dummy->get_animation_library_list(&stale);
	for (const StringName &library_name : stale) {
		in_dummy->remove_animation_library(library_name);
	}

	LocalVector<StringName> current;
	in_mixer->get_animation_library_list(&current);
	for (const StringName &library_name : current) {
		in_dummy->add_animation_library(library_name, in_mixer->get_animation_library(library_name));
	}
}

// The timeline and the key editor show the same position.
void plugin_show_position(SpinBox *in_frame, AnimationTrackEditor *in_keys, double in_position) {
	in_frame->set_value(in_position);
	in_keys->set_anim_pos(in_position);
}

} //namespace

AnimationPlayerEditor *AnimationPlayerEditor::singleton = nullptr;

void AnimationPlayerEditor::register_members() {
	// Needed for UndoRedo.
	ClassRegistry::bind_method(D_METHOD("_animation_player_changed"), &AnimationPlayerEditor::_animation_player_changed);
	ClassRegistry::bind_method(D_METHOD("_animation_update_key_frame"), &AnimationPlayerEditor::_animation_update_key_frame);
	ClassRegistry::bind_method(D_METHOD("_start_onion_skinning"), &AnimationPlayerEditor::_start_onion_skinning);
	ClassRegistry::bind_method(D_METHOD("_stop_onion_skinning"), &AnimationPlayerEditor::_stop_onion_skinning);

	ADD_SIGNAL(MethodInfo("animation_selected", PropertyInfo(Variant::STRING, "name")));
}

void AnimationPlayerEditor::_on_frame() {
	finishing = false;
	const bool warn_inactive = player && !is_dummy && !player->is_active();
	track_editor->show_inactive_player_warning(warn_inactive);
	_key_pending_changes();
	if (player == nullptr) {
		return;
	}
	_sync_header();

	updating = true;
	if (!player->is_playing()) {
		if (!player->is_valid()) {
			// The timeline starts over when something outside the editor stopped the player.
			frame->set_value(0);
		} else if (last_active) {
			// The frame the player stopped on is shown once more.
			plugin_show_position(frame, track_editor, player->get_current_animation_position());
		}
		stop->set_button_icon(stop_icon);
	} else {
		const StringName assigned = player->get_assigned_animation();
		const Ref<Animation> anim = player->has_animation(assigned) ? player->get_animation(assigned) : Ref<Animation>();
		if (anim.is_valid()) {
			frame->set_max((double)anim->get_length());
		}
		plugin_show_position(frame, track_editor, player->get_current_animation_position());
	}
	last_active = player->is_playing();
	updating = false;
}

void AnimationPlayerEditor::_apply_panel_style() {
	add_theme_style_override(SCENE_NAME(panel), EditorNode::get_singleton()->get_editor_theme()->get_stylebox(SCENE_NAME(panel), CACHED_NAME("Panel")));
}

void AnimationPlayerEditor::_update_playback_tooltips() {
	struct Tooltip {
		Button *button;
		const char *text;
		const char *shortcut;
	};
	const Tooltip tooltips[] = {
		{ stop, TTRC("Pause/Stop Animation"), "animation_editor/stop_animation" },
		{ play, TTRC("Play Animation from Start"), "animation_editor/play_animation_from_start" },
		{ play_from, TTRC("Play Animation"), "animation_editor/play_animation" },
		{ play_bw_from, TTRC("Play Animation Backwards"), "animation_editor/play_animation_backwards" },
		{ play_bw, TTRC("Play Animation Backwards from End"), "animation_editor/play_animation_from_end" },
	};
	for (const Tooltip &tip : tooltips) {
		tip.button->set_tooltip_text(TTR(tip.text) + " (" + ED_GET_SHORTCUT(tip.shortcut)->get_as_text() + ")");
	}
}

void AnimationPlayerEditor::_make_autoplay_reset_icon() {
	autoplay_icon = get_editor_theme_icon(CACHED_NAME("AutoPlay"));
	reset_icon = get_editor_theme_icon(CACHED_NAME("Reload"));

	// Both icons side by side, for the RESET animation when it also plays on load.
	const Ref<Image> autoplay_img = autoplay_icon->get_image();
	const Ref<Image> reset_img = reset_icon->get_image();
	const Size2 icon_size = autoplay_img->get_size();
	Ref<Image> combined = Image::create_empty(icon_size.x * 2, icon_size.y, false, autoplay_img->get_format());
	combined->blit_rect(autoplay_img, Rect2i(Point2i(), icon_size), Point2i());
	combined->blit_rect(reset_img, Rect2i(Point2i(), icon_size), Point2i(icon_size.x, 0));
	autoplay_reset_icon = ImageTexture::create_from_image(combined);
}

void AnimationPlayerEditor::_apply_theme_icons() {
	stop_icon = get_editor_theme_icon(CACHED_NAME("Stop"));
	pause_icon = get_editor_theme_icon(CACHED_NAME("Pause"));
	stop->set_button_icon(player && player->is_playing() ? pause_icon : stop_icon);

	struct ButtonIcon {
		Button *button;
		const char *icon;
	};
	const ButtonIcon button_icons[] = {
		{ autoplay, "AutoPlay" },
		{ play, "PlayStart" },
		{ play_from, "Play" },
		{ play_bw, "PlayStartBackwards" },
		{ play_bw_from, "PlayBackwards" },
		{ onion_toggle, "Onion" },
		{ onion_skinning, "GuiTabMenuHl" },
		{ pin, "Pin" },
		{ new_button, "Add" },
		{ more, "GuiTabMenuHl" },
	};
	for (const ButtonIcon &entry : button_icons) {
		entry.button->set_button_icon(get_editor_theme_icon(StringName(entry.icon)));
	}
	_make_autoplay_reset_icon();

	struct ToolIcon {
		int tool;
		const char *icon;
	};
	const ToolIcon tool_icons[] = {
		{ TOOL_NEW_ANIM, "New" },
		{ TOOL_ANIM_LIBRARY, "AnimationLibrary" },
		{ TOOL_DUPLICATE_ANIM, "Duplicate" },
		{ TOOL_RENAME_ANIM, "Rename" },
		{ TOOL_EDIT_TRANSITIONS, "Blend" },
		{ TOOL_EDIT_RESOURCE, "Edit" },
		{ TOOL_REMOVE_ANIM, "Remove" },
	};
	PopupMenu *tool_popup = tool_anim->get_popup();
	for (const ToolIcon &entry : tool_icons) {
		tool_popup->set_item_icon(tool_popup->get_item_index(entry.tool), get_editor_theme_icon(StringName(entry.icon)));
	}

	_update_animation_list_icons();
}

void AnimationPlayerEditor::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_FRAME: {
			_on_frame();
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			get_stage()->connect(CACHED_NAME("entity_removed"), member_callable(this, &AnimationPlayerEditor::_node_removed));
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			get_stage()->disconnect(CACHED_NAME("entity_removed"), member_callable(this, &AnimationPlayerEditor::_node_removed));
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			_find_player();
			_ensure_dummy_player();
			_update_board();
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED:
		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED:
		case NOTIFICATION_THEME_CHANGED: {
			_apply_theme_icons();
		} break;

		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			_update_playback_tooltips();
			if (EditorThemeManager::is_generated_theme_outdated()) {
				_apply_panel_style();
			}
		} break;

		case NOTIFICATION_START: {
			_update_playback_tooltips();
			_apply_panel_style();
			EditorNode::get_singleton()->connect("scene_changed", member_callable(this, &AnimationPlayerEditor::_find_player));
			EditorNode::get_singleton()->get_editor_selection()->connect("selection_changed", member_callable(this, &AnimationPlayerEditor::_update_board));
			_update_board();
		} break;
	}
}

void AnimationPlayerEditor::shortcut_input(const Ref<InputEvent> &in_ev) {
	RETURN_IF(in_ev.is_null());

	const Ref<InputEventKey> key = in_ev;
	if (!is_visible_in_stage() || key.is_null() || !key->is_pressed() || key->is_echo()) {
		return;
	}

	struct PlayShortcut {
		const char *shortcut;
		void (AnimationPlayerEditor::*handler)();
	};
	static const PlayShortcut play_shortcuts[] = {
		{ "animation_editor/stop_animation", &AnimationPlayerEditor::_stop_pressed },
		{ "animation_editor/play_animation", &AnimationPlayerEditor::_play_from_pressed },
		{ "animation_editor/play_animation_backwards", &AnimationPlayerEditor::_play_bw_from_pressed },
		{ "animation_editor/play_animation_from_start", &AnimationPlayerEditor::_play_pressed },
		{ "animation_editor/play_animation_from_end", &AnimationPlayerEditor::_play_bw_pressed },
	};
	for (const PlayShortcut &entry : play_shortcuts) {
		if (ED_IS_SHORTCUT(entry.shortcut, in_ev)) {
			(this->*entry.handler)();
			accept_event();
			return;
		}
	}

	if (ED_IS_SHORTCUT("animation_editor/go_to_next_keyframe", in_ev)) {
		go_to_nearest_keyframe(false);
		accept_event();
	} else if (ED_IS_SHORTCUT("animation_editor/go_to_previous_keyframe", in_ev)) {
		go_to_nearest_keyframe(true);
		accept_event();
	} else if (!tool_anim->is_disabled() && tool_anim->get_popup()->activate_item_by_event(in_ev, false)) {
		// The tool menu sits under More, where its own shortcuts do not reach.
		accept_event();
	}
}

void AnimationPlayerEditorPlugin::_notification(int in_what) {
	if (in_what != NOTIFICATION_START) {
		return;
	}

	AnimationTrackEditor *track_editor = anim_editor->get_track_editor();
	Entity3DEditor::get_singleton()->connect(CACHED_NAME("transform_3d_key_request"), member_callable(this, &AnimationPlayerEditorPlugin::_transform_3d_key_request));
	InspectorDock::get_inspector_singleton()->connect(CACHED_NAME("property_keyed"), member_callable(this, &AnimationPlayerEditorPlugin::_property_keyed));
	InspectorDock::get_inspector_singleton()->connect(CACHED_NAME("property_user_edited"), member_callable(anim_editor, &AnimationPlayerEditor::note_inspector_edit));
	track_editor->connect(CACHED_NAME("keying_changed"), member_callable(this, &AnimationPlayerEditorPlugin::_update_keying));
	InspectorDock::get_inspector_singleton()->connect(CACHED_NAME("edited_object_changed"), member_callable(track_editor, &AnimationTrackEditor::update_keying));
	set_force_draw_over_forwarding_enabled();
}

void AnimationPlayerEditorPlugin::_property_keyed(const String &in_keyed, const Variant &in_value, bool in_advance) {
	AnimationTrackEditor *track_editor = anim_editor->get_track_editor();
	if (!track_editor || !track_editor->has_keying()) {
		return;
	}
	track_editor->_clear_selection();
	track_editor->insert_value_key(in_keyed, in_advance);
}

void AnimationPlayerEditorPlugin::_transform_3d_key_request(Object *sp, const String &in_sub, const Transform3D &in_key) {
	AnimationTrackEditor *track_editor = anim_editor->get_track_editor();
	Entity3D *entity = Object::cast_to<Entity3D>(sp);
	if (!track_editor->has_keying() || !entity) {
		return;
	}
	track_editor->insert_transform_3d_key(entity, in_sub, Animation::TYPE_POSITION_3D, in_key.origin);
	track_editor->insert_transform_3d_key(entity, in_sub, Animation::TYPE_ROTATION_3D, in_key.basis.get_rotation_quaternion());
	track_editor->insert_transform_3d_key(entity, in_sub, Animation::TYPE_SCALE_3D, in_key.basis.get_scale());
}

void AnimationPlayerEditorPlugin::_update_keying() {
	InspectorDock::get_inspector_singleton()->set_keying(anim_editor->get_track_editor()->has_keying());
}

void AnimationPlayerEditorPlugin::edit(Object *in_object) {
	const bool pinned = player && anim_editor && anim_editor->is_pinned();
	if (pinned) {
		return;
	}

	player = nullptr;
	if (!in_object) {
		return;
	}
	last_mixer = in_object->get_instance_id();

	AnimationMixer *source = Object::cast_to<AnimationMixer>(in_object);
	const bool needs_dummy = !in_object->is_class("AnimationPlayer");
	if (needs_dummy) {
		// A mixer that is no player is edited through a dummy player, and the library editor gets the mixer.
		_update_dummy_player(source);

		const Callable on_update = member_callable(this, &AnimationPlayerEditorPlugin::_update_dummy_player);
		for (const char *signal_name : { "mixer_updated", "animation_libraries_updated" }) {
			if (!source->is_connected(StringName(signal_name), on_update)) {
				source->connect(StringName(signal_name), on_update.bind(source), CONNECT_DEFERRED);
			}
		}
	} else {
		_clear_dummy_player();
		player = Object::cast_to<AnimationPlayer>(in_object);
	}
	// The dummy is not made when the mixer has no parent to hold it.
	if (player) {
		player->set_dummy(needs_dummy);
	}

	anim_editor->edit(source, player, needs_dummy);
}

void AnimationPlayerEditorPlugin::_clear_dummy_player() {
	if (!dummy_player) {
		return;
	}

	Entity *parent = dummy_player->get_parent();
	if (parent) {
		member_callable(parent, &Entity::remove_child).call_deferred(dummy_player);
	}
	dummy_player->queue_destroy();
	dummy_player = nullptr;
}

void AnimationPlayerEditorPlugin::_update_dummy_player(AnimationMixer *in_mixer) {
	// A mixer that is no longer edited stops feeding the dummy.
	const Callable on_mixer_updated = member_callable(this, &AnimationPlayerEditorPlugin::_update_dummy_player);
	if (in_mixer->get_instance_id() != last_mixer && in_mixer->is_connected(CACHED_NAME("mixer_updated"), on_mixer_updated)) {
		in_mixer->disconnect(CACHED_NAME("mixer_updated"), on_mixer_updated);
		return;
	}

	if (!dummy_player) {
		Entity *parent = in_mixer->get_parent();
		RETURN_IF_NULL(parent);
		dummy_player = heap_new(AnimationPlayer);
		// The editor turns it on when it becomes visible.
		dummy_player->set_active(false);
		parent->add_child(dummy_player);
	}
	player = dummy_player;

	plugin_copy_settings(dummy_player, in_mixer);
	plugin_copy_libraries(dummy_player, in_mixer);

	if (anim_editor) {
		anim_editor->_update_player();
	}
}

bool AnimationPlayerEditorPlugin::handles(Object *in_object) const {
	return in_object->is_class("AnimationPlayer") || in_object->is_class("AnimationTree") || in_object->is_class("AnimationMixer");
}

void AnimationPlayerEditorPlugin::make_visible(bool in_visible) {
	if (!in_visible) {
		return;
	}
	anim_editor->make_visible();
	anim_editor->set_frame_enabled(true);
	anim_editor->ensure_visibility();
}

AnimationPlayerEditorPlugin::AnimationPlayerEditorPlugin() {
	anim_editor = heap_new(AnimationPlayerEditor(this));
	EditorDockManager::get_singleton()->add_dock(anim_editor);
}

AnimationPlayerEditorPlugin::~AnimationPlayerEditorPlugin() = default;

// AnimationTrackKeyEditEditorPlugin

bool EditorInspectorPluginAnimationTrackKeyEdit::can_handle(Object *in_object) {
	return Object::cast_to<AnimationTrackKeyEdit>(in_object) != nullptr;
}

void EditorInspectorPluginAnimationTrackKeyEdit::parse_begin(Object *in_object) {
	AnimationTrackKeyEdit *key_edit = Object::cast_to<AnimationTrackKeyEdit>(in_object);
	RETURN_IF_NULL(key_edit);

	atk_editor = heap_new(AnimationTrackKeyEditEditor(key_edit->animation, key_edit->track, key_edit->key_ofs, key_edit->use_fps));
	add_custom_control(atk_editor);
}

AnimationTrackKeyEditEditorPlugin::AnimationTrackKeyEditEditorPlugin() {
	atk_plugin = heap_new(EditorInspectorPluginAnimationTrackKeyEdit);
	EditorInspector::add_inspector_plugin(atk_plugin);
}

bool AnimationTrackKeyEditEditorPlugin::handles(Object *in_object) const {
	return in_object->is_class("AnimationTrackKeyEdit");
}

bool EditorInspectorPluginAnimationMarkerKeyEdit::can_handle(Object *in_object) {
	return Object::cast_to<AnimationMarkerKeyEdit>(in_object) != nullptr;
}

void EditorInspectorPluginAnimationMarkerKeyEdit::parse_begin(Object *in_object) {
	AnimationMarkerKeyEdit *key_edit = Object::cast_to<AnimationMarkerKeyEdit>(in_object);
	RETURN_IF_NULL(key_edit);

	amk_editor = heap_new(AnimationMarkerKeyEditEditor(key_edit->animation, key_edit->marker_name, key_edit->use_fps));
	add_custom_control(amk_editor);
}

AnimationMarkerKeyEditEditorPlugin::AnimationMarkerKeyEditEditorPlugin() {
	amk_plugin = heap_new(EditorInspectorPluginAnimationMarkerKeyEdit);
	EditorInspector::add_inspector_plugin(amk_plugin);
}

bool AnimationMarkerKeyEditEditorPlugin::handles(Object *in_object) const {
	return in_object->is_class("AnimationMarkerKeyEdit");
}
