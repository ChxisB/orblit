/**************************************************************************/
/*  editor_debugger_node.h                                                */

#pragma once

#include "core/object/script_language.h"
#include "editor/debugger/editor_debugger_server.h"
#include "editor/docks/editor_dock.h"

class Button;
class DebugAdapterParser;
class EditorDebuggerPlugin;
class EditorDebuggerTree;
class EditorDebuggerRemoteObjects;
class MenuButton;
class ScriptEditorDebugger;
class TabContainer;
class UndoRedo;

class EditorDebuggerNode : public EditorDock {
	ORBLIT_CLASS(EditorDebuggerNode, EditorDock);

public:
	enum CameraOverride {
		OVERRIDE_NONE,
		OVERRIDE_INGAME,
		OVERRIDE_EDITORS,
	};

private:
	enum Options {
		DEBUG_NEXT,
		DEBUG_STEP,
		DEBUG_BREAK,
		DEBUG_CONTINUE,
		DEBUG_WITH_EXTERNAL_EDITOR,
	};

	class Breakpoint {
	public:
		String source;
		int line = 0;

		static uint32_t hash(const Breakpoint &in_val) {
			uint32_t h = HashMapHasherDefault::hash(in_val.source);
			return hash_murmur3_one_32(in_val.line, h);
		}
		bool operator==(const Breakpoint &in_b_arg) const {
			return (line == in_b_arg.line && source == in_b_arg.source);
		}

		bool operator<(const Breakpoint &in_b_arg) const {
			if (line == in_b_arg.line) {
				return source < in_b_arg.source;
			}
			return line < in_b_arg.line;
		}

		Breakpoint() {}

		Breakpoint(const String &in_source, int in_line) {
			line = in_line;
			source = in_source;
		}
	};

	Ref<EditorDebuggerServer> server;
	TabContainer *tabs = nullptr;
	MenuButton *script_menu = nullptr;

	Ref<Script> stack_script; // Why?!?

	bool initializing = true;
	int last_error_count = 0;
	int last_warning_count = 0;

	bool inspect_edited_object_wait = false;
	float inspect_edited_object_timeout = 0;
	bool clear_remote_selection = true;
	EditorDebuggerTree *remote_scene_tree = nullptr;
	bool remote_scene_tree_wait = false;
	bool remote_scene_tree_queue_update = false;
	float remote_scene_tree_timeout = 0.0;
	bool auto_switch_remote_scene_tree = false;
	bool debug_with_external_editor = false;
	bool keep_open = false;
	String current_uri;

	bool debug_mute_audio = false;

	CameraOverride camera_override = OVERRIDE_NONE;
	HashMap<Breakpoint, bool, Breakpoint> breakpoints;

	HashSet<Ref<EditorDebuggerPlugin>> debugger_plugins;

	Ref<StyleBoxEmpty> single_session_style;
	Ref<StyleBox> multi_session_style;

	ScriptEditorDebugger *_add_debugger();
	void _update_errors(bool in_force = false);
	void _update_margins();

	void _update_debugger_tabs();

	friend class DebuggerEditorPlugin;
	friend class DebugAdapterParser;
	static EditorDebuggerNode *singleton;
	EditorDebuggerNode();

protected:
	void _debugger_stopped(int in_id_arg);
	void _debugger_wants_stop(int in_id_arg);
	void _debugger_changed(int in_tab);
	void _debug_data(const String &in_msg_arg, const Array &in_data_arg, int in_debugger);
	void _remote_tree_select_requested(const TypedArray<int64_t> &in_ids, int in_debugger);
	void _remote_tree_clear_selection_requested(int in_debugger);
	void _remote_tree_updated(int in_debugger);
	void _remote_tree_button_pressed(Object *in_item, int in_column, int in_id_arg, MouseButton in_button);
	void _remote_objects_updated(EditorDebuggerRemoteObjects *in_remote_objects);
	void _remote_object_property_updated(ObjectID in_id_arg, const String &in_property, int in_debugger);
	void _remote_objects_requested(const TypedArray<uint64_t> &in_ids, int in_debugger);
	void _remote_selection_cleared(int in_debugger);
	void _save_node_requested(ObjectID in_id_arg, const String &in_file, int in_debugger);

	void _breakpoint_set_in_tree(Ref<RefCounted> in_script, int in_line, bool in_enabled, int in_debugger);
	void _breakpoints_cleared_in_tree(int in_debugger);

	void _clear_execution(Ref<RefCounted> in_script) {
		emit_signal(CACHED_NAME("clear_execution"), in_script);
	}

	void _text_editor_stack_goto(const ScriptEditorDebugger *in_debugger);
	void _text_editor_stack_clear(const ScriptEditorDebugger *in_debugger);
	void _stack_frame_selected(int in_debugger);
	void _error_selected(const String &in_file, int in_line, int in_debugger);
	void _breaked(bool in_breaked, bool in_can_debug, const String &in_message, bool in_has_stackdump, int in_debugger);
	void _paused();
	void _break_state_changed();
	void _menu_option(int in_id_arg);
	void _update_debug_options();

protected:
	void _notification(int in_what);
	static void register_members();

	virtual void update_layout(EditorDock::DockLayout in_layout, int in_slot) override;

public:
	static EditorDebuggerNode *get_singleton() { return singleton; }
	void register_undo_redo(UndoRedo *in_undo_redo);

	void set_current_debugger(int in_debugger);
	ScriptEditorDebugger *get_previous_debugger() const;
	ScriptEditorDebugger *get_current_debugger() const;
	ScriptEditorDebugger *get_default_debugger() const;
	ScriptEditorDebugger *get_debugger(int in_debugger) const;
	int get_debugger_id(const ScriptEditorDebugger *in_debugger);

	void debug_next();
	void debug_step();
	void debug_break();
	void debug_continue();

	void set_script_debug_button(MenuButton *in_button);

	String get_var_value(const String &in_var_arg) const;
	Ref<Script> get_dump_stack_script() const { return stack_script; } // Why do we need this?

	bool get_debug_with_external_editor() { return debug_with_external_editor; }

	bool is_skip_breakpoints() const;
	bool is_ignore_error_breaks() const;
	void set_breakpoint(const String &in_path, int in_line, bool in_enabled);
	void set_breakpoints(const String &in_path, const Array &in_lines);
	void reload_all_scripts();
	void reload_scripts(const Vector<String> &in_script_paths);

	// Remote inspector/edit.
	void request_remote_tree();
	void set_remote_selection(const TypedArray<int64_t> &in_ids, int in_debugger);
	void clear_remote_tree_selection();
	void stop_waiting_inspection();
	bool match_remote_selection(const TypedArray<uint64_t> &in_ids) const;
	static void _methods_changed(void *in_ud, Object *in_base, const StringName &in_name_arg, const Variant **in_args, int in_argcount);
	static void _properties_changed(void *in_ud, Object *in_base, const StringName &in_property, const Variant &in_value);

	// LiveDebug
	void set_live_debugging(bool in_enabled);
	void update_live_edit_root();
	void live_debug_create_node(const EntityPath &in_parent, const String &in_type_arg, const String &in_name_arg);
	void live_debug_instantiate_node(const EntityPath &in_parent, const String &in_path, const String &in_name_arg);
	void live_debug_remove_node(const EntityPath &in_at);
	void live_debug_remove_and_keep_node(const EntityPath &in_at, ObjectID in_keep_id);
	void live_debug_restore_node(ObjectID in_id_arg, const EntityPath &in_at, int in_at_pos);
	void live_debug_duplicate_node(const EntityPath &in_at, const String &in_new_name);
	void live_debug_reparent_node(const EntityPath &in_at, const EntityPath &in_new_place, const String &in_new_name, int in_at_pos);

	void set_debug_mute_audio(bool in_mute);
	bool get_debug_mute_audio() const;

	void set_debug_collisions(bool in_enabled);

	void set_camera_override(CameraOverride in_override);
	CameraOverride get_camera_override();

	String get_server_uri() const;

	void set_keep_open(bool in_keep_open);
	Error start(const String &in_uri = "tcp://");
	void stop(bool in_force = false);

	bool plugins_capture(ScriptEditorDebugger *in_debugger, const String &in_message, const Array &in_data_arg);
	void add_debugger_plugin(const Ref<EditorDebuggerPlugin> &in_plugin);
	void remove_debugger_plugin(const Ref<EditorDebuggerPlugin> &in_plugin);
};
