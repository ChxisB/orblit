/**************************************************************************/
/*  editor_scene_reloader.cpp                                             */

#include "editor/editor_scene_reloader.h"

#include "core/io/resource_loader.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_data.h"
#include "editor/editor_undo_redo_manager.h"
#include "scene/planar/entity_planar.h"
#include "scene/resources/prefab.h"
#include "scene/stage/stage.h"

namespace {
void drop_connection(const Object::Connection &in_connection) {
	in_connection.signal.get_object()->disconnect(in_connection.signal.get_name(), in_connection.callable);
}
} // namespace

bool EditorSceneReloader::cache_instance_prefabs() {
	for (const KeyValue<int, SceneChanges> &tab : node.scenes_modification_table) {
		for (const InstanceChanges &instance : tab.value.instance_list) {
			if (prefab_cache.has(instance.instance_path)) {
				continue;
			}
			Error error = OK;
			const Ref<Prefab> prefab = ResourceLoader::load(instance.instance_path, "", ResourceFormatLoader::CACHE_MODE_REPLACE, &error);
			RETURN_VALUE_IF(error != OK, false);
			if (prefab.is_null()) {
				return false;
			}
			prefab_cache[instance.instance_path] = prefab;
		}
	}
	return true;
}

Ref<Prefab> EditorSceneReloader::cached_prefab(const String &in_path) {
	if (prefab_cache.has(in_path)) {
		return prefab_cache[in_path];
	}
	Error ignored = OK;
	const Ref<Prefab> prefab = ResourceLoader::load(in_path, "", ResourceFormatLoader::CACHE_MODE_REPLACE, &ignored);
	prefab_cache[in_path] = prefab;
	return prefab;
}

// Scenes load from the base scene up, so a scene that was reimported earlier in the chain is cached
// before the scenes that inherit from it.
Ref<Prefab> EditorSceneReloader::load_inheritance_chain(Entity *in_original, const String &in_instance_path, Ref<Prefab> &out_base) {
	const String own_path = in_original->get_scene_file_path();
	if (own_path == in_instance_path) {
		return prefab_cache[in_instance_path];
	}

	List<String> chain;
	if (!own_path.is_empty()) {
		chain.push_front(own_path);
	}
	for (Ref<SceneState> state = in_original->get_scene_inherited_state(); state.is_valid(); state = state->get_base_scene_state()) {
		if (!state->get_path().is_empty()) {
			chain.push_front(state->get_path());
		}
	}

	Ref<Prefab> current;
	for (const String &path : chain) {
		if (current.is_valid()) {
			out_base = current;
		}
		current = cached_prefab(path);
	}
	return current;
}

// An instance inside an inherited scene is easier to take from a fresh copy of the base scene.
Entity *EditorSceneReloader::instantiate_from_inherited_scene(Entity *in_edited_scene, Entity *in_original, const String &in_instance_path) {
	const EntityPath path_to_original = in_edited_scene->get_path_to(in_original);
	const Ref<SceneState> base_state = in_edited_scene->get_scene_inherited_state();
	// A path of "." means a multi level inheritance, and the reimported prefab covers that case.
	const bool in_base_scene = String(path_to_original) != "." && base_state.is_valid() && base_state->get_path() != in_instance_path && base_state->find_node_by_path(path_to_original) >= 0;
	if (!in_base_scene) {
		return nullptr;
	}

	Entity *base_root = base_state->instantiate(SceneState::GenEditState::GEN_EDIT_STATE_INSTANCE);
	Entity *instance = base_root->get_entity(path_to_original);
	if (!instance) {
		heap_delete(base_root);
		return nullptr;
	}
	if (instance->get_parent()) {
		instance->get_parent()->remove_child(instance);
		// Children that the base scene added to this node come back through the addition list.
		node._remove_all_not_owned_children(instance, instance);
		heap_delete(base_root);
	}
	return instance;
}

Entity *EditorSceneReloader::instantiate_replacement(Entity *in_edited_scene, const InstanceChanges &in_instance) {
	Entity *original = in_instance.original_node;
	Ref<Prefab> base_prefab;
	const Ref<Prefab> current_prefab = load_inheritance_chain(original, in_instance.instance_path, base_prefab);
	if (current_prefab.is_null()) {
		return nullptr;
	}

	// Instantiating early lets the caches that SceneState clears on load be rebuilt.
	Entity *instance = instantiate_from_inherited_scene(in_edited_scene, original, in_instance.instance_path);
	if (!instance) {
		// When the edited scene is the reimported one, it inherits from it, so its base scene is the
		// better source. Using the reimported prefab would instantiate the scene into itself.
		Ref<Prefab> source = current_prefab;
		if (in_edited_scene == original) {
			source = base_prefab.is_valid() ? base_prefab : prefab_cache[in_instance.instance_path];
		}
		instance = source->instantiate(Prefab::GEN_EDIT_STATE_INSTANCE);
	}
	RETURN_VALUE_IF_NULL(instance, nullptr);
	return instance;
}

EditorSceneReloader::OpenTab EditorSceneReloader::enter_tab(int in_index) {
	EditorData &data = node.editor_data;
	OpenTab tab;
	tab.index = in_index;
	data.set_edited_scene(in_index);
	tab.scene = data.get_edited_scene_root(in_index);

	// The selection can only take nodes that are in the tree.
	if (original_tab != in_index) {
		Entity *original_root = data.get_edited_scene_root(original_tab);
		// Two scene roots with one name cannot sit in the tree together.
		if (original_root && original_root->get_name() == tab.scene->get_name()) {
			node.scene_root->remove_child(original_root);
		}
		node.scene_root->add_child(tab.scene);
	}

	view_state = data.restore_edited_scene_state(node.editor_selection, &node.editor_history);

	EditorUndoRedoManager *history = EditorUndoRedoManager::get_singleton();
	tab.history_id = data.get_current_edited_scene_history_id();
	tab.was_unsaved = history->is_history_unsaved(tab.history_id);
	history->clear_history(tab.history_id, false);
	data.is_scene_changed(in_index);
	return tab;
}

void EditorSceneReloader::leave_tab(const OpenTab &in_tab) {
	if (in_tab.was_unsaved) {
		EditorUndoRedoManager::get_singleton()->set_history_as_unsaved(in_tab.history_id);
	}
	node.editor_data.save_edited_scene_state(node.editor_selection, &node.editor_history, view_state);
	node.editor_selection->clear();
	node.editor_history.cleanup_history();

	if (original_tab == in_tab.index) {
		return;
	}
	node.scene_root->remove_child(in_tab.scene);
	// The scene dock crashes when the edited scene is not in the tree, and a name clash may have taken it out.
	Entity *original_root = node.editor_data.get_edited_scene_root(original_tab);
	if (original_root && !original_root->get_parent()) {
		node.scene_root->add_child(original_root);
	}
}

void EditorSceneReloader::drop_stale_connections(const InstanceChanges &in_instance) {
	for (const KeyValue<EntityPath, EditorNode::ModificationNodeEntry> &entry : in_instance.modifications) {
		for (const Object::Connection &incoming : entry.value.connections_from) {
			drop_connection(incoming);
		}
		for (const EditorNode::ConnectionWithEntityPath &outgoing : entry.value.connections_to) {
			if (outgoing.connection.flags & Object::CONNECT_PERSIST) {
				drop_connection(outgoing.connection);
			}
		}
	}
}

List<EntityPath> EditorSceneReloader::take_selection_under(Entity *in_original) {
	List<EntityPath> paths;
	for (Entity *selected : node.editor_selection->get_top_selected_node_list()) {
		if (selected == in_original || in_original->is_ancestor_of(selected)) {
			paths.push_back(in_original->get_path_to(selected));
			node.editor_selection->remove_entity(selected);
		}
	}
	return paths;
}

// The node may also be an addition of another instance that is being reloaded. Pointing that entry at the
// replacement avoids a crash on nodes that left the tree and are queued for deletion.
void EditorSceneReloader::retarget_additions(SceneChanges &io_changes, Entity *in_original, Entity *in_replacement) {
	for (InstanceChanges &instance : io_changes.instance_list) {
		for (EditorNode::AdditiveNodeEntry &addition : instance.addition_list) {
			if (addition.node == in_original) {
				addition.node = in_replacement;
			}
		}
	}
}

void EditorSceneReloader::promote_replacement_to_root(OpenTab &io_tab, const String &in_original_path, Entity *in_replacement) {
	// The replacement becomes an inherited scene of the scene it came from.
	in_replacement->set_scene_inherited_state(in_replacement->get_scene_instance_state());
	in_replacement->set_scene_instance_state(nullptr);
	in_replacement->set_scene_file_path(in_original_path);
	io_tab.scene = in_replacement;
	node.editor_data.set_edited_scene_root(in_replacement);

	if (original_tab != io_tab.index) {
		return;
	}
	// A redraw during the progress dialog crashes when the freed root is still registered.
	StageDock::get_singleton()->set_edited_scene(in_replacement);
	if (node.get_stage()) {
		node.get_stage()->set_edited_scene_root(in_replacement);
	}
}

void EditorSceneReloader::restore_additions(Entity *in_edited_scene, const InstanceChanges &in_instance, Entity *in_original, Entity *in_replacement) {
	for (EditorNode::AdditiveNodeEntry addition : in_instance.addition_list) {
		Entity *parent = in_replacement->get_entity_or_null(addition.parent);
		if (!parent) {
			parent = in_edited_scene;
		}
		parent->add_child(addition.node);
		parent->move_child(addition.node, addition.index);
		if (addition.owner == in_original) {
			addition.owner = in_replacement;
		}
		addition.node->set_owner(addition.owner);

		// A lost parent takes the transform with it, so the saved one is applied again.
		if (Entity2D *planar = Object::cast_to<Entity2D>(addition.node)) {
			planar->set_transform(addition.transform_2d);
		}
		if (Entity3D *spatial = Object::cast_to<Entity3D>(addition.node)) {
			spatial->set_transform(addition.transform_3d);
		}
	}
}

void EditorSceneReloader::restore_editor_data(Entity *in_owner, const HashMap<EntityPath, EditorNode::SceneEditorDataEntry> &in_table) {
	for (const KeyValue<EntityPath, EditorNode::SceneEditorDataEntry> &entry : in_table) {
		Entity *target = in_owner->get_entity_or_null(entry.key);
		if (!target) {
			continue;
		}
		if (target != in_owner) {
			in_owner->set_editable_instance(target, entry.value.is_editable);
		}
		target->set_display_folded(entry.value.is_display_folded);
	}
}

void EditorSceneReloader::restore_selection(const List<EntityPath> &in_paths, Entity *in_replacement) {
	if (in_paths.is_empty()) {
		return;
	}
	for (const EntityPath &path : in_paths) {
		if (Entity *selected = in_replacement->get_entity_or_null(path)) {
			node.editor_selection->add_entity(selected);
		}
	}
	node.editor_selection->update();
}

bool EditorSceneReloader::replace_instance(OpenTab &io_tab, SceneChanges &io_changes, InstanceChanges &io_instance) {
	Entity *original = io_instance.original_node;
	const String original_path = original->get_scene_file_path();

	Entity *replacement = instantiate_replacement(io_tab.scene, io_instance);
	RETURN_VALUE_IF_NULL(replacement, false);

	drop_stale_connections(io_instance);
	const List<EntityPath> selected_paths = take_selection_under(original);

	// Additions are put back later, so they leave the tree now.
	for (const EditorNode::AdditiveNodeEntry &addition : io_instance.addition_list) {
		addition.node->get_parent()->remove_child(addition.node);
	}

	// Clearing ownership works around a problem of replace_by on nodes of other tabs.
	List<Entity *> owned;
	original->get_owned_by(original, &owned);
	for (Entity *owned_node : owned) {
		owned_node->set_owner(nullptr);
	}

	// The history must not keep the old nodes. One that outlives them points the current edited item at
	// a node that is destroyed later, which crashed reimports of animated scenes with editable children.
	node.replace_history_reimported_nodes(original, replacement, original);

	HashMap<EntityPath, EditorNode::SceneEditorDataEntry> editor_data_table;
	Entity *owner = original->get_owner() ? original->get_owner() : original;
	node.get_scene_editor_data_for_node(owner, original, editor_data_table);
	retarget_additions(io_changes, original, replacement);

	const bool was_placeholder = original->get_scene_instance_load_placeholder();
	while (original->get_child_count() > 0) {
		Entity *child = original->get_child(0);
		original->remove_child(child);
		child->queue_destroy();
	}

	replacement->set_name(original->get_name());
	if (io_tab.scene == original) {
		promote_replacement_to_root(io_tab, original_path, replacement);
	}
	original->replace_by(replacement, false);
	replacement->set_unique_scene_id(original->get_unique_scene_id());
	original->queue_destroy();
	replacement->set_scene_instance_load_placeholder(was_placeholder);

	restore_additions(io_tab.scene, io_instance, original, replacement);
	restore_editor_data(owner, editor_data_table);
	restore_selection(selected_paths, replacement);
	for (KeyValue<EntityPath, EditorNode::ModificationNodeEntry> &entry : io_instance.modifications) {
		node.update_node_from_node_modification_entry(replacement->get_entity_or_null(entry.key), entry.value);
	}
	replaced_nodes.push_back(replacement);
	return true;
}

bool EditorSceneReloader::reload_tab(int in_index, SceneChanges &io_changes) {
	OpenTab tab = enter_tab(in_index);

	// Each instance is a copy because retargeting edits the stored entries of later instances only.
	for (InstanceChanges instance : io_changes.instance_list) {
		RETURN_VALUE_IF(!replace_instance(tab, io_changes, instance), false);
	}
	for (KeyValue<EntityPath, EditorNode::ModificationNodeEntry> &entry : io_changes.other_instances_modifications) {
		Entity *target = tab.scene->get_entity_or_null(entry.key);
		if (target) {
			node.update_node_from_node_modification_entry(target, entry.value);
		}
	}
	leave_tab(tab);
	return true;
}

void EditorSceneReloader::run() {
	if (node.scenes_modification_table.is_empty()) {
		return;
	}
	EditorProgress progress("reloading_scene", TTR("Scenes reloading"), node.editor_data.get_edited_scene_count());
	progress.step(TTR("Reloading..."), 0, true);
	if (!cache_instance_prefabs()) {
		return;
	}

	// The state and selection are saved in case a tab gets lost.
	view_state = node._get_main_scene_state();
	node.editor_data.save_edited_scene_state(node.editor_selection, &node.editor_history, view_state);
	node.editor_selection->clear();
	original_tab = node.editor_data.get_edited_scene();

	for (KeyValue<int, SceneChanges> &tab : node.scenes_modification_table) {
		if (!reload_tab(tab.key, tab.value)) {
			return;
		}
	}

	// Anything that depends on the replaced nodes gets the list so that it can update.
	node._notify_nodes_scene_reimported(&node, replaced_nodes);
	node.editor_data.set_edited_scene(original_tab);
	node.editor_data.restore_edited_scene_state(node.editor_selection, &node.editor_history);
	progress.step(TTR("Reloading done."), node.editor_data.get_edited_scene_count());
}
