/**************************************************************************/
/*  entity_groups.cpp                                                     */

#include "core/variant/typed_array.h"
#include "scene/stage/entity.h"
#include "scene/stage/stage.h"

bool Entity::is_in_group(const StringName &in_identifier) const {
	RETURN_VALUE_IF_WRONG_THREAD(false);
	return data.grouped.has(in_identifier);
}

void Entity::add_to_group(const StringName &in_identifier, bool in_persistent) {
	RETURN_IF_WRONG_THREAD
	RETURN_IF_MSG(in_identifier.is_empty(), vformat("Cannot add node '%s' to a group with an empty name.", get_name()));
	if (data.grouped.has(in_identifier)) {
		return;
	}

	// Outside a stage there is no group object yet. `_attach_to_stage` fills it in on entry.
	GroupData membership;
	membership.group = data.tree ? data.tree->add_to_group(in_identifier, this) : nullptr;
	membership.persistent = in_persistent;
	data.grouped[in_identifier] = membership;

	if (in_persistent) {
		_emit_editor_state_changed();
	}
}

void Entity::remove_from_group(const StringName &in_identifier) {
	RETURN_IF_WRONG_THREAD
	HashMap<StringName, GroupData>::Iterator membership = data.grouped.find(in_identifier);
	if (!membership) {
		return;
	}
	[[maybe_unused]] const bool was_saved = membership->value.persistent;
	if (data.tree) {
		data.tree->remove_from_group(membership->key, this);
	}
	data.grouped.remove(membership);

#ifdef TOOLS_ENABLED
	if (was_saved) {
		_emit_editor_state_changed();
	}
#endif
}

TypedArray<StringName> Entity::_get_groups() const {
	List<GroupInfo> memberships;
	get_groups(&memberships);

	TypedArray<StringName> names;
	for (const GroupInfo &membership : memberships) {
		names.push_back(membership.name);
	}
	return names;
}

void Entity::get_groups(List<GroupInfo> *in_groups) const {
	RETURN_IF_WRONG_THREAD
	for (const KeyValue<StringName, GroupData> &entry : data.grouped) {
		in_groups->push_back({ entry.key, entry.value.persistent });
	}
}

int Entity::get_persistent_group_count() const {
	RETURN_VALUE_IF_WRONG_THREAD(0);
	int saved = 0;
	for (const KeyValue<StringName, GroupData> &entry : data.grouped) {
		saved += entry.value.persistent ? 1 : 0;
	}
	return saved;
}
