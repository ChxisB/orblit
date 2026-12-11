/**************************************************************************/
/*  entity_queries.cpp                                                    */

#include "core/object/class_registry.h"
#include "core/object/script_language.h"
#include "scene/stage/entity.h"

// The map keeps insertion order and leaves gaps in the indices, so both are redone here.
void Entity::_update_children_cache_impl() const {
	data.children_cache.resize(data.children.size());
	uint32_t slot = 0;
	for (const KeyValue<StringName, Entity *> &entry : data.children) {
		data.children_cache[slot++] = entry.value;
	}
	data.children_cache.sort_custom<ComparatorByIndex>();

	data.internal_children_front_count_cache = 0;
	data.external_children_count_cache = 0;
	data.internal_children_back_count_cache = 0;
	for (Entity *child : data.children_cache) {
		int *section_count = _section_count(child->data.internal_mode);
		if (section_count) {
			child->data.index = (*section_count)++;
		}
	}
	data.children_cache_dirty = false;
}

// No thread guard: this is the fast path, and the caller answers for access as the header says.
template <bool in_include_internal>
Iterable<Entity::ChildrenIterator> Entity::iterate_children() const {
	_update_children_cache();
	// An empty cache has a null pointer and zero counts, which makes an empty range.
	ChildrenIterator first = data.children_cache.ptr();
	ChildrenIterator last = first + data.children_cache.size();
	if constexpr (!in_include_internal) {
		first += data.internal_children_front_count_cache;
		last -= data.internal_children_back_count_cache;
	}
	return Iterable<ChildrenIterator>(first, last);
}

template Iterable<Entity::ChildrenIterator> Entity::iterate_children<true>() const;
template Iterable<Entity::ChildrenIterator> Entity::iterate_children<false>() const;

Entity::InternalMode Entity::get_internal_mode() const {
	return data.internal_mode;
}

int Entity::get_child_count(bool in_include_internal) const {
	RETURN_VALUE_IF_WRONG_THREAD(0);
	// The total needs no sorted cache.
	if (in_include_internal) {
		return data.children.size();
	}

	_update_children_cache();
	return data.children_cache.size() - data.internal_children_front_count_cache - data.internal_children_back_count_cache;
}

Entity *Entity::get_child(int in_index, bool in_include_internal) const {
	RETURN_VALUE_IF_WRONG_THREAD(nullptr);
	_update_children_cache();

	// A negative index counts from the end of whatever range was asked for.
	if (in_include_internal) {
		if (in_index < 0) {
			in_index += data.children_cache.size();
		}
		RETURN_VALUE_IF_BAD_INDEX(in_index, (int)data.children_cache.size(), nullptr);
		return data.children_cache[in_index];
	}

	if (in_index < 0) {
		in_index += get_child_count(false);
	}
	RETURN_VALUE_IF_BAD_INDEX(in_index, (int)data.children_cache.size() - data.internal_children_front_count_cache - data.internal_children_back_count_cache, nullptr);
	return data.children_cache[data.internal_children_front_count_cache + in_index];
}

TypedArray<Entity> Entity::get_children(bool in_include_internal) const {
	RETURN_VALUE_IF_WRONG_THREAD(TypedArray<Entity>());
	Iterable<ChildrenIterator> range = in_include_internal ? iterate_children<true>() : iterate_children<false>();

	TypedArray<Entity> children;
	children.resize(range.end() - range.begin());
	Array::Iterator slot = children.begin();
	for (const Entity *child : range) {
		*slot = child;
		++slot;
	}
	return children;
}

// Searches depth first in tree order, internal children included. The pattern allows wildcards.
Entity *Entity::find_child(const String &in_pattern, bool in_recursive, bool in_owned) const {
	RETURN_VALUE_IF_WRONG_THREAD(nullptr);
	RETURN_VALUE_IF(in_pattern.is_empty(), nullptr);
	_update_children_cache();

	for (Entity *child : data.children_cache) {
		// An unowned node hides its whole branch from an owned-only search.
		if (in_owned && !child->data.owner) {
			continue;
		}
		if (child->data.name.string().match(in_pattern)) {
			return child;
		}
		Entity *found = in_recursive ? child->find_child(in_pattern, true, in_owned) : nullptr;
		if (found) {
			return found;
		}
	}
	return nullptr;
}

// A type names a native class or a script, by global name or path. Base scripts count too.
static bool entity_is_of_type(const Entity *in_node, const String &in_type) {
	if (in_type.is_empty() || in_node->is_class(in_type)) {
		return true;
	}
	if (!in_node->get_script_instance()) {
		return false;
	}
	for (Ref<Script> script = in_node->get_script_instance()->get_script(); script.is_valid(); script = script->get_base_script()) {
		if ((ScriptSystem::is_global_class(in_type) && ScriptSystem::get_global_class_path(in_type) == script->get_path()) || in_type == script->get_path()) {
			return true;
		}
	}
	return false;
}

// Either filter may be empty, but not both.
TypedArray<Entity> Entity::find_children(const String &in_pattern, const String &in_type_arg, bool in_recursive, bool in_owned) const {
	RETURN_VALUE_IF_WRONG_THREAD(TypedArray<Entity>());
	TypedArray<Entity> ret;
	RETURN_VALUE_IF(in_pattern.is_empty() && in_type_arg.is_empty(), ret);
	_find_children_into(in_pattern, in_type_arg, in_recursive, in_owned, ret);
	return ret;
}

void Entity::_find_children_into(const String &in_pattern, const String &in_type_arg, bool in_recursive, bool in_owned, TypedArray<Entity> &out_found) const {
	RETURN_IF_WRONG_THREAD
	_update_children_cache();

	for (Entity *child : data.children_cache) {
		if (in_owned && !child->data.owner) {
			continue;
		}
		const bool named = in_pattern.is_empty() || child->data.name.string().match(in_pattern);
		if (named && entity_is_of_type(child, in_type_arg)) {
			out_found.append(child);
		}
		// A node that does not match can still hold nodes that do.
		if (in_recursive) {
			child->_find_children_into(in_pattern, in_type_arg, true, in_owned, out_found);
		}
	}
}
