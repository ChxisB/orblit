/**************************************************************************/
/*  animation_bezier_editor.h                                             */

#pragma once

#include "core/containers/rb_map.h"
#include "core/containers/rb_set.h"
#include "editor/animation/animation_bezier_rules.h"
#include "editor/animation/animation_track_editor.h"

// Pans and zooms the view with the mouse, kept as a member below.
class ViewPanner;

class AnimationBezierTrackEdit : public Control {
	ORBLIT_CLASS(AnimationBezierTrackEdit, Control);

	typedef AnimationBezierRules::CurveView CurveView;
	typedef AnimationBezierRules::SelectionTransform SelectionTransform;

	// A key is named by its track and its index in that track.
	typedef Pair<int, int> IntPair;
	typedef RBSet<IntPair> SelectionSet;

	// Ids of the entries in the context menu.
	enum {
		MENU_KEY_INSERT,
		MENU_KEY_DELETE,
		MENU_KEY_DUPLICATE,
		MENU_KEY_COPY,
		MENU_KEY_CUT,
		MENU_KEY_PASTE,
		MENU_KEY_SET_HANDLE_LINEAR,
		MENU_KEY_SET_HANDLE_FREE,
		MENU_KEY_SET_HANDLE_MIRRORED,
		MENU_KEY_SET_HANDLE_BALANCED,
		MENU_KEY_SET_HANDLE_AUTO_MIRRORED,
		MENU_KEY_SET_HANDLE_AUTO_BALANCED,
	};

	// The buttons at the right end of a track row and of a node row.
	enum RowIcon {
		REMOVE_ICON,
		LOCK_ICON,
		SOLO_ICON,
		VISIBILITY_ICON,
	};

	// The pixels where the key and its two handles can be grabbed. A handle that is out of view or
	// hidden by a linear key keeps an empty rect.
	struct EditPoint {
		int track = 0;
		int key = 0;
		Rect2 out_rect;
		Rect2 in_rect;
		Rect2 point_rect;
	};

	// The tracks that hang off one node, in the order their first track appears.
	struct TrackGroup {
		String base_path;
		Vector<int> tracks;
	};

	// Both handles of a key as they are shown right now.
	struct HandlePair {
		Vector2 in_handle;
		Vector2 out_handle;
	};

	// A key that a move or scale overwrites, which an undo has to bring back.
	struct AnimMoveRestore {
		int track = 0;
		double time = 0;
		Variant key;
		Animation::HandleMode handle_mode = Animation::HANDLE_MODE_FREE;
	};

	// A key picked up, either to move the selection or to select it on release.
	struct KeyDrag {
		bool pending = false;
		bool active = false;
		bool inserted_key = false;
		Point2 mouse_begin;
		int from_key = 0;
		int from_track = 0;
		Vector2 offset;
		IntPair single_pick;
	};

	struct BoxDrag {
		bool pending = false;
		bool active = false;
		bool additive = false;
		Vector2 from;
		Vector2 to;
	};

	// The sides of the selection box that are grabbed hold -1 or 1 on their axis.
	struct ScaleDrag {
		bool active = false;
		Vector2i sides;
		Vector2 scale = Vector2(1, 1);
		Vector2 offset;
		Point2 pivot;
	};

	// `side` is -1 for the in handle, 1 for the out handle and 0 while no handle moves.
	struct HandleDrag {
		int side = 0;
		int key = 0;
		int track = 0;
		Vector2 left;
		Vector2 right;
	};

	// Where the four buttons at the right end of a row sit.
	struct RowIconRects {
		Rect2 remove;
		Rect2 lock;
		Rect2 visibility;
		Rect2 solo;
	};

	// Keys of one track in the order they are drawn, which a drag in progress can change.
	typedef RBMap<real_t, int> KeyOrder;

	struct DrawContext;

	AnimationTrackEditor *editor = nullptr;
	AnimationTimelineEdit *timeline = nullptr;
	Entity *root = nullptr;
	PopupMenu *menu = nullptr;
	Ref<ViewPanner> panner;

	// Its own control, so a moving play position redraws only a line and not the whole view.
	Control *play_position = nullptr;
	// Seconds into the animation, or below zero when no position is shown.
	real_t play_position_pos = 0;

	Ref<Animation> animation;
	bool read_only = false;
	bool is_filtered = false;
	// The track whose curve is edited. Keys of the other tracks can still be picked.
	int selected_track = -1;

	// Taken from the editor theme whenever it changes.
	Ref<Texture2D> selected_icon;
	Ref<Texture2D> bezier_handle_icon;
	Ref<Texture2D> bezier_icon;

	// What the last draw put on screen, for hit tests.
	RBMap<int, Rect2> subtracks;
	RBMap<String, RBMap<int, Rect2>> node_icons;
	RBMap<int, RBMap<int, Rect2>> subtrack_icons;
	Vector<EditPoint> edit_points;
	Rect2 selection_rect;
	Rect2 selection_handles_rect;

	HashSet<int> locked_tracks;
	HashSet<int> hidden_tracks;

	// The track list scrolls on its own, apart from the curves.
	float track_v_scroll_max = 0;
	float track_v_scroll = 0;
	// The curves scroll and zoom vertically, as units per pixel.
	float timeline_v_zoom = 1;
	float timeline_v_scroll = 0;

	SelectionSet selection;
	Vector2 menu_insert_key;

	KeyDrag key_drag;
	BoxDrag box_drag;
	ScaleDrag scale_drag;
	HandleDrag handle_drag;

	CurveView _get_view() const;
	SelectionTransform _get_pending_transform() const;
	real_t _snap_if_enabled(real_t in_time) const;
	real_t _get_insert_position(real_t in_ofs, bool in_ofs_valid) const;
	real_t _get_selection_start_time() const;

	void _setup_panner();
	void _zoom_changed();
	void _pan_callback(Vector2 in_scroll_vec, Ref<InputEvent> in_event);
	void _zoom_callback(float in_zoom_factor, Vector2 in_origin, Ref<InputEvent> in_event);
	void _play_position_draw();

	bool _is_track_displayed(int in_track_index);
	bool _is_track_curves_displayed(int in_track_index);
	Vector<TrackGroup> _get_track_groups();
	Vector<int> _find_tracks_on_path(const String &in_path) const;
	bool _select_first_bezier_track_outside(const HashSet<int> &in_excluded);
	void _select_first_track_of_selected_node();
	void _zoom_vertically(real_t in_minimum_value, real_t in_maximum_value);
	void _update_locked_tracks_after(int in_track);
	void _update_hidden_tracks_after(int in_track);
	bool _lock_track(int in_track);
	bool _unlock_track(int in_track);
	bool _hide_track(int in_track);
	bool _show_track(int in_track);

	void _clear_selection();
	void _clear_selection_for_anim(const Ref<Animation> &in_anim);
	void _select_at_anim(const Ref<Animation> &in_anim, int in_track, real_t in_pos_arg, bool in_single);
	bool _try_select_at_ui_pos(const Point2 &in_pos_arg, bool in_aggregate, bool in_deselectable);
	void _toggle_key_selection(const IntPair &in_key, bool in_deselectable);
	void _pick_key(const IntPair &in_key, const Point2 &in_pos, bool in_deselectable);
	void _change_selected_keys_handle_mode(Animation::HandleMode in_mode, bool in_auto = false);

	// Drawing. The editor draws top to bottom in the order of these calls.
	DrawContext _make_draw_context();
	void _draw_editor();
	void _draw_frame(const DrawContext &in_ctx);
	void _draw_marker_section(const DrawContext &in_ctx);
	void _draw_marker_lines(const DrawContext &in_ctx);
	void _draw_track_list(DrawContext &in_ctx);
	void _draw_node_row(DrawContext &in_ctx, const TrackGroup &in_group);
	void _draw_track_rows(DrawContext &in_ctx, const TrackGroup &in_group);
	void _draw_row_buttons(const DrawContext &in_ctx, const RowIconRects &in_rects, bool in_locked, bool in_hidden, const Color &in_modulate);
	RowIconRects _get_row_icon_rects(const DrawContext &in_ctx, int in_row_top) const;
	static RBMap<int, Rect2> _make_icon_map(const RowIconRects &in_rects);
	void _draw_guides(const DrawContext &in_ctx);
	void _draw_curves(const DrawContext &in_ctx);
	void _draw_key_widgets(DrawContext &in_ctx, LocalVector<Point2> &out_selected_pos);
	void _draw_key_widgets_of(DrawContext &in_ctx, int in_track, int in_key, bool in_curve_shown, LocalVector<Point2> &out_selected_pos);
	void _draw_key_point(DrawContext &in_ctx, EditPoint &io_point, const Vector2 &in_pos, const Vector2 &in_key, bool in_selected);
	void _draw_handle_icon(const DrawContext &in_ctx, Rect2 &out_rect, const Vector2 &in_center);
	void _draw_selection_box(const DrawContext &in_ctx, const LocalVector<Point2> &in_selected_pos);
	void _draw_box_selection();
	void _draw_line_clipped(const Vector2 &in_from, const Vector2 &in_to, const Color &in_color, int in_clip_left, int in_clip_right);
	void _draw_track(int in_track, const Color &in_color);
	void _draw_bezier_segment(const Vector2 &in_start, const Vector2 &in_end, const Vector2 &in_out_handle, const Vector2 &in_in_handle, const Color &in_color);
	Vector2 _get_displayed_key(int in_track, int in_key, const SelectionTransform &in_pending) const;
	HandlePair _get_displayed_handles(int in_track, int in_key) const;
	void _apply_auto_handles_to_inserted_key(int in_track, int in_key, real_t in_time, real_t in_value, HandlePair &io_handles) const;
	void _apply_auto_handles_to_segment(int in_track, const KeyOrder::Element *in_element, const Vector2 &in_start, const Vector2 &in_end, HandlePair &io_handles) const;
	KeyOrder _get_key_order(int in_track, const SelectionTransform &in_pending) const;
	Rect2 _get_box_selection_rect() const;
	void _move_selected_track_points_first();

	// Input. A mouse event goes through the press, release and motion steps below.
	void _handle_edit_shortcuts(const Ref<InputEvent> &in_event);
	bool _handle_view_shortcuts(const Ref<InputEvent> &in_event);
	void _focus_keys();
	void _select_all_keys();
	void _show_context_menu(const Ref<InputEventMouseButton> &in_event);
	void _fill_context_menu(bool in_has_keys);
	void _menu_selected(int in_index);
	void _insert_key_at_menu_position(real_t in_time);
	void _press_left(const Ref<InputEventMouseButton> &in_event);
	bool _click_track_icon(const Point2 &in_pos);
	bool _click_node_icon(const Point2 &in_pos);
	void _apply_track_icon(int in_track, int in_icon);
	void _apply_node_icon(const String &in_path, int in_icon);
	void _remove_track(int in_track);
	void _remove_tracks_on_path(const String &in_path);
	void _reselect_after_removal();
	void _solo_track(int in_track);
	void _solo_tracks_on_path(const String &in_path);
	void _toggle_locks_on_path(const String &in_path);
	void _toggle_visibility_on_path(const String &in_path);
	bool _is_shown_bezier(int in_track) const;
	bool _start_handle_drag(const Point2 &in_pos);
	void _start_box_scale(const Point2 &in_pos);
	void _insert_key_with_drag(const Point2 &in_pos);
	void _release_left(const Ref<InputEventMouseButton> &in_event);
	void _finish_box_select(const Point2 &in_pos);
	void _select_track_at_curve(const Point2 &in_pos);
	void _finish_key_drag();
	void _finish_scale_drag();
	void _finish_handle_drag();
	void _drag_keys(const Ref<InputEventMouseMotion> &in_event);
	void _drag_box(const Ref<InputEventMouseMotion> &in_event);
	void _drag_scale(const Ref<InputEventMouseMotion> &in_event);
	void _drag_handle(const Ref<InputEventMouseMotion> &in_event);

	// Undo actions. Each queues the calls for both directions and the caller commits.
	Vector<IntPair> _get_selection_descending() const;
	void _commit_key_move();
	void _commit_key_scale();
	void _add_key_removals(EditorUndoRedoManager *in_undo_redo, const Vector<IntPair> &in_keys);
	void _add_overlap_removals(EditorUndoRedoManager *in_undo_redo, const Vector<IntPair> &in_keys, const SelectionTransform &in_transform, Vector<AnimMoveRestore> &out_restores);
	void _add_transformed_insertions(EditorUndoRedoManager *in_undo_redo, const Vector<IntPair> &in_keys, const SelectionTransform &in_transform, bool in_inserted_key);
	void _add_key_restores(EditorUndoRedoManager *in_undo_redo, const Vector<IntPair> &in_keys);
	void _add_overlap_restores(EditorUndoRedoManager *in_undo_redo, const Vector<AnimMoveRestore> &in_restores);
	void _add_reselection(EditorUndoRedoManager *in_undo_redo, const Vector<IntPair> &in_keys, const SelectionTransform &in_transform);
	void _add_selection_replacement(EditorUndoRedoManager *in_undo_redo, const List<Pair<int, real_t>> &in_new_selection);
	void _add_track_key_reinsertion(EditorUndoRedoManager *in_undo_redo, int in_track, int in_key);
	void _add_key_frame_refresh(EditorUndoRedoManager *in_undo_redo);
	void _commit_and_redraw(EditorUndoRedoManager *in_undo_redo);

protected:
	static void register_members();
	void _notification(int in_what);

public:
	static float get_bezier_key_value(Array in_bezier_key_array);

	virtual String get_tooltip(const Point2 &in_pos_arg) const override;
	virtual Size2 get_minimum_size() const override;
	virtual CursorShape get_cursor_shape(const Point2 &in_pos_arg) const override;
	virtual void gui_input(const Ref<InputEvent> &in_event) override;

	Ref<Animation> get_animation() const;
	void set_animation_and_track(const Ref<Animation> &in_animation, int in_track, bool in_read_only);
	void set_timeline(AnimationTimelineEdit *in_timeline);
	void set_editor(AnimationTrackEditor *in_editor_arg);
	void set_root(Entity *in_root);
	void set_filtered(bool in_filtered);
	void auto_fit_vertically();

	void set_play_position(real_t in_pos_arg);
	void update_play_position();

	void duplicate_selected_keys(real_t in_ofs, bool in_ofs_valid);
	void copy_selected_keys(bool in_cut);
	void paste_keys(real_t in_ofs, bool in_ofs_valid);
	void delete_selection();

	void _bezier_track_insert_key_at_anim(const Ref<Animation> &in_anim, int in_track, double in_time, real_t in_value, const Vector2 &in_in_handle, const Vector2 &in_out_handle, const Animation::HandleMode in_handle_mode, Animation::HandleSetMode in_handle_set_mode = Animation::HANDLE_SET_MODE_NONE);
	void _track_remove_key_at_time_if_exists(const Ref<Animation> &in_anim, int in_track, double in_time);

	AnimationBezierTrackEdit();
};
