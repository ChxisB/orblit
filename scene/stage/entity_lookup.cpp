/**************************************************************************/
/*  entity_lookup.cpp                                                     */

#include "core/object/class_registry.h"
#include "scene/stage/entity.h"
#include "scene/stage/viewport.h"
#include "scene/stage/window.h"

// Resolved here so path walking can inline it.
Entity *Entity::_get_child_by_name(const StringName &in_name_arg) const {
	Entity *const *found = data.children.getptr(in_name_arg);
	return found ? *found : nullptr;
}

// One step of a path. A unique name is looked up in this entity's scope and then in its owner's.
Entity *Entity::_resolve_path_step(const StringName &in_name) const {
	if (in_name == CACHED_NAME(".")) {
		return const_cast<Entity *>(this);
	}
	if (in_name == CACHED_NAME("..")) {
		return data.parent;
	}
	if (!in_name.is_node_unique_name()) {
		return _get_child_by_name(in_name);
	}

	Entity *const *unique = data.owned_unique_nodes.getptr(in_name);
	if (!unique && data.owner) {
		unique = data.owner->data.owned_unique_nodes.getptr(in_name);
	}
	return unique ? *unique : nullptr;
}

Entity *Entity::get_entity_or_null(const EntityPath &in_path) const {
	RETURN_VALUE_IF_WRONG_THREAD(nullptr);
	if (in_path.is_empty()) {
		return nullptr;
	}

	RETURN_VALUE_IF_MSG(!data.tree && in_path.is_absolute(), nullptr, "Can't use get_entity() with absolute paths from outside the active scene tree.");

	const Entity *root = this;
	while (in_path.is_absolute() && root->data.parent) {
		root = root->data.parent;
	}
	// An absolute path has no starting entity. It starts at the first name that matches the root.
	Entity *current = in_path.is_absolute() ? nullptr : const_cast<Entity *>(this);

	for (int i = 0; i < in_path.get_name_count(); i++) {
		const StringName name = in_path.get_name(i);
		if (current) {
			current = current->_resolve_path_step(name);
			if (!current) {
				return nullptr;
			}
		} else if (name == CACHED_NAME("..")) {
			return nullptr;
		} else if (name == root->get_name()) {
			current = const_cast<Entity *>(root);
		}
	}

	return current;
}

Entity *Entity::get_entity(const EntityPath &in_path) const {
	Entity *node = get_entity_or_null(in_path);

	if (unlikely(!node)) {
		const String desc = get_description();
		if (in_path.is_absolute()) {
			RETURN_VALUE_AFTER_ERROR_MSG(nullptr,
					vformat(R"(Entity not found: "%s" (absolute path attempted from "%s").)", in_path, desc));
		} else {
			RETURN_VALUE_AFTER_ERROR_MSG(nullptr,
					vformat(R"(Entity not found: "%s" (relative to "%s").)", in_path, desc));
		}
	}

	return node;
}

bool Entity::has_entity(const EntityPath &in_path) const {
	return get_entity_or_null(in_path) != nullptr;
}

// Follows subnames into resources. Returns how many it used, or -1 for a name that does not exist.
static int entity_walk_resources(const Entity *in_node, const EntityPath &in_path, int in_limit, Ref<Resource> &out_res) {
	int used = 0;
	for (; used < in_limit; used++) {
		const StringName subname = in_path.get_subname(used);
		bool is_valid = false;
		const Variant value = used == 0 ? in_node->get(subname, &is_valid) : out_res->get(subname, &is_valid);
		if (!is_valid) {
			return -1;
		}

		const Ref<Resource> next = value;
		// The value is a property of the last resource, not a resource itself.
		if (next.is_null()) {
			break;
		}
		out_res = next;
	}
	return used;
}

Entity *Entity::get_entity_and_resource(const EntityPath &in_path, Ref<Resource> &out_res, Vector<StringName> &out_leftover_subpath, bool in_last_is_property) const {
	RETURN_VALUE_IF_WRONG_THREAD(nullptr);
	out_res = Ref<Resource>();
	out_leftover_subpath = Vector<StringName>();
	Entity *node = get_entity_or_null(in_path);
	if (!node) {
		return nullptr;
	}

	// A trailing property name is left for the caller and never read as a resource.
	const int used = entity_walk_resources(node, in_path, in_path.get_subname_count() - (int)in_last_is_property, out_res);
	if (used < 0) {
		return nullptr;
	}
	for (int i = used; i < in_path.get_subname_count(); i++) {
		out_leftover_subpath.push_back(in_path.get_subname(i));
	}
	return node;
}

bool Entity::has_entity_and_resource(const EntityPath &in_path) const {
	RETURN_VALUE_IF_WRONG_THREAD(false);
	Ref<Resource> resource;
	Vector<StringName> leftover;
	return get_entity_and_resource(in_path, resource, leftover, false) != nullptr;
}

// The script form of `get_entity_and_resource()`: entity, resource and leftover path in one array.
Array Entity::_get_node_and_resource(const EntityPath &in_path) {
	Ref<Resource> resource;
	Vector<StringName> leftover;
	Entity *node = get_entity_and_resource(in_path, resource, leftover, false);

	Array result;
	result.push_back(node ? Variant(node) : Variant());
	result.push_back(resource.is_valid() ? Variant(resource) : Variant());
	result.push_back(EntityPath(Vector<StringName>(), leftover, false));
	return result;
}

Entity *Entity::get_parent() const {
	return data.parent;
}

// The nearest ancestor whose name matches. The pattern allows wildcards.
Entity *Entity::find_parent(const String &in_pattern) const {
	RETURN_VALUE_IF_WRONG_THREAD(nullptr);
	for (Entity *ancestor = data.parent; ancestor; ancestor = ancestor->data.parent) {
		if (ancestor->data.name.string().match(in_pattern)) {
			return ancestor;
		}
	}
	return nullptr;
}

Window *Entity::get_window() const {
	RETURN_VALUE_IF_WRONG_THREAD(nullptr);
	Viewport *viewport = get_viewport();
	return viewport ? viewport->get_base_window() : nullptr;
}

// This entity's window, or the nearest one above it that is not a popup.
Window *Entity::get_non_popup_window() const {
	Window *window = get_window();
	while (window && window->is_popup()) {
		window = window->get_parent_visible_window();
	}
	return window;
}

// The end of the chain of exclusive windows that starts at this entity's window.
Window *Entity::get_last_exclusive_window() const {
	Window *window = get_window();
	while (window && window->get_exclusive_child()) {
		window = window->get_exclusive_child();
	}
	return window;
}

// This entity or the ancestor of it at `in_depth`. Both must be inside a stage.
const Entity *Entity::_ancestor_at_depth(int in_depth) const {
	const Entity *entity = this;
	while (entity->data.depth > in_depth) {
		entity = entity->data.parent;
	}
	return entity;
}

bool Entity::is_ancestor_of(RequiredParam<const Entity> in_node_arg) const {
	EXTRACT_PARAM_OR_FAIL_V(node, in_node_arg, false);
	if (node == this) {
		return false;
	}
	// In one stage the depths are known, so the walk can stop at this entity's own.
	if (is_inside_stage() && node->data.tree == data.tree) {
		return node->_ancestor_at_depth(data.depth) == this;
	}

	for (const Entity *ancestor = node->data.parent; ancestor; ancestor = ancestor->data.parent) {
		if (ancestor == this) {
			return true;
		}
	}
	return false;
}

// True when this entity comes after `in_node` in the stage's depth first order.
bool Entity::is_greater_than(RequiredParam<const Entity> in_node_arg) const {
	EXTRACT_PARAM_OR_FAIL_V(node, in_node_arg, false);
	RETURN_VALUE_IF(!data.tree, false);
	RETURN_VALUE_IF(node->data.tree != data.tree, false);
	RETURN_VALUE_IF(data.depth < 0, false);
	RETURN_VALUE_IF(node->data.depth < 0, false);

	_update_children_cache();

	const Entity *mine = _ancestor_at_depth(node->data.depth);
	const Entity *theirs = node->_ancestor_at_depth(data.depth);
	// One holds the other, and the descendant comes later.
	if (mine == theirs) {
		return data.depth > node->data.depth;
	}
	while (mine->data.parent != theirs->data.parent) {
		mine = mine->data.parent;
		theirs = theirs->data.parent;
	}
	return mine->get_index() > theirs->get_index();
}

static int entity_ancestor_count(const Entity *in_entity) {
	int count = 0;
	for (const Entity *n = in_entity; n; n = n->get_parent()) {
		count++;
	}
	return count;
}

// An entity counts as its own ancestor. Walking both sides to the same depth finds the meeting
// point without allocating a set of visited entities. Returns null when the two share no ancestor.
static const Entity *entity_lowest_common_ancestor(const Entity *in_a_arg, const Entity *in_b_arg) {
	int depth_a = entity_ancestor_count(in_a_arg);
	int depth_b = entity_ancestor_count(in_b_arg);
	for (; depth_a > depth_b; depth_a--) {
		in_a_arg = in_a_arg->get_parent();
	}
	for (; depth_b > depth_a; depth_b--) {
		in_b_arg = in_b_arg->get_parent();
	}
	while (in_a_arg != in_b_arg) {
		in_a_arg = in_a_arg->get_parent();
		in_b_arg = in_b_arg->get_parent();
	}
	return in_a_arg;
}

Entity *Entity::find_common_parent_with(const Entity *in_node_arg) const {
	return const_cast<Entity *>(entity_lowest_common_ancestor(this, in_node_arg));
}

// The path goes up from this entity to the shared ancestor and then down to `in_node`. A unique name in the same
// scope can stand in for the part of the path that leads to it.
EntityPath Entity::get_path_to(RequiredParam<const Entity> in_node_arg, bool in_use_unique_path) const {
	EXTRACT_PARAM_OR_FAIL_V(node, in_node_arg, EntityPath());
	if (this == node) {
		return EntityPath(".");
	}

	const Entity *common_parent = entity_lowest_common_ancestor(this, node);
	RETURN_VALUE_IF_NULL_MSG(common_parent, EntityPath(), vformat("No path can be resolved between the nodes %s and %s as they share no common ancestor.", get_description(true), node->get_description(true)));

	const auto is_scope_unique = [this](const Entity *in_entity) {
		return in_entity->is_unique_name_in_owner() && in_entity->get_owner() == get_owner();
	};

	// Built from the target backwards, then flipped.
	Vector<StringName> path;
	for (const Entity *down = node; down != common_parent; down = down->data.parent) {
		if (in_use_unique_path && is_scope_unique(down)) {
			path.push_back(UNIQUE_NODE_PREFIX + String(down->get_name()));
			path.reverse();
			return EntityPath(path, false);
		}
		path.push_back(down->get_name());
	}

	// The highest unique entity on the way up saves the most steps.
	int climbs = 0;
	String shortcut;
	for (const Entity *up = this; up != common_parent; up = up->data.parent) {
		if (in_use_unique_path && is_scope_unique(up)) {
			shortcut = up->get_name();
			climbs = 0;
		}
		climbs++;
	}
	for (int i = 0; i < climbs; i++) {
		path.push_back(CACHED_NAME(".."));
	}
	if (!shortcut.is_empty()) {
		path.push_back(UNIQUE_NODE_PREFIX + shortcut);
	}

	path.reverse();
	return EntityPath(path, false);
}

// The absolute path, built once and kept until a rename or a move clears it.
EntityPath Entity::get_path() const {
	RETURN_VALUE_IF_MSG(!is_inside_stage(), EntityPath(), "Cannot get path of node as it is not in a scene tree.");

	if (!data.path_cache) {
		Vector<StringName> names;
		names.resize(data.depth);
		StringName *slots = names.ptrw();
		for (const Entity *entity = this; entity; entity = entity->data.parent) {
			slots[entity->data.depth - 1] = entity->get_name();
		}
		data.path_cache = heap_new(EntityPath(names, true));
	}
	return *data.path_cache;
}
