/**************************************************************************/
/*  editor_node_scene_reload.cpp                                          */

#include "core/config/project_settings.h"
#include "editor/editor_data.h"
#include "editor/editor_node.h"
#include "editor/editor_scene_reloader.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/scene/editor_scene_tabs.h"
#include "scene/property_utils.h"
#include "scene/resources/prefab.h"
#include "scene/spatial/bone_attachment_spatial.h"

namespace {
using ModificationEntry = EditorNode::ModificationNodeEntry;

bool is_storage_property(const PropertyInfo &in_info) {
	return (in_info.usage & PROPERTY_USAGE_STORAGE) != 0;
}

bool is_entity_reference(const PropertyInfo &in_info) {
	return in_info.type == Variant::OBJECT && in_info.hint == PROPERTY_HINT_ENTITY_TYPE;
}

bool entry_has_data(const ModificationEntry &in_entry) {
	return !in_entry.property_table.is_empty() || !in_entry.connections_to.is_empty() || !in_entry.connections_from.is_empty() || !in_entry.groups.is_empty();
}

// The script goes first because it can add properties.
void restore_properties(Entity *in_node, const ModificationEntry &in_entry) {
	if (const Variant *saved_script = in_entry.property_table.getptr(CoreStringName(script))) {
		in_node->set_script(*saved_script);
	}

	HashMap<StringName, bool> is_reference;
	List<PropertyInfo> properties;
	in_node->get_property_list(&properties);
	for (const PropertyInfo &info : properties) {
		if (is_storage_property(info)) {
			is_reference[info.name] = is_entity_reference(info);
		}
	}

	for (const KeyValue<StringName, Variant> &saved : in_entry.property_table) {
		const bool *reference = is_reference.getptr(saved.key);
		if (!reference) {
			continue;
		}
		if (!*reference) {
			in_node->set(saved.key, saved.value);
		} else if (saved.value.get_type() == Variant::ENTITY_PATH) {
			// A reference is saved as a path, so it points at the new node and not the old one.
			in_node->set(saved.key, in_node->get_entity_or_null(saved.value));
		}
	}
}

// Returns false when a connection fails, and the caller then stops restoring the entry.
bool reconnect_outgoing(Entity *in_node, const ModificationEntry &in_entry) {
	for (const EditorNode::ConnectionWithEntityPath &saved : in_entry.connections_to) {
		const Object::Connection &old_connection = saved.connection;
		Entity *target = Object::cast_to<Entity>(old_connection.callable.get_object());
		// A target that is gone, or that is not queued for deletion, is found again by its saved path.
		if (!target || !target->is_queued_for_deletion()) {
			target = in_node->get_entity_or_null(saved.node_path);
		}
		if (!target) {
			continue;
		}

		const Callable rebuilt(target, old_connection.callable.get_method());
		if (in_node->is_connected(old_connection.signal.get_name(), rebuilt)) {
			continue;
		}
		RETURN_VALUE_IF(in_node->connect(old_connection.signal.get_name(), rebuilt, old_connection.flags) != OK, false);
	}
	return true;
}

bool reconnect_incoming(Entity *in_node, const ModificationEntry &in_entry) {
	for (const Object::Connection &old_connection : in_entry.connections_from) {
		const StringName method = old_connection.callable.get_method();
		const Ref<Script> script = in_node->get_script();
		const bool method_exists = in_node->has_method(method) || script.is_null() || script->has_method(method);
		CONTINUE_IF_MSG(!method_exists, vformat("Attempt to connect signal '%s.%s' to nonexistent method '%s.%s'.", old_connection.signal.get_object()->get_class(), old_connection.signal.get_name(), old_connection.callable.get_object()->get_class(), old_connection.callable.get_method()));

		Object *emitter = old_connection.signal.get_object();
		if (!emitter) {
			continue;
		}
		RETURN_VALUE_IF(emitter->connect(old_connection.signal.get_name(), Callable(in_node, method), old_connection.flags) != OK, false);
	}
	return true;
}

// A node counts as part of a base scene when the edited scene inherits it and did not add it.
bool is_base_scene_node(Entity *in_edited_scene, Entity *in_reimported_root, Entity *in_node) {
	if (in_node == in_edited_scene) {
		return false;
	}
	const Ref<SceneState> base = in_edited_scene->get_scene_inherited_state();
	if (base.is_null() || base->find_node_by_path(in_edited_scene->get_path_to(in_node)) < 0) {
		return false;
	}
	// Base nodes that the edited scene owns are handled as additions so they survive a reload.
	// When the edited scene is the reimported one, they live in its root base scene already, and
	// adding them again would duplicate them.
	return in_node->get_owner() != in_edited_scene || in_reimported_root == in_edited_scene;
}

bool is_owned_through(Entity *in_node, Entity *in_root) {
	for (Entity *owner = in_node->get_owner(); owner; owner = owner->get_owner()) {
		if (owner == in_root) {
			return true;
		}
	}
	return false;
}

EditorNode::AdditiveNodeEntry describe_addition(Entity *in_reimported_root, Entity *in_node) {
	EditorNode::AdditiveNodeEntry addition;
	addition.node = in_node;
	addition.parent = in_reimported_root->get_path_to(in_node->get_parent());
	addition.owner = in_node->get_owner();
	addition.index = in_node->get_index();
	// The transforms stay on record so they can be applied again when the parent is lost.
	if (CanvasItem *canvas_item = Object::cast_to<CanvasItem>(in_node)) {
		addition.transform_2d = canvas_item->get_transform();
	}
	if (Entity3D *spatial = Object::cast_to<Entity3D>(in_node)) {
		addition.transform_3d = spatial->get_transform();
	}
	return addition;
}

// Custom callables cannot be rebuilt from a method name, so they are left out.
List<EditorNode::ConnectionWithEntityPath> collect_outgoing(Entity *in_node) {
	List<Object::Connection> all;
	in_node->get_all_signal_connections(&all);

	List<EditorNode::ConnectionWithEntityPath> kept;
	for (const Object::Connection &connection : all) {
		Entity *target = Object::cast_to<Entity>(connection.callable.get_object());
		if (!target || connection.callable.is_custom()) {
			continue;
		}
		EditorNode::ConnectionWithEntityPath saved;
		saved.connection = connection;
		saved.node_path = in_node->get_path_to(target);
		kept.push_back(saved);
	}
	return kept;
}

// A signal from inside the reimported scene is recreated by the new instance, so only outside emitters are kept.
List<Object::Connection> collect_incoming(Entity *in_node, Entity *in_reimported_root) {
	List<Object::Connection> all;
	in_node->get_signals_connected_to_this(&all);

	List<Object::Connection> kept;
	for (const Object::Connection &connection : all) {
		Entity *emitter = Object::cast_to<Entity>(connection.signal.get_object());
		const bool inside_scene = emitter && is_owned_through(emitter, in_reimported_root);
		if (!inside_scene && !connection.callable.is_custom()) {
			kept.push_back(connection);
		}
	}
	return kept;
}

Entity *scene_owned_ancestor(Entity *in_node, Entity *in_root) {
	Entity *current = in_node;
	while (current->get_owner() && current->get_owner() != in_root) {
		current = current->get_parent();
	}
	return current;
}

bool inherits_from_path(Entity *in_node, const String &in_path) {
	if (in_node->get_scene_file_path() == in_path) {
		return true;
	}
	for (Ref<SceneState> state = in_node->get_scene_inherited_state(); state.is_valid(); state = state->get_base_scene_state()) {
		if (state->get_path() == in_path) {
			return true;
		}
	}
	return false;
}

int open_scene_index(EditorData &in_data, const String &in_local_path) {
	for (int i = 0; i < in_data.get_edited_scene_count(); i++) {
		if (in_data.get_scene_path(i) == in_local_path) {
			return i;
		}
	}
	return -1;
}
} // namespace

HashMap<StringName, Variant> EditorNode::get_modified_properties_for_node(Entity *in_node_arg, bool in_node_references_only) {
	HashMap<StringName, Variant> changed;
	List<PropertyInfo> properties;
	in_node_arg->get_property_list(&properties);

	for (const PropertyInfo &info : properties) {
		if (!is_storage_property(info)) {
			continue;
		}
		const bool is_reference = is_entity_reference(info);
		if (in_node_references_only && !is_reference) {
			continue;
		}

		bool has_default = false;
		const Variant default_value = EditorPropertyRevert::get_property_revert_value(in_node_arg, info.name, &has_default);
		const Variant value = in_node_arg->get(info.name);
		if (!has_default || !PropertyUtils::is_property_value_different(in_node_arg, value, default_value)) {
			continue;
		}

		if (!is_reference) {
			changed[info.name] = value;
		} else if (Entity *target = Object::cast_to<Entity>(value)) {
			// A path survives the reload, a direct pointer would dangle.
			changed[info.name] = in_node_arg->get_path_to(target);
		}
	}
	return changed;
}

HashMap<StringName, Variant> EditorNode::get_modified_properties_reference_to_nodes(Entity *in_node_arg, List<Entity *> &in_nodes_referenced_by) {
	HashMap<StringName, Variant> pointing_at_replaced;
	List<PropertyInfo> properties;
	in_node_arg->get_property_list(&properties);

	for (const PropertyInfo &info : properties) {
		if (!is_storage_property(info) || !is_entity_reference(info)) {
			continue;
		}
		const Variant value = in_node_arg->get(info.name);
		Entity *target = Object::cast_to<Entity>(value);
		if (target && in_nodes_referenced_by.find(target)) {
			pointing_at_replaced[info.name] = in_node_arg->get_path_to(target);
		}
	}
	return pointing_at_replaced;
}

void EditorNode::update_node_from_node_modification_entry(Entity *in_node_arg, ModificationNodeEntry &in_node_modification) {
	if (!in_node_arg) {
		return;
	}
	restore_properties(in_node_arg, in_node_modification);
	if (!reconnect_outgoing(in_node_arg, in_node_modification) || !reconnect_incoming(in_node_arg, in_node_modification)) {
		return;
	}
	for (const Entity::GroupInfo &group : in_node_modification.groups) {
		in_node_arg->add_to_group(group.name, group.persistent);
	}
}

bool EditorNode::is_additional_node_in_scene(Entity *in_edited_scene, Entity *in_reimported_root, Entity *in_node_arg) {
	if (in_node_arg == in_reimported_root || is_base_scene_node(in_edited_scene, in_reimported_root, in_node_arg)) {
		return false;
	}
	// A node owned through the reimported scene comes from that scene, so the reimport brings it back.
	const bool comes_from_reimported = in_reimported_root != in_edited_scene && is_owned_through(in_node_arg, in_reimported_root);
	return !comes_from_reimported;
}

void EditorNode::get_scene_editor_data_for_node(Entity *in_root, Entity *in_node_arg, HashMap<EntityPath, SceneEditorDataEntry> &in_table_arg) {
	SceneEditorDataEntry state;
	state.is_display_folded = in_node_arg->is_displayed_folded();
	if (in_root != in_node_arg) {
		state.is_editable = in_root->is_editable_instance(in_node_arg);
	}
	in_table_arg.insert(in_root->get_path_to(in_node_arg), state);

	const int child_total = in_node_arg->get_child_count();
	for (int i = 0; i < child_total; i++) {
		get_scene_editor_data_for_node(in_root, in_node_arg->get_child(i), in_table_arg);
	}
}

void EditorNode::get_preload_scene_modification_table(
		Entity *in_edited_scene,
		Entity *in_reimported_root,
		Entity *in_node_arg, InstanceModificationsEntry &in_instance_modifications) {
	ModificationNodeEntry entry;
	if (!is_additional_node_in_scene(in_edited_scene, in_reimported_root, in_node_arg)) {
		entry.property_table = get_modified_properties_for_node(in_node_arg, false);
		entry.connections_to = collect_outgoing(in_node_arg);
		entry.connections_from = collect_incoming(in_node_arg, in_reimported_root);
		in_node_arg->get_groups(&entry.groups);
	} else if (Entity *owner = in_node_arg->get_owner()) {
		// Nodes without an owner are treated as transient, since they are recreated when the scene enters the tree.
		entry.property_table = get_modified_properties_for_node(in_node_arg, true);
		if (owner == in_edited_scene) {
			in_instance_modifications.addition_list.push_back(describe_addition(in_reimported_root, in_node_arg));
		}
	}
	if (entry_has_data(entry)) {
		in_instance_modifications.modifications[in_reimported_root->get_path_to(in_node_arg)] = entry;
	}

	const int child_total = in_node_arg->get_child_count();
	for (int i = 0; i < child_total; i++) {
		get_preload_scene_modification_table(in_edited_scene, in_reimported_root, in_node_arg->get_child(i), in_instance_modifications);
	}
}

void EditorNode::get_preload_modifications_reference_to_nodes(
		Entity *in_root,
		Entity *in_node_arg,
		HashSet<Entity *> &in_excluded_nodes,
		List<Entity *> &in_instance_list_with_children,
		HashMap<EntityPath, ModificationNodeEntry> &in_modification_table) {
	if (in_excluded_nodes.find(in_node_arg)) {
		return;
	}

	ModificationNodeEntry entry;
	entry.property_table = get_modified_properties_reference_to_nodes(in_node_arg, in_instance_list_with_children);
	if (!entry.property_table.is_empty()) {
		in_modification_table[in_root->get_path_to(in_node_arg)] = entry;
	}

	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		get_preload_modifications_reference_to_nodes(in_root, in_node_arg->get_child(i), in_excluded_nodes, in_instance_list_with_children, in_modification_table);
	}
}

void EditorNode::get_children_nodes(Entity *in_node_arg, List<Entity *> &in_nodes) {
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		Entity *descendant = in_node_arg->get_child(i);
		in_nodes.push_back(descendant);
		get_children_nodes(descendant, in_nodes);
	}
}

void EditorNode::replace_history_reimported_nodes(Entity *in_original_root_node, Entity *in_new_root_node, Entity *in_node_arg) {
	const EntityPath relative_path = in_original_root_node->get_path_to(in_node_arg);
	Entity *counterpart = in_new_root_node->get_entity_or_null(relative_path);
	editor_history.replace_object(in_node_arg->get_instance_id(), counterpart ? counterpart->get_instance_id() : ObjectID());

	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		replace_history_reimported_nodes(in_original_root_node, in_new_root_node, in_node_arg->get_child(i));
	}
}

// Calls `_nodes_scene_reimported` on every node of the tree, so that editor scripts that create
// transient nodes can build them again.
void EditorNode::_notify_nodes_scene_reimported(Entity *in_node_arg, Array in_reimported_nodes) {
	if (Skeleton3D *skeleton = Object::cast_to<Skeleton3D>(in_node_arg)) {
		skeleton->reset_bone_poses();
	} else if (BoneAttachment3D *attachment = Object::cast_to<BoneAttachment3D>(in_node_arg)) {
		attachment->notify_rebind_required();
	}

	in_node_arg->call(CACHED_NAME("_nodes_scene_reimported"), in_reimported_nodes);

	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		_notify_nodes_scene_reimported(in_node_arg->get_child(i), in_reimported_nodes);
	}
}

void EditorNode::reload_scene(const String &in_path) {
	const int tab = open_scene_index(editor_data, ProjectSettings::get_singleton()->localize_path(in_path));
	RETURN_IF_MSG(tab == -1, vformat("Can't reload scene %s, as it's not opened.", in_path));

	const int active_tab = editor_data.get_edited_scene();
	const bool was_active = active_tab == tab;
	if (was_active) {
		editor_data.apply_changes_in_editors();
	}

	_remove_scene(tab, false);
	if (load_scene(in_path, true, false, true, false) != OK) {
		return;
	}

	// The loaded scene is appended as the last tab, so it moves back to where it was.
	editor_data.move_scene_to_index(editor_data.get_edited_scene_count() - 1, tab);
	EditorUndoRedoManager::get_singleton()->clear_history(editor_data.get_scene_history_id(tab), false);

	if (was_active) {
		_set_current_scene_nocheck(active_tab, true);
		return;
	}
	editor_data.set_edited_scene(active_tab);
	scene_tabs->update_scene_tabs();
}

// An instance that sits inside another instance is not owned by the scene root, so its first
// ancestor that the scene owns is reloaded instead.
void EditorNode::find_all_instances_inheriting_path_in_node(Entity *in_root, Entity *in_node_arg, const String &in_instance_path, HashSet<Entity *> &in_instance_list) {
	if (inherits_from_path(in_node_arg, in_instance_path)) {
		in_instance_list.insert(scene_owned_ancestor(in_node_arg, in_root));
	}
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		find_all_instances_inheriting_path_in_node(in_root, in_node_arg->get_child(i), in_instance_path, in_instance_list);
	}
}

void EditorNode::_collect_instance_changes(Entity *in_scene_root, HashSet<Entity *> &in_instances, const String &in_path, SceneModificationsEntry &io_changes) {
	List<Entity *> reimported_nodes;
	for (Entity *original : in_instances) {
		InstanceModificationsEntry instance;
		get_preload_scene_modification_table(in_scene_root, original, original, instance);
		instance.original_node = original;
		instance.instance_path = in_path;
		io_changes.instance_list.push_back(instance);

		reimported_nodes.push_back(original);
		get_children_nodes(original, reimported_nodes);
	}
	// Other nodes that point into the reimported ones need their references restored too.
	get_preload_modifications_reference_to_nodes(in_scene_root, in_scene_root, in_instances, reimported_nodes, io_changes.other_instances_modifications);
}

void EditorNode::preload_reimporting_with_path_in_edited_scenes(const List<String> &in_scenes) {
	EditorProgress progress("preload_reimporting_scene", TTR("Preparing scenes for reload"), editor_data.get_edited_scene_count());
	const int original_tab = editor_data.get_edited_scene();

	for (int tab = 0; tab < editor_data.get_edited_scene_count(); tab++) {
		progress.step(vformat(TTR("Analyzing scene %s"), editor_data.get_scene_title(tab)), tab);

		Entity *scene_root_node = editor_data.get_edited_scene_root(tab);
		if (!scene_root_node) {
			continue;
		}

		SceneModificationsEntry changes;
		for (const String &reimported_path : in_scenes) {
			if (editor_data.get_scene_path(tab) == reimported_path) {
				continue;
			}
			HashSet<Entity *> instances;
			find_all_instances_inheriting_path_in_node(scene_root_node, scene_root_node, reimported_path, instances);
			if (instances.is_empty()) {
				continue;
			}
			editor_data.set_edited_scene(tab);
			_collect_instance_changes(scene_root_node, instances, reimported_path, changes);
		}

		if (!changes.instance_list.is_empty()) {
			scenes_modification_table[tab] = changes;
		}
	}

	editor_data.set_edited_scene(original_tab);
	progress.step(TTR("Preparation done."), editor_data.get_edited_scene_count());
}

void EditorNode::_remove_all_not_owned_children(Entity *in_node_arg, Entity *in_owner) {
	const bool is_stray = in_node_arg != in_owner && in_node_arg->get_owner() != in_owner;
	// A removed child shifts its siblings down, so the loop does not revisit that slot.
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		_remove_all_not_owned_children(in_node_arg->get_child(i), in_owner);
	}
	if (is_stray) {
		in_node_arg->get_parent()->remove_child(in_node_arg);
		in_node_arg->queue_destroy();
	}
}

void EditorNode::reload_instances_with_path_in_edited_scenes() {
	EditorSceneReloader(*this).run();
}
