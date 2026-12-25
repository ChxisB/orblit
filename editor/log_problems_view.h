/**************************************************************************/
/*  log_problems_view.h                                                   */
/**************************************************************************/

#pragma once

#include "editor/log_digest.h"
#include "scene/ui/box_container.h"

class Button;
class EditorEmptyState;
class Label;
class RichTextLabel;
class ScrollContainer;

// The first page of the Output panel: a card for each problem, then what the game printed.
class LogProblemsView final : public VBoxContainer {
	ORBLIT_CLASS(LogProblemsView, VBoxContainer);

	Callable open_place;
	EditorEmptyState *empty = nullptr;
	ScrollContainer *scroll = nullptr;
	VBoxContainer *cards = nullptr;
	// The line of each card that says where and how often, in the order of the digest's problems.
	Vector<Label *> details;
	Label *said_title = nullptr;
	RichTextLabel *said = nullptr;
	Button *engine_line = nullptr;
	int said_revision = 0;

	void _build_list();
	void _add_card(const LogProblem &in_problem);
	void _show_details(const Vector<LogProblem> &in_problems);
	void _show_said(const Vector<LogEntry> &in_said);
	void _show_engine_line(int in_lines);

protected:
	void _notification(int in_what);
	static void register_members() {}

public:
	// Draws what changed. A card stays as it is, so its button can be pressed while the game repeats an error.
	void show_digest(const LogDigest &in_digest, bool in_some_hidden);
	// Takes the cards down, for a digest that starts again.
	void reset();
	Button *get_engine_line() const { return engine_line; }

	// `in_open_place` takes a path and a line.
	explicit LogProblemsView(const Callable &in_open_place);
};
