/**************************************************************************/
/*  animation_key_history.cpp                                             */

#include "animation_key_history.h"

#include "editor/editor_undo_redo_manager.h"

namespace AnimationKeyHistory {

void add_do_insert(EditorUndoRedoManager *in_history, Object *in_editor, Animation *in_anim, const AnimationKeyOps::KeySnapshot &in_key) {
	in_history->add_do_method(in_anim, "track_insert_key", in_key.track, in_key.time, in_key.value, in_key.transition);
	if (in_key.bezier) {
		in_history->add_do_method(in_editor, "_bezier_track_set_key_handle_mode_at_time", in_anim, in_key.track, in_key.time, in_key.handle_mode);
	}
}

void add_undo_insert(EditorUndoRedoManager *in_history, Object *in_editor, Animation *in_anim, const AnimationKeyOps::KeySnapshot &in_key) {
	in_history->add_undo_method(in_anim, "track_insert_key", in_key.track, in_key.time, in_key.value, in_key.transition);
	if (in_key.bezier) {
		in_history->add_undo_method(in_editor, "_bezier_track_set_key_handle_mode_at_time", in_anim, in_key.track, in_key.time, in_key.handle_mode);
	}
}

void add_clear_selection(EditorUndoRedoManager *in_history, Object *in_editor, const Ref<Animation> &in_anim) {
	in_history->add_do_method(in_editor, "_clear_selection_for_anim", in_anim);
	in_history->add_undo_method(in_editor, "_clear_selection_for_anim", in_anim);
}

void add_redraw_tracks(EditorUndoRedoManager *in_history, Object *in_editor) {
	in_history->add_do_method(in_editor, "_redraw_tracks");
	in_history->add_undo_method(in_editor, "_redraw_tracks");
}

void add_queue_redraw(EditorUndoRedoManager *in_history, Object *in_object) {
	in_history->add_do_method(in_object, "queue_redraw");
	in_history->add_undo_method(in_object, "queue_redraw");
}

void add_do_marker(EditorUndoRedoManager *in_history, Animation *in_anim, const StringName &in_name, double in_time, const Color &in_color) {
	in_history->add_do_method(in_anim, "add_marker", in_name, in_time);
	in_history->add_do_method(in_anim, "set_marker_color", in_name, in_color);
}

void add_undo_marker(EditorUndoRedoManager *in_history, Animation *in_anim, const StringName &in_name, double in_time) {
	in_history->add_undo_method(in_anim, "add_marker", in_name, in_time);
	in_history->add_undo_method(in_anim, "set_marker_color", in_name, in_anim->get_marker_color(in_name));
}

} //namespace AnimationKeyHistory
