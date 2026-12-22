/**************************************************************************/
/*  animation_bezier_editor.cpp                                           */

#include "animation_bezier_editor.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/themes/editor_scale.h"
// Names of the theme sections the draw code reads colors from.
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/editor_spin_slider.h"
#include "scene/ui/view_panner.h"

using AnimationBezierRules::CursorKind;

namespace {

Control::CursorShape get_shape_for_cursor_kind(CursorKind in_kind, Control::CursorShape in_fallback) {
	switch (in_kind) {
		case CursorKind::MOVE:
			return Control::CURSOR_MOVE;
		case CursorKind::FDIAG:
			return Control::CURSOR_FDIAGSIZE;
		case CursorKind::BDIAG:
			return Control::CURSOR_BDIAGSIZE;
		case CursorKind::HORIZONTAL:
			return Control::CURSOR_HSIZE;
		case CursorKind::VERTICAL:
			return Control::CURSOR_VSIZE;
		case CursorKind::NONE:
			break;
	}
	return in_fallback;
}

} //namespace

AnimationBezierTrackEdit::CurveView AnimationBezierTrackEdit::_get_view() const {
	CurveView view;
	view.name_limit = timeline->get_name_limit();
	view.scroll = timeline->get_value();
	view.scale = timeline->get_zoom_scale();
	view.height = get_size().height;
	view.v_scroll = timeline_v_scroll;
	view.v_zoom = timeline_v_zoom;
	return view;
}

AnimationBezierTrackEdit::SelectionTransform AnimationBezierTrackEdit::_get_pending_transform() const {
	if (key_drag.active) {
		return SelectionTransform::moved(key_drag.offset);
	}
	if (scale_drag.active) {
		return SelectionTransform::scaled(scale_drag.offset, scale_drag.pivot, scale_drag.scale);
	}
	return SelectionTransform();
}

real_t AnimationBezierTrackEdit::_snap_if_enabled(real_t in_time) const {
	const bool snapping = editor->snap_keys->is_pressed() && editor->step->get_value() != 0;
	return snapping ? editor->snap_time(in_time) : in_time;
}

real_t AnimationBezierTrackEdit::_get_insert_position(real_t in_ofs, bool in_ofs_valid) const {
	if (!in_ofs_valid) {
		return timeline->get_play_position();
	}
	return _snap_if_enabled(in_ofs);
}

real_t AnimationBezierTrackEdit::_get_selection_start_time() const {
	real_t earliest = 1e10;
	for (const IntPair &key : selection) {
		earliest = MIN(earliest, real_t(animation->track_get_key_time(key.first, key.second)));
	}
	return earliest;
}

void AnimationBezierTrackEdit::_setup_panner() {
	const ViewPanner::ControlScheme scheme = (ViewPanner::ControlScheme)GET_EDITOR_SETTING("editors/panning/animation_editors_panning_scheme").operator int();
	const bool simple = bool(GET_EDITOR_SETTING("editors/panning/simple_panning"));
	panner->setup(scheme, ED_GET_SHORTCUT("canvas_item_editor/pan_view"), simple);
	panner->setup_warped_panning(this, GET_EDITOR_SETTING("editors/panning/warped_mouse_panning"));
}

void AnimationBezierTrackEdit::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			_setup_panner();
		} break;

		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			if (EditorSettings::get_singleton()->check_changed_settings_in_group("editors/panning")) {
				_setup_panner();
			}
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			selected_icon = get_editor_theme_icon(CACHED_NAME("KeyBezierSelected"));
			bezier_handle_icon = get_editor_theme_icon(CACHED_NAME("KeyBezierHandle"));
			bezier_icon = get_editor_theme_icon(CACHED_NAME("KeyBezierPoint"));
		} break;

		case NOTIFICATION_DRAW: {
			_draw_editor();
		} break;
	}
}

Ref<Animation> AnimationBezierTrackEdit::get_animation() const {
	return animation;
}

void AnimationBezierTrackEdit::set_animation_and_track(const Ref<Animation> &in_animation, int in_track, bool in_read_only) {
	// Keys of another animation cannot stay selected.
	if (in_animation != animation) {
		selection.clear();
	}
	animation = in_animation;
	selected_track = in_track;
	read_only = in_read_only;
	queue_redraw();
}

Size2 AnimationBezierTrackEdit::get_minimum_size() const {
	return Size2(1, 1);
}

String AnimationBezierTrackEdit::get_tooltip(const Point2 &in_pos_arg) const {
	return Control::get_tooltip(in_pos_arg);
}

Control::CursorShape AnimationBezierTrackEdit::get_cursor_shape(const Point2 &in_pos_arg) const {
	const CursorShape plain = get_default_cursor_shape();

	if (box_drag.active || handle_drag.side != 0) {
		return plain;
	}
	if (!read_only) {
		for (const EditPoint &point : edit_points) {
			if (point.in_rect.has_point(in_pos_arg) || point.out_rect.has_point(in_pos_arg)) {
				return plain;
			}
		}
	}

	if (scale_drag.active) {
		const CursorKind scaling = AnimationBezierRules::get_scaling_cursor(scale_drag.sides);
		if (scaling != CursorKind::NONE) {
			return get_shape_for_cursor_kind(scaling, plain);
		}
	}

	if (!selection_handles_rect.has_point(in_pos_arg)) {
		return plain;
	}
	const Vector2i rel_pos = in_pos_arg - selection_rect.position;
	return get_shape_for_cursor_kind(AnimationBezierRules::get_hover_cursor(rel_pos, selection_rect.size), plain);
}

void AnimationBezierTrackEdit::set_timeline(AnimationTimelineEdit *in_timeline) {
	timeline = in_timeline;
	timeline->connect("zoom_changed", member_callable(this, &AnimationBezierTrackEdit::_zoom_changed));
	timeline->connect("name_limit_changed", member_callable(this, &AnimationBezierTrackEdit::_zoom_changed));
}

void AnimationBezierTrackEdit::set_editor(AnimationTrackEditor *in_editor_arg) {
	editor = in_editor_arg;
	connect("clear_selection", member_callable(editor, &AnimationTrackEditor::_clear_selection).bind(false));
	connect("select_key", member_callable(editor, &AnimationTrackEditor::_key_selected), CONNECT_DEFERRED);
	connect("deselect_key", member_callable(editor, &AnimationTrackEditor::_key_deselected), CONNECT_DEFERRED);
}

void AnimationBezierTrackEdit::set_root(Entity *in_root) {
	root = in_root;
}

void AnimationBezierTrackEdit::_zoom_changed() {
	play_position->queue_redraw();
	queue_redraw();
}

void AnimationBezierTrackEdit::_play_position_draw() {
	if (animation.is_null() || play_position_pos < 0) {
		return;
	}

	const CurveView view = _get_view();
	const int column = view.get_x(play_position_pos);
	const bool in_view = column >= view.name_limit && column < get_size().width;
	if (!in_view) {
		return;
	}

	const Color accent = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
	const int bottom = get_size().height;
	play_position->draw_line(Point2(column, 0), Point2(column, bottom), accent, Math::round(2 * EDSCALE));
}

void AnimationBezierTrackEdit::set_play_position(real_t in_pos_arg) {
	play_position_pos = in_pos_arg;
	play_position->queue_redraw();
}

void AnimationBezierTrackEdit::update_play_position() {
	// The line is a child control, so only it needs to be redrawn.
	play_position->queue_redraw();
}

void AnimationBezierTrackEdit::_pan_callback(Vector2 in_scroll_vec, Ref<InputEvent> in_event) {
	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_null()) {
		return;
	}

	if (motion->get_position().x > timeline->get_name_limit()) {
		timeline_v_scroll = CLAMP(timeline_v_scroll + in_scroll_vec.y * timeline_v_zoom, -100000, 100000);
		timeline->set_value(timeline->get_value() - in_scroll_vec.x / timeline->get_zoom_scale());
	} else {
		track_v_scroll = CLAMP(track_v_scroll + in_scroll_vec.y, -track_v_scroll_max, 0);
	}
	queue_redraw();
}

void AnimationBezierTrackEdit::_zoom_callback(float in_zoom_factor, Vector2 in_origin, Ref<InputEvent> in_event) {
	const float old_v_zoom = timeline_v_zoom;
	const Ref<InputEventWithModifiers> modifiers = in_event;
	const bool vertical_only = modifiers.is_valid() && modifiers->is_alt_pressed();

	if (vertical_only) {
		timeline_v_zoom = CLAMP(timeline_v_zoom / in_zoom_factor, 0.000001, 100000);
	} else {
		const bool zooming_in = in_zoom_factor > 1.0;
		timeline->_zoom_callback(zooming_in ? AnimationTimelineEdit::SCROLL_ZOOM_FACTOR_IN : AnimationTimelineEdit::SCROLL_ZOOM_FACTOR_OUT, in_origin, in_event);
	}

	// Keep the value under the pointer where it was.
	timeline_v_scroll += (in_origin.y - get_size().y / 2.0) * (timeline_v_zoom - old_v_zoom);
	queue_redraw();
}

void AnimationBezierTrackEdit::_clear_selection() {
	selection.clear();
	emit_signal(CACHED_NAME("clear_selection"));
	queue_redraw();
}

void AnimationBezierTrackEdit::_clear_selection_for_anim(const Ref<Animation> &in_anim) {
	const bool same_animation = animation == in_anim;
	if (!same_animation || !is_visible()) {
		return;
	}
	_clear_selection();
}

void AnimationBezierTrackEdit::_select_at_anim(const Ref<Animation> &in_anim, int in_track, real_t in_pos_arg, bool in_single) {
	const bool same_animation = animation == in_anim;
	if (!same_animation || !is_visible()) {
		return;
	}

	const int key = animation->track_find_key(in_track, in_pos_arg, Animation::FIND_MODE_APPROX);
	if (key < 0) {
		return;
	}

	selection.insert(IntPair(in_track, key));
	emit_signal(CACHED_NAME("select_key"), key, in_single, in_track);
	queue_redraw();
}

void AnimationBezierTrackEdit::_toggle_key_selection(const IntPair &in_key, bool in_deselectable) {
	if (!selection.has(in_key)) {
		_select_at_anim(animation, in_key.first, animation->track_get_key_time(in_key.first, in_key.second), false);
	} else if (in_deselectable) {
		selection.erase(in_key);
		emit_signal(CACHED_NAME("deselect_key"), in_key.second, in_key.first);
	}
	queue_redraw();
	key_drag.single_pick = IntPair(-1, -1);
}

void AnimationBezierTrackEdit::_pick_key(const IntPair &in_key, const Point2 &in_pos, bool in_deselectable) {
	const bool already_selected = selection.has(in_key);

	if (in_deselectable) {
		key_drag.pending = true;
		key_drag.from_key = in_key.second;
		key_drag.from_track = in_key.first;
		key_drag.mouse_begin = in_pos;
		key_drag.offset = Vector2();
		key_drag.active = !already_selected;
		key_drag.single_pick = in_key;

		handle_drag.track = in_key.first;
		handle_drag.left = animation->bezier_track_get_key_in_handle(in_key.first, in_key.second);
		handle_drag.right = animation->bezier_track_get_key_out_handle(in_key.first, in_key.second);
	}

	set_animation_and_track(animation, in_key.first, read_only);
	if (!selection.has(in_key)) {
		selection.clear();
		_select_at_anim(animation, in_key.first, animation->track_get_key_time(in_key.first, in_key.second), true);
	}
}

bool AnimationBezierTrackEdit::_try_select_at_ui_pos(const Point2 &in_pos_arg, bool in_aggregate, bool in_deselectable) {
	for (const EditPoint &point : edit_points) {
		if (!point.point_rect.has_point(in_pos_arg)) {
			continue;
		}

		const IntPair key(point.track, point.key);
		if (in_aggregate) {
			_toggle_key_selection(key, in_deselectable);
		} else {
			_pick_key(key, in_pos_arg, in_deselectable);
		}
		return true;
	}
	return false;
}

float AnimationBezierTrackEdit::get_bezier_key_value(Array in_bezier_key_array) {
	return in_bezier_key_array[0];
}

void AnimationBezierTrackEdit::_bezier_track_insert_key_at_anim(const Ref<Animation> &in_anim, int in_track, double in_time, real_t in_value, const Vector2 &in_in_handle, const Vector2 &in_out_handle, const Animation::HandleMode in_handle_mode, Animation::HandleSetMode in_handle_set_mode) {
	const int key = in_anim->bezier_track_insert_key(in_track, in_time, in_value, in_in_handle, in_out_handle);
	in_anim->bezier_track_set_key_handle_mode(in_track, key, in_handle_mode, in_handle_set_mode);
}

void AnimationBezierTrackEdit::_track_remove_key_at_time_if_exists(const Ref<Animation> &in_anim, int in_track, double in_time) {
	const int key = in_anim->track_find_key(in_track, in_time, Animation::FIND_MODE_APPROX);
	if (key != -1) {
		in_anim->track_remove_key(in_track, key);
	}
}

void AnimationBezierTrackEdit::register_members() {
	ClassRegistry::bind_method(D_METHOD("_clear_selection"), &AnimationBezierTrackEdit::_clear_selection);
	ClassRegistry::bind_method(D_METHOD("_clear_selection_for_anim"), &AnimationBezierTrackEdit::_clear_selection_for_anim);
	ClassRegistry::bind_method(D_METHOD("_select_at_anim"), &AnimationBezierTrackEdit::_select_at_anim);
	ClassRegistry::bind_method(D_METHOD("_update_hidden_tracks_after"), &AnimationBezierTrackEdit::_update_hidden_tracks_after);
	ClassRegistry::bind_method(D_METHOD("_update_locked_tracks_after"), &AnimationBezierTrackEdit::_update_locked_tracks_after);
	ClassRegistry::bind_method(D_METHOD("_lock_track"), &AnimationBezierTrackEdit::_lock_track);
	ClassRegistry::bind_method(D_METHOD("_hide_track"), &AnimationBezierTrackEdit::_hide_track);
	ClassRegistry::bind_method(D_METHOD("_bezier_track_insert_key_at_anim"), &AnimationBezierTrackEdit::_bezier_track_insert_key_at_anim, DEFVAL(Animation::HANDLE_SET_MODE_NONE));
	ClassRegistry::bind_method(D_METHOD("_track_remove_key_at_time_if_exists"), &AnimationBezierTrackEdit::_track_remove_key_at_time_if_exists);

	// The track editor listens to these to keep its own key selection in step.
	ADD_SIGNAL(MethodInfo("select_key", PropertyInfo(Variant::INT, "index"), PropertyInfo(Variant::BOOL, "single"), PropertyInfo(Variant::INT, "track")));
	ADD_SIGNAL(MethodInfo("deselect_key", PropertyInfo(Variant::INT, "index"), PropertyInfo(Variant::INT, "track")));
	ADD_SIGNAL(MethodInfo("clear_selection"));
	// A double click on the curves moves the play position.
	ADD_SIGNAL(MethodInfo("timeline_changed", PropertyInfo(Variant::FLOAT, "position"), PropertyInfo(Variant::BOOL, "timeline_only")));
}

AnimationBezierTrackEdit::AnimationBezierTrackEdit() {
	set_focus_mode(FOCUS_CLICK);
	set_clip_contents(true);

	panner.instantiate();
	panner->set_callbacks(member_callable(this, &AnimationBezierTrackEdit::_pan_callback), member_callable(this, &AnimationBezierTrackEdit::_zoom_callback));

	play_position = heap_new(Control);
	play_position->set_mouse_filter(MOUSE_FILTER_PASS);
	// The anchors need the parent, so the child is added before they are set.
	add_child(play_position);
	play_position->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	play_position->connect(SCENE_NAME(draw), member_callable(this, &AnimationBezierTrackEdit::_play_position_draw));

	// Shortcuts that only act while the bezier view has focus.
	ED_SHORTCUT("animation_bezier_editor/focus", TTRC("Focus"), Key::F);
	ED_SHORTCUT("animation_bezier_editor/select_all_keys", TTRC("Select All Keys"), KeyModifierMask::CMD_OR_CTRL | Key::A);
	ED_SHORTCUT("animation_bezier_editor/deselect_all_keys", TTRC("Deselect All Keys"), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT | Key::A);

	menu = heap_new(PopupMenu);
	add_child(menu);
	menu->connect(SCENE_NAME(id_pressed), member_callable(this, &AnimationBezierTrackEdit::_menu_selected));
}
