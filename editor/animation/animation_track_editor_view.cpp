/**************************************************************************/
/*  animation_track_editor_view.cpp                                       */

#include "editor/animation/animation_bezier_editor.h"
#include "editor/animation/animation_track_editor.h"
#include "editor/editor_string_names.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/button.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/scroll_container.h"
#include "scene/ui/view_panner.h"

void AnimationTrackEditor::_redraw_tracks() {
	for (AnimationTrackEdit *track_edit : track_edits) {
		track_edit->queue_redraw();
	}
}

void AnimationTrackEditor::_redraw_groups() {
	for (AnimationTrackEditGroup *group : groups) {
		group->queue_redraw();
	}
}

int AnimationTrackEditor::_get_track_selected() {
	for (AnimationTrackEdit *track_edit : track_edits) {
		if (track_edit->has_focus()) {
			return track_edit->get_track();
		}
	}
	return -1;
}

void AnimationTrackEditor::_track_grab_focus(int in_track) {
	// Focus stays where it is unless it already sits on a track row.
	if (!Object::cast_to<AnimationTrackEdit>(get_viewport()->gui_get_focus_owner())) {
		return;
	}
	for (AnimationTrackEdit *track_edit : track_edits) {
		if (track_edit->get_track() == in_track) {
			track_edit->grab_focus();
		}
	}
}

void AnimationTrackEditor::_box_selection_draw() {
	const Rect2 box = Rect2(Point2(), box_selection->get_size());
	box_selection->draw_rect(box, get_theme_color(CACHED_NAME("box_selection_fill_color"), EditorStringName(Editor)));
	box_selection->draw_rect(box, get_theme_color(CACHED_NAME("box_selection_stroke_color"), EditorStringName(Editor)), false, Math::round(EDSCALE));
}

void AnimationTrackEditor::_set_box_selection_rect(Vector2 in_from, Vector2 in_to) {
	if (in_from.x > in_to.x) {
		SWAP(in_from.x, in_to.x);
	}
	if (in_from.y > in_to.y) {
		SWAP(in_from.y, in_to.y);
	}

	const Rect2 rect(in_from, in_to - in_from);
	box_selection->set_rect(Rect2(in_from - scroll->get_global_position(), rect.get_size()));
	box_select_rect = rect;
}

void AnimationTrackEditor::_start_box_selection(const Ref<InputEventMouseButton> &in_press) {
	box_selecting = true;
	box_selecting_from = scroll->get_global_transform().xform(in_press->get_position());
	box_select_rect = Rect2();
}

void AnimationTrackEditor::_finish_box_selection(const Ref<InputEventMouseButton> &in_release) {
	const bool additive = in_release->is_command_or_control_pressed();
	if (box_selection->is_visible_in_stage()) {
		// The box only selects when the pointer moved far enough to show it.
		for (AnimationTrackEdit *track_edit : track_edits) {
			// Collapsed rows are not part of the selection.
			if (!track_edit->is_visible_in_stage()) {
				continue;
			}
			Rect2 local_rect = box_select_rect;
			local_rect.position -= track_edit->get_global_position();
			track_edit->append_to_selection(local_rect, additive);
		}

		// Shortcuts need a focused row, so the last one takes the focus.
		if (_get_track_selected() == -1 && track_edits.size() > 0) {
			track_edits[track_edits.size() - 1]->grab_focus();
		}
	} else if (!additive && !in_release->is_shift_pressed()) {
		_clear_selection(true);
	}

	box_selection->hide();
	box_selecting = false;
}

void AnimationTrackEditor::_update_box_selection(const Ref<InputEventMouseMotion> &in_motion) {
	if (!in_motion->get_button_mask().has_flag(MouseButtonMask::LEFT)) {
		box_selection->hide();
		box_selecting = false;
		return;
	}

	if (!box_selection->is_visible_in_stage()) {
		if (!in_motion->is_command_or_control_pressed() && !in_motion->is_shift_pressed()) {
			_clear_selection(true);
		}
		box_selection->show();
	}

	box_selecting_to = scroll->get_global_transform().xform(in_motion->get_position());
	_set_box_selection_rect(box_selecting_from, box_selecting_to);
}

void AnimationTrackEditor::_scroll_input(const Ref<InputEvent> &in_event) {
	if (!box_selecting && panner->gui_input(in_event, scroll->get_global_rect())) {
		scroll->accept_event();
		return;
	}

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid() && button->get_button_index() == MouseButton::LEFT) {
		if (button->is_pressed()) {
			_start_box_selection(button);
		} else if (box_selecting) {
			_finish_box_selection(button);
		}
	}

	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_valid() && box_selecting) {
		_update_box_selection(motion);
	}
}

void AnimationTrackEditor::_scroll_changed(const Vector2 &in_val) {
	if (box_selecting) {
		// The box is anchored to the content, so scrolling moves its start point.
		box_selecting_from -= in_val - prev_scroll_position;
		_set_box_selection_rect(box_selecting_from, box_selecting_to);
	}
	prev_scroll_position = in_val;
}

void AnimationTrackEditor::_v_scroll_changed(float in_val) {
	_scroll_changed(Vector2(prev_scroll_position.x, in_val));
}

void AnimationTrackEditor::_h_scroll_changed(float in_val) {
	_scroll_changed(Vector2(in_val, prev_scroll_position.y));
}

void AnimationTrackEditor::_pan_callback(Vector2 in_scroll_vec, Ref<InputEvent> in_event) {
	const Ref<InputEventWithModifiers> modifiers = in_event;
	if (!modifiers.is_valid() || !modifiers->is_alt_pressed()) {
		timeline->set_value(timeline->get_value() - in_scroll_vec.x / timeline->get_zoom_scale());
		scroll->set_v_scroll(scroll->get_v_scroll() - in_scroll_vec.y);
		return;
	}

	// Alt and the wheel scrub the timeline one step at a time.
	if (in_scroll_vec.x < 0 || in_scroll_vec.y < 0) {
		goto_prev_step(true);
	} else {
		goto_next_step(true);
	}
}

void AnimationTrackEditor::_zoom_callback(float in_zoom_factor, Vector2 in_origin, Ref<InputEvent> in_event) {
	timeline->_zoom_callback(in_zoom_factor, in_origin, in_event);
}

int AnimationTrackEditor::_find_first_bezier_track() const {
	for (int track = 0; track < animation->get_track_count(); ++track) {
		if (animation->track_get_type(track) == Animation::TYPE_BEZIER) {
			return track;
		}
	}
	return -1;
}

void AnimationTrackEditor::_toggle_bezier_edit() {
	if (bezier_mc->is_visible()) {
		_cancel_bezier_edit();
		return;
	}
	const int track = _find_first_bezier_track();
	if (track != -1) {
		_bezier_edit(track);
	}
}

// The curve editor takes the place of the track rows, and the fit button follows it.
void AnimationTrackEditor::_set_bezier_mode(bool in_active) {
	bezier_mc->set_visible(in_active);
	box_selection_container->set_visible(!in_active);
	auto_fit->set_visible(!in_active);
	auto_fit_bezier->set_visible(in_active);
}

void AnimationTrackEditor::_cancel_bezier_edit() {
	_set_bezier_mode(false);
	bezier_edit_icon->set_pressed(false);
}

void AnimationTrackEditor::_bezier_edit(int in_for_track) {
	// The bezier editor keeps its own key selection.
	_clear_selection();
	bezier_edit->set_root(root);
	bezier_edit->set_animation_and_track(animation, in_for_track, read_only);
	_set_bezier_mode(true);
}

void AnimationTrackEditor::_bezier_track_set_key_handle_mode(Animation *in_anim, int in_track, int in_index, Animation::HandleMode in_mode, Animation::HandleSetMode in_set_mode) {
	RETURN_IF_NULL(in_anim);
	in_anim->bezier_track_set_key_handle_mode(in_track, in_index, in_mode, in_set_mode);
}

void AnimationTrackEditor::_bezier_track_set_key_handle_mode_at_time(Animation *in_anim, int in_track, float in_time, Animation::HandleMode in_mode, Animation::HandleSetMode in_set_mode) {
	RETURN_IF_NULL(in_anim);
	const int index = in_anim->track_find_key(in_track, in_time, Animation::FIND_MODE_APPROX);
	RETURN_IF(index < 0);
	_bezier_track_set_key_handle_mode(in_anim, in_track, index, in_mode, in_set_mode);
}

bool AnimationTrackEditor::is_function_name_pressed() {
	return function_name_toggler->is_pressed();
}

bool AnimationTrackEditor::is_sorting_alphabetically() {
	return alphabetic_sorting->is_pressed();
}

bool AnimationTrackEditor::is_grouping_tracks() {
	// The toggle is off while the editor is still being built.
	return view_group && !view_group->is_pressed();
}

bool AnimationTrackEditor::is_bezier_editor_active() const {
	return bezier_mc->is_visible();
}

void AnimationTrackEditor::_view_group_toggle() {
	_update_tracks();
	const char *icon = view_group->is_pressed() ? "AnimationTrackList" : "AnimationTrackGroup";
	view_group->set_button_icon(get_editor_theme_icon(StringName(icon)));
	bezier_edit->set_filtered(selected_filter->is_pressed());
}

void AnimationTrackEditor::_toggle_function_names() {
	_redraw_tracks();
}

void AnimationTrackEditor::_name_limit_changed() {
	_redraw_tracks();
}

void AnimationTrackEditor::_update_scroll(double) {
	_redraw_tracks();
	_redraw_groups();
	marker_edit->queue_redraw();
}

void AnimationTrackEditor::_selection_changed() {
	// With the selection filter on, the rows themselves depend on the selection.
	if (selected_filter->is_pressed()) {
		_update_tracks();
		return;
	}
	_redraw_tracks();
	_redraw_groups();
}

void AnimationTrackEditor::_auto_fit() {
	timeline->auto_fit();
}

void AnimationTrackEditor::_auto_fit_bezier() {
	_auto_fit();
	if (bezier_mc->is_visible()) {
		bezier_edit->auto_fit_vertically();
	}
}

void AnimationTrackEditor::_update_timeline_margins() {
	const StringName margins_type = CACHED_NAME("AnimationTrackMargins");
	int left = timeline_mc->get_theme_constant(CACHED_NAME("margin_left"), margins_type);
	const int right = timeline_mc->get_theme_constant(CACHED_NAME("margin_right"), margins_type);

	// A right-to-left layout puts the scrollbar on the left, so the timeline cursor shifts with it.
	const ScrollBar *v_bar = scroll->get_v_scroll_bar();
	if (v_bar->is_visible() && is_layout_rtl()) {
		left += v_bar->get_minimum_size().width;
	}

	timeline_mc->add_theme_constant_override(CACHED_NAME("margin_left"), left);
	timeline_mc->add_theme_constant_override(CACHED_NAME("margin_right"), right);
	bezier_mc->add_theme_constant_override(CACHED_NAME("margin_left"), left);
}
