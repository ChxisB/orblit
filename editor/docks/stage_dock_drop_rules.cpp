/**************************************************************************/
/*  stage_dock_drop_rules.cpp                                             */

#include "stage_dock_drop_rules.h"

namespace {

StageDropRules::Placement drop_above(Entity *in_target, const Entity *in_scene_root) {
	if (in_target == in_scene_root) {
		StageDropRules::Placement refusal;
		refusal.refused = true;
		return refusal;
	}
	return { in_target->get_parent(), in_target->get_index(false), false };
}

StageDropRules::Placement drop_below(Entity *in_target, const Entity *in_scene_root) {
	if (in_target == in_scene_root) {
		return { in_target, -1, false };
	}

	// The indent space or a collapsed row puts the drop after the target, before the next listed row.
	Entity *parent = in_target->get_parent();
	for (int i = in_target->get_index(false) + 1; i < parent->get_child_count(false); i++) {
		const Entity *sibling = parent->get_child(i, false);
		if (StageDropRules::is_listed(sibling, in_scene_root)) {
			return { parent, sibling->get_index(false), false };
		}
	}
	return { parent, -1, false };
}

StageDropRules::Placement drop_first_child(Entity *in_target, const Entity *in_scene_root) {
	int position = 0;
	const int count = in_target->get_child_count();
	while (position < count && !StageDropRules::is_listed(in_target->get_child(position, false), in_scene_root)) {
		position++;
	}
	return { in_target, position, false };
}

} //namespace

bool StageDropRules::is_listed(const Entity *in_entity, const Entity *in_scene_root) {
	const Entity *owner = in_entity->get_owner();
	if (!owner) {
		return false;
	}
	return owner == in_scene_root || in_scene_root->is_editable_instance(owner);
}

StageDropRules::Placement StageDropRules::place_drop(Entity *in_target, int in_type, const Entity *in_scene_root) {
	switch (in_type) {
		case -1:
			return drop_above(in_target, in_scene_root);
		case 1:
			return drop_below(in_target, in_scene_root);
		case 2:
			return drop_first_child(in_target, in_scene_root);
		default:
			return { in_target, -1, false };
	}
}
