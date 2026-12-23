/**************************************************************************/
/*  animation_player_playback.cpp                                         */

#include "core/input/input.h"
#include "core/os/keyboard.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "scene/stage/stage.h"
#include "scene/ui/option_button.h"

namespace {

String playback_describe_track(const AnimationPlayer *in_player, const Ref<Animation> &in_anim, int in_track, const char *in_kind) {
	return "AnimationPlayer: '" + in_player->get_name() + "', Animation: '" + in_player->get_current_animation() + "', " + in_kind + ":  '" + String(in_anim->track_get_path(in_track)) + "'";
}

// Only the first bad key of a track is reported, then the track is left.
bool playback_check_rotation_track(const AnimationPlayer *in_player, const Ref<Animation> &in_anim, int in_track) {
	bool valid = true;
	const int key_count = in_anim->track_get_key_count(in_track);
	for (int key = 0; key < key_count; key++) {
		Quaternion rotation;
		in_anim->rotation_track_get_key(in_track, key, &rotation);
		if (!rotation.is_normalized()) {
			valid = false;
			BREAK_IF_EDITOR_MSG(true, playback_describe_track(in_player, in_anim, in_track, "3D Rotation Track") + " contains unnormalized Quaternion key.");
		}
	}
	return valid;
}

bool playback_check_quaternion_keys(const AnimationPlayer *in_player, const Ref<Animation> &in_anim, int in_track) {
	bool valid = true;
	for (int key = 0; key < in_anim->track_get_key_count(in_track); key++) {
		if (!Quaternion(in_anim->track_get_key_value(in_track, key)).is_normalized()) {
			valid = false;
			BREAK_IF_EDITOR_MSG(true, playback_describe_track(in_player, in_anim, in_track, "Value Track") + " contains unnormalized Quaternion key.");
		}
	}
	return valid;
}

bool playback_check_basis_keys(const AnimationPlayer *in_player, const Ref<Animation> &in_anim, int in_track) {
	bool valid = true;
	for (int key = 0; key < in_anim->track_get_key_count(in_track); key++) {
		if (!Transform3D(in_anim->track_get_key_value(in_track, key)).basis.orthonormalized().is_rotation()) {
			valid = false;
			BREAK_IF_EDITOR_MSG(true, playback_describe_track(in_player, in_anim, in_track, "Value Track") + " contains corrupted basis (some axes are too close other axis or scaled by zero) Transform3D key.");
		}
	}
	return valid;
}

// The type of the first key decides what the keys of a value track are checked as.
bool playback_check_value_track(const AnimationPlayer *in_player, const Ref<Animation> &in_anim, int in_track) {
	if (in_anim->track_get_key_count(in_track) == 0) {
		return true;
	}
	switch (in_anim->track_get_key_value(in_track, 0).get_type()) {
		case Variant::QUATERNION:
			return playback_check_quaternion_keys(in_player, in_anim, in_track);
		case Variant::TRANSFORM3D:
			return playback_check_basis_keys(in_player, in_anim, in_track);
		default:
			return true;
	}
}

} //namespace

bool AnimationPlayerEditor::_validate_tracks(const Ref<Animation> in_anim) {
	if (in_anim.is_null()) {
		return true; // There is a problem outside of the animation track.
	}

	bool all_valid = true;
	for (int track = 0; track < in_anim->get_track_count(); track++) {
		const Animation::TrackType type = in_anim->track_get_type(track);
		if (type == Animation::TYPE_ROTATION_3D && !playback_check_rotation_track(player, in_anim, track)) {
			all_valid = false;
		} else if (type == Animation::TYPE_VALUE && !playback_check_value_track(player, in_anim, track)) {
			all_valid = false;
		}
	}
	return all_valid;
}

String AnimationPlayerEditor::_get_current() const {
	const int selected = animation->get_selected();
	const bool usable = selected >= 0 && selected < animation->get_item_count() && !animation->is_item_separator(selected);
	return usable ? animation->get_item_text(selected) : String();
}

float AnimationPlayerEditor::_get_editor_step() const {
	const Ref<Animation> anim = player->get_animation(player->get_assigned_animation());
	RETURN_VALUE_IF(anim.is_null(), 0.0);

	const float step = track_editor->get_snap_unit();
	// Shift holds the finer grid.
	return Input::get_singleton()->is_key_pressed(Key::SHIFT) ? step * 0.25 : step;
}

void AnimationPlayerEditor::_autoplay_pressed() {
	if (updating || !animation->has_selectable_items()) {
		return;
	}

	const String chosen = animation->get_item_text(animation->get_selected());
	const bool clearing = player->get_autoplay() == chosen;

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Toggle Autoplay"));
	history->add_do_method(player, "set_autoplay", clearing ? StringName() : StringName(chosen));
	history->add_undo_method(player, "set_autoplay", player->get_autoplay());
	history->add_do_method(this, "_animation_player_changed", player);
	history->add_undo_method(this, "_animation_player_changed", player);
	history->commit_action();
}

void AnimationPlayerEditor::go_to_nearest_keyframe(bool in_backward) {
	if (_get_current().is_empty()) {
		return;
	}

	const Ref<Animation> anim = player->get_animation(player->get_assigned_animation());

	// Keys of the selected entities win. Without a selection every track counts.
	Entity *root = get_stage()->get_edited_scene_root();
	EditorSelection *selection = EditorNode::get_singleton()->get_editor_selection();
	Vector<int> selected_tracks;
	for (int track = 0; track < anim->get_track_count(); ++track) {
		if (selection->is_selected(root->get_entity_or_null(anim->track_get_path(track)))) {
			selected_tracks.push_back(track);
		}
	}

	AnimationPlayerRules::KeySearch search;
	search.time = player->get_current_animation_position();
	search.backward = in_backward;
	search.bezier_only = track_editor->is_bezier_editor_active();
	const float target = AnimationPlayerRules::get_nearest_key_time(**anim, selected_tracks, search);

	player->seek_internal(target, true, true, true);
	frame->set_value(target);
	track_editor->set_anim_pos(target);
}

void AnimationPlayerEditor::_play_selected(const String &in_name, bool in_backwards) {
	const PackedStringArray markers = track_editor->get_selected_section();
	if (markers.size() != 2) {
		if (in_backwards) {
			player->play_backwards(in_name);
		} else {
			player->play(in_name);
		}
		return;
	}

	const StringName section_start = markers[0];
	const StringName section_end = markers[1];
	if (in_backwards) {
		player->play_section_with_markers_backwards(in_name, section_start, section_end);
	} else {
		player->play_section_with_markers(in_name, section_start, section_end);
	}
}

void AnimationPlayerEditor::_play_from_start(bool in_backwards) {
	const String chosen = _get_current();
	if (!chosen.is_empty()) {
		if (chosen == player->get_assigned_animation()) {
			player->stop(); // So it won't blend with itself.
		}
		RETURN_IF_EDITOR_MSG(!_validate_tracks(player->get_animation(chosen)), "Animation tracks may have any invalid key, abort playing.");
		_play_selected(chosen, in_backwards);
	}

	stop->set_button_icon(pause_icon);
}

void AnimationPlayerEditor::_play_from_position(bool in_backwards) {
	const String chosen = _get_current();
	if (!chosen.is_empty()) {
		if (!player->is_valid()) {
			_play_from_start(in_backwards); // Nothing to continue from.
			return;
		}

		const double resume_at = player->get_current_animation_position();
		if (chosen == player->get_assigned_animation() && player->is_playing()) {
			player->clear_caches(); // So it won't blend with itself.
		}
		RETURN_IF_EDITOR_MSG(!_validate_tracks(player->get_animation(chosen)), "Animation tracks may have any invalid key, abort playing.");
		player->seek_internal(resume_at, true, true, true);
		_play_selected(chosen, in_backwards);
	}

	stop->set_button_icon(pause_icon);
}

void AnimationPlayerEditor::_play_pressed() {
	_play_from_start(false);
}

void AnimationPlayerEditor::_play_from_pressed() {
	_play_from_position(false);
}

void AnimationPlayerEditor::_play_bw_pressed() {
	_play_from_start(true);
}

void AnimationPlayerEditor::_play_bw_from_pressed() {
	_play_from_position(true);
}

void AnimationPlayerEditor::_stop_pressed() {
	if (!player) {
		return;
	}

	if (player->is_playing()) {
		player->pause();
	} else {
		const String chosen = _get_current();
		player->stop();
		player->set_assigned_animation(chosen);
		frame->set_value(0);
		track_editor->set_anim_pos(0);
	}
	stop->set_button_icon(stop_icon);
}

void AnimationPlayerEditor::_scale_changed(const String &in_scale) {
	player->set_speed_scale(in_scale.to_float());
}

void AnimationPlayerEditor::_seek_value_changed(float in_value, bool in_timeline_only) {
	if (updating || !player || player->is_playing()) {
		return;
	}

	const StringName assigned = player->get_assigned_animation();
	if (assigned.is_empty() || !player->has_animation(assigned)) {
		return;
	}

	// The flag stays set after a seek until the next frame notification clears it.
	updating = true;
	const Ref<Animation> anim = player->get_animation(assigned);

	const double snap_step = track_editor->is_snap_timeline_enabled() ? _get_editor_step() : 0.0;
	const double position = AnimationPlayerRules::get_seek_position(anim->get_length(), in_value, frame->get_max(), snap_step);

	const bool moved = !player->is_valid() || !Math::is_equal_approx(position, player->get_current_animation_position());
	if (!in_timeline_only && anim.is_valid() && moved) {
		player->seek_internal(position, true, true, false);
	}

	track_editor->set_anim_pos(position);
}

void AnimationPlayerEditor::_animation_key_editor_seek(float in_pos_arg, bool in_timeline_only, bool in_update_position_only) {
	timeline_position = in_pos_arg;

	const bool nothing_to_seek = !is_visible_in_stage() || in_update_position_only || !player || player->is_playing();
	if (nothing_to_seek || !player->has_animation(player->get_assigned_animation())) {
		return;
	}

	updating = true;
	frame->set_value(track_editor->is_snap_timeline_enabled() ? Math::snapped(in_pos_arg, _get_editor_step()) : in_pos_arg);
	updating = false;
	_seek_value_changed(in_pos_arg, in_timeline_only);
}

void AnimationPlayerEditor::_animation_key_editor_anim_len_changed(float in_len_arg) {
	frame->set_max(in_len_arg);
}

void AnimationPlayerEditor::_animation_update_key_frame() {
	if (player) {
		player->advance(0);
	}
}

void AnimationPlayerEditor::_animation_finished(const String &in_name_arg) {
	finishing = true;
}

void AnimationPlayerEditor::_update_animation() {
	updating = true;

	stop->set_button_icon(player->is_playing() ? pause_icon : stop_icon);
	scale->set_text(String::num(player->get_speed_scale(), 2));

	const String assigned = player->get_assigned_animation();
	for (int i = 0; i < animation->get_item_count(); i++) {
		if (animation->get_item_text(i) == assigned) {
			animation->select(i);
			break;
		}
	}

	updating = false;
}
