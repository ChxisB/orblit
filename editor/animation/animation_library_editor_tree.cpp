/**************************************************************************/
/*  animation_library_editor_tree.cpp                                     */

#include "editor/animation/animation_library_editor.h"
#include "editor/animation/animation_library_rules.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/file_system/editor_paths.h"
#include "scene/stage/stage.h"

using animation_library_rules::Storage;

static void animation_library_show_storage(TreeItem *p_row, const String &p_path, Storage p_storage) {
	switch (p_storage) {
		case Storage::BUILT_IN:
			p_row->set_text(1, TTR("[built-in]"));
			break;
		case Storage::FOREIGN:
			p_row->set_text(1, TTR("[foreign]"));
			break;
		case Storage::IMPORTED:
			p_row->set_text(1, TTR("[imported]"));
			break;
		case Storage::ON_DISK:
			p_row->set_text(1, p_path.get_file());
			break;
	}
	if (!p_path.is_resource_file()) {
		p_row->set_tooltip_text(1, p_path);
	}
}

void AnimationLibraryEditor::update_tree() {
	if (updating) {
		return;
	}
	tree->clear();
	RETURN_IF_NULL(mixer);

	TreeItem *root = tree->create_item();
	const Vector<String> folded = animation_library_folding::restore(_folding_entry(), mixer);
	LocalVector<StringName> libraries;
	mixer->get_animation_library_list(&libraries);
	for (const StringName &name : libraries) {
		_add_library_row(root, name, folded.has(String(name)));
	}
}

// A library that another file owns can be looked at, but not changed.
void AnimationLibraryEditor::_add_library_row(TreeItem *p_root, const StringName &p_name, bool p_folded) {
	TreeItem *row = tree->create_item(p_root);
	row->set_text(0, p_name);
	row->set_suffix(0, p_name == StringName() ? TTR("[Global]") : String());

	const Ref<AnimationLibrary> library = mixer->get_animation_library(p_name);
	const Storage storage = animation_library_rules::storage_of(library->get_path(), _edited_scene_path());
	animation_library_show_storage(row, library->get_path(), storage);
	const bool locked = storage == Storage::FOREIGN || storage == Storage::IMPORTED;

	row->set_editable(0, true);
	row->set_metadata(0, p_name);
	row->set_icon(0, get_editor_theme_icon("AnimationLibrary"));
	row->add_button(0, get_editor_theme_icon("Add"), BUTTON_ADD, locked, TTR("Add animation to library."));
	row->add_button(0, get_editor_theme_icon("Load"), BUTTON_LOAD, locked, TTR("Load animation from file and add to library."));
	row->add_button(0, get_editor_theme_icon("ActionPaste"), BUTTON_PASTE, locked, TTR("Paste animation to library from clipboard."));
	row->add_button(1, get_editor_theme_icon("Save"), BUTTON_FILE, false, TTR("Save animation library to resource on disk."));
	row->add_button(1, get_editor_theme_icon("Remove"), BUTTON_DELETE, false, TTR("Remove animation library."));
	row->set_custom_bg_color(0, get_theme_color(CACHED_NAME("prop_subsection"), EditorStringName(Editor)));

	LocalVector<StringName> animations;
	library->get_animation_list(&animations);
	for (const StringName &animation : animations) {
		_add_animation_row(row, animation, library->get_animation(animation), locked);
	}
	if (p_folded) {
		row->set_collapsed_recursive(true);
	}
}

void AnimationLibraryEditor::_add_animation_row(TreeItem *p_library_row, const StringName &p_name, const Ref<Animation> &p_animation, bool p_locked) {
	TreeItem *row = tree->create_item(p_library_row);
	row->set_text(0, p_name);
	row->set_editable(0, !p_locked);
	row->set_metadata(0, p_name);
	row->set_icon(0, get_editor_theme_icon("Animation"));
	row->add_button(0, get_editor_theme_icon("ActionCopy"), BUTTON_COPY, p_locked, TTR("Copy animation to clipboard."));

	const String path = p_animation->get_path();
	animation_library_show_storage(row, path, animation_library_rules::storage_of(path, _edited_scene_path()));

	row->add_button(1, get_editor_theme_icon("Save"), BUTTON_FILE, p_locked, TTR("Save animation to resource on disk."));
	row->add_button(1, get_editor_theme_icon("Remove"), BUTTON_DELETE, p_locked, TTR("Remove animation from Library."));
}

// A name that can't be used puts the old one back.
void AnimationLibraryEditor::_item_renamed() {
	TreeItem *row = tree->get_edited();
	const String name = row->get_text(0);
	const String old_name = row->get_metadata(0);
	const bool is_library = row->get_parent() == tree->get_root();

	bool renamed = false;
	if (!animation_library_rules::has_path_characters(name)) {
		renamed = is_library ? _rename_library(old_name, name) : _rename_animation(row->get_parent()->get_metadata(0), old_name, name);
	}

	if (!renamed) {
		row->set_text(0, old_name);
	} else {
		row->set_metadata(0, name);
		if (is_library) {
			row->set_suffix(0, name.is_empty() ? TTR("[Global]") : String());
		}
	}
	_store_folding(row);
}

bool AnimationLibraryEditor::_rename_library(const String &p_from, const String &p_to) {
	if (mixer->has_animation_library(p_to)) {
		return false;
	}
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTR("Rename Animation Library: %s"), p_to));
	undo_redo->add_do_method(mixer, "rename_animation_library", p_from, p_to);
	undo_redo->add_undo_method(mixer, "rename_animation_library", p_to, p_from);
	_commit_keeping_tree(undo_redo);
	return true;
}

bool AnimationLibraryEditor::_rename_animation(const StringName &p_library, const String &p_from, const String &p_to) {
	const Ref<AnimationLibrary> library = mixer->get_animation_library(p_library);
	if (library.is_null() || library->has_animation(p_to)) {
		return false;
	}
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(vformat(TTR("Rename Animation: %s"), p_to));
	undo_redo->add_do_method(library.ptr(), "rename_animation", p_from, p_to);
	undo_redo->add_undo_method(library.ptr(), "rename_animation", p_to, p_from);
	_commit_keeping_tree(undo_redo);
	return true;
}

// Folding is kept for this mixer node in this scene.
animation_library_folding::Entry AnimationLibraryEditor::_folding_entry() const {
	const String scene = mixer->get_stage()->get_edited_scene_root()->get_scene_file_path();
	const String file = EditorPaths::get_singleton()->get_project_settings_dir().path_join("lib_folding.cfg");
	return { file, (scene + String(mixer->get_path())).md5_text() };
}

void AnimationLibraryEditor::_store_folding(TreeItem *p_row) {
	// Only library rows are remembered. Their parent is the hidden root.
	if (p_row->get_parent()->get_parent() != nullptr) {
		return;
	}
	animation_library_folding::store(_folding_entry(), mixer, p_row->get_text(0), p_row->is_collapsed());
}
