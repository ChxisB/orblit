/**************************************************************************/
/*  animation_library_editor.cpp                                          */

#include "animation_library_editor.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/stage/stage.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/margin_container.h"

void AnimationLibraryEditor::set_animation_mixer(Object *p_mixer) {
	mixer = Object::cast_to<AnimationMixer>(p_mixer);
}

void AnimationLibraryEditor::show_dialog() {
	update_tree();
	popup_centered_ratio(0.5);
}

void AnimationLibraryEditor::_show_error(const String &p_message) {
	error_dialog->set_text(p_message);
	error_dialog->popup_centered();
}

String AnimationLibraryEditor::_edited_scene_path() const {
	const Entity *root = get_stage()->get_edited_scene_root();
	return root ? root->get_scene_file_path() : String();
}

// Every change also tells whoever shows the libraries, both ways.
void AnimationLibraryEditor::_commit_with_refresh(EditorUndoRedoManager *p_undo_redo) {
	p_undo_redo->add_do_method(this, "_update_editor", mixer);
	p_undo_redo->add_undo_method(this, "_update_editor", mixer);
	p_undo_redo->commit_action();
}

void AnimationLibraryEditor::_commit_keeping_tree(EditorUndoRedoManager *p_undo_redo) {
	updating = true;
	_commit_with_refresh(p_undo_redo);
	updating = false;
}

void AnimationLibraryEditor::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_THEME_CHANGED: {
			new_library_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Add")));
			load_library_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Load")));
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED: {
			tree->set_column_title(0, TTR("Resource"));
			tree->set_column_title(1, TTR("Storage"));
		} break;
	}
}

void AnimationLibraryEditor::_update_editor(Object *p_mixer) {
	emit_signal("update_editor", p_mixer);
}

// The dialog takes the keyboard, so undo and redo are passed on by hand.
void AnimationLibraryEditor::shortcut_input(const Ref<InputEvent> &p_event) {
	const Ref<InputEventKey> key = p_event;
	if (key.is_null() || !key->is_pressed()) {
		return;
	}
	const bool undo = ED_IS_SHORTCUT("ui_undo", p_event);
	if (undo) {
		EditorNode::get_singleton()->undo();
	}
	const bool redo = ED_IS_SHORTCUT("ui_redo", p_event);
	if (redo) {
		EditorNode::get_singleton()->redo();
	}
	if (undo || redo) {
		set_input_as_handled();
	}
}

void AnimationLibraryEditor::register_members() {
	ClassRegistry::bind_method(D_METHOD("_update_editor", "mixer"), &AnimationLibraryEditor::_update_editor);
	ADD_SIGNAL(MethodInfo("update_editor"));
}

// Asks for the name of a new library or animation.
void AnimationLibraryEditor::_build_name_dialog() {
	add_library_dialog = heap_new(ConfirmationDialog);
	add_library_dialog->set_title(TTRC("Library Name:"));

	VBoxContainer *rows = heap_new(VBoxContainer);
	add_library_name = heap_new(LineEdit);
	rows->add_child(add_library_name);
	add_library_name->connect(SCENE_NAME(text_changed), member_callable(this, &AnimationLibraryEditor::_add_library_validate));
	add_child(add_library_dialog);

	add_library_validate = heap_new(Label);
	rows->add_child(add_library_validate);
	add_library_dialog->add_child(rows);
	add_library_dialog->connect(SCENE_NAME(confirmed), member_callable(this, &AnimationLibraryEditor::_add_library_confirm));
	add_library_dialog->register_text_enter(add_library_name);
}

// The two library buttons above the tree.
Control *AnimationLibraryEditor::_build_contents() {
	VBoxContainer *contents = heap_new(VBoxContainer);
	HBoxContainer *toolbar = heap_new(HBoxContainer);
	toolbar->add_spacer(true);

	new_library_button = heap_new(Button(TTRC("New Library")));
	new_library_button->set_tooltip_text(TTRC("Create new empty animation library."));
	new_library_button->connect(SCENE_NAME(pressed), member_callable(this, &AnimationLibraryEditor::_ask_for_library));
	toolbar->add_child(new_library_button);

	load_library_button = heap_new(Button(TTRC("Load Library")));
	load_library_button->set_tooltip_text(TTRC("Load animation library from disk."));
	load_library_button->connect(SCENE_NAME(pressed), member_callable(this, &AnimationLibraryEditor::_load_library));
	toolbar->add_child(load_library_button);
	contents->add_child(toolbar);

	MarginContainer *frame = heap_new(MarginContainer);
	frame->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	frame->set_theme_type_variation("NoBorderHorizontalWindow");
	contents->add_child(frame);
	_build_tree(frame);
	return contents;
}

void AnimationLibraryEditor::_build_tree(Control *p_parent) {
	tree = heap_new(Tree);
	// Rows are resource names, which are never translated.
	tree->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	tree->set_theme_type_variation("TreeTable");
	tree->set_columns(2);
	tree->set_column_titles_visible(true);
	tree->set_column_expand(0, true);
	tree->set_column_custom_minimum_width(1, EDSCALE * 250);
	tree->set_column_expand(1, false);
	tree->set_hide_root(true);
	tree->set_hide_folding(false);
	tree->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_BOTTOM);
	p_parent->add_child(tree);
	tree->connect("item_edited", member_callable(this, &AnimationLibraryEditor::_item_renamed));
	tree->connect("button_clicked", member_callable(this, &AnimationLibraryEditor::_button_pressed));
	tree->connect("item_collapsed", member_callable(this, &AnimationLibraryEditor::_store_folding));
}

AnimationLibraryEditor::AnimationLibraryEditor() {
	set_title(TTRC("Edit Animation Libraries"));
	set_shortcut_input_enabled(true);

	file_dialog = heap_new(EditorFileDialog);
	add_child(file_dialog);
	file_dialog->connect("file_selected", member_callable(this, &AnimationLibraryEditor::_load_file));
	file_dialog->connect("files_selected", member_callable(this, &AnimationLibraryEditor::_load_files));

	_build_name_dialog();
	Control *contents = _build_contents();

	file_popup = heap_new(PopupMenu);
	add_child(file_popup);
	file_popup->connect(SCENE_NAME(id_pressed), member_callable(this, &AnimationLibraryEditor::_file_popup_selected));

	add_child(contents);

	error_dialog = heap_new(AcceptDialog);
	error_dialog->set_flag(Window::FLAG_RESIZE_DISABLED, true);
	error_dialog->set_title(TTRC("Error:"));
	add_child(error_dialog);
}
