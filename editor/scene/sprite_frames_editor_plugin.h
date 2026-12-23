/**************************************************************************/
/*  sprite_frames_editor_plugin.h                                         */

#pragma once

#include "editor/docks/editor_dock.h"
#include "editor/plugins/editor_plugin.h"
#include "editor/scene/sprite_frames_editor_sheet_rules.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/sprite_frames.h"
#include "scene/ui/button.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/item_list.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/scroll_container.h"
#include "scene/ui/spin_box.h"
#include "scene/ui/texture_rect.h"
#include "scene/ui/tree.h"

class EditorFileDialog;
class HFlowContainer;
class HSplitContainer;
class OptionButton;
class SpriteFramesUndo;

class ClipboardSpriteFrames : public Resource {
	ORBLIT_CLASS(ClipboardSpriteFrames, Resource);

public:
	struct Frame {
		Ref<Texture2D> texture;
		float duration;
	};
	Vector<Frame> frames;
};

class ClipboardAnimation : public Resource {
	ORBLIT_CLASS(ClipboardAnimation, Resource);

public:
	String name;
	Vector<ClipboardSpriteFrames::Frame> frames;
	float speed = 1.0f;
	SpriteFrames::LoopMode loop = SpriteFrames::LOOP_LINEAR;

	static Ref<ClipboardAnimation> from_sprite_frames(const Ref<SpriteFrames> &in_frames, const String &in_anim);
};

class SpriteFramesEditor : public EditorDock {
	ORBLIT_CLASS(SpriteFramesEditor, EditorDock);

	// Which sheet setting stays put when another one changes.
	enum SheetDominant {
		PARAM_USE_CURRENT, // Keeps whatever was dominant before.
		PARAM_FRAME_COUNT, // Columns and rows stay, the frame size follows.
		PARAM_SIZE, // The frame size stays, columns and rows follow.
	};

	enum {
		MENU_SHOW_IN_FILESYSTEM,
	};

	struct Zoom {
		float level = 1.0f;
		float least = 1.0f;
		float most = 1.0f;
	};

	struct AnimationTools {
		Button *add = nullptr;
		Button *duplicate = nullptr;
		Button *cut = nullptr;
		Button *copy = nullptr;
		Button *paste = nullptr;
		Button *remove = nullptr;
		Button *loop = nullptr;
		SpinBox *speed = nullptr;
		LineEdit *search = nullptr;
		Tree *list = nullptr;
	};

	// The buttons only show while a sprite node that uses the frames is selected.
	struct PlaybackTools {
		HBoxContainer *container = nullptr;
		HBoxContainer *autoplay_container = nullptr;
		Button *autoplay = nullptr;
		Button *play_bw_from = nullptr;
		Button *play_from = nullptr;
		Button *stop = nullptr;
		Button *play_bw = nullptr;
		Button *play = nullptr;
	};

	struct FrameTools {
		Button *load = nullptr;
		Button *load_sheet = nullptr;
		Button *move_down = nullptr;
		Button *empty_after = nullptr;
		Button *copy = nullptr;
		Button *move_up = nullptr;
		Button *empty_before = nullptr;
		Button *paste = nullptr;
		Button *remove = nullptr;
		Button *zoom_reset = nullptr;
		Button *zoom_in = nullptr;
		Button *zoom_out = nullptr;
		SpinBox *duration = nullptr;
		ItemList *list = nullptr;
	};

	// A signal of the sprite node that the dock listens to while the node is shown.
	struct SpriteLink {
		StringName signal;
		Callable target;
		uint32_t flags = 0;
	};

	struct SheetDialog {
		ConfirmationDialog *dialog = nullptr;
		EditorFileDialog *picker = nullptr;
		ScrollContainer *scroll = nullptr;
		TextureRect *preview = nullptr;
		VBoxContainer *settings = nullptr;
		OptionButton *order = nullptr;
		SpinBox *columns = nullptr;
		SpinBox *rows = nullptr;
		SpinBox *size_x = nullptr;
		SpinBox *size_y = nullptr;
		SpinBox *separation_x = nullptr;
		SpinBox *separation_y = nullptr;
		SpinBox *offset_x = nullptr;
		SpinBox *offset_y = nullptr;
		Button *zoom_fit = nullptr;
		Button *zoom_in = nullptr;
		Button *zoom_out = nullptr;
		Button *zoom_reset = nullptr;
		Button *toggle_settings = nullptr;
	};

	AnimationTools anim_tools;
	PlaybackTools playback;
	FrameTools frame_tools;
	SheetDialog sheet;

	Ref<SpriteFrames> frames;
	Entity *animated_sprite = nullptr;
	StringName edited_anim;
	Vector<int> selection;
	bool read_only = false;

	Ref<Texture2D> pause_icon;
	Ref<Texture2D> autoplay_icon;
	Ref<Texture2D> stop_icon;
	Ref<Texture2D> empty_icon = heap_new(ImageTexture);

	AcceptDialog *dialog = nullptr;
	EditorFileDialog *file = nullptr;
	VBoxContainer *anim_frames_vb = nullptr;
	Label *missing_anim_label = nullptr;
	ConfirmationDialog *delete_dialog = nullptr;
	PopupMenu *menu = nullptr;
	int right_clicked_frame = -1;

	// Callbacks fired by code that sets widget values check these flags and return early.
	bool updating = false;
	bool updating_split_settings = false;
	bool sprite_node_updating = false;
	bool animations_dirty = false;
	bool pending_update = false;

	static constexpr float ZOOM_STEP = 1.2f;
	int thumbnail_default_size = 0;
	Zoom thumbnail_zoom;
	Zoom sheet_zoom;
	Size2i previous_texture_size;
	int dominant_param = PARAM_FRAME_COUNT;
	SpriteSheetRules::FrameSelection sheet_selection;

	// Building the dock.
	void _build_animation_column(HSplitContainer *split);
	void _build_animation_buttons(HBoxContainer *row);
	void _build_animation_list(VBoxContainer *column);
	void _build_frame_column(HSplitContainer *split);
	void _build_playback_buttons(HFlowContainer *row);
	void _build_frame_buttons(HFlowContainer *row);
	void _build_frame_duration(HFlowContainer *row);
	void _build_frame_zoom_buttons(HFlowContainer *row);
	void _build_frame_list(VBoxContainer *column);
	void _build_dialogs();
	void _build_sheet_dialog();
	void _build_sheet_toolbar(VBoxContainer *column);
	void _build_sheet_view(VBoxContainer *column);
	void _build_sheet_settings(HBoxContainer *row);
	void _build_sheet_spins(VBoxContainer *column);
	void _assign_animation_shortcuts();
	void _assign_frame_shortcuts();
	void _init_zoom_limits();

	// Theme, translation and read only state.
	void _refresh_theme();
	void _retranslate();
	void _apply_read_only();
	void _update_stop_icon();
	void _update_anim_loop_button();

	// The animation list.
	void _update_library(bool in_skip_selector = false);
	void _update_library_impl();
	[[nodiscard]] bool _rebuild_animation_list();
	void _sync_autoplay_button();
	void _rebuild_frame_list();
	void _animation_selected();
	void _select_animation(const String &in_name_arg, bool in_update_node = true);
	void _sync_animation();

	// Editing animations.
	void _animation_remove_confirmed();
	void _animation_paste();
	void _animation_add();
	void _animation_cut();
	void _animation_remove();
	void _animation_duplicate();
	void _animation_copy();
	void _animation_remove_undo_redo(const StringName &in_action_name, const Vector<ClipboardSpriteFrames::Frame> *in_frames = nullptr);
	void _animation_name_edited();
	void _animation_search_text_changed(const String &in_text);
	void _animation_loop_pressed();
	void _animation_speed_resized();
	void _animation_speed_changed(double in_value);
	void _queue_node_rename_do(SpriteFramesUndo &r_undo, const String &in_old_name, const String &in_new_animation, const String &in_new_autoplay);
	void _queue_node_rename_undo(SpriteFramesUndo &r_undo, const String &in_old_name, const String &in_new_animation, const String &in_new_autoplay);
	Vector<Entity *> _nodes_using_frames() const;

	// Editing frames.
	void _load_pressed();
	void _file_load_request(const Vector<String> &in_path, int in_at_pos = -1);
	void _copy_pressed();
	void _paste_pressed();
	void _paste_frame_array(const Ref<ClipboardSpriteFrames> &in_clipboard_frames);
	void _paste_texture(const Ref<Texture2D> &in_texture);
	void _empty_pressed();
	void _empty2_pressed();
	void _insert_empty_frame(int in_at);
	void _up_pressed();
	void _down_pressed();
	void _move_selected_frames(int in_delta);
	void _delete_pressed();
	void _frame_duration_changed(double in_value);
	void _frame_list_gui_input(const Ref<InputEvent> &in_event);
	void _frame_list_item_selected(int in_index, bool in_selected);
	void _menu_selected(int in_id_arg);
	void _zoom_reset();
	void _zoom_in();
	void _zoom_out();
	void _set_thumbnail_size(int in_size);
	void _open_frame_menu(const Point2 &in_position);
	int _frame_at_drag_point(const Point2 &in_point) const;

	// Dragging frames and files into the list.
	Variant get_drag_data_fw(const Point2 &in_point, Control *in_from);
	bool can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from) const;
	void drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from);
	void _drop_texture(const Ref<Texture2D> &in_texture, bool in_reorder, int in_from_frame, int in_at_pos);

	// The sprite node being edited.
	void _remove_sprite_node();
	void _fetch_sprite_node();
	void _edit();
	void _connect_sprite_node();
	Vector<SpriteLink> _sprite_links();
	void _call_on_sprite(const StringName &in_method);
	void _play_current(const StringName &in_method);
	void _play_bw_from_pressed();
	void _play_pressed();
	void _play_bw_pressed();
	void _play_from_pressed();
	void _stop_pressed();
	void _autoplay_pressed();

	// The sprite sheet dialog.
	Size2i _get_separation() const;
	Size2i _get_offset() const;
	Size2i _get_frame_size() const;
	Size2i _get_frame_count() const;
	SpriteSheetRules::Grid _sheet_grid() const;
	void _open_sprite_sheet();
	void _prepare_sprite_sheet(const String &in_file);
	void _adopt_sheet_texture(const Ref<Texture2D> &in_texture, bool in_first_open);
	void _apply_sheet_counts(const Size2i &in_texture_size, const Size2i &in_counts);
	void _fill_texture_filters(EditorFileDialog *in_picker);
	void _auto_slice_sprite_sheet();
	Size2i _estimate_sprite_sheet_size(const Ref<Texture2D> in_texture);
	void _sheet_spin_changed(double in_value, int in_dominant_param);
	void _limit_sheet_by_size(const Size2i &in_texture_size, const Size2i &in_area);
	void _limit_sheet_by_count(const Size2i &in_texture_size, const Size2i &in_area);
	void _reset_sheet_selection();
	void _sheet_preview_draw();
	void _draw_sheet_grid();
	void _draw_sheet_selection();
	void _sheet_preview_input(const Ref<InputEvent> &in_event);
	void _sheet_press(const Ref<InputEventMouseButton> &in_event);
	void _sheet_drag(const Ref<InputEventMouseMotion> &in_event);
	void _sheet_scroll_input(const Ref<InputEvent> &in_event);
	void _sheet_add_frames();
	void _sheet_order_selected(int in_option);
	void _sheet_select_all_frames();
	void _sheet_clear_all_frames();
	void _toggle_show_settings();
	void _update_show_settings();
	void _sheet_update_zoom_label();
	void _sheet_apply_zoom();
	void _sheet_zoom_on_position(float in_zoom, const Vector2 &in_position);
	void _sheet_zoom_fit();
	void _sheet_zoom_reset();
	void _sheet_zoom_out();
	void _sheet_zoom_in();

protected:
	void _notification(int in_what);
	void _node_removed(Entity *in_node_arg);
	static void register_members();

public:
	SpriteFramesEditor();

	Ref<SpriteFrames> get_sprite_frames() const;
	void edit(Ref<SpriteFrames> in_frames);
};

class SpriteFramesEditorPlugin : public EditorPlugin {
	ORBLIT_CLASS(SpriteFramesEditorPlugin, EditorPlugin);

	SpriteFramesEditor *frames_editor = nullptr;

public:
	virtual String get_plugin_name() const override { return "SpriteFrames"; }
	virtual void edit(Object *in_object) override;
	virtual bool handles(Object *in_object) const override;
	virtual void make_visible(bool in_visible) override;

	SpriteFramesEditorPlugin();
};
