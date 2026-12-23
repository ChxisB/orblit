/**************************************************************************/
/*  animation_library_editor_files.cpp                                    */

#include "core/io/resource_loader.h"
#include "editor/animation/animation_library_editor.h"
#include "editor/animation/animation_library_rules.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/widgets/editor_file_dialog.h"
#include "scene/resources/prefab.h"

using animation_library_rules::SaveBlock;

// Why a picked file holds no library. An imported 3D model is a scene until it
// is imported as a library, so that case gets its own advice.
static String animation_library_wrong_file(const Ref<Resource> &p_resource) {
	if (Ref<Prefab>(p_resource).is_valid()) {
		return TTR(U"The file you selected is an imported scene from a 3D model such as glTF or FBX.\n\nIn Orblit, 3D models can be imported as either scenes or animation libraries, which is why they show up here.\n\nIf you want to use animations from this 3D model, open the Advanced Import Settings\ndialog and save the animations using Actions... → Set Animation Save Paths,\nor import the whole scene as a single AnimationLibrary in the Import dock.");
	}
	return TTR("The file you selected is not a valid AnimationLibrary.\n\nIf the animations you want are inside of this file, save them to a separate file first.");
}

void AnimationLibraryEditor::_file_popup_selected(int p_action) {
	const Ref<AnimationLibrary> library = mixer->get_animation_library(file_dialog_library);
	if (file_dialog_animation == StringName()) {
		_library_file_action(library, p_action);
		return;
	}
	const Ref<Animation> anim = library->get_animation(file_dialog_animation);
	RETURN_IF(anim.is_null());
	_animation_file_action(library, anim, p_action);
}

void AnimationLibraryEditor::_library_file_action(const Ref<AnimationLibrary> &p_library, int p_action) {
	switch (p_action) {
		case FILE_MENU_SAVE: {
			if (animation_library_rules::has_own_file(p_library->get_path())) {
				EditorNode::get_singleton()->save_resource(p_library);
			} else {
				_save_library_as(p_library);
			}
		} break;
		case FILE_MENU_SAVE_AS: {
			_save_library_as(p_library);
		} break;
		case FILE_MENU_MAKE_UNIQUE: {
			_make_library_unique(p_library);
		} break;
		case FILE_MENU_OPEN_IN_INSPECTOR: {
			EditorNode::get_singleton()->push_item(p_library.ptr());
		} break;
	}
}

void AnimationLibraryEditor::_animation_file_action(const Ref<AnimationLibrary> &p_library, const Ref<Animation> &p_animation, int p_action) {
	switch (p_action) {
		case FILE_MENU_SAVE: {
			if (animation_library_rules::has_own_file(p_animation->get_path())) {
				EditorNode::get_singleton()->save_resource(p_animation);
			} else {
				_save_animation_as(p_library, p_animation);
			}
		} break;
		case FILE_MENU_SAVE_AS: {
			_save_animation_as(p_library, p_animation);
		} break;
		case FILE_MENU_MAKE_UNIQUE: {
			_make_animation_unique(p_library, p_animation);
		} break;
		case FILE_MENU_OPEN_IN_INSPECTOR: {
			EditorNode::get_singleton()->push_item(p_animation.ptr());
		} break;
	}
}

// Swaps in a library of this scene's own. Read-only animations are copied too.
void AnimationLibraryEditor::_make_library_unique(const Ref<AnimationLibrary> &p_library) {
	const StringName library_name = file_dialog_library;
	const Ref<AnimationLibrary> copy = heap_new(AnimationLibrary);
	LocalVector<StringName> names;
	p_library->get_animation_list(&names);
	for (const StringName &name : names) {
		Ref<Animation> animation = p_library->get_animation(name);
		if (EditorNode::get_singleton()->is_resource_read_only(animation)) {
			animation = animation->duplicate();
		}
		copy->add_animation(name, animation);
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTR("Make Animation Library Unique: %s"), library_name));
	undo_redo->add_do_method(mixer, "remove_animation_library", library_name);
	undo_redo->add_do_method(mixer, "add_animation_library", library_name, copy);
	undo_redo->add_undo_method(mixer, "remove_animation_library", library_name);
	undo_redo->add_undo_method(mixer, "add_animation_library", library_name, p_library);
	_commit_with_refresh(undo_redo);
	update_tree();
}

void AnimationLibraryEditor::_make_animation_unique(const Ref<AnimationLibrary> &p_library, const Ref<Animation> &p_animation) {
	const StringName name = file_dialog_animation;
	const Ref<Animation> copy = p_animation->duplicate();

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTR("Make Animation Unique: %s"), name));
	undo_redo->add_do_method(p_library.ptr(), "remove_animation", name);
	undo_redo->add_do_method(p_library.ptr(), "add_animation", name, copy);
	undo_redo->add_undo_method(p_library.ptr(), "remove_animation", name);
	undo_redo->add_undo_method(p_library.ptr(), "add_animation", name, p_animation);
	_commit_with_refresh(undo_redo);
	update_tree();
}

void AnimationLibraryEditor::_save_library_as(const Ref<AnimationLibrary> &p_library) {
	switch (animation_library_rules::save_block(p_library->get_path(), _edited_scene_path())) {
		case SaveBlock::NOT_OWNED:
			_show_error(TTR("This animation library can't be saved because it does not belong to the edited scene. Make it unique first."));
			return;
		case SaveBlock::IMPORTED:
			_show_error(TTR("This animation library can't be saved because it was imported from another file. Make it unique first."));
			return;
		case SaveBlock::NONE:
			break;
	}
	file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
	file_dialog->set_title(TTR("Save Library"));
	_suggest_save_path(p_library->get_path(), file_dialog_library);
	_filter_by_type("AnimationLibrary");
	_popup_file_dialog(FileTask::SAVE_LIBRARY);
}

void AnimationLibraryEditor::_save_animation_as(const Ref<AnimationLibrary> &p_library, const Ref<Animation> &p_animation) {
	// The library's path decides, since a built-in animation lives inside it.
	switch (animation_library_rules::save_block(p_library->get_path(), _edited_scene_path())) {
		case SaveBlock::NOT_OWNED:
			_show_error(TTR("This animation can't be saved because it does not belong to the edited scene. Make it unique first."));
			return;
		case SaveBlock::IMPORTED:
			_show_error(TTR("This animation can't be saved because it was imported from another file. Make it unique first."));
			return;
		case SaveBlock::NONE:
			break;
	}
	file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
	file_dialog->set_title(TTR("Save Animation"));
	_suggest_save_path(p_animation->get_path(), file_dialog_animation);
	_filter_by_type("Animation");
	_popup_file_dialog(FileTask::SAVE_ANIMATION);
}

void AnimationLibraryEditor::_load_library() {
	_open_for_loading("AnimationLibrary", FileTask::ADD_LIBRARIES);
}

// Both kinds of load share one title.
void AnimationLibraryEditor::_open_for_loading(const String &p_type, FileTask p_task) {
	file_dialog->set_title(TTR("Load Animation"));
	_filter_by_type(p_type);
	file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILES);
	file_dialog->set_current_file("");
	_popup_file_dialog(p_task);
}

void AnimationLibraryEditor::_suggest_save_path(const String &p_current_path, const String &p_new_name) {
	if (p_current_path.is_resource_file()) {
		file_dialog->set_current_path(p_current_path);
	} else {
		file_dialog->set_current_file(p_new_name + ".oresb");
	}
}

void AnimationLibraryEditor::_filter_by_type(const String &p_type) {
	List<String> extensions;
	ResourceLoader::get_recognized_extensions_for_type(p_type, &extensions);
	file_dialog->clear_filters();
	for (const String &extension : extensions) {
		file_dialog->add_filter("*." + extension);
	}
}

void AnimationLibraryEditor::_popup_file_dialog(FileTask p_task) {
	file_dialog->popup_centered_ratio();
	file_task = p_task;
}

void AnimationLibraryEditor::_load_file(const String &p_path) {
	switch (file_task) {
		case FileTask::SAVE_LIBRARY: {
			const Ref<AnimationLibrary> library = mixer->get_animation_library(file_dialog_library);
			_save_to(library, p_path, vformat(TTR("Save Animation library to File: %s"), file_dialog_library));
		} break;
		case FileTask::SAVE_ANIMATION: {
			const Ref<AnimationLibrary> library = mixer->get_animation_library(file_dialog_library);
			const Ref<Animation> anim = library->get_animation(file_dialog_animation);
			RETURN_IF(anim.is_null());
			_save_to(anim, p_path, vformat(TTR("Save Animation to File: %s"), file_dialog_animation));
		} break;
		default:
			break;
	}
}

// A save that moves the resource is an undo step, which puts the old path back.
void AnimationLibraryEditor::_save_to(const Ref<Resource> &p_resource, const String &p_path, const String &p_label) {
	const String old_path = p_resource->get_path();
	EditorNode::get_singleton()->save_resource_in_path(p_resource, p_path);
	if (p_resource->get_path() == old_path) {
		return;
	}
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(p_label);
	undo_redo->add_do_method(p_resource.ptr(), "set_path", p_resource->get_path());
	undo_redo->add_undo_method(p_resource.ptr(), "set_path", old_path);
	_commit_with_refresh(undo_redo);
}

void AnimationLibraryEditor::_load_files(const PackedStringArray &p_paths) {
	switch (file_task) {
		case FileTask::ADD_LIBRARIES:
			_add_libraries_from(p_paths);
			break;
		case FileTask::ADD_ANIMATIONS:
			_add_animations_from(p_paths);
			break;
		default:
			break;
	}
}

// The whole selection is one undo step, opened by the first file that fits.
// A wrong file outranks one that is already there in the message shown.
void AnimationLibraryEditor::_add_libraries_from(const PackedStringArray &p_paths) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	Vector<String> added;
	String refusal;
	for (const String &path : p_paths) {
		const Ref<Resource> resource = ResourceLoader::load(path);
		const Ref<AnimationLibrary> library = resource;
		if (library.is_null()) {
			refusal = animation_library_wrong_file(resource);
			continue;
		}
		if (animation_library_rules::mixer_holds(mixer, library)) {
			if (refusal.is_empty()) {
				refusal = TTR("Some of the selected libraries were already added to the mixer.");
			}
			continue;
		}

		const String stem = animation_library_rules::name_from_file(path);
		const String name = animation_library_rules::free_name(stem, stem + " ", "", [&](const String &p_name) {
			return mixer->has_animation_library(p_name) || added.has(p_name);
		});
		if (added.is_empty()) {
			undo_redo->create_action(p_paths.size() > 1 ? TTR("Add Animation Libraries") : vformat(TTR("Add Animation Library: %s"), name));
		}
		added.push_back(name);
		undo_redo->add_do_method(mixer, "add_animation_library", name, library);
		undo_redo->add_undo_method(mixer, "remove_animation_library", name);
	}
	_finish_import(!added.is_empty(), refusal);
}

void AnimationLibraryEditor::_add_animations_from(const PackedStringArray &p_paths) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	const Ref<AnimationLibrary> library = mixer->get_animation_library(adding_animation_to_library);
	Vector<String> added;
	String refusal;
	for (const String &path : p_paths) {
		const Ref<Animation> animation = ResourceLoader::load(path);
		if (animation.is_null()) {
			refusal = TTR("Some Animation files were invalid.");
			continue;
		}
		if (animation_library_rules::library_holds(library, animation)) {
			if (refusal.is_empty()) {
				refusal = TTR("Some of the selected animations were already added to the library.");
			}
			continue;
		}

		const String stem = animation_library_rules::name_from_file(path);
		const String name = animation_library_rules::free_name(stem, stem + " ", "", [&](const String &p_name) {
			return library->has_animation(p_name) || added.has(p_name);
		});
		if (added.is_empty()) {
			undo_redo->create_action(p_paths.size() > 1 ? TTR("Load Animations into Library") : vformat(TTR("Load Animation into Library: %s"), name));
		}
		added.push_back(name);
		undo_redo->add_do_method(library.ptr(), "add_animation", name, animation);
		undo_redo->add_undo_method(library.ptr(), "remove_animation", name);
	}
	_finish_import(!added.is_empty(), refusal);
}

void AnimationLibraryEditor::_finish_import(bool p_added, const String &p_refusal) {
	if (p_added) {
		_commit_with_refresh(EditorUndoRedoManager::get_singleton());
	}
	if (!p_refusal.is_empty()) {
		_show_error(p_refusal);
	}
}
