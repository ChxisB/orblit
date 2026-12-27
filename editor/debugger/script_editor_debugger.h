/**************************************************************************/
/*  script_editor_debugger.h                                              */

#pragma once

#include "core/debugger/debugger_marshalls.h"
#include "core/io/file_access.h"
#include "core/object/script_language.h"
#include "core/os/process_id.h"
#include "editor/debugger/editor_debugger_inspector.h"
#include "editor/debugger/editor_debugger_node.h"
#include "scene/ui/margin_container.h"

class Button;
class EditorDebuggerSpeed;
class EditorEmptyState;
class EditorExpressionEvaluator;
class EditorFileDialog;
class EditorPerformanceProfiler;
class EditorProfiler;
class EditorMoreButton;
class EditorSegments;
class EditorVisualProfiler;
class Label;
class LineEdit;
class OptionButton;
class PopupMenu;
class RichTextLabel;
class SceneDebuggerTree;
class TabContainer;
class TextureRect;
class Tree;
class TreeItem;
class VBoxContainer;

// One debug session with a running game, and the Debugger panel that shows it.
// The members are grouped by the .cpp file that defines them.
class ScriptEditorDebugger : public MarginContainer {
	ORBLIT_CLASS(ScriptEditorDebugger, MarginContainer);

	friend class EditorDebuggerNode;
	friend class DebugAdapterProtocol;
	friend class DebugAdapterParser;

private:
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

	enum FileDialogPurpose {
		SAVE_MONITORS_CSV,
		SAVE_VRAM_CSV,
	};

	// The Step through page. It shows the idle state until the game pauses.
	struct StackTab {
		EditorEmptyState *idle = nullptr;
		Button *play = nullptr;
		Control *paused = nullptr;
		Label *title = nullptr;
		Label *place = nullptr;
		Button *stop = nullptr;
		Control *thread_row = nullptr;
		Control *stop_places = nullptr;
		Button *stop_places_toggle = nullptr;
		RichTextLabel *reason = nullptr;
		Button *copy = nullptr;
		Button *step = nullptr;
		Button *next = nullptr;
		Button *out = nullptr;
		Button *dobreak = nullptr;
		Button *docontinue = nullptr;
		OptionButton *threads = nullptr;
		Tree *frames = nullptr;
		LineEdit *filter = nullptr;
		Tree *breakpoints = nullptr;
		PopupMenu *breakpoints_menu = nullptr;
	};

	struct ErrorsTab {
		VBoxContainer *page = nullptr;
		Tree *tree = nullptr;
		Button *expand_all = nullptr;
		Button *collapse_all = nullptr;
		Button *clear = nullptr;
		PopupMenu *menu = nullptr;
		int error_count = 0;
		int warning_count = 0;
	};

	struct MemoryTab {
		MarginContainer *frame = nullptr;
		Tree *tree = nullptr;
		Button *refresh = nullptr;
		Button *save = nullptr;
		LineEdit *total = nullptr;
		TextureRect *notice = nullptr;
		PopupMenu *menu = nullptr;
	};

	struct MiscTab {
		LineEdit *clicked_control = nullptr;
		LineEdit *clicked_control_type = nullptr;
		LineEdit *live_root = nullptr;
		Button *set_root = nullptr;
		Button *clear_root = nullptr;
	};

	struct ThreadDebugged {
		String name;
		String error;
		bool can_debug = false;
		bool has_stackdump = false;
		uint32_t debug_order = 0;
		uint64_t thread_id = Thread::UNASSIGNED_ID;

		// Threads are listed in the order they stopped.
		bool operator<(const ThreadDebugged &in_other) const { return debug_order < in_other.debug_order; }
	};

	// What a live edit changes: a node in the edited scene, or a saved resource.
	struct LiveTarget {
		bool is_node = false;
		int path_id = 0;
	};

	using MessageHandler = void (ScriptEditorDebugger::*)(uint64_t in_thread_id, const Array &in_data_arg);

	TabContainer *tabs = nullptr;
	// The two pages the switch over the tabs shows. The menu beside it has the rest.
	Control *stack_page = nullptr;
	EditorDebuggerSpeed *speed = nullptr;
	EditorSegments *segments = nullptr;
	Label *page_name = nullptr;
	EditorMoreButton *more = nullptr;
	StackTab stack;
	ErrorsTab errors;
	MemoryTab memory;
	MiscTab misc;
	EditorDebuggerInspector *inspector = nullptr;
	EditorExpressionEvaluator *expression_evaluator = nullptr;
	EditorProfiler *profiler = nullptr;
	EditorVisualProfiler *visual_profiler = nullptr;
	EditorPerformanceProfiler *performance_profiler = nullptr;
	EditorFileDialog *file_dialog = nullptr;
	FileDialogPurpose file_dialog_purpose = SAVE_MONITORS_CSV;

	// The "Remote" scene tree of the editor. Live editing picks its root from
	// it, and the buttons follow its selection.
	const Tree *editor_remote_tree = nullptr;

	Ref<RemoteDebuggerPeer> peer;
	SceneDebuggerTree *scene_tree = nullptr;
	ProcessID remote_pid = 0;
	bool move_to_foreground = true;
	bool can_request_idle_draw = false;

	HashMap<uint64_t, ThreadDebugged> threads_debugged;
	uint64_t debugging_thread_id = Thread::UNASSIGNED_ID;
	bool skip_breakpoints_value = false;
	bool ignore_error_breaks_value = false;

	bool live_debug = true;
	// The game keeps one numbering for node and resource paths.
	HashMap<EntityPath, int> node_path_cache;
	HashMap<String, int> res_path_cache;
	int last_path_id = 0;

	HashMap<int, String> profiler_signature;
	bool debug_mute_audio = false;
	bool audio_muted_on_break = false;
	EditorDebuggerNode::CameraOverride camera_override = EditorDebuggerNode::OVERRIDE_NONE;

	// script_editor_debugger.cpp: the session and the panel as a whole.
	void _apply_theme();
	void _process_frame();
	void _send_editor_cameras();
	void _drain_messages();
	void _close_peer();
	void _start_requested_profilers();
	void _update_buttons_state();
	void _refresh_thread_list();
	void _stop_and_notify();
	void _tab_changed(int in_tab);
	void _item_menu_id_pressed(int in_option);

	// script_editor_debugger_messages.cpp: what the game sends.
	static const HashMap<String, MessageHandler> &_message_handlers();
	void _parse_message(const String &in_msg_arg, uint64_t in_thread_id, const Array &in_data_arg);
	void _put_msg(const String &in_message, const Array &in_data_arg, uint64_t in_thread_id = Thread::MAIN_ID);
	void _msg_set_pid(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_scene_click_ctrl(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_scene_scene_tree(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_scene_inspect_objects(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_scene_debug_mute_audio(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_output(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_request_quit(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_remote_objects_selected(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_remote_nothing_selected(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_remote_selection_invalidated(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_remote_undo_redo_action(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_filesystem_update_file(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_evaluation_return(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_window_title(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_editor_shortcut_pressed(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_assistant_reply(uint64_t in_thread_id, const Array &in_data_arg);

	int assistant_question = 0;
	int assistant_answered = 0;
	Dictionary assistant_answer;

	void _remote_object_selected(ObjectID in_object);
	void _remote_objects_edited(const String &in_prop, const TypedDictionary<uint64_t, Variant> &in_values_arg, const String &in_field);
	void _remote_object_property_updated(ObjectID in_id_arg, const String &in_property);
	void _resources_reimported(const PackedStringArray &in_resources);

	// script_editor_debugger_header.cpp: the switch and the menu over the pages.
	void _build_header(Control *in_parent);
	[[nodiscard]] String _plain_name(int in_tab) const;
	void _fill_more_menu();
	void _more_menu_chosen(int in_id);
	void _show_segment(int in_index);
	void _sync_header();

	// script_editor_debugger_step_page.cpp: how the Step through page looks.
	void _build_stack_tab();
	void _build_idle_state(Control *in_parent);
	void _build_banner(Control *in_parent);
	void _build_stack_panel(Control *in_parent);
	void _build_variables_panel(Control *in_parent);
	void _build_stop_places(Control *in_parent);
	void _theme_stack_tab();
	void _update_step_page();
	void _update_stop_places();
	void _show_paused_place(const ScriptLanguage::StackInfo &in_frame);
	void _play_pressed();
	void _stop_pressed();

	// script_editor_debugger_stack.cpp: the call stack and stepping.
	void _msg_debug_enter(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_debug_exit(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_stack_dump(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_stack_frame_vars(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_stack_frame_var(uint64_t in_thread_id, const Array &in_data_arg);
	void _resume_with(const String &in_command);
	[[nodiscard]] uint64_t _debugging_or_main_thread() const;
	void _thread_debug_enter(uint64_t in_thread_id);
	void _select_thread(int in_index);
	uint64_t _oldest_paused_thread() const;
	void _leave_break();
	void _clear_execution();
	void _stack_dump_frame_selected();
	void _set_reason_text(const String &in_reason);
	void _update_reason_content_height();

	// script_editor_debugger_errors.cpp: the Errors tab.
	void _build_errors_tab();
	void _theme_errors_tab();
	void _msg_error(uint64_t in_thread_id, const Array &in_data_arg);
	TreeItem *_add_error_row(const DebuggerMarshalls::OutputError &in_error);
	void _add_error_details(TreeItem *in_row, const DebuggerMarshalls::OutputError &in_error, String &r_tooltip);
	void _add_call_stack(TreeItem *in_row, const DebuggerMarshalls::OutputError &in_error, String &r_tooltip);
	void _count_error(bool in_warning);
	void _log_error(const DebuggerMarshalls::OutputError &in_error);
	TreeItem *_selected_error() const;
	void _error_activated();
	void _error_selected();
	void _expand_errors_list();
	void _collapse_errors_list();
	void _set_errors_collapsed(bool in_collapsed);
	void _clear_errors_list();
	void _error_tree_item_rmb_selected(const Vector2 &in_pos_arg, MouseButton in_button);
	void _copy_selected_error();
	void _open_selected_error_source();

	// script_editor_debugger_breakpoints.cpp: the breakpoint list.
	void _build_breakpoints_tree(Control *in_parent);
	void _retranslate_breakpoints();
	void _set_breakpoint(const String &in_path, const int &in_line, const bool &in_enabled);
	void _clear_breakpoints();
	void _breakpoint_tree_clicked();
	void _breakpoints_item_rmb_selected(const Vector2 &in_pos_arg, MouseButton in_button);
	void _delete_selected_breakpoint();
	void _delete_breakpoints_in_selected_file();

	// script_editor_debugger_live_edit.cpp: the Misc tab and live editing.
	void _build_misc_tab();
	void _send_live(const String &in_message, const Array &in_args);
	int _get_node_path_cache(const EntityPath &in_path);
	int _get_res_path_cache(const String &in_path);
	[[nodiscard]] bool _live_target(Object *in_base, LiveTarget &r_target);
	void _method_changed(Object *in_base, const StringName &in_name_arg, const Variant **in_args, int in_argcount);
	void _property_changed(Object *in_base, const StringName &in_property, const Variant &in_value);
	void _live_edit_set();
	void _live_edit_clear();
	void _send_debug_mute_audio_msg(bool in_mute);
	void _mute_audio_on_break(bool in_mute);

	// script_editor_debugger_memory.cpp: the Video RAM tab and the CSV exports.
	void _build_memory_tab();
	void _build_memory_header(Control *in_parent);
	void _build_memory_menu();
	void _theme_memory_tab();
	void _msg_servers_memory_usage(uint64_t in_thread_id, const Array &in_data_arg);
	void _video_mem_request();
	void _video_mem_export();
	void _export_csv();
	void _ask_where_to_save(FileDialogPurpose in_purpose);
	void _file_selected(const String &in_file);
	void _write_monitors_csv(const Ref<FileAccess> &in_file);
	void _write_memory_csv(const Ref<FileAccess> &in_file);
	void _vmem_item_activated();
	void _vmem_tree_rmb_selected(const Vector2 &in_pos_arg, MouseButton in_button);
	void _vmem_item_menu_id_pressed(int in_option);

	// script_editor_debugger_profiling.cpp: the profiler tabs.
	void _build_profiler_tabs();
	void _profiler_activate(bool in_enable, int in_profiler);
	void _profiler_seeked();
	void _msg_servers_drawn(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_performance_profile_frame(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_performance_profile_names(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_visual_hardware_info(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_visual_profile_frame(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_servers_function_signature(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_servers_profile_common(const Array &in_data_arg, const bool in_final);
	void _msg_servers_profile_frame(uint64_t in_thread_id, const Array &in_data_arg);
	void _msg_servers_profile_total(uint64_t in_thread_id, const Array &in_data_arg);

protected:
	void _notification(int in_what);
	static void register_members();

public:
	// Session.
	void start(Ref<RemoteDebuggerPeer> in_peer);
	void stop();
	bool is_session_active() { return peer.is_valid() && peer->is_peer_connected(); }
	int get_remote_pid() const { return remote_pid; }
	bool is_move_to_foreground() const;
	void set_move_to_foreground(bool in_move_to_foreground);
	void send_message(const String &in_message, const Array &in_args);
	// Puts a question from the assistant tools to the running game and waits for it.
	// Answers an empty Dictionary when no game is connected or none answers in time.
	[[nodiscard]] Dictionary ask_game(const String &in_kind, const Array &in_args, int in_limit_ms);
	void toggle_profiler(const String &in_profiler, bool in_enable, const Array &in_data_arg);
	void reload_all_scripts();
	void reload_scripts(const Vector<String> &in_script_paths);

	// Stepping.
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
	bool is_skip_breakpoints() const;
	bool is_ignore_error_breaks() const;
	String get_stack_script_file() const;
	int get_stack_script_line() const;
	int get_stack_script_frame() const;
	bool request_stack_dump(int in_frame_arg);
	String get_var_value(const String &in_var_arg) const;
	void set_breakpoint(const String &in_path, int in_line, bool in_enabled);

	// The running scene and its objects.
	void request_remote_objects(const TypedArray<uint64_t> &in_obj_ids, bool in_update_selection = true);
	void update_remote_object(ObjectID in_obj_id, const String &in_prop, const Variant &in_value, const String &in_field = "");
	void change_canvas_item_objects(const Dictionary &in_states);
	void clear_inspector(bool in_send_msg = true);
	void set_editor_remote_tree(const Tree *in_tree_arg) { editor_remote_tree = in_tree_arg; }
	void request_remote_tree();
	const SceneDebuggerTree *get_remote_tree() const;
	void request_remote_evaluate(const String &in_expression, int in_stack_frame);
	void save_node(ObjectID in_id_arg, const String &in_file);

	// Live editing.
	void set_live_debugging(bool in_enable);
	void update_live_edit_root();
	void live_debug_create_node(const EntityPath &in_parent, const String &in_type_arg, const String &in_name_arg);
	void live_debug_instantiate_node(const EntityPath &in_parent, const String &in_path, const String &in_name_arg);
	void live_debug_remove_node(const EntityPath &in_at);
	void live_debug_remove_and_keep_node(const EntityPath &in_at, ObjectID in_keep_id);
	void live_debug_restore_node(ObjectID in_id_arg, const EntityPath &in_at, int in_at_pos);
	void live_debug_duplicate_node(const EntityPath &in_at, const String &in_new_name);
	void live_debug_reparent_node(const EntityPath &in_at, const EntityPath &in_new_place, const String &in_new_name, int in_at_pos);

	// Cameras, audio and collision shapes in the game.
	bool get_debug_mute_audio() const;
	void set_debug_mute_audio(bool in_mute);
	void set_debug_collisions(bool in_enable);
	EditorDebuggerNode::CameraOverride get_camera_override() const;
	void set_camera_override(EditorDebuggerNode::CameraOverride in_override);

	// The panel.
	int get_error_count() const { return errors.error_count; }
	int get_warning_count() const { return errors.warning_count; }
	// The newest errors and warnings of the game, oldest first, for the assistant tools.
	[[nodiscard]] Array list_errors(int in_limit) const;
	void update_tabs();
	void add_style();
	void clear_style();
	virtual Size2 get_minimum_size() const override;
	void add_debugger_tab(Control *in_control);
	void remove_debugger_tab(Control *in_control);
	int get_current_debugger_tab() const;
	void switch_to_debugger(int in_debugger_tab_idx);
	void update_layout(EditorDock::DockLayout in_layout, int in_slot);

	ScriptEditorDebugger();
	~ScriptEditorDebugger();
};
