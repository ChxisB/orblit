/**************************************************************************/
/*  ai_undo.cpp                                                           */

#include "ai_undo.h"

void AiCall::run() const {
	RETURN_IF_NULL(target);
	Vector<const Variant *> pointers;
	for (const Variant &arg : args) {
		pointers.push_back(&arg);
	}
	Callable::CallError error;
	target->callp(method, pointers.ptrw(), pointers.size(), error);
	RETURN_IF_MSG(error.error != Callable::CallError::CALL_OK, vformat("The call to %s failed.", method));
}

Vector<AiCall> AiStep::get_redo_calls() const {
	Vector<AiCall> calls;
	for (const AiChange &change : changes) {
		calls.append_array(change.redo);
	}
	return calls;
}

Vector<AiCall> AiStep::get_undo_calls() const {
	Vector<AiCall> calls;
	for (int i = changes.size() - 1; i >= 0; i--) {
		calls.append_array(changes[i].undo);
	}
	return calls;
}

void AiUndo::apply(const AiChange &in_change) {
	for (const AiCall &call : in_change.redo) {
		call.run();
	}
	step.changes.push_back(in_change);
}

void AiUndo::commit(const String &in_label) {
	if (!step.changes.is_empty()) {
		step.label = in_label;
		push(step);
	}
	step = AiStep();
}

void AiUndo::cancel() {
	for (const AiCall &call : step.get_undo_calls()) {
		call.run();
	}
	// The undo calls have taken these out of the scene, so nothing else holds them.
	for (Object *owned : step.redo_owned) {
		heap_delete(owned);
	}
	step = AiStep();
}
