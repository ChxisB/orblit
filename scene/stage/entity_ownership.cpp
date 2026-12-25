/**************************************************************************/
/*  entity_ownership.cpp                                                  */

#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "scene/stage/entity.h"
#include "scene/stage/stage.h"

// The key an entity is filed under in its owner's scope.
static StringName entity_unique_key(const StringName &in_name) {
	return StringName(UNIQUE_NODE_PREFIX + in_name.string());
}

void Entity::_release_unique_name_in_owner() {
	RETURN_IF_NULL(data.owner); // Safety check.
	const StringName key = entity_unique_key(data.name);
	Entity *const *holder = data.owner->data.owned_unique_nodes.getptr(key);
	// An entity that lost the claim leaves the winner's entry alone.
	if (holder && *holder == this) {
		data.owner->data.owned_unique_nodes.erase(key);
	}
}

// The first claim on a name wins. A later one loses its unique flag.
void Entity::_acquire_unique_name_in_owner() {
	RETURN_IF_NULL(data.owner); // Safety check.
	const StringName key = entity_unique_key(data.name);
	Entity *const *holder = data.owner->data.owned_unique_nodes.getptr(key);
	if (!holder || *holder == this) {
		data.owner->data.owned_unique_nodes[key] = this;
		return;
	}

	// Outside a stage there are no absolute paths, so both are given from the owner.
	const String which_path = String(is_inside_stage() ? (*holder)->get_path() : data.owner->get_path_to(*holder));
	PRINT_WARNING(vformat("Setting node name '%s' to be unique within scene for '%s', but it's already claimed by '%s'.\n'%s' is no longer set as having a unique name.",
			get_name(), is_inside_stage() ? get_path() : data.owner->get_path_to(this), which_path, which_path));
	data.unique_name_in_owner = false;
}

void Entity::set_unique_name_in_owner(bool in_enabled) {
	ERR_MAIN_THREAD_GUARD
	if (data.unique_name_in_owner == in_enabled) {
		return;
	}

	// A change of flag means either dropping the old claim or making a new one.
	if (!in_enabled && data.owner) {
		_release_unique_name_in_owner();
	}
	data.unique_name_in_owner = in_enabled;
	if (in_enabled && data.owner) {
		_acquire_unique_name_in_owner();
	}

	update_configuration_warnings();
	_emit_editor_state_changed();
}

bool Entity::is_unique_name_in_owner() const {
	return data.unique_name_in_owner;
}

void Entity::owner_changed_notify() {}

// Records ownership on both sides. The caller has checked that the owner is an ancestor.
void Entity::_set_owner_nocheck(Entity *in_owner) {
	if (data.owner == in_owner) {
		return;
	}

	RETURN_IF(data.owner);
	data.owner = in_owner;
	data.owner->data.owned.push_back(this);
	data.OW = data.owner->data.owned.back();

	owner_changed_notify();
}

void Entity::_clean_up_owner() {
	RETURN_IF_NULL(data.owner); // Safety check.

	if (data.unique_name_in_owner) {
		_release_unique_name_in_owner();
	}
	data.owner->data.owned.erase(data.OW);
	data.owner = nullptr;
	data.OW = nullptr;
}

// The old owner is dropped even when the new one is refused.
void Entity::set_owner(Entity *in_owner) {
	ERR_MAIN_THREAD_GUARD
	if (data.owner) {
		_clean_up_owner();
	}

	RETURN_IF(in_owner == this);
	if (!in_owner) {
		return;
	}

	const bool owner_valid = in_owner->is_ancestor_of(this);
	RETURN_IF_MSG(!owner_valid, "Invalid owner. Owner must be an ancestor in the tree.");

	_set_owner_nocheck(in_owner);
	if (data.unique_name_in_owner) {
		_acquire_unique_name_in_owner();
	}
	_emit_editor_state_changed();
}

Entity *Entity::get_owner() const {
	return data.owner;
}

void Entity::get_owned_by(Entity *in_by, List<Entity *> *in_owned) {
	if (data.owner == in_by) {
		in_owned->push_back(this);
	}
	for (const KeyValue<StringName, Entity *> &entry : data.children) {
		entry.value->get_owned_by(in_by, in_owned);
	}
}

void Entity::_propagate_replace_owner(Entity *in_owner, Entity *in_by_owner) {
	if (get_owner() == in_owner) {
		set_owner(in_by_owner);
	}
	_visit_children_blocked([in_owner, in_by_owner](Entity *in_child) {
		in_child->_propagate_replace_owner(in_owner, in_by_owner);
	});
}

// Turning editable children off also unfolds this entity, so turning them on again shows them.
void Entity::set_editable_instance(RequiredParam<Entity> in_node_arg, bool in_editable) {
	RETURN_IF_WRONG_THREAD
	EXTRACT_PARAM_OR_FAIL(node, in_node_arg);
	RETURN_IF(!is_ancestor_of(node));

	node->data.editable_instance = in_editable;
	if (!in_editable) {
		set_display_folded(false);
	}
	node->_emit_editor_state_changed();
}

bool Entity::is_editable_instance(const Entity *in_node_arg) const {
	if (!in_node_arg) {
		return false;
	}
	RETURN_VALUE_IF(!is_ancestor_of(in_node_arg), false);
	return in_node_arg->data.editable_instance;
}

// Where a selection of `in_start_node` should land: itself, or the root of the outermost closed instance around it.
Entity *Entity::get_deepest_editable_node(Entity *in_start_node) const {
	RETURN_VALUE_IF_WRONG_THREAD(nullptr);
	RETURN_VALUE_IF_NULL(in_start_node, nullptr);
	RETURN_VALUE_IF(!is_ancestor_of(in_start_node), in_start_node);

	Entity *reachable = in_start_node;
	for (Entity *inner = in_start_node; inner->get_owner() && inner->get_owner() != this; inner = inner->get_owner()) {
		if (!is_editable_instance(inner->get_owner())) {
			reachable = inner->get_owner();
		}
	}
	return reachable;
}

void Entity::set_unique_scene_id(int32_t in_unique_id) {
	data.unique_scene_id = in_unique_id;
}

int32_t Entity::get_unique_scene_id() const {
	return data.unique_scene_id;
}

// Depth first in tree order, internal children included.
static void entity_collect_owned(Entity *in_node, const Entity *in_owner, List<Entity *> &out_owned) {
	if (in_node->get_owner() == in_owner) {
		out_owned.push_back(in_node);
	}
	for (int i = 0; i < in_node->get_child_count(); i++) {
		entity_collect_owned(in_node->get_child(i), in_owner, out_owned);
	}
}

static void entity_give_owner(const List<Entity *> &in_nodes, Entity *in_owner) {
	for (Entity *node : in_nodes) {
		if (node->get_owner() != in_owner) {
			node->set_owner(in_owner);
		}
	}
}

void Entity::_add_groups_to(Entity *in_node) const {
	List<GroupInfo> groups;
	get_groups(&groups);
	for (const GroupInfo &group : groups) {
		in_node->add_to_group(group.name, group.persistent);
	}
}

// Internal children stay. A moved child keeps its owner, except that `in_node` takes this entity's place as one.
void Entity::_hand_children_to(Entity *in_node) {
	while (get_child_count(false)) {
		Entity *child = get_child(0, false);
		remove_child(child);
		Entity *child_owner = child->get_owner() == this ? in_node : child->get_owner();
		child->set_owner(nullptr);
		in_node->add_child(child);
		child->set_owner(child_owner);
	}
}

// Puts `in_node` where this entity is, with its groups, saved connections, children and owned entities.
void Entity::replace_by(RequiredParam<Entity> in_node_arg, bool in_keep_groups) {
	RETURN_IF_WRONG_THREAD
	EXTRACT_PARAM_OR_FAIL(node, in_node_arg);
	RETURN_IF(node->data.parent);

	// Read before anything moves, because the steps below drop ownership as they go.
	const List<Entity *> owned(data.owned);
	Entity *owner = (data.owner == this) ? node : data.owner;

	if (in_keep_groups) {
		_add_groups_to(node);
	}
	_replace_connections_target(node);

	List<Entity *> owned_by_owner;
	if (data.owner) {
		for (int i = 0; i < get_child_count(); i++) {
			entity_collect_owned(get_child(i), data.owner, owned_by_owner);
		}
		_clean_up_owner();
	}

	Entity *parent = data.parent;
	const int index_in_parent = get_index(false);
	if (parent) {
		parent->remove_child(this);
		parent->add_child(node);
		parent->move_child(node, index_in_parent);
	}

	emit_signal(CACHED_NAME("replacing_by"), node);
	_hand_children_to(node);

	node->set_owner(owner);
	entity_give_owner(owned, node);
	entity_give_owner(owned_by_owner, owner);
	node->set_scene_file_path(get_scene_file_path());
}

// Moves the saved connections that point at this entity over to `in_new_target`.
void Entity::_replace_connections_target(Entity *in_new_target) {
	List<Connection> signal_links;
	get_signals_connected_to_this(&signal_links);

	for (const Connection &c : signal_links) {
		if (!(c.flags & CONNECT_PERSIST)) {
			continue;
		}
		c.signal.get_object()->disconnect(c.signal.get_name(), Callable(this, c.callable.get_method()));
		// A target with a script needs the method. Without one the connection is taken on trust.
		const bool valid = in_new_target->has_method(c.callable.get_method()) || Ref<Script>(in_new_target->get_script()).is_null() || Ref<Script>(in_new_target->get_script())->has_method(c.callable.get_method());
		CONTINUE_IF_MSG(!valid, vformat("Attempt to connect signal '%s.%s' to nonexistent method '%s.%s'.", c.signal.get_object()->get_class(), c.signal.get_name(), c.callable.get_object()->get_class(), c.callable.get_method()));
		c.signal.get_object()->connect(c.signal.get_name(), Callable(in_new_target, c.callable.get_method()), c.flags);
	}
}
