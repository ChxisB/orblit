/**************************************************************************/
/*  animation_library_editor_actions.cpp                                  */

#include "editor/animation/animation_library_editor.h"
#include "editor/animation/animation_library_rules.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/settings/editor_settings.h"
#include "scene/ui/line_edit.h"

void AnimationLibraryEditor::_button_pressed(TreeItem *p_row, int p_column, int p_button, MouseButton p_mouse_button) {
	if (p_row->get_parent() == tree->get_root()) {
		_library_button_pressed(p_row, p_button);
	} else {
		_animation_button_pressed(p_row, p_button);
	}
}

void AnimationLibraryEditor::_library_button_pressed(TreeItem *p_row, int p_button) {
	const StringName name = p_row->get_metadata(0);
	const Ref<AnimationLibrary> library = mixer->get_animation_library(name);
	switch (p_button) {
		case BUTTON_ADD: {
			adding_animation = true;
			adding_animation_to_library = name;
			_ask_for_name();
		} break;
		case BUTTON_LOAD: {
			adding_animation_to_library = name;
			_open_for_loading("Animation", FileTask::ADD_ANIMATIONS);
		} break;
		case BUTTON_PASTE: {
			_paste_animation(library);
		} break;
		case BUTTON_FILE: {
			_show_file_menu(p_row);
			file_dialog_library = name;
			file_dialog_animation = StringName();
		} break;
		case BUTTON_DELETE: {
			_remove_library(name, library);
		} break;
	}
}

void AnimationLibraryEditor::_animation_button_pressed(TreeItem *p_row, int p_button) {
	const StringName library_name = p_row->get_parent()->get_metadata(0);
	const StringName name = p_row->get_metadata(0);
	const Ref<AnimationLibrary> library = mixer->get_animation_library(library_name);
	const Ref<Animation> anim = library->get_animation(name);
	RETURN_IF(anim.is_null());
	switch (p_button) {
		case BUTTON_COPY: {
			// The name travels with the copy, for the paste to use.
			if (anim->get_name() == "") {
				anim->set_name(name);
			}
			EditorSettings::get_singleton()->set_resource_clipboard(anim);
		} break;
		case BUTTON_FILE: {
			_show_file_menu(p_row);
			file_dialog_library = library_name;
			file_dialog_animation = name;
		} break;
		case BUTTON_DELETE: {
			_remove_animation(library, name, anim);
		} break;
	}
}

// Opens the file menu under the row's storage column.
void AnimationLibraryEditor::_show_file_menu(TreeItem *p_row) {
	file_popup->clear();
	file_popup->add_item(TTR("Save"), FILE_MENU_SAVE);
	file_popup->add_item(TTR("Save As"), FILE_MENU_SAVE_AS);
	file_popup->add_separator();
	file_popup->add_item(TTR("Make Unique"), FILE_MENU_MAKE_UNIQUE);
	file_popup->add_separator();
	file_popup->add_item(TTR("Open in Inspector"), FILE_MENU_OPEN_IN_INSPECTOR);

	const Rect2 cell = tree->get_item_rect(p_row, 1, 0);
	const Vector2 below = tree->get_screen_transform().xform(cell.position + Vector2(0, cell.size.height));
	file_popup->popup(Rect2(below, Size2()));
}

void AnimationLibraryEditor::_ask_for_library() {
	adding_animation = false;
	adding_animation_to_library = StringName();
	_ask_for_name();
}

void AnimationLibraryEditor::_ask_for_name() {
	add_library_name->set_text("");
	add_library_dialog->popup_centered();
	add_library_name->grab_focus();
	_add_library_validate("");
}

void AnimationLibraryEditor::_add_library_validate(const String &p_name) {
	String error;
	String accepted;
	if (adding_animation) {
		const Ref<AnimationLibrary> al = mixer->get_animation_library(adding_animation_to_library);
		RETURN_IF(al.is_null());
		error = animation_library_rules::animation_name_error(al, p_name);
		accepted = TTR("Animation name is valid.");
	} else {
		error = animation_library_rules::library_name_error(mixer, p_name);
		accepted = p_name.is_empty() ? TTR("Global library will be created.") : TTR("Library name is valid.");
	}

	const bool valid = error.is_empty();
	const StringName color = valid ? CACHED_NAME("success_color") : CACHED_NAME("error_color");
	add_library_validate->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(color, EditorStringName(Editor)));
	add_library_validate->set_text(valid ? accepted : error);
	add_library_dialog->get_ok_button()->set_disabled(!valid);
}

void AnimationLibraryEditor::_add_library_confirm() {
	const String name = add_library_name->get_text();
	if (adding_animation) {
		const Ref<AnimationLibrary> al = mixer->get_animation_library(adding_animation_to_library);
		RETURN_IF(al.is_null());
		Ref<Animation> animation;
		animation.instantiate();
		_add_animation(al, name, animation);
		return;
	}

	Ref<AnimationLibrary> library;
	library.instantiate();
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTR("Add Animation Library: %s"), name));
	undo_redo->add_do_method(mixer, "add_animation_library", name, library);
	undo_redo->add_undo_method(mixer, "remove_animation_library", name);
	_commit_with_refresh(undo_redo);
}

void AnimationLibraryEditor::_add_animation(const Ref<AnimationLibrary> &p_library, const String &p_name, const Ref<Animation> &p_animation) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTR("Add Animation to Library: %s"), p_name));
	undo_redo->add_do_method(p_library.ptr(), "add_animation", p_name, p_animation);
	undo_redo->add_undo_method(p_library.ptr(), "remove_animation", p_name);
	_commit_with_refresh(undo_redo);
}

void AnimationLibraryEditor::_paste_animation(const Ref<AnimationLibrary> &p_library) {
	Ref<Animation> animation = EditorSettings::get_singleton()->get_resource_clipboard();
	if (animation.is_null()) {
		_show_error(TTR("No animation resource in clipboard!"));
		return;
	}
	// Someone pasting a built-in animation expects a copy, not a shared one.
	if (!animation->get_path().is_resource_file()) {
		animation = animation->duplicate();
	}

	const String base = animation->get_name() != "" ? animation->get_name() : TTR("Pasted Animation");
	const String name = animation_library_rules::free_name(base, base + " (", ")", [&](const String &p_name) {
		return p_library->has_animation(p_name);
	});
	_add_animation(p_library, name, animation);
}

void AnimationLibraryEditor::_remove_library(const StringName &p_name, const Ref<AnimationLibrary> &p_library) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTR("Remove Animation Library: %s"), p_name));
	undo_redo->add_do_method(mixer, "remove_animation_library", p_name);
	undo_redo->add_undo_method(mixer, "add_animation_library", p_name, p_library);
	_commit_with_refresh(undo_redo);
}

void AnimationLibraryEditor::_remove_animation(const Ref<AnimationLibrary> &p_library, const StringName &p_name, const Ref<Animation> &p_animation) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTR("Remove Animation from Library: %s"), p_name));
	undo_redo->add_do_method(p_library.ptr(), "remove_animation", p_name);
	undo_redo->add_undo_method(p_library.ptr(), "add_animation", p_name, p_animation);
	_commit_with_refresh(undo_redo);
}
