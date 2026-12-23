/**************************************************************************/
/*  scene_import_settings_animation.cpp                                   */

#include "editor/import/spatial/scene_import_settings.h"
#include "scene/animation/animation_player.h"

void SceneImportSettingsDialog::_reset_bone_transforms() {
	for (Skeleton3D *skeleton : skeletons) {
		skeleton->reset_bone_poses();
	}
}

void SceneImportSettingsDialog::_show_play_state(bool in_playing) {
	animation_play_button->set_button_icon(get_editor_theme_icon(in_playing ? CACHED_NAME("Pause") : CACHED_NAME("MainPlay")));
}

void SceneImportSettingsDialog::_play_animation() {
	if (animation_player == nullptr) {
		return;
	}
	const StringName id = StringName(selected_id);
	if (!animation_player->has_animation(id)) {
		return;
	}
	const bool start = !animation_player->is_playing();
	if (start) {
		animation_player->play(id);
	} else {
		animation_player->pause();
	}
	_show_play_state(start);
	// Frames are only needed to move the slider along while something plays.
	set_frame_enabled(start);
}

void SceneImportSettingsDialog::_stop_current_animation() {
	animation_pingpong = false;
	animation_player->stop();
	_show_play_state(false);
	animation_slider->set_value_no_signal(0.0);
	set_frame_enabled(false);
}

// An empty name means no animation is picked.
void SceneImportSettingsDialog::_reset_animation(const String &in_animation_name) {
	if (in_animation_name.is_empty()) {
		_close_animation_bar();
	} else {
		_open_animation_bar(in_animation_name);
	}
}

void SceneImportSettingsDialog::_close_animation_bar() {
	animation_preview->hide();
	if (animation_player != nullptr && animation_player->is_playing()) {
		animation_player->stop();
	}
	_show_play_state(false);
	_reset_bone_transforms();
	set_frame_enabled(false);
}

void SceneImportSettingsDialog::_open_animation_bar(const String &in_animation_name) {
	_reset_bone_transforms();
	animation_preview->show();

	animation_loop_mode = Animation::LoopMode::LOOP_NONE;
	animation_pingpong = false;
	if (animation_map.has(in_animation_name)) {
		const Variant *chosen = animation_map[in_animation_name].settings.getptr("settings/loop_mode");
		if (chosen) {
			animation_loop_mode = static_cast<Animation::LoopMode>((int)*chosen);
		}
	}

	// Picking another looping animation while one plays carries straight on.
	if (animation_player->is_playing() && animation_loop_mode != Animation::LoopMode::LOOP_NONE) {
		animation_player->play(in_animation_name);
		return;
	}
	animation_player->stop(true);
	_show_play_state(false);
	animation_player->set_assigned_animation(in_animation_name);
	animation_player->seek(0.0, true);
	animation_slider->set_value_no_signal(0.0);
	set_frame_enabled(false);
}

// Dragging the slider pauses playback and scrubs through the animation.
void SceneImportSettingsDialog::_animation_slider_value_changed(double in_value) {
	if (animation_player == nullptr || !animation_map.has(selected_id) || animation_map[selected_id].animation.is_null()) {
		return;
	}
	if (animation_player->is_playing()) {
		animation_player->stop();
		_show_play_state(false);
		set_frame_enabled(false);
	}
	animation_player->seek(in_value * animation_map[selected_id].animation->get_length(), true);
}

void SceneImportSettingsDialog::_skeleton_tree_entered(Skeleton3D *in_skeleton) {
	bones_mesh_preview->set_skeleton_path(in_skeleton->get_path());
	const Ref<Skin> skin = in_skeleton->create_skin_from_rest_transforms();
	in_skeleton->register_skin(skin);
	bones_mesh_preview->set_skin(skin);
}

// The preview loops as the saved loop mode says, which the file's own animation may not.
void SceneImportSettingsDialog::_animation_finished(const StringName &in_name_arg) {
	switch (animation_loop_mode) {
		case Animation::LOOP_NONE: {
			_show_play_state(false);
			animation_slider->set_value_no_signal(1.0);
			set_frame_enabled(false);
		} break;
		case Animation::LOOP_LINEAR: {
			animation_player->play(in_name_arg);
		} break;
		case Animation::LOOP_PINGPONG: {
			if (animation_pingpong) {
				animation_player->play(in_name_arg);
			} else {
				animation_player->play_backwards(in_name_arg);
			}
			animation_pingpong = !animation_pingpong;
		} break;
		default: {
		} break;
	}
}

void SceneImportSettingsDialog::_animation_update_skeleton_visibility() {
	bones_mesh_preview->set_visible(animation_toggle_skeleton_visibility->is_pressed());
}
