/**************************************************************************/
/*  sprite_frames_editor_undo.h                                           */

#pragma once

#include "editor/editor_undo_redo_manager.h"

// One undoable edit of a SpriteFrames resource. The dock refreshes after the edit and after its undo.
class SpriteFramesUndo {
	EditorUndoRedoManager *manager = EditorUndoRedoManager::get_singleton();
	Object *editor;
	Object *frames;

public:
	SpriteFramesUndo(Object *in_editor, Object *in_frames) :
			editor(in_editor), frames(in_frames) {}

	// The history that holds the action is the one of `context`, or of the frames when it is null.
	void begin(const String &name, UndoRedo::MergeMode mode = UndoRedo::MERGE_DISABLE, Object *context = nullptr) {
		manager->create_action(name, mode, context ? context : frames);
	}

	// Edits that touch nodes of other resources need their own history, or undo breaks.
	void keep_history_fixed() { manager->force_fixed_history(); }

	template <typename... Args>
	void do_frames(const StringName &method, Args... args) {
		manager->add_do_method(frames, method, args...);
	}
	template <typename... Args>
	void undo_frames(const StringName &method, Args... args) {
		manager->add_undo_method(frames, method, args...);
	}
	template <typename... Args>
	void do_on(Object *target, const StringName &method, Args... args) {
		manager->add_do_method(target, method, args...);
	}
	template <typename... Args>
	void undo_on(Object *target, const StringName &method, Args... args) {
		manager->add_undo_method(target, method, args...);
	}

	// Switches to an animation as part of the edit and goes back when it is undone.
	void select_animation(const StringName &after, const StringName &before) {
		do_on(editor, "_select_animation", after);
		undo_on(editor, "_select_animation", before);
	}

	void commit() {
		do_on(editor, "_update_library");
		undo_on(editor, "_update_library");
		manager->commit_action();
	}
	// Leaves the animation list alone, which keeps a name that is being typed.
	void commit_keeping_list() {
		do_on(editor, "_update_library", true);
		undo_on(editor, "_update_library", true);
		manager->commit_action();
	}
};
