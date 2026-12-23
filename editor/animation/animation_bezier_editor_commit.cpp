/**************************************************************************/
/*  animation_bezier_editor_commit.cpp                                    */

#include "editor/animation/animation_bezier_editor.h"
#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/editor_undo_redo_manager.h"
#include "scene/ui/option_button.h"

Vector<AnimationBezierTrackEdit::IntPair> AnimationBezierTrackEdit::_get_selection_descending() const {
	// Removing a key shifts the indices behind it, so keys are always handled from the back.
	Vector<IntPair> keys;
	for (const SelectionSet::Element *element = selection.back(); element; element = element->prev()) {
		keys.push_back(element->get());
	}
	return keys;
}

void AnimationBezierTrackEdit::_add_key_frame_refresh(EditorUndoRedoManager *in_undo_redo) {
	AnimationPlayerEditor *player_editor = AnimationPlayerEditor::get_singleton();
	if (!player_editor) {
		return;
	}
	in_undo_redo->add_do_method(player_editor, "_animation_update_key_frame");
	in_undo_redo->add_undo_method(player_editor, "_animation_update_key_frame");
}

void AnimationBezierTrackEdit::_add_key_removals(EditorUndoRedoManager *in_undo_redo, const Vector<IntPair> &in_keys) {
	for (const IntPair &key : in_keys) {
		in_undo_redo->add_do_method(animation.ptr(), "track_remove_key", key.first, key.second);
	}
}

void AnimationBezierTrackEdit::_add_overlap_removals(EditorUndoRedoManager *in_undo_redo, const Vector<IntPair> &in_keys, const SelectionTransform &in_transform, Vector<AnimMoveRestore> &out_restores) {
	// A key that lands on one outside the selection replaces it, so the undo must bring that one back.
	for (const IntPair &key : in_keys) {
		const real_t new_time = in_transform.map_time(animation->track_get_key_time(key.first, key.second));
		const int existing = animation->track_find_key(key.first, new_time, Animation::FIND_MODE_APPROX);
		if (existing == -1 || selection.has(IntPair(key.first, existing))) {
			continue;
		}

		in_undo_redo->add_do_method(animation.ptr(), "track_remove_key_at_time", key.first, new_time);

		AnimMoveRestore restore;
		restore.key = animation->track_get_key_value(key.first, existing);
		restore.track = key.first;
		restore.time = new_time;
		restore.handle_mode = animation->bezier_track_get_key_handle_mode(key.first, existing);
		out_restores.push_back(restore);
	}
}

void AnimationBezierTrackEdit::_add_transformed_insertions(EditorUndoRedoManager *in_undo_redo, const Vector<IntPair> &in_keys, const SelectionTransform &in_transform, bool in_inserted_key) {
	for (const IntPair &pair : in_keys) {
		const real_t new_time = in_transform.map_time(animation->track_get_key_time(pair.first, pair.second));

		Array key = animation->track_get_key_value(pair.first, pair.second);
		const real_t value = key[0];
		key[0] = in_transform.map_value(value);

		// A key that was just inserted takes the mode picked in the toolbar and gets its handles computed.
		Animation::HandleMode handle_mode = animation->bezier_track_get_key_handle_mode(pair.first, pair.second);
		Animation::HandleSetMode set_mode = Animation::HANDLE_SET_MODE_NONE;
		if (in_inserted_key) {
			handle_mode = (Animation::HandleMode)editor->bezier_key_mode->get_selected_id();
			set_mode = Animation::HANDLE_SET_MODE_AUTO;
		}

		in_undo_redo->add_do_method(this, "_bezier_track_insert_key_at_anim", animation, pair.first, new_time, key[0], Vector2(key[1], key[2]), Vector2(key[3], key[4]), handle_mode, set_mode);
	}
}

void AnimationBezierTrackEdit::_add_key_restores(EditorUndoRedoManager *in_undo_redo, const Vector<IntPair> &in_keys) {
	for (const IntPair &pair : in_keys) {
		const Array key = animation->track_get_key_value(pair.first, pair.second);
		in_undo_redo->add_undo_method(this, "_bezier_track_insert_key_at_anim", animation, pair.first, animation->track_get_key_time(pair.first, pair.second), key[0], Vector2(key[1], key[2]), Vector2(key[3], key[4]), animation->bezier_track_get_key_handle_mode(pair.first, pair.second));
	}
}

void AnimationBezierTrackEdit::_add_overlap_restores(EditorUndoRedoManager *in_undo_redo, const Vector<AnimMoveRestore> &in_restores) {
	for (const AnimMoveRestore &restore : in_restores) {
		const Array key = restore.key;
		in_undo_redo->add_undo_method(animation.ptr(), "track_insert_key", restore.track, restore.time, restore.key, 1);
		in_undo_redo->add_undo_method(this, "_bezier_track_insert_key_at_anim", animation, restore.track, restore.time, key[0], Vector2(key[1], key[2]), Vector2(key[3], key[4]), restore.handle_mode);
	}
}

void AnimationBezierTrackEdit::_add_reselection(EditorUndoRedoManager *in_undo_redo, const Vector<IntPair> &in_keys, const SelectionTransform &in_transform) {
	in_undo_redo->add_do_method(this, "_clear_selection_for_anim", animation);
	in_undo_redo->add_undo_method(this, "_clear_selection_for_anim", animation);

	int ordinal = 0;
	for (const IntPair &key : in_keys) {
		const real_t old_time = animation->track_get_key_time(key.first, key.second);
		in_undo_redo->add_do_method(this, "_select_at_anim", animation, key.first, in_transform.map_time(old_time), ordinal == 0);
		in_undo_redo->add_undo_method(this, "_select_at_anim", animation, key.first, old_time, ordinal == 0);
		ordinal++;
	}
}

void AnimationBezierTrackEdit::_commit_key_move() {
	const SelectionTransform transform = SelectionTransform::moved(key_drag.offset);
	const Vector<IntPair> keys = _get_selection_descending();

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Move Bezier Points"));

	// The keys leave their places first and are put back at the new ones, so no index is stale.
	Vector<AnimMoveRestore> restores;
	_add_key_removals(undo_redo, keys);
	_add_overlap_removals(undo_redo, keys, transform, restores);
	_add_transformed_insertions(undo_redo, keys, transform, key_drag.inserted_key);

	for (const IntPair &key : keys) {
		const real_t new_time = animation->track_get_key_time(key.first, key.second) + key_drag.offset.x;
		undo_redo->add_undo_method(animation.ptr(), "track_remove_key_at_time", key.first, new_time);
	}
	_add_key_restores(undo_redo, keys);
	_add_overlap_restores(undo_redo, restores);
	_add_reselection(undo_redo, keys, transform);
	_add_key_frame_refresh(undo_redo);
	undo_redo->commit_action();
}

void AnimationBezierTrackEdit::_commit_key_scale() {
	const SelectionTransform transform = SelectionTransform::scaled(scale_drag.offset, scale_drag.pivot, scale_drag.scale);
	const Vector<IntPair> keys = _get_selection_descending();

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Scale Bezier Points"));

	Vector<AnimMoveRestore> restores;
	_add_key_removals(undo_redo, keys);
	_add_overlap_removals(undo_redo, keys, transform, restores);
	_add_transformed_insertions(undo_redo, keys, transform, false);

	// A scale can bring two selected keys together, so a key may already be gone when the undo runs.
	for (const IntPair &key : keys) {
		const real_t new_time = transform.map_time(animation->track_get_key_time(key.first, key.second));
		undo_redo->add_undo_method(this, "_track_remove_key_at_time_if_exists", animation, key.first, new_time);
	}
	_add_key_restores(undo_redo, keys);
	_add_overlap_restores(undo_redo, restores);
	_add_reselection(undo_redo, keys, transform);
	_add_key_frame_refresh(undo_redo);
	undo_redo->commit_action();
}

void AnimationBezierTrackEdit::_add_selection_replacement(EditorUndoRedoManager *in_undo_redo, const List<Pair<int, real_t>> &in_new_selection) {
	in_undo_redo->add_do_method(this, "_clear_selection_for_anim", animation);
	in_undo_redo->add_undo_method(this, "_clear_selection_for_anim", animation);

	int ordinal = 0;
	for (const Pair<int, real_t> &entry : in_new_selection) {
		in_undo_redo->add_do_method(this, "_select_at_anim", animation, entry.first, entry.second, ordinal == 0);
		ordinal++;
	}

	ordinal = 0;
	for (const IntPair &key : _get_selection_descending()) {
		in_undo_redo->add_undo_method(this, "_select_at_anim", animation, key.first, animation->track_get_key_time(key.first, key.second), ordinal == 0);
		ordinal++;
	}
}
