/**************************************************************************/
/*  editor_data.h                                                         */

#pragma once

#include "core/containers/list.h"
#include "scene/resources/texture.h"
#include "scene/stage/entity.h"

class ConfigFile;
class EditorPlugin;
class EditorUndoRedoManager;
class PopupMenu;
class Prefab;

/**
 * Stores the history of objects which have been selected for editing in the Editor & the Inspector.
 *
 * Used in the editor to set & access the currently edited object, as well as the history of objects which have been edited.
 */
class EditorSelectionHistory {
	// Stores the object & property (if relevant).
	struct _Object {
		Ref<RefCounted> ref;
		ObjectID object;
		String property;
		bool inspector_only = false;
	};

	// Represents the selection of an object for editing.
	struct HistoryElement {
		// The sub-resources of the parent object (first in the path) that have been edited.
		// For example, Entity2D -> nested resource -> nested resource, if edited each individually in their own inspector.
		Vector<_Object> path;
		// The current point in the path. This is always equal to the last item in the path - it is never decremented.
		int level = 0;
	};
	friend class EditorData;

	Vector<HistoryElement> history;
	int current_elem_idx; // The current history element being edited.

public:
	void cleanup_history();

	bool is_at_beginning() const;
	bool is_at_end() const;

	// Adds an object to the selection history. A property name can be passed if the target is a subresource of the given object.
	// If the object should not change the main screen plugin, it can be set as inspector only.
	void add_object(ObjectID in_object, const String &in_property = String(), bool in_inspector_only = false);
	void replace_object(ObjectID in_old_object, ObjectID in_new_object);

	int get_history_len();
	int get_history_pos();

	// Gets an object from the history. The most recent object would be the object with in_obj = get_history_len() - 1.
	ObjectID get_history_obj(int in_obj) const;

	bool next();
	bool previous();
	ObjectID get_current();
	bool is_current_inspector_only() const;

	// Gets the size of the path of the current history item.
	int get_path_size() const;
	// Gets the object of the current history item, if valid.
	ObjectID get_path_object(int in_index) const;
	// Gets the property of the current history item.
	String get_path_property(int in_index) const;

	void clear();

	EditorSelectionHistory();
};

class EditorSelection;

class EditorData {
public:
	struct CustomType {
		String name;
		Ref<Script> script;
		Ref<Texture2D> icon;
	};

	struct EditedScene {
		Entity *root = nullptr;
		Ref<Prefab> scene;
		String path;
		uint64_t file_modified_time = 0;
		Dictionary editor_states;
		List<Entity *> selection;
		Vector<EditorSelectionHistory::HistoryElement> history_stored;
		int history_current = 0;
		Dictionary custom_state;
		EntityPath live_edit_root;
		int history_id = 0;
		uint64_t last_checked_version = 0;
		uint64_t time_opened = 0;
	};

private:
	Vector<EditorPlugin *> editor_plugins;
	HashMap<StringName, EditorPlugin *> extension_editor_plugins;

	struct PropertyData {
		String name;
		Variant value;
	};
	HashMap<String, Vector<CustomType>> custom_types;

	List<PropertyData> clipboard;
	EditorUndoRedoManager *undo_redo_manager;
	Vector<Callable> undo_redo_callbacks;
	HashMap<StringName, Callable> move_element_functions;

	Vector<EditedScene> edited_scene;
	int current_edited_scene = -1;
	int last_created_scene = 1;

	bool _find_updated_instances(Entity *in_root, Entity *in_node_arg, HashSet<String> &checked_paths);

	HashMap<StringName, String> _script_class_icon_paths;
	HashMap<String, StringName> _script_class_file_to_path;
	HashMap<String, Ref<Texture2D>> _script_icon_cache;

	Ref<Texture2D> _load_script_icon(const String &in_path) const;

public:
	Vector<EditorPlugin *> get_handling_sub_editors(Object *in_object);
	EditorPlugin *get_editor_by_name(const String &in_name_arg);

	void copy_object_params(Object *in_object);
	void paste_object_params(Object *in_object);

	Dictionary get_editor_plugin_states() const;
	Dictionary get_scene_editor_states(int in_idx_arg) const;
	Dictionary get_scene_editor_states_with_selection(int in_idx_arg) const;
	void set_editor_plugin_states(const Dictionary &in_states);
	void get_editor_breakpoints(List<String> *in_breakpoints);
	void clear_editor_states();
	void save_editor_external_data();
	void apply_changes_in_editors();

	void add_editor_plugin(EditorPlugin *in_plugin);
	void remove_editor_plugin(EditorPlugin *in_plugin);

	int get_editor_plugin_count() const;
	EditorPlugin *get_editor_plugin(int in_idx_arg);

	void add_extension_editor_plugin(const StringName &in_class_name, EditorPlugin *in_plugin);
	void remove_extension_editor_plugin(const StringName &in_class_name);
	bool has_extension_editor_plugin(const StringName &in_class_name);
	EditorPlugin *get_extension_editor_plugin(const StringName &in_class_name);

	void add_undo_redo_inspector_hook_callback(Callable in_callable); // Callbacks should have this signature: void (Object* undo_redo, Object *modified_object, String property, Variant new_value)
	void remove_undo_redo_inspector_hook_callback(Callable in_callable);
	const Vector<Callable> get_undo_redo_inspector_hook_callback();

	void add_move_array_element_function(const StringName &in_class, Callable in_callable); // Function should have this signature: void (Object* undo_redo, Object *modified_object, String array_prefix, int element_index, int new_position)
	void remove_move_array_element_function(const StringName &in_class);
	Callable get_move_array_element_function(const StringName &in_class) const;

	void add_custom_type(const String &in_type_arg, const String &in_inherits, const Ref<Script> &in_script, const Ref<Texture2D> &in_icon);
	Variant instantiate_custom_type(const String &in_type_arg, const String &in_inherits);
	void remove_custom_type(const String &in_type_arg);
	const HashMap<String, Vector<CustomType>> &get_custom_types() const { return custom_types; }
	const CustomType *get_custom_type_by_name(const String &in_name_arg) const;
	const CustomType *get_custom_type_by_path(const String &in_path) const;
	bool is_type_recognized(const String &in_type_arg) const;

	void instantiate_object_properties(Object *in_object);

	int add_edited_scene(int in_at_pos);
	void remove_scene(int in_idx_arg);
	void set_scene_root(int in_idx_arg, Entity *in_root);
	void set_scene_resource(int in_idx_arg, const Ref<Prefab> &in_scene_arg);
	void set_edited_scene(int in_idx_arg);
	void set_edited_scene_root(Entity *in_root);
	int get_edited_scene() const;
	int get_edited_scene_from_path(const String &in_path) const;
	Entity *get_edited_scene_root(int in_idx_arg = -1);
	int get_edited_scene_count() const;
	Vector<EditedScene> get_edited_scenes() const;

	String get_scene_title(int in_idx_arg, bool in_always_strip_extension = false) const;
	String get_scene_path(int in_idx_arg) const;
	String get_scene_type(int in_idx_arg) const;
	void set_scene_path(int in_idx_arg, const String &in_path);
	Ref<Script> get_scene_root_script(int in_idx_arg) const;
	uint64_t get_scene_time_opened(int in_idx_arg) const;
	void set_scene_modified_time(int in_idx_arg, uint64_t in_time);
	uint64_t get_scene_modified_time(int in_idx_arg) const;
	void clear_edited_scenes();
	void set_edited_scene_live_edit_root(const EntityPath &in_root);
	EntityPath get_edited_scene_live_edit_root();
	bool check_and_update_scene(int in_idx_arg);
	bool reload_scene_from_memory(int in_idx_arg, bool in_mark_unsaved);
	void move_scene_to_index(int in_idx_arg, int in_to_idx);
	void move_edited_scene_to_index(int in_idx_arg);

	bool call_build();

	void set_scene_as_saved(int in_idx_arg);
	bool is_scene_changed(int in_idx_arg);

	int get_scene_history_id_from_path(const String &in_path) const;
	int get_current_edited_scene_history_id() const;
	int get_scene_history_id(int in_idx_arg) const;

	void set_plugin_window_layout(Ref<ConfigFile> in_layout);
	void get_plugin_window_layout(Ref<ConfigFile> in_layout);

	void save_edited_scene_state(EditorSelection *in_selection, EditorSelectionHistory *in_history_arg, const Dictionary &in_custom);
	Dictionary restore_edited_scene_state(EditorSelection *in_selection, EditorSelectionHistory *in_history_arg);
	void notify_edited_scene_changed();
	void notify_resource_saved(const Ref<Resource> &in_resource);
	void notify_scene_saved(const String &in_path);
	void load_editor_plugin_states_from_config(const Ref<ConfigFile> &in_config_file, int in_idx_arg);

	bool script_class_is_parent(const String &in_class, const String &in_inherits);
	Variant script_class_instance(const String &in_class);

	Ref<Script> script_class_load_script(const String &in_class) const;

	StringName script_class_get_name(const String &in_path) const;
	void script_class_set_name(const String &in_path, const StringName &in_class);

	String script_class_get_icon_path(const String &in_class, bool *out_valid = nullptr) const;
	void script_class_set_icon_path(const String &in_class, const String &in_icon_path);
	void script_class_clear_icon_paths() { _script_class_icon_paths.clear(); }
	void script_class_save_global_classes();
	void script_class_load_icon_paths();

	Ref<Texture2D> extension_class_get_icon(const String &in_class) const;

	Ref<Texture2D> get_script_icon(const String &in_script_path);
	void clear_script_icon_cache();

	EditorData();
	~EditorData();
};

/**
 * Stores and provides access to the nodes currently selected in the editor.
 *
 * This provides a central location for storing "selected" nodes, as a selection can be triggered from multiple places,
 * such as the StageDock or a main screen editor plugin (e.g. CanvasItemEditor).
 */
class EditorSelection : public Object {
	ORBLIT_CLASS(EditorSelection, Object);

	// Contains the selected nodes and corresponding metadata.
	// Metadata objects come from calling _get_editor_data on the editor_plugins, passing the selected node.
	HashMap<ObjectID, Object *> selection;

	// Tracks whether the selection change signal has been emitted.
	// Prevents multiple signals being called in one frame.
	bool emitted = false;

	bool changed = false;
	bool node_list_changed = false;

	void _node_removed(Entity *in_node_arg);

	// Editor plugins which are related to selection.
	List<Object *> editor_plugins;
	LocalVector<ObjectID> top_selected_node_list;

	void _update_node_list();
	void _emit_change();

protected:
	static void register_members();

public:
	void add_entity(Entity *in_node_arg);
	void remove_entity(Entity *in_node_arg);
	bool is_selected(Entity *in_node_arg) const;

	template <typename T>
	T *get_node_editor_data(Entity *in_node_arg) {
		if (!in_node_arg) {
			return nullptr;
		}
		ObjectID nid = in_node_arg->get_instance_id();
		if (!selection.has(nid)) {
			return nullptr;
		}
		return Object::cast_to<T>(selection[nid]);
	}

	// Adds an editor plugin which can provide metadata for selected nodes.
	void add_editor_plugin(Object *in_object);

	void update(bool in_deferred = true);
	void clear();

	// Returns only the top-level selected nodes (i.e. excludes any selected node whose parent is also selected).
	// The first top-level node selected by the user is at the front of the list (i.e. not sorted in scene tree order).
	List<Entity *> get_top_selected_node_list();
	// Same as get_top_selected_node_list() but returns a TypedArray for binding to scripts.
	TypedArray<Entity> get_top_selected_entities();
	// Returns all selected nodes (list version of "get_selected_entities").
	// The first node selected by the user is at the front of the list (i.e. not sorted in scene tree order).
	List<Entity *> get_full_selected_node_list();
	// Same as get_full_selected_node_list() but returns a TypedArray for binding to scripts.
	TypedArray<Entity> get_selected_entities();
	// Returns the map of all selected nodes and their metadata.
	HashMap<ObjectID, Object *> &get_selection() { return selection; }

	~EditorSelection();
};
