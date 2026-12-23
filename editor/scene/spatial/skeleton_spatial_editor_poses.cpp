/**************************************************************************/
/*  skeleton_spatial_editor_poses.cpp                                     */

#include "core/object/callable_mp.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/spatial/skeleton_spatial_editor_plugin.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/tree.h"

namespace {

// Remembers the pose of a bone, so that an undo of a reset brings it back.
void add_pose_undo(EditorUndoRedoManager *in_undo_redo, Skeleton3D *in_skeleton, int in_bone, bool in_with_skin_scale) {
	in_undo_redo->add_undo_method(in_skeleton, "set_bone_pose_position", in_bone, in_skeleton->get_bone_pose_position(in_bone));
	in_undo_redo->add_undo_method(in_skeleton, "set_bone_pose_rotation", in_bone, in_skeleton->get_bone_pose_rotation(in_bone));
	in_undo_redo->add_undo_method(in_skeleton, "set_bone_pose_scale", in_bone, in_skeleton->get_bone_pose_scale(in_bone));
	if (in_with_skin_scale) {
		in_undo_redo->add_undo_method(in_skeleton, "set_bone_skin_scale", in_bone, in_skeleton->get_bone_skin_scale(in_bone));
	}
}

} //namespace

void Skeleton3DEditor::_on_click_skeleton_option(int in_skeleton_option) {
	RETURN_IF(!skeleton);

	switch (in_skeleton_option) {
		case SKELETON_OPTION_RESET_ALL_POSES:
		case SKELETON_OPTION_RESET_SELECTED_POSES:
		case SKELETON_OPTION_RESET_ALL_POSES_AND_SKIN_SCALES:
		case SKELETON_OPTION_RESET_SELECTED_POSES_AND_SKIN_SCALES: {
			const bool for_all = in_skeleton_option == SKELETON_OPTION_RESET_ALL_POSES || in_skeleton_option == SKELETON_OPTION_RESET_ALL_POSES_AND_SKIN_SCALES;
			const bool with_skin = in_skeleton_option == SKELETON_OPTION_RESET_ALL_POSES_AND_SKIN_SCALES || in_skeleton_option == SKELETON_OPTION_RESET_SELECTED_POSES_AND_SKIN_SCALES;
			reset_pose(for_all, with_skin);
		} break;
		case SKELETON_OPTION_ALL_POSES_TO_RESTS:
		case SKELETON_OPTION_SELECTED_POSES_TO_RESTS: {
			pose_to_rest(in_skeleton_option == SKELETON_OPTION_ALL_POSES_TO_RESTS);
		} break;
		case SKELETON_OPTION_CREATE_PHYSICAL_SKELETON: {
			// Needs a skeleton with bones, and says so when it has none.
			create_physical_skeleton();
		} break;
		case SKELETON_OPTION_EXPORT_SKELETON_PROFILE: {
			// Asks for the file first. The profile is made when the file is chosen.
			export_skeleton_profile();
		} break;
	}
}

Vector<int> Skeleton3DEditor::_get_action_bones(bool in_all_bones) const {
	// The bones that a pose action works on. No selected bone gives none.
	Vector<int> bones;
	if (in_all_bones) {
		for (int i = 0; i < skeleton->get_bone_count(); i++) {
			bones.push_back(i);
		}
	} else if (selected_bone != -1) {
		// Todo: Do method with multiple bone selection.
		bones.push_back(selected_bone);
	}
	return bones;
}

void Skeleton3DEditor::reset_pose(const bool in_all_bones, const bool in_reset_bone_skin_scale) {
	RETURN_IF(!skeleton);
	if (skeleton->get_bone_count() == 0) {
		return;
	}

	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Set Bone Transform"), UndoRedo::MERGE_ENDS);

	const Vector<int> bones = _get_action_bones(in_all_bones);
	if (bones.is_empty()) {
		ur->commit_action();
		return;
	}
	for (const int bone : bones) {
		add_pose_undo(ur, skeleton, bone, in_reset_bone_skin_scale);
	}
	if (in_all_bones) {
		ur->add_do_method(skeleton, "reset_bone_poses", in_reset_bone_skin_scale);
	} else {
		ur->add_do_method(skeleton, "reset_bone_pose", selected_bone, in_reset_bone_skin_scale);
	}

	// The tree shows the poses, so it follows both ways.
	ur->add_undo_method(this, "update_joint_tree");
	ur->add_do_method(this, "update_joint_tree");
	ur->commit_action();
}

void Skeleton3DEditor::pose_to_rest(const bool in_all_bones) {
	RETURN_IF(!skeleton);
	if (skeleton->get_bone_count() == 0) {
		return;
	}

	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Set Bone Rest"), UndoRedo::MERGE_ENDS);

	const Vector<int> bones = _get_action_bones(in_all_bones);
	if (bones.is_empty()) {
		ur->commit_action();
		return;
	}
	for (const int bone : bones) {
		ur->add_do_method(skeleton, "set_bone_rest", bone, skeleton->get_bone_pose(bone));
		ur->add_undo_method(skeleton, "set_bone_rest", bone, skeleton->get_bone_rest(bone));
	}

	ur->add_undo_method(this, "update_joint_tree");
	ur->add_do_method(this, "update_joint_tree");
	ur->commit_action();
}

void Skeleton3DEditor::insert_keys(const bool in_all_bones, const bool in_enable_modifier) {
	RETURN_IF(!skeleton);

	AnimationTrackEditor *te = AnimationPlayerEditor::get_singleton()->get_track_editor();
	if (te->is_read_only()) {
		te->popup_read_only_dialog();
		return;
	}
	if (!in_enable_modifier) {
		_insert_keys(in_all_bones);
		return;
	}

	// Keys of modified bones are inserted after the skeleton has applied the modifiers, once.
	const Callable insert = member_callable(this, &Skeleton3DEditor::_insert_keys).bind(in_all_bones);
	if (!skeleton->is_connected(SCENE_NAME(skeleton_updated), insert)) {
		skeleton->connect(SCENE_NAME(skeleton_updated), insert, CONNECT_ONE_SHOT);
	} else {
		PRINT_EDITOR_WARNING("A skeleton_updated signal is already connected with _insert_keys().");
	}
	// The update runs now, so the signal fires inside this call.
	skeleton->force_update_deferred();
	skeleton->notification(Skeleton3D::NOTIFICATION_UPDATE_SKELETON);
	// The one shot signal is gone after it fired. This removes it when the update did not run.
	if (skeleton->is_connected(SCENE_NAME(skeleton_updated), insert)) {
		skeleton->disconnect(SCENE_NAME(skeleton_updated), insert);
	}
}

void Skeleton3DEditor::_insert_keys(const bool in_all_bones) {
	RETURN_IF(!skeleton);

	AnimationTrackEditor *te = AnimationPlayerEditor::get_singleton()->get_track_editor();

	// A channel of the pose is keyed when its button is on, and the bone already has its track unless all bones are keyed.
	struct Channel {
		bool enabled;
		Animation::TrackType track;
	};
	const Channel channels[] = {
		{ key_loc_button->is_pressed(), Animation::TYPE_POSITION_3D },
		{ key_rot_button->is_pressed(), Animation::TYPE_ROTATION_3D },
		{ key_scale_button->is_pressed(), Animation::TYPE_SCALE_3D },
	};

	te->make_insert_queue();
	for (int i = 0; i < skeleton->get_bone_count(); i++) {
		const String name = skeleton->get_bone_name(i);
		if (name.is_empty()) {
			continue;
		}

		for (const Channel &channel : channels) {
			if (!channel.enabled || !(in_all_bones || te->has_transform_3d_track(skeleton, name, channel.track))) {
				continue;
			}
			if (channel.track == Animation::TYPE_POSITION_3D) {
				te->insert_transform_3d_key(skeleton, name, channel.track, skeleton->get_bone_pose_position(i) / skeleton->get_motion_scale());
			} else if (channel.track == Animation::TYPE_ROTATION_3D) {
				te->insert_transform_3d_key(skeleton, name, channel.track, skeleton->get_bone_pose_rotation(i));
			} else {
				te->insert_transform_3d_key(skeleton, name, channel.track, skeleton->get_bone_pose_scale(i));
			}
		}
	}
	te->commit_insert_queue();
}
