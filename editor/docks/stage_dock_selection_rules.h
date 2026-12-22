/**************************************************************************/
/*  stage_dock_selection_rules.h                                          */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/list.h"
#include "core/containers/vector.h"
#include "scene/stage/entity.h"

// Rules about where a selection sits in the tree.
namespace StageSelectionRules {

struct TopLevel {
	// The entity that decides where a new parent goes.
	Entity *top = nullptr;
	// False when entities of the top level have different parents.
	bool single_parent = true;
};

// Finds the entity closest to the scene root. At equal depth the first one in tree order wins,
// unless the entities of that depth do not share a parent. The list must not be empty
// and must not hold null entries.
TopLevel find_top_level(const List<Entity *> &in_selection, const Entity *in_scene_root);

// True when the selection holds exactly the given entities, whatever their order.
bool has_same_members(const Vector<Entity *> &in_entities, const HashMap<ObjectID, Object *> &in_selection);

struct EditRights {
	bool can_rename = true;
	bool can_replace = true;
};

// What the context menu may offer for a selection. Instances of other scenes cannot change type,
// and entities that the scene root does not own, or that an inherited scene defines, cannot
// change name either.
EditRights find_edit_rights(const List<Entity *> &in_selection, const Entity *in_scene_root);

} //namespace StageSelectionRules
