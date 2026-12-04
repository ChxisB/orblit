/**************************************************************************/
/*  stage_dock_drop_rules.h                                               */

#pragma once

#include "scene/stage/entity.h"

// Rules about where something dropped on the stage tree ends up.
namespace StageDropRules {

struct Placement {
	// The entity that receives the drop. Null when the drop is refused.
	Entity *parent = nullptr;
	// Index among the children of `parent`. -1 appends as the last child.
	int position = -1;
	bool refused = false;
};

// An entity shows in the tree when the scene root owns it, or it belongs to an editable instance.
bool is_listed(const Entity *in_entity, const Entity *in_scene_root);

// `in_type` is the drop section of the tree row. -1 is above, 0 is onto, 1 is below and 2 is
// as the first listed child.
Placement place_drop(Entity *in_target, int in_type, const Entity *in_scene_root);

} //namespace StageDropRules
