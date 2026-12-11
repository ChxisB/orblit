/**************************************************************************/
/*  animation_key_time_editors.cpp                                        */

#include "core/object/callable_mp.h"
#include "editor/animation/animation_key_history.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/animation/animation_time_field.h"
#include "editor/animation/animation_track_editor.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/widgets/editor_spin_slider.h"

namespace {

// Makes the "Time" field that both inspectors share. It has no upper limit besides the animation length.
EditorSpinSlider *make_time_spinner(EditorProperty &in_owner) {
	EditorSpinSlider *spinner = heap_new(EditorSpinSlider);
	spinner->set_focus_mode(Control::FOCUS_CLICK);
	spinner->set_min(0);
	spinner->set_allow_greater(true);
	spinner->set_allow_lesser(true);
	in_owner.add_child(spinner);
	return spinner;
}

} //namespace

void AnimationTrackKeyEditEditor::_time_edit_spun() {
	_time_edit_entered();
	_time_edit_exited();
}

void AnimationTrackKeyEditEditor::_time_edit_entered() {
	const int key = animation->track_find_key(track, key_ofs, Animation::FIND_MODE_APPROX);
	if (key == -1) {
		return;
	}
	key_data_cache.time = animation->track_get_key_time(track, key);
	key_data_cache.transition = animation->track_get_key_transition(track, key);
	key_data_cache.value = animation->track_get_key_value(track, key);
}

void AnimationTrackKeyEditEditor::_queue_key_move(EditorUndoRedoManager *in_history, real_t in_new_time, int in_existing) {
	Animation *anim = animation.ptr();
	const KeyDataCache &old_key = key_data_cache;

	if (in_existing != -1) {
		in_history->add_do_method(anim, "track_remove_key_at_time", track, animation->track_get_key_time(track, in_existing));
	}
	in_history->add_do_method(anim, "track_remove_key_at_time", track, old_key.time);
	in_history->add_do_method(anim, "track_insert_key", track, in_new_time, old_key.value, old_key.transition);

	in_history->add_undo_method(anim, "track_remove_key_at_time", track, in_new_time);
	in_history->add_undo_method(anim, "track_insert_key", track, old_key.time, old_key.value, old_key.transition);
	if (in_existing != -1) {
		// A key that the move lands on is overwritten, so undo has to restore it.
		in_history->add_undo_method(anim, "track_insert_key", track, animation->track_get_key_time(track, in_existing), animation->track_get_key_value(track, in_existing), animation->track_get_key_transition(track, in_existing));
	}
}

void AnimationTrackKeyEditEditor::_queue_reselect(EditorUndoRedoManager *in_history, real_t in_new_time) {
	AnimationPlayerEditor *player_editor = AnimationPlayerEditor::get_singleton();
	if (!player_editor) {
		return;
	}

	AnimationTrackEditor *track_editor = player_editor->get_track_editor();
	if (track_editor) {
		in_history->add_do_method(track_editor, "_clear_selection_for_anim", animation);
		in_history->add_undo_method(track_editor, "_clear_selection_for_anim", animation);
		in_history->add_do_method(track_editor, "_select_at_anim", animation, track, in_new_time);
		in_history->add_undo_method(track_editor, "_select_at_anim", animation, track, key_data_cache.time);
	}
	in_history->add_do_method(player_editor, "_animation_update_key_frame");
	in_history->add_undo_method(player_editor, "_animation_update_key_frame");
}

void AnimationTrackKeyEditEditor::_time_edit_exited() {
	const real_t new_time = AnimationTimeField::get_seconds(spinner->get_value(), use_fps, animation->get_step());
	if (Math::is_equal_approx(new_time, key_data_cache.time)) {
		return; // No change.
	}

	const int existing = animation->track_find_key(track, new_time, Animation::FIND_MODE_APPROX);
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Animation Change Keyframe Time"));
	_queue_key_move(history, new_time, existing);
	_queue_reselect(history, new_time);
	history->commit_action();
}

AnimationTrackKeyEditEditor::AnimationTrackKeyEditEditor(Ref<Animation> in_animation, int in_track, real_t in_key_ofs, bool in_use_fps) {
	if (in_animation.is_null()) {
		return;
	}

	animation = in_animation;
	track = in_track;
	key_ofs = in_key_ofs;
	use_fps = in_use_fps;

	set_label("Time");
	spinner = make_time_spinner(*this);
	AnimationTimeField::configure_spinner(*spinner, key_ofs, animation->get_length(), animation->get_step(), use_fps);

	if (use_fps) {
		spinner->connect("updown_pressed", member_callable(this, &AnimationTrackKeyEditEditor::_time_edit_spun), CONNECT_DEFERRED);
	}
	spinner->connect("grabbed", member_callable(this, &AnimationTrackKeyEditEditor::_time_edit_entered), CONNECT_DEFERRED);
	spinner->connect("ungrabbed", member_callable(this, &AnimationTrackKeyEditEditor::_time_edit_exited), CONNECT_DEFERRED);
	spinner->connect("value_focus_entered", member_callable(this, &AnimationTrackKeyEditEditor::_time_edit_entered), CONNECT_DEFERRED);
	spinner->connect("value_focus_exited", member_callable(this, &AnimationTrackKeyEditEditor::_time_edit_exited), CONNECT_DEFERRED);
}

void AnimationMarkerKeyEditEditor::_queue_marker_time_change(EditorUndoRedoManager *in_history, real_t in_new_time, real_t in_prev_time) {
	Animation *anim = animation.ptr();
	const Color color = animation->get_marker_color(marker_name);

	AnimationKeyHistory::add_do_marker(in_history, anim, marker_name, in_new_time, color);
	in_history->add_undo_method(anim, "remove_marker", marker_name);
	in_history->add_undo_method(anim, "add_marker", marker_name, in_prev_time);
	in_history->add_undo_method(anim, "set_marker_color", marker_name, color);

	// A marker at the new time is replaced, so undo has to bring it back.
	const StringName replaced = animation->get_marker_at_time(in_new_time);
	if (replaced) {
		AnimationKeyHistory::add_undo_marker(in_history, anim, replaced, animation->get_marker_time(replaced));
	}

	AnimationPlayerEditor *player_editor = AnimationPlayerEditor::get_singleton();
	AnimationTrackEditor *track_editor = player_editor ? player_editor->get_track_editor() : nullptr;
	if (track_editor) {
		AnimationKeyHistory::add_queue_redraw(in_history, track_editor->marker_edit);
	}
}

void AnimationMarkerKeyEditEditor::_time_edit_exited() {
	const real_t new_time = AnimationTimeField::get_seconds(spinner->get_value(), use_fps, animation->get_step());
	const real_t prev_time = animation->get_marker_time(marker_name);
	if (Math::is_equal_approx(new_time, prev_time)) {
		return; // No change.
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Animation Change Marker Time"));
	_queue_marker_time_change(history, new_time, prev_time);
	history->commit_action();
}

AnimationMarkerKeyEditEditor::AnimationMarkerKeyEditEditor(Ref<Animation> in_animation, const StringName &in_name_arg, bool in_use_fps) {
	if (in_animation.is_null()) {
		return;
	}

	animation = in_animation;
	use_fps = in_use_fps;
	marker_name = in_name_arg;

	set_label("Time");
	spinner = make_time_spinner(*this);
	AnimationTimeField::configure_spinner(*spinner, animation->get_marker_time(marker_name), animation->get_length(), animation->get_step(), use_fps);

	if (use_fps) {
		spinner->connect("updown_pressed", member_callable(this, &AnimationMarkerKeyEditEditor::_time_edit_exited), CONNECT_DEFERRED);
	}
	spinner->connect("ungrabbed", member_callable(this, &AnimationMarkerKeyEditEditor::_time_edit_exited), CONNECT_DEFERRED);
	spinner->connect("value_focus_exited", member_callable(this, &AnimationMarkerKeyEditEditor::_time_edit_exited), CONNECT_DEFERRED);
}
