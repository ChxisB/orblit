/**************************************************************************/
/*  graph_script_editor.h                                                 */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/hash_set.h"
#include "core/containers/vector.h"
#include "editor/script/script_editor_base.h"

class BoxContainer;
class Button;
class GraphEdit;
class GraphFindBar;
class GraphNameList;
class GraphOpenScripts;
class GraphPalette;
class GraphScriptSidebar;
class GraphStepNode;
class ItemList;
class Label;
class TabBar;
class ToolDock;

// Edits a graph script as a canvas of steps. The script owns the document, so every edit is a call on
// the script and the canvas is drawn again from the document the script gives back.
class GraphScriptEditor : public ScriptEditorBase {
	ORBLIT_CLASS(GraphScriptEditor, ScriptEditorBase);

	// A wire dragged out of a pin and let go over empty ground asks for a step to join to it.
	struct PendingStep {
		Point2 position;
		int step = -1;
		int port = 0;
		bool from_output = false;
	};

	// The keys of the find bar. The order matches the names in shortcut_input.
	enum FindAction {
		FIND,
		FIND_NEXT,
		FIND_PREVIOUS,
		GOTO_STEP,
		TOGGLE_BOOKMARK,
		NEXT_BOOKMARK,
		PREVIOUS_BOOKMARK,
		FIND_ACTION_COUNT,
	};

	// The icons of the rail, top to bottom. The member panels follow the sidebar's order of groups.
	enum RailPanel {
		RAIL_SCRIPTS,
		RAIL_FUNCTIONS,
		RAIL_VARIABLES,
		RAIL_SIGNALS,
		RAIL_PROBLEMS,
		RAIL_CLOSED,
	};

	// shortcut: 100 whole-document snapshots, move to patches when a script gets large.
	static constexpr int MAX_UNDO = 100;

	GraphEdit *graph = nullptr;
	GraphScriptSidebar *sidebar = nullptr;
	GraphPalette *palette = nullptr;
	GraphNameList *name_list = nullptr;
	GraphFindBar *find_bar = nullptr;
	Button *undo_button = nullptr;
	Button *redo_button = nullptr;
	// Icons load with the theme, so each tool keeps the name of its icon until then.
	HashMap<Button *, StringName> tool_icons;
	Label *status = nullptr;
	Button *rail_buttons[RAIL_CLOSED] = {};
	Label *problem_count = nullptr;
	Control *flyout = nullptr;
	GraphOpenScripts *open_scripts = nullptr;
	ItemList *problems = nullptr;
	TabBar *function_tabs = nullptr;
	RailPanel open_panel = RAIL_SCRIPTS;
	// A graph opens over the whole window. Exit full screen docks it among the panels.
	bool whole_window = true;

	String function;
	Dictionary document;
	PendingStep pending;
	// The steps marked in each function, kept while the tab is open.
	HashMap<String, HashSet<int>> bookmarks;
	// The step the find bar last showed, where the next find or bookmark goes on from.
	int cursor = -1;
	Vector<String> undo_stack;
	Vector<String> redo_stack;
	bool rebuild_queued = false;
	// Set when a function opens, and cleared once the view is placed on its steps.
	bool frame_pending = true;
	// The step the view is placed on instead, or -1 for the whole function.
	int step_to_show = -1;
	// The asked step the view is centered on, or -1, and where the view was put for it.
	int centered_step = -1;
	Vector2 centered_offset;
	// The step a stopped game is waiting at, or -1 while none is.
	String paused_function;
	int paused_step = -1;
	int version = 0;
	int saved_version = 0;

	static ScriptEditorBase *create_editor(const Ref<Resource> &in_resource);

	String _get_snapshot() const;
	Dictionary _find_function() const;
	Dictionary _find_step(int in_step_id) const;
	HashMap<int, PackedStringArray> _find_step_warnings() const;
	GraphStepNode *_find_node(int in_step_id) const;
	Array _get_steps() const;
	Point2 _get_graph_position(const Point2 &in_local) const;
	Vector<int> _get_selected_ids() const;
	String _get_selected_payload() const;
	Point2 _get_selection_top_left() const;

	void _report(Error in_error_arg);
	Error _call_script(const String &in_method, const Array &in_args);
	void _run_edit(const String &in_method, const Array &in_args);
	void _run_function_edit(const String &in_method, const Array &in_args);
	void _record(const String &in_before);
	void _travel(Vector<String> &out_from, Vector<String> &out_to);
	void _undo();
	void _redo();
	void _update_history_buttons();

	void _on_script_changed();
	void _on_settings_changed();
	void _on_sidebar_dragged(int in_offset_arg);
	Button *_add_graph_tool(BoxContainer *in_group_arg, const StringName &in_icon, const String &in_name_arg);
	ToolDock *_make_tool_dock();
	VBoxContainer *_make_rail();
	Control *_make_function_bar();
	void _on_rail_pressed(int in_panel);
	void _open_panel(RailPanel in_panel);
	void _update_open_scripts();
	void _fill_function_tabs();
	void _on_function_tab_changed(int in_tab);
	void _on_add_function();
	void _fill_problems();
	void _add_problem(const String &in_function, int in_step_arg, const String &in_text, const StringName &in_icon);
	void _on_problem_picked(int in_index);
	void _zoom_by(float in_factor);
	void _queue_rebuild();
	void _rebuild();
	void _add_steps(const Array &in_steps, const Array &in_wires);
	void _add_wires(const Array &in_wires);
	void _restore_selection(const HashSet<int> &in_selected);
	void _spread_steps();
	void _frame_steps();
	void _on_canvas_resized();
	void _show_status(const String &in_text);
	HashSet<int> _take_nodes_down();

	void _reveal(int in_step_id);
	void _center_on(const GraphStepNode *in_node);
	void _mark_bookmarks();
	void _mark_paused_step();
	void _on_find(const String &in_text, bool in_forward);
	void _on_go_to(const String &in_text);
	void _on_toggle_bookmark();
	void _on_step_bookmark(bool in_forward);
	void _run_find_action(FindAction in_action_arg);

	void _on_function_picked(const String &in_function);
	void _on_parameter_edited(int in_step_id, const String &in_parameter, const String &in_text);
	void _on_pins_requested(int in_step_id, int in_count);
	void _on_pick_requested(int in_step_id, const String &in_parameter);
	void _on_name_picked(const String &in_name_arg, int in_step_id, const String &in_parameter);

	void _on_connection_request(const StringName &in_from, int in_from_port, const StringName &in_to, int in_to_port);
	void _on_disconnection_request(const StringName &in_from, int in_from_port, const StringName &in_to, int in_to_port);
	void _on_delete_nodes_request(const Array &in_nodes);
	void _on_end_node_move();
	void _remove_steps(const Vector<int> &in_ids);

	void _open_palette(const Point2 &in_local, const PendingStep &in_pending);
	void _on_popup_request(const Point2 &in_local);
	void _on_add_pressed();
	void _on_connection_to_empty(const StringName &in_from, int in_from_port, const Point2 &in_release);
	void _on_connection_from_empty(const StringName &in_to, int in_to_port, const Point2 &in_release);
	void _add_first_function();
	void _on_palette_picked(const Dictionary &in_entry);
	void _join_added(int in_step_id, const Dictionary &in_entry);

	void _paste_payload(const String &in_payload, const Point2 &in_at);
	void _on_copy_request();
	void _on_cut_request();
	void _on_paste_request();
	void _on_duplicate_request();

protected:
	void _notification(int in_what);

public:
	virtual void shortcut_input(const Ref<InputEvent> &in_event) override;
	virtual void ensure_focus() override;
	virtual void set_edited_resource(const Ref<Resource> &in_res) override;
	virtual void apply_code() override {}
	virtual void validate_script() override {}
	virtual bool is_unsaved() override { return version != saved_version; }
	virtual void tag_saved_version() override;

	bool takes_whole_window() const { return whole_window; }
	void set_whole_window(bool in_whole) { whole_window = in_whole; }
	void show_open_scripts();

	// Takes the whole state of the file on disk, for a change something else made.
	void reload_from_file();

	// Puts a step of a function in the middle of the canvas, as the Output panel does for an error.
	void show_step(const String &in_function, int in_step_id);

	// Marks the step a stopped game is waiting at and goes to it.
	void set_paused_step(const String &in_function, int in_step_id);
	void clear_paused_step();

	static void register_shortcuts();
	static void register_editor();

	GraphScriptEditor();
};
