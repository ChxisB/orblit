/**************************************************************************/
/*  animation_bezier_editor_clipboard.cpp                                 */

#include "editor/animation/animation_bezier_editor.h"
#include "editor/editor_undo_redo_manager.h"

void AnimationBezierTrackEdit::_commit_and_redraw(EditorUndoRedoManager *in_undo_redo) {
	// The keys change under the view in both directions, so both redo and undo ask for a redraw.
	in_undo_redo->add_do_method(this, "queue_redraw");
	in_undo_redo->add_undo_method(this, "queue_redraw");
	in_undo_redo->commit_action();
}

void AnimationBezierTrackEdit::duplicate_selected_keys(real_t in_ofs, bool in_ofs_valid) {
	if (selection.is_empty()) {
		return;
	}

	const real_t earliest = _get_selection_start_time();
	const real_t paste_at = _get_insert_position(in_ofs, in_ofs_valid);

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Animation Duplicate Keys"));

	List<Pair<int, real_t>> copies;
	for (const IntPair &key : _get_selection_descending()) {
		const real_t time = animation->track_get_key_time(key.first, key.second);
		const real_t copy_time = time + (paste_at - earliest);
		const int replaced = animation->track_find_key(key.first, copy_time, Animation::FIND_MODE_APPROX);

		undo_redo->add_do_method(animation.ptr(), "track_insert_key", key.first, copy_time, animation->track_get_key_value(key.first, key.second), animation->track_get_key_transition(key.first, key.second));
		undo_redo->add_undo_method(animation.ptr(), "track_remove_key_at_time", key.first, copy_time);
		copies.push_back(Pair<int, real_t>(key.first, copy_time));

		// A key the copy overwrites comes back on undo.
		if (replaced != -1) {
			undo_redo->add_undo_method(animation.ptr(), "track_insert_key", key.first, copy_time, animation->track_get_key_value(key.first, replaced), animation->track_get_key_transition(key.first, replaced));
		}
	}

	_add_selection_replacement(undo_redo, copies);
	_add_key_frame_refresh(undo_redo);
	_commit_and_redraw(undo_redo);
}

void AnimationBezierTrackEdit::copy_selected_keys(bool in_cut) {
	if (selection.is_empty()) {
		return;
	}

	RBMap<AnimationTrackEditor::SelectedKey, AnimationTrackEditor::KeyInfo> keys;
	for (const IntPair &pair : _get_selection_descending()) {
		AnimationTrackEditor::SelectedKey selected;
		selected.track = pair.first;
		selected.key = pair.second;
		AnimationTrackEditor::KeyInfo info;
		info.pos = animation->track_get_key_time(pair.first, pair.second);
		keys.insert(selected, info);
	}
	editor->_set_key_clipboard(selected_track, _get_selection_start_time(), keys);
	if (!in_cut) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Animation Cut Keys"), UndoRedo::MERGE_DISABLE, animation.ptr());
	undo_redo->add_undo_method(this, "_clear_selection_for_anim", animation);
	undo_redo->add_do_method(this, "_clear_selection_for_anim", animation);

	int ordinal = 0;
	for (auto *element = keys.back(); element; element = element->prev()) {
		const int track = element->key().track;
		const int key = element->key().key;
		const float time = element->value().pos;
		undo_redo->add_do_method(animation.ptr(), "track_remove_key_at_time", track, time);
		undo_redo->add_undo_method(animation.ptr(), "track_insert_key", track, time, animation->track_get_key_value(track, key), animation->track_get_key_transition(track, key));
		undo_redo->add_undo_method(this, "_select_at_anim", animation, track, time, ordinal == 0);
		ordinal++;
	}
	ordinal = 0;
	for (auto *element = keys.back(); element; element = element->prev()) {
		undo_redo->add_undo_method(this, "_select_at_anim", animation, element->key().track, element->value().pos, ordinal == 0);
		ordinal++;
	}

	_add_key_frame_refresh(undo_redo);
	_commit_and_redraw(undo_redo);
}

void AnimationBezierTrackEdit::paste_keys(real_t in_ofs, bool in_ofs_valid) {
	const bool can_paste = editor->is_key_clipboard_active() && animation.is_valid() && (selected_track >= 0 && selected_track < animation->get_track_count());
	if (!can_paste) {
		return;
	}

	// The check stops at the first key from another track, as a mixed paste is only warned about.
	bool same_track = true;
	bool all_compatible = true;
	for (const AnimationTrackEditor::KeyClipboard::Key &clip : editor->key_clipboard.keys) {
		if (clip.track != 0) {
			same_track = false;
			break;
		}
		if (!editor->_is_track_compatible(selected_track, clip.value.get_type(), clip.track_type)) {
			all_compatible = false;
			break;
		}
	}

	RETURN_IF_MSG(!all_compatible, "Paste failed: Not all animation keys were compatible with their target tracks");
	if (!same_track) {
		PRINT_WARNING("Pasted animation keys from multiple tracks into single Bezier track");
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Animation Paste Keys"));

	const real_t paste_at = _get_insert_position(in_ofs, in_ofs_valid);
	List<Pair<int, real_t>> pasted;
	for (const AnimationTrackEditor::KeyClipboard::Key &clip : editor->key_clipboard.keys) {
		const real_t paste_time = clip.time + paste_at;
		const int replaced = animation->track_find_key(selected_track, paste_time, Animation::FIND_MODE_APPROX);

		// Keys from other track types become bezier keys with the default handles.
		const bool from_bezier = clip.track_type == Animation::TYPE_BEZIER;
		const Variant value = from_bezier ? clip.value : Variant(animation->make_default_bezier_key(clip.value));

		undo_redo->add_do_method(animation.ptr(), "track_insert_key", selected_track, paste_time, value, clip.transition);
		undo_redo->add_undo_method(animation.ptr(), "track_remove_key_at_time", selected_track, paste_time);
		if (from_bezier) {
			undo_redo->add_do_method(editor, "_bezier_track_set_key_handle_mode_at_time", animation.ptr(), selected_track, paste_time, clip.handle_mode);
		}
		pasted.push_back(Pair<int, real_t>(selected_track, paste_time));

		if (replaced != -1) {
			undo_redo->add_undo_method(animation.ptr(), "track_insert_key", selected_track, paste_time, animation->track_get_key_value(selected_track, replaced), animation->track_get_key_transition(selected_track, replaced));
		}
	}

	_add_selection_replacement(undo_redo, pasted);
	_add_key_frame_refresh(undo_redo);
	_commit_and_redraw(undo_redo);
}

void AnimationBezierTrackEdit::delete_selection() {
	if (selection.is_empty()) {
		return;
	}

	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action(TTR("Animation Delete Keys"));

	for (const IntPair &key : _get_selection_descending()) {
		undo_redo->add_do_method(animation.ptr(), "track_remove_key", key.first, key.second);
		undo_redo->add_undo_method(animation.ptr(), "track_insert_key", key.first, animation->track_get_key_time(key.first, key.second), animation->track_get_key_value(key.first, key.second), 1);
	}
	undo_redo->add_do_method(this, "_clear_selection_for_anim", animation);
	undo_redo->add_undo_method(this, "_clear_selection_for_anim", animation);
	_add_key_frame_refresh(undo_redo);
	undo_redo->commit_action();
}
