/**************************************************************************/
/*  stage_dock_reparent.cpp                                               */

#include "editor/animation/animation_player_editor_plugin.h"
#include "editor/debugger/editor_debugger_node.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/spatial/entity_spatial_editor_plugin.h"
#include "scene/planar/entity_planar.h"
#include "scene/resources/prefab.h"

namespace {

// Everything below the owner of `in_node` that the same owner owns, as an Array for undo calls.
Array reparent_owned_array(Entity *in_node) {
	List<Entity *> owned;
	in_node->get_owned_by(in_node->get_owner(), &owned);
	Array owners;
	for (Entity *entry : owned) {
		owners.push_back(entry);
	}
	return owners;
}

Variant reparent_transform_of(Entity *in_entity) {
	if (Entity3D *spatial = Object::cast_to<Entity3D>(in_entity)) {
		return spatial->get_transform();
	}
	if (Entity2D *planar = Object::cast_to<Entity2D>(in_entity)) {
		return planar->get_transform();
	}
	return Variant();
}

} //namespace

// Working state of one reparent action. The steps share the shift that closing gaps causes.
struct StageDock::ReparentJob {
	Entity *new_parent = nullptr;
	int position = -1;
	bool keep_global_transform = false;
	int step = 0;
	int shift = 0;
	HashMap<Entity *, EntityPath> renames;
};

void StageDock::_node_reparent(EntityPath in_path, bool in_keep_global_xform) {
	Entity *new_parent = scene_root->get_entity(in_path);
	RETURN_IF_NULL(new_parent);

	const List<Entity *> picked = editor_selection->get_top_selected_node_list();
	if (picked.is_empty()) {
		return; // Nothing to reparent.
	}

	Vector<Entity *> moving;
	for (Entity *entity : picked) {
		moving.push_back(entity);
	}
	_do_reparent(new_parent, -1, moving, in_keep_global_xform);
}

bool StageDock::_can_reparent_to(Entity *in_new_parent, int in_position, const Vector<Entity *> &in_sorted) const {
	const int first_index = in_position == -1 ? in_new_parent->get_child_count(false) : in_position;
	int before_count = first_index;
	bool unchanged = true;
	for (Entity *entity : in_sorted) {
		if (entity == in_new_parent) {
			return false; // Attempt to reparent to itself.
		}
		// `move_child` + `get_index` doesn't really work for internal nodes.
		RETURN_VALUE_IF_MSG(entity->is_internal(), false, "Trying to move internal node, this is not supported.");

		if (entity->get_index(false) < first_index) {
			before_count--;
		}
		if (entity->get_parent() != in_new_parent) {
			unchanged = false;
		}
	}

	for (int i = 0; i < in_sorted.size() && unchanged; i++) {
		unchanged = in_sorted[i]->get_index(false) == before_count + i;
	}
	if (unchanged) {
		return false; // Position and parent didn't change.
	}

	for (Entity *chain = in_new_parent; chain; chain = chain->get_parent()) {
		RETURN_VALUE_IF_MSG(in_sorted.has(chain), false, "Selection changed at some point. Can't reparent.");
	}
	return true;
}

void StageDock::_fix_renamed_entity_path(StringName in_node_name, Entity *in_entity, HashMap<Entity *, EntityPath> &io_renames) {
	const HashMap<Entity *, EntityPath>::Iterator found = io_renames.find(in_entity);
	if (!found) {
		PRINT_ERROR("Internal error. Can't find renamed path for node '" + String(in_entity->get_path()) + "'");
		return;
	}

	// Keep every name of the path, but give the last one the name that was made unique.
	const Vector<StringName> original = found->value.get_names();
	Vector<StringName> names;
	for (int i = 0; i < original.size() - 1; i++) {
		names.push_back(original[i]);
	}
	names.push_back(in_node_name);
	io_renames[in_entity] = EntityPath(names, true);
}

void StageDock::_queue_reparent(ReparentJob &io_job, Entity *in_entity) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	// No undo implemented for this yet.
	fill_path_renames(in_entity, io_job.new_parent, &io_job.renames);
	const StringName former_name = in_entity->get_name();
	const Array owners = reparent_owned_array(in_entity);

	const bool same_parent = io_job.new_parent == in_entity->get_parent();
	if (same_parent && in_entity->get_index(false) < io_job.position + io_job.step) {
		io_job.shift--; // The child leaves a gap behind when it moves, so adjust.
	}
	if (!same_parent) {
		history->add_do_method(in_entity->get_parent(), "remove_child", in_entity);
		history->add_do_method(io_job.new_parent, "add_child", in_entity, true);
	}

	const int target_position = io_job.position == -1 ? -1 : io_job.position + io_job.shift;
	if (target_position >= 0 || same_parent) {
		history->add_do_method(io_job.new_parent, "move_child", in_entity, target_position);
	}

	const String new_name = io_job.new_parent->validate_child_name(in_entity);
	if (String(former_name).casecmp_to(new_name) != 0) {
		_fix_renamed_entity_path(new_name, in_entity, io_job.renames);
	}

	// FIXME: Live editing for "Reparent to New Entity" option is broken.
	// We must get the path to `in_new_parent` *after* it was added to the scene.
	if (io_job.new_parent->is_inside_stage()) {
		EditorDebuggerNode *debugger = EditorDebuggerNode::get_singleton();
		history->add_do_method(debugger, "live_debug_reparent_node", edited_scene->get_path_to(in_entity), edited_scene->get_path_to(io_job.new_parent), new_name, target_position);
		history->add_undo_method(debugger, "live_debug_reparent_node", EntityPath(String(edited_scene->get_path_to(io_job.new_parent)).path_join(new_name)), edited_scene->get_path_to(in_entity->get_parent()), in_entity->get_name(), in_entity->get_index(false));
	}

	if (io_job.keep_global_transform) {
		if (Entity2D *planar = Object::cast_to<Entity2D>(in_entity)) {
			history->add_do_method(in_entity, "set_global_transform", planar->get_global_transform());
		}
		if (Entity3D *spatial = Object::cast_to<Entity3D>(in_entity)) {
			history->add_do_method(in_entity, "set_global_transform", spatial->get_global_transform());
		}
		if (Control *surface = Object::cast_to<Control>(in_entity)) {
			history->add_do_method(in_entity, "set_global_position", surface->get_global_position());
		}
	}

	history->add_do_method(this, "_set_owners", edited_scene, owners);
	AnimationTrackEditor *track_editor = AnimationPlayerEditor::get_singleton()->get_track_editor();
	if (track_editor->get_root() == in_entity) {
		history->add_do_method(track_editor, "set_root", in_entity);
	}

	history->add_undo_method(io_job.new_parent, "remove_child", in_entity);
	history->add_undo_method(in_entity, "set_name", former_name);

	io_job.shift++;
	io_job.step++;
}

void StageDock::_queue_reparent_undo(const ReparentJob &in_job, Entity *in_entity) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	const Array owners = reparent_owned_array(in_entity);
	const int child_position = in_entity->get_index(false);
	const bool into_container = Object::cast_to<Container>(in_job.new_parent) && Object::cast_to<Control>(in_entity);

	history->add_undo_method(in_entity->get_parent(), "add_child", in_entity, true);
	history->add_undo_method(in_entity->get_parent(), "move_child", in_entity, child_position);
	history->add_undo_method(this, "_set_owners", edited_scene, owners);
	AnimationTrackEditor *track_editor = AnimationPlayerEditor::get_singleton()->get_track_editor();
	if (track_editor->get_root() == in_entity) {
		history->add_undo_method(track_editor, "set_root", in_entity);
	}

	if (in_job.keep_global_transform) {
		if (Entity2D *planar = Object::cast_to<Entity2D>(in_entity)) {
			history->add_undo_method(in_entity, "set_transform", planar->get_transform());
		}
		if (Entity3D *spatial = Object::cast_to<Entity3D>(in_entity)) {
			history->add_undo_method(in_entity, "set_transform", spatial->get_transform());
		}
		Control *surface = Object::cast_to<Control>(in_entity);
		if (!into_container && surface) {
			history->add_undo_method(in_entity, "set_position", surface->get_position());
		}
	}

	if (into_container) {
		history->add_undo_method(in_entity, "_edit_set_state", Object::cast_to<Control>(in_entity)->_edit_get_state());
	}
}

void StageDock::_do_reparent(Entity *in_new_parent, int in_position_in_parent, Vector<Entity *> in_nodes, bool in_keep_global_xform) {
	RETURN_IF_NULL(in_new_parent);
	if (in_nodes.is_empty()) {
		return; // Nothing to reparent.
	}

	// Tree order makes the result reliable and the nodes easy to add back.
	in_nodes.sort_custom<Entity::Comparator>();
	if (!_can_reparent_to(in_new_parent, in_position_in_parent, in_nodes)) {
		return;
	}

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Reparent Node"), UndoRedo::MERGE_DISABLE, in_nodes[0]);

	ReparentJob job;
	job.new_parent = in_new_parent;
	job.position = in_position_in_parent;
	job.keep_global_transform = in_keep_global_xform;
	for (Entity *entity : in_nodes) {
		_queue_reparent(job, entity);
	}
	// Add and move in a second step so the old order is preserved.
	for (Entity *entity : in_nodes) {
		_queue_reparent_undo(job, entity);
	}

	perform_node_renames(nullptr, &job.renames);

	history->add_do_method(editor_selection, "clear");
	history->add_undo_method(editor_selection, "clear");
	for (Entity *entity : editor_selection->get_full_selected_node_list()) {
		history->add_do_method(editor_selection, "add_entity", entity);
		history->add_undo_method(editor_selection, "add_entity", entity);
	}
	history->commit_action();
}

void StageDock::_make_owners_map(Entity *in_node_arg, Dictionary &out_owners_arg) {
	out_owners_arg[in_node_arg] = in_node_arg->get_owner();
	for (Entity *child : in_node_arg->iterate_children()) {
		_make_owners_map(child, out_owners_arg);
	}
}

void StageDock::_apply_owners_map(Entity *in_node_arg, const Dictionary &in_owners) {
	in_node_arg->set_owner(Object::cast_to<Entity>(in_owners[in_node_arg]));
	for (Entity *child : in_node_arg->iterate_children()) {
		_apply_owners_map(child, in_owners);
	}
}

void StageDock::_set_owners(Entity *in_owner, const Array &in_nodes) {
	for (int i = 0; i < in_nodes.size(); i++) {
		Entity *entity = Object::cast_to<Entity>(in_nodes[i]);
		if (entity) {
			entity->set_owner(in_owner);
		}
	}
}

void StageDock::_reparent_nodes_to_root(Entity *in_root, const Array &in_nodes, Entity *in_owner) {
	List<Entity *> entities;
	for (int i = 0; i < in_nodes.size(); i++) {
		Entity *entity = Object::cast_to<Entity>(in_nodes[i]);
		RETURN_IF_NULL(entity);
		entities.push_back(entity);
	}

	for (Entity *entity : entities) {
		entity->set_owner(in_owner);
		List<Entity *> owned;
		entity->get_owned_by(in_owner, &owned);
		const String original_name = entity->get_name();
		entity->reparent(in_root);
		entity->set_name(original_name);

		for (Entity *entry : owned) {
			entry->set_owner(in_owner);
		}
	}
}

void StageDock::_reparent_nodes_to_paths_with_transform_and_name(Entity *in_root, const Array &in_nodes, const Array &in_paths, const Array &in_transforms, const Array &in_names, Entity *in_owner) {
	RETURN_IF(in_nodes.size() != in_paths.size());
	RETURN_IF(in_nodes.size() != in_transforms.size());
	RETURN_IF(in_nodes.size() != in_names.size());

	for (int i = 0; i < in_nodes.size(); i++) {
		Entity *entity = Object::cast_to<Entity>(in_nodes[i]);
		RETURN_IF_NULL(entity);
		const EntityPath &path = in_paths[i];
		Entity *new_parent = in_root->get_entity_or_null(path);
		RETURN_IF_NULL(new_parent);

		List<Entity *> owned;
		entity->get_owned_by(in_owner, &owned);
		entity->reparent(new_parent);
		entity->set_name(in_names[i]);
		if (Entity3D *spatial = Object::cast_to<Entity3D>(entity)) {
			spatial->set_transform(in_transforms[i]);
		} else if (Entity2D *planar = Object::cast_to<Entity2D>(entity)) {
			planar->set_transform(in_transforms[i]);
		}

		for (Entity *entry : owned) {
			entry->set_owner(in_owner);
		}
	}
}

void StageDock::_toggle_editable_children_from_selection() {
	List<Entity *> everything = editor_selection->get_full_selected_node_list();
	_toggle_editable_children(everything);
}

void StageDock::_toggle_placeholder_from_selection() {
	List<Entity *> everything = editor_selection->get_full_selected_node_list();
	const bool as_placeholder = _is_placeholder(everything) != STATE_CHECKED;
	if (as_placeholder) {
		_toggle_editable_children(everything, STATE_CHECKED);
	}

	for (Entity *entity : everything) {
		if (entity) {
			entity->set_scene_instance_load_placeholder(as_placeholder);
		}
	}
	scene_tree->update_tree();
}

void StageDock::_queue_editable_off(Entity *in_instance) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	List<Entity *> owned;
	in_instance->get_owned_by(edited_scene, &owned);

	// The original paths, transforms and names are needed to put the children back on undo.
	Array moved;
	Array parent_paths;
	Array transforms;
	Array names;
	for (Entity *candidate : owned) {
		const bool belongs_to_instance = candidate != in_instance && candidate != edited_scene && candidate->get_owner() == edited_scene && candidate->get_parent()->get_owner() != edited_scene;
		if (!belongs_to_instance) {
			continue;
		}
		moved.push_back(candidate);
		parent_paths.push_back(in_instance->get_path_to(candidate->get_parent()));
		names.push_back(candidate->get_name());
		transforms.push_back(reparent_transform_of(candidate));
	}

	if (!moved.is_empty()) {
		history->add_undo_method(this, "_reparent_nodes_to_paths_with_transform_and_name", in_instance, moved, parent_paths, transforms, names, edited_scene);
		history->add_do_method(this, "_reparent_nodes_to_root", in_instance, moved, edited_scene);
	}
}

void StageDock::_toggle_editable_children(List<Entity *> &in_nodes, ItemCheckState in_current_state) {
	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	history->create_action(TTR("Toggle Editable Children"));

	const ItemCheckState current = in_current_state == STATE_INDETERMINATE ? _is_editable_children(in_nodes) : in_current_state;
	const bool make_editable = current != STATE_CHECKED;

	for (Entity *entity : in_nodes) {
		if (!entity) {
			continue;
		}
		Entity *scene = EditorNode::get_singleton()->get_edited_scene();
		history->add_undo_method(scene, "set_editable_instance", entity, !make_editable);
		history->add_do_method(scene, "set_editable_instance", entity, make_editable);

		if (make_editable) {
			history->add_undo_method(entity, "set_scene_instance_load_placeholder", entity->get_scene_instance_load_placeholder());
			history->add_do_method(entity, "set_scene_instance_load_placeholder", false);
		} else {
			_queue_editable_off(entity);
		}

		history->add_undo_method(Entity3DEditor::get_singleton(), "update_all_gizmos", entity);
		history->add_do_method(Entity3DEditor::get_singleton(), "update_all_gizmos", entity);
	}
	history->add_undo_method(scene_tree, "update_tree");
	history->add_do_method(scene_tree, "update_tree");
	history->commit_action();
}

bool StageDock::_is_external(Entity *in_node_arg) const {
	return in_node_arg->is_instance();
}

bool StageDock::_is_top_level(Entity *in_node_arg) const {
	return !in_node_arg->get_owner();
}

StageDock::ItemCheckState StageDock::_state_from_counts(int in_checked, int in_total) {
	if (in_checked == 0) {
		return STATE_UNCHECKED;
	}
	return in_checked == in_total ? STATE_CHECKED : STATE_INDETERMINATE;
}

void StageDock::_keep_instances_below_scene(List<Entity *> &io_nodes) const {
	List<Entity *> kept;
	for (Entity *entity : io_nodes) {
		if (entity && _is_external(entity) && !_is_top_level(entity)) {
			kept.push_back(entity);
		}
	}
	io_nodes = kept;
}

StageDock::ItemCheckState StageDock::_is_editable_children(List<Entity *> &in_nodes) {
	_keep_instances_below_scene(in_nodes);

	int editable = 0;
	for (const Entity *entity : in_nodes) {
		if (EditorNode::get_singleton()->get_edited_scene()->is_editable_instance(entity)) {
			editable++;
		}
	}
	return _state_from_counts(editable, in_nodes.size());
}

StageDock::ItemCheckState StageDock::_is_placeholder(List<Entity *> &in_nodes) {
	_keep_instances_below_scene(in_nodes);

	int placeholders = 0;
	for (const Entity *entity : in_nodes) {
		if (entity->get_scene_instance_load_placeholder()) {
			placeholders++;
		}
	}
	return _state_from_counts(placeholders, in_nodes.size());
}

StageDock::ItemCheckState StageDock::_is_unique_name(List<Entity *> &in_nodes) {
	int unique = 0;
	for (const Entity *entity : in_nodes) {
		if (entity && entity->is_unique_name_in_owner()) {
			unique++;
		}
	}
	return _state_from_counts(unique, in_nodes.size());
}

bool StageDock::_validate_no_foreign_selected(const List<Entity *> &in_selected) {
	for (Entity *entity : in_selected) {
		if (entity != edited_scene && entity->get_owner() != edited_scene) {
			_notify(TTR("Can't operate on nodes from a foreign scene!"));
			return false;
		}
		const Ref<SceneState> inherited = edited_scene->get_scene_inherited_state();
		if (inherited.is_null()) {
			continue;
		}

		// When the edited scene inherits from another one, its root is the parent scene. That root
		// must not count as foreign, or it could not be deleted.
		if (edited_scene == entity && current_option != TOOL_CHANGE_TYPE) {
			continue;
		}
		if (edited_scene == entity || inherited->find_node_by_path(edited_scene->get_path_to(entity)) >= 0) {
			_notify(TTR("Can't operate on nodes the current scene inherits from!"));
			return false;
		}
	}
	return true;
}

bool StageDock::_validate_no_instance_selected(const List<Entity *> &in_selected) {
	for (const Entity *entity : in_selected) {
		if (entity != edited_scene && entity->is_instance()) {
			_notify(TTR("This operation can't be done on instantiated scenes."));
			return false;
		}
	}
	return true;
}
