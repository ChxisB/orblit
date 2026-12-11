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
	int version = 0;
	int saved_version = 0;

	static ScriptEditorBase *create_editor(const Ref<Resource> &p_resource);

	String _get_snapshot() const;
	Dictionary _find_function() const;
	Dictionary _find_step(int p_step_id) const;
	HashMap<int, PackedStringArray> _find_step_warnings() const;
	GraphStepNode *_find_node(int p_step_id) const;
	Array _get_steps() const;
	Point2 _get_graph_position(const Point2 &p_local) const;
	Vector<int> _get_selected_ids() const;
	String _get_selected_payload() const;
	Point2 _get_selection_top_left() const;

	void _report(Error p_error);
	Error _call_script(const String &p_method, const Array &p_args);
	void _run_edit(const String &p_method, const Array &p_args);
	void _run_function_edit(const String &p_method, const Array &p_args);
	void _record(const String &p_before);
	void _travel(Vector<String> &r_from, Vector<String> &r_to);
	void _undo();
	void _redo();
	void _update_history_buttons();

	void _on_script_changed();
	void _on_settings_changed();
	void _on_sidebar_dragged(int p_offset);
	Button *_add_graph_tool(BoxContainer *p_group, const StringName &p_icon, const String &p_name);
	ToolDock *_make_tool_dock();
	VBoxContainer *_make_rail();
	Control *_make_function_bar();
	void _on_rail_pressed(int p_panel);
	void _open_panel(RailPanel p_panel);
	void _update_open_scripts();
	void _fill_function_tabs();
	void _on_function_tab_changed(int p_tab);
	void _on_add_function();
	void _fill_problems();
	void _add_problem(const String &p_function, int p_step, const String &p_text, const StringName &p_icon);
	void _on_problem_picked(int p_index);
	void _zoom_by(float p_factor);
	void _queue_rebuild();
	void _rebuild();
	void _add_steps(const Array &p_steps, const Array &p_wires);
	void _add_wires(const Array &p_wires);
	void _restore_selection(const HashSet<int> &p_selected);
	void _spread_steps();
	void _frame_steps();
	void _show_status(const String &p_text);
	HashSet<int> _take_nodes_down();

	void _reveal(int p_step_id);
	void _mark_bookmarks();
	void _on_find(const String &p_text, bool p_forward);
	void _on_go_to(const String &p_text);
	void _on_toggle_bookmark();
	void _on_step_bookmark(bool p_forward);
	void _run_find_action(FindAction p_action);

	void _on_function_picked(const String &p_function);
	void _on_parameter_edited(int p_step_id, const String &p_parameter, const String &p_text);
	void _on_pins_requested(int p_step_id, int p_count);
	void _on_pick_requested(int p_step_id, const String &p_parameter);
	void _on_name_picked(const String &p_name, int p_step_id, const String &p_parameter);

	void _on_connection_request(const StringName &p_from, int p_from_port, const StringName &p_to, int p_to_port);
	void _on_disconnection_request(const StringName &p_from, int p_from_port, const StringName &p_to, int p_to_port);
	void _on_delete_nodes_request(const Array &p_nodes);
	void _on_end_node_move();
	void _remove_steps(const Vector<int> &p_ids);

	void _open_palette(const Point2 &p_local, const PendingStep &p_pending);
	void _on_popup_request(const Point2 &p_local);
	void _on_add_pressed();
	void _on_connection_to_empty(const StringName &p_from, int p_from_port, const Point2 &p_release);
	void _on_connection_from_empty(const StringName &p_to, int p_to_port, const Point2 &p_release);
	void _on_palette_picked(const Dictionary &p_entry);
	void _join_added(int p_step_id, const Dictionary &p_entry);

	void _paste_payload(const String &p_payload, const Point2 &p_at);
	void _on_copy_request();
	void _on_cut_request();
	void _on_paste_request();
	void _on_duplicate_request();

protected:
	void _notification(int p_what);

public:
	virtual void shortcut_input(const Ref<InputEvent> &p_event) override;
	virtual void ensure_focus() override;
	virtual void set_edited_resource(const Ref<Resource> &p_res) override;
	virtual void apply_code() override {}
	virtual void validate_script() override {}
	virtual bool is_unsaved() override { return version != saved_version; }
	virtual void tag_saved_version() override;

	bool takes_whole_window() const { return whole_window; }
	void set_whole_window(bool p_whole) { whole_window = p_whole; }
	void show_open_scripts();

	// Takes the whole state of the file on disk, for a change something else made.
	void reload_from_file();

	static void register_shortcuts();
	static void register_editor();

	GraphScriptEditor();
};
