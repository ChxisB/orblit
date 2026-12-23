/**************************************************************************/
/*  animation_track_editor_animation.cpp                                  */

#include "core/object/callable_mp.h"
#include "editor/animation/animation_bezier_editor.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/animation/animation_track_editor.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/editor_spin_slider.h"
#include "scene/animation/animation_player.h"
#include "scene/ui/button.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/option_button.h"
#include "scene/ui/scroll_container.h"
#include "scene/ui/slider.h"

namespace {

// A RESET track can go once no other animation of the player animates the same path.
bool is_path_used_elsewhere(AnimationPlayer *in_player, const EntityPath &in_path, const Animation *in_removed_from, const Animation *in_reset) {
	for (const StringName &anim_name : in_player->get_sorted_animation_list()) {
		const Ref<Animation> other = in_player->get_animation(anim_name);
		if (other.ptr() == in_removed_from || other.ptr() == in_reset) {
			continue;
		}
		for (int i = 0; i < other->get_track_count(); i++) {
			if (other->track_get_path(i) == in_path) {
				return true;
			}
		}
	}
	return false;
}

// Puts a removed track back, with its keys and settings, when the removal is undone.
void queue_track_restore(EditorUndoRedoManager *in_history, const Ref<Animation> &in_animation, int in_track) {
	Animation *anim = in_animation.ptr();
	in_history->add_undo_method(anim, "add_track", anim->track_get_type(in_track), in_track);
	in_history->add_undo_method(anim, "track_set_path", in_track, anim->track_get_path(in_track));

	// Each key comes back with its transition. The track interpolation follows after the keys.
	for (int key = 0; key < anim->track_get_key_count(in_track); key++) {
		in_history->add_undo_method(anim, "track_insert_key", in_track, float(anim->track_get_key_time(in_track, key)), anim->track_get_key_value(in_track, key));
		in_history->add_undo_method(anim, "track_set_key_transition", in_track, key, float(anim->track_get_key_transition(in_track, key)));
	}

	in_history->add_undo_method(anim, "track_set_interpolation_type", in_track, anim->track_get_interpolation_type(in_track));
	switch (anim->track_get_type(in_track)) {
		case Animation::TYPE_VALUE:
			in_history->add_undo_method(anim, "value_track_set_update_mode", in_track, anim->value_track_get_update_mode(in_track));
			break;
		case Animation::TYPE_AUDIO:
			in_history->add_undo_method(anim, "audio_track_set_use_blend", in_track, anim->audio_track_is_use_blend(in_track));
			break;
		default:
			break;
	}
}

} //namespace

void AnimationTrackEditor::_release_track_focus() {
	for (AnimationTrackEdit *track_edit : track_edits) {
		if (track_edit->has_focus()) {
			track_edit->release_focus();
			return;
		}
	}
}

void AnimationTrackEditor::_set_animation_controls_enabled(bool in_enabled) {
	hscroll->set_visible(in_enabled);
	edit->set_disabled(!in_enabled || read_only);

	step->set_block_signals(true);
	if (in_enabled) {
		_update_step_spinbox();
	} else {
		step->set_value(0);
	}
	step->set_block_signals(false);
	step->set_read_only(!in_enabled);

	for (Button *control : { snap_keys, snap_timeline, insert_at_current_time, fps_compat, auto_fit, auto_fit_bezier }) {
		control->set_disabled(!in_enabled);
	}
	snap_mode->set_disabled(!in_enabled);
	if (!in_enabled) {
		bezier_edit_icon->set_disabled(true);
	}
}

void AnimationTrackEditor::set_animation(const Ref<Animation> &in_anim, bool in_read_only) {
	if (animation != in_anim) {
		_release_track_focus();
	}
	if (animation.is_valid()) {
		animation->disconnect_changed(member_callable(this, &AnimationTrackEditor::_animation_changed));
		_clear_selection();
	}

	animation = in_anim;
	read_only = in_read_only;
	timeline->set_animation(in_anim, read_only);
	marker_edit->set_animation(in_anim, read_only);
	marker_edit->set_play_position(timeline->get_play_position());

	_check_bezier_exist();
	_update_tracks();

	if (animation.is_null()) {
		_set_animation_controls_enabled(false);
		return;
	}

	animation->connect_changed(member_callable(this, &AnimationTrackEditor::_animation_changed));
	_set_animation_controls_enabled(true);

	bool has_imported_track = false;
	for (int i = 0; i < animation->get_track_count() && !has_imported_track; i++) {
		has_imported_track = animation->track_is_imported(i);
	}
	imported_anim_warning->set_visible(has_imported_track);

	// The curve view stays open, on the first curve of the new animation.
	const int first_bezier = _find_first_bezier_track();
	if (bezier_mc->is_visible() && first_bezier >= 0) {
		_bezier_edit(first_bezier);
	}
}

void AnimationTrackEditor::_check_bezier_exist() {
	if (animation.is_valid() && _find_first_bezier_track() >= 0) {
		bezier_edit_icon->set_disabled(false);
		return;
	}
	if (bezier_mc->is_visible()) {
		_cancel_bezier_edit();
	}
	bezier_edit_icon->set_disabled(true);
}

void AnimationTrackEditor::_redraw_key_edit_track() {
	if (key_edit->track >= track_edits.size()) {
		return;
	}
	if (animation->track_get_type(key_edit->track) == Animation::TYPE_BEZIER) {
		bezier_edit->queue_redraw();
	} else {
		track_edits[key_edit->track]->queue_redraw();
	}
}

void AnimationTrackEditor::_animation_changed() {
	// A full update is already queued and will cover this change too.
	if (animation_changing_awaiting_update) {
		return;
	}

	_check_bezier_exist();
	if (key_edit) {
		if (key_edit->setting) {
			// While a key is being dragged, redrawing its own track is enough.
			_redraw_key_edit_track();
			return;
		}
		_update_key_edit();
	}

	animation_changing_awaiting_update = true;
	member_callable(this, &AnimationTrackEditor::_animation_update).call_deferred();
}

bool AnimationTrackEditor::_rows_match_animation() const {
	if (track_edits.size() != animation->get_track_count()) {
		return false;
	}
	for (int i = 0; i < track_edits.size(); i++) {
		if (track_edits[i]->get_path() != animation->track_get_path(i)) {
			return false;
		}
	}
	return true;
}

void AnimationTrackEditor::_animation_update() {
	timeline->queue_redraw();
	timeline->update_values();
	if (animation.is_null()) {
		return;
	}

	if (_rows_match_animation()) {
		_redraw_tracks();
		_redraw_groups();
	} else {
		_update_tracks();
	}
	bezier_edit->queue_redraw();

	_update_step_spinbox();
	emit_signal(CACHED_NAME("animation_step_changed"), animation->get_step());
	emit_signal(CACHED_NAME("animation_len_changed"), animation->get_length());
	animation_changing_awaiting_update = false;
}

void AnimationTrackEditor::_remove_unused_reset_track(int in_track, const Ref<Animation> &in_from_animation) {
	AnimationPlayer *player = AnimationPlayerEditor::get_singleton()->get_player();
	if (!player->has_animation(SCENE_NAME(RESET))) {
		return;
	}
	const Ref<Animation> reset = player->get_animation(SCENE_NAME(RESET));
	if (reset == in_from_animation) {
		return;
	}

	const EntityPath path = in_from_animation->track_get_path(in_track);
	for (int i = 0; i < reset->get_track_count(); i++) {
		if (reset->track_get_path(i) != path) {
			continue;
		}
		if (!is_path_used_elsewhere(player, reset->track_get_path(i), in_from_animation.ptr(), reset.ptr())) {
			_animation_track_remove_request(i, reset);
		}
		return;
	}
}

void AnimationTrackEditor::_animation_track_remove_request(int in_track, Ref<Animation> in_from_animation) {
	if (in_from_animation->track_is_compressed(in_track)) {
		EditorNode::get_singleton()->show_warning(TTR("Compressed tracks can't be edited or removed. Re-import the animation with compression disabled in order to edit."));
		return;
	}
	if (in_track < 0 || in_track >= in_from_animation->get_track_count()) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Remove Anim Track"), UndoRedo::MERGE_DISABLE, in_from_animation.ptr());
	_remove_unused_reset_track(in_track, in_from_animation);

	history->add_do_method(this, "_clear_selection", false);
	history->add_do_method(in_from_animation.ptr(), "remove_track", in_track);
	queue_track_restore(history, in_from_animation, in_track);
	history->commit_action();
}

void AnimationTrackEditor::_track_remove_request(int in_track) {
	_animation_track_remove_request(in_track, animation);
}

void AnimationTrackEditor::_dropped_track(int in_from_track, int in_to_track) {
	if (in_from_track == in_to_track || in_from_track == in_to_track - 1) {
		return;
	}

	_clear_selection(true);
	const bool moving_down = in_to_track > in_from_track;
	// Removing the track first shifts every later track up by one.
	const int landing_track = moving_down ? in_to_track - 1 : in_to_track;

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Rearrange Tracks"));
	history->add_do_method(animation.ptr(), "track_move_to", in_from_track, in_to_track);
	history->add_undo_method(animation.ptr(), "track_move_to", landing_track, moving_down ? in_from_track : in_from_track + 1);
	history->add_do_method(this, "_track_grab_focus", landing_track);
	history->add_undo_method(this, "_track_grab_focus", in_from_track);
	history->commit_action();
}

void AnimationTrackEditor::_timeline_value_changed(double) {
	timeline->update_play_position();

	_redraw_tracks();
	for (AnimationTrackEdit *track_edit : track_edits) {
		track_edit->update_play_position();
	}
	_redraw_groups();

	bezier_edit->queue_redraw();
	bezier_edit->update_play_position();
	marker_edit->update_play_position();
}

Dictionary AnimationTrackEditor::get_state() const {
	Dictionary view;
	view["fps_mode"] = timeline->is_using_fps();
	view["fps_compat"] = fps_compat->is_pressed();
	view["zoom"] = zoom->get_value();
	view["offset"] = timeline->get_value();
	view["v_scroll"] = scroll->get_v_scroll_bar()->get_value();
	return view;
}

void AnimationTrackEditor::set_state(const Dictionary &in_state_arg) {
	if (in_state_arg.has("fps_mode")) {
		snap_mode->select(bool(in_state_arg["fps_mode"]) ? 1 : 0);
		_snap_mode_changed(snap_mode->get_selected());
	}
	if (in_state_arg.has("fps_compat")) {
		fps_compat->set_pressed(in_state_arg["fps_compat"]);
	}
	if (in_state_arg.has("zoom")) {
		zoom->set_value(in_state_arg["zoom"]);
	}
	if (in_state_arg.has("offset")) {
		timeline->set_value(in_state_arg["offset"]);
	}
	if (in_state_arg.has("v_scroll")) {
		scroll->get_v_scroll_bar()->set_value(in_state_arg["v_scroll"]);
	}
}

void AnimationTrackEditor::clear() {
	// The view returns to the editor defaults.
	snap_mode->select(GET_EDITOR_SETTING("editors/animation/default_fps_mode"));
	_snap_mode_changed(snap_mode->get_selected());
	fps_compat->set_pressed(GET_EDITOR_SETTING("editors/animation/default_fps_compatibility"));
	zoom->set_value(1.0);
	timeline->set_value(0);
	scroll->get_v_scroll_bar()->set_value(0);
}
