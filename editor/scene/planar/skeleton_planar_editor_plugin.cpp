/**************************************************************************/
/*  skeleton_planar_editor_plugin.cpp                                         */

#include "skeleton_planar_editor_plugin.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/canvas_item_editor_plugin.h"
#include "scene/ui/dialogs.h"
#include "scene/ui/menu_button.h"

void Skeleton2DEditor::_node_removed(Entity *in_node_arg) {
	if (in_node_arg == node) {
		node = nullptr;
		options->hide();
	}
}

void Skeleton2DEditor::edit(Skeleton2D *in_sprite) {
	node = in_sprite;
}

void Skeleton2DEditor::_menu_option(int in_option) {
	if (!node) {
		return;
	}

	switch (in_option) {
		case MENU_OPTION_SET_REST: {
			if (node->get_bone_count() == 0) {
				err_dialog->set_text(TTR("This skeleton has no bones, create some children Bone2D nodes."));
				err_dialog->popup_centered();
				return;
			}
			EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
			ur->create_action(TTR("Set Rest Pose to Bones"));
			for (int i = 0; i < node->get_bone_count(); i++) {
				Bone2D *bone = node->get_bone(i);
				ur->add_do_method(bone, "set_transform", bone->get_rest());
				ur->add_undo_method(bone, "set_transform", bone->get_transform());
			}
			ur->commit_action();

		} break;
		case MENU_OPTION_MAKE_REST: {
			if (node->get_bone_count() == 0) {
				err_dialog->set_text(TTR("This skeleton has no bones, create some children Bone2D nodes."));
				err_dialog->popup_centered();
				return;
			}
			EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
			ur->create_action(TTR("Create Rest Pose from Bones"));
			for (int i = 0; i < node->get_bone_count(); i++) {
				Bone2D *bone = node->get_bone(i);
				ur->add_do_method(bone, "set_rest", bone->get_transform());
				ur->add_undo_method(bone, "set_rest", bone->get_rest());
			}
			ur->commit_action();

		} break;
	}
}

Skeleton2DEditor::Skeleton2DEditor() {
	options = heap_new(MenuButton);

	CanvasItemEditor::get_singleton()->add_control_to_menu_panel(options);

	options->set_text(TTR("Skeleton2D"));
	options->set_button_icon(EditorNode::get_singleton()->get_editor_theme()->get_icon(CACHED_NAME("Skeleton2D"), EditorStringName(EditorIcons)));
	options->set_flat(false);
	options->set_theme_type_variation("FlatMenuButtonNoIconTint");

	options->get_popup()->add_item(TTR("Reset to Rest Pose"), MENU_OPTION_SET_REST);
	options->get_popup()->add_separator();
	// Use the "Overwrite" word to highlight that this is a destructive operation.
	options->get_popup()->add_item(TTR("Overwrite Rest Pose"), MENU_OPTION_MAKE_REST);
	options->set_switch_on_hover(true);

	options->get_popup()->connect(SCENE_NAME(id_pressed), member_callable(this, &Skeleton2DEditor::_menu_option));

	err_dialog = heap_new(AcceptDialog);
	err_dialog->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	add_child(err_dialog);
}

void Skeleton2DEditorPlugin::edit(Object *in_object) {
	sprite_editor->edit(Object::cast_to<Skeleton2D>(in_object));
}

bool Skeleton2DEditorPlugin::handles(Object *in_object) const {
	return in_object->is_class("Skeleton2D");
}

void Skeleton2DEditorPlugin::make_visible(bool in_visible) {
	if (in_visible) {
		sprite_editor->options->show();
	} else {
		sprite_editor->options->hide();
		sprite_editor->edit(nullptr);
	}
}

Skeleton2DEditorPlugin::Skeleton2DEditorPlugin() {
	sprite_editor = heap_new(Skeleton2DEditor);
	EditorNode::get_singleton()->get_gui_base()->add_child(sprite_editor);
	make_visible(false);

	//sprite_editor->options->hide();
}
