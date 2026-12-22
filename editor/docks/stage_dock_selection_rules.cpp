/**************************************************************************/
/*  stage_dock_selection_rules.cpp                                        */

#include "stage_dock_selection_rules.h"

#include "scene/resources/prefab.h"

namespace StageSelectionRules {

TopLevel find_top_level(const List<Entity *> &in_selection, const Entity *in_scene_root) {
	TopLevel result;
	result.top = in_selection.front()->get();
	int shallowest = result.top->get_path_to(in_scene_root).get_name_count();

	for (const List<Entity *>::Element *entry = in_selection.front()->next(); entry; entry = entry->next()) {
		Entity *entity = entry->get();
		if (entity == result.top) {
			continue;
		}

		const int depth = entity->get_path_to(in_scene_root).get_name_count();
		if (depth < shallowest) {
			result.top = entity;
			shallowest = depth;
			result.single_parent = true;
		} else if (depth == shallowest) {
			if (result.single_parent && result.top->get_parent() != entity->get_parent()) {
				result.single_parent = false;
			}
			if (result.single_parent && entity->get_index(false) < result.top->get_index(false)) {
				result.top = entity;
			}
		}
	}
	return result;
}

bool has_same_members(const Vector<Entity *> &in_entities, const HashMap<ObjectID, Object *> &in_selection) {
	if (in_entities.size() != in_selection.size()) {
		return false;
	}
	for (const Entity *entity : in_entities) {
		if (!in_selection.has(entity->get_instance_id())) {
			return false;
		}
	}
	return true;
}

EditRights find_edit_rights(const List<Entity *> &in_selection, const Entity *in_scene_root) {
	EditRights rights;
	const Ref<SceneState> inherited = in_scene_root->get_scene_inherited_state();

	for (const Entity *entity : in_selection) {
		const bool is_root = entity == in_scene_root;
		if (!is_root && entity->is_instance()) {
			rights.can_replace = false;
		}
		if (!is_root && entity->get_owner() != in_scene_root) {
			rights = { false, false };
		}
		if (inherited.is_valid()) {
			if (is_root) {
				rights.can_replace = false;
			} else if (inherited->find_node_by_path(in_scene_root->get_path_to(entity)) >= 0) {
				rights = { false, false };
			}
		}
		if (!rights.can_rename && !rights.can_replace) {
			break;
		}
	}
	return rights;
}

} //namespace StageSelectionRules
