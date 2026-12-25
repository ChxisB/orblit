/**************************************************************************/
/*  script_editor_debugger.h                                              */

#pragma once

#include "core/object/script_language.h"
#include "core/os/process_id.h"
#include "editor/debugger/editor_debugger_inspector.h"
#include "editor/debugger/editor_debugger_node.h"
#include "scene/ui/margin_container.h"

class Button;
class Tree;
class LineEdit;
class TabContainer;
class RichTextLabel;
class TextureButton;
class AcceptDialog;
class TreeItem;
class HSplitContainer;
class ItemList;
class EditorProfiler;
class EditorFileDialog;
class EditorVisualProfiler;
class EditorPerformanceProfiler;
class SceneDebuggerTree;
class EditorDebuggerPlugin;
class DebugAdapterProtocol;
class DebugAdapterParser;
class EditorExpressionEvaluator;

class ScriptEditorDebugger : public MarginContainer {
	ORBLIT_CLASS(ScriptEditorDebugger, MarginContainer);

	friend class EditorDebuggerNode;
	friend class DebugAdapterProtocol;
	friend class DebugAdapterParser;

private:
	enum MessageType {
		MESSAGE_ERROR,
		MESSAGE_WARNING,
		MESSAGE_SUCCESS,
	};

	enum ProfilerType {
		PROFILER_VISUAL,
		PROFILER_SCRIPTS_SYSTEMS
	};

	enum Actions {
		ACTION_COPY_ERROR,
		ACTION_OPEN_SOURCE,
		ACTION_DELETE_BREAKPOINT,
		ACTION_DELETE_BREAKPOINTS_IN_FILE,
		ACTION_DELETE_ALL_BREAKPOINTS,
	};

	enum VMemMenu {
		VMEM_MENU_SHOW_IN_FILESYSTEM,
		VMEM_MENU_SHOW_IN_EXPLORER,
		VMEM_MENU_OWNERS,
	};

	LineEdit *clicked_ctrl = nullptr;
	LineEdit *clicked_ctrl_type = nullptr;
	LineEdit *live_edit_root = nullptr;
	Button *le_set = nullptr;
	Button *le_clear = nullptr;
	Button *export_csv = nullptr;

	VBoxContainer *errors_tab = nullptr;
	Tree *error_tree = nullptr;
	Button *expand_all_button = nullptr;
	Button *collapse_all_button = nullptr;
	Button *clear_button = nullptr;
	PopupMenu *item_menu = nullptr;

	Tree *breakpoints_tree = nullptr;
	PopupMenu *breakpoints_menu = nullptr;

	EditorFileDialog *file_dialog = nullptr;
	enum FileDialogPurpose {
		SAVE_MONITORS_CSV,
		SAVE_VRAM_CSV,
	};
	FileDialogPurpose file_dialog_purpose = SAVE_MONITORS_CSV;

	int error_count = 0;
	int warning_count = 0;

	bool skip_breakpoints_value = false;
	bool ignore_error_breaks_value = false;
	Ref<Script> stack_script;

	TabContainer *tabs = nullptr;

	RichTextLabel *reason = nullptr;

	Button *skip_breakpoints = nullptr;
	Button *ignore_error_breaks = nullptr;
	Button *copy = nullptr;
	Button *step = nullptr;
	Button *next = nullptr;
	Button *out = nullptr;
	Button *dobreak = nullptr;
	Button *docontinue = nullptr;
	// Reference to "Remote" tab in scene tree. Needed by _live_edit_set and buttons state.
	// Each debugger should have it's tree in the future I guess.
	const Tree *editor_remote_tree = nullptr;

	HashMap<int, String> profiler_signature;

	MarginContainer *vmem_mc = nullptr;
	Tree *vmem_tree = nullptr;
	Button *vmem_refresh = nullptr;
	Button *vmem_export = nullptr;
	LineEdit *vmem_total = nullptr;
	TextureRect *vmem_notice_icon = nullptr;
	PopupMenu *vmem_item_menu = nullptr;

	Tree *stack_dump = nullptr;
	LineEdit *search = nullptr;
	OptionButton *threads = nullptr;
	EditorDebuggerInspector *inspector = nullptr;
	SceneDebuggerTree *scene_tree = nullptr;

	Ref<RemoteDebuggerPeer> peer;

	HashMap<EntityPath, int> node_path_cache;
	int last_path_id = 0;
	HashMap<String, int> res_path_cache;

	EditorProfiler *profiler = nullptr;
	EditorVisualProfiler *visual_profiler = nullptr;
	EditorPerformanceProfiler *performance_profiler = nullptr;
	EditorExpressionEvaluator *expression_evaluator = nullptr;

	ProcessID remote_pid = 0;
	bool move_to_foreground = true;
	bool can_request_idle_draw = false;

	bool live_debug = true;

	uint64_t debugging_thread_id = Thread::UNASSIGNED_ID;

	struct ThreadDebugged {
		String name;
		String error;
		bool can_debug = false;
		bool has_stackdump = false;
		uint32_t debug_order = 0;
		uint64_t thread_id = Thread::UNASSIGNED_ID; // for order
	};

	struct ThreadSort {
		bool operator()(const ThreadDebugged *a, const ThreadDebugged *b) const {
			return a->debug_order < b->debug_order;
		}
	};

	HashMap<uint64_t, ThreadDebugged> threads_debugged;
	bool thread_list_updating = false;

	void _select_thread(int in_index);

	bool debug_mute_audio = false;
	bool audio_muted_on_break = false;
	void _mute_audio_on_break(bool in_mute);
	void _send_debug_mute_audio_msg(bool in_mute);

	EditorDebuggerNode::CameraOverride camera_override = EditorDebuggerNode::OVERRIDE_NONE;

	void _stack_dump_frame_selected();

	void _file_selected(const String &in_file);

	/// Message handler function for _parse_message.
	typedef void (ScriptEditorDebugger::*ParseMessageFunc)(uint64_t in_thread_id, const Array &in_data_arg);
	static HashMap<String, ParseMessageFunc> parse_message_handlers;
	static void _init_parse_message_handlers();

	void _msg_debug_enter(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_debug_exit(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_set_pid(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_scene_click_ctrl(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_scene_scene_tree(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_scene_inspect_objects(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_scene_debug_mute_audio(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_servers_memory_usage(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_servers_drawn(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_stack_dump(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_stack_frame_vars(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_stack_frame_var(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_output(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_performance_profile_frame(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_visual_hardware_info(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_visual_profile_frame(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_error(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_servers_function_signature(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_servers_profile_common(const Array &in_data_arg, const bool in_final);
	void _msg_servers_profile_frame(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_servers_profile_total(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_request_quit(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_remote_objects_selected(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_remote_nothing_selected(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_remote_selection_invalidated(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_remote_undo_redo_action(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_performance_profile_names(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_filesystem_update_file(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_evaluation_return(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_window_title(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_editor_shortcut_pressed(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_assistant_reply(uint64_t in_thread_id, const Array &in_data_arg);

	int assistant_question = 0;
	int assistant_answered = 0;
	Dictionary assistant_answer;

	void _parse_message(const String &in_msg_arg, uint64_t in_thread_id, const Array &in_data_arg);
	void _set_reason_text(const String &in_reason, MessageType in_type_arg);
	void _update_reason_content_height();
	void _update_buttons_state();
	void _remote_object_selected(ObjectID in_object);
	void _remote_objects_edited(const String &in_prop, const TypedDictionary<uint64_t, Variant> &in_values_arg, const String &in_field);
	void _remote_object_property_updated(ObjectID in_id_arg, const String &in_property);

	void _video_mem_request();
	void _video_mem_export();

	void _resources_reimported(const PackedStringArray &in_resources);

	int _get_node_path_cache(const EntityPath &in_path);

	int _get_res_path_cache(const String &in_path);

	void _live_edit_set();
	void _live_edit_clear();

	void _method_changed(Object *in_base, const StringName &in_name_arg, const Variant **in_args, int in_argcount);
	void _property_changed(Object *in_base, const StringName &in_property, const Variant &in_value);

	void _error_activated();
	void _error_selected();

	void _expand_errors_list();
	void _collapse_errors_list();

	void _vmem_item_activated();
	void _vmem_tree_rmb_selected(const Vector2 &in_pos_arg, MouseButton in_button);
	void _vmem_item_menu_id_pressed(int in_option);

	void _profiler_activate(bool in_enable, int in_profiler);
	void _profiler_seeked();

	void _clear_errors_list();

	void _breakpoints_item_rmb_selected(const Vector2 &in_pos_arg, MouseButton in_button);
	void _error_tree_item_rmb_selected(const Vector2 &in_pos_arg, MouseButton in_button);
	void _item_menu_id_pressed(int in_option);
	void _tab_changed(int in_tab);

	void _put_msg(const String &in_message, const Array &in_data_arg, uint64_t in_thread_id = Thread::MAIN_ID);
	void _export_csv();

	void _clear_execution();
	void _stop_and_notify();

	void _set_breakpoint(const String &in_path, const int &in_line, const bool &in_enabled);
	void _clear_breakpoints();

	void _breakpoint_tree_clicked();

	String _format_frame_text(const ScriptLanguage::StackInfo *info);

	void _thread_debug_enter(uint64_t in_thread_id);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void request_remote_objects(const TypedArray<uint64_t> &in_obj_ids, bool in_update_selection = true);
	void update_remote_object(ObjectID in_obj_id, const String &in_prop, const Variant &in_value, const String &in_field = "");
	void change_canvas_item_objects(const Dictionary &in_states);

	void clear_inspector(bool in_send_msg = true);

	// Needed by _live_edit_set, buttons state.
	void set_editor_remote_tree(const Tree *in_tree_arg) { editor_remote_tree = in_tree_arg; }

	void request_remote_tree();
	const SceneDebuggerTree *get_remote_tree();

	void request_remote_evaluate(const String &in_expression, int in_stack_frame);

	void start(Ref<RemoteDebuggerPeer> in_peer);
	void stop();

	void debug_skip_breakpoints();
	void debug_ignore_error_breaks();
	void debug_copy();

	void debug_out();
	void debug_next();
	void debug_step();
	void debug_break();
	void debug_continue();
	bool is_breaked() const { return threads_debugged.size() > 0; }
	bool is_debuggable() const { return threads_debugged.size() > 0 && threads_debugged[debugging_thread_id].can_debug; }
	bool is_session_active() { return peer.is_valid() && peer->is_peer_connected(); }
	int get_remote_pid() const { return remote_pid; }

	bool is_move_to_foreground() const;
	void set_move_to_foreground(const bool &in_move_to_foreground);

	int get_error_count() const { return error_count; }
	int get_warning_count() const { return warning_count; }
	// The newest errors and warnings of the game, oldest first, for the assistant tools.
	[[nodiscard]] Array list_errors(int in_limit) const;
	String get_stack_script_file() const;
	int get_stack_script_line() const;
	int get_stack_script_frame() const;

	bool request_stack_dump(const int &in_frame_arg);

	void update_tabs();
	void add_style();
	void clear_style();
	String get_var_value(const String &in_var_arg) const;

	void save_node(ObjectID in_id_arg, const String &in_file);
	void set_live_debugging(bool in_enable);

	void live_debug_create_node(const EntityPath &in_parent, const String &in_type_arg, const String &in_name_arg);
	void live_debug_instantiate_node(const EntityPath &in_parent, const String &in_path, const String &in_name_arg);
	void live_debug_remove_node(const EntityPath &in_at);
	void live_debug_remove_and_keep_node(const EntityPath &in_at, ObjectID in_keep_id);
	void live_debug_restore_node(ObjectID in_id_arg, const EntityPath &in_at, int in_at_pos);
	void live_debug_duplicate_node(const EntityPath &in_at, const String &in_new_name);
	void live_debug_reparent_node(const EntityPath &in_at, const EntityPath &in_new_place, const String &in_new_name, int in_at_pos);

	bool get_debug_mute_audio() const;
	void set_debug_mute_audio(bool in_mute);

	void set_debug_collisions(bool in_enable);

	EditorDebuggerNode::CameraOverride get_camera_override() const;
	void set_camera_override(EditorDebuggerNode::CameraOverride in_override);

	void set_breakpoint(const String &in_path, int in_line, bool in_enabled);

	void update_live_edit_root();

	void reload_all_scripts();
	void reload_scripts(const Vector<String> &in_script_paths);

	bool is_skip_breakpoints() const;
	bool is_ignore_error_breaks() const;

	virtual Size2 get_minimum_size() const override;

	void add_debugger_tab(Control *in_control);
	void remove_debugger_tab(Control *in_control);
	int get_current_debugger_tab() const;
	void switch_to_debugger(int in_debugger_tab_idx);

	void send_message(const String &in_message, const Array &in_args);
	// Puts a question from the assistant tools to the running game and waits for it.
	// Answers an empty Dictionary when no game is connected or none answers in time.
	[[nodiscard]] Dictionary ask_game(const String &in_kind, const Array &in_args, int in_limit_ms);
	void toggle_profiler(const String &in_profiler, bool in_enable, const Array &in_data_arg);

	void update_layout(EditorDock::DockLayout in_layout, int in_slot);

	ScriptEditorDebugger();
	~ScriptEditorDebugger();
};
