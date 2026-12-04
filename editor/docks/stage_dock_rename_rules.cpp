/**************************************************************************/
/*  stage_dock_rename_rules.cpp                                           */

#include "stage_dock_rename_rules.h"

#include "core/error/error_macros.h"

namespace StageRenameRules {

namespace {

// Names from the root down to the parent of `in_entity`.
Vector<StringName> rename_names_above(const Entity *in_entity) {
	Vector<StringName> names;
	for (const Entity *above = in_entity->get_parent(); above; above = above->get_parent()) {
		names.push_back(above->get_name());
	}
	names.reverse();
	return names;
}

String rename_subname_suffix(const EntityPath &in_path) {
	return in_path.get_subname_count() > 0 ? ":" + in_path.get_concatenated_subnames() : String();
}

} //namespace

void collect_branch_renames(Vector<StringName> in_old_base, Vector<StringName> in_new_base, Entity *in_branch, RenameMap &r_renames) {
	in_old_base.push_back(in_branch->get_name());

	EntityPath new_path;
	if (!in_new_base.is_empty()) {
		in_new_base.push_back(in_branch->get_name());
		new_path = EntityPath(in_new_base, true);
	}
	r_renames.insert(in_branch, new_path);

	for (int i = 0; i < in_branch->get_child_count(); i++) {
		collect_branch_renames(in_old_base, in_new_base, in_branch->get_child(i), r_renames);
	}
}

void collect_move_renames(Entity *in_branch, Entity *in_new_parent, RenameMap &r_renames) {
	// The old names are collected from the entity up, so the list is turned around at the end.
	Vector<StringName> old_base;
	for (Entity *above = in_branch->get_parent(); above; above = above->get_parent()) {
		old_base.push_back(above->get_name());
	}

	Vector<StringName> new_base;
	if (in_new_parent) {
		for (Entity *above = in_new_parent; above; above = above->get_parent()) {
			new_base.push_back(above->get_name());
		}

		// For Reparent to New Entity the new parent has not been added to the tree yet.
		if (!in_new_parent->is_inside_stage()) {
			new_base.append_array(old_base);
		}
		new_base.reverse();
	}
	old_base.reverse();

	collect_branch_renames(old_base, new_base, in_branch, r_renames);
}

void collect_name_change(Entity *in_entity, const String &in_new_name, RenameMap &r_renames) {
	Vector<StringName> old_base = rename_names_above(in_entity);
	Vector<StringName> new_base = old_base;
	old_base.push_back(in_entity->get_name());
	new_base.push_back(in_new_name);

	r_renames[in_entity] = EntityPath(new_base, true);
	for (int i = 0; i < in_entity->get_child_count(); i++) {
		collect_branch_renames(old_base, new_base, in_entity->get_child(i), r_renames);
	}
}

bool update_entity_path(const Entity *in_scene_root, Entity *in_owner, EntityPath &io_path, const RenameMap &in_renames) {
	Entity *target = in_owner->get_entity_or_null(io_path);
	RETURN_VALUE_IF_NULL_MSG(target, false, "Found invalid node path '" + String(io_path) + "' on node '" + String(in_scene_root->get_path_to(in_owner)) + "'");

	const String suffix = rename_subname_suffix(io_path);
	const RenameMap::ConstIterator moved_target = in_renames.find(target);
	const RenameMap::ConstIterator moved_owner = in_renames.find(in_owner);

	if (moved_target) {
		if (moved_target->value.is_empty()) {
			io_path = moved_target->value;
			return true;
		}
		const EntityPath owner_after = moved_owner ? moved_owner->value : in_owner->get_path();
		io_path = EntityPath(String(owner_after.rel_path_to(moved_target->value)) + suffix);
		return true;
	}

	if (!moved_owner) {
		return false;
	}
	// An owner that moved needs its relative paths rebuilt. A deleted owner keeps them.
	if (!moved_owner->value.is_empty()) {
		EntityPath absolute(String(in_owner->get_path()).path_join(String(io_path)));
		absolute.simplify();
		io_path = EntityPath(String(moved_owner->value.rel_path_to(absolute)) + suffix);
	}
	return true;
}

} //namespace StageRenameRules
