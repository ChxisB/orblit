/**************************************************************************/
/*  scene_debugger.h                                                      */

#pragma once

#include "core/object/ref_counted.h"
#include "core/string/ustring.h"

class Array;
class InputEvent;
class Entity;
class Shortcut;

class SceneDebugger {
private:
	inline static SceneDebugger *singleton = nullptr;

	SceneDebugger();

public:
	static void initialize();
	static void deinitialize();

	~SceneDebugger();

#ifdef DEBUG_ENABLED
private:
	static void _handle_input(const Ref<InputEvent> &in_event, const Ref<Shortcut> &in_shortcut);
	static void _handle_embed_input(const Ref<InputEvent> &in_event, const Dictionary &in_settings);
	static void _on_window_size_changed();
	static void _on_output_max_linear_value_changed(float output_max_linear_value);

	static void _save_node(ObjectID id, const String &in_path);
	static void _set_node_owner_recursive(Entity *in_node_arg, Entity *in_owner);
	static void _set_object_property(ObjectID in_id_arg, const String &in_property, const Variant &in_value, const String &in_field = "");
	static void _send_object_ids(const Vector<ObjectID> &in_ids, bool in_update_selection);
	static void _next_frame();

	/// Message handler function for parse_message.
	typedef Error (*ParseMessageFunc)(const Array &in_args);
	static HashMap<String, ParseMessageFunc> message_handlers;
	static void _init_message_handlers();

	static Error _msg_setup_scene(const Array &in_args);
	static Error _msg_setup_game_view(const Array &in_args);
	static Error _msg_setup_embedded_shortcuts(const Array &in_args);
	static Error _msg_request_scene_tree(const Array &in_args);
	static Error _msg_save_node(const Array &in_args);
	static Error _msg_inspect_objects(const Array &in_args);
	static Error _msg_change_canvas_item_states(const Array &in_args);
	static Error _msg_clear_selection(const Array &in_args);
	static Error _msg_suspend_changed(const Array &in_args);
	static Error _msg_next_frame(const Array &in_args);
	static Error _msg_speed_changed(const Array &in_args);
	static Error _msg_debug_mute_audio(const Array &in_args);
	static Error _msg_window_request_size(const Array &in_args);
	static Error _msg_hdr_output_request_state(const Array &in_args);
	static Error _msg_hdr_output_toggle_requested(const Array &in_args);
	static Error _msg_set_debug_collisions(const Array &in_args);
	static Error _msg_override_cameras(const Array &in_args);
	static Error _msg_set_object_property(const Array &in_args);
	static Error _msg_set_object_property_field(const Array &in_args);
	static Error _msg_reload_cached_files(const Array &in_args);
	static Error _msg_live_set_root(const Array &in_args);
	static Error _msg_live_node_path(const Array &in_args);
	static Error _msg_live_res_path(const Array &in_args);
	static Error _msg_live_node_prop_res(const Array &in_args);
	static Error _msg_live_node_prop(const Array &in_args);
	static Error _msg_live_res_prop_res(const Array &in_args);
	static Error _msg_live_res_prop(const Array &in_args);
	static Error _msg_live_node_call(const Array &in_args);
	static Error _msg_live_res_call(const Array &in_args);
	static Error _msg_live_create_node(const Array &in_args);
	static Error _msg_live_instantiate_node(const Array &in_args);
	static Error _msg_live_remove_node(const Array &in_args);
	static Error _msg_live_remove_and_keep_node(const Array &in_args);
	static Error _msg_live_restore_node(const Array &in_args);
	static Error _msg_live_duplicate_node(const Array &in_args);
	static Error _msg_live_reparent_node(const Array &in_args);
	static Error _msg_runtime_node_select_setup(const Array &in_args);
	static Error _msg_runtime_node_select_set_node_type(const Array &in_args);
	static Error _msg_runtime_node_select_set_ci_tool(const Array &in_args);
#ifdef TOOLS_ENABLED
	static Error _msg_runtime_node_select_set_ci_local_space(const Array &in_args);
#endif // TOOLS_ENABLED
	static Error _msg_runtime_node_select_set_n3d_tool(const Array &in_args);
	static Error _msg_runtime_node_select_set_selection_visible(const Array &in_args);
	static Error _msg_runtime_node_select_set_avoid_locked(const Array &in_args);
	static Error _msg_runtime_node_select_set_prefer_group(const Array &in_args);
	static Error _msg_rq_screenshot(const Array &in_args);
	static Error _msg_assistant(const Array &in_args);
	static Error _msg_report_window_focused(const Array &in_args);

#ifndef PLANAR_DISABLED
	static Error _msg_runtime_node_select_reset_camera_2d(const Array &in_args);
	static Error _msg_transform_camera_2d(const Array &in_args);
#endif // PLANAR_DISABLED
#ifndef SPATIAL_DISABLED
	static Error _msg_runtime_node_select_reset_camera_3d(const Array &in_args);
	static Error _msg_transform_camera_3d(const Array &in_args);
#endif // SPATIAL_DISABLED

public:
	static Error parse_message(void *in_user, const String &in_msg_arg, const Array &in_args, bool &out_captured);
	static void add_to_cache(const String &in_filename, Entity *in_node_arg);
	static void remove_from_cache(const String &in_filename, Entity *in_node_arg);
	static void reload_cached_files(const PackedStringArray &in_files_arg);
#endif
};

#ifdef DEBUG_ENABLED
class LiveEditor {
private:
	friend class SceneDebugger;
	HashMap<int, EntityPath> live_edit_node_path_cache;
	HashMap<int, String> live_edit_resource_cache;

	EntityPath live_edit_root;
	String live_edit_scene;

	HashMap<String, HashSet<Entity *>> live_scene_edit_cache;
	HashMap<Entity *, HashMap<ObjectID, Entity *>> live_edit_remove_list;

	void _send_tree();

	void _node_path_func(const EntityPath &in_path, int in_id_arg);
	void _res_path_func(const String &in_path, int in_id_arg);

	void _node_set_func(int in_id_arg, const StringName &in_prop, const Variant &in_value);
	void _node_set_res_func(int in_id_arg, const StringName &in_prop, const String &in_value);
	void _node_call_func(int in_id_arg, const StringName &in_method, const Variant **in_args, int in_argcount);
	void _res_set_func(int in_id_arg, const StringName &in_prop, const Variant &in_value);
	void _res_set_res_func(int in_id_arg, const StringName &in_prop, const String &in_value);
	void _res_call_func(int in_id_arg, const StringName &in_method, const Variant **in_args, int in_argcount);
	void _root_func(const EntityPath &in_scene_path, const String &in_scene_from);

	void _create_node_func(const EntityPath &in_parent, const String &in_type_arg, const String &in_name_arg);
	void _instance_node_func(const EntityPath &in_parent, const String &in_path, const String &in_name_arg);
	void _remove_node_func(const EntityPath &in_at);
	void _remove_and_keep_node_func(const EntityPath &in_at, ObjectID in_keep_id);
	void _restore_node_func(ObjectID in_id_arg, const EntityPath &in_at, int in_at_pos);
	void _duplicate_node_func(const EntityPath &in_at, const String &in_new_name);
	void _reparent_node_func(const EntityPath &in_at, const EntityPath &in_new_place, const String &in_new_name, int in_at_pos);

	LiveEditor() {
		singleton = this;
		live_edit_root = EntityPath("/root");
	}

	inline static LiveEditor *singleton = nullptr;

public:
	static LiveEditor *get_singleton();
};
#endif // DEBUG_ENABLED
