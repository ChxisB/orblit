/**************************************************************************/
/*  ai_undo.h                                                             */

#pragma once

#include "core/containers/vector.h"
#include "core/object/object.h"
#include "core/string/ustring.h"
#include "core/variant/variant.h"

#include <functional>

// A method call on an object. The editor's history stores changes in this form.
struct AiCall {
	Object *target = nullptr;
	StringName method;
	Vector<Variant> args;

	void run() const;
};

// One change. Both lists run in the order given. The redo list has been run when the change is recorded.
struct AiChange {
	Vector<AiCall> redo;
	Vector<AiCall> undo;
};

// The changes of one tool call. The editor turns it into one undo action.
struct AiStep {
	String label;
	Vector<AiChange> changes;
	// Objects the redo side owns, so they die with the step when the step is dropped from the history.
	Vector<Object *> redo_owned;
	// Objects the undo side owns, such as an entity taken out of the scene.
	Vector<Object *> undo_owned;

	Vector<AiCall> get_redo_calls() const;
	// Every undo call in the order that takes the step back: the last change first.
	Vector<AiCall> get_undo_calls() const;
};

// Collects the changes of a tool call as they are made. A step ends in a commit, which hands it to the history,
// or in a cancel, which takes every change back.
class AiUndo {
	AiStep step;
	std::function<void(const AiStep &)> push;

public:
	explicit AiUndo(const std::function<void(const AiStep &)> &in_push) :
			push(in_push) {}

	// Runs the redo calls now and keeps the change.
	void apply(const AiChange &in_change);
	void own_on_redo(Object *in_object) { step.redo_owned.push_back(in_object); }
	void own_on_undo(Object *in_object) { step.undo_owned.push_back(in_object); }

	bool is_empty() const { return step.changes.is_empty(); }

	void commit(const String &in_label);
	void cancel();
};
