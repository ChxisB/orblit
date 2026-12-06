/**************************************************************************/
/*  graph_find_bar.h                                                      */

#pragma once

#include "core/variant/callable.h"
#include "scene/ui/panel_container.h"

class Button;
class InputEvent;
class Label;
class LineEdit;

// The bar that finds steps by name or number, goes to a step by its number and walks the bookmarks.
// It does none of that itself. Each button calls the editor, and the editor says the answer in a line.
class GraphFindBar : public PanelContainer {
	ORBLIT_CLASS(GraphFindBar, PanelContainer);

public:
	struct Handlers {
		// (text: String, forward: bool)
		Callable find;
		// (text: String)
		Callable go_to;
		Callable toggle_bookmark;
		// (forward: bool)
		Callable step_bookmark;
	};

private:
	Handlers handlers;
	LineEdit *find_text = nullptr;
	LineEdit *goto_text = nullptr;
	Label *status = nullptr;

	void _on_find_pressed(bool in_forward);
	void _on_goto_pressed();
	void _on_key(const Ref<InputEvent> &in_event, bool in_in_find);
	Button *_add_button(Control *in_row_arg, const String &in_text, const String &in_tooltip, const Callable &in_pressed);

public:
	// Shows the bar with the cursor in the find box.
	void open();
	// Shows the bar with the cursor in the step number box.
	void open_goto();
	void close();
	// Shows the line the last command answered. A command run by a key says its answer here, so the bar shows too.
	void report(const String &in_line);

	String get_find_text() const;
	String get_status() const;

	explicit GraphFindBar(const Handlers &in_handlers);
};
