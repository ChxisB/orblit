/**************************************************************************/
/*  animation_track_editor_snap.cpp                                       */

#include "core/input/input.h"
#include "editor/animation/animation_timeline_math.h"
#include "editor/animation/animation_track_editor.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/editor_spin_slider.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/option_button.h"

bool AnimationTrackEditor::is_snap_keys_enabled() const {
	// Holding the command or control key flips the toggle for one action.
	return snap_keys->is_pressed() ^ Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL);
}

bool AnimationTrackEditor::is_snap_timeline_enabled() const {
	return snap_timeline->is_pressed() ^ Input::get_singleton()->is_key_pressed(Key::CMD_OR_CTRL);
}

bool AnimationTrackEditor::is_insert_at_current_time_enabled() const {
	return insert_at_current_time->is_pressed();
}

void AnimationTrackEditor::resolve_insertion_offset(float &out_offset_arg) const {
	if (!is_insert_at_current_time_enabled()) {
		return;
	}
	out_offset_arg = timeline->get_play_position();
}

float AnimationTrackEditor::get_snap_unit() {
	return snap_unit;
}

float AnimationTrackEditor::snap_time(float in_value, bool in_relative) {
	if (!is_snap_keys_enabled()) {
		return in_value;
	}

	AnimationTimelineMath::SnapOptions options;
	options.precise = Input::get_singleton()->is_key_pressed(Key::SHIFT);
	options.relative = in_relative;
	options.grid_offset = timeline->get_value();
	return AnimationTimelineMath::get_snapped_time(in_value, snap_unit, options);
}

void AnimationTrackEditor::_update_nearest_fps_label() {
	const bool has_rate = nearest_fps != 0;
	nearest_fps_label->set_visible(has_rate);
	if (has_rate) {
		nearest_fps_label->set_text(vformat(TTR("Nearest FPS: %d"), nearest_fps));
	}
}

void AnimationTrackEditor::_update_snap_unit() {
	const AnimationTimelineMath::SnapUnit unit = AnimationTimelineMath::get_snap_unit(step->get_value(), timeline->is_using_fps(), fps_compat->is_pressed());
	snap_unit = unit.seconds;
	nearest_fps = unit.nearest_fps;
	_update_nearest_fps_label();
}

void AnimationTrackEditor::_update_step_spinbox() {
	if (animation.is_null()) {
		return;
	}

	// The field is set without telling `_update_step`, which would write the value back as an edit.
	step->set_block_signals(true);
	step->set_value(AnimationTimelineMath::get_step_field_value(animation->get_step(), timeline->is_using_fps()));
	step->set_block_signals(false);
	_update_snap_unit();
}

void AnimationTrackEditor::_snap_mode_changed(int in_mode) {
	const bool use_fps = in_mode == 1;
	timeline->set_use_fps(use_fps);
	if (key_edit) {
		key_edit->set_use_fps(use_fps);
	}
	marker_edit->set_use_fps(use_fps);
	// Frame mode steps by whole frames, so a stored step round-trips exactly.
	step->set_step(use_fps ? FPS_DECIMAL : SECOND_DECIMAL);
	// Frame mode always snaps to frames, so the compatibility switch has nothing to do there.
	fps_compat->set_visible(!use_fps);
	_update_step_spinbox();
}

void AnimationTrackEditor::_update_step(double in_new_step) {
	if (animation.is_null()) {
		return;
	}

	_update_snap_unit();

	const bool use_fps = timeline->is_using_fps();
	const double new_step = AnimationTimelineMath::get_step_from_field(in_new_step, use_fps);
	if (use_fps) {
		timeline->queue_redraw();
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Change Animation Step"));
	history->add_do_method(animation.ptr(), "set_step", new_step);
	history->add_undo_method(animation.ptr(), "set_step", animation->get_step());
	step->set_block_signals(true);
	history->commit_action();
	step->set_block_signals(false);
	emit_signal(CACHED_NAME("animation_step_changed"), new_step);
}

void AnimationTrackEditor::_update_fps_compat_mode(bool in_enabled) {
	_update_snap_unit();
}

void AnimationTrackEditor::_store_snap_states() {
	EditorSettings *settings = EditorSettings::get_singleton();
	settings->set_project_metadata("animation_track_editor", "snap_timeline", snap_timeline->is_pressed());
	settings->set_project_metadata("animation_track_editor", "snap_keys", snap_keys->is_pressed());
}

void AnimationTrackEditor::_update_length(double in_new_len) {
	emit_signal(CACHED_NAME("animation_len_changed"), in_new_len);
}
