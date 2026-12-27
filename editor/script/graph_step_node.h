/**************************************************************************/
/*  graph_step_node.h                                                     */

#pragma once

#include "core/containers/hash_set.h"
#include "core/variant/callable.h"
#include "core/variant/dictionary.h"
#include "scene/ui/graph_node.h"

class HBoxContainer;
class LineEdit;
class TextureRect;

// What a step node calls back. The editor owns the script, so every change goes to it.
struct GraphStepNodeCalls {
	// Takes the step id, the parameter and its new text.
	Callable on_parameter_edited;
	// Takes the step id and the number of pins asked for.
	Callable on_pins_requested;
	// Takes the step id and the parameter whose names to show.
	Callable on_pick_requested;
};

// One step of a graph script, drawn from its entry in the script document. Each port is a slot.
// An input with no wire shows the value it falls back on, and a change to it goes to the callback.
// A problem and each warning about the step show as a note under its rows.
class GraphStepNode : public GraphNode {
	ORBLIT_CLASS(GraphStepNode, GraphNode);

	int step_id = 0;
	int tint_index = 0;
	Dictionary growth;
	// The parameters that hold a name, and where their names come from.
	Dictionary named_parameters;
	TextureRect *bookmark_mark = nullptr;
	TextureRect *paused_mark = nullptr;
	GraphStepNodeCalls calls;

	void _add_port_rows(const Dictionary &in_step_arg, const HashSet<int> &in_wired_inputs);
	void _add_parameter_rows(const Dictionary &in_step_arg);
	void _add_port_row(const Dictionary &in_input, const Dictionary &in_output, const Dictionary &in_parameters, bool in_input_wired);
	void _add_parameter_row(const String &in_parameter, const String &in_text);
	void _add_pin_row();
	void _add_note_row(const String &in_text, const Color &in_color);
	void _add_value_edit(HBoxContainer *in_row_arg, const String &in_parameter, const String &in_text);
	void _commit(LineEdit *in_edit);
	void _on_pins_pressed(int in_delta_arg);
	void _on_pick_pressed(const String &in_parameter);

protected:
	void _notification(int in_what);

public:
	// The node of a step is named after its id, so a wire request names the step.
	static StringName get_node_name(int in_step_id);
	static int get_step_id_of(const StringName &in_node_name);

	int get_step_id() const { return step_id; }

	// A star in the title bar, for a step the author wants to come back to.
	void set_bookmarked(bool in_bookmarked);
	bool is_bookmarked() const;

	// An arrow and a warning edge, for the step a stopped game is waiting at.
	void set_paused(bool in_paused);
	bool is_paused() const;

	GraphStepNode(const Dictionary &in_step_arg, const HashSet<int> &in_wired_inputs, const PackedStringArray &in_warnings, const GraphStepNodeCalls &in_calls);
};
