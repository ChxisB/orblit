/**************************************************************************/
/*  animation_key_history.h                                               */

#pragma once

#include "core/math/color.h"
#include "core/object/ref_counted.h"
#include "editor/animation/animation_key_ops.h"

class EditorUndoRedoManager;

// Undo history entries that the key actions of the track editor write the same way.
// Each call queues both sides of a step, or the one side named.
namespace AnimationKeyHistory {

void add_do_insert(EditorUndoRedoManager *in_history, Object *in_editor, Animation *in_anim, const AnimationKeyOps::KeySnapshot &in_key);
void add_undo_insert(EditorUndoRedoManager *in_history, Object *in_editor, Animation *in_anim, const AnimationKeyOps::KeySnapshot &in_key);

// Drops the key selection of the animation when the action runs or is undone.
void add_clear_selection(EditorUndoRedoManager *in_history, Object *in_editor, const Ref<Animation> &in_anim);

// Redraws the track rows when the action runs or is undone.
void add_redraw_tracks(EditorUndoRedoManager *in_history, Object *in_editor);

// Redraws an object when the action runs or is undone.
void add_queue_redraw(EditorUndoRedoManager *in_history, Object *in_object);

// A marker with its color, added when the action runs.
void add_do_marker(EditorUndoRedoManager *in_history, Animation *in_anim, const StringName &in_name, double in_time, const Color &in_color);

// Puts a marker back at a time when the action is undone. It gets the color it has now.
void add_undo_marker(EditorUndoRedoManager *in_history, Animation *in_anim, const StringName &in_name, double in_time);

} //namespace AnimationKeyHistory
