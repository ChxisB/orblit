/**************************************************************************/
/*  editor_data.cpp                                                       */

#include "editor_data.h"

#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/native_extension/native_extension_manager.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/time.h"
#include "editor/docks/inspector_dock.h"
#include "editor/docks/stage_dock.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_context_menu_plugin.h"
#include "editor/inspector/multi_entity_edit.h"
#include "editor/plugins/editor_plugin.h"
#include "scene/property_utils.h"
#include "scene/resources/prefab.h"
#include "scene/stage/stage.h"

void EditorSelectionHistory::cleanup_history() {
	for (int i = 0; i < history.size(); i++) {
		bool fail = false;

		for (int j = 0; j < history[i].path.size(); j++) {
			if (history[i].path[j].ref.is_valid()) {
				// If the node is a MultiEntityEdit node, examine it and see if anything is missing from it.
				Ref<MultiEntityEdit> multi_node_edit = history[i].path[j].ref;
				if (multi_node_edit.is_valid()) {
					Entity *root = EditorNode::get_singleton()->get_edited_scene();
					if (root) {
						for (int k = 0; k < multi_node_edit->get_entity_count(); k++) {
							EntityPath np = multi_node_edit->get_entity(k);
							Entity *multi_node_selected_node = root->get_entity_or_null(np);
							if (!multi_node_selected_node) {
								fail = true;
								break;
							}
						}
					} else {
						fail = true;
					}
				} else {
					// Reference is not null - object still alive.
					continue;
				}
			}

			if (!fail) {
				Object *obj = ObjectRegistry::get_instance(history[i].path[j].object);
				if (obj) {
					Entity *n = Object::cast_to<Entity>(obj);
					if (n && n->is_inside_stage()) {
						// Entity valid and inside tree - object still alive.
						continue;
					}
					if (!n) {
						// Entity possibly still alive.
						continue;
					}
				} // Else: object not valid - not alive.

				fail = true;
			}

			if (fail) {
				break;
			}
		}

		if (fail) {
			history.remove_at(i);
			i--;
		}
	}

	if (current_elem_idx >= history.size()) {
		current_elem_idx = history.size() - 1;
	}
}

void EditorSelectionHistory::add_object(ObjectID in_object, const String &in_property, bool in_inspector_only) {
	Object *obj = ObjectRegistry::get_instance(in_object);
	RETURN_IF_NULL(obj);
	RefCounted *r = Object::cast_to<RefCounted>(obj);
	_Object o;
	if (r) {
		o.ref = Ref<RefCounted>(r);
	}
	o.object = in_object;
	o.property = in_property;
	o.inspector_only = in_inspector_only;

	bool has_prev = current_elem_idx >= 0 && current_elem_idx < history.size();

	if (has_prev) {
		history.resize(current_elem_idx + 1); // Clip history to next.
	}

	HistoryElement h;
	if (!in_property.is_empty() && has_prev) {
		// Add a sub property.
		HistoryElement &prev_element = history.write[current_elem_idx];
		h = prev_element;
		h.path.resize(h.level + 1);
		h.path.push_back(o);
		h.level++;

	} else {
		// Create a new history item.
		h.path.push_back(o);
		h.level = 0;
	}

	history.push_back(h);
	current_elem_idx++;
}

void EditorSelectionHistory::replace_object(ObjectID in_old_object, ObjectID in_new_object) {
	for (HistoryElement &element : history) {
		for (int index = 0; index < element.path.size(); index++) {
			if (element.path[index].object == in_old_object) {
				element.path.write[index].object = in_new_object;
			}
		}
	}
}

int EditorSelectionHistory::get_history_len() {
	return history.size();
}

int EditorSelectionHistory::get_history_pos() {
	return current_elem_idx;
}

ObjectID EditorSelectionHistory::get_history_obj(int in_obj) const {
	RETURN_VALUE_IF_BAD_INDEX(in_obj, history.size(), ObjectID());
	RETURN_VALUE_IF_BAD_INDEX(history[in_obj].level, history[in_obj].path.size(), ObjectID());
	return history[in_obj].path[history[in_obj].level].object;
}

bool EditorSelectionHistory::is_at_beginning() const {
	return current_elem_idx <= 0;
}

bool EditorSelectionHistory::is_at_end() const {
	return ((current_elem_idx + 1) >= history.size());
}

bool EditorSelectionHistory::next() {
	cleanup_history();

	if ((current_elem_idx + 1) < history.size()) {
		current_elem_idx++;
	} else {
		return false;
	}

	return true;
}

bool EditorSelectionHistory::previous() {
	cleanup_history();

	if (current_elem_idx > 0) {
		current_elem_idx--;
	} else {
		return false;
	}

	return true;
}

bool EditorSelectionHistory::is_current_inspector_only() const {
	if (current_elem_idx < 0 || current_elem_idx >= history.size()) {
		return false;
	}

	const HistoryElement &h = history[current_elem_idx];
	return h.path[h.level].inspector_only;
}

ObjectID EditorSelectionHistory::get_current() {
	if (current_elem_idx < 0 || current_elem_idx >= history.size()) {
		return ObjectID();
	}

	Object *obj = ObjectRegistry::get_instance(get_history_obj(current_elem_idx));
	return obj ? obj->get_instance_id() : ObjectID();
}

int EditorSelectionHistory::get_path_size() const {
	if (current_elem_idx < 0 || current_elem_idx >= history.size()) {
		return 0;
	}

	return history[current_elem_idx].path.size();
}

ObjectID EditorSelectionHistory::get_path_object(int in_index) const {
	if (current_elem_idx < 0 || current_elem_idx >= history.size()) {
		return ObjectID();
	}

	RETURN_VALUE_IF_BAD_INDEX(in_index, history[current_elem_idx].path.size(), ObjectID());

	Object *obj = ObjectRegistry::get_instance(history[current_elem_idx].path[in_index].object);
	return obj ? obj->get_instance_id() : ObjectID();
}

String EditorSelectionHistory::get_path_property(int in_index) const {
	if (current_elem_idx < 0 || current_elem_idx >= history.size()) {
		return "";
	}

	RETURN_VALUE_IF_BAD_INDEX(in_index, history[current_elem_idx].path.size(), "");
	return history[current_elem_idx].path[in_index].property;
}

void EditorSelectionHistory::clear() {
	history.clear();
	current_elem_idx = -1;
}

EditorSelectionHistory::EditorSelectionHistory() {
	current_elem_idx = -1;
}

////////////////////////////////////////////////////////////

Vector<EditorPlugin *> EditorData::get_handling_sub_editors(Object *in_object) {
	Vector<EditorPlugin *> sub_plugins;
	for (EditorPlugin *plugin : editor_plugins) {
		if (plugin->handles(in_object)) {
			sub_plugins.push_back(plugin);
		}
	}
	return sub_plugins;
}

EditorPlugin *EditorData::get_editor_by_name(const String &in_name_arg) {
	for (int i = editor_plugins.size() - 1; i > -1; i--) {
		if (editor_plugins[i]->get_plugin_name() == in_name_arg) {
			return editor_plugins[i];
		}
	}

	return nullptr;
}

void EditorData::copy_object_params(Object *in_object) {
	clipboard.clear();

	List<PropertyInfo> pinfo;
	in_object->get_property_list(&pinfo);

	for (const PropertyInfo &E : pinfo) {
		if (!(E.usage & PROPERTY_USAGE_EDITOR) || E.name == "script" || E.name == "scripts" || E.name == "resource_path") {
			continue;
		}

		PropertyData pd;
		pd.name = E.name;
		pd.value = in_object->get(pd.name);
		clipboard.push_back(pd);
	}
}

void EditorData::get_editor_breakpoints(List<String> *in_breakpoints) {
	for (int i = 0; i < editor_plugins.size(); i++) {
		editor_plugins[i]->get_breakpoints(in_breakpoints);
	}
}

Dictionary EditorData::get_editor_plugin_states() const {
	Dictionary metadata;
	for (int i = 0; i < editor_plugins.size(); i++) {
		Dictionary state = editor_plugins[i]->get_state();
		if (state.is_empty()) {
			continue;
		}
		metadata[editor_plugins[i]->get_plugin_name()] = state;
	}

	return metadata;
}

Dictionary EditorData::get_scene_editor_states(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, edited_scene.size(), Dictionary());
	return edited_scene[in_idx_arg].editor_states;
}

Dictionary EditorData::get_scene_editor_states_with_selection(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, edited_scene.size(), Dictionary());
	const EditedScene &es = edited_scene[in_idx_arg];
	Dictionary states = es.editor_states;

	TypedArray<EntityPath> selected_paths;
	Entity *root = es.root;
	if (root) {
		for (Entity *node : es.selection) {
			selected_paths.push_back(root->get_path_to(node));
		}
		states["$selected_nodes"] = selected_paths;
	}
	return states;
}

void EditorData::set_editor_plugin_states(const Dictionary &in_states) {
	if (in_states.is_empty()) {
		for (EditorPlugin *ep : editor_plugins) {
			ep->clear();
		}
		return;
	}

	for (const KeyValue<Variant, Variant> &kv : in_states) {
		EditorPlugin *plugin = get_editor_by_name(kv.key);
		if (plugin) {
			plugin->set_state(kv.value);
		}
	}
}

void EditorData::notify_edited_scene_changed() {
	for (int i = 0; i < editor_plugins.size(); i++) {
		editor_plugins[i]->edited_scene_changed();
		editor_plugins[i]->notify_scene_changed(get_edited_scene_root());
	}
}

void EditorData::notify_resource_saved(const Ref<Resource> &in_resource) {
	for (int i = 0; i < editor_plugins.size(); i++) {
		editor_plugins[i]->notify_resource_saved(in_resource);
	}
}

void EditorData::notify_scene_saved(const String &in_path) {
	for (int i = 0; i < editor_plugins.size(); i++) {
		editor_plugins[i]->notify_scene_saved(in_path);
	}
}

void EditorData::load_editor_plugin_states_from_config(const Ref<ConfigFile> &in_config_file, int in_idx_arg) {
	RETURN_IF_BAD_INDEX(in_idx_arg, edited_scene.size());
	EditedScene &es = edited_scene.write[in_idx_arg];

	const Vector<String> esl = in_config_file->get_section_keys("editor_states");

	Dictionary states;
	for (const String &E : esl) {
		const Variant state = in_config_file->get_value("editor_states", E);
		if (state.get_type() != Variant::NIL) {
			states[E] = state;
		}
	}
	es.editor_states = states;

	const Entity *root = es.root;
	if (root && in_config_file->has_section_key("editor_states", "$selected_nodes")) {
		TypedArray<EntityPath> node_paths = in_config_file->get_value("editor_states", "$selected_nodes");
		List<Entity *> nodes;

		for (const Variant &np : node_paths) {
			Entity *node = root->get_entity_or_null(np);
			if (node) {
				nodes.push_back(node);
			}
		}
		es.selection = nodes;
	}
}

void EditorData::clear_editor_states() {
	for (int i = 0; i < editor_plugins.size(); i++) {
		editor_plugins[i]->clear();
	}
}

void EditorData::save_editor_external_data() {
	for (int i = 0; i < editor_plugins.size(); i++) {
		editor_plugins[i]->save_external_data();
	}
}

void EditorData::apply_changes_in_editors() {
	for (int i = 0; i < editor_plugins.size(); i++) {
		editor_plugins[i]->apply_changes();
	}
}

void EditorData::paste_object_params(Object *in_object) {
	RETURN_IF_NULL(in_object);
	undo_redo_manager->create_action(TTR("Paste Params"));
	for (const PropertyData &E : clipboard) {
		String name = E.name;
		undo_redo_manager->add_do_property(in_object, name, E.value);
		undo_redo_manager->add_undo_property(in_object, name, in_object->get(name));
	}
	undo_redo_manager->commit_action();
}

bool EditorData::call_build() {
	bool result = true;

	for (int i = 0; i < editor_plugins.size() && result; i++) {
		result &= editor_plugins[i]->build();
	}

	return result;
}

void EditorData::set_scene_as_saved(int in_idx_arg) {
	if (in_idx_arg == -1) {
		in_idx_arg = current_edited_scene;
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, edited_scene.size());

	undo_redo_manager->set_history_as_saved(edited_scene[in_idx_arg].history_id);
}

bool EditorData::is_scene_changed(int in_idx_arg) {
	if (in_idx_arg == -1) {
		in_idx_arg = current_edited_scene;
	}
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, edited_scene.size(), false);

	uint64_t current_scene_version = undo_redo_manager->get_or_create_history(edited_scene[in_idx_arg].history_id).undo_redo->get_version();
	bool is_changed = edited_scene[in_idx_arg].last_checked_version != current_scene_version;
	edited_scene.write[in_idx_arg].last_checked_version = current_scene_version;
	return is_changed;
}

int EditorData::get_scene_history_id_from_path(const String &in_path) const {
	for (const EditedScene &E : edited_scene) {
		if (E.path == in_path) {
			return E.history_id;
		}
	}
	return 0;
}

int EditorData::get_current_edited_scene_history_id() const {
	if (current_edited_scene != -1) {
		return edited_scene[current_edited_scene].history_id;
	}
	return 0;
}

int EditorData::get_scene_history_id(int in_idx_arg) const {
	return edited_scene[in_idx_arg].history_id;
}

void EditorData::add_undo_redo_inspector_hook_callback(Callable in_callable) {
	undo_redo_callbacks.push_back(in_callable);
}

void EditorData::remove_undo_redo_inspector_hook_callback(Callable in_callable) {
	undo_redo_callbacks.erase(in_callable);
}

const Vector<Callable> EditorData::get_undo_redo_inspector_hook_callback() {
	return undo_redo_callbacks;
}

void EditorData::add_move_array_element_function(const StringName &in_class, Callable in_callable) {
	move_element_functions.insert(in_class, in_callable);
}

void EditorData::remove_move_array_element_function(const StringName &in_class) {
	move_element_functions.erase(in_class);
}

Callable EditorData::get_move_array_element_function(const StringName &in_class) const {
	if (move_element_functions.has(in_class)) {
		return move_element_functions[in_class];
	}
	return Callable();
}

void EditorData::remove_editor_plugin(EditorPlugin *in_plugin) {
	editor_plugins.erase(in_plugin);
}

void EditorData::add_editor_plugin(EditorPlugin *in_plugin) {
	editor_plugins.push_back(in_plugin);
}

int EditorData::get_editor_plugin_count() const {
	return editor_plugins.size();
}

EditorPlugin *EditorData::get_editor_plugin(int in_idx_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, editor_plugins.size(), nullptr);
	return editor_plugins[in_idx_arg];
}

void EditorData::add_extension_editor_plugin(const StringName &in_class_name, EditorPlugin *in_plugin) {
	RETURN_IF(extension_editor_plugins.has(in_class_name));
	extension_editor_plugins.insert(in_class_name, in_plugin);
}

void EditorData::remove_extension_editor_plugin(const StringName &in_class_name) {
	extension_editor_plugins.erase(in_class_name);
}

bool EditorData::has_extension_editor_plugin(const StringName &in_class_name) {
	return extension_editor_plugins.has(in_class_name);
}

EditorPlugin *EditorData::get_extension_editor_plugin(const StringName &in_class_name) {
	EditorPlugin **plugin = extension_editor_plugins.getptr(in_class_name);
	return plugin == nullptr ? nullptr : *plugin;
}

void EditorData::add_custom_type(const String &in_type_arg, const String &in_inherits, const Ref<Script> &in_script, const Ref<Texture2D> &in_icon) {
	RETURN_IF_MSG(in_script.is_null(), "It's not a reference to a valid Script object.");
	CustomType ct;
	ct.name = in_type_arg;
	ct.icon = in_icon;
	ct.script = in_script;

	if (!custom_types.has(in_inherits)) {
		custom_types[in_inherits] = Vector<CustomType>();
	}
	custom_types[in_inherits].push_back(ct);
}

Variant EditorData::instantiate_custom_type(const String &in_type_arg, const String &in_inherits) {
	if (get_custom_types().has(in_inherits)) {
		for (int i = 0; i < get_custom_types()[in_inherits].size(); i++) {
			if (get_custom_types()[in_inherits][i].name == in_type_arg) {
				Ref<Script> script = get_custom_types()[in_inherits][i].script;

				// Store in a variant to initialize the refcount if needed.
				Variant v = ClassRegistry::instantiate(in_inherits);
				RETURN_VALUE_IF(!v, Variant());
				Object *ob = v;

				Entity *n = Object::cast_to<Entity>(ob);
				if (n) {
					n->set_name(in_type_arg);
				}
				PropertyUtils::assign_custom_type_script(ob, script);
				ob->set_script(script);
				return v;
			}
		}
	}

	return Variant();
}

const EditorData::CustomType *EditorData::get_custom_type_by_name(const String &in_type_arg) const {
	for (const KeyValue<String, Vector<CustomType>> &E : custom_types) {
		for (const CustomType &F : E.value) {
			if (F.name == in_type_arg) {
				return &F;
			}
		}
	}
	return nullptr;
}

const EditorData::CustomType *EditorData::get_custom_type_by_path(const String &in_path) const {
	for (const KeyValue<String, Vector<CustomType>> &E : custom_types) {
		for (const CustomType &F : E.value) {
			if (F.script->get_path() == in_path) {
				return &F;
			}
		}
	}
	return nullptr;
}

bool EditorData::is_type_recognized(const String &in_type_arg) const {
	return ClassRegistry::class_exists(in_type_arg) || ScriptSystem::is_global_class(in_type_arg) || get_custom_type_by_name(in_type_arg);
}

void EditorData::remove_custom_type(const String &in_type_arg) {
	for (KeyValue<String, Vector<CustomType>> &E : custom_types) {
		for (int i = 0; i < E.value.size(); i++) {
			if (E.value[i].name == in_type_arg) {
				E.value.remove_at(i);
				if (E.value.is_empty()) {
					custom_types.erase(E.key);
				}
				return;
			}
		}
	}
}

void EditorData::instantiate_object_properties(Object *in_object) {
	RETURN_IF_NULL(in_object);
	// Check if any Object-type property should be instantiated.
	List<PropertyInfo> pinfo;
	in_object->get_property_list(&pinfo);

	for (const PropertyInfo &pi : pinfo) {
		if (pi.type == Variant::OBJECT && pi.usage & PROPERTY_USAGE_EDITOR_INSTANTIATE_OBJECT) {
			// For comma-separated lists, instantiate the first item in the list (which is assumed to cover the most common use case).
			// This is a situation where listing a subclass before a parent class makes sense (e.g. "NoiseTexture2D,Texture2D").
			Object *prop = ClassRegistry::instantiate(String(pi.class_name).get_slicec(',', 0));
			in_object->set(pi.name, prop);
		}
	}
}

int EditorData::add_edited_scene(int in_at_pos) {
	if (in_at_pos < 0) {
		in_at_pos = edited_scene.size();
	}
	EditedScene es;
	es.root = nullptr;
	es.path = String();
	es.file_modified_time = 0;
	es.history_current = -1;
	es.live_edit_root = EntityPath(String("/root"));
	es.history_id = last_created_scene++;
	es.time_opened = Time::get_singleton()->get_unix_time_from_system();

	if (in_at_pos == edited_scene.size()) {
		edited_scene.push_back(es);
	} else {
		edited_scene.insert(in_at_pos, es);
	}

	if (current_edited_scene < 0) {
		current_edited_scene = 0;
	}
	return in_at_pos;
}

void EditorData::remove_scene(int in_idx_arg) {
	RETURN_IF_BAD_INDEX(in_idx_arg, edited_scene.size());
	if (edited_scene[in_idx_arg].root) {
		for (int i = 0; i < editor_plugins.size(); i++) {
			editor_plugins[i]->notify_scene_closed(edited_scene[in_idx_arg].root->get_scene_file_path());
		}

		if (edited_scene[in_idx_arg].root == Stage::get_singleton()->get_edited_scene_root()) {
			Stage::get_singleton()->set_edited_scene_root(nullptr);
		}
		heap_delete(edited_scene[in_idx_arg].root);
		edited_scene.write[in_idx_arg].root = nullptr;
	}

	if (current_edited_scene > in_idx_arg) {
		current_edited_scene--;
	} else if (current_edited_scene == in_idx_arg && current_edited_scene > 0) {
		current_edited_scene--;
	}

	if (!edited_scene[in_idx_arg].path.is_empty()) {
		EditorNode::get_singleton()->emit_signal("scene_closed", edited_scene[in_idx_arg].path);
	}

	if (undo_redo_manager->has_history(edited_scene[in_idx_arg].history_id)) { // Might not exist if scene failed to load.
		undo_redo_manager->discard_history(edited_scene[in_idx_arg].history_id);
	}
	edited_scene.remove_at(in_idx_arg);
	// Dropping the history can free the object the inspector shows.
	InspectorDock::get_inspector_singleton()->cleanup_object();
}

void EditorData::set_scene_root(int in_idx_arg, Entity *in_root) {
	RETURN_IF_BAD_INDEX(in_idx_arg, edited_scene.size());
	EditedScene &scene_info = edited_scene.write[in_idx_arg];

	scene_info.root = in_root;
	if (in_root) {
		if (in_root->is_instance()) {
			scene_info.path = in_root->get_scene_file_path();
		} else {
			in_root->set_scene_file_path(scene_info.path);
		}
	}

	if (!scene_info.path.is_empty()) {
		scene_info.file_modified_time = FileAccess::get_modified_time(scene_info.path);
	}
}

void EditorData::set_scene_resource(int in_idx_arg, const Ref<Prefab> &in_scene_arg) {
	RETURN_IF_BAD_INDEX(in_idx_arg, edited_scene.size());
	EditedScene &scene_info = edited_scene.write[in_idx_arg];

	scene_info.scene = in_scene_arg;
}

bool EditorData::_find_updated_instances(Entity *in_root, Entity *in_node_arg, HashSet<String> &checked_paths) {
	Ref<SceneState> ss;

	if (in_node_arg == in_root) {
		ss = in_node_arg->get_scene_inherited_state();
	} else if (in_node_arg->is_instance()) {
		ss = in_node_arg->get_scene_instance_state();
	}

	if (ss.is_valid()) {
		String path = ss->get_path();

		if (!checked_paths.has(path)) {
			uint64_t modified_time = FileAccess::get_modified_time(path);
			if (modified_time != ss->get_last_modified_time()) {
				return true; //external scene changed
			}

			checked_paths.insert(path);
		}
	}

	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		bool found = _find_updated_instances(in_root, in_node_arg->get_child(i), checked_paths);
		if (found) {
			return true;
		}
	}

	return false;
}

bool EditorData::check_and_update_scene(int in_idx_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, edited_scene.size(), false);
	if (!edited_scene[in_idx_arg].root) {
		return false;
	}

	HashSet<String> checked_scenes;

	bool must_reload = _find_updated_instances(edited_scene[in_idx_arg].root, edited_scene[in_idx_arg].root, checked_scenes);

	if (must_reload) {
		reload_scene_from_memory(in_idx_arg, false);

		return true;
	}

	return false;
}

bool EditorData::reload_scene_from_memory(int in_idx_arg, bool in_mark_unsaved) {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, edited_scene.size(), false);
	if (!edited_scene[in_idx_arg].root) {
		return false;
	}

	Ref<Prefab> pscene;
	pscene.instantiate();

	EditorProgress ep("update_scene", TTR("Updating Scene"), 2);
	ep.step(TTR("Storing local changes..."), 0);
	// Pack first, so it stores diffs to previous version of saved scene.
	Error err = pscene->pack(edited_scene[in_idx_arg].root);
	RETURN_VALUE_IF(err != OK, false);
	ep.step(TTR("Updating scene..."), 1);
	Entity *new_scene = pscene->instantiate(Prefab::GEN_EDIT_STATE_MAIN);
	RETURN_VALUE_IF_NULL(new_scene, false);

	// Transfer selection.
	List<Entity *> new_selection;
	for (const Entity *E : edited_scene.write[in_idx_arg].selection) {
		EntityPath p = edited_scene[in_idx_arg].root->get_path_to(E);
		Entity *new_node = new_scene->get_entity(p);
		if (new_node) {
			new_selection.push_back(new_node);
		}
	}

	new_scene->set_scene_file_path(edited_scene[in_idx_arg].root->get_scene_file_path());
	Entity *old_root = edited_scene[in_idx_arg].root;
	// No editor may hold the old root when it is freed.
	EditorNode::get_singleton()->hide_unused_editors(StageDock::get_singleton());
	EditorNode::get_singleton()->set_edited_scene(new_scene);
	heap_delete(old_root);
	edited_scene.write[in_idx_arg].selection = new_selection;

	if (in_mark_unsaved) {
		EditorUndoRedoManager::get_singleton()->clear_history(get_scene_history_id(in_idx_arg));
	}
	return true;
}

void EditorData::move_scene_to_index(int in_idx_arg, int in_to_idx) {
	RETURN_IF_BAD_INDEX(in_idx_arg, edited_scene.size());
	RETURN_IF_BAD_INDEX(in_to_idx, edited_scene.size());

	EditedScene es = edited_scene[in_idx_arg];
	edited_scene.remove_at(in_idx_arg);
	edited_scene.insert(in_to_idx, es);
}

int EditorData::get_edited_scene() const {
	return current_edited_scene;
}

int EditorData::get_edited_scene_from_path(const String &in_path) const {
	for (int i = 0; i < edited_scene.size(); i++) {
		if (edited_scene[i].path == in_path) {
			return i;
		}
	}

	return -1;
}

void EditorData::set_edited_scene(int in_idx_arg) {
	RETURN_IF_BAD_INDEX(in_idx_arg, edited_scene.size());
	current_edited_scene = in_idx_arg;
}

Entity *EditorData::get_edited_scene_root(int in_idx_arg) {
	if (in_idx_arg < 0) {
		RETURN_VALUE_IF_BAD_INDEX(current_edited_scene, edited_scene.size(), nullptr);
		return edited_scene[current_edited_scene].root;
	} else {
		RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, edited_scene.size(), nullptr);
		return edited_scene[in_idx_arg].root;
	}
}

void EditorData::set_edited_scene_root(Entity *in_root) {
	set_scene_root(current_edited_scene, in_root);
}

int EditorData::get_edited_scene_count() const {
	return edited_scene.size();
}

Vector<EditorData::EditedScene> EditorData::get_edited_scenes() const {
	Vector<EditedScene> out_edited_scenes_list = Vector<EditedScene>();

	for (int i = 0; i < edited_scene.size(); i++) {
		out_edited_scenes_list.push_back(edited_scene[i]);
	}

	return out_edited_scenes_list;
}

uint64_t EditorData::get_scene_time_opened(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, edited_scene.size(), 0);
	return edited_scene[in_idx_arg].time_opened;
}

void EditorData::set_scene_modified_time(int in_idx_arg, uint64_t in_time) {
	if (in_idx_arg == -1) {
		in_idx_arg = current_edited_scene;
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, edited_scene.size());

	edited_scene.write[in_idx_arg].file_modified_time = in_time;
}

uint64_t EditorData::get_scene_modified_time(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, edited_scene.size(), 0);
	return edited_scene[in_idx_arg].file_modified_time;
}

String EditorData::get_scene_type(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, edited_scene.size(), String());
	if (!edited_scene[in_idx_arg].root) {
		return "";
	}
	return edited_scene[in_idx_arg].root->get_class();
}

void EditorData::move_edited_scene_to_index(int in_idx_arg) {
	RETURN_IF_BAD_INDEX(current_edited_scene, edited_scene.size());
	RETURN_IF_BAD_INDEX(in_idx_arg, edited_scene.size());

	move_scene_to_index(current_edited_scene, in_idx_arg);
	current_edited_scene = in_idx_arg;
}

Ref<Script> EditorData::get_scene_root_script(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, edited_scene.size(), Ref<Script>());
	if (!edited_scene[in_idx_arg].root) {
		return Ref<Script>();
	}
	Ref<Script> s = edited_scene[in_idx_arg].root->get_script();
	if (s.is_null() && edited_scene[in_idx_arg].root->get_child_count()) {
		Entity *n = edited_scene[in_idx_arg].root->get_child(0);
		while (s.is_null() && n && !n->is_instance()) {
			s = n->get_script();
			n = n->get_parent();
		}
	}
	return s;
}

String EditorData::get_scene_title(int in_idx_arg, bool in_always_strip_extension) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, edited_scene.size(), String());
	if (!edited_scene[in_idx_arg].root) {
		return TTR("[empty]");
	}
	if (edited_scene[in_idx_arg].root->get_scene_file_path().is_empty()) {
		return TTR("[unsaved]");
	}

	const String filename = edited_scene[in_idx_arg].root->get_scene_file_path().get_file();
	const String basename = filename.get_basename();

	if (in_always_strip_extension) {
		return basename;
	}

	// Return the filename including the extension if there's ambiguity (e.g. both `foo.oscn` and `foo.oscnb` are being edited).
	for (int i = 0; i < edited_scene.size(); i++) {
		if (i == in_idx_arg) {
			// Don't compare the edited scene against itself.
			continue;
		}

		if (edited_scene[i].root && basename == edited_scene[i].root->get_scene_file_path().get_file().get_basename()) {
			return filename;
		}
	}

	// Else, return just the basename as there's no ambiguity.
	return basename;
}

void EditorData::set_scene_path(int in_idx_arg, const String &in_path) {
	RETURN_IF_BAD_INDEX(in_idx_arg, edited_scene.size());
	edited_scene.write[in_idx_arg].path = in_path;

	if (!edited_scene[in_idx_arg].root) {
		return;
	}
	edited_scene[in_idx_arg].root->set_scene_file_path(in_path);
}

String EditorData::get_scene_path(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, edited_scene.size(), String());

	if (edited_scene[in_idx_arg].root) {
		if (edited_scene[in_idx_arg].root->get_scene_file_path().is_empty() && !edited_scene[in_idx_arg].path.is_empty()) {
			edited_scene[in_idx_arg].root->set_scene_file_path(edited_scene[in_idx_arg].path);
		} else {
			return edited_scene[in_idx_arg].root->get_scene_file_path();
		}
	}

	return edited_scene[in_idx_arg].path;
}

void EditorData::set_edited_scene_live_edit_root(const EntityPath &in_root) {
	RETURN_IF_BAD_INDEX(current_edited_scene, edited_scene.size());

	edited_scene.write[current_edited_scene].live_edit_root = in_root;
}

EntityPath EditorData::get_edited_scene_live_edit_root() {
	RETURN_VALUE_IF_BAD_INDEX(current_edited_scene, edited_scene.size(), String());

	return edited_scene[current_edited_scene].live_edit_root;
}

void EditorData::save_edited_scene_state(EditorSelection *in_selection, EditorSelectionHistory *in_history_arg, const Dictionary &in_custom) {
	RETURN_IF_BAD_INDEX(current_edited_scene, edited_scene.size());

	EditedScene &es = edited_scene.write[current_edited_scene];
	es.selection = in_selection->get_full_selected_node_list();
	es.history_current = in_history_arg->current_elem_idx;
	es.history_stored = in_history_arg->history;
	es.editor_states = get_editor_plugin_states();
	es.custom_state = in_custom;
}

Dictionary EditorData::restore_edited_scene_state(EditorSelection *in_selection, EditorSelectionHistory *in_history_arg) {
	RETURN_VALUE_IF_BAD_INDEX(current_edited_scene, edited_scene.size(), Dictionary());

	const EditedScene &es = edited_scene.write[current_edited_scene];

	in_history_arg->current_elem_idx = es.history_current;
	in_history_arg->history = es.history_stored;

	in_selection->clear();
	for (Entity *E : es.selection) {
		in_selection->add_entity(E);
	}
	set_editor_plugin_states(es.editor_states);

	return es.custom_state;
}

void EditorData::clear_edited_scenes() {
	for (int i = 0; i < edited_scene.size(); i++) {
		heap_delete(edited_scene[i].root);
	}
	edited_scene.clear();
	Stage::get_singleton()->set_edited_scene_root(nullptr);
}

void EditorData::set_plugin_window_layout(Ref<ConfigFile> in_layout) {
	for (int i = 0; i < editor_plugins.size(); i++) {
		editor_plugins[i]->set_window_layout(in_layout);
	}
}

void EditorData::get_plugin_window_layout(Ref<ConfigFile> in_layout) {
	for (int i = 0; i < editor_plugins.size(); i++) {
		editor_plugins[i]->get_window_layout(in_layout);
	}
}

bool EditorData::script_class_is_parent(const String &in_class, const String &in_inherits) {
	if (!ScriptSystem::is_global_class(in_class)) {
		return false;
	}

	String base = in_class;
	while (base != in_inherits) {
		if (ClassRegistry::class_exists(base)) {
			return ClassRegistry::is_parent_class(base, in_inherits);
		} else if (ScriptSystem::is_global_class(base)) {
			base = ScriptSystem::get_global_class_base(base);
		} else {
			return false;
		}
	}
	return true;
}

Variant EditorData::script_class_instance(const String &in_class) {
	if (ScriptSystem::is_global_class(in_class)) {
		Ref<Script> script = script_class_load_script(in_class);
		if (script.is_valid()) {
			// Store in a variant to initialize the refcount if needed.
			Variant v = ClassRegistry::instantiate(script->get_instance_base_type());
			if (v) {
				Object *obj = v;
				PropertyUtils::assign_custom_type_script(obj, script);
				obj->set_script(script);
			}
			return v;
		}
	}
	return Variant();
}

Ref<Script> EditorData::script_class_load_script(const String &in_class) const {
	if (!ScriptSystem::is_global_class(in_class)) {
		return Ref<Script>();
	}

	String path = ScriptSystem::get_global_class_path(in_class);
	return ResourceLoader::load(path, "Script");
}

void EditorData::script_class_set_icon_path(const String &in_class, const String &in_icon_path) {
	_script_class_icon_paths[in_class] = in_icon_path;
}

String EditorData::script_class_get_icon_path(const String &in_class, bool *out_valid) const {
	String current = in_class;
	while (true) {
		if (!ScriptSystem::is_global_class(current)) {
			// If the classnames chain has a native class ancestor, we're done with success.
			if (out_valid) {
				*out_valid = ClassRegistry::class_exists(current);
			}
			return String();
		}
		HashMap<StringName, String>::ConstIterator E = _script_class_icon_paths.find(current);
		if ((bool)E) {
			if (out_valid) {
				*out_valid = !E->value.is_empty();
				return E->value;
			} else if (!E->value.is_empty()) {
				return E->value;
			}
		}
		current = ScriptSystem::get_global_class_base(current);
	}
}

StringName EditorData::script_class_get_name(const String &in_path) const {
	return _script_class_file_to_path.has(in_path) ? _script_class_file_to_path[in_path] : StringName();
}

void EditorData::script_class_set_name(const String &in_path, const StringName &in_class) {
	_script_class_file_to_path[in_path] = in_class;
}

void EditorData::script_class_save_global_classes() {
	LocalVector<StringName> global_classes;
	ScriptSystem::get_global_class_list(global_classes);
	Array array_classes;
	for (const StringName &class_name : global_classes) {
		Dictionary d;
		String *icon = _script_class_icon_paths.getptr(class_name);
		d["class"] = class_name;
		d["language"] = ScriptSystem::get_global_class_language(class_name);
		d["path"] = ScriptSystem::get_global_class_path(class_name);
		d["base"] = ScriptSystem::get_global_class_base(class_name);
		d["icon"] = icon ? *icon : String();
		d["is_abstract"] = ScriptSystem::is_global_class_abstract(class_name);
		d["is_tool"] = ScriptSystem::is_global_class_tool(class_name);
		array_classes.push_back(d);
	}
	ProjectSettings::get_singleton()->store_global_class_list(array_classes);
}

void EditorData::script_class_load_icon_paths() {
	script_class_clear_icon_paths();

	Array script_classes = ProjectSettings::get_singleton()->get_global_class_list();
	for (int i = 0; i < script_classes.size(); i++) {
		Dictionary d = script_classes[i];
		if (!d.has("class") || !d.has("path") || !d.has("icon")) {
			continue;
		}

		String name = d["class"];
		_script_class_icon_paths[name] = d["icon"];
		script_class_set_name(d["path"], name);
	}
}

Ref<Texture2D> EditorData::extension_class_get_icon(const String &in_class) const {
	if (NativeExtensionManager::get_singleton()->class_has_icon_path(in_class)) {
		String icon_path = NativeExtensionManager::get_singleton()->class_get_icon_path(in_class);
		Ref<Texture2D> icon = _load_script_icon(icon_path);
		if (icon.is_valid()) {
			return icon;
		}
	}
	return nullptr;
}

Ref<Texture2D> EditorData::_load_script_icon(const String &in_path) const {
	if (!in_path.is_empty() && ResourceLoader::exists(in_path)) {
		Ref<Texture2D> icon = ResourceLoader::load(in_path);
		if (icon.is_valid()) {
			return icon;
		}
	}
	return nullptr;
}

Ref<Texture2D> EditorData::get_script_icon(const String &in_script_path) {
	// Take from the local cache, if available.
	{
		Ref<Texture2D> *icon = _script_icon_cache.getptr(in_script_path);
		if (icon) {
			// Can be an empty value if we can't resolve any icon for this script.
			// An empty value is still cached to avoid unnecessary attempts at resolving it again.
			return *icon;
		}
	}

	// Fast path in case the whole hierarchy is made of global classes.
	StringName class_name = script_class_get_name(in_script_path);
	{
		if (class_name != StringName()) {
			bool icon_valid = false;
			String icon_path = script_class_get_icon_path(class_name, &icon_valid);
			if (icon_valid) {
				Ref<Texture2D> icon = _load_script_icon(icon_path);
				_script_icon_cache[in_script_path] = icon;
				return icon;
			}
		}
	}

	Ref<Script> base_scr = ResourceLoader::load(in_script_path, "Script");
	while (base_scr.is_valid()) {
		// Check for scripted classes.
		String icon_path;
		StringName base_class_name = script_class_get_name(base_scr->get_path());
		if (base_scr->is_built_in() || base_class_name == StringName()) {
			icon_path = base_scr->get_class_icon_path();
		} else {
			icon_path = script_class_get_icon_path(base_class_name);
		}

		Ref<Texture2D> icon = _load_script_icon(icon_path);
		if (icon.is_valid()) {
			_script_icon_cache[in_script_path] = icon;
			return icon;
		}

		// Check for legacy custom classes defined by plugins.
		// TODO: Should probably be deprecated in 4.x
		const EditorData::CustomType *ctype = get_custom_type_by_path(base_scr->get_path());
		if (ctype && ctype->icon.is_valid()) {
			_script_icon_cache[in_script_path] = ctype->icon;
			return ctype->icon;
		}

		// Move to the base class.
		base_scr = base_scr->get_base_script();
	}

	// Check if the base type is an extension-defined type.
	Ref<Texture2D> ext_icon = extension_class_get_icon(class_name);
	if (ext_icon.is_valid()) {
		_script_icon_cache[in_script_path] = ext_icon;
		return ext_icon;
	}

	// If no icon found, cache it as null.
	_script_icon_cache[in_script_path] = Ref<Texture2D>();
	return Ref<Texture2D>();
}

void EditorData::clear_script_icon_cache() {
	_script_icon_cache.clear();
}

EditorData::EditorData() {
	undo_redo_manager = heap_new(EditorUndoRedoManager);
	script_class_load_icon_paths();
}

EditorData::~EditorData() {
	heap_delete(undo_redo_manager);
}

///////////////////////////////////////////////////////////////////////////////

void EditorSelection::_node_removed(Entity *in_node_arg) {
	RETURN_IF_NULL(in_node_arg);
	ObjectID nid = in_node_arg->get_instance_id();
	if (!selection.has(nid)) {
		return;
	}

	Object *meta = selection[nid];
	heap_delete(meta);
	selection.erase(nid);
	changed = true;
	node_list_changed = true;
}

void EditorSelection::add_entity(Entity *in_node_arg) {
	RETURN_IF_NULL(in_node_arg);
	RETURN_IF(!in_node_arg->is_inside_stage());
	ObjectID nid = in_node_arg->get_instance_id();
	if (selection.has(nid)) {
		return;
	}

	changed = true;
	node_list_changed = true;
	Object *meta = nullptr;
	for (Object *E : editor_plugins) {
		meta = E->call(CACHED_NAME("_get_editor_data"), in_node_arg);
		if (meta) {
			break;
		}
	}
	selection[nid] = meta;

	in_node_arg->connect(SCENE_NAME(stage_exiting), member_callable(this, &EditorSelection::_node_removed).bind(in_node_arg), CONNECT_ONE_SHOT);
}

void EditorSelection::remove_entity(Entity *in_node_arg) {
	RETURN_IF_NULL(in_node_arg);
	ObjectID nid = in_node_arg->get_instance_id();
	if (!selection.has(nid)) {
		return;
	}

	changed = true;
	node_list_changed = true;
	Object *meta = selection[nid];
	heap_delete(meta);
	selection.erase(nid);

	in_node_arg->disconnect(SCENE_NAME(stage_exiting), member_callable(this, &EditorSelection::_node_removed));
}

bool EditorSelection::is_selected(Entity *in_node_arg) const {
	if (!in_node_arg) {
		return false;
	}
	return selection.has(in_node_arg->get_instance_id());
}

void EditorSelection::register_members() {
	ClassRegistry::bind_method(D_METHOD("clear"), &EditorSelection::clear);
	ClassRegistry::bind_method(D_METHOD("add_entity", "node"), &EditorSelection::add_entity);
	ClassRegistry::bind_method(D_METHOD("remove_entity", "node"), &EditorSelection::remove_entity);
	ClassRegistry::bind_method(D_METHOD("get_selected_entities"), &EditorSelection::get_selected_entities);
	ClassRegistry::bind_method(D_METHOD("get_top_selected_entities"), &EditorSelection::get_top_selected_entities);
	ADD_SIGNAL(MethodInfo("selection_changed"));
}

void EditorSelection::add_editor_plugin(Object *in_object) {
	editor_plugins.push_back(in_object);
}

void EditorSelection::_update_node_list() {
	if (!node_list_changed) {
		return;
	}

	top_selected_node_list.clear();

	// If the selection does not have the parent of the selected node, then add the node to the node list.
	// However, if the parent is already selected, then adding this node is redundant as
	// it is included with the parent, so skip it.
	for (const KeyValue<ObjectID, Object *> &E : selection) {
		Entity *parent = ObjectRegistry::get_instance<Entity>(E.key);
		if (!parent) {
			continue;
		}
		parent = parent->get_parent();
		bool skip = false;
		while (parent) {
			if (selection.has(parent->get_instance_id())) {
				skip = true;
				break;
			}
			parent = parent->get_parent();
		}

		if (skip) {
			continue;
		}
		top_selected_node_list.push_back(E.key);
	}

	node_list_changed = false;
}

void EditorSelection::update(bool in_deferred) {
	_update_node_list();

	if (!changed) {
		return;
	}
	changed = false;
	if (in_deferred) {
		if (!emitted) {
			emitted = true;
			member_callable(this, &EditorSelection::_emit_change).call_deferred();
		}
	} else {
		_emit_change();
	}
}

void EditorSelection::_emit_change() {
	emit_signal(CACHED_NAME("selection_changed"));
	emitted = false;
}

TypedArray<Entity> EditorSelection::get_top_selected_entities() {
	TypedArray<Entity> ret;

	for (const ObjectID &nid : top_selected_node_list) {
		Entity *node = ObjectRegistry::get_instance<Entity>(nid);
		if (node) {
			ret.push_back(node);
		}
	}

	return ret;
}

TypedArray<Entity> EditorSelection::get_selected_entities() {
	TypedArray<Entity> ret;

	for (const KeyValue<ObjectID, Object *> &E : selection) {
		Entity *node = ObjectRegistry::get_instance<Entity>(E.key);
		if (node) {
			ret.push_back(node);
		}
	}

	return ret;
}

List<Entity *> EditorSelection::get_top_selected_node_list() {
	if (changed) {
		update();
	} else {
		_update_node_list();
	}
	List<Entity *> node_list;
	for (const ObjectID &nid : top_selected_node_list) {
		Entity *node = ObjectRegistry::get_instance<Entity>(nid);
		if (node) {
			node_list.push_back(node);
		}
	}
	return node_list;
}

List<Entity *> EditorSelection::get_full_selected_node_list() {
	List<Entity *> node_list;
	for (const KeyValue<ObjectID, Object *> &E : selection) {
		Entity *node = ObjectRegistry::get_instance<Entity>(E.key);
		if (node) {
			node_list.push_back(node);
		}
	}

	return node_list;
}

void EditorSelection::clear() {
	while (!selection.is_empty()) {
		Entity *node = ObjectRegistry::get_instance<Entity>(selection.begin()->key);
		if (node) {
			remove_entity(node);
		}
	}

	changed = true;
	node_list_changed = true;
}

EditorSelection::~EditorSelection() {
	clear();
}
