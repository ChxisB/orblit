/**************************************************************************/
/*  graph_step_node.h                                                     */

#pragma once

#include "core/containers/hash_set.h"
#include "core/variant/callable.h"
#include "core/variant/dictionary.h"
#include "scene/ui/graph_node.h"

class LineEdit;
class TextureRect;

// One step of a graph script, drawn from its entry in the script document. Each port is a slot.
// An input with no wire shows the value it falls back on, and a change to it goes to the callback.
class GraphStepNode : public GraphNode {
	ORBLIT_CLASS(GraphStepNode, GraphNode);

	int step_id = 0;
	int tint_index = 0;
	Dictionary growth;
	TextureRect *bookmark_mark = nullptr;
	Callable on_parameter_edited;
	Callable on_pins_requested;

	void _add_port_rows(const Dictionary &p_step, const HashSet<int> &p_wired_inputs);
	void _add_parameter_rows(const Dictionary &p_step);
	void _add_port_row(const Dictionary &p_input, const Dictionary &p_output, const Dictionary &p_parameters, bool p_input_wired);
	void _add_parameter_row(const String &p_parameter, const String &p_text);
	void _add_pin_row();
	void _add_note_row(const String &p_text);
	LineEdit *_make_value_edit(const String &p_parameter, const String &p_text);
	void _commit(LineEdit *p_edit);
	void _on_pins_pressed(int p_delta);

protected:
	void _notification(int p_what);

public:
	// The node of a step is named after its id, so a wire request names the step.
	static StringName get_node_name(int p_step_id);
	static int get_step_id_of(const StringName &p_node_name);

	int get_step_id() const { return step_id; }

	// A star in the title bar, for a step the author wants to come back to.
	void set_bookmarked(bool p_bookmarked);
	bool is_bookmarked() const;

	GraphStepNode(const Dictionary &p_step, const HashSet<int> &p_wired_inputs, const Callable &p_on_parameter_edited, const Callable &p_on_pins_requested);
};
