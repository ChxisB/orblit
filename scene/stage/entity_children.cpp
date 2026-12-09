/**************************************************************************/
/*  entity_children.cpp                                                   */

#include "core/object/class_registry.h"
#include "scene/stage/entity.h"
#include "scene/stage/stage.h"

// One past the last position of a section.
int Entity::_section_end(InternalMode in_mode) const {
	switch (in_mode) {
		case INTERNAL_MODE_FRONT:
			return data.internal_children_front_count_cache;
		case INTERNAL_MODE_BACK:
			return data.children_cache.size();
		default:
			return (int)data.children_cache.size() - data.internal_children_back_count_cache;
	}
}

// The counter for one section. Null for a mode that has none.
int *Entity::_section_count(InternalMode in_mode) const {
	switch (in_mode) {
		case INTERNAL_MODE_FRONT:
			return &data.internal_children_front_count_cache;
		case INTERNAL_MODE_DISABLED:
			return &data.external_children_count_cache;
		case INTERNAL_MODE_BACK:
			return &data.internal_children_back_count_cache;
	}
	return nullptr;
}

// True when a child added to this section also belongs at the end of the whole cache.
bool Entity::_is_last_section(InternalMode in_mode) const {
	switch (in_mode) {
		case INTERNAL_MODE_FRONT:
			return data.external_children_count_cache + data.internal_children_back_count_cache == 0;
		case INTERNAL_MODE_DISABLED:
			return data.internal_children_back_count_cache == 0;
		case INTERNAL_MODE_BACK:
			return true;
	}
	return false;
}

// The unchecked half of `add_child()`. Callers have already settled the name.
void Entity::_add_child_nocheck(Entity *in_child, const StringName &in_name_arg, InternalMode in_internal_mode) {
	in_child->data.name = in_name_arg;
	data.children.insert(in_name_arg, in_child);
	in_child->data.parent = this;
	in_child->data.internal_mode = in_internal_mode;

	int *section_count = _section_count(in_internal_mode);
	if (section_count) {
		in_child->data.index = (*section_count)++;
	}
	// Appending keeps the cache sorted only for the last section. Anything else waits for a rebuild.
	if (!data.children_cache_dirty && _is_last_section(in_internal_mode)) {
		data.children_cache.push_back(in_child);
	} else {
		data.children_cache_dirty = true;
	}

	in_child->notification(NOTIFICATION_PARENTED);
	if (data.tree) {
		in_child->_set_tree(data.tree);
	}

	add_child_notify(in_child);
	notification(NOTIFICATION_CHILD_ORDER_CHANGED);
	emit_signal(CACHED_NAME("child_order_changed"));
}

void Entity::add_child(RequiredParam<Entity> in_child, bool in_force_readable_name, InternalMode in_internal) {
	RETURN_IF_MSG(data.tree && !Thread::is_main_thread(), "Adding children to a node inside the Stage is only allowed from the main thread. Use call_deferred(\"add_child\",node).");

	RETURN_IF_WRONG_THREAD
	EXTRACT_PARAM_OR_FAIL(child, in_child);
	RETURN_IF_MSG(child == this, vformat("Can't add child '%s' to itself.", child->get_name()));
	RETURN_IF_MSG(child->data.parent, vformat("Can't add child '%s' to '%s', already has a parent '%s'.", child->get_name(), get_name(), child->data.parent->get_name()));
#ifdef DEBUG_ENABLED
	// Walking the ancestors costs too much for release builds.
	RETURN_IF_MSG(child->is_ancestor_of(this), vformat("Can't add child '%s' to '%s' as it would result in a cyclic dependency since '%s' is already a parent of '%s'.", child->get_name(), get_name(), child->get_name(), get_name()));
#endif
	RETURN_IF_MSG(data.blocked > 0, "Parent node is busy setting up children, `add_child()` failed. Consider using `add_child.call_deferred(child)` instead.");

	_validate_child_name(child, in_force_readable_name);

#ifdef DEBUG_ENABLED
	const Entity *child_owner = child->data.owner;
	if (child_owner && !child_owner->is_ancestor_of(child)) {
		PRINT_WARNING(vformat("Adding '%s' as child to '%s' will make owner '%s' inconsistent. Consider unsetting the owner beforehand.", child->get_name(), get_name(), child->data.owner->get_name()));
	}
#endif

	_add_child_nocheck(child, child->data.name, in_internal);
}

// A sibling takes the place right after this node, in the same section.
void Entity::add_sibling(RequiredParam<Entity> in_sibling, bool in_force_readable_name) {
	RETURN_IF_MSG(data.tree && !Thread::is_main_thread(), "Adding a sibling to a node inside the Stage is only allowed from the main thread. Use call_deferred(\"add_sibling\",node).");
	EXTRACT_PARAM_OR_FAIL(sibling, in_sibling);
	RETURN_IF_MSG(sibling == this, vformat("Can't add sibling '%s' to itself.", sibling->get_name()));
	RETURN_IF_NULL(data.parent);
	RETURN_IF_MSG(data.parent->data.blocked > 0, "Parent node is busy setting up children, `add_sibling()` failed. Consider using `add_sibling.call_deferred(sibling)` instead.");

	data.parent->add_child(sibling, in_force_readable_name, data.internal_mode);
	data.parent->_update_children_cache();
	data.parent->_move_child(sibling, get_index() + 1);
}

// Popping the last child keeps the cache valid, which keeps back to front removal linear.
void Entity::_forget_cached_child(const Entity *in_child) {
	const uint32_t size = data.children_cache.size();
	if (data.children_cache_dirty || size == 0 || data.children_cache[size - 1] != in_child) {
		// The counters stay high on purpose. New indices still sort after the old ones until the rebuild.
		data.children_cache_dirty = true;
		return;
	}

	data.children_cache.resize(size - 1);
	int *section_count = _section_count(in_child->data.internal_mode);
	if (section_count) {
		(*section_count)--;
	}
}

void Entity::remove_child(RequiredParam<Entity> in_child) {
	RETURN_IF_MSG(data.tree && !Thread::is_main_thread(), "Removing children from a node inside the Stage is only allowed from the main thread. Use call_deferred(\"remove_child\",node).");
	EXTRACT_PARAM_OR_FAIL(child, in_child);
	RETURN_IF_MSG(data.blocked > 0, "Parent node is busy adding/removing children, `remove_child()` can't be called at this time. Consider using `remove_child.call_deferred(child)` instead.");
	RETURN_IF(child->data.parent != this);

	// The child still sees its parent while it leaves the stage.
	data.blocked++;
	child->_set_tree(nullptr);
	remove_child_notify(child);
	child->notification(NOTIFICATION_UNPARENTED);
	data.blocked--;

	_forget_cached_child(child);
	const bool success = data.children.erase(child->data.name);
	RETURN_IF_MSG(!success, "Children name does not match parent name in hashtable, this is a bug.");

	child->data.parent = nullptr;
	child->data.index = -1;

	notification(NOTIFICATION_CHILD_ORDER_CHANGED);
	emit_signal(CACHED_NAME("child_order_changed"));

	if (data.tree) {
		child->_propagate_after_exit_tree();
	}
}

// The index counts inside the child's own section. A negative one counts from that section's end.
void Entity::move_child(RequiredParam<Entity> in_child, int in_index) {
	RETURN_IF_MSG(data.tree && !Thread::is_main_thread(), "Moving child node positions inside the Stage is only allowed from the main thread. Use call_deferred(\"move_child\",child,index).");
	EXTRACT_PARAM_OR_FAIL(child, in_child);
	RETURN_IF_MSG(child->data.parent != this, "Child is not a child of this node.");

	_update_children_cache();

	int section_first = 0;
	if (child->data.internal_mode == INTERNAL_MODE_FRONT) {
		if (in_index < 0) {
			in_index += data.internal_children_front_count_cache;
		}
		RETURN_IF_BAD_INDEX_MSG(in_index, data.internal_children_front_count_cache, vformat("Invalid new child index: %d. Child is internal.", in_index));
	} else if (child->data.internal_mode == INTERNAL_MODE_BACK) {
		if (in_index < 0) {
			in_index += data.internal_children_back_count_cache;
		}
		RETURN_IF_BAD_INDEX_MSG(in_index, data.internal_children_back_count_cache, vformat("Invalid new child index: %d. Child is internal.", in_index));
		section_first = (int)data.children_cache.size() - data.internal_children_back_count_cache;
	} else {
		if (in_index < 0) {
			in_index += get_child_count(false);
		}
		// One past the end is allowed for ordinary children and means last.
		RETURN_IF_BAD_INDEX_MSG(in_index, (int)data.children_cache.size() + 1 - data.internal_children_front_count_cache - data.internal_children_back_count_cache, vformat("Invalid new child index: %d.", in_index));
		section_first = data.internal_children_front_count_cache;
	}
	_move_child(child, section_first + in_index);
}

// Takes a position in the whole cache. `in_ignore_end` keeps a one-past-the-end position as it is.
void Entity::_move_child(Entity *in_child, int in_index, bool in_ignore_end) {
	RETURN_IF_MSG(data.blocked > 0, "Parent node is busy setting up children, `move_child()` failed. Consider using `move_child.call_deferred(child, index)` instead (or `popup.call_deferred()` if this is from a popup).");

	if (!in_ignore_end && in_index == _section_end(in_child->data.internal_mode)) {
		in_index--;
	}

	const int old_index = in_child->get_index();
	if (old_index == in_index) {
		return;
	}

	data.children_cache.remove_at(old_index);
	data.children_cache.insert(in_index, in_child);
	if (data.tree) {
		data.tree->stage_changed();
	}

	data.blocked++;
	// Only the children between the two positions changed place.
	const int last = MAX(in_index, old_index);
	for (int i = MIN(in_index, old_index); i <= last; i++) {
		Entity *shifted = data.children_cache[i];
		shifted->data.index = i - MAX(_section_start(shifted->data.internal_mode), 0);
	}

	move_child_notify(in_child);
	notification(NOTIFICATION_CHILD_ORDER_CHANGED);
	emit_signal(CACHED_NAME("child_order_changed"));
	in_child->_propagate_order_dirty();
	data.blocked--;
}

// Group lists and process lists are both sorted by tree order, which a move changes.
void Entity::_propagate_order_dirty() {
	for (const KeyValue<StringName, GroupData> &membership : data.grouped) {
		if (membership.value.group) {
			membership.value.group->nodes.set_unsorted();
		}
	}

	// Joining the process list again is what sorts this entity back into place.
	if (is_inside_stage() && _is_any_processing()) {
		_remove_from_run_thread_group();
		_add_to_run_thread_group();
	}

	for (const KeyValue<StringName, Entity *> &entry : data.children) {
		entry.value->_propagate_order_dirty();
	}
}

// Hooks for derived classes that track their children.
void Entity::add_child_notify(Entity *in_child) {}
void Entity::remove_child_notify(Entity *in_child) {}
void Entity::move_child_notify(Entity *in_child) {}

// Every node of this branch that `in_owner` owns, internal children left out.
void Entity::_collect_branch_owned_by(const Entity *in_owner, LocalVector<Entity *> &out_owned) {
	LocalVector<Entity *> pending;
	pending.push_back(this);

	while (!pending.is_empty()) {
		Entity *node = pending[pending.size() - 1];
		pending.resize(pending.size() - 1);

		for (int i = 0; i < node->get_child_count(false); i++) {
			Entity *child = node->get_child(i, false);
			pending.push_back(child);
			if (child->data.owner == in_owner) {
				out_owned.push_back(child);
			}
		}
	}
}

void Entity::reparent(RequiredParam<Entity> in_parent, bool in_keep_global_transform) {
	RETURN_IF_WRONG_THREAD
	EXTRACT_PARAM_OR_FAIL(parent, in_parent);
	RETURN_IF_NULL_MSG(data.parent, "Entity needs a parent to be reparented.");
	RETURN_IF_MSG(parent == this, vformat("Can't reparent '%s' to itself.", parent->get_name()));

	if (parent == data.parent) {
		return;
	}

	// Leaving the tree drops owners. An owner that is still an ancestor afterwards gets its nodes back.
	Entity *old_owner = data.owner;
	LocalVector<Entity *> owned;
	if (old_owner && (old_owner == parent || old_owner->is_ancestor_of(parent))) {
		owned.push_back(this);
		_collect_branch_owned_by(old_owner, owned);
	}

	data.parent->remove_child(this);
	parent->add_child(this);

	for (Entity *node : owned) {
		node->set_owner(old_owner);
	}
}
