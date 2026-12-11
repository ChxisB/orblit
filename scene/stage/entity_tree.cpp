/**************************************************************************/
/*  entity_tree.cpp                                                       */

#include "core/object/class_registry.h"
#include "scene/stage/entity.h"
#include "scene/stage/stage.h"
#include "scene/stage/viewport.h"
#ifdef DEBUG_ENABLED
#include "scene/debugger/scene_debugger.h"
#endif

// A change of stage is one exit, one entry and one change report to the stage joined.
void Entity::_set_tree(Stage *in_tree_arg) {
	if (data.tree) {
		_propagate_exit_tree();
	}

	data.tree = in_tree_arg;
	if (!data.tree) {
		return;
	}

	_propagate_enter_tree();
	// A root has nothing to wait for. A node added under an unready parent is readied by that parent.
	if (!data.parent || data.parent->data.ready_notified) {
		_propagate_ready();
	}

	// A callback above can take the node out again, so the stage is read afresh.
	if (data.tree) {
		data.tree->stage_changed();
	}
}

// Derived from the parent, which has always entered before its children.
void Entity::_attach_to_stage() {
	if (data.parent) {
		data.tree = data.parent->data.tree;
		data.depth = data.parent->data.depth + 1;
	} else {
		data.depth = 1;
	}

	Viewport *own_viewport = Object::cast_to<Viewport>(this);
	data.viewport = !own_viewport && data.parent ? data.parent->data.viewport : own_viewport;

	// Groups joined outside a stage only get their stage-side record now.
	for (KeyValue<StringName, GroupData> &membership : data.grouped) {
		membership.value.group = data.tree->add_to_group(membership.key, this);
	}
}

void Entity::_detach_from_stage() {
	for (KeyValue<StringName, GroupData> &membership : data.grouped) {
		data.tree->remove_from_group(membership.key, this);
		membership.value.group = nullptr;
	}

	data.viewport = nullptr;
	if (data.tree) {
		data.tree->stage_changed();
	}

	data.ready_notified = false;
	data.tree = nullptr;
	data.depth = -1;
}

void Entity::_emit_on_parent(const StringName &in_signal) {
	if (!data.parent) {
		return;
	}
	const Variant self = this;
	const Variant *arguments = &self;
	data.parent->emit_signalp(in_signal, &arguments, 1);
}

// Parents enter before children, so a child can rely on everything above it.
void Entity::_propagate_enter_tree() {
	_attach_to_stage();

	notification(NOTIFICATION_ENTER_STAGE);
	ORBLIT_VIRTUAL_CALL(_enter_stage);
	emit_signal(SCENE_NAME(stage_entered));
	data.tree->entity_added(this);
	_emit_on_parent(CACHED_NAME("child_entered_stage"));

	// A child added by one of the callbacks above is already inside.
	_visit_children_blocked([](Entity *in_child) {
		if (!in_child->is_inside_stage()) {
			in_child->_propagate_enter_tree();
		}
	});

#ifdef DEBUG_ENABLED
	SceneDebugger::add_to_cache(data.scene_file_path, this);
#endif
}

// Children are ready before their parent, so a parent can rely on everything below it.
void Entity::_propagate_ready() {
	data.ready_notified = true;
	_visit_children_blocked([](Entity *in_child) {
		in_child->_propagate_ready();
	});

	notification(NOTIFICATION_POST_ENTER_STAGE);

	if (data.ready_first) {
		data.ready_first = false;
		notification(NOTIFICATION_START);
		emit_signal(SCENE_NAME(started));
	}
}

// Leaving mirrors entering: the last child goes first and the parent goes last.
void Entity::_propagate_exit_tree() {
#ifdef DEBUG_ENABLED
	// Only instanced scenes are cached.
	if (!data.scene_file_path.is_empty()) {
		SceneDebugger::remove_from_cache(data.scene_file_path, this);
	}
#endif

	_visit_children_blocked_reversed([](Entity *in_child) {
		// A `child_entered_stage` handler can move a parent before its children enter. Those have nothing to leave.
		if (in_child->is_inside_stage()) {
			in_child->_propagate_exit_tree();
		}
	});

	ORBLIT_VIRTUAL_CALL(_exit_stage);
	emit_signal(SCENE_NAME(stage_exiting));
	notification(NOTIFICATION_EXIT_STAGE, true);
	if (data.tree) {
		data.tree->entity_removed(this);
	}
	_emit_on_parent(CACHED_NAME("child_exiting_stage"));

	_detach_from_stage();
}

// Runs once the whole branch is out, so the ancestry check sees what was cut away.
void Entity::_propagate_after_exit_tree() {
	if (data.owner && !data.owner->is_ancestor_of(this)) {
		_clean_up_owner();
	}

	_visit_children_blocked_reversed([](Entity *in_child) {
		in_child->_propagate_after_exit_tree();
	});

	emit_signal(SCENE_NAME(stage_exited));
}

void Entity::propagate_notification(int in_notification) {
	RETURN_IF_WRONG_THREAD
	// The node stays blocked while it handles the notification itself.
	data.blocked++;
	notification(in_notification);
	_visit_children_blocked([in_notification](Entity *in_child) {
		in_child->propagate_notification(in_notification);
	});
	data.blocked--;
}

void Entity::_call_if_present(const StringName &in_method, const Array &in_args) {
	if (has_method(in_method)) {
		callv(in_method, in_args);
	}
}

void Entity::propagate_call(const StringName &in_method, const Array &in_args, const bool in_parent_first) {
	RETURN_IF_WRONG_THREAD
	data.blocked++;

	if (in_parent_first) {
		_call_if_present(in_method, in_args);
	}
	_visit_children_blocked([&](Entity *in_child) {
		in_child->propagate_call(in_method, in_args, in_parent_first);
	});
	if (!in_parent_first) {
		_call_if_present(in_method, in_args);
	}

	data.blocked--;
}
