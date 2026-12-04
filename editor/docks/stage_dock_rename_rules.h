/**************************************************************************/
/*  stage_dock_rename_rules.h                                             */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/vector.h"
#include "core/string/entity_path.h"
#include "scene/stage/entity.h"

// Path arithmetic behind the stage dock when entities are renamed, moved or deleted.
// The maps in here send an entity to the path it will have afterwards. An empty path
// means that the entity is going away.
namespace StageRenameRules {

using RenameMap = HashMap<Entity *, EntityPath>;

// Adds the entity and everything below it to the map. `in_old_base` and `in_new_base` are
// the names above the entity before and after the change. An empty new base marks a delete.
void collect_branch_renames(Vector<StringName> in_old_base, Vector<StringName> in_new_base, Entity *in_branch, RenameMap &r_renames);

// Collects the renames for moving a branch below a new parent. A null parent deletes the branch.
void collect_move_renames(Entity *in_branch, Entity *in_new_parent, RenameMap &r_renames);

// Renames for giving one entity a new name. The entity keeps its place in the tree.
void collect_name_change(Entity *in_entity, const String &in_new_name, RenameMap &r_renames);

// Rewrites a path stored on `in_owner` so that it still reaches the same entity after the renames.
// Returns false when the path needs no change. `in_scene_root` only helps to word the error.
bool update_entity_path(const Entity *in_scene_root, Entity *in_owner, EntityPath &io_path, const RenameMap &in_renames);

} //namespace StageRenameRules
