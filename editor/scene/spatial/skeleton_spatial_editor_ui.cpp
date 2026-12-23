/**************************************************************************/
/*  skeleton_spatial_editor_ui.cpp                                        */

#include "core/object/callable_mp.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/editor_node.h"
#include "editor/inspector/editor_properties.h"
#include "editor/scene/spatial/skeleton_spatial_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/scroll_container.h"
#include "scene/ui/separator.h"
#include "scene/ui/tree.h"

void Skeleton3DEditor::_build_skeleton_menu() {
	skeleton_options = heap_new(MenuButton);
	topmenu_bar->add_child(skeleton_options);
	skeleton_options->set_text(TTR("Skeleton3D"));
	// The menu has the look of a flat button, and its icon is not tinted.
	skeleton_options->set_theme_type_variation("FlatMenuButtonNoIconTint");
	skeleton_options->set_flat(false);

	// The pose options have shortcuts. The two others open dialogs and have none.
	struct PoseOption {
		const char *shortcut;
		const char *text;
		SkeletonOption option;
	};
	const PoseOption pose_options[] = {
		{ "skeleton_3d_editor/reset_all_poses", TTRC("Reset All Bone Poses"), SKELETON_OPTION_RESET_ALL_POSES },
		{ "skeleton_3d_editor/reset_selected_poses", TTRC("Reset Selected Poses"), SKELETON_OPTION_RESET_SELECTED_POSES },
		{ "skeleton_3d_editor/reset_all_poses_and_skin_scales", TTRC("Reset All Bone Poses & Skin Scales"), SKELETON_OPTION_RESET_ALL_POSES_AND_SKIN_SCALES },
		{ "skeleton_3d_editor/reset_selected_poses_and_skin_scales", TTRC("Reset Selected Poses & Skin Scales"), SKELETON_OPTION_RESET_SELECTED_POSES_AND_SKIN_SCALES },
		{ "skeleton_3d_editor/all_poses_to_rests", TTRC("Apply All Poses to Rests"), SKELETON_OPTION_ALL_POSES_TO_RESTS },
		{ "skeleton_3d_editor/selected_poses_to_rests", TTRC("Apply Selected Poses to Rests"), SKELETON_OPTION_SELECTED_POSES_TO_RESTS },
	};
	PopupMenu *popup = skeleton_options->get_popup();
	for (const PoseOption &entry : pose_options) {
		popup->add_shortcut(ED_SHORTCUT(entry.shortcut, entry.text), entry.option);
	}
	popup->add_item(TTR("Create Physical Skeleton"), SKELETON_OPTION_CREATE_PHYSICAL_SKELETON);
	popup->add_item(TTR("Export Skeleton Profile"), SKELETON_OPTION_EXPORT_SKELETON_PROFILE);

	popup->connect(SCENE_NAME(id_pressed), member_callable(this, &Skeleton3DEditor::_on_click_skeleton_option));
	set_bone_options_enabled(false);
}

void Skeleton3DEditor::_build_edit_mode_button() {
	edit_mode_button = heap_new(Button);
	topmenu_bar->add_child(edit_mode_button);
	edit_mode_button->set_theme_type_variation(SCENE_NAME(FlatButton));
	edit_mode_button->set_tooltip_text(TTR("Edit Mode\nShow buttons on joints."));
	edit_mode_button->set_focus_mode(FOCUS_ACCESSIBILITY);
	edit_mode_button->set_toggle_mode(true);
	edit_mode_button->connect(SCENE_NAME(toggled), member_callable(this, &Skeleton3DEditor::edit_mode_toggled));

	edit_mode = false;

	// The handles of the joints are drawn by a mesh that hangs below the skeleton.
	if (skeleton) {
		skeleton->add_child(handles_mesh_instance);
		handles_mesh_instance->set_skeleton_path(EntityPath(""));
	}
}

void Skeleton3DEditor::_build_keying_buttons() {
	animation_hb = heap_new(HBoxContainer);
	topmenu_bar->add_child(animation_hb);
	animation_hb->add_child(heap_new(VSeparator));
	animation_hb->hide();

	// The masks say which parts of the pose a key takes. The state is kept by the inspector plugin.
	struct MaskButton {
		Button **button;
		bool pressed;
		String tooltip;
		Callable on_toggled;
	};
	const MaskButton masks[] = {
		{ &key_loc_button, editor_plugin->loc_pressed, TTR("Translation mask for inserting keys."), member_callable(this, &Skeleton3DEditor::_loc_toggled) },
		{ &key_rot_button, editor_plugin->rot_pressed, TTR("Rotation mask for inserting keys."), member_callable(this, &Skeleton3DEditor::_rot_toggled) },
		{ &key_scale_button, editor_plugin->scl_pressed, TTR("Scale mask for inserting keys."), member_callable(this, &Skeleton3DEditor::_scl_toggled) },
	};
	for (const MaskButton &mask : masks) {
		Button *button = heap_new(Button);
		*mask.button = button;
		button->set_theme_type_variation(SCENE_NAME(FlatButton));
		button->set_toggle_mode(true);
		button->set_pressed(mask.pressed);
		button->set_focus_mode(FOCUS_ACCESSIBILITY);
		button->set_tooltip_text(mask.tooltip);
		animation_hb->add_child(button);
		if (!button->is_connected(SCENE_NAME(toggled), mask.on_toggled)) {
			button->connect(SCENE_NAME(toggled), mask.on_toggled);
		}
	}

	// The four insert buttons: existing tracks or all bones, for every bone or only the modified ones.
	// The modified variants use the same shortcuts as the plain ones.
	struct InsertButton {
		Button **button;
		bool all_bones;
		bool modified_only;
		const char *tooltip;
		bool is_all_shortcut;
	};
	const InsertButton inserts[] = {
		{ &key_insert_button, false, false, TTRC("Insert key (based on mask) for bones with an existing track."), false },
		{ &key_insert_new_button, true, false, TTRC("Insert key (based on mask) for all bones."), true },
		{ &key_mod_insert_button, false, true, TTRC("Insert key (based on mask) for modified bones with an existing track."), false },
		{ &key_mod_insert_new_button, true, true, TTRC("Insert new key (based on mask) for all modified bones."), true },
	};
	for (const InsertButton &insert : inserts) {
		Button *button = heap_new(Button);
		*insert.button = button;
		button->set_theme_type_variation(SCENE_NAME(FlatButton));
		button->set_focus_mode(FOCUS_ACCESSIBILITY);
		button->connect(SCENE_NAME(pressed), member_callable(this, &Skeleton3DEditor::insert_keys).bind(insert.all_bones, insert.modified_only));
		button->set_tooltip_text(insert.tooltip);
		button->set_shortcut(insert.is_all_shortcut ? ED_SHORTCUT("skeleton_3d_editor/insert_key_of_all_bones", TTRC("Insert Key (All Bones)"), KeyModifierMask::CMD_OR_CTRL + Key::INSERT) : ED_SHORTCUT("skeleton_3d_editor/insert_key_to_existing_tracks", TTRC("Insert Key (Existing Tracks)"), Key::INSERT));
		animation_hb->add_child(button);
	}
}

void Skeleton3DEditor::_build_bone_tree() {
	bones_section = heap_new(EditorInspectorSection);
	// The tree sits in a section that starts unfolded.
	bones_section->setup("bones", "Bones", skeleton, Color(0.0f, 0.0, 0.0f), true);
	add_child(bones_section);

	bones_section->unfold();

	ScrollContainer *scroll = heap_new(ScrollContainer);
	scroll->set_h_size_flags(SIZE_EXPAND_FILL);
	scroll->set_custom_minimum_size(Size2(1, 350) * EDSCALE);
	bones_section->get_vbox()->add_child(scroll);

	joint_tree = heap_new(Tree);
	// Bone names come from the skeleton, so they are not translated.
	joint_tree->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	joint_tree->set_h_size_flags(SIZE_EXPAND_FILL);
	joint_tree->set_v_size_flags(SIZE_EXPAND_FILL);
	// One column, one selected bone, and no visible root.
	joint_tree->set_select_mode(Tree::SELECT_SINGLE);
	joint_tree->set_columns(1);
	joint_tree->set_hide_root(true);
	joint_tree->set_allow_rmb_select(true);
	joint_tree->set_theme_type_variation("TreeSecondary");
	joint_tree->add_theme_constant_override("scroll_max_sticky_items", 0);
	// Bones can be dragged onto other bones to change their parent.
	SET_DRAG_FORWARDING_GCD(joint_tree, Skeleton3DEditor);
	scroll->add_child(joint_tree);

	pose_editor = heap_new(BonePropertiesEditor(skeleton));
	// The pose editor appears when a bone is selected.
	pose_editor->set_visible(false);
	pose_editor->set_label(TTR("Bone Transform"));
	add_child(pose_editor);
}

void Skeleton3DEditor::create_editors() {
	set_focus_mode(FOCUS_ALL);
	set_h_size_flags(SIZE_EXPAND_FILL);

	file_dialog = heap_new(EditorFileDialog);
	file_dialog->connect("file_selected", member_callable(this, &Skeleton3DEditor::_file_selected));
	add_child(file_dialog);

	topmenu_bar = heap_new(HBoxContainer);
	Entity3DEditor::get_singleton()->add_control_to_menu_panel(topmenu_bar);

	_build_skeleton_menu();
	_build_edit_mode_button();
	_build_keying_buttons();
	_build_bone_tree();

	set_keyable(AnimationPlayerEditor::get_singleton()->get_track_editor()->has_keying());
}
