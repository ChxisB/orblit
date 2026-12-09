/**************************************************************************/
/*  entity_processing.cpp                                                 */

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "scene/stage/entity.h"
#include "scene/stage/stage.h"

// The notification for a state that switched on or off. Zero when it stayed as it was.
static int entity_toggle_notification(bool in_was, bool in_now, int in_on, int in_off) {
	if (in_was == in_now) {
		return 0;
	}
	return in_now ? in_on : in_off;
}

// The mode in force. An inheriting entity takes its process owner's, or pausable without one.
Entity::RunMode Entity::_effective_run_mode() const {
	if (data.run_mode != RUN_MODE_INHERIT) {
		return data.run_mode;
	}
	return data.process_owner ? data.process_owner->data.run_mode : RUN_MODE_PAUSABLE;
}

bool Entity::_can_run(bool in_paused) const {
	const RunMode run_mode = _effective_run_mode();
	// The owner can't be set to inherit, must be a bug.
	RETURN_VALUE_IF(run_mode == RUN_MODE_INHERIT, false);

	if (run_mode == RUN_MODE_DISABLED || run_mode == RUN_MODE_ALWAYS) {
		return run_mode == RUN_MODE_ALWAYS;
	}
	return run_mode == (in_paused ? RUN_MODE_WHEN_PAUSED : RUN_MODE_PAUSABLE);
}

bool Entity::can_run() const {
	return is_inside_stage() && !data.tree->is_suspended() && _can_run(data.tree->is_paused());
}

bool Entity::_is_enabled() const {
	return _effective_run_mode() != RUN_MODE_DISABLED;
}

bool Entity::is_enabled() const {
	RETURN_VALUE_IF(!is_inside_stage(), false);
	return _is_enabled();
}

void Entity::set_run_mode(RunMode in_mode) {
	RETURN_IF_WRONG_THREAD
	if (data.run_mode == in_mode) {
		return;
	}
	if (!is_inside_stage()) {
		data.run_mode = in_mode;
		return;
	}

	const bool ran = can_run();
	const bool was_enabled = _is_enabled();

	if (in_mode != RUN_MODE_INHERIT) {
		data.process_owner = this;
	} else if (data.parent) {
		data.process_owner = data.parent->data.process_owner;
	} else {
		RETURN_AFTER_ERROR_MSG("The root node can't be set to Inherit process mode.");
	}
	data.run_mode = in_mode;

	_propagate_process_owner(data.process_owner,
			entity_toggle_notification(ran, can_run(), NOTIFICATION_UNPAUSED, NOTIFICATION_PAUSED),
			entity_toggle_notification(was_enabled, _is_enabled(), NOTIFICATION_ENABLED, NOTIFICATION_DISABLED));

#ifdef TOOLS_ENABLED
	// The editor redraws disabled nodes. That is too costly to do in a running game.
	if (Engine::get_singleton()->is_editor_hint()) {
		data.tree->emit_signal(CACHED_NAME("stage_run_mode_changed"));
	}
	_emit_editor_state_changed();
#endif
}

Entity::RunMode Entity::get_run_mode() const {
	return data.run_mode;
}

// Hands a new process owner down to every descendant that inherits. Zero means nothing to report.
void Entity::_propagate_process_owner(Entity *in_owner, int in_pause_notification, int in_enabled_notification) {
	data.process_owner = in_owner;
	if (in_pause_notification != 0) {
		notification(in_pause_notification);
	}
	if (in_enabled_notification != 0) {
		notification(in_enabled_notification);
	}

	_visit_children_blocked([=](Entity *in_child) {
		// A child with its own mode answers for its own branch.
		if (in_child->data.run_mode == RUN_MODE_INHERIT) {
			in_child->_propagate_process_owner(in_owner, in_pause_notification, in_enabled_notification);
		}
	});
}

// The stage calls this as it pauses or resumes. Only entities whose answer flips hear about it.
void Entity::_propagate_pause_notification(bool in_enable) {
	const int change = entity_toggle_notification(_can_run(!in_enable), _can_run(in_enable), NOTIFICATION_UNPAUSED, NOTIFICATION_PAUSED);
	if (change != 0) {
		notification(change);
	}
	_visit_children_blocked([in_enable](Entity *in_child) {
		in_child->_propagate_pause_notification(in_enable);
	});
}

// Suspending ignores run modes, so every entity hears about it.
void Entity::_propagate_suspend_notification(bool in_enable) {
	notification(in_enable ? NOTIFICATION_SUSPENDED : NOTIFICATION_UNSUSPENDED);
	_visit_children_blocked([in_enable](Entity *in_child) {
		in_child->_propagate_suspend_notification(in_enable);
	});
}

// A per frame or per step notification goes only to an entity that asked for it.
bool Entity::can_process_notification(int in_what) const {
	switch (in_what) {
		case NOTIFICATION_STEP:
			return data.physics_process;
		case NOTIFICATION_FRAME:
			return data.process;
		case NOTIFICATION_INTERNAL_FRAME:
			return data.process_internal;
		case NOTIFICATION_INTERNAL_STEP:
			return data.physics_process_internal;
		default:
			return true;
	}
}

double Entity::get_step_delta() const {
	return data.tree ? data.tree->get_physics_process_time() : 0;
}

double Entity::get_frame_delta() const {
	return data.tree ? data.tree->get_process_time() : 0;
}

// The process lists hold only busy entities, sorted by priority. Leaving and joining around a change keeps both true.
template <typename Change>
void Entity::_change_while_listed(Change &&in_change) {
	const bool listed = is_inside_stage();
	if (listed && _is_any_processing()) {
		_remove_from_run_thread_group();
	}
	in_change();
	if (listed && _is_any_processing()) {
		_add_to_run_thread_group();
	}
}

void Entity::set_frame_enabled(bool in_process) {
	RETURN_IF_WRONG_THREAD
	if (data.process != in_process) {
		_change_while_listed([this, in_process] { data.process = in_process; });
	}
}

bool Entity::is_frame_enabled() const {
	return data.process;
}

void Entity::set_step_enabled(bool in_process) {
	RETURN_IF_WRONG_THREAD
	if (data.physics_process != in_process) {
		_change_while_listed([this, in_process] { data.physics_process = in_process; });
	}
}

bool Entity::is_step_enabled() const {
	return data.physics_process;
}

void Entity::set_internal_frame_enabled(bool in_process_internal) {
	RETURN_IF_WRONG_THREAD
	if (data.process_internal != in_process_internal) {
		_change_while_listed([this, in_process_internal] { data.process_internal = in_process_internal; });
	}
}

bool Entity::is_internal_frame_enabled() const {
	return data.process_internal;
}

void Entity::set_internal_step_enabled(bool in_process_internal) {
	RETURN_IF_WRONG_THREAD
	if (data.physics_process_internal != in_process_internal) {
		_change_while_listed([this, in_process_internal] { data.physics_process_internal = in_process_internal; });
	}
}

bool Entity::is_internal_step_enabled() const {
	return data.physics_process_internal;
}

void Entity::set_run_priority(int in_priority) {
	RETURN_IF_WRONG_THREAD
	if (data.run_priority != in_priority) {
		_change_while_listed([this, in_priority] { data.run_priority = in_priority; });
	}
}

int Entity::get_run_priority() const {
	return data.run_priority;
}

void Entity::set_run_physics_priority(int in_priority) {
	RETURN_IF_WRONG_THREAD
	if (data.run_physics_priority != in_priority) {
		_change_while_listed([this, in_priority] { data.run_physics_priority = in_priority; });
	}
}

int Entity::get_run_physics_priority() const {
	return data.run_physics_priority;
}

// A thread group is one process list in the stage, owned by the entity that asked for it.
void Entity::_add_process_group() {
	data.tree->_add_process_group(this);
}

void Entity::_remove_process_group() {
	data.tree->_remove_process_group(this);
}

// Membership of this one entity in the list of its group.
void Entity::_add_to_run_thread_group() {
	data.tree->_add_node_to_process_group(this, data.run_thread_group_owner);
}

void Entity::_remove_from_run_thread_group() {
	data.tree->_remove_node_from_process_group(this, data.run_thread_group_owner);
}

// A descendant with its own group setting keeps its branch out of both walks.
void Entity::_add_tree_to_run_thread_group(Entity *in_owner) {
	data.run_thread_group_owner = in_owner;
	data.process_group = in_owner ? in_owner->data.process_group : &data.tree->default_process_group;
	if (_is_any_processing()) {
		_add_to_run_thread_group();
	}

	for (const KeyValue<StringName, Entity *> &entry : data.children) {
		if (entry.value->data.run_thread_group == RUN_THREAD_GROUP_INHERIT) {
			entry.value->_add_tree_to_run_thread_group(in_owner);
		}
	}
}

void Entity::_remove_tree_from_run_thread_group() {
	if (!is_inside_stage()) {
		return; // May not be initialized yet.
	}

	for (const KeyValue<StringName, Entity *> &entry : data.children) {
		if (entry.value->data.run_thread_group == RUN_THREAD_GROUP_INHERIT) {
			entry.value->_remove_tree_from_run_thread_group();
		}
	}
	if (_is_any_processing()) {
		_remove_from_run_thread_group();
	}
}

void Entity::set_run_thread_group(RunThreadGroup in_mode) {
	RETURN_IF_MSG(data.tree && !Thread::is_main_thread(), "Changing the process thread group can only be done from the main thread. Use call_deferred(\"set_run_thread_group\",mode).");
	if (data.run_thread_group == in_mode) {
		return;
	}
	if (!is_inside_stage()) {
		data.run_thread_group = in_mode;
		return;
	}

	// The branch leaves its old group before the setting changes, then joins the new one.
	_remove_tree_from_run_thread_group();
	if (data.run_thread_group != RUN_THREAD_GROUP_INHERIT) {
		_remove_process_group();
	}
	data.run_thread_group = in_mode;

	if (in_mode != RUN_THREAD_GROUP_INHERIT) {
		data.run_thread_group_owner = this;
		_add_process_group();
	} else {
		data.run_thread_group_owner = data.parent ? data.parent->data.run_thread_group_owner : nullptr;
	}
	_add_tree_to_run_thread_group(data.run_thread_group_owner);

	notify_property_list_changed();
}

Entity::RunThreadGroup Entity::get_run_thread_group() const {
	return data.run_thread_group;
}

void Entity::set_run_thread_group_order(int in_order_arg) {
	RETURN_IF_WRONG_THREAD
	if (data.run_thread_group_order == in_order_arg) {
		return;
	}
	data.run_thread_group_order = in_order_arg;

	// Only the owner of a group inside a stage has a list order to redo.
	if (is_inside_stage() && data.run_thread_group_owner == this) {
		data.tree->process_groups_dirty = true;
	}
}

int Entity::get_run_thread_group_order() const {
	return data.run_thread_group_order;
}

void Entity::set_run_thread_messages(BitField<RunThreadMessages> in_flags_arg) {
	RETURN_IF_WRONG_THREAD
	data.run_thread_messages = in_flags_arg;
}

BitField<Entity::RunThreadMessages> Entity::get_run_thread_messages() const {
	return data.run_thread_messages;
}

// Order and messages only mean something to an entity with its own thread group.
void Entity::_validate_property(PropertyInfo &in_property) const {
	if (data.run_thread_group != RUN_THREAD_GROUP_INHERIT) {
		return;
	}
	if (in_property.name == "run_thread_group_order" || in_property.name == "run_thread_messages") {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}
