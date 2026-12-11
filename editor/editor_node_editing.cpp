/**************************************************************************/
/*  editor_node_editing.cpp                                               */

#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/class_registry.h"
#include "editor/debugger/editor_debugger_node.h"
#include "editor/docks/groups_dock.h"
#include "editor/docks/import_dock.h"
#include "editor/docks/inspector_dock.h"
#include "editor/docks/signals_dock.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_node.h"
#include "editor/inspector/editor_properties.h"
#include "editor/inspector/multi_entity_edit.h"
#include "editor/plugins/editor_plugin.h"
#include "editor/scene/editor_scene_tabs.h"
#include "editor/settings/editor_feature_profile.h"
#include "editor/settings/editor_settings.h"
#include "scene/resources/environment.h"
#include "scene/stage/stage.h"

namespace {

void show_plugin(EditorPlugin *in_plugin, Object *in_object, bool in_set_current) {
	in_plugin->edit(in_object);
	in_plugin->make_visible(true);
	if (in_set_current) {
		in_plugin->set_current();
	}
}

// Nothing is selected, so every dock that follows the selection goes blank.
void clear_selection_docks() {
	StageDock::get_singleton()->set_selected(nullptr);
	InspectorDock::get_inspector_singleton()->edit(nullptr);
	SignalsDock::get_singleton()->set_object(nullptr);
	GroupsDock::get_singleton()->set_selection(Vector<Entity *>());
	InspectorDock::get_singleton()->update(nullptr);
	EditorDebuggerNode::get_singleton()->clear_remote_tree_selection();
}

void show_resource_in_docks(Resource *in_resource) {
	InspectorDock::get_inspector_singleton()->edit(in_resource);
	StageDock::get_singleton()->set_selected(nullptr);
	SignalsDock::get_singleton()->set_object(in_resource);
	GroupsDock::get_singleton()->set_selection(Vector<Entity *>());
	InspectorDock::get_singleton()->update(nullptr);
	EditorDebuggerNode::get_singleton()->clear_remote_tree_selection();
	ImportDock::get_singleton()->set_edit_path(in_resource->get_path());
}

void show_entity_in_docks(Entity *in_entity) {
	InspectorDock::get_inspector_singleton()->edit(in_entity);
	if (in_entity->is_inside_stage()) {
		SignalsDock::get_singleton()->set_object(in_entity);
		GroupsDock::get_singleton()->set_selection(Vector<Entity *>{ in_entity });
		StageDock::get_singleton()->set_selected(in_entity);
		StageDock::get_singleton()->set_selection({ in_entity });
		InspectorDock::get_singleton()->update(in_entity);
	} else {
		SignalsDock::get_singleton()->set_object(nullptr);
		GroupsDock::get_singleton()->set_selection(Vector<Entity *>());
		StageDock::get_singleton()->set_selected(nullptr);
		InspectorDock::get_singleton()->update(nullptr);
	}
	EditorDebuggerNode::get_singleton()->clear_remote_tree_selection();
}

// The entities of a multi selection that exist in the scene.
Vector<Entity *> find_multi_selection(const Object *in_object, Entity *in_scene) {
	Vector<Entity *> entities;
	if (!in_object->is_class("MultiEntityEdit") || !in_scene) {
		return entities;
	}
	const MultiEntityEdit *multi = Object::cast_to<MultiEntityEdit>(in_object);
	for (int i = 0; i < multi->get_entity_count(); i++) {
		if (Entity *entity = in_scene->get_entity(multi->get_entity(i))) {
			entities.push_back(entity);
		}
	}
	return entities;
}

// The entity that comes first in tree order stands for the whole selection.
Entity *find_first_in_tree_order(const Vector<Entity *> &in_entities) {
	if (in_entities.is_empty()) {
		return nullptr;
	}
	Entity *first = in_entities[0];
	Entity::Comparator comes_first;
	for (Entity *entity : in_entities) {
		if (comes_first(entity, first)) {
			first = entity;
		}
	}
	return first;
}

void show_other_object_in_docks(Object *in_object, Entity *in_scene) {
	const Vector<Entity *> selection = find_multi_selection(in_object, in_scene);
	if (!in_object->is_class("EditorDebuggerRemoteObjects")) {
		EditorDebuggerNode::get_singleton()->clear_remote_tree_selection();
	}
	InspectorDock::get_inspector_singleton()->edit(in_object);
	SignalsDock::get_singleton()->set_object(nullptr);
	GroupsDock::get_singleton()->set_selection(selection);
	StageDock::get_singleton()->set_selected(find_first_in_tree_order(selection));
	StageDock::get_singleton()->set_selection(selection);
	InspectorDock::get_singleton()->update(nullptr);
}

// The text for the inspector banner of a resource, or an empty string when it can be edited freely.
String describe_resource_lock(const Resource *in_resource, const Entity *in_edited_scene, bool &out_is_warning) {
	const String path = in_resource->get_path();
	const int separator = path.find("::");
	if (separator == -1) {
		return (path.is_resource_file() && FileAccess::exists(path + ".import")) ? TTR("This resource was imported, so it's not editable. Change its settings in the import panel and then re-import.") : String();
	}

	const String owner_path = path.substr(0, separator);
	const bool owner_is_edited = in_edited_scene && in_edited_scene->get_scene_file_path() == owner_path;
	if (FileAccess::exists(owner_path + ".import")) {
		out_is_warning = !owner_path.is_resource_file() && owner_is_edited;
		return TTR("This resource belongs to a scene that was imported, so it's not editable.\nPlease read the documentation relevant to importing scenes to better understand this workflow.");
	}
	if (!owner_is_edited && ResourceLoader::get_resource_type(owner_path) == "Prefab") {
		return TTR("This resource belongs to a scene that was instantiated or inherited.\nChanges to it must be made inside the original scene.");
	}
	return String();
}

String describe_scene_lock(const Entity *in_edited_scene, bool &out_is_warning) {
	if (!in_edited_scene || in_edited_scene->get_scene_file_path().is_empty() || !FileAccess::exists(in_edited_scene->get_scene_file_path() + ".import")) {
		return String();
	}
	out_is_warning = true;
	return TTR("This scene was imported, so changes to it won't be kept.\nInstantiating or inheriting it will allow you to make changes to it.\nPlease read the documentation relevant to importing scenes to better understand this workflow.");
}

} //namespace

bool EditorNode::_is_class_editor_disabled_by_feature_profile(const StringName &in_class) {
	const Ref<EditorFeatureProfile> profile = EditorFeatureProfileManager::get_singleton()->get_current_profile();
	if (profile.is_null()) {
		return false;
	}

	for (StringName name = in_class; name != StringName(); name = ClassRegistry::get_parent_class(name)) {
		if (profile->is_class_disabled(name) || profile->is_class_editor_disabled(name)) {
			return true;
		}
	}
	return false;
}

void EditorNode::_retire_plugin(EditorPlugin *in_plugin) {
	if (in_plugin->can_auto_hide()) {
		_plugin_over_edit(in_plugin, nullptr);
	} else {
		// A plugin that cannot hide owns itself and closes on its own.
		_plugin_over_self_own(in_plugin);
	}
}

void EditorNode::_retire_unused_plugins(const ObjectID &in_owner_id, const Vector<EditorPlugin *> &in_still_used) {
	// Plugins that the new object can still use stay active.
	List<EditorPlugin *> retired;
	for (EditorPlugin *plugin : active_plugins[in_owner_id]) {
		if (!in_still_used.has(plugin)) {
			retired.push_back(plugin);
			_retire_plugin(plugin);
		}
	}
	for (EditorPlugin *plugin : retired) {
		active_plugins[in_owner_id].erase(plugin);
	}
}

// Takes the plugin from the owners that hold it. Returns true when the plugin must be shown later, after the
// resource editors that held it are folded.
bool EditorNode::_take_plugin_from_other_owners(EditorPlugin *in_plugin, const ObjectID &in_owner_id) {
	bool taken_from_plain_owner = false;
	List<EditorPropertyResource *> to_fold;
	for (KeyValue<ObjectID, HashSet<EditorPlugin *>> &entry : active_plugins) {
		if (entry.key == in_owner_id || !entry.value.has(in_plugin)) {
			continue;
		}
		// A resource property that edits the same type is folded later, because folding now could change
		// `active_plugins` in the middle of this loop.
		if (EditorPropertyResource *property = ObjectRegistry::get_instance<EditorPropertyResource>(entry.key)) {
			to_fold.push_back(property);
		} else {
			entry.value.erase(in_plugin);
			taken_from_plain_owner = true;
		}
	}
	for (EditorPropertyResource *property : to_fold) {
		property->fold_resource();
	}
	return !to_fold.is_empty() || !taken_from_plain_owner;
}

void EditorNode::edit_item(Object *in_object, Object *in_editing_owner, bool in_set_current) {
	RETURN_IF_NULL(in_editing_owner);

	// The feature profile of the user can turn off the editor for this kind of object.
	Vector<EditorPlugin *> handlers;
	if (in_object && !_is_class_editor_disabled_by_feature_profile(in_object->get_class())) {
		handlers = editor_data.get_handling_sub_editors(in_object);
	}
	if (handlers.is_empty()) {
		hide_unused_editors(in_editing_owner);
		return;
	}

	const ObjectID owner_id = in_editing_owner->get_instance_id();
	_retire_unused_plugins(owner_id, handlers);

	LocalVector<EditorPlugin *> deferred;
	for (EditorPlugin *plugin : handlers) {
		// A plugin that already has an owner, this one or its own, only gets the new object.
		if (active_plugins[owner_id].has(plugin) || active_plugins.has(plugin->get_instance_id())) {
			show_plugin(plugin, in_object, in_set_current);
			continue;
		}
		if (_take_plugin_from_other_owners(plugin, owner_id)) {
			// Shown after the loop, because the plugins have no priority order yet.
			deferred.push_back(plugin);
		} else {
			plugin->edit(in_object);
			plugin->make_visible(true);
		}
		active_plugins[owner_id].insert(plugin);
	}

	for (EditorPlugin *plugin : deferred) {
		_plugin_over_edit(plugin, in_object, in_set_current);
	}
}

void EditorNode::push_node_item(Entity *in_node_arg) {
	const Object *edited = InspectorDock::get_inspector_singleton()->get_edited_object();
	// Clearing the selection with null is only allowed while an entity or a multi selection is edited.
	if (in_node_arg || !edited || Object::cast_to<Entity>(edited) || Object::cast_to<MultiEntityEdit>(edited)) {
		push_item(in_node_arg);
	}
}

void EditorNode::push_item(Object *in_object, const String &in_property, bool in_inspector_only) {
	if (in_object) {
		_add_to_history(in_object, in_property, in_inspector_only);
		_edit_current();
		return;
	}
	InspectorDock::get_inspector_singleton()->edit(nullptr);
	SignalsDock::get_singleton()->set_object(nullptr);
	GroupsDock::get_singleton()->set_selection(Vector<Entity *>());
	StageDock::get_singleton()->set_selected(nullptr);
	InspectorDock::get_singleton()->update(nullptr);
	EditorDebuggerNode::get_singleton()->clear_remote_tree_selection();
	hide_unused_editors();
}

void EditorNode::edit_previous_item() {
	if (editor_history.previous()) {
		_edit_current();
	}
}

void EditorNode::push_item_no_inspector(Object *in_object) {
	_add_to_history(in_object, "", false);
	_edit_current(false, true);
}

void EditorNode::save_default_environment() {
	const Ref<Environment> fallback = get_stage()->get_root()->get_world_3d()->get_fallback_environment();
	if (fallback.is_valid() && fallback->get_path().is_resource_file()) {
		HashMap<Ref<Resource>, bool> processed;
		_find_and_save_edited_subresources(fallback.ptr(), processed, 0);
		save_resource_in_path(fallback, fallback->get_path());
	}
}

void EditorNode::hide_unused_editors(const Object *in_editing_owner) {
	if (in_editing_owner) {
		const ObjectID id = in_editing_owner->get_instance_id();
		for (EditorPlugin *plugin : active_plugins[id]) {
			_retire_plugin(plugin);
		}
		active_plugins.erase(id);
		return;
	}

	// Without an owner, every owner is checked, which sweeps properties that left the inspector.
	List<ObjectID> finished;
	for (KeyValue<ObjectID, HashSet<EditorPlugin *>> &entry : active_plugins) {
		Object *context = ObjectRegistry::get_instance(entry.key);
		// A plugin that owns itself and can hide is finished as well.
		const EditorPlugin *self_owner = Object::cast_to<EditorPlugin>(context);
		if (self_owner && self_owner->can_auto_hide()) {
			context = nullptr;
		}
		if (context && !context->call(CACHED_NAME("_should_stop_editing"))) {
			continue;
		}
		finished.push_back(entry.key);
		for (EditorPlugin *plugin : entry.value) {
			_retire_plugin(plugin);
		}
	}
	for (const ObjectID &id : finished) {
		active_plugins.erase(id);
	}
}

void EditorNode::_add_to_history(const Object *in_object, const String &in_property, bool in_inspector_only) {
	const ObjectID id = in_object->get_instance_id();
	const ObjectID current_id = editor_history.get_current();
	if (id == current_id) {
		return;
	}

	// Selecting the same entities again as a new multi selection adds no step.
	const MultiEntityEdit *multi = Object::cast_to<const MultiEntityEdit>(in_object);
	const MultiEntityEdit *current_multi = ObjectRegistry::get_instance<MultiEntityEdit>(current_id);
	if (multi && current_multi && multi->is_same_selection(current_multi)) {
		return;
	}

	if (in_inspector_only) {
		editor_history.add_object(id, String(), true);
	} else if (in_property.is_empty()) {
		editor_history.add_object(id);
	} else {
		editor_history.add_object(id, in_property);
	}
}

void EditorNode::_edit_current(bool in_skip_foreign, bool in_skip_inspector_update) {
	const ObjectID current_id = editor_history.get_current();
	Object *current = current_id.is_valid() ? ObjectRegistry::get_instance(current_id) : nullptr;

	// A resource of another scene cannot be edited from this tab.
	const Resource *as_resource = Object::cast_to<Resource>(current);
	if (in_skip_foreign && as_resource && as_resource->get_path().contains("::") && as_resource->get_path().get_slice("::", 0) != editor_data.get_scene_path(scene_tabs->get_current_tab())) {
		current = nullptr;
	}

	const bool inspector_only = editor_history.is_current_inspector_only();
	if (!current) {
		clear_selection_docks();
		hide_unused_editors();
		return;
	}

	const bool disable_folding = GET_EDITOR_SETTING("interface/inspector/disable_folding");
	if (InspectorDock::get_inspector_singleton()->is_using_folding() == disable_folding) {
		InspectorDock::get_inspector_singleton()->set_use_folding(!disable_folding, false);
	}

	Resource *resource = Object::cast_to<Resource>(current);
	Entity *entity = Object::cast_to<Entity>(current);
	String lock_text;
	bool lock_is_warning = false;
	if (current->call(CACHED_NAME("_is_read_only")).operator bool()) {
		lock_text = TTR("This object is marked as read-only, so it's not editable.");
	}

	if (resource) {
		if (!in_skip_inspector_update) {
			show_resource_in_docks(resource);
		}
		const String resource_lock = describe_resource_lock(resource, get_edited_scene(), lock_is_warning);
		lock_text = resource_lock.is_empty() ? lock_text : resource_lock;
	} else if (entity) {
		show_entity_in_docks(entity);
		const String scene_lock = describe_scene_lock(get_edited_scene(), lock_is_warning);
		lock_text = scene_lock.is_empty() ? lock_text : scene_lock;
	} else {
		show_other_object_in_docks(current, get_edited_scene());
	}

	InspectorDock::get_singleton()->set_info(lock_is_warning ? TTR("Changes may be lost!") : TTR("This object is read-only."), lock_text, lock_is_warning);

	if (!inspector_only) {
		const bool follows_selection = entity || current->is_class("MultiEntityEdit");
		Object *editor_owner = follows_selection ? static_cast<Object *>(StageDock::get_singleton()) : (resource ? static_cast<Object *>(InspectorDock::get_inspector_singleton()) : this);
		edit_item(current, editor_owner);
	}
	InspectorDock::get_singleton()->update(current);
}
