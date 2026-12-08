/**************************************************************************/
/*  graph_script_editor.h                                                 */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/hash_set.h"
#include "core/containers/vector.h"
#include "editor/script/script_editor_base.h"

class Button;
class GraphEdit;
class GraphFindBar;
class GraphNameList;
class GraphPalette;
class GraphScriptSidebar;
class GraphStepNode;
class Label;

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

	// shortcut: 100 whole-document snapshots, move to patches when a script gets large.
	static constexpr int MAX_UNDO = 100;

	GraphEdit *graph = nullptr;
	GraphScriptSidebar *sidebar = nullptr;
	GraphPalette *palette = nullptr;
	GraphNameList *name_list = nullptr;
	GraphFindBar *find_bar = nullptr;
	Button *undo_button = nullptr;
	Button *redo_button = nullptr;
	Label *status = nullptr;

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
	void _queue_rebuild();
	void _rebuild();
	void _add_steps(const Array &in_steps, const Array &in_wires);
	void _add_wires(const Array &in_wires);
	void _restore_selection(const HashSet<int> &in_selected);
	HashSet<int> _take_nodes_down();

	void _reveal(int in_step_id);
	void _mark_bookmarks();
	void _on_find(const String &in_text, bool in_forward);
	void _on_go_to(const String &in_text);
	void _on_toggle_bookmark();
	void _on_step_bookmark(bool in_forward);
	void _run_find_action(FindAction in_action_arg);

	void _on_function_picked(const String &in_function);
	void _on_parameter_edited(int in_step_id, const String &in_parameter, const String &in_text);
	void _on_pins_requested(int in_step_id, int in_count);
	void _on_pick_requested(int in_step_id, const String &in_parameter, const Point2i &in_at);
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

	// Takes the whole state of the file on disk, for a change something else made.
	void reload_from_file();

	static void register_shortcuts();
	static void register_editor();

	GraphScriptEditor();
};
