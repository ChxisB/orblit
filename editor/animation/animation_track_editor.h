/**************************************************************************/
/*  animation_track_editor.h                                              */

#pragma once

#include "core/containers/rb_map.h"
#include "core/object/undo_redo.h"
#include "editor/animation/animation_marker_rules.h"
#include "editor/animation/animation_track_overlays.h"
#include "editor/editor_data.h"
#include "editor/inspector/editor_properties.h"
#include "editor/inspector/property_selector.h"
#include "scene/resources/animation.h"
#include "scene/spatial/entity_spatial.h"
#include "scene/ui/control.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/scroll_bar.h"
#include "scene/ui/tree.h"

#include <cfloat> // FLT_MAX
#include <functional>

class AnimationMarkerEdit;
class AudioStream;
class EditorUndoRedoManager;
namespace AnimationInsertRules {
struct InsertSummary;
} //namespace AnimationInsertRules
namespace AnimationKeyOps {
struct EaseSettings;
struct KeySnapshot;
} //namespace AnimationKeyOps

class AnimationTrackEditor;
class AnimationTrackEdit;
class CheckBox;
class ColorPickerButton;
class EditorSpinSlider;
class HFlowContainer;
class HSlider;
class OptionButton;
class PanelContainer;
class StageDialog;
class SpinBox;
class TextureRect;
class ViewPanner;
class EditorValidationPanel;

constexpr double FPS_DECIMAL = 1.0;
constexpr double SECOND_DECIMAL = 0.0001;

namespace AnimationKeyEditSupport {
struct KeyRef;
struct SimpleSetter;
} //namespace AnimationKeyEditSupport

class AnimationTrackKeyEdit : public Object {
	ORBLIT_CLASS(AnimationTrackKeyEdit, Object);

public:
	bool setting = false;
	bool animation_read_only = false;

	Ref<Animation> animation;
	int track = -1;
	float key_ofs = 0;
	Entity *root_path = nullptr;

	PropertyInfo hint;
	EntityPath base;
	bool use_fps = false;
	AnimationTrackEditor *editor = nullptr;

	bool _hide_script_from_inspector() { return true; }
	bool _hide_metadata_from_inspector() { return true; }
	bool _dont_undo_redo() { return true; }

	bool _is_read_only() { return animation_read_only; }

	void notify_change();
	Entity *get_root_path();
	void set_use_fps(bool in_enable);

protected:
	static void register_members();
	void _fix_node_path(Variant &value);
	bool _set_method_key(int in_key, const String &in_name, const Variant &in_value);
	bool _set_handle_mode(int in_key, const Variant &in_mode);
	void _update_obj(const Ref<Animation> &in_anim);
	void _key_ofs_changed(const Ref<Animation> &in_anim, float from, float to);
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
};

class AnimationMultiTrackKeyEdit : public Object {
	ORBLIT_CLASS(AnimationMultiTrackKeyEdit, Object);

public:
	bool setting = false;
	bool animation_read_only = false;

	Ref<Animation> animation;

	RBMap<int, List<float>> key_ofs_map;
	RBMap<int, EntityPath> base_map;
	PropertyInfo hint;

	Entity *root_path = nullptr;

	bool use_fps = false;
	AnimationTrackEditor *editor = nullptr;

	bool _hide_script_from_inspector() { return true; }
	bool _hide_metadata_from_inspector() { return true; }
	bool _dont_undo_redo() { return true; }

	bool _is_read_only() { return animation_read_only; }

	void notify_change();
	Entity *get_root_path();
	void set_use_fps(bool in_enable);

protected:
	static void register_members();
	void _fix_node_path(Variant &value, EntityPath &base);

	// One inspector edit, applied to every selected key inside a single undo action.
	struct PendingEdit {
		String name;
		Variant value;
		bool update_inspector = false;
		bool rebuild_inspector = false;
	};
	void _open_action(const String &in_title, UndoRedo::MergeMode in_merge, Object *in_context = nullptr);
	void _queue_simple_change(const AnimationKeyEditSupport::SimpleSetter &in_setter, const AnimationKeyEditSupport::KeyRef &in_target, const PendingEdit &in_edit);
	bool _queue_method_change(const AnimationKeyEditSupport::KeyRef &in_target, PendingEdit &io_edit);
	bool _queue_key_change(const AnimationKeyEditSupport::KeyRef &in_target, PendingEdit &io_edit);
	void _update_obj(const Ref<Animation> &in_anim);
	void _key_ofs_changed(const Ref<Animation> &in_anim, float from, float to);
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
};

class AnimationMarkerKeyEdit : public Object {
	ORBLIT_CLASS(AnimationMarkerKeyEdit, Object);

public:
	bool animation_read_only = false;

	Ref<Animation> animation;
	StringName marker_name;
	bool use_fps = false;

	AnimationMarkerEdit *marker_edit = nullptr;

	bool _hide_script_from_inspector() { return true; }
	bool _hide_metadata_from_inspector() { return true; }
	bool _dont_undo_redo() { return true; }

	bool _is_read_only() { return animation_read_only; }

	float get_time() const;

protected:
	static void register_members();
	void _set_marker_name(const StringName &in_name_arg);
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
};

class AnimationMultiMarkerKeyEdit : public Object {
	ORBLIT_CLASS(AnimationMultiMarkerKeyEdit, Object);

public:
	bool animation_read_only = false;

	Ref<Animation> animation;
	Vector<StringName> marker_names;

	AnimationMarkerEdit *marker_edit = nullptr;

	bool _hide_script_from_inspector() { return true; }
	bool _hide_metadata_from_inspector() { return true; }
	bool _dont_undo_redo() { return true; }

	bool _is_read_only() { return animation_read_only; }

protected:
	static void register_members();
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
};

class AnimationTimelineEdit : public Range {
	ORBLIT_CLASS(AnimationTimelineEdit, Range);

	friend class AnimationBezierTrackEdit;
	friend class AnimationTrackEditor;
	friend class AnimationMarkerEdit;

	static constexpr float SCROLL_ZOOM_FACTOR_IN = 1.02f; // Zoom factor per mouse scroll in the animation editor when zooming in. The closer to 1.0, the finer the control.
	static constexpr float SCROLL_ZOOM_FACTOR_OUT = 0.98f; // Zoom factor when zooming out. Similar to SCROLL_ZOOM_FACTOR_IN but less than 1.0.

	Ref<Animation> animation;
	bool read_only = false;

	AnimationTrackEdit *track_edit = nullptr;
	AnimationTrackEditor *editor = nullptr;
	int name_limit = 0;
	Range *zoom = nullptr;
	Range *h_scroll = nullptr;
	float play_position_pos = 0.0f;

	HBoxContainer *add_track_hb = nullptr;
	HBoxContainer *len_hb = nullptr;
	EditorSpinSlider *length = nullptr;
	Button *loop = nullptr;
	TextureRect *time_icon = nullptr;

	MenuButton *add_track = nullptr;
	LineEdit *filter_track = nullptr;
	Control *play_position = nullptr; //separate control used to draw so updates for only position changed are much faster
	HScrollBar *hscroll = nullptr;

	void _zoom_changed(double);
	void _anim_length_changed(double in_new_len);
	void _anim_loop_pressed();

	void _play_position_draw();
	Rect2 hsize_rect;

	bool editing = false;
	bool use_fps = false;

	Ref<ViewPanner> panner;
	void _pan_callback(Vector2 in_scroll_vec, Ref<InputEvent> in_event);
	void _zoom_callback(float in_zoom_factor, Vector2 in_origin, Ref<InputEvent> in_event);

	Rect2 timeline_resize_rect;
	float timeline_resize_from = 0.0f;
	float timeline_resize_at = 0.0f;
	bool resizing_timeline = false;

	bool dragging_timeline = false;
	bool dragging_hsize = false;
	float dragging_hsize_from = 0.0f;
	float dragging_hsize_at = 0.0f;
	double last_zoom_scale = 1.0;
	double hscroll_on_zoom_buffer = -1.0;

	Vector2 zoom_scroll_origin;
	bool zoom_callback_occurred = false;

	virtual void gui_input(const Ref<InputEvent> &in_event) override;
	void _commit_timeline_resize();
	void _stop_dragging();
	void _track_added(int in_track);
	void _on_filter_text_changed(const String &in_text);

	struct RulerStyle;
	RulerStyle _load_ruler_style() const;
	void _update_theme_items();
	void _update_panning_setup();
	void _layout_buttons();
	void _layout_name_column();
	void _update_scroll_range(int in_view_px, float in_scale);
	void _draw_timeline();
	void _draw_time_area(const RulerStyle &in_style, float in_scale);
	void _draw_tick(int in_x, const String &in_label, bool in_secondary, const RulerStyle &in_style);
	void _draw_frame_ticks(const RulerStyle &in_style, float in_scale);
	void _draw_second_ticks(const RulerStyle &in_style, float in_scale);
	void _press_left(const Point2 &in_pos, bool in_alt);
	void _handle_button(const Ref<InputEventMouseButton> &in_button);
	void _handle_motion(const Ref<InputEventMouseMotion> &in_motion);
	void _release_drag();
	void _build_add_track_row();
	void _build_length_row();

	float _get_zoom_scale(double in_zoom_value) const;
	void _scroll_to_start();

protected:
	static void register_members();
	void _notification(int in_what);

public:
	int get_name_limit() const;
	int get_buttons_width() const;

	float get_zoom_scale() const;

	virtual Size2 get_minimum_size() const override;
	void set_animation(const Ref<Animation> &in_animation, bool in_read_only);
	void set_track_edit(AnimationTrackEdit *in_track_edit);
	void set_editor(AnimationTrackEditor *in_editor_arg);
	void set_zoom(Range *in_zoom);
	Range *get_zoom() const { return zoom; }
	void auto_fit();

	void set_play_position(float in_pos_arg);
	float get_play_position() const;
	void update_play_position();

	void update_values();

	void set_use_fps(bool in_use_fps);
	bool is_using_fps() const;

	void set_hscroll(HScrollBar *in_hscroll);

	virtual CursorShape get_cursor_shape(const Point2 &in_pos_arg) const override;

	AnimationTimelineEdit();
};

class AnimationMarkerEdit : public Control {
	ORBLIT_CLASS(AnimationMarkerEdit, Control);
	friend class AnimationTimelineEdit;

	enum {
		MENU_KEY_INSERT,
		MENU_KEY_RENAME,
		MENU_KEY_DELETE,
		MENU_KEY_TOGGLE_MARKER_NAMES,
	};

	AnimationTimelineEdit *timeline = nullptr;
	Control *play_position = nullptr; // Separate control used to draw so updates for only position changed are much faster.
	float play_position_pos = 0.0f;

	HashSet<StringName> selection;

	Ref<Animation> animation;
	bool read_only = false;

	Ref<Texture2D> type_icon;
	Ref<Texture2D> selected_icon;

	PopupMenu *menu = nullptr;

	bool hovered = false;
	StringName hovering_marker;

	void _zoom_changed();

	Ref<Texture2D> icon_cache;

	void _menu_selected(int in_index);

	void _play_position_draw();
	bool _try_select_at_ui_pos(const Point2 &in_pos_arg, bool in_aggregate, bool in_deselectable);
	bool _is_ui_pos_in_current_section(const Point2 &in_pos_arg);

	struct LabelStyle;
	AnimationMarkerRules::MarkerView _get_marker_view() const;
	AnimationTrackOverlays::TimeView _get_time_view() const;
	bool _is_in_key_area(float in_x) const;
	bool _is_in_time_area(float in_x) const;
	bool _find_marker_at(const Point2 &in_pos, bool in_reverse, StringName &out_name) const;
	void _load_icons();
	void _draw_markers();
	void _draw_marker(const AnimationTrackOverlays::TimeView &in_view, const LabelStyle &in_style, const StringName &in_name);
	void _begin_aggregate_selection(const StringName &in_name, float in_x, bool in_deselectable);
	void _begin_single_selection(const StringName &in_name, float in_x);
	void _handle_shortcuts(const Ref<InputEvent> &in_event);
	void _handle_button(const Ref<InputEventMouseButton> &in_button);
	void _handle_motion(const Ref<InputEventMouseMotion> &in_motion);
	void _handle_left_press(const Ref<InputEventMouseButton> &in_button);
	void _open_context_menu(const Ref<InputEventMouseButton> &in_button);
	void _fill_context_menu(bool in_has_selection);
	void _handle_selection_gesture(const Ref<InputEventMouseButton> &in_button);
	void _finish_marker_click(const Ref<InputEventMouseButton> &in_button);
	void _finish_single_click(const Ref<InputEventMouseButton> &in_button);
	void _update_hover(const Point2 &in_pos);
	void _drag_markers(float in_x);
	void _sync_player_section();
	void _queue_marker_move(EditorUndoRedoManager *in_history, const StringName &in_name);
	void _queue_section_update(EditorUndoRedoManager *in_history);
	void _build_menu();
	void _build_insert_dialog();
	void _build_rename_dialog();

	float insert_at_pos = 0.0f;
	bool moving_selection_attempt = false;
	bool moving_selection_effective = false;
	float moving_selection_offset = 0.0f;
	float moving_selection_pivot = 0.0f;
	float moving_selection_mouse_begin_x = 0.0f;
	float moving_selection_mouse_begin_y = 0.0f;
	StringName select_single_attempt;
	bool moving_selection = false;
	void _move_selection_begin();
	void _move_selection(float in_offset_arg);
	void _move_selection_commit();
	void _move_selection_cancel();

	void _clear_selection_for_anim(const Ref<Animation> &in_anim);
	void _select_key(const StringName &in_name_arg, bool is_single = false);
	void _deselect_key(const StringName &in_name_arg);

	void _insert_marker(float in_ofs);
	void _rename_marker(const StringName &in_name_arg);
	void _apply_marker_rename(const StringName &in_prev_name, const StringName &in_new_name);
	void _delete_selected_markers();

	ConfirmationDialog *marker_insert_confirm = nullptr;
	LineEdit *marker_insert_new_name = nullptr;
	ColorPickerButton *marker_insert_color = nullptr;
	AcceptDialog *marker_insert_error_dialog = nullptr;
	float marker_insert_ofs = 0;

	ConfirmationDialog *marker_rename_confirm = nullptr;
	LineEdit *marker_rename_new_name = nullptr;
	StringName marker_rename_prev_name;

	AcceptDialog *marker_rename_error_dialog = nullptr;

	bool should_show_all_marker_names = false;

	////////////// edit menu stuff

	void _marker_insert_confirmed();
	void _marker_insert_new_name_changed(const String &in_text);
	void _marker_rename_confirmed();
	void _marker_rename_new_name_changed(const String &in_text);

	AnimationTrackEditor *editor = nullptr;

	HBoxContainer *_create_hbox_labeled_control(const String &in_text, Control *in_control) const;

	void _update_key_edit();
	void _clear_key_edit();

	AnimationMarkerKeyEdit *key_edit = nullptr;
	AnimationMultiMarkerKeyEdit *multi_key_edit = nullptr;

protected:
	static void register_members();
	void _notification(int in_what);

	virtual void gui_input(const Ref<InputEvent> &in_event) override;

public:
	virtual String get_tooltip(const Point2 &in_pos_arg) const override;

	virtual int get_key_height() const;
	virtual Rect2 get_key_rect(float in_pixels_sec) const;
	virtual bool is_key_selectable_by_distance() const;
	virtual void draw_key(const StringName &in_name_arg, float in_pixels_sec, int in_x_arg, bool in_selected, int in_clip_left, int in_clip_right);
	virtual void draw_bg(int in_clip_left, int in_clip_right);
	virtual void draw_fg(int in_clip_left, int in_clip_right);

	Ref<Animation> get_animation() const;
	AnimationTimelineEdit *get_timeline() const { return timeline; }
	AnimationTrackEditor *get_editor() const { return editor; }
	bool is_selection_active() const { return !selection.is_empty(); }
	bool is_moving_selection() const { return moving_selection; }
	float get_moving_selection_offset() const { return moving_selection_offset; }
	void set_animation(const Ref<Animation> &in_animation, bool in_read_only);
	virtual Size2 get_minimum_size() const override;

	void set_timeline(AnimationTimelineEdit *in_timeline);
	void set_editor(AnimationTrackEditor *in_editor_arg);

	void set_play_position(float in_pos_arg);
	void update_play_position();

	void set_use_fps(bool in_use_fps);

	PackedStringArray get_selected_section() const;
	bool is_marker_selected(const StringName &in_marker) const;

	// For use by AnimationTrackEditor.
	void _clear_selection(bool in_update);

	AnimationMarkerEdit();
};

class AnimationTrackEdit : public Control {
	ORBLIT_CLASS(AnimationTrackEdit, Control);
	friend class AnimationTimelineEdit;

	enum {
		MENU_CALL_MODE_CONTINUOUS,
		MENU_CALL_MODE_DISCRETE,
		MENU_CALL_MODE_CAPTURE,
		MENU_INTERPOLATION_NEAREST,
		MENU_INTERPOLATION_LINEAR,
		MENU_INTERPOLATION_CUBIC,
		MENU_INTERPOLATION_MAKIMA,
		MENU_INTERPOLATION_LINEAR_ANGLE,
		MENU_INTERPOLATION_CUBIC_ANGLE,
		MENU_INTERPOLATION_MAKIMA_ANGLE,
		MENU_LOOP_WRAP,
		MENU_LOOP_CLAMP,
		MENU_KEY_INSERT,
		MENU_KEY_DUPLICATE,
		MENU_KEY_CUT,
		MENU_KEY_COPY,
		MENU_KEY_PASTE,
		MENU_KEY_ADD_RESET,
		MENU_KEY_DELETE,
		MENU_KEY_LOOKUP,
		MENU_USE_BLEND_ENABLED,
		MENU_USE_BLEND_DISABLED,
	};

	AnimationTimelineEdit *timeline = nullptr;
	Popup *path_popup = nullptr;
	LineEdit *path = nullptr;
	Entity *root = nullptr;
	Control *play_position = nullptr; //separate control used to draw so updates for only position changed are much faster
	float play_position_pos = 0.0f;
	EntityPath node_path;

	Ref<Animation> animation;
	bool read_only = false;
	int track = 0;

	Rect2 check_rect;
	Rect2 icon_rect;
	Rect2 path_rect;

	Rect2 update_mode_rect;
	Rect2 interp_mode_rect;
	Rect2 loop_wrap_rect;
	Rect2 remove_rect;

	Ref<Texture2D> type_icon;
	Ref<Texture2D> selected_icon;

	PopupMenu *menu = nullptr;

	bool hovered = false;
	bool clicking_on_name = false;
	int hovering_key_idx = -1;

	void _zoom_changed();

	Ref<Texture2D> icon_cache;
	String path_cache;

	void _menu_selected(int in_index);
	void _popup_key_context_menu(int in_hovering_key_idx, Vector2 in_popup_pos);

	void _path_submitted(const String &in_text);
	void _play_position_draw();
	bool _is_value_key_valid(const Variant &in_key_value, Variant::Type &out_valid_type) const;
	bool _try_select_at_ui_pos(const Point2 &in_pos_arg, bool in_aggregate, bool in_deselectable);

	int lookup_key_idx = -1;
	bool _lookup_key(int in_key_idx) const;

	Ref<Texture2D> _get_key_type_icon() const;

	mutable int dropping_at = 0;
	float insert_at_pos = 0.0f;
	bool moving_selection_attempt = false;
	bool moving_selection_effective = false;
	float moving_selection_pivot = 0.0f;
	float moving_selection_mouse_begin_x = 0.0f;
	int select_single_attempt = -1;
	bool moving_selection = false;

	bool command_or_control_pressed = false;

	bool in_group = false;
	AnimationTrackEditor *editor = nullptr;

	struct RowStyle;
	struct ButtonParts {
		bool show_icon = false;
		bool show_arrow = false;
	};

	RowStyle _load_row_style() const;
	void _draw_row();
	void _draw_row_background();
	AnimationTrackOverlays::TimeView _get_time_view(const RowStyle &in_style) const;
	void _draw_name_column(const RowStyle &in_style);
	void _draw_keys(const RowStyle &in_style);
	void _draw_buttons(const RowStyle &in_style);
	Rect2 _place_button(const RowStyle &in_style, int &io_ofs, const Ref<Texture2D> &in_icon, const ButtonParts &in_parts);
	void _draw_update_button(const RowStyle &in_style, int &io_ofs);
	void _draw_interpolation_button(const RowStyle &in_style, int &io_ofs);
	void _draw_loop_wrap_button(const RowStyle &in_style, int &io_ofs);
	void _draw_remove_button(const RowStyle &in_style, int in_ofs);
	void _draw_row_edges(const RowStyle &in_style);
	Ref<Texture2D> _pick_key_icon(int in_index, bool in_selected) const;
	void _draw_method_label(int in_index, int in_x, int in_icon_width, int in_clip_right);

	int _find_key_at(const Point2 &in_pos);
	String _describe_key(int in_key) const;

	void _handle_shortcuts(const Ref<InputEvent> &in_event);
	void _ensure_menu();
	void _popup_menu_below(const Rect2 &in_anchor);
	bool _is_angle_property() const;
	void _open_update_mode_menu();
	void _open_interpolation_menu();
	void _open_loop_wrap_menu();
	void _toggle_track_enabled();
	bool _press_row_controls(const Point2 &in_pos);
	void _on_left_press(const Ref<InputEventMouseButton> &in_button);
	void _on_right_press(const Ref<InputEventMouseButton> &in_button);
	void _on_left_release();
	void _open_path_editor();
	void _update_key_hover(const Point2 &in_pos);
	void _drag_selected_keys(const Point2 &in_pos);
	bool _accepts_track_drop(const Dictionary &in_data) const;

protected:
	static void register_members();
	void _notification(int in_what);

	virtual void gui_input(const Ref<InputEvent> &in_event) override;

public:
	virtual Variant get_drag_data(const Point2 &in_point) override;
	virtual bool can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const override;
	virtual void drop_data(const Point2 &in_point, const Variant &in_data_arg) override;

	virtual CursorShape get_cursor_shape(const Point2 &in_pos_arg) const override;
	virtual String get_tooltip(const Point2 &in_pos_arg) const override;

	const Ref<Texture2D> &get_key_type_icon() const { return type_icon; }
	virtual int get_key_height() const;
	virtual Rect2 get_key_rect(int in_index, float in_pixels_sec);
	virtual bool is_key_selectable_by_distance() const;
	virtual void draw_key_link(int in_index_from, int in_index_to, float in_pixels_sec, int in_x_arg, int in_next_x, int in_clip_left, int in_clip_right);
	virtual void draw_key(int in_index, float in_pixels_sec, int in_x_arg, bool in_selected, int in_clip_left, int in_clip_right);
	virtual void draw_bg(int in_clip_left, int in_clip_right);
	virtual void draw_fg(int in_clip_left, int in_clip_right);

	//helper
	void draw_texture_region_clipped(const Ref<Texture2D> &in_texture, const Rect2 &in_rect_arg, const Rect2 &in_region_arg);
	void draw_rect_clipped(const Rect2 &in_rect_arg, const Color &in_color, bool in_filled = true);

	int get_track() const;
	Ref<Animation> get_animation() const;
	AnimationTimelineEdit *get_timeline() const { return timeline; }
	AnimationTrackEditor *get_editor() const { return editor; }
	EntityPath get_path() const;
	void set_animation_and_track(const Ref<Animation> &in_animation, int in_track, bool in_read_only);
	virtual Size2 get_minimum_size() const override;

	void set_timeline(AnimationTimelineEdit *in_timeline);
	void set_editor(AnimationTrackEditor *in_editor_arg);
	void set_root(Entity *in_root);

	void set_play_position(float in_pos_arg);
	void update_play_position();
	void cancel_drop();

	void set_in_group(bool in_enable);
	void append_to_selection(const Rect2 &in_box_arg, bool in_deselection);

	AnimationTrackEdit();
};

class AnimationTrackEditPlugin : public RefCounted {
	ORBLIT_CLASS(AnimationTrackEditPlugin, RefCounted);

public:
	virtual AnimationTrackEdit *create_value_track_edit(Object *in_object, Variant::Type in_type_arg, const String &in_property, PropertyHint in_hint, const String &in_hint_string, int in_usage);
	virtual AnimationTrackEdit *create_audio_track_edit();
	virtual AnimationTrackEdit *create_animation_track_edit(Object *in_object);
};

class AnimationTrackKeyEdit;
class AnimationMultiTrackKeyEdit;
class AnimationBezierTrackEdit;

class AnimationTrackEditGroup : public Control {
	friend class AnimationTrackEditor;

	ORBLIT_CLASS(AnimationTrackEditGroup, Control);
	Ref<Texture2D> icon;
	Vector2 icon_size;
	String node_name;
	EntityPath node;
	Entity *root = nullptr;
	AnimationTimelineEdit *timeline = nullptr;
	AnimationTrackEditor *editor = nullptr;

	bool hovered = false;
	LocalVector<AnimationTrackEdit *> track_edits;
	void _zoom_changed();

	struct HeaderStyle;
	HeaderStyle _load_header_style() const;
	Ref<Texture2D> _get_fold_icon() const;
	AnimationTrackOverlays::TimeView _get_time_view(const HeaderStyle &in_style) const;
	void _draw_header();
	void _draw_hover_feedback();
	void _draw_borders(const HeaderStyle &in_style);
	void _draw_title(const HeaderStyle &in_style);
	void _draw_play_position(const HeaderStyle &in_style);
	void _draw_folded_keys(const HeaderStyle &in_style);
	void _toggle_fold();
	void _press_at(const Point2 &in_pos);

protected:
	void _notification(int in_what);

	virtual void gui_input(const Ref<InputEvent> &in_event) override;

public:
	void set_type_and_name(const Ref<Texture2D> &in_type_arg, const String &in_name_arg, const EntityPath &in_node_arg);
	virtual Size2 get_minimum_size() const override;
	void set_timeline(AnimationTimelineEdit *in_timeline);
	void set_root(Entity *in_root);
	void set_editor(AnimationTrackEditor *in_editor_arg);
	String get_node_name() const;

	AnimationTrackEditGroup();
};

class AnimationTrackEditor : public VBoxContainer {
	ORBLIT_CLASS(AnimationTrackEditor, VBoxContainer);
	friend class AnimationTimelineEdit;
	friend class AnimationBezierTrackEdit;
	friend class AnimationMarkerKeyEditEditor;

	Ref<Animation> animation;
	bool read_only = false;
	Entity *root = nullptr;

	AcceptDialog *read_only_dialog = nullptr;

	MenuButton *edit = nullptr;

	HScrollBar *hscroll = nullptr;
	ScrollContainer *scroll = nullptr;
	VBoxContainer *track_vbox = nullptr;
	MarginContainer *bezier_mc = nullptr;
	AnimationBezierTrackEdit *bezier_edit = nullptr;
	VBoxContainer *timeline_vbox = nullptr;

	MarginContainer *timeline_mc = nullptr;
	void _update_timeline_margins();

	void _build_main_panel();
	void _build_timeline();
	void _build_curve_and_marker_views();
	void _build_track_scroll();
	void _build_status_row(HFlowContainer *in_bar);
	void _build_view_tools(HFlowContainer *in_bar);
	void _build_snap_tools(HFlowContainer *in_bar);
	void _build_zoom_tools(HFlowContainer *in_bar);
	void _add_track_menu_items(PopupMenu *in_menu);
	void _add_key_menu_items(PopupMenu *in_menu);
	void _add_navigation_menu_items(PopupMenu *in_menu);
	void _add_animation_menu_items(PopupMenu *in_menu);
	void _build_edit_menu();
	void _build_pickers();
	void _build_insert_dialog();
	void _build_optimize_dialog();
	void _build_cleanup_dialog();
	void _build_scale_dialog();
	void _build_ease_dialog();
	void _build_bake_dialog();
	void _build_track_copy_dialog();

	void _apply_panning_settings();
	void _apply_button_icons();
	void _apply_theme();
	void _apply_translations();
	void _connect_editor_signals();

	AnimationTimelineEdit *timeline = nullptr;
	AnimationMarkerEdit *marker_edit = nullptr;
	HSlider *zoom = nullptr;
	EditorSpinSlider *step = nullptr;
	Button *fps_compat = nullptr;
	Label *nearest_fps_label = nullptr;
	TextureRect *zoom_icon = nullptr;
	Button *snap_keys = nullptr;
	Button *insert_at_current_time = nullptr;
	Button *snap_timeline = nullptr;
	Button *bezier_edit_icon = nullptr;
	OptionButton *snap_mode = nullptr;
	Button *auto_fit = nullptr;
	Button *auto_fit_bezier = nullptr;
	OptionButton *bezier_key_mode = nullptr;

	Button *imported_anim_warning = nullptr;
	void _show_imported_anim_warning();

	Button *dummy_player_warning = nullptr;
	void _show_dummy_player_warning();

	Button *inactive_player_warning = nullptr;
	void _show_inactive_player_warning();

	void _snap_mode_changed(int in_mode);
	Vector<AnimationTrackEdit *> track_edits;
	Vector<AnimationTrackEditGroup *> groups;

	bool animation_changing_awaiting_update = false;
	void _animation_update(); // Updated by AnimationTrackEditor(this)
	int _get_track_selected();
	void _animation_changed();
	void _update_tracks();
	void _redraw_tracks();
	void _redraw_groups();
	void _check_bezier_exist();
	void _release_track_focus();
	void _set_animation_controls_enabled(bool in_enabled);
	void _redraw_key_edit_track();
	bool _rows_match_animation() const;
	void _remove_unused_reset_track(int in_track, const Ref<Animation> &in_from_animation);

	struct TrackGroups;
	bool _is_animation_file_read_only() const;
	bool _is_track_listed(int in_track) const;
	AnimationTrackEdit *_create_value_track_edit(int in_track);
	AnimationTrackEdit *_create_track_edit(int in_track);
	AnimationTrackEditGroup *_create_track_group(const String &in_base_path, int in_track);
	bool _add_to_track_group(TrackGroups &in_groups, AnimationTrackEdit *in_track_edit, int in_track);
	void _connect_track_edit(AnimationTrackEdit *in_track_edit, int in_track);
	void _place_track_rows(TrackGroups &in_groups);

	void _name_limit_changed();
	void _timeline_changed(float in_new_pos, bool in_timeline_only);
	void _track_remove_request(int in_track);
	void _animation_track_remove_request(int in_track, Ref<Animation> in_from_animation);
	void _track_grab_focus(int in_track);

	void _update_scroll(double);
	void _update_nearest_fps_label();
	void _update_fps_compat_mode(bool in_enabled);
	void _update_step(double in_new_step);
	void _update_length(double in_new_len);
	void _dropped_track(int in_from_track, int in_to_track);

	// How a new track starts out: copied from the RESET animation, or guessed from the property type.
	struct NewTrackOptions {
		Animation::UpdateMode update_mode = Animation::UPDATE_DISCRETE;
		Animation::InterpolationType interpolation = Animation::INTERPOLATION_LINEAR;
		bool loop_wrap = true;
	};

	void _add_track(int in_type_arg);
	void _new_track_node_selected(EntityPath in_path);
	void _new_track_property_selected(const String &in_name_arg);
	void _select_new_track_property(const EntityPath &in_path_to, const Vector<Variant::Type> &in_filter, Entity *in_node);
	void _insert_plain_track(const EntityPath &in_path_to);
	void _add_bezier_tracks(const String &in_full_path, const NewTrackOptions &in_options);
	void _add_property_track(const String &in_name_arg, const NewTrackOptions &in_options);

	void _update_step_spinbox();
	void _store_snap_states();

	PropertySelector *prop_selector = nullptr;
	PropertySelector *method_selector = nullptr;
	StageDialog *pick_track = nullptr;
	int adding_track_type = 0;
	EntityPath adding_track_path;

	bool keying = false;

	struct InsertData {
		Animation::TrackType type;
		EntityPath path;
		int track_idx = 0;
		float time = FLT_MAX; // Defaults to current timeline position.
		Variant value;
		String query;
		bool advance = false;
	};

	Label *insert_confirm_text = nullptr;
	CheckBox *insert_confirm_bezier = nullptr;
	CheckBox *insert_confirm_reset = nullptr;
	ConfirmationDialog *insert_confirm = nullptr;
	bool insert_queue = false;
	List<InsertData> insert_data;

	void _query_insert(const InsertData &in_id_arg);
	bool _is_reset_blocked() const;
	AnimationInsertRules::InsertSummary _summarize_insert_queue() const;
	void _insert_queued(const AnimationInsertRules::InsertSummary &in_summary);
	void _queue_new_value_track(const EntityPath &in_path, const String &in_property, const Variant &in_value, bool in_advance);
	bool _record_transform_3d(Entity *in_node, const String &in_property);
	void _ask_insert_confirmation(const AnimationInsertRules::InsertSummary &in_summary, bool in_reset_allowed, bool in_confirm_setting);
	String _make_transform_track_path(Entity3D *in_node, const String &in_sub) const;
	int _find_last_track(const EntityPath &in_path, Animation::TrackType in_type) const;
	int _find_animation_track(const String &in_path) const;
	bool _queue_existing_track_inserts(const EntityPath &in_path, const String &in_property, const Variant &in_value, bool in_advance);
	NewTrackOptions _get_new_track_options(const EntityPath &in_path);
	PropertyInfo _probe_property_hint(const EntityPath &in_path);
	void _queue_new_track(const InsertData &in_data, const NewTrackOptions &in_options);
	Variant _make_insert_value(const InsertData &in_data, float in_time);
	Variant _make_bezier_insert_value(const InsertData &in_data, float in_time);
	void _queue_insert_key(const InsertData &in_data, float in_time, const Variant &in_value, bool in_track_is_new);
	bool _queue_reset_track(const InsertData &in_data, const NewTrackOptions &in_options, int in_reset_track, const Ref<Animation> &in_reset_anim);
	Ref<Animation> _create_and_get_reset_animation();
	void _confirm_insert_list();
	struct TrackIndices {
		int normal;
		int reset;

		TrackIndices(const Animation *in_anim = nullptr, const Animation *in_reset_anim = nullptr) {
			normal = in_anim ? in_anim->get_track_count() : 0;
			reset = in_reset_anim ? in_reset_anim->get_track_count() : 0;
		}
	};
	TrackIndices _confirm_insert(InsertData in_id_arg, TrackIndices in_next_tracks, bool in_reset_wanted, Ref<Animation> in_reset_anim, bool in_create_beziers);
	void _insert_track(bool in_reset_wanted, bool in_create_beziers);

	void _root_removed();

	PropertyInfo _find_hint_for_track(int in_idx_arg, EntityPath &out_base_path, Variant *out_current_val = nullptr);

	void _scroll_changed(const Vector2 &in_val);
	void _v_scroll_changed(float in_val);
	void _h_scroll_changed(float in_val);

	Ref<ViewPanner> panner;
	void _pan_callback(Vector2 in_scroll_vec, Ref<InputEvent> in_event);
	void _zoom_callback(float in_zoom_factor, Vector2 in_origin, Ref<InputEvent> in_event);

	void _timeline_value_changed(double);

	float insert_key_from_track_call_ofs = 0.0f;
	int insert_key_from_track_call_track = 0;
	void _insert_key_from_track(float in_ofs, int in_track);
	void _add_method_key(const String &in_method);

	bool _read_new_key_value(int in_track, Entity *in_node, Variant &out_value);

	void _clear_selection_for_anim(const Ref<Animation> &in_anim);
	void _select_at_anim(const Ref<Animation> &in_anim, int in_track, float in_pos_arg);

	//selection

	struct SelectedKey {
		int track = 0;
		int key = 0;
		bool operator<(const SelectedKey &in_key) const { return track == in_key.track ? key < in_key.key : track < in_key.track; }
	};

	struct KeyInfo {
		float pos = 0;
	};

	RBMap<SelectedKey, KeyInfo> selection;

	bool moving_selection = false;
	float moving_selection_offset = 0.0f;
	void _move_selection_begin();
	void _move_selection(float in_offset_arg);
	void _move_selection_commit();
	void _move_selection_cancel();

	AnimationTrackKeyEdit *key_edit = nullptr;
	AnimationMultiTrackKeyEdit *multi_key_edit = nullptr;
	bool update_key_edit_pending = false;
	void _update_key_edit();
	void _update_key_edit_callback();
	void _clear_key_edit();

	Control *box_selection_container = nullptr;

	Control *box_selection = nullptr;
	void _box_selection_draw();
	bool box_selecting = false;
	Vector2 box_selecting_from;
	Vector2 box_selecting_to;
	Rect2 box_select_rect;
	Vector2 prev_scroll_position;
	void _scroll_input(const Ref<InputEvent> &in_event);

	Vector<Ref<AnimationTrackEditPlugin>> track_edit_plugins;

	void _toggle_bezier_edit();
	void _cancel_bezier_edit();
	void _bezier_edit(int in_for_track);
	void _bezier_track_set_key_handle_mode(Animation *in_anim, int in_track, int in_index, Animation::HandleMode in_mode, Animation::HandleSetMode in_set_mode = Animation::HANDLE_SET_MODE_NONE);
	void _bezier_track_set_key_handle_mode_at_time(Animation *in_anim, int in_track, float in_time, Animation::HandleMode in_mode, Animation::HandleSetMode in_set_mode = Animation::HANDLE_SET_MODE_NONE);

	////////////// edit menu stuff

	ConfirmationDialog *bake_dialog = nullptr;
	CheckBox *bake_trs = nullptr;
	CheckBox *bake_blendshape = nullptr;
	CheckBox *bake_value = nullptr;
	SpinBox *bake_fps = nullptr;

	ConfirmationDialog *optimize_dialog = nullptr;
	SpinBox *optimize_velocity_error = nullptr;
	SpinBox *optimize_angular_error = nullptr;
	SpinBox *optimize_precision_error = nullptr;

	ConfirmationDialog *cleanup_dialog = nullptr;
	CheckBox *cleanup_keys_with_trimming_head = nullptr;
	CheckBox *cleanup_keys_with_trimming_end = nullptr;
	CheckBox *cleanup_keys = nullptr;
	CheckBox *cleanup_tracks = nullptr;
	CheckBox *cleanup_all = nullptr;

	ConfirmationDialog *scale_dialog = nullptr;
	SpinBox *scale = nullptr;

	ConfirmationDialog *ease_dialog = nullptr;
	OptionButton *transition_selection = nullptr;
	OptionButton *ease_selection = nullptr;
	SpinBox *ease_fps = nullptr;

	void _select_all_tracks_for_copy();

	void _edit_menu_about_to_popup();
	void _edit_menu_pressed(int in_option);
	bool scale_from_cursor = false;

	void _cleanup_animation(Ref<Animation> in_animation);

	void _anim_duplicate_keys(float in_ofs, bool in_ofs_valid, int in_track);

	void _anim_copy_keys(bool in_cut);

	bool _is_track_compatible(int in_target_track_idx, Variant::Type in_source_value_type, Animation::TrackType in_source_track_type);

	void _anim_paste_keys(float in_ofs, bool in_ofs_valid, int in_track);

	void _toggle_function_names();
	Button *function_name_toggler = nullptr;

	void _view_group_toggle();

	Button *view_group = nullptr;
	Button *selected_filter = nullptr;
	Button *alphabetic_sorting = nullptr;

	void _auto_fit();
	void _auto_fit_bezier();

	void _selection_changed();

	ConfirmationDialog *track_copy_dialog = nullptr;
	Tree *track_copy_select = nullptr;

	struct TrackClipboard {
		EntityPath full_path;
		EntityPath base_path;
		Animation::TrackType track_type = Animation::TYPE_ANIMATION;
		Animation::InterpolationType interp_type = Animation::INTERPOLATION_CUBIC_ANGLE;
		Animation::UpdateMode update_mode = Animation::UPDATE_CAPTURE;
		Animation::LoopMode loop_mode = Animation::LOOP_PINGPONG;
		bool loop_wrap = false;
		bool enabled = false;
		bool use_blend = false;

		struct Key {
			float time = 0;
			float transition = 0;
			Variant value;
		};
		Vector<Key> keys;
	};

	struct KeyClipboard {
		int top_track;

		struct Key {
			Animation::TrackType track_type;
			int track;
			float time = 0;
			float transition = 0;
			Variant value;
			Animation::HandleMode handle_mode = Animation::HANDLE_MODE_FREE;
		};
		Vector<Key> keys;
	};

	Vector<TrackClipboard> track_clipboard;
	KeyClipboard key_clipboard;

	void _set_key_clipboard(int in_top_track, float in_top_time, RBMap<SelectedKey, KeyInfo> &in_keymap);
	void _insert_animation_key(EntityPath in_path, const Variant &in_value);

	void _pick_track_filter_text_changed(const String &in_newtext);
	void _pick_track_select_recursive(TreeItem *in_item, const String &in_filter, Vector<Entity *> &in_select_candidates);

	double snap_unit = 0;
	bool fps_compatible = true;
	int nearest_fps = 0;
	void _update_snap_unit();

	// Where the selected keys go when they are moved or scaled.
	struct KeyRelocation {
		std::function<float(float)> land;
		// Where a key that the moved key could overlap is looked up.
		std::function<float(float)> probe;
		// Keys that land before this time are not selected again.
		float min_reselect_time = -FLT_MAX;
	};
	struct KeyPlacement;

	bool _is_key_valid(int in_track, int in_key) const;
	void _discard_key_edit(Object *in_edit);
	void _show_single_key_edit();
	void _show_multi_key_edit();
	void _queue_selection_reselect(const KeyRelocation &in_plan);
	void _queue_overlap_removal(const KeyRelocation &in_plan, Vector<AnimationKeyOps::KeySnapshot> &out_overlapped);
	void _queue_key_relocation(const KeyRelocation &in_plan);
	bool _find_selection_origin(int &out_top_track, float &out_top_time) const;
	int _resolve_start_track(int in_track, int in_fallback);
	float _resolve_key_insert_time(float in_ofs, bool in_ofs_valid);
	void _commit_key_placements(const String &in_title, const Vector<KeyPlacement> &in_placements);
	void _queue_cut_selection();
	bool _is_value_track_compatible(int in_target_track_idx, Variant::Type in_source_value_type, Animation::TrackType in_source_track_type);

	int _find_first_bezier_track() const;
	void _set_bezier_mode(bool in_active);
	void _set_box_selection_rect(Vector2 in_from, Vector2 in_to);
	void _start_box_selection(const Ref<InputEventMouseButton> &in_press);
	void _finish_box_selection(const Ref<InputEventMouseButton> &in_release);
	void _update_box_selection(const Ref<InputEventMouseMotion> &in_motion);

	void _add_track_copy_row(TreeItem *in_parent, int in_track);
	void _fill_track_copy_dialog();
	TrackClipboard _read_track_for_clipboard(int in_track, const EntityPath &in_full_path) const;
	void _store_track_clipboard();
	void _queue_track_paste(const TrackClipboard &in_clip, int in_new_track);
	void _paste_track_clipboard();
	void _open_scale_dialog(bool in_from_cursor);
	bool _get_selection_time_bounds(float &out_first, float &out_last) const;
	void _scale_selected_keys();
	Ref<AudioStream> _get_selected_audio_stream(const SelectedKey &in_key) const;
	void _set_start_offsets();
	void _set_end_offsets();
	void _queue_track_easing(EditorUndoRedoManager *in_history, int in_track, const Vector<int> &in_keys, const AnimationKeyOps::EaseSettings &in_settings);
	void _make_easing_keys();
	void _run_key_action(int in_option);
	void _delete_selected_keys();
	void _move_selection_to_cursor(float in_anchor_time);
	void _move_first_key_to_cursor();
	void _move_last_key_to_cursor();
	void _queue_reset_key(const Ref<Animation> &in_reset, const SelectedKey &in_key, int &io_reset_tracks);
	void _add_reset_keys();
	bool _is_bakeable_track(int in_track) const;
	void _queue_bake_track(EditorUndoRedoManager *in_history, int in_track, double in_length, double in_step);
	void _bake_animation();
	void _optimize_animation();
	void _forget_undo_history();
	bool _cleanup_track(Animation &in_anim, int in_track);
	void _cleanup_animations();

protected:
	static void register_members();
	void _notification(int in_what);

public:
	// Public for use as signal callback.
	void _clear_selection(bool in_update = false);
	void _key_selected(int in_key, bool in_single, int in_track);
	void _key_deselected(int in_key, int in_track);

	enum {
		EDIT_COPY_TRACKS,
		EDIT_COPY_TRACKS_CONFIRM,
		EDIT_PASTE_TRACKS,
		EDIT_CUT_KEYS,
		EDIT_COPY_KEYS,
		EDIT_PASTE_KEYS,
		EDIT_SCALE_SELECTION,
		EDIT_SCALE_FROM_CURSOR,
		EDIT_SCALE_CONFIRM,
		EDIT_SET_START_OFFSET,
		EDIT_SET_END_OFFSET,
		EDIT_EASE_SELECTION,
		EDIT_EASE_CONFIRM,
		EDIT_DUPLICATE_SELECTED_KEYS,
		EDIT_DUPLICATE_SELECTION,
		EDIT_DUPLICATE_TRANSPOSED,
		EDIT_MOVE_FIRST_SELECTED_KEY_TO_CURSOR,
		EDIT_MOVE_LAST_SELECTED_KEY_TO_CURSOR,
		EDIT_ADD_RESET_KEY,
		EDIT_DELETE_SELECTION,
		EDIT_GOTO_NEXT_STEP,
		EDIT_GOTO_NEXT_STEP_TIMELINE_ONLY, // Next step without updating animation.
		EDIT_GOTO_PREV_STEP,
		EDIT_APPLY_RESET,
		EDIT_BAKE_ANIMATION,
		EDIT_BAKE_ANIMATION_CONFIRM,
		EDIT_OPTIMIZE_ANIMATION,
		EDIT_OPTIMIZE_ANIMATION_CONFIRM,
		EDIT_CLEAN_UP_ANIMATION,
		EDIT_CLEAN_UP_ANIMATION_CONFIRM,
		EDIT_GOTO_NEXT_KEYFRAME,
		EDIT_GOTO_PREV_KEYFRAME,
	};

	void add_track_edit_plugin(const Ref<AnimationTrackEditPlugin> &in_plugin);
	void remove_track_edit_plugin(const Ref<AnimationTrackEditPlugin> &in_plugin);

	void set_animation(const Ref<Animation> &in_anim, bool in_read_only);
	Ref<Animation> get_current_animation() const;
	void set_root(Entity *in_root);
	Entity *get_root() const;
	void update_keying();
	bool has_keying() const;

	Dictionary get_state() const;
	void set_state(const Dictionary &in_state_arg);
	void clear();

	void cleanup();

	void set_anim_pos(float in_pos_arg);
	void insert_node_value_key(Entity *in_node_arg, const String &in_property, bool in_only_if_exists = false, bool in_advance = false);
	void insert_value_key(const String &in_property, bool in_advance);
	void insert_transform_3d_key(Entity3D *in_node_arg, const String &in_sub, const Animation::TrackType in_type_arg, const Variant &in_value);
	bool has_transform_3d_track(Entity3D *in_node_arg, const String &in_sub, const Animation::TrackType in_type_arg);
	void make_insert_queue();
	void commit_insert_queue();
	// Recording keys what the user just changed, so it never asks first.
	void record_value(Entity *in_node, const String &in_property);
	void record_insert_queue();

	void show_dummy_player_warning(bool in_show);
	void show_inactive_player_warning(bool in_show);

	bool is_key_selected(int in_track, int in_key) const;
	bool is_selection_active() const;
	bool is_key_clipboard_active() const;
	bool is_moving_selection() const;
	bool is_snap_timeline_enabled() const;
	bool is_snap_keys_enabled() const;
	bool is_insert_at_current_time_enabled() const;
	void resolve_insertion_offset(float &out_offset_arg) const;
	bool is_bezier_editor_active() const;
	bool can_add_reset_key() const;
	void _on_filter_updated(const String &in_filter);
	float get_moving_selection_offset() const;
	float snap_time(float in_value, bool in_relative = false);
	float get_snap_unit();
	bool is_grouping_tracks();
	bool is_sorting_alphabetically();
	PackedStringArray get_selected_section() const;
	bool is_marker_selected(const StringName &in_marker) const;
	bool is_marker_moving_selection() const;
	float get_marker_moving_selection_offset() const;
	bool is_function_name_pressed();

	/** If `in_from_mouse_event` is `true`, handle Shift key presses for precise snapping. */
	void goto_prev_step(bool in_from_mouse_event);

	/** If `in_from_mouse_event` is `true`, handle Shift key presses for precise snapping. */
	void goto_next_step(bool in_from_mouse_event, bool in_timeline_only = false);

	bool is_read_only() const;
	bool is_global_library_read_only() const;
	void popup_read_only_dialog();

	AnimationTrackEditor();
	~AnimationTrackEditor();
};

// AnimationTrackKeyEditEditorPlugin

class AnimationTrackKeyEditEditor : public EditorProperty {
	ORBLIT_CLASS(AnimationTrackKeyEditEditor, EditorProperty);

	Ref<Animation> animation;
	int track = -1;
	real_t key_ofs = 0.0;
	bool use_fps = false;

	EditorSpinSlider *spinner = nullptr;

	struct KeyDataCache {
		real_t time = 0.0;
		float transition = 0.0;
		Variant value;
	} key_data_cache;

	void _time_edit_spun();
	void _time_edit_entered();
	void _time_edit_exited();
	void _queue_key_move(EditorUndoRedoManager *in_history, real_t in_new_time, int in_existing);
	void _queue_reselect(EditorUndoRedoManager *in_history, real_t in_new_time);

public:
	AnimationTrackKeyEditEditor(Ref<Animation> in_animation, int in_track, real_t in_key_ofs, bool in_use_fps);
};

// AnimationMarkerKeyEditEditorPlugin

class AnimationMarkerKeyEditEditor : public EditorProperty {
	ORBLIT_CLASS(AnimationMarkerKeyEditEditor, EditorProperty);

	Ref<Animation> animation;
	StringName marker_name;
	bool use_fps = false;

	EditorSpinSlider *spinner = nullptr;

	void _time_edit_exited();
	void _queue_marker_time_change(EditorUndoRedoManager *in_history, real_t in_new_time, real_t in_prev_time);

public:
	AnimationMarkerKeyEditEditor(Ref<Animation> in_animation, const StringName &in_name_arg, bool in_use_fps);
};
