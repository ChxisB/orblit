/**************************************************************************/
/*  animation_bezier_editor_icons.cpp                                     */

#include "editor/animation/animation_bezier_editor.h"
#include "editor/editor_undo_redo_manager.h"

bool AnimationBezierTrackEdit::_click_track_icon(const Point2 &in_pos) {
	for (const KeyValue<int, RBMap<int, Rect2>> &row : subtrack_icons) {
		for (const KeyValue<int, Rect2> &icon : row.value) {
			if (icon.value.has_point(in_pos)) {
				_apply_track_icon(row.key, icon.key);
				return true;
			}
		}
	}
	return false;
}

bool AnimationBezierTrackEdit::_click_node_icon(const Point2 &in_pos) {
	for (const KeyValue<String, RBMap<int, Rect2>> &node : node_icons) {
		for (const KeyValue<int, Rect2> &icon : node.value) {
			if (icon.value.has_point(in_pos)) {
				_apply_node_icon(node.key, icon.key);
				return true;
			}
		}
	}
	return false;
}

void AnimationBezierTrackEdit::_apply_track_icon(int in_track, int in_icon) {
	switch (in_icon) {
		case REMOVE_ICON:
			if (!read_only) {
				_remove_track(in_track);
			}
			break;
		case LOCK_ICON:
			// A second click on a locked track unlocks it.
			if (!_unlock_track(in_track)) {
				_lock_track(in_track);
			}
			queue_redraw();
			break;
		case VISIBILITY_ICON:
			if (!_show_track(in_track)) {
				_hide_track(in_track);
			}
			queue_redraw();
			break;
		case SOLO_ICON:
			_solo_track(in_track);
			break;
	}
}

void AnimationBezierTrackEdit::_apply_node_icon(const String &in_path, int in_icon) {
	switch (in_icon) {
		case REMOVE_ICON:
			if (!read_only) {
				_remove_tracks_on_path(in_path);
			}
			break;
		case LOCK_ICON:
			_toggle_locks_on_path(in_path);
			break;
		case VISIBILITY_ICON:
			_toggle_visibility_on_path(in_path);
			break;
		case SOLO_ICON:
			_solo_tracks_on_path(in_path);
			break;
	}
}

bool AnimationBezierTrackEdit::_is_shown_bezier(int in_track) const {
	return animation->track_get_type(in_track) == Animation::TYPE_BEZIER && !hidden_tracks.has(in_track);
}

void AnimationBezierTrackEdit::_reselect_after_removal() {
	selected_track = MIN(selected_track, animation->get_track_count() - 1);
	while (selected_track >= 0 && animation->track_get_type(selected_track) != Animation::TYPE_BEZIER) {
		selected_track--;
	}
}

void AnimationBezierTrackEdit::_add_track_key_reinsertion(EditorUndoRedoManager *in_undo_redo, int in_track, int in_key) {
	in_undo_redo->add_undo_method(
			this,
			"_bezier_track_insert_key_at_anim",
			animation,
			in_track,
			animation->track_get_key_time(in_track, in_key),
			animation->bezier_track_get_key_value(in_track, in_key),
			animation->bezier_track_get_key_in_handle(in_track, in_key),
			animation->bezier_track_get_key_out_handle(in_track, in_key),
			animation->bezier_track_get_key_handle_mode(in_track, in_key));
}

void AnimationBezierTrackEdit::_remove_track(int in_track) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action("Remove Bezier Track", UndoRedo::MERGE_DISABLE, animation.ptr());

	// Locks and hides are indices, so removing a track shifts them.
	undo_redo->add_do_method(this, "_update_locked_tracks_after", in_track);
	undo_redo->add_do_method(this, "_update_hidden_tracks_after", in_track);
	undo_redo->add_do_method(animation.ptr(), "remove_track", in_track);

	undo_redo->add_undo_method(animation.ptr(), "add_track", Animation::TrackType::TYPE_BEZIER, in_track);
	undo_redo->add_undo_method(animation.ptr(), "track_set_path", in_track, animation->track_get_path(in_track));
	if (locked_tracks.has(in_track)) {
		undo_redo->add_undo_method(this, "_lock_track", in_track);
	}
	if (hidden_tracks.has(in_track)) {
		undo_redo->add_undo_method(this, "_hide_track", in_track);
	}
	for (int key = 0; key < animation->track_get_key_count(in_track); key++) {
		_add_track_key_reinsertion(undo_redo, in_track, key);
	}
	undo_redo->commit_action();

	_reselect_after_removal();
}

void AnimationBezierTrackEdit::_remove_tracks_on_path(const String &in_path) {
	EditorUndoRedoManager *undo_redo = EditorUndoRedoManager::get_singleton();
	undo_redo->create_action("Remove Bezier Track", UndoRedo::MERGE_DISABLE, animation.ptr(), true);

	const Vector<int> on_path = _find_tracks_on_path(in_path);
	for (int found = on_path.size() - 1; found >= 0; found--) {
		const int track = on_path[found];
		if (animation->track_get_type(track) != Animation::TYPE_BEZIER) {
			continue;
		}

		undo_redo->add_do_method(this, "_update_locked_tracks_after", track);
		undo_redo->add_do_method(this, "_update_hidden_tracks_after", track);
		undo_redo->add_do_method(animation.ptr(), "remove_track", track);

		for (int key = animation->track_get_key_count(track) - 1; key >= 0; key--) {
			_add_track_key_reinsertion(undo_redo, track, key);
		}
		if (hidden_tracks.has(track)) {
			undo_redo->add_undo_method(this, "_hide_track", track);
		}
		if (locked_tracks.has(track)) {
			undo_redo->add_undo_method(this, "_lock_track", track);
		}
		undo_redo->add_undo_method(animation.ptr(), "track_set_path", track, animation->track_get_path(track));
		undo_redo->add_undo_method(animation.ptr(), "add_track", Animation::TrackType::TYPE_BEZIER, track);
	}
	undo_redo->commit_action();

	_reselect_after_removal();
}

void AnimationBezierTrackEdit::_solo_track(int in_track) {
	bool show_others = true;
	for (int track = 0; track < animation->get_track_count(); track++) {
		if (track != in_track && _is_shown_bezier(track)) {
			show_others = false;
			break;
		}
	}
	// Soloing a hidden track brings it back and leaves the others as they are.
	if (_show_track(in_track)) {
		show_others = false;
	}

	for (int track = 0; track < animation->get_track_count(); track++) {
		if (track == in_track) {
			continue;
		}
		if (show_others) {
			_show_track(track);
		} else {
			_hide_track(track);
		}
	}
	queue_redraw();
}

void AnimationBezierTrackEdit::_solo_tracks_on_path(const String &in_path) {
	const Vector<int> own = _find_tracks_on_path(in_path);

	bool show_others = true;
	for (int track = 0; track < animation->get_track_count() && show_others; track++) {
		show_others = own.has(track) || !_is_shown_bezier(track);
	}
	bool show_own = true;
	for (int i = 0; i < own.size() && show_own; i++) {
		show_own = !_is_shown_bezier(own[i]);
	}
	if (show_own) {
		show_others = false;
	}

	for (int track = 0; track < animation->get_track_count(); track++) {
		if (!own.has(track)) {
			if (show_others) {
				_show_track(track);
			} else {
				_hide_track(track);
			}
		} else if (show_own) {
			_show_track(track);
		}
	}
	queue_redraw();
}

void AnimationBezierTrackEdit::_toggle_locks_on_path(const String &in_path) {
	const Vector<int> own = _find_tracks_on_path(in_path);

	// If every bezier track of the node is locked they all unlock, otherwise they all lock.
	bool unlock = true;
	for (int i = 0; i < own.size() && unlock; i++) {
		unlock = animation->track_get_type(own[i]) != Animation::TYPE_BEZIER || locked_tracks.has(own[i]);
	}
	for (const int track : own) {
		if (unlock) {
			_unlock_track(track);
		} else {
			_lock_track(track);
		}
	}
	queue_redraw();
}

void AnimationBezierTrackEdit::_toggle_visibility_on_path(const String &in_path) {
	const Vector<int> own = _find_tracks_on_path(in_path);

	bool show = true;
	for (int i = 0; i < own.size() && show; i++) {
		show = !_is_shown_bezier(own[i]);
	}
	for (const int track : own) {
		if (show) {
			_show_track(track);
		} else {
			_hide_track(track);
		}
	}
	queue_redraw();
}
