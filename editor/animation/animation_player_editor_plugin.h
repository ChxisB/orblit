/**************************************************************************/
/*  animation_player_editor_plugin.h                                      */

#pragma once

#include "core/containers/pair.h"
#include "core/containers/vector.h"
#include "editor/animation/animation_library_editor.h"
#include "editor/animation/animation_player_rules.h"
#include "editor/animation/animation_track_editor.h"
#include "editor/docks/editor_dock.h"
#include "editor/plugins/editor_plugin.h"
#include "scene/animation/animation_player.h"
#include "scene/resources/material.h"
#include "scene/ui/check_button.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/popup.h"
#include "scene/ui/spin_box.h"
#include "scene/ui/tree.h"

class AnimationPlayerEditorPlugin;
class EditorEmptyState;
class EditorUndoRedoManager;
class HBoxContainer;
class ImageTexture;
class Label;
class VBoxContainer;

class AnimationPlayerEditor : public EditorDock {
	ORBLIT_CLASS(AnimationPlayerEditor, EditorDock);

	friend AnimationPlayerEditorPlugin;

	// Ids of the entries in the animation tool menu. They are looked up by id, so the order is free.
	enum {
		TOOL_EDIT_RESOURCE,
		TOOL_EDIT_TRANSITIONS,
		TOOL_REMOVE_ANIM,
		TOOL_RENAME_ANIM,
		TOOL_DUPLICATE_ANIM,
		TOOL_ANIM_LIBRARY,
		TOOL_NEW_ANIM
	};

	// Ids of the entries in the onion skinning menu. The step entries must stay in a row,
	// because the step count is read from the distance to the first one.
	enum {
		ONION_SKINNING_INCLUDE_GIZMOS,
		ONION_SKINNING_FORCE_WHITE_MODULATE,
		ONION_SKINNING_DIFFERENCES_ONLY,
		ONION_SKINNING_1_STEP,
		ONION_SKINNING_2_STEPS,
		ONION_SKINNING_3_STEPS,
		ONION_SKINNING_LAST_STEPS_OPTION = ONION_SKINNING_3_STEPS,
		ONION_SKINNING_FUTURE,
		ONION_SKINNING_PAST,
		ONION_SKINNING_ENABLE,
	};

	// What the animation list of the player looked like when it was filled.
	struct ListScan {
		bool no_anims_found = true;
		bool all_readonly = false;
		bool global_readonly = false;
		int reset_index = -1;
		int active_idx = -1;
	};

	// What is edited.
	AnimationPlayerEditorPlugin *plugin = nullptr;
	AnimationMixer *original_node = nullptr; // For pinned mark in Stage.
	bool is_dummy = false;
	AnimationPlayer *player = nullptr; // For AnimationPlayerEditor, could be dummy.
	ObjectID cached_root_node_id;
	AnimationLibraryEditor *library_editor = nullptr;
	AnimationTrackEditor *track_editor = nullptr;
	static AnimationPlayerEditor *singleton;

	// Toolbar.
	Button *play_bw_from = nullptr;
	Button *play_bw = nullptr;
	Button *play_from = nullptr;
	Button *play = nullptr;
	Button *stop = nullptr;
	SpinBox *frame = nullptr;
	LineEdit *scale = nullptr;
	MenuButton *tool_anim = nullptr;
	OptionButton *animation = nullptr;
	Button *autoplay = nullptr;
	Button *pin = nullptr;
	MenuButton *onion_skinning = nullptr;
	Button *onion_toggle = nullptr;
	Button *new_button = nullptr;
	CheckButton *loop = nullptr;
	Button *record = nullptr;
	Button *more = nullptr;
	PopupPanel *more_popup = nullptr;
	HBoxContainer *empty_header = nullptr;
	HBoxContainer *filled_header = nullptr;
	Label *selection_note = nullptr;

	// What shows while there is nothing on the timeline.
	EditorEmptyState *empty_state = nullptr;
	Button *empty_record = nullptr;
	Control *starter_row = nullptr;
	LocalVector<Button *> starter_buttons;

	// While recording, what changed waits here until the mouse lets go.
	bool recording = false;
	Vector<Pair<ObjectID, String>> pending_changes;

	// Icons that follow the theme.
	Ref<ImageTexture> autoplay_reset_icon;
	Ref<Texture2D> reset_icon;
	Ref<Texture2D> autoplay_icon;
	Ref<Texture2D> pause_icon;
	Ref<Texture2D> stop_icon;

	// Dialogs.
	EditorFileDialog *file = nullptr;
	ConfirmationDialog *delete_dialog = nullptr;
	ConfirmationDialog *name_dialog = nullptr;
	AcceptDialog *error_dialog = nullptr;
	Label *name_title = nullptr;
	LineEdit *name = nullptr;
	OptionButton *library = nullptr;
	int name_dialog_op = TOOL_NEW_ANIM;

	// The dialog for blend times and the next animation of the queue.
	struct BlendEditor {
		OptionButton *next = nullptr;
		Tree *tree = nullptr;
		AcceptDialog *dialog = nullptr;
	} blend_editor;

	// State between frames.
	float timeline_position = 0;
	bool last_active = false;
	bool finishing = false;
	bool updating_blends = false;
	bool updating = false;

	// Onion skinning.
	struct {
		// Settings.
		bool enabled = false;
		uint32_t steps = 1;
		bool past = true;
		bool future = false;
		bool include_gizmos = false;
		bool force_white_modulate = false;
		bool differences_only = false;

		uint32_t get_capture_count() const {
			// 'Differences only' needs a capture of the present.
			return AnimationPlayerRules::get_capture_count(past, future, steps, differences_only);
		}

		// Rendering.
		int can_overlay = 0;
		int64_t last_frame = 0;
		Size2 capture_size;
		LocalVector<bool> captures_valid;
		LocalVector<RID> captures;
		struct {
			Ref<Shader> shader;
			Ref<ShaderMaterial> material;
			RID canvas_item;
			RID canvas;
		} capture;

		// Cross-call state.
		struct {
			Dictionary spatial_edit_state;
			Dictionary canvas_edit_state;
			Rect2 screen_rect;
			Ref<AnimatedValuesBackup> anim_values_backup;
			double anim_player_position = 0.0;
		} temp;
	} onion;

	// Building the dock.
	void _build_dock_properties();
	void _build_header(HBoxContainer *in_row);
	void _build_filled_header(HBoxContainer *in_row);
	void _build_animation_picker(HBoxContainer *in_row);
	void _build_tool_menu();
	void _build_more_popup();
	void _build_empty_state();
	void _build_starter_row();
	void _build_onion_row(HBoxContainer *in_row);
	void _build_name_dialog();
	void _build_blend_editor();
	void _connect_controls(VBoxContainer *in_column);
	void _build_onion_capture();
	void _register_shortcuts();

	// Notifications.
	void _on_frame();
	void _apply_theme_icons();
	void _make_autoplay_reset_icon();
	void _set_tool_disabled(int in_tool, bool in_disabled);
	void _update_playback_tooltips();
	void _apply_panel_style();

	// Playback.
	void _play_from_start(bool in_backwards);
	void _play_from_position(bool in_backwards);
	void _play_selected(const String &in_name, bool in_backwards);
	void _play_bw_from_pressed();
	void _play_bw_pressed();
	void _play_from_pressed();
	void _play_pressed();
	void _stop_pressed();
	void _autoplay_pressed();
	void _scale_changed(const String &in_scale);
	void _seek_value_changed(float in_value, bool in_timeline_only = false);
	void _animation_key_editor_seek(float in_pos_arg, bool in_timeline_only = false, bool in_update_position_only = false);
	void _animation_key_editor_anim_len_changed(float in_len_arg);
	void _animation_update_key_frame();
	void _animation_finished(const String &in_name_arg);
	void _update_animation();
	[[nodiscard]] String _get_current() const;
	[[nodiscard]] float _get_editor_step() const;
	[[nodiscard]] bool _validate_tracks(const Ref<Animation> in_anim);

	// Choosing and changing animations.
	void _animation_selected(int in_which);
	void _select_anim_by_name(const String &in_anim);
	void _attach_animation(const Ref<Animation> &in_anim);
	void _animation_tool_menu(int in_option);
	void _animation_edit();
	void _animation_resource_edit();
	void _animation_new();
	void _animation_rename();
	void _animation_duplicate();
	void _animation_remove();
	void _animation_remove_confirmed();
	[[nodiscard]] Ref<Animation> _animation_clone(const Ref<Animation> in_anim);

	// The name dialog and what it commits.
	void _open_name_dialog(int in_op, const String &in_title, const String &in_label, const String &in_text);
	void _animation_name_edited();
	[[nodiscard]] String _get_dialog_prefix() const;
	[[nodiscard]] bool _is_same_rename(const String &in_new_name) const;
	void _show_name_error(const String &in_text);
	void _record_player_changed(EditorUndoRedoManager *in_history);
	bool _commit_rename(const String &in_new_name);
	void _commit_new(const String &in_new_name);
	void _commit_duplicate(const String &in_new_name);
	void _select_after_edit(const String &in_path);
	[[nodiscard]] StringName _get_selected_library() const;
	void _update_name_dialog_library_dropdown();

	// Blend times.
	void _blend_editor_next_changed(const int in_idx_arg);
	void _edit_animation_blend();
	void _update_animation_blend();
	void _blend_edited();

	// Following the player.
	void _restore_player(const Dictionary &in_state);
	void _watch_player(AnimationPlayer *in_player);
	void _unwatch_player(AnimationPlayer *in_player);
	void _list_changed();
	void _current_animation_changed(const StringName &in_name_arg);
	void _animation_player_changed(Object *in_pl);
	void _animation_libraries_updated();
	void _update_player();
	void _fill_animation_list(ListScan &out_scan);
	void _pick_listed_animation(const ListScan &in_scan);
	void _show_picked_animation();
	void _set_controls_disabled(bool in_disabled);
	void _update_animation_list_icons();
	void _ensure_dummy_player();
	void _pin_pressed();

	// The board: what the header and the body show.
	void _update_board();
	void _describe_empty_state(const Entity *in_target);
	void _sync_header();
	void _show_more();
	void _loop_toggled(bool in_loop);
	[[nodiscard]] bool _can_add_animation() const;

	// Recording and starters.
	void _set_recording(bool in_recording);
	void _record_toggled(bool in_pressed);
	void _start_recording();
	void _take_a_player();
	[[nodiscard]] String _find_recordable_animation() const;
	void _add_starter(int in_starter);
	void _add_animation(const Ref<Animation> &in_anim, const Ref<Animation> &in_reset);
	void _add_new_player(const Ref<Animation> &in_anim, const Ref<Animation> &in_reset);
	void _commit_added(const String &in_library, const Ref<Animation> &in_anim, const Ref<Animation> &in_reset);
	[[nodiscard]] Entity *_get_track_root() const;
	void _key_pending_changes();

	// Onion skinning.
	void _onion_skinning_menu(int in_option);
	void _toggle_onion_option(bool &io_option, int in_option);
	void _editor_visibility_changed();
	void _free_onion_layers();
	void _allocate_onion_layers();
	void _ensure_onion_layers();
	bool _are_onion_layers_valid();
	void _set_onion_overlay(bool in_enabled);
	void _prepare_onion_layers_1();
	void _prepare_onion_layers_2_prolog();
	void _prepare_onion_layers_2_step_prepare(int in_step_offset, uint32_t in_capture_idx);
	void _prepare_onion_layers_2_step_capture(int in_step_offset, uint32_t in_capture_idx);
	void _prepare_onion_layers_2_epilog();
	void _next_onion_step(int in_step_offset, uint32_t in_capture_idx);
	void _start_onion_skinning();
	void _stop_onion_skinning();
	void _hide_editor_clutter();
	void _restore_editor_clutter();

	virtual void shortcut_input(const Ref<InputEvent> &in_ev) override;

	~AnimationPlayerEditor();

protected:
	void _notification(int in_what);
	void _node_removed(Entity *in_node_arg);
	void _find_player();
	static void register_members();

public:
	static AnimationPlayerEditor *get_singleton() { return singleton; }

	AnimationPlayer *get_player() const;
	AnimationMixer *get_editing_node() const;
	AnimationMixer *fetch_mixer_for_library() const;
	Entity *get_cached_root_node() const;
	AnimationTrackEditor *get_track_editor() { return track_editor; }

	bool is_pinned() const { return pin->is_pressed(); }
	void unpin() {
		pin->set_pressed(false);
		_pin_pressed();
	}
	Dictionary get_state() const;
	void set_state(const Dictionary &in_state_arg);
	void clear();

	void ensure_visibility();
	void go_to_nearest_keyframe(bool in_backward);

	void edit(AnimationMixer *in_node_arg, AnimationPlayer *in_player, bool in_is_dummy);
	void forward_force_draw_over_viewport(Control *in_overlay);

	// Recording: the views and the inspector say what the user changed.
	[[nodiscard]] bool is_recording() const { return recording; }
	void note_change(Entity *in_node, const String &in_property);
	void note_inspector_edit(const String &in_property);

	AnimationPlayerEditor(AnimationPlayerEditorPlugin *in_plugin);
};

class AnimationPlayerEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(AnimationPlayerEditorPlugin, EditorPlugin);

	friend AnimationPlayerEditor;

	ObjectID last_mixer;
	AnimationPlayer *dummy_player = nullptr;
	AnimationPlayer *player = nullptr;
	AnimationPlayerEditor *anim_editor = nullptr;

	void _update_dummy_player(AnimationMixer *in_mixer);
	void _clear_dummy_player();

protected:
	void _notification(int in_what);

	void _property_keyed(const String &in_keyed, const Variant &in_value, bool in_advance);
	void _transform_3d_key_request(Object *sp, const String &in_sub, const Transform3D &in_key);
	void _update_keying();

public:
	virtual Dictionary get_state() const override { return anim_editor->get_state(); }
	virtual void set_state(const Dictionary &in_state_arg) override { anim_editor->set_state(in_state_arg); }
	virtual void clear() override { anim_editor->clear(); }

	virtual String get_plugin_name() const override { return "Anim"; }
	virtual void edit(Object *in_object) override;
	virtual bool handles(Object *in_object) const override;
	virtual void make_visible(bool in_visible) override;

	virtual void forward_canvas_force_draw_over_viewport(Control *in_overlay) override { anim_editor->forward_force_draw_over_viewport(in_overlay); }
	virtual void forward_3d_force_draw_over_viewport(Control *in_overlay) override { anim_editor->forward_force_draw_over_viewport(in_overlay); }

	AnimationPlayerEditorPlugin();
	~AnimationPlayerEditorPlugin();
};

// Inspector pages for the keys of a track.

class EditorInspectorPluginAnimationTrackKeyEdit : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorPluginAnimationTrackKeyEdit, EditorInspectorPlugin);

	AnimationTrackKeyEditEditor *atk_editor = nullptr;

public:
	virtual void parse_begin(Object *in_object) override;
	virtual bool can_handle(Object *in_object) override;
};

class AnimationTrackKeyEditEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(AnimationTrackKeyEditEditorPlugin, EditorPlugin);

	Ref<EditorInspectorPluginAnimationTrackKeyEdit> atk_plugin;

public:
	AnimationTrackKeyEditEditorPlugin();

	virtual String get_plugin_name() const override { return "AnimationTrackKeyEdit"; }
	virtual bool handles(Object *in_object) const override;
};

// Inspector pages for the markers of an animation.

class EditorInspectorPluginAnimationMarkerKeyEdit : public EditorInspectorPlugin {
	ORBLIT_CLASS(EditorInspectorPluginAnimationMarkerKeyEdit, EditorInspectorPlugin);

	AnimationMarkerKeyEditEditor *amk_editor = nullptr;

public:
	virtual void parse_begin(Object *in_object) override;
	virtual bool can_handle(Object *in_object) override;
};

class AnimationMarkerKeyEditEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(AnimationMarkerKeyEditEditorPlugin, EditorPlugin);

	Ref<EditorInspectorPluginAnimationMarkerKeyEdit> amk_plugin;

public:
	AnimationMarkerKeyEditEditorPlugin();

	virtual String get_plugin_name() const override { return "AnimationMarkerKeyEdit"; }
	virtual bool handles(Object *in_object) const override;
};
