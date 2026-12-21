/**************************************************************************/
/*  test_text_edit.cpp                                                    */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_text_edit)

#ifndef ADVANCED_GUI_DISABLED

#include "core/input/input_map.h"
#include "scene/stage/stage.h"
#include "scene/ui/text_edit.h"
#include "tests/display_system_mock.h"
#include "tests/scene/text_edit_checks.h"
#include "tests/signal_watcher.h"

namespace TestTextEdit {

// Reverses the outer array and every array inside it. The input is left as it is.
Array reverse_nested(const Array &in_array) {
	Array result;
	for (int i = in_array.size() - 1; i >= 0; i--) {
		Array inner = ((Array)in_array[i]).duplicate(true);
		inner.reverse();
		result.push_back(inner);
	}
	return result;
}

// Where a character cell is on screen. The default offset lands inside the cell, right of its middle.
Point2i point_at(const TextEdit *in_edit, int in_line, int in_column, int in_offset = 2) {
	return in_edit->get_position() + in_edit->get_rect_at_line_column(in_line, in_column).get_center() + Point2i(in_offset, 0);
}

void press_at(const Point2i &in_position) {
	SEND_GUI_MOUSE_BUTTON_EVENT(in_position, MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE);
}

void drag_to(const Point2i &in_position) {
	SEND_GUI_MOUSE_MOTION_EVENT(in_position, MouseButtonMask::LEFT, Key::NONE);
}

void release_at(const Point2i &in_position) {
	SEND_GUI_MOUSE_BUTTON_RELEASED_EVENT(in_position, MouseButton::LEFT, MouseButtonMask::NONE, Key::NONE);
}

void drop_at(const Point2i &in_position) {
	drag_to(in_position);
	release_at(in_position);
}

// Mouse gestures on a character cell. The offset moves the pointer right of the cell centre.
void press_cell(const TextEdit *in_edit, int in_line, int in_column, int in_offset = 2) {
	press_at(point_at(in_edit, in_line, in_column, in_offset));
}

// Motion with the left button held.
void drag_cell(const TextEdit *in_edit, int in_line, int in_column, int in_offset = 2) {
	drag_to(point_at(in_edit, in_line, in_column, in_offset));
}

// Motion with no button held.
void hover_cell(const TextEdit *in_edit, int in_line, int in_column, int in_offset = 2) {
	SEND_GUI_MOUSE_MOTION_EVENT(point_at(in_edit, in_line, in_column, in_offset), MouseButtonMask::NONE, Key::NONE);
}

// A release that still reports the left button as part of the mask, as a selection drag ends.
void release_cell(const TextEdit *in_edit, int in_line, int in_column, int in_offset = 2) {
	SEND_GUI_MOUSE_BUTTON_RELEASED_EVENT(point_at(in_edit, in_line, in_column, in_offset), MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE);
}

void press_on_selection(const TextEdit *in_edit, const Point2i &in_position) {
	press_at(in_position);
	CHECK(in_edit->is_mouse_over_selection());
}

void expect_dragging(const TextEdit *in_edit, const Variant &in_payload) {
	CHECK(in_edit->get_viewport()->gui_is_dragging());
	CHECK(in_edit->get_viewport()->gui_get_drag_data() == in_payload);
}

void expect_not_dragging(const TextEdit *in_edit) {
	CHECK_FALSE(in_edit->get_viewport()->gui_is_dragging());
}

// Drops the extra carets and the selection, leaving the main caret where it is.
void reset_carets(TextEdit *in_edit) {
	in_edit->remove_secondary_carets();
	in_edit->deselect();
}

// Adds a caret at `in_caret` that selects back to `in_origin`. Both are (line, column).
void add_selected_caret(TextEdit *in_edit, const Vector2i &in_origin, const Vector2i &in_caret) {
	const int caret = in_edit->add_caret(in_caret.x, in_caret.y);
	in_edit->select(in_origin.x, in_origin.y, in_caret.x, in_caret.y, caret);
}

// A selection from an origin to the caret, as (line, column) pairs.
struct SelectionSpan {
	int origin_line;
	int origin_column;
	int caret_line;
	int caret_column;
};

// Selects one span per caret, in caret order.
void select_spans(TextEdit *in_edit, std::initializer_list<SelectionSpan> in_spans) {
	int caret = 0;
	for (const SelectionSpan &span : in_spans) {
		in_edit->select(span.origin_line, span.origin_column, span.caret_line, span.caret_column, caret++);
	}
}

// A search from a position and what it should find.
struct SearchCase {
	const char *needle;
	uint32_t flags;
	int line;
	int column;
	Point2i expected;
};

// Puts each caret on the given column of its line. Only the main caret scrolls the view.
void set_caret_columns(TextEdit *in_edit, std::initializer_list<int> in_columns) {
	int caret = 0;
	for (const int column : in_columns) {
		in_edit->set_caret_column(column, caret == 0, caret);
		caret++;
	}
}

void paste_from_clipboard(DisplaySystemMock *in_display, TextEdit *in_edit, const String &in_text) {
	in_display->clipboard_set(in_text);
	in_edit->paste();
}

// Makes an edit read-only until the end of the scope. The editable flag only gates user input.
class ReadOnlyScope {
	TextEdit *edit;

public:
	explicit ReadOnlyScope(TextEdit *in_edit) :
			edit(in_edit) {
		edit->set_editable(false);
	}
	~ReadOnlyScope() { edit->set_editable(true); }
	ReadOnlyScope(const ReadOnlyScope &) = delete;
	ReadOnlyScope &operator=(const ReadOnlyScope &) = delete;
};

// The undo history: the version counters and whether undo and redo are available.
struct History {
	int version;
	int saved_version;
	bool can_undo;
	bool can_redo;
};

void expect_history(const TextEdit *in_edit, const History &in_history) {
	CHECK(in_edit->get_version() == in_history.version);
	CHECK(in_edit->get_saved_version() == in_history.saved_version);
	CHECK(in_edit->has_undo() == in_history.can_undo);
	CHECK(in_edit->has_redo() == in_history.can_redo);
}

// A mouse event needs a laid-out control, so the edit gets a size first.
void size_for_mouse(TextEdit *in_edit) {
	in_edit->set_size(Size2(200, 200));
}

// Empties both clipboards and checks that nothing is left in the primary one.
void empty_clipboards(DisplaySystemMock *in_display) {
	in_display->clipboard_set("");
	in_display->clipboard_set_primary("");
	CHECK(in_display->clipboard_get_primary() == "");
}

// Moves each caret to a (line, column) without scrolling the view.
void move_carets(TextEdit *in_edit, std::initializer_list<Vector2i> in_positions) {
	int caret = 0;
	for (const Vector2i &position : in_positions) {
		in_edit->set_caret_line(position.x, false, true, -1, caret);
		in_edit->set_caret_column(position.y, false, caret);
		caret++;
	}
}

// A narrow edit that wraps at word boundaries, filled with the text.
void fill_narrow_wrapped(TextEdit *in_edit, const String &in_text) {
	in_edit->set_line_wrapping_mode(TextEdit::LineWrappingMode::LINE_WRAPPING_BOUNDARY);
	in_edit->set_size(Size2(110, 100));
	in_edit->set_text(in_text);
}

// A boolean property with the pair of calls that set and read it.
struct FlagProperty {
	const char *name;
	void (TextEdit::*set)(bool);
	bool (TextEdit::*get)() const;
};

// Gutter widths add up, and the total keeps a 2 unit margin once.
void expect_gutters(const TextEdit *in_edit, int in_count, int in_width_sum) {
	CHECK(in_edit->get_gutter_count() == in_count);
	CHECK(in_edit->get_total_gutter_width() == in_width_sum + 2);
}

// One valid (line, gutter) slot and four that are out of range.
struct GutterSlot {
	int line;
	int gutter;
	bool valid;
};

constexpr GutterSlot GUTTER_SLOTS[] = { { 1, 0, true }, { 0, -1, false }, { 0, 2, false }, { 2, 0, false }, { -1, 0, false } };

void hover_at(const Point2 &in_position) {
	SEND_GUI_MOUSE_MOTION_EVENT(in_position, MouseButtonMask::NONE, Key::NONE);
}

void click_at(const Point2 &in_position) {
	SEND_GUI_MOUSE_BUTTON_EVENT(in_position, MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE);
}

void expect_hovered_gutter(const TextEdit *in_edit, int in_gutter, int in_line) {
	CHECK(in_edit->get_hovered_gutter() == Vector2i(in_gutter, in_line));
}

// The lines a viewport shows: its first and last full line, and the wrap index of the last one.
struct VisibleRange {
	int first;
	int last;
	int last_wrap = 0;
};

void expect_range(const TextEdit *in_edit, const VisibleRange &in_range) {
	CHECK(in_edit->get_first_visible_line() == in_range.first);
	CHECK(in_edit->get_last_full_visible_line() == in_range.last);
	CHECK(in_edit->get_last_full_visible_line_wrap_index() == in_range.last_wrap);
}

// The scroll is compared as it is, or rounded down when the caller only cares about the line.
void expect_view_exact(const TextEdit *in_edit, const VisibleRange &in_range, double in_scroll) {
	CHECK(in_edit->get_first_visible_line() == in_range.first);
	CHECK(Math::is_equal_approx(in_edit->get_v_scroll(), in_scroll));
	CHECK(in_edit->get_last_full_visible_line() == in_range.last);
	CHECK(in_edit->get_last_full_visible_line_wrap_index() == in_range.last_wrap);
}

void expect_view(const TextEdit *in_edit, const VisibleRange &in_range, double in_scroll) {
	CHECK(in_edit->get_first_visible_line() == in_range.first);
	CHECK(Math::is_equal_approx(Math::floor(in_edit->get_v_scroll()), in_scroll));
	CHECK(in_edit->get_last_full_visible_line() == in_range.last);
	CHECK(in_edit->get_last_full_visible_line_wrap_index() == in_range.last_wrap);
}

// Lines and wrap indexes outside the document are refused and leave the view alone.
void request_invalid_positions(TextEdit *in_edit, void (TextEdit::*in_request)(int, int)) {
	MUTE_ERROR_PRINTING;
	for (const Vector2i &position : { Vector2i(-1, 0), Vector2i(500, 0), Vector2i(0, -1), Vector2i(0, 500) }) {
		(in_edit->*in_request)(position.x, position.y);
	}
	UNMUTE_ERROR_PRINTING;
}

void scroll_wheel(MouseButton in_button) {
	SEND_GUI_MOUSE_BUTTON_EVENT(Point2i(10, 10), in_button, MouseButtonMask::NONE, Key::NONE);
}

// Smooth scrolling moves on the internal step, so a wheel turn and its reverse need one each.
void expect_wheel_round_trip(TextEdit *in_edit) {
	const int start = in_edit->get_v_scroll();
	scroll_wheel(MouseButton::WHEEL_DOWN);
	in_edit->notification(TextEdit::NOTIFICATION_INTERNAL_STEP);
	CHECK(in_edit->get_v_scroll() >= start);
	scroll_wheel(MouseButton::WHEEL_UP);
	in_edit->notification(TextEdit::NOTIFICATION_INTERNAL_STEP);
	CHECK(Math::is_equal_approx(in_edit->get_v_scroll(), double(start)));
}

// A key action that moves the caret and the view. The scroll position equals the first line.
struct PageStep {
	const char *action;
	int caret_line;
	int first;
	int last;
	bool exact_scroll;
};

template <size_t N>
void run_page_steps(TextEdit *in_edit, const PageStep (&in_steps)[N]) {
	for (const PageStep &step : in_steps) {
		INFO("action " << step.action);
		SEND_GUI_ACTION(step.action);
		EXPECT_INPUT_HANDLED(in_edit);
		EXPECT_CARET_LINE(in_edit, step.caret_line);
		if (step.exact_scroll) {
			expect_view_exact(in_edit, { step.first, step.last }, step.first);
		} else {
			expect_view(in_edit, { step.first, step.last }, step.first);
		}
		CHECK(in_edit->get_caret_wrap_index() == 0);
	}
}

TEST_CASE("[Stage][TextEdit] text entry") {
#if !defined(PHYSICS_PLANAR_DISABLED) || !defined(PHYSICS_SPATIAL_DISABLED)
	Stage::get_singleton()->get_root()->set_physics_object_picking(false);
#endif // !defined(PHYSICS_PLANAR_DISABLED) || !defined(PHYSICS_SPATIAL_DISABLED)
	TextEdit *text_edit = heap_new(TextEdit);
	Stage::get_singleton()->get_root()->add_child(text_edit);
	text_edit->grab_focus();

	SUBCASE("[TextEdit] text entry") {
		WATCH_TEXT_SIGNALS(text_edit);

		Array lines_edited_args = { { 0, 0 }, { 0, 0 } };

		SUBCASE("[TextEdit] clear and set text") {
			// "text_changed" should not be emitted on clear / set.
			text_edit->clear();
			deliver_messages();
			EXPECT_TEXT(text_edit, "");
			EXPECT_CARET_COLUMN(text_edit, 0);
			CHECK(text_edit->get_line_count() == 1);
			EXPECT_EDIT_EMITTED(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			text_edit->set_text("test text");
			deliver_messages();
			EXPECT_TEXT(text_edit, "test text");
			EXPECT_CARET_COLUMN(text_edit, 0);
			CHECK(text_edit->get_line_count() == 1);
			EXPECT_EDIT_EMITTED(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_CHANGED);

			text_edit->clear();
			deliver_messages();
			EXPECT_TEXT(text_edit, "");
			EXPECT_CARET_COLUMN(text_edit, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Can undo / redo words when editable.
			text_edit->undo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "test text");
			EXPECT_CARET_COLUMN(text_edit, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET | SIGNAL_CARET_CHANGED);

			text_edit->redo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "");
			EXPECT_CARET_COLUMN(text_edit, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET | SIGNAL_CARET_CHANGED);

			// Cannot undo when not-editable but should still clear.
			text_edit->undo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "test text");
			EXPECT_CARET_COLUMN(text_edit, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET | SIGNAL_CARET_CHANGED);

			// Can clear even if not editable.
			{
				ReadOnlyScope read_only(text_edit);

				Array lines_edited_clear_args = { { 0, 0 } };

				text_edit->clear();
				deliver_messages();
				EXPECT_TEXT(text_edit, "");
				EXPECT_CARET_COLUMN(text_edit, 0);
				EXPECT_EDIT_EMITTED(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED, lines_edited_clear_args);
				EXPECT_SILENT(SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			}

			text_edit->undo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "");
			EXPECT_CARET_COLUMN(text_edit, 0);
			EXPECT_SILENT(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Can still undo set_text.
			{
				ReadOnlyScope read_only(text_edit);

				text_edit->set_text("test text");
				deliver_messages();
				EXPECT_TEXT(text_edit, "test text");
				EXPECT_CARET_COLUMN(text_edit, 0);
				EXPECT_EDIT_EMITTED(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_CARET_CHANGED, lines_edited_args);
				EXPECT_SILENT(SIGNAL_TEXT_CHANGED);

			}

			text_edit->undo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "");
			EXPECT_CARET_COLUMN(text_edit, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET | SIGNAL_CARET_CHANGED);

			// Any selections are removed.
			text_edit->set_text("test text");
			deliver_messages();
			text_edit->select_all();
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			deliver_messages();
			EXPECT_TEXT(text_edit, "test text");
			EXPECT_CARET_COLUMN(text_edit, 9);
			EXPECT_SELECTED(text_edit);
			EXPECT_EDIT_EMITTED(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_CHANGED);

			text_edit->set_text("test");
			deliver_messages();
			EXPECT_TEXT(text_edit, "test");
			EXPECT_CARET_COLUMN(text_edit, 0);
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_EDIT_EMITTED(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_CHANGED);

			text_edit->select_all();
			deliver_messages();
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SELECTED(text_edit);

			text_edit->clear();
			deliver_messages();
			EXPECT_TEXT(text_edit, "");
			EXPECT_CARET_COLUMN(text_edit, 0);
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_EDIT_EMITTED(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_CHANGED);
		}

		SUBCASE("[TextEdit] insert text") {
			// insert_text is 0 indexed.
			MUTE_ERROR_PRINTING;
			text_edit->insert_text("test", 1, 0);
			UNMUTE_ERROR_PRINTING;
			deliver_messages();
			EXPECT_TEXT(text_edit, "");
			EXPECT_SILENT(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Insert text when there is no text.
			lines_edited_args = { { 0, 0 } };

			text_edit->insert_text("tes", 0, 0);
			deliver_messages();
			EXPECT_TEXT(text_edit, "tes");
			EXPECT_CARET(text_edit, 0, 3);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);

			// Insert multiple lines.
			lines_edited_args = { { 0, 1 } };

			text_edit->insert_text("t\ninserting text", 0, 3);
			deliver_messages();
			EXPECT_TEXT(text_edit, "test\ninserting text");
			EXPECT_CARET(text_edit, 1, 14);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);

			// Can insert even if not editable.
			lines_edited_args = { { 1, 1 } };

			{
				ReadOnlyScope read_only(text_edit);
				text_edit->insert_text("mid", 1, 2);
				deliver_messages();
				EXPECT_TEXT(text_edit, "test\ninmidserting text");
				EXPECT_CARET(text_edit, 1, 17);
				EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
				EXPECT_SILENT(SIGNAL_TEXT_SET);
			}

			// Undo insert.
			text_edit->undo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "test\ninserting text");
			EXPECT_CARET(text_edit, 1, 14);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);

			// Redo insert.
			text_edit->redo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "test\ninmidserting text");
			EXPECT_CARET(text_edit, 1, 17);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);

			// Insert offsets carets after the edit.
			add_carets(text_edit, { { 1, 1 }, { 1, 4 } });
			text_edit->select(1, 4, 1, 6, 2);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 1, 2 } };

			text_edit->insert_text("\n ", 1, 2);
			deliver_messages();
			EXPECT_TEXT(text_edit, "test\nin\n midserting text");
			EXPECT_CARET_COUNT(text_edit, 3);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 2, 16);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 1);
			EXPECT_SELECTION_AT(text_edit, 2, 2, 3, 2, 5);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);
			reset_carets(text_edit);

			// Insert text outside of selections.
			text_edit->set_text("test text");
			text_edit->add_caret(0, 8);
			select_spans(text_edit, { { 0, 1, 0, 4 }, { 0, 4, 0, 8 } });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 0, 0 } };

			text_edit->insert_text("a", 0, 4, true, false);
			deliver_messages();
			EXPECT_TEXT(text_edit, "testa text");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_SELECTION_AT(text_edit, 0, 0, 1, 0, 4);
			EXPECT_SELECTION_AT(text_edit, 1, 0, 5, 0, 9);

			// Insert text to beginning of selections.
			text_edit->set_text("test text");
			text_edit->add_caret(0, 8);
			select_spans(text_edit, { { 0, 1, 0, 4 }, { 0, 4, 0, 8 } });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 0, 0 } };

			text_edit->insert_text("a", 0, 4, false, false);
			deliver_messages();
			EXPECT_TEXT(text_edit, "testa text");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_SELECTION_AT(text_edit, 0, 0, 1, 0, 4);
			EXPECT_SELECTION_AT(text_edit, 1, 0, 4, 0, 9);

			// Insert text to end of selections.
			text_edit->set_text("test text");
			text_edit->add_caret(0, 8);
			select_spans(text_edit, { { 0, 1, 0, 4 }, { 0, 4, 0, 8 } });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 0, 0 } };

			text_edit->insert_text("a", 0, 4, true, true);
			deliver_messages();
			EXPECT_TEXT(text_edit, "testa text");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_SELECTION_AT(text_edit, 0, 0, 1, 0, 5);
			EXPECT_SELECTION_AT(text_edit, 1, 0, 5, 0, 9);

			// Insert text inside of selections.
			text_edit->set_text("test text");
			text_edit->add_caret(0, 8);
			select_spans(text_edit, { { 0, 1, 0, 4 }, { 0, 4, 0, 8 } });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 0, 0 } };

			text_edit->insert_text("a", 0, 4, false, true);
			deliver_messages();
			EXPECT_TEXT(text_edit, "testa text");
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_SELECTION_AT(text_edit, 0, 0, 1, 0, 9);
		}

		SUBCASE("[TextEdit] remove text") {
			lines_edited_args = { { 0, 0 }, { 0, 2 } };

			text_edit->set_text("test\nremoveing text\nthird line");
			deliver_messages();
			EXPECT_EDIT_EMITTED(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_CHANGED);

			// remove_text is 0 indexed.
			MUTE_ERROR_PRINTING;
			text_edit->remove_text(3, 0, 3, 4);
			UNMUTE_ERROR_PRINTING;
			deliver_messages();
			EXPECT_TEXT(text_edit, "test\nremoveing text\nthird line");
			EXPECT_SILENT(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Remove multiple lines.
			place_caret(text_edit, 2, 10);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 2, 1 } };

			text_edit->remove_text(1, 9, 2, 2);
			deliver_messages();
			EXPECT_TEXT(text_edit, "test\nremoveingird line");
			EXPECT_CARET(text_edit, 1, 17);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);

			// Can remove even if not editable.
			lines_edited_args = { { 1, 1 } };

			{
				ReadOnlyScope read_only(text_edit);
				text_edit->remove_text(1, 5, 1, 6);
				deliver_messages();
				EXPECT_TEXT(text_edit, "test\nremovingird line");
				EXPECT_CARET(text_edit, 1, 16);
				EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
				EXPECT_SILENT(SIGNAL_TEXT_SET);
			}

			// Undo remove.
			text_edit->undo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "test\nremoveingird line");
			EXPECT_CARET(text_edit, 1, 17);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);

			// Redo remove.
			text_edit->redo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "test\nremovingird line");
			EXPECT_CARET(text_edit, 1, 16);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);

			// Remove collapses carets and offsets carets after the edit.
			place_caret(text_edit, 1, 9);
			text_edit->add_caret(1, 10);
			text_edit->select(1, 10, 1, 13, 1);
			add_carets(text_edit, { { 1, 14 }, { 1, 2 } });
			deliver_messages();
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);

			text_edit->remove_text(1, 8, 1, 11);
			deliver_messages();
			EXPECT_TEXT(text_edit, "test\nremoving line");
			// Caret 0 was merged into the selection.
			EXPECT_CARET_COUNT(text_edit, 3);
			EXPECT_SELECTION_AT(text_edit, 0, 1, 8, 1, 10);
			EXPECT_CARET_AT(text_edit, 1, 1, 11);
			EXPECT_CARET_AT(text_edit, 2, 1, 2);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);
			text_edit->remove_secondary_carets();
		}

		SUBCASE("[TextEdit] set and get line") {
			// Set / Get line is 0 indexed.
			text_edit->set_line(1, "test");
			deliver_messages();
			EXPECT_TEXT(text_edit, "");
			EXPECT_SILENT(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			text_edit->set_line(0, "test");
			deliver_messages();
			EXPECT_TEXT(text_edit, "test");
			EXPECT_LINE(text_edit, 0, "test");
			EXPECT_LINE(text_edit, 1, "");
			CHECK(text_edit->get_line_count() == 1);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET | SIGNAL_CARET_CHANGED);

			// Setting to a longer line, caret and selections should be preserved.
			text_edit->select_all();
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			text_edit->set_line(0, "test text");
			deliver_messages();
			EXPECT_LINE(text_edit, 0, "test text");
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "test");
			CHECK(text_edit->get_selection_origin_column() == 0);
			EXPECT_CARET_COLUMN(text_edit, 4);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET | SIGNAL_CARET_CHANGED);

			// Setting to a shorter line, selection and caret should be adjusted. Also works if not editable.
			{
				ReadOnlyScope read_only(text_edit);
				text_edit->set_line(0, "te");
				deliver_messages();
				EXPECT_LINE(text_edit, 0, "te");
				EXPECT_SELECTED(text_edit);
				EXPECT_SELECTED_TEXT(text_edit, "te");
				EXPECT_CARET_COLUMN(text_edit, 2);
				EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
				EXPECT_SILENT(SIGNAL_TEXT_SET);
			}

			// Undo / redo should work.
			text_edit->undo();
			deliver_messages();
			EXPECT_LINE(text_edit, 0, "test text");
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "test");
			EXPECT_CARET_COLUMN(text_edit, 4);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);

			text_edit->redo();
			deliver_messages();
			EXPECT_LINE(text_edit, 0, "te");
			EXPECT_SELECTED(text_edit);
			EXPECT_CARET_COLUMN(text_edit, 2);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);

			// Out of range.
			MUTE_ERROR_PRINTING;
			text_edit->set_line(-1, "test");
			deliver_messages();
			EXPECT_LINE(text_edit, 0, "te");
			EXPECT_SILENT(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			text_edit->set_line(1, "test");
			deliver_messages();
			EXPECT_LINE(text_edit, 0, "te");
			EXPECT_SILENT(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			UNMUTE_ERROR_PRINTING;

			// Both ends of selection are adjusted and deselects.
			text_edit->set_text("test text");
			text_edit->select(0, 8, 0, 6);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			text_edit->set_line(0, "test");
			deliver_messages();
			EXPECT_LINE(text_edit, 0, "test");
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_CARET_COLUMN(text_edit, 4);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);

			// Multiple carets adjust to keep visual position.
			text_edit->set_text("test text");
			text_edit->set_caret_column(2);
			add_carets(text_edit, { { 0, 0 }, { 0, 1 }, { 0, 6 } });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			text_edit->set_line(0, "\tset line");
			deliver_messages();
			EXPECT_LINE(text_edit, 0, "\tset line");
			EXPECT_CARET_COUNT(text_edit, 3);
			EXPECT_NOT_SELECTED(text_edit);
			// In the default font these are the same positions. The caret at index 2 took the place of a merged one.
			const int merged_columns[] = { 1, 0, 4 };
			for (int caret = 0; caret < 3; caret++) {
				CHECK(text_edit->get_caret_column(caret) == merged_columns[caret]);
			}
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);
			text_edit->remove_secondary_carets();

			// Insert multiple lines.
			text_edit->set_text("test text\nsecond line");
			text_edit->add_caret(1, 6);
			text_edit->set_caret_column(5);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 0, 0 }, { 0, 1 } };

			text_edit->set_line(0, "multiple\nlines");
			deliver_messages();
			EXPECT_TEXT(text_edit, "multiple\nlines\nsecond line");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_NOT_SELECTED(text_edit);
			CHECK(text_edit->get_caret_line(0) == 0);
			CHECK(text_edit->get_caret_column(0) == 3); // In the default font, this is the same position.
			EXPECT_CARET_AT(text_edit, 1, 2, 6);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);
			text_edit->remove_secondary_carets();
		}

		SUBCASE("[TextEdit] swap lines") {
			lines_edited_args = { { 0, 0 }, { 0, 1 } };

			text_edit->set_text("testing\nswap");
			deliver_messages();
			EXPECT_TEXT(text_edit, "testing\nswap");
			EXPECT_EDIT_EMITTED(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_CHANGED);

			text_edit->set_caret_column(text_edit->get_line(0).length());
			deliver_messages();
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			// Emitted twice for each line.
			lines_edited_args = { { 0, 0 }, { 0, 0 }, { 1, 1 }, { 1, 1 } };

			// Order does not matter. Works when not editable.
			{
				ReadOnlyScope read_only(text_edit);
				text_edit->swap_lines(1, 0);
				deliver_messages();
				EXPECT_TEXT(text_edit, "swap\ntesting");
				EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
				EXPECT_SILENT(SIGNAL_TEXT_SET);
			}

			// Single undo/redo action.
			text_edit->undo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "testing\nswap");
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, reverse_nested(lines_edited_args));
			EXPECT_SILENT(SIGNAL_TEXT_SET);

			text_edit->redo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "swap\ntesting");
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);

			// Out of range.
			MUTE_ERROR_PRINTING;
			text_edit->swap_lines(-1, 0);
			EXPECT_TEXT(text_edit, "swap\ntesting");
			text_edit->swap_lines(0, -1);
			EXPECT_TEXT(text_edit, "swap\ntesting");
			text_edit->swap_lines(2, 0);
			EXPECT_TEXT(text_edit, "swap\ntesting");
			text_edit->swap_lines(0, 2);
			EXPECT_TEXT(text_edit, "swap\ntesting");
			deliver_messages();
			EXPECT_SILENT(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			UNMUTE_ERROR_PRINTING;

			// Carets are also swapped.
			place_caret(text_edit, 0, 2);
			text_edit->select(0, 0, 0, 2);
			text_edit->add_caret(1, 6);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 1, 1 }, { 1, 1 }, { 0, 0 }, { 0, 0 } };

			text_edit->swap_lines(0, 1);
			deliver_messages();
			EXPECT_TEXT(text_edit, "testing\nswap");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_SELECTION_AT(text_edit, 0, 1, 0, 1, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 0, 6);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);
			text_edit->remove_secondary_carets();

			// Swap non adjacent lines.
			text_edit->insert_line_at(1, "new line");
			place_caret(text_edit, 1, 5);
			deliver_messages();
			EXPECT_TEXT(text_edit, "testing\nnew line\nswap");
			DROP_SIGNALS(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 2, 2 }, { 2, 2 }, { 0, 0 }, { 0, 0 } };

			text_edit->swap_lines(0, 2);
			deliver_messages();
			EXPECT_TEXT(text_edit, "swap\nnew line\ntesting");
			EXPECT_CARET(text_edit, 1, 5);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET | SIGNAL_CARET_CHANGED);
		}

		SUBCASE("[TextEdit] insert line at") {
			lines_edited_args = { { 0, 0 }, { 0, 1 } };

			text_edit->set_text("testing\nswap");
			deliver_messages();
			EXPECT_TEXT(text_edit, "testing\nswap");
			EXPECT_EDIT_EMITTED(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_CHANGED);

			text_edit->select_all();
			deliver_messages();
			EXPECT_SELECTED(text_edit);
			CHECK(text_edit->get_selection_from_line() == 0);
			CHECK(text_edit->get_selection_to_line() == 1);
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);

			// Insert line at inserts a line before and moves caret and selection. Works when not editable.
			{
				ReadOnlyScope read_only(text_edit);
				lines_edited_args = { { 0, 1 } };
				text_edit->insert_line_at(0, "new");
				deliver_messages();
				EXPECT_TEXT(text_edit, "new\ntesting\nswap");
				EXPECT_CARET(text_edit, 2, text_edit->get_line(2).size() - 1);
				EXPECT_SELECTED(text_edit);
				EXPECT_SELECTION_SPAN(text_edit, 1, 0, 2, 4);
				EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
				EXPECT_SILENT(SIGNAL_TEXT_SET);
			}

			// Can undo/redo as single action.
			text_edit->undo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "testing\nswap");
			EXPECT_SELECTED(text_edit);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, reverse_nested(lines_edited_args));
			EXPECT_SILENT(SIGNAL_TEXT_SET);

			text_edit->redo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "new\ntesting\nswap");
			EXPECT_SELECTED(text_edit);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);

			// Adding inside selection extends selection.
			text_edit->select_all();
			deliver_messages();
			EXPECT_SELECTED(text_edit);
			CHECK(text_edit->get_selection_from_line() == 0);
			CHECK(text_edit->get_selection_to_line() == 2);
			EXPECT_SILENT(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 2, 3 } };

			text_edit->insert_line_at(2, "after");
			deliver_messages();
			EXPECT_TEXT(text_edit, "new\ntesting\nafter\nswap");
			EXPECT_CARET(text_edit, 3, text_edit->get_line(3).size() - 1);
			EXPECT_SELECTED(text_edit);
			CHECK(text_edit->get_selection_from_line() == 0);
			CHECK(text_edit->get_selection_to_line() == 3);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);

			// Out of range.
			MUTE_ERROR_PRINTING;
			text_edit->insert_line_at(-1, "after");
			EXPECT_TEXT(text_edit, "new\ntesting\nafter\nswap");
			text_edit->insert_line_at(4, "after");
			EXPECT_TEXT(text_edit, "new\ntesting\nafter\nswap");
			deliver_messages();
			EXPECT_SILENT(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			UNMUTE_ERROR_PRINTING;

			// Can insert multiple lines.
			text_edit->select(0, 1, 2, 2);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 2, 4 } };

			text_edit->insert_line_at(2, "multiple\nlines");
			deliver_messages();
			EXPECT_TEXT(text_edit, "new\ntesting\nmultiple\nlines\nafter\nswap");
			EXPECT_SELECTION(text_edit, 0, 1, 4, 2);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);
		}

		SUBCASE("[TextEdit] remove line at") {
			lines_edited_args = { { 0, 0 }, { 0, 5 } };
			text_edit->set_text("testing\nremove line at\n\tremove\nlines\n\ntest");
			deliver_messages();
			EXPECT_TEXT(text_edit, "testing\nremove line at\n\tremove\nlines\n\ntest");
			EXPECT_EDIT_EMITTED(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_CHANGED);

			// Remove line handles multiple carets.
			place_caret(text_edit, 2, 0);
			add_selected_caret(text_edit, { 2, 1 }, { 2, 7 });
			add_carets(text_edit, { { 3, 1 }, { 4, 5 }, { 1, 5 } });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 3, 2 } };

			text_edit->remove_line_at(2, true);
			deliver_messages();
			EXPECT_TEXT(text_edit, "testing\nremove line at\nlines\n\ntest");
			EXPECT_CARET_COUNT(text_edit, 5);
			CHECK_FALSE(text_edit->has_selection(0)); // Same line.
			EXPECT_CARET_AT(text_edit, 0, 2, 0);
			CHECK(text_edit->has_selection(1)); // Same line, clamped.
			EXPECT_CARET_AT(text_edit, 1, 2, 5);
			CHECK(text_edit->get_selection_origin_line(1) == 2);
			CHECK(text_edit->get_selection_origin_column(1) == 3); // In the default font, this is the same position.
			CHECK_FALSE(text_edit->has_selection(2)); // Moved up.
			EXPECT_CARET_AT(text_edit, 2, 2, 1);
			CHECK_FALSE(text_edit->has_selection(3)); // Moved up.
			EXPECT_CARET_AT(text_edit, 3, 3, 0);
			CHECK_FALSE(text_edit->has_selection(4)); // Didn't move.
			EXPECT_CARET_AT(text_edit, 4, 1, 5);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);
			text_edit->remove_secondary_carets();

			// Remove first line.
			place_caret(text_edit, 0, 5);
			text_edit->add_caret(4, 4);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 1, 0 } };

			text_edit->remove_line_at(0, false);
			deliver_messages();
			EXPECT_TEXT(text_edit, "remove line at\nlines\n\ntest");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_AT(text_edit, 1, 3, 4);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);
			text_edit->remove_secondary_carets();

			// Remove empty line.
			place_caret(text_edit, 2, 0);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 3, 2 } };

			text_edit->remove_line_at(2, false);
			deliver_messages();
			EXPECT_TEXT(text_edit, "remove line at\nlines\ntest");
			EXPECT_CARET_AT(text_edit, 0, 1, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);

			// Remove last line.
			place_caret(text_edit, 2, 2);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 2, 1 } };

			text_edit->remove_line_at(2, true);
			deliver_messages();
			EXPECT_TEXT(text_edit, "remove line at\nlines");
			EXPECT_CARET_AT(text_edit, 0, 1, 5);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);

			// Out of bounds.
			place_caret(text_edit, 0, 2);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			MUTE_ERROR_PRINTING
			text_edit->remove_line_at(2, true);
			UNMUTE_ERROR_PRINTING
			deliver_messages();
			EXPECT_TEXT(text_edit, "remove line at\nlines");
			EXPECT_CARET_AT(text_edit, 0, 0, 2);
			EXPECT_SILENT(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Remove regular line with move caret up and not editable.
			{
				ReadOnlyScope read_only(text_edit);
				place_caret(text_edit, 1, 2);
				deliver_messages();
				DROP_SIGNALS(SIGNAL_CARET_CHANGED);
				lines_edited_args = { { 1, 0 } };

				text_edit->remove_line_at(1, false);
				deliver_messages();
				EXPECT_TEXT(text_edit, "remove line at");
				CHECK(text_edit->get_caret_line(0) == 0);
				CHECK(text_edit->get_caret_column(0) == 1); // In the default font, this is the same position.
				EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
				EXPECT_SILENT(SIGNAL_TEXT_SET);
			}

			// Undo.
			text_edit->undo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "remove line at\nlines");
			EXPECT_CARET_AT(text_edit, 0, 1, 2);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, reverse_nested(lines_edited_args));
			EXPECT_SILENT(SIGNAL_TEXT_SET);

			// Redo.
			text_edit->redo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "remove line at");
			EXPECT_CARET_AT(text_edit, 0, 0, 1);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);

			// Remove only line removes line content.
			place_caret(text_edit, 0, 10);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 0, 0 } };

			text_edit->remove_line_at(0);
			deliver_messages();
			EXPECT_TEXT(text_edit, "");
			CHECK(text_edit->get_line_count() == 1);
			EXPECT_CARET_AT(text_edit, 0, 0, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);
		}

		SUBCASE("[TextEdit] insert text at caret") {
			lines_edited_args = { { 0, 1 } };

			// Insert text at caret can insert multiple lines.
			text_edit->insert_text_at_caret("testing\nswap");
			deliver_messages();
			EXPECT_TEXT(text_edit, "testing\nswap");
			EXPECT_CARET(text_edit, 1, text_edit->get_line(1).size() - 1);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);

			// Text is inserted at caret.
			text_edit->set_caret_line(0, false);
			text_edit->set_caret_column(2);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			lines_edited_args = { { 0, 0 } };
			text_edit->insert_text_at_caret("mid");
			deliver_messages();
			EXPECT_TEXT(text_edit, "temidsting\nswap");
			EXPECT_CARET(text_edit, 0, 5);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);

			// Selections are deleted then text is inserted. It also works even if not editable.
			text_edit->select(0, 0, 0, text_edit->get_line(0).length());
			EXPECT_SELECTED(text_edit);
			lines_edited_args = { { 0, 0 }, { 0, 0 } };

			{
				ReadOnlyScope read_only(text_edit);
				text_edit->insert_text_at_caret("new line");
				deliver_messages();
				EXPECT_TEXT(text_edit, "new line\nswap");
				EXPECT_CARET(text_edit, 0, text_edit->get_line(0).size() - 1);
				EXPECT_NOT_SELECTED(text_edit);
				EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
				EXPECT_SILENT(SIGNAL_TEXT_SET);
			}

			// Undo restores text and selection.
			text_edit->undo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "temidsting\nswap");
			EXPECT_CARET(text_edit, 0, text_edit->get_line(0).length());
			EXPECT_SELECTED(text_edit);
			EXPECT_ORIGIN(text_edit, 0, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);

			text_edit->redo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "new line\nswap");
			EXPECT_CARET(text_edit, 0, 8);
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_TEXT_SET);
		}

		UNWATCH_TEXT_SIGNALS(text_edit);
	}

	SUBCASE("[TextEdit] indent level") {
		// A tab counts as one column but as many indent levels as the tab size.
		const struct {
			const char *line;
			int tab_size;
			int indent_level;
			int first_non_whitespace;
		} rows[] = { { "", 4, 0, 0 }, { "a", 4, 0, 0 }, { "\t", 4, 4, 1 }, { "\t", 8, 8, 1 }, { "\t a", 8, 9, 2 } };
		for (const auto &row : rows) {
			text_edit->set_line(0, row.line);
			text_edit->set_tab_size(row.tab_size);
			CHECK(text_edit->get_indent_level(0) == row.indent_level);
			CHECK(text_edit->get_first_non_whitespace_column(0) == row.first_non_whitespace);
		}
	}

	SUBCASE("[TextEdit] selection") {
		WATCH_TEXT_SIGNALS(text_edit);

		SUBCASE("[TextEdit] select all") {
			// Select when there is no text does not select.
			text_edit->select_all();
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_SELECTION_SPAN(text_edit, 0, 0, 0, 0);
			EXPECT_SELECTED_TEXT(text_edit, "");

			// Select all selects all text.
			text_edit->set_text("test\nselection");
			SEND_GUI_ACTION("ui_text_select_all");
			EXPECT_INPUT_HANDLED(text_edit);
			deliver_messages();
			EXPECT_SELECTED_TEXT(text_edit, "test\nselection");
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTION_SPAN(text_edit, 0, 0, 1, 9);
			CHECK(text_edit->get_selection_mode() == TextEdit::SelectionMode::SELECTION_MODE_SHIFT);
			CHECK(text_edit->is_caret_after_selection_origin());
			EXPECT_CARET(text_edit, 1, 9);
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);

			// Cannot select when disabled.
			place_caret(text_edit, 0, 0);
			text_edit->set_selecting_enabled(false);
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "");
			EXPECT_CARET(text_edit, 0, 0);

			text_edit->select_all();
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "");
			EXPECT_CARET(text_edit, 0, 0);
		}

		SUBCASE("[TextEdit] select word under caret") {
			text_edit->set_text("\ntest   test\ntest   test");

			place_caret(text_edit, 1, 0);

			add_carets(text_edit, { { 2, 0 }, { 2, 2 } });
			EXPECT_CARET_COUNT(text_edit, 3);

			deliver_messages();

			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Select word under caret with multiple carets.
			text_edit->select_word_under_caret();
			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "test");
			EXPECT_SELECTION_SPAN_AT(text_edit, 0, 1, 0, 1, 4);
			EXPECT_CARET_AT(text_edit, 0, 1, 4);

			EXPECT_SELECTED_AT(text_edit, 1);
			EXPECT_SELECTED_TEXT_AT(text_edit, 1, "test");
			EXPECT_SELECTION_SPAN_AT(text_edit, 1, 2, 0, 2, 4);
			EXPECT_CARET_AT(text_edit, 1, 2, 4);

			EXPECT_CARET_COUNT(text_edit, 2);

			// Select word under caret disables selection if there is already a selection.
			text_edit->select_word_under_caret();
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "");

			SEND_GUI_ACTION("ui_text_select_word_under_caret");
			EXPECT_INPUT_HANDLED(text_edit);
			deliver_messages();
			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "test");
			EXPECT_SELECTION_SPAN_AT(text_edit, 0, 1, 0, 1, 4);
			EXPECT_CARET_AT(text_edit, 0, 1, 4);

			EXPECT_SELECTED_AT(text_edit, 1);
			EXPECT_SELECTED_TEXT_AT(text_edit, 1, "test");
			EXPECT_SELECTION_SPAN_AT(text_edit, 1, 2, 0, 2, 4);
			EXPECT_CARET_AT(text_edit, 1, 2, 4);

			EXPECT_SELECTED_TEXT(text_edit, "test\ntest");
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);

			// Cannot select when disabled.
			text_edit->set_selecting_enabled(false);
			text_edit->select_word_under_caret();
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "");
			EXPECT_CARET_AT(text_edit, 0, 1, 4);
			EXPECT_CARET_AT(text_edit, 1, 2, 4);
			EXPECT_SILENT(SIGNAL_CARET_CHANGED);
			text_edit->set_selecting_enabled(true);

			// Select word under caret when there is no word does not select.
			move_carets(text_edit, { { 1, 5 }, { 2, 5 } });

			text_edit->select_word_under_caret();
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "");

			text_edit->select_word_under_caret();
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "");
			EXPECT_CARET_AT(text_edit, 0, 1, 5);
			EXPECT_CARET_AT(text_edit, 1, 2, 5);
			EXPECT_SILENT(SIGNAL_CARET_CHANGED);
		}

		SUBCASE("[TextEdit] add selection for next occurrence") {
			text_edit->set_text("\ntest   other_test\nrandom   test\nword test word nonrandom");
			place_caret(text_edit, 1, 0);

			// First selection made by the implicit select_word_under_caret call.
			text_edit->add_selection_for_next_occurrence();
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "test");
			EXPECT_SELECTION_SPAN_AT(text_edit, 0, 1, 0, 1, 4);
			EXPECT_CARET_AT(text_edit, 0, 1, 4);

			text_edit->add_selection_for_next_occurrence();
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_SELECTED_TEXT_AT(text_edit, 1, "test");
			EXPECT_SELECTION_SPAN_AT(text_edit, 1, 1, 13, 1, 17);
			EXPECT_CARET_AT(text_edit, 1, 1, 17);

			text_edit->add_selection_for_next_occurrence();
			EXPECT_CARET_COUNT(text_edit, 3);
			EXPECT_SELECTED_TEXT_AT(text_edit, 2, "test");
			EXPECT_SELECTION_SPAN_AT(text_edit, 2, 2, 9, 2, 13);
			EXPECT_CARET_AT(text_edit, 2, 2, 13);

			text_edit->add_selection_for_next_occurrence();
			EXPECT_CARET_COUNT(text_edit, 4);
			EXPECT_SELECTED_TEXT_AT(text_edit, 3, "test");
			EXPECT_SELECTION_SPAN_AT(text_edit, 3, 3, 5, 3, 9);
			EXPECT_CARET_AT(text_edit, 3, 3, 9);

			// A different word with a new manually added caret.
			text_edit->add_caret(2, 1);
			text_edit->select(2, 0, 2, 4, 4);
			EXPECT_SELECTED_TEXT_AT(text_edit, 4, "rand");

			text_edit->add_selection_for_next_occurrence();
			EXPECT_CARET_COUNT(text_edit, 6);
			EXPECT_SELECTED_TEXT_AT(text_edit, 5, "rand");
			EXPECT_SELECTION_SPAN_AT(text_edit, 5, 3, 18, 3, 22);
			EXPECT_CARET_AT(text_edit, 5, 3, 22);

			// Make sure the previous selections are still active.
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "test");
			EXPECT_SELECTED_TEXT_AT(text_edit, 1, "test");
			EXPECT_SELECTED_TEXT_AT(text_edit, 2, "test");
			EXPECT_SELECTED_TEXT_AT(text_edit, 3, "test");
		}

		SUBCASE("[TextEdit] skip selection for next occurrence") {
			text_edit->set_text("\ntest   other_test\nrandom   test\nword test word nonrandom");
			place_caret(text_edit, 1, 0);

			// Without selection on the current caret, the caret as 'jumped' to the next occurrence of the word under the caret.
			text_edit->skip_selection_for_next_occurrence();
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 1, 13);

			// Repeating previous action.
			// This time caret is in 'other_test' (other_|test)
			// so the searched term will be 'other_test' or not just 'test'
			// => no occurrence, as a side effect, the caret will move to start of the term.
			text_edit->skip_selection_for_next_occurrence();
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 1, 7);

			// Repeating action again should do nothing now
			text_edit->skip_selection_for_next_occurrence();
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 1, 7);

			// Moving back to the first 'test' occurrence.
			place_caret(text_edit, 1, 0);

			// But this time, create a selection of it.
			text_edit->add_selection_for_next_occurrence();
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "test");
			EXPECT_SELECTION_SPAN_AT(text_edit, 0, 1, 0, 1, 4);
			EXPECT_CARET_AT(text_edit, 0, 1, 4);

			// Then, skipping it, but this time, selection has been made on the next occurrence.
			text_edit->skip_selection_for_next_occurrence();
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "test");
			EXPECT_SELECTION_SPAN_AT(text_edit, 0, 1, 13, 1, 17);
			EXPECT_CARET_AT(text_edit, 0, 1, 17);

			text_edit->skip_selection_for_next_occurrence();
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "test");
			EXPECT_SELECTION_SPAN_AT(text_edit, 0, 2, 9, 2, 13);
			EXPECT_CARET_AT(text_edit, 0, 2, 13);

			text_edit->skip_selection_for_next_occurrence();
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "test");
			EXPECT_SELECTION_SPAN_AT(text_edit, 0, 3, 5, 3, 9);
			EXPECT_CARET_AT(text_edit, 0, 3, 9);

			// Last skip, we are back to the first occurrence.
			text_edit->skip_selection_for_next_occurrence();
			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "test");
			EXPECT_SELECTION_SPAN_AT(text_edit, 0, 1, 0, 1, 4);
			EXPECT_CARET_AT(text_edit, 0, 1, 4);

			// Adding first occurrence to selections/carets list
			// and select occurrence on 'other_test'.
			text_edit->add_selection_for_next_occurrence();
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "test");

			EXPECT_SELECTED_AT(text_edit, 1);
			EXPECT_SELECTED_TEXT_AT(text_edit, 1, "test");
			EXPECT_SELECTION_SPAN_AT(text_edit, 1, 1, 13, 1, 17);
			EXPECT_CARET_AT(text_edit, 1, 1, 17);

			// We don't want this occurrence.
			// Let's skip it.
			text_edit->skip_selection_for_next_occurrence();
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "test");

			EXPECT_SELECTED_TEXT_AT(text_edit, 1, "test");
			EXPECT_SELECTION_SPAN_AT(text_edit, 1, 2, 9, 2, 13);
			EXPECT_CARET_AT(text_edit, 1, 2, 13);

			text_edit->skip_selection_for_next_occurrence();
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "test");

			EXPECT_SELECTED_TEXT_AT(text_edit, 1, "test");
			EXPECT_SELECTION_SPAN_AT(text_edit, 1, 3, 5, 3, 9);
			EXPECT_CARET_AT(text_edit, 1, 3, 9);

			// We are back the first occurrence.
			text_edit->skip_selection_for_next_occurrence();
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "test");
			EXPECT_SELECTION_SPAN_AT(text_edit, 0, 1, 0, 1, 4);
			EXPECT_CARET_AT(text_edit, 0, 1, 4);
		}

		SUBCASE("[TextEdit] deselect on focus loss") {
			text_edit->set_text("test");

			// Losing focus clears the selection only while the setting is on.
			for (const bool deselects : { true, false }) {
				text_edit->set_deselect_on_focus_loss_enabled(deselects);
				CHECK(text_edit->is_deselect_on_focus_loss_enabled() == deselects);

				text_edit->grab_focus();
				text_edit->select_all();
				CHECK(text_edit->has_focus());
				EXPECT_SELECTED(text_edit);

				text_edit->release_focus();
				CHECK_FALSE(text_edit->has_focus());
				CHECK(text_edit->has_selection() == !deselects);
			}

			text_edit->set_deselect_on_focus_loss_enabled(true);
			EXPECT_NOT_SELECTED(text_edit);
		}

		SUBCASE("[TextEdit] key select") {
			text_edit->set_text("test");

			text_edit->grab_focus();
			SEND_GUI_KEY_EVENT(Key::RIGHT | KeyModifierMask::SHIFT)
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "t");
			CHECK(text_edit->is_caret_after_selection_origin());

#ifdef MACOS_ENABLED
			SEND_GUI_KEY_EVENT(Key::RIGHT | KeyModifierMask::SHIFT | KeyModifierMask::ALT)
#else
			SEND_GUI_KEY_EVENT(Key::RIGHT | KeyModifierMask::SHIFT | KeyModifierMask::CMD_OR_CTRL)
#endif
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "test");
			CHECK(text_edit->is_caret_after_selection_origin());

			SEND_GUI_KEY_EVENT(Key::LEFT | KeyModifierMask::SHIFT)
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "tes");
			CHECK(text_edit->is_caret_after_selection_origin());

#ifdef MACOS_ENABLED
			SEND_GUI_KEY_EVENT(Key::LEFT | KeyModifierMask::SHIFT | KeyModifierMask::ALT)
#else
			SEND_GUI_KEY_EVENT(Key::LEFT | KeyModifierMask::SHIFT | KeyModifierMask::CMD_OR_CTRL)
#endif
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "");

			SEND_GUI_KEY_EVENT(Key::RIGHT | KeyModifierMask::SHIFT)
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "t");

			SEND_GUI_KEY_EVENT(Key::RIGHT)
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "");

			SEND_GUI_KEY_EVENT(Key::LEFT | KeyModifierMask::SHIFT)
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "t");
			CHECK_FALSE(text_edit->is_caret_after_selection_origin());

			SEND_GUI_KEY_EVENT(Key::LEFT)
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "");

			// Cannot select when disabled.
			text_edit->set_selecting_enabled(false);
			SEND_GUI_KEY_EVENT(Key::RIGHT | KeyModifierMask::SHIFT)
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "");
			text_edit->set_selecting_enabled(true);
		}

		SUBCASE("[TextEdit] mouse drag select") {
			size_for_mouse(text_edit);

			text_edit->set_text("this is some text\nfor selection");
			text_edit->grab_focus();
			deliver_messages();

			// Click and drag to make a selection.
			press_cell(text_edit, 1, 0, 0);
			// Add (2,0) to bring it past the center point of the grapheme and account for integer division flooring.
			drag_cell(text_edit, 1, 5);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "for s");
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_POINTER);
			EXPECT_ORIGIN(text_edit, 1, 0);
			EXPECT_CARET(text_edit, 1, 5);
			CHECK(text_edit->is_caret_after_selection_origin());
			CHECK(text_edit->is_dragging_cursor());

			// Releasing finishes.
			release_cell(text_edit, 1, 5);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "for s");
			hover_cell(text_edit, 1, 9);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "for s");
			EXPECT_ORIGIN(text_edit, 1, 0);
			EXPECT_CARET(text_edit, 1, 5);
			CHECK(text_edit->is_caret_after_selection_origin());

			// Clicking clears selection.
			press_cell(text_edit, 0, 7);
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 0, 7);

			// Cannot select when disabled, but caret still moves.
			text_edit->set_selecting_enabled(false);
			press_cell(text_edit, 1, 0, 0);
			EXPECT_CARET(text_edit, 1, 0);
			drag_cell(text_edit, 1, 5);
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 1, 5);
			text_edit->set_selecting_enabled(true);

			// Only last caret is moved when adding a selection.
			place_caret(text_edit, 0, 4);
			add_selected_caret(text_edit, { 0, 11 }, { 0, 15 });
			deliver_messages();

			SEND_GUI_MOUSE_BUTTON_EVENT(text_edit->get_rect_at_line_column(1, 5).get_center() + Point2i(2, 0), MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE | KeyModifierMask::ALT);
			drag_cell(text_edit, 1, 0, 0);
			EXPECT_CARET_COUNT(text_edit, 3);
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_POINTER);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 4);

			EXPECT_SELECTED_AT(text_edit, 1);
			EXPECT_ORIGIN_AT(text_edit, 1, 0, 11);
			EXPECT_CARET_AT(text_edit, 1, 0, 15);

			EXPECT_SELECTED_AT(text_edit, 2);
			EXPECT_SELECTED_TEXT_AT(text_edit, 2, "for s");
			EXPECT_ORIGIN_AT(text_edit, 2, 1, 5);
			EXPECT_CARET_AT(text_edit, 2, 1, 0);
			CHECK_FALSE(text_edit->is_caret_after_selection_origin(2));

			// Overlapping carets and selections merges them.
			drag_cell(text_edit, 0, 3);
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "s is some text\nfor s");
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_POINTER);
			EXPECT_ORIGIN(text_edit, 1, 5);
			EXPECT_CARET(text_edit, 0, 3);
			CHECK_FALSE(text_edit->is_caret_after_selection_origin());

			// Entering text stops selecting.
			text_edit->insert_text_at_caret("a");
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_TEXT(text_edit, "thiaelection");
			EXPECT_CARET(text_edit, 0, 4);
			hover_cell(text_edit, 0, 10);
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 0, 4);

			// Wrapped lines.
			text_edit->set_line_wrapping_mode(TextEdit::LineWrappingMode::LINE_WRAPPING_BOUNDARY);
			text_edit->set_text("this is some text\nfor selection");
			text_edit->set_size(Size2(110, 100));
			deliver_messages();

			// Line 0 wraps: 'this is ', 'some text'.
			// Line 1 wraps: 'for ', 'selection'.
			CHECK(text_edit->is_line_wrapped(0));

			// Select to the first character of a wrapped line.
			press_cell(text_edit, 0, 11, 0);
			drag_cell(text_edit, 0, 8, 0);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "so");
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_POINTER);
			EXPECT_ORIGIN(text_edit, 0, 10);
			EXPECT_CARET(text_edit, 0, 8);
			CHECK(text_edit->is_dragging_cursor());
		}

		SUBCASE("[TextEdit] mouse word select") {
			size_for_mouse(text_edit);

			text_edit->set_text("this is some text\nfor selection\n");
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			// Double click to select word.
			SEND_GUI_DOUBLE_CLICK(text_edit->get_rect_at_line_column(1, 2).get_center() + Point2i(2, 0), Key::NONE);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "for");
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_WORD);
			EXPECT_SELECTION_SPAN(text_edit, 1, 0, 1, 3);
			EXPECT_CARET(text_edit, 1, 3);
			CHECK(text_edit->is_caret_after_selection_origin());
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);

			// Moving mouse selects entire words at a time.
			drag_cell(text_edit, 1, 6);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "for selection");
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_WORD);
			EXPECT_SELECTION_SPAN(text_edit, 1, 0, 1, 13);
			EXPECT_CARET(text_edit, 1, 13);
			CHECK(text_edit->is_caret_after_selection_origin());
			CHECK(text_edit->is_dragging_cursor());
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);

			// Moving to a word before the initial selected word reverses selection direction and keeps the initial word selected.
			drag_cell(text_edit, 0, 10, 0);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "some text\nfor");
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_WORD);
			EXPECT_SELECTION_SPAN(text_edit, 0, 8, 1, 3);
			EXPECT_CARET(text_edit, 0, 8);
			CHECK_FALSE(text_edit->is_caret_after_selection_origin());
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);

			// Releasing finishes.
			release_cell(text_edit, 0, 10, 0);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "some text\nfor");
			hover_cell(text_edit, 1, 2, 0);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "some text\nfor");
			text_edit->deselect();

			// Can start word select mode on an empty line.
			SEND_GUI_DOUBLE_CLICK(text_edit->get_rect_at_line_column(2, 0).get_center() + Point2i(2, 0), Key::NONE);
			EXPECT_NOT_SELECTED(text_edit);
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_WORD);
			EXPECT_CARET(text_edit, 2, 0);

			drag_cell(text_edit, 1, 9, 0);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "selection\n");
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_WORD);
			EXPECT_CARET(text_edit, 1, 4);
			EXPECT_ORIGIN(text_edit, 2, 0);

			// Clicking clears selection.
			press_cell(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 0, 0);

			// Can select word from left endpoint.
			SEND_GUI_DOUBLE_CLICK(text_edit->get_rect_at_line_column(0, 8).get_center() + Point2i(2, 0), Key::NONE);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "some");
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_WORD);
			EXPECT_CARET(text_edit, 0, 12);
			EXPECT_ORIGIN(text_edit, 0, 8);

			// Can select word from right endpoint.
			SEND_GUI_DOUBLE_CLICK(text_edit->get_rect_at_line_column(0, 12).get_center() + Point2i(2, 0), Key::NONE);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "some");
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_WORD);
			EXPECT_CARET(text_edit, 0, 12);
			EXPECT_ORIGIN(text_edit, 0, 8);

			drag_cell(text_edit, 1, 9, 0);
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_WORD);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "some text\nfor selection");
			EXPECT_CARET(text_edit, 1, 13);
			EXPECT_ORIGIN(text_edit, 0, 8);

			drag_cell(text_edit, 0, 10, 0);
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_WORD);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "some");
			EXPECT_CARET(text_edit, 0, 12);
			EXPECT_ORIGIN(text_edit, 0, 8);

			release_cell(text_edit, 0, 15, 0);

			// Add a new selection without affecting the old one.
			SEND_GUI_MOUSE_BUTTON_EVENT(text_edit->get_rect_at_line_column(1, 5).get_center() + Point2i(2, 0), MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE | KeyModifierMask::ALT);
			SEND_GUI_MOUSE_MOTION_EVENT(text_edit->get_rect_at_line_column(1, 8).get_center() + Point2i(2, 0), MouseButtonMask::LEFT, Key::NONE | KeyModifierMask::ALT);
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_POINTER);
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "some");
			EXPECT_CARET_AT(text_edit, 0, 0, 12);
			EXPECT_ORIGIN_AT(text_edit, 0, 0, 8);

			EXPECT_SELECTED_AT(text_edit, 1);
			EXPECT_SELECTED_TEXT_AT(text_edit, 1, "ele");
			EXPECT_CARET_AT(text_edit, 1, 1, 8);
			EXPECT_ORIGIN_AT(text_edit, 1, 1, 5);

			// Shift + double click to extend selection and start word select mode.
			release_cell(text_edit, 1, 8, 0);
			text_edit->remove_secondary_carets();
			SEND_GUI_DOUBLE_CLICK(text_edit->get_rect_at_line_column(1, 7).get_center() + Point2i(2, 0), Key::NONE | KeyModifierMask::SHIFT);
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_WORD);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "some text\nfor selection");
			EXPECT_CARET(text_edit, 1, 13);
			EXPECT_ORIGIN(text_edit, 0, 8);

			// Cannot select when disabled, but caret still moves to end of word.
			text_edit->set_selecting_enabled(false);
			SEND_GUI_DOUBLE_CLICK(text_edit->get_rect_at_line_column(1, 1).get_center() + Point2i(2, 0), Key::NONE);
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 1, 3);
			text_edit->set_selecting_enabled(true);

			// Can start word select mode when not on a word.
			text_edit->set_text("this is  some text\nwith an extra space\n");
			deliver_messages();
			SEND_GUI_DOUBLE_CLICK(text_edit->get_rect_at_line_column(0, 8).get_center() + Point2i(2, 0), Key::NONE);
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_WORD);
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 0, 8);

			drag_cell(text_edit, 1, 13, 0);
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_WORD);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, " some text\nwith an extra");
			EXPECT_CARET(text_edit, 1, 13);
			EXPECT_ORIGIN(text_edit, 0, 8);

			// Can reverse selection direction without retaining previous selection.
			drag_cell(text_edit, 0, 0, 0);
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_WORD);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "this is ");
			EXPECT_CARET(text_edit, 0, 0);
			EXPECT_ORIGIN(text_edit, 0, 8);

			// Can deselect by moving to initial selection point.
			drag_cell(text_edit, 0, 8);
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_WORD);
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 0, 8);
		}

		SUBCASE("[TextEdit] mouse line select") {
			size_for_mouse(text_edit);

			text_edit->set_text("this is some text\nfor selection\nwith 3 lines");
			deliver_messages();

			// Triple click to select line.
			SEND_GUI_DOUBLE_CLICK(text_edit->get_rect_at_line_column(1, 2).get_center(), Key::NONE);
			press_cell(text_edit, 1, 2, 0);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "for selection\n");
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_LINE);
			EXPECT_SELECTION_SPAN(text_edit, 1, 0, 2, 0);
			EXPECT_CARET(text_edit, 2, 0);
			CHECK(text_edit->is_caret_after_selection_origin());

			// Moving mouse selects entire lines at a time. Selecting above reverses the selection direction.
			drag_cell(text_edit, 0, 10, 0);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "this is some text\nfor selection");
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_LINE);
			EXPECT_SELECTION_SPAN(text_edit, 0, 0, 1, 13);
			EXPECT_CARET(text_edit, 0, 0);
			CHECK_FALSE(text_edit->is_caret_after_selection_origin());
			CHECK(text_edit->is_dragging_cursor());

			// Selecting to the last line puts the caret at end of the line.
			drag_cell(text_edit, 2, 10, 0);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "for selection\nwith 3 lines");
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_LINE);
			EXPECT_SELECTION_SPAN(text_edit, 1, 0, 2, 12);
			EXPECT_CARET(text_edit, 2, 12);
			CHECK(text_edit->is_caret_after_selection_origin());

			// Releasing finishes.
			release_cell(text_edit, 2, 10, 0);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "for selection\nwith 3 lines");
			hover_cell(text_edit, 1, 2, 0);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "for selection\nwith 3 lines");

			// Clicking clears selection.
			press_cell(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 0, 0);
			release_cell(text_edit, 0, 0, 0);

			// Can start line select mode on an empty line.
			text_edit->set_text("this is some text\n\nfor selection\nwith 4 lines");
			deliver_messages();
			SEND_GUI_DOUBLE_CLICK(text_edit->get_rect_at_line_column(1, 0).get_center() + Point2i(2, 0), Key::NONE);
			press_cell(text_edit, 1, 0, 0);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "\n");
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_LINE);
			EXPECT_CARET(text_edit, 2, 0);
			EXPECT_ORIGIN(text_edit, 1, 0);

			drag_cell(text_edit, 2, 9, 0);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "\nfor selection\n");
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_LINE);
			EXPECT_CARET(text_edit, 3, 0);
			EXPECT_ORIGIN(text_edit, 1, 0);

			// Add a new selection without affecting the old one.
			SEND_GUI_MOUSE_BUTTON_EVENT(text_edit->get_rect_at_line_column(0, 3).get_center(), MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE | KeyModifierMask::ALT);
			SEND_GUI_MOUSE_MOTION_EVENT(text_edit->get_rect_at_line_column(0, 4).get_center() + Point2i(2, 0), MouseButtonMask::LEFT, Key::NONE | KeyModifierMask::ALT);
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_POINTER);
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "\nfor selection\n");
			EXPECT_CARET_AT(text_edit, 0, 3, 0);
			EXPECT_ORIGIN_AT(text_edit, 0, 1, 0);

			EXPECT_SELECTED_AT(text_edit, 1);
			EXPECT_SELECTED_TEXT_AT(text_edit, 1, "is");
			EXPECT_CARET_AT(text_edit, 1, 0, 4);
			EXPECT_ORIGIN_AT(text_edit, 1, 0, 2);
			reset_carets(text_edit);

			// Selecting the last line puts caret at the end.
			SEND_GUI_DOUBLE_CLICK(text_edit->get_rect_at_line_column(3, 3).get_center(), Key::NONE);
			press_cell(text_edit, 3, 3, 0);
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_LINE);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "with 4 lines");
			EXPECT_CARET(text_edit, 3, 12);
			EXPECT_ORIGIN(text_edit, 3, 0);

			// Selecting above reverses direction.
			drag_cell(text_edit, 2, 10, 0);
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_LINE);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "for selection\nwith 4 lines");
			EXPECT_CARET(text_edit, 2, 0);
			EXPECT_ORIGIN(text_edit, 3, 12);

			release_cell(text_edit, 2, 10, 0);

			// Shift + triple click to extend selection and restart line select mode.
			SEND_GUI_DOUBLE_CLICK(text_edit->get_rect_at_line_column(0, 9).get_center() + Point2i(2, 0), Key::NONE | KeyModifierMask::SHIFT);
			SEND_GUI_MOUSE_BUTTON_EVENT(text_edit->get_rect_at_line_column(0, 9).get_center(), MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE | KeyModifierMask::SHIFT);
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_LINE);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "this is some text\n\nfor selection\nwith 4 lines");
			EXPECT_CARET(text_edit, 0, 0);
			EXPECT_ORIGIN(text_edit, 3, 12);

			// Cannot select when disabled, but caret still moves to the start of the next line.
			text_edit->set_selecting_enabled(false);
			SEND_GUI_DOUBLE_CLICK(text_edit->get_rect_at_line_column(0, 2).get_center(), Key::NONE);
			press_cell(text_edit, 0, 2, 0);
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 1, 0);
			text_edit->set_selecting_enabled(true);
		}

		SUBCASE("[TextEdit] mouse shift click select") {
			size_for_mouse(text_edit);

			text_edit->set_text("this is some text\nfor selection");
			deliver_messages();

			// Shift click to make a selection from the previous caret position.
			press_cell(text_edit, 1, 1);
			release_cell(text_edit, 1, 1);
			SEND_GUI_MOUSE_BUTTON_EVENT(text_edit->get_rect_at_line_column(1, 5).get_center() + Point2i(2, 0), MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE | KeyModifierMask::SHIFT);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "or s");
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_POINTER);
			EXPECT_ORIGIN(text_edit, 1, 1);
			EXPECT_CARET(text_edit, 1, 5);
			CHECK(text_edit->is_caret_after_selection_origin());
			SEND_GUI_MOUSE_BUTTON_RELEASED_EVENT(text_edit->get_rect_at_line_column(1, 5).get_center() + Point2i(2, 0), MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE | KeyModifierMask::SHIFT);

			// Shift click above to switch selection direction. Uses original selection position.
			SEND_GUI_MOUSE_BUTTON_EVENT(text_edit->get_rect_at_line_column(0, 6).get_center() + Point2i(2, 0), MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE | KeyModifierMask::SHIFT);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "s some text\nf");
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_POINTER);
			EXPECT_ORIGIN(text_edit, 1, 1);
			EXPECT_CARET(text_edit, 0, 6);
			CHECK_FALSE(text_edit->is_caret_after_selection_origin());
			SEND_GUI_MOUSE_BUTTON_RELEASED_EVENT(text_edit->get_rect_at_line_column(0, 6).get_center() + Point2i(2, 0), MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE | KeyModifierMask::SHIFT);

			// Clicking clears selection.
			press_cell(text_edit, 1, 7);
			release_cell(text_edit, 1, 7);
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 1, 7);

			// Cannot select when disabled, but caret still moves.
			text_edit->set_selecting_enabled(false);
			press_cell(text_edit, 1, 0, 0);
			release_cell(text_edit, 1, 0, 0);
			EXPECT_CARET(text_edit, 1, 0);
			SEND_GUI_MOUSE_BUTTON_EVENT(text_edit->get_rect_at_line_column(1, 5).get_center() + Point2i(2, 0), MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE | KeyModifierMask::SHIFT);
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 1, 5);
			SEND_GUI_MOUSE_BUTTON_RELEASED_EVENT(text_edit->get_rect_at_line_column(1, 5).get_center() + Point2i(2, 0), MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE | KeyModifierMask::SHIFT);
			text_edit->set_selecting_enabled(true);

			// Shift click to make a selection from caret.
			press_cell(text_edit, 0, 1);
			release_cell(text_edit, 0, 1);
			text_edit->set_caret_column(5, false);
			SEND_GUI_MOUSE_BUTTON_EVENT(text_edit->get_rect_at_line_column(0, 13).get_center() + Point2i(2, 0), MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE | KeyModifierMask::SHIFT);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "is some ");
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_POINTER);
			EXPECT_ORIGIN(text_edit, 0, 5);
			EXPECT_CARET(text_edit, 0, 13);
			CHECK(text_edit->is_caret_after_selection_origin());
			SEND_GUI_MOUSE_BUTTON_RELEASED_EVENT(text_edit->get_rect_at_line_column(0, 13).get_center() + Point2i(2, 0), MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE | KeyModifierMask::SHIFT);
			text_edit->deselect();

			// Shift click with an existing selection.
			text_edit->select(1, 2, 1, 5);
			SEND_GUI_MOUSE_BUTTON_EVENT(text_edit->get_rect_at_line_column(1, 8).get_center() + Point2i(2, 0), MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE | KeyModifierMask::SHIFT);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "r sele");
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_POINTER);
			EXPECT_ORIGIN(text_edit, 1, 2);
			EXPECT_CARET(text_edit, 1, 8);
			CHECK(text_edit->is_caret_after_selection_origin());
			SEND_GUI_MOUSE_BUTTON_RELEASED_EVENT(text_edit->get_rect_at_line_column(1, 8).get_center() + Point2i(2, 0), MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE | KeyModifierMask::SHIFT);
			text_edit->deselect();

			// Shift selecting after word selection mode keeps the selection on the word.
			SEND_GUI_DOUBLE_CLICK(text_edit->get_rect_at_line_column(0, 6).get_center() + Point2i(2, 0), Key::NONE);
			SEND_GUI_MOUSE_BUTTON_RELEASED_EVENT(text_edit->get_rect_at_line_column(0, 6).get_center() + Point2i(2, 0), MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE | KeyModifierMask::SHIFT);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "is");
			EXPECT_CARET(text_edit, 0, 7);
			EXPECT_ORIGIN(text_edit, 0, 5);

			SEND_GUI_MOUSE_BUTTON_EVENT(text_edit->get_rect_at_line_column(0, 10).get_center() + Point2i(2, 0), MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE | KeyModifierMask::SHIFT);
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_POINTER);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "is so");
			EXPECT_CARET(text_edit, 0, 10);
			EXPECT_ORIGIN(text_edit, 0, 5);

			drag_cell(text_edit, 0, 3, 0);
			CHECK(text_edit->get_selection_mode() == TextEdit::SELECTION_MODE_POINTER);
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "is is");
			EXPECT_CARET(text_edit, 0, 2);
			EXPECT_ORIGIN(text_edit, 0, 7);
			SEND_GUI_MOUSE_BUTTON_RELEASED_EVENT(text_edit->get_rect_at_line_column(0, 3).get_center() + Point2i(2, 0), MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE | KeyModifierMask::SHIFT);
		}

		SUBCASE("[TextEdit] select and deselect") {
			text_edit->set_text("this is some text\nfor selection");
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			// Select clamps input to full text.
			text_edit->select(-1, -1, 500, 500);
			deliver_messages();
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "this is some text\nfor selection");
			CHECK(text_edit->is_caret_after_selection_origin(0));
			EXPECT_ORIGIN_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_AT(text_edit, 0, 1, 13);
			EXPECT_SELECTION_SPAN_AT(text_edit, 0, text_edit->get_selection_origin_line(0), text_edit->get_selection_origin_column(0), text_edit->get_caret_line(0), text_edit->get_caret_column(0));
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);

			text_edit->deselect();
			deliver_messages();
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_SILENT(SIGNAL_CARET_CHANGED);

			// Select works in the other direction.
			text_edit->select(500, 500, -1, -1);
			deliver_messages();
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "this is some text\nfor selection");
			CHECK_FALSE(text_edit->is_caret_after_selection_origin(0));
			EXPECT_ORIGIN_AT(text_edit, 0, 1, 13);
			EXPECT_CARET_AT(text_edit, 0, 0, 0);
			EXPECT_SELECTION_SPAN_AT(text_edit, 0, text_edit->get_caret_line(0), text_edit->get_caret_column(0), text_edit->get_selection_origin_line(0), text_edit->get_selection_origin_column(0));
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);

			text_edit->deselect();
			deliver_messages();
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_SILENT(SIGNAL_CARET_CHANGED);

			// Select part of a line.
			text_edit->select(0, 4, 0, 8);
			deliver_messages();
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, " is ");
			CHECK(text_edit->is_caret_after_selection_origin(0));
			EXPECT_ORIGIN_AT(text_edit, 0, 0, 4);
			EXPECT_CARET_AT(text_edit, 0, 0, 8);
			EXPECT_SELECTION_SPAN_AT(text_edit, 0, text_edit->get_selection_origin_line(0), text_edit->get_selection_origin_column(0), text_edit->get_caret_line(0), text_edit->get_caret_column(0));
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);

			text_edit->deselect();
			deliver_messages();
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_SILENT(SIGNAL_CARET_CHANGED);

			// Select part of a line in the other direction.
			text_edit->select(0, 8, 0, 4);
			deliver_messages();
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, " is ");
			CHECK_FALSE(text_edit->is_caret_after_selection_origin(0));
			EXPECT_ORIGIN_AT(text_edit, 0, 0, 8);
			EXPECT_CARET_AT(text_edit, 0, 0, 4);
			EXPECT_SELECTION_SPAN_AT(text_edit, 0, text_edit->get_caret_line(0), text_edit->get_caret_column(0), text_edit->get_selection_origin_line(0), text_edit->get_selection_origin_column(0));
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);

			// Cannot select when disabled.
			text_edit->set_selecting_enabled(false);
			EXPECT_NOT_SELECTED(text_edit);
			text_edit->select(0, 8, 0, 4);
			deliver_messages();
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_SILENT(SIGNAL_CARET_CHANGED);
			text_edit->set_selecting_enabled(true);
		}

		SUBCASE("[TextEdit] delete selection") {
			text_edit->set_text("this is some text\nfor selection");
			deliver_messages();

			// Delete selection does nothing if there is no selection.
			place_caret(text_edit, 0, 8);
			EXPECT_NOT_SELECTED(text_edit);

			text_edit->delete_selection();
			EXPECT_TEXT(text_edit, "this is some text\nfor selection");
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 0, 8);

			// Backspace removes selection.
			text_edit->select(0, 4, 0, 8);
			EXPECT_SELECTED(text_edit);
			SEND_GUI_ACTION("ui_text_backspace");
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_TEXT(text_edit, "thissome text\nfor selection");
			EXPECT_CARET(text_edit, 0, 4);

			// Undo restores previous selection.
			text_edit->undo();
			EXPECT_TEXT(text_edit, "this is some text\nfor selection");
			EXPECT_SELECTION(text_edit, 0, 4, 0, 8);

			// Redo restores caret.
			text_edit->redo();
			EXPECT_TEXT(text_edit, "thissome text\nfor selection");
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 0, 4);

			text_edit->undo();
			EXPECT_TEXT(text_edit, "this is some text\nfor selection");
			EXPECT_SELECTED(text_edit);
			EXPECT_CARET(text_edit, 0, 8);

			text_edit->select(0, 4, 0, 8);
			EXPECT_SELECTED(text_edit);

			// Delete selection removes text, deselects, and moves caret.
			text_edit->delete_selection();
			EXPECT_TEXT(text_edit, "thissome text\nfor selection");
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 0, 4);

			// Undo delete works.
			text_edit->undo();
			EXPECT_TEXT(text_edit, "this is some text\nfor selection");
			EXPECT_SELECTION(text_edit, 0, 4, 0, 8);

			// Redo delete works.
			text_edit->redo();
			EXPECT_TEXT(text_edit, "thissome text\nfor selection");
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 0, 4);

			text_edit->undo();
			EXPECT_SELECTED(text_edit);
			EXPECT_TEXT(text_edit, "this is some text\nfor selection");
			EXPECT_CARET(text_edit, 0, 8);

			// A read only edit still deletes its selection. It stays read only for the undo check below.
			text_edit->set_editable(false);
			text_edit->delete_selection();
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_TEXT(text_edit, "thissome text\nfor selection");

			// Cannot undo since it was not editable.
			text_edit->undo();
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_TEXT(text_edit, "thissome text\nfor selection");

			// Delete multiple adjacent selections on the same line.
			text_edit->select(0, 0, 0, 5);
			add_selected_caret(text_edit, { 0, 5 }, { 0, 8 });
			EXPECT_CARET_COUNT(text_edit, 2);
			text_edit->delete_selection();
			EXPECT_TEXT(text_edit, " text\nfor selection");
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 0, 0);

			// A selection over two lines is deleted. A caret without a selection is left alone.
			text_edit->remove_secondary_carets();
			text_edit->add_caret(1, 7);
			text_edit->select(1, 3, 0, 2, 0);
			text_edit->delete_selection();
			EXPECT_TEXT(text_edit, " t selection");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 0, 6);
		}

		SUBCASE("[TextEdit] text drag") {
			text_edit->set_size(Size2(200, 200));
			text_edit->set_text("drag test\ndrop here ''");
			text_edit->grab_click_focus();
			deliver_messages();

			const auto at = [&](int line, int column) { return point_at(text_edit, line, column); };

			// Drag and drop selected text to mouse position.
			text_edit->select(0, 0, 0, 4);
			press_on_selection(text_edit, at(0, 2));
			drag_to(at(0, 7));
			expect_dragging(text_edit, "drag");
			EXPECT_SELECTION(text_edit, 0, 0, 0, 4);
			drop_at(at(1, 11));
			expect_not_dragging(text_edit);
			EXPECT_TEXT(text_edit, " test\ndrop here 'drag'");
			EXPECT_SELECTION(text_edit, 1, 11, 1, 15);

			// Undo.
			text_edit->undo();
			EXPECT_TEXT(text_edit, "drag test\ndrop here ''");
			EXPECT_SELECTION(text_edit, 0, 0, 0, 4);

			// Redo.
			text_edit->redo();
			EXPECT_TEXT(text_edit, " test\ndrop here 'drag'");
			EXPECT_SELECTION(text_edit, 1, 11, 1, 15);

			// Hold control when dropping to not delete selected text.
			text_edit->select(1, 10, 1, 16);
			press_on_selection(text_edit, at(1, 12));
			drag_to(at(1, 7));
			expect_dragging(text_edit, "'drag'");
			EXPECT_SELECTED(text_edit);
			const Point2i corner = point_at(text_edit, 0, 0, 0);
			drag_to(corner);
			SEND_GUI_KEY_EVENT(Key::CMD_OR_CTRL);
			release_at(corner);
			SEND_GUI_KEY_UP_EVENT(Key::CMD_OR_CTRL);
			expect_not_dragging(text_edit);
			EXPECT_TEXT(text_edit, "'drag' test\ndrop here 'drag'");
			EXPECT_SELECTION(text_edit, 0, 0, 0, 6);

			// Multiple caret drags entire selection.
			text_edit->select(0, 11, 0, 7, 0);
			add_selected_caret(text_edit, { 1, 2 }, { 1, 4 });
			text_edit->add_caret(1, 12);
			press_at(at(1, 3));
			CHECK(text_edit->is_mouse_over_selection(true, 1));
			drag_to(at(1, 12));
			expect_dragging(text_edit, "test\nop");
			// Carets aren't removed from dragging, only dropping.
			EXPECT_CARET_COUNT(text_edit, 3);
			EXPECT_SELECTION_AT(text_edit, 0, 0, 11, 0, 7);
			EXPECT_SELECTION_AT(text_edit, 1, 1, 2, 1, 4);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 2, 1, 12);
			drop_at(at(1, 9));
			expect_not_dragging(text_edit);
			EXPECT_TEXT(text_edit, "'drag' \ndr heretest\nop 'drag'");
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_SELECTION(text_edit, 1, 7, 2, 2);

			// Drop onto same selection should do effectively nothing.
			text_edit->select(1, 3, 1, 7);
			press_on_selection(text_edit, at(1, 6));
			drag_to(at(0, 1));
			expect_dragging(text_edit, "here");
			release_at(at(1, 7));
			expect_not_dragging(text_edit);
			EXPECT_TEXT(text_edit, "'drag' \ndr heretest\nop 'drag'");
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_SELECTION(text_edit, 1, 3, 1, 7);

			// Cannot drag when drag and drop selection is disabled. It becomes regular drag to select.
			text_edit->set_drag_and_drop_selection_enabled(false);
			text_edit->select(0, 1, 0, 5);
			press_at(at(0, 2));
			CHECK_FALSE(text_edit->is_mouse_over_selection());
			drag_to(at(1, 7));
			expect_not_dragging(text_edit);
			release_at(at(1, 7));
			expect_not_dragging(text_edit);
			EXPECT_TEXT(text_edit, "'drag' \ndr heretest\nop 'drag'");
			EXPECT_SELECTION(text_edit, 0, 2, 1, 7);
			text_edit->set_drag_and_drop_selection_enabled(true);

			// A key press ends a drag in progress without dropping.
			const auto start_drag_of_first_word = [&]() {
				text_edit->select(0, 1, 0, 5);
				press_on_selection(text_edit, at(0, 3));
				drag_to(at(0, 1));
				expect_dragging(text_edit, "drag");
			};
			const auto expect_text_untouched = [&]() {
				expect_not_dragging(text_edit);
				EXPECT_TEXT(text_edit, "'drag' \ndr heretest\nop 'drag'");
			};

			// Cancel drag and drop from Escape key.
			start_drag_of_first_word();
			SEND_GUI_KEY_EVENT(Key::ESCAPE);
			expect_text_untouched();
			EXPECT_SELECTION(text_edit, 0, 1, 0, 5);

			// Cancel drag and drop from caret move key input.
			start_drag_of_first_word();
			SEND_GUI_KEY_EVENT(Key::RIGHT);
			expect_text_untouched();
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 0, 5);

			// Cancel drag and drop from text key input.
			start_drag_of_first_word();
			SEND_GUI_KEY_EVENT(Key::A);
			expect_not_dragging(text_edit);
			EXPECT_TEXT(text_edit, "'A' \ndr heretest\nop 'drag'");
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 0, 2);
		}

		SUBCASE("[TextEdit] text drag to another text edit") {
			TextEdit *target_text_edit = heap_new(TextEdit);
			Stage::get_singleton()->get_root()->add_child(target_text_edit);

			size_for_mouse(target_text_edit);
			target_text_edit->set_position(Point2(400, 0));

			size_for_mouse(text_edit);

			CHECK_FALSE(text_edit->is_mouse_over_selection());
			text_edit->set_text("drag me");
			text_edit->select_all();
			text_edit->grab_click_focus();
			EXPECT_SELECTION(text_edit, 0, 0, 0, 7);
			deliver_messages();

			const auto at = [&](int line, int column) { return point_at(text_edit, line, column); };
			const auto in_target = [&](int column) { return point_at(target_text_edit, 0, column); };
			const auto keep_selection_on_focus_loss = [&](bool keep) {
				for (TextEdit *edit : { text_edit, target_text_edit }) {
					edit->set_deselect_on_focus_loss_enabled(!keep);
				}
			};
			// Picks a selection up on the source, then moves inside the source to start the drag.
			const auto pick_up = [&](const Point2i &from, const Point2i &moved_to, const Variant &payload) {
				press_on_selection(text_edit, from);
				drag_to(moved_to);
				expect_dragging(text_edit, payload);
			};

			// Drag text between text edits.
			pick_up(point_at(text_edit, 0, 0, 0), point_at(text_edit, 0, 7, 0), "drag me");
			EXPECT_SELECTION(text_edit, 0, 0, 0, 7);

			const Point2i target_line0 = target_text_edit->get_position() + Point2i(1, target_text_edit->get_line_height() / 2);
			drag_to(target_line0);
			CHECK(text_edit->get_viewport()->gui_is_dragging());
			EXPECT_CARET(target_text_edit, 0, 0);
			release_at(target_line0);
			expect_not_dragging(text_edit);
			EXPECT_TEXT(text_edit, "");
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 0, 0);
			EXPECT_TEXT(target_text_edit, "drag me");
			EXPECT_SELECTION(target_text_edit, 0, 0, 0, 7);

			// Undo is separate per TextEdit.
			text_edit->undo();
			EXPECT_TEXT(text_edit, "drag me");
			EXPECT_SELECTION(text_edit, 0, 0, 0, 7);
			EXPECT_TEXT(target_text_edit, "drag me");
			EXPECT_SELECTION(target_text_edit, 0, 0, 0, 7);

			target_text_edit->undo();
			EXPECT_TEXT(text_edit, "drag me");
			EXPECT_SELECTION(text_edit, 0, 0, 0, 7);
			EXPECT_TEXT(target_text_edit, "");
			EXPECT_CARET_WITHOUT_SELECTION(target_text_edit, 0, 0);

			// Redo is also separate.
			text_edit->redo();
			EXPECT_TEXT(text_edit, "");
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 0, 0);
			EXPECT_TEXT(target_text_edit, "");
			EXPECT_CARET_WITHOUT_SELECTION(target_text_edit, 0, 0);

			target_text_edit->redo();
			EXPECT_TEXT(text_edit, "");
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 0, 0);
			EXPECT_TEXT(target_text_edit, "drag me");
			EXPECT_SELECTION(target_text_edit, 0, 0, 0, 7);

			// Hold control to not remove selected text.
			text_edit->set_text("drag test\ndrop test");
			deliver_messages();
			text_edit->select(0, 5, 0, 7, 0);
			add_selected_caret(text_edit, { 0, 1 }, { 0, 0 });
			target_text_edit->select(0, 0, 0, 3, 0);
			target_text_edit->add_caret(0, 5);
			press_at(at(0, 5));
			CHECK(text_edit->is_mouse_over_selection(true, 0));
			drag_to(point_at(text_edit, 1, 6, 0));
			expect_dragging(text_edit, "d\nte");
			EXPECT_SELECTED(text_edit);
			SEND_GUI_KEY_EVENT(Key::CMD_OR_CTRL);
			drop_at(in_target(6));
			SEND_GUI_KEY_UP_EVENT(Key::CMD_OR_CTRL);
			expect_not_dragging(text_edit);
			EXPECT_TEXT(text_edit, "drag test\ndrop test");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_CARET_AT(text_edit, 0, 0, 7);
			EXPECT_CARET_AT(text_edit, 1, 0, 0);
			EXPECT_TEXT(target_text_edit, "drag md\ntee");
			EXPECT_CARET_COUNT(target_text_edit, 1);
			EXPECT_SELECTION(target_text_edit, 0, 6, 1, 2);

			// Drop onto selected text deletes the selected text first.
			keep_selection_on_focus_loss(true);
			target_text_edit->select(0, 6, 0, 8);
			text_edit->remove_secondary_carets();
			text_edit->select(0, 5, 0, 9);
			press_at(at(0, 6));
			CHECK(text_edit->is_mouse_over_selection(true, 0));
			drag_to(point_at(text_edit, 1, 7, 0));
			expect_dragging(text_edit, "test");
			EXPECT_SELECTED(text_edit);
			drop_at(in_target(7));
			expect_not_dragging(text_edit);
			EXPECT_TEXT(text_edit, "drag \ndrop test");
			EXPECT_CARET_COUNT(target_text_edit, 1);
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 0, 5);
			EXPECT_TEXT(target_text_edit, "drag mdtest\ntee");
			EXPECT_SELECTION(target_text_edit, 0, 7, 0, 11);
			keep_selection_on_focus_loss(false);

			// The target takes a drop even when it does not allow drag and drop selection itself.
			target_text_edit->set_drag_and_drop_selection_enabled(false);
			target_text_edit->deselect();
			text_edit->select(0, 4, 0, 5);
			pick_up(at(0, 4), at(1, 7), " ");
			EXPECT_SELECTED(text_edit);
			drag_to(in_target(2));
			release_at(in_target(7));
			expect_not_dragging(text_edit);
			EXPECT_TEXT(text_edit, "drag\ndrop test");
			EXPECT_TEXT(target_text_edit, "drag md test\ntee");
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 0, 4);
			EXPECT_SELECTION(target_text_edit, 0, 7, 0, 8);
			target_text_edit->set_drag_and_drop_selection_enabled(true);

			// Cannot drop when not editable.
			{
				ReadOnlyScope target_read_only(target_text_edit);
				text_edit->select(0, 1, 0, 4);
				target_text_edit->deselect();
				pick_up(at(0, 2), at(1, 7), "rag");
				EXPECT_SELECTED(text_edit);
				drop_at(in_target(2));
				expect_not_dragging(text_edit);
				EXPECT_TEXT(text_edit, "drag\ndrop test");
				EXPECT_TEXT(target_text_edit, "drag md test\ntee");
				EXPECT_SELECTED(text_edit);
				EXPECT_NOT_SELECTED(target_text_edit);
			}

			// Can drag when not editable, but text will not be removed.
			{
				ReadOnlyScope read_only(text_edit);
				text_edit->select(0, 0, 0, 4);
				pick_up(at(0, 2), at(1, 7), "drag");
				EXPECT_SELECTED(text_edit);
				drop_at(in_target(4));
				expect_not_dragging(text_edit);
				EXPECT_TEXT(text_edit, "drag\ndrop test");
				EXPECT_TEXT(target_text_edit, "dragdrag md test\ntee");
				EXPECT_CARET_WITHOUT_SELECTION(text_edit, 0, 4);
				EXPECT_SELECTION(target_text_edit, 0, 4, 0, 8);
			}

			heap_delete(target_text_edit);
		}

		UNWATCH_TEXT_SIGNALS(text_edit);
	}

	SUBCASE("[TextEdit] overridable actions") {
		DisplaySystemMock *DS = (DisplaySystemMock *)(DisplaySystem::get_singleton());

		WATCH_TEXT_SIGNALS(text_edit);

		Array lines_edited_args = { { 0, 0 } };

		SUBCASE("[TextEdit] backspace") {
			text_edit->set_text("this is\nsome\n");
			place_caret(text_edit, 0, 0);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Cannot backspace at start of text.
			text_edit->backspace();
			deliver_messages();
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Backspace at start of line removes the line.
			place_caret(text_edit, 2, 0);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 2, 1 } };

			text_edit->backspace();
			deliver_messages();
			EXPECT_TEXT(text_edit, "this is\nsome");
			EXPECT_CARET(text_edit, 1, 4);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Backspace removes a character.
			lines_edited_args = { { 1, 1 } };
			text_edit->backspace();
			deliver_messages();
			EXPECT_TEXT(text_edit, "this is\nsom");
			EXPECT_CARET(text_edit, 1, 3);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Backspace when text is selected removes the selection.
			text_edit->end_complex_operation();
			text_edit->select(1, 0, 1, 3);
			text_edit->backspace();
			deliver_messages();
			EXPECT_TEXT(text_edit, "this is\n");
			EXPECT_CARET(text_edit, 1, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Cannot backspace if not editable.
			{
				ReadOnlyScope read_only(text_edit);
				text_edit->backspace();
			}
			deliver_messages();
			EXPECT_TEXT(text_edit, "this is\n");
			EXPECT_CARET(text_edit, 1, 0);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Undo restores text to the previous end of complex operation.
			text_edit->undo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "this is\nsom");
			EXPECT_CARET(text_edit, 1, 3);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Redo.
			text_edit->redo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "this is\n");
			EXPECT_CARET(text_edit, 1, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// See ui_text_backspace for more backspace tests.
		}

		SUBCASE("[TextEdit] cut") {
			// Cut without a selection removes the entire line.
			text_edit->set_text("this is\nsome\n");
			place_caret(text_edit, 0, 6);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 1, 0 } };

			text_edit->cut();
			deliver_messages();
			CHECK(DS->clipboard_get() == "this is\n");
			EXPECT_TEXT(text_edit, "some\n");
			EXPECT_CARET_LINE(text_edit, 0);
			CHECK(text_edit->get_caret_column() == 3); // In the default font, this is the same position.
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Undo restores the cut text.
			text_edit->undo();
			deliver_messages();
			CHECK(DS->clipboard_get() == "this is\n");
			EXPECT_TEXT(text_edit, "this is\nsome\n");
			EXPECT_CARET(text_edit, 0, 6);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, reverse_nested(lines_edited_args));

			// Redo.
			text_edit->redo();
			deliver_messages();
			CHECK(DS->clipboard_get() == "this is\n");
			EXPECT_TEXT(text_edit, "some\n");
			EXPECT_CARET(text_edit, 0, 3);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Cut with a selection removes just the selection.
			text_edit->set_text("this is\nsome\n");
			text_edit->select(0, 5, 0, 7);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 0, 0 } };

			SEND_GUI_ACTION("ui_cut");
			EXPECT_INPUT_HANDLED(text_edit);
			deliver_messages();
			CHECK(DS->clipboard_get() == "is");
			EXPECT_TEXT(text_edit, "this \nsome\n");
			CHECK_FALSE(text_edit->get_caret_line());
			EXPECT_CARET(text_edit, 0, 5);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Cut does not change the text if not editable. Text is still added to clipboard.
			text_edit->set_text("this is\nsome\n");
			place_caret(text_edit, 0, 5);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			{
				ReadOnlyScope read_only(text_edit);
				text_edit->cut();
				deliver_messages();
			}
			CHECK(DS->clipboard_get() == "this is\n");
			EXPECT_TEXT(text_edit, "this is\nsome\n");
			EXPECT_CARET(text_edit, 0, 5);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Cut line with multiple carets.
			text_edit->set_text("this is\nsome\n");
			place_caret(text_edit, 0, 3);
			add_carets(text_edit, { { 0, 2 }, { 0, 4 }, { 2, 0 } });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 1, 0 }, { 1, 0 } };

			text_edit->cut();
			deliver_messages();
			CHECK(DS->clipboard_get() == "this is\n\n");
			EXPECT_TEXT(text_edit, "some");
			EXPECT_CARET_COUNT(text_edit, 3);
			EXPECT_NOT_SELECTED_AT(text_edit, 0);
			CHECK(text_edit->get_caret_line(0) == 0);
			CHECK(text_edit->get_caret_column(0) == 2); // In the default font, this is the same position.
			// The previous caret at index 1 was merged.
			EXPECT_NOT_SELECTED_AT(text_edit, 1);
			CHECK(text_edit->get_caret_line(1) == 0);
			CHECK(text_edit->get_caret_column(1) == 3); // In the default font, this is the same position.
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 2, 0, 4);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			text_edit->remove_secondary_carets();

			// Cut on the only line removes the contents.
			place_caret(text_edit, 0, 2);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 0, 0 } };

			text_edit->cut();
			deliver_messages();
			CHECK(DS->clipboard_get() == "some\n");
			EXPECT_TEXT(text_edit, "");
			CHECK(text_edit->get_line_count() == 1);
			EXPECT_CARET(text_edit, 0, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Cut empty line.
			text_edit->cut();
			deliver_messages();
			CHECK(DS->clipboard_get() == "\n");
			EXPECT_TEXT(text_edit, "");
			EXPECT_CARET(text_edit, 0, 0);
			EXPECT_SILENT(SIGNAL_CARET_CHANGED);
			// These signals are emitted even if there is no change.
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED, lines_edited_args);

			// Cut multiple lines, in order.
			text_edit->set_text("this is\nsome\ntext to\nbe\n\ncut");
			place_caret(text_edit, 2, 7);
			add_carets(text_edit, { { 3, 0 }, { 0, 2 } });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 1, 0 }, { 3, 2 }, { 2, 1 } };

			text_edit->cut();
			deliver_messages();
			CHECK(DS->clipboard_get() == "this is\ntext to\nbe\n");
			EXPECT_TEXT(text_edit, "some\n\ncut");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_AT(text_edit, 0, 1, 0);
			EXPECT_CARET_AT(text_edit, 1, 0, 2);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			text_edit->remove_secondary_carets();

			// Cut multiple selections, in order. Ignores regular carets.
			text_edit->set_text("this is\nsome\ntext to\nbe\n\ncut");
			add_carets(text_edit, { { 3, 0 }, { 0, 2 }, { 2, 0 } });
			select_spans(text_edit, { { 1, 0, 1, 2 }, { 3, 0, 4, 0 }, { 0, 5, 0, 3 } });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 1, 1 }, { 4, 3 }, { 0, 0 } };

			text_edit->cut();
			deliver_messages();
			CHECK(DS->clipboard_get() == "s \nso\nbe\n");
			EXPECT_TEXT(text_edit, "thiis\nme\ntext to\n\ncut");
			EXPECT_CARET_COUNT(text_edit, 4);
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_CARET_AT(text_edit, 0, 1, 0);
			EXPECT_CARET_AT(text_edit, 1, 3, 0);
			EXPECT_CARET_AT(text_edit, 2, 0, 3);
			EXPECT_CARET_AT(text_edit, 3, 2, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
		}

		SUBCASE("[TextEdit] copy") {
			text_edit->set_text("this is\nsome\ntest\n\ntext");
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Copy selected text.
			text_edit->select(0, 0, 1, 2, 0);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			DS->clipboard_set_primary("");

			text_edit->copy();
			deliver_messages();
			CHECK(DS->clipboard_get() == "this is\nso");
			CHECK(DS->clipboard_get_primary() == "");
			EXPECT_TEXT(text_edit, "this is\nsome\ntest\n\ntext");
			EXPECT_SELECTED(text_edit);
			EXPECT_ORIGIN(text_edit, 0, 0);
			EXPECT_CARET(text_edit, 1, 2);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Copy with GUI action.
			text_edit->select(0, 0, 0, 2, 0);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			SEND_GUI_ACTION("ui_copy");
			deliver_messages();
			CHECK(DS->clipboard_get() == "th");
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Can copy even if not editable.
			text_edit->select(2, 4, 1, 2, 0);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			{
				ReadOnlyScope read_only(text_edit);
				text_edit->copy();
			}
			deliver_messages();
			CHECK(DS->clipboard_get() == "me\ntest");
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			text_edit->deselect();

			// Copy full line when there is no selection.
			place_caret(text_edit, 0, 2);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			text_edit->copy();
			deliver_messages();
			CHECK(DS->clipboard_get() == "this is\n");
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Copy empty line.
			place_caret(text_edit, 3, 0);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			text_edit->copy();
			deliver_messages();
			CHECK(DS->clipboard_get() == "\n");
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			text_edit->deselect();

			// Copy full line with multiple carets on that line only copies once.
			place_caret(text_edit, 1, 2);
			add_carets(text_edit, { { 1, 0 }, { 1, 4 } });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			text_edit->copy();
			deliver_messages();
			CHECK(DS->clipboard_get() == "some\n");
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			text_edit->remove_secondary_carets();

			// Copy selected text from all selections with `\n` in between, in order. Ignore regular carets.
			place_caret(text_edit, 2, 4);
			add_carets(text_edit, { { 4, 0 }, { 0, 4 }, { 1, 0 } });
			select_spans(text_edit, { { 1, 3, 2, 4 }, { 4, 4, 4, 0 }, { 0, 5, 0, 4 } });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			text_edit->copy();
			deliver_messages();
			CHECK(DS->clipboard_get() == " \ne\ntest\ntext");
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			reset_carets(text_edit);

			// Copy multiple lines with multiple carets, in order.
			place_caret(text_edit, 3, 0);
			add_carets(text_edit, { { 4, 2 }, { 0, 4 } });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			text_edit->copy();
			deliver_messages();
			CHECK(DS->clipboard_get() == "this is\n\ntext\n");
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
		}

		SUBCASE("[TextEdit] paste") {
			// Paste text from clipboard at caret.
			text_edit->set_text("this is\nsome\n\ntext");
			place_caret(text_edit, 1, 2);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 1, 1 } };
			paste_from_clipboard(DS, text_edit, "paste");
			deliver_messages();
			CHECK(DS->clipboard_get() == "paste");
			EXPECT_TEXT(text_edit, "this is\nsopasteme\n\ntext");
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 1, 7);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Undo.
			text_edit->undo();
			deliver_messages();
			CHECK(DS->clipboard_get() == "paste");
			EXPECT_TEXT(text_edit, "this is\nsome\n\ntext");
			EXPECT_CARET(text_edit, 1, 2);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Redo.
			text_edit->redo();
			deliver_messages();
			CHECK(DS->clipboard_get() == "paste");
			EXPECT_TEXT(text_edit, "this is\nsopasteme\n\ntext");
			EXPECT_CARET(text_edit, 1, 7);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Paste on empty line. Use GUI action.
			text_edit->set_text("this is\nsome\n\ntext");
			place_caret(text_edit, 2, 0);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 2, 2 } };
			DS->clipboard_set("paste2");

			SEND_GUI_ACTION("ui_paste");
			deliver_messages();
			CHECK(DS->clipboard_get() == "paste2");
			EXPECT_TEXT(text_edit, "this is\nsome\npaste2\ntext");
			EXPECT_CARET(text_edit, 2, 6);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Paste removes selection before pasting.
			text_edit->set_text("this is\nsome\n\ntext");
			text_edit->select(0, 5, 1, 3);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 1, 0 }, { 0, 0 } };
			paste_from_clipboard(DS, text_edit, "paste");
			deliver_messages();
			CHECK(DS->clipboard_get() == "paste");
			EXPECT_TEXT(text_edit, "this pastee\n\ntext");
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 0, 10);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Paste multiple lines.
			text_edit->set_text("this is\nsome\n\ntext");
			place_caret(text_edit, 0, 1);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 0, 3 } };
			paste_from_clipboard(DS, text_edit, "multi\n\nline\npaste");
			deliver_messages();
			CHECK(DS->clipboard_get() == "multi\n\nline\npaste");
			EXPECT_TEXT(text_edit, "tmulti\n\nline\npastehis is\nsome\n\ntext");
			EXPECT_CARET(text_edit, 3, 5);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Paste full line after copying it.
			text_edit->set_text("this is\nsome\n\ntext");
			place_caret(text_edit, 1, 2);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 1, 2 } };
			DS->clipboard_set("");
			text_edit->copy();
			text_edit->set_caret_column(3);
			CHECK(DS->clipboard_get() == "some\n");
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			text_edit->paste();
			deliver_messages();
			CHECK(DS->clipboard_get() == "some\n");
			EXPECT_TEXT(text_edit, "this is\nsome\nsome\n\ntext");
			EXPECT_CARET(text_edit, 2, 3);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Do not paste as line since it wasn't copied.
			text_edit->set_text("this is\nsome\n\ntext");
			place_caret(text_edit, 0, 4);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 0, 1 } };
			paste_from_clipboard(DS, text_edit, "paste\n");
			deliver_messages();
			CHECK(DS->clipboard_get() == "paste\n");
			EXPECT_TEXT(text_edit, "thispaste\n is\nsome\n\ntext");
			EXPECT_CARET(text_edit, 1, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Paste text at each caret.
			text_edit->set_text("this is\nsome\n\ntext");
			place_caret(text_edit, 1, 2);
			add_carets(text_edit, { { 3, 4 }, { 0, 4 } });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 0, 1 }, { 2, 3 }, { 5, 6 } };
			paste_from_clipboard(DS, text_edit, "paste\ntest");
			deliver_messages();
			CHECK(DS->clipboard_get() == "paste\ntest");
			EXPECT_TEXT(text_edit, "thispaste\ntest is\nsopaste\ntestme\n\ntextpaste\ntest");
			EXPECT_CARET_COUNT(text_edit, 3);
			EXPECT_CARET_AT(text_edit, 0, 3, 4);
			EXPECT_CARET_AT(text_edit, 1, 6, 4);
			EXPECT_CARET_AT(text_edit, 2, 1, 4);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			text_edit->remove_secondary_carets();

			// Paste line per caret when the amount of lines is equal to the number of carets.
			text_edit->set_text("this is\nsome\n\ntext");
			place_caret(text_edit, 1, 2);
			add_carets(text_edit, { { 3, 4 }, { 0, 4 } });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 0, 0 }, { 1, 1 }, { 3, 3 } };
			paste_from_clipboard(DS, text_edit, "paste\ntest\n1");
			deliver_messages();
			CHECK(DS->clipboard_get() == "paste\ntest\n1");
			EXPECT_TEXT(text_edit, "thispaste is\nsotestme\n\ntext1");
			EXPECT_CARET_COUNT(text_edit, 3);
			EXPECT_CARET_AT(text_edit, 0, 1, 6);
			EXPECT_CARET_AT(text_edit, 1, 3, 5);
			EXPECT_CARET_AT(text_edit, 2, 0, 9);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			text_edit->remove_secondary_carets();

			// Cannot paste when not editable.
			text_edit->set_text("this is\nsome\n\ntext");
			place_caret(text_edit, 0, 4);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			DS->clipboard_set("no paste");

			{
				ReadOnlyScope read_only(text_edit);
				text_edit->paste();
			}
			deliver_messages();
			CHECK(DS->clipboard_get() == "no paste");
			EXPECT_TEXT(text_edit, "this is\nsome\n\ntext");
			EXPECT_CARET(text_edit, 0, 4);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
		}

		SUBCASE("[TextEdit] paste primary") {
			size_for_mouse(text_edit);

			text_edit->grab_focus();
			empty_clipboards(DS);

			// Select text with mouse to put into primary clipboard.
			text_edit->set_text("this is\nsome\n\ntext");
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			press_cell(text_edit, 0, 2);
			drag_cell(text_edit, 1, 3);
			release_cell(text_edit, 1, 3);
			CHECK(DS->clipboard_get() == "");
			CHECK(DS->clipboard_get_primary() == "is is\nsom");
			EXPECT_TEXT(text_edit, "this is\nsome\n\ntext");
			EXPECT_SELECTED(text_edit);
			EXPECT_SELECTED_TEXT(text_edit, "is is\nsom");
			EXPECT_ORIGIN(text_edit, 0, 2);
			EXPECT_CARET(text_edit, 1, 3);
			EXPECT_SILENT(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Middle click to paste at mouse.
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 3, 4 } };

			SEND_GUI_MOUSE_BUTTON_EVENT(text_edit->get_rect_at_line_column(3, 2).get_center() + Point2i(2, 0), MouseButton::MIDDLE, MouseButtonMask::MIDDLE, Key::NONE);
			CHECK(DS->clipboard_get_primary() == "is is\nsom");
			EXPECT_TEXT(text_edit, "this is\nsome\n\nteis is\nsomxt");
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 4, 3);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Paste at mouse position if there is only one caret.
			text_edit->set_text("this is\nsome\n\ntext");
			hover_cell(text_edit, 0, 1);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			DS->clipboard_set_primary("paste");
			lines_edited_args = { { 0, 0 } };

			text_edit->paste_primary_clipboard();
			deliver_messages();
			CHECK(DS->clipboard_get_primary() == "paste");
			EXPECT_TEXT(text_edit, "tpastehis is\nsome\n\ntext");
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 0, 6);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Paste at all carets if there are multiple carets.
			text_edit->set_text("this is\nsome\n\ntext");
			place_caret(text_edit, 1, 0);
			text_edit->add_caret(2, 0);
			hover_cell(text_edit, 0, 1);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			DS->clipboard_set_primary("paste");
			lines_edited_args = { { 1, 1 }, { 2, 2 } };

			text_edit->paste_primary_clipboard();
			deliver_messages();
			CHECK(DS->clipboard_get_primary() == "paste");
			EXPECT_TEXT(text_edit, "this is\npastesome\npaste\ntext");
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_AT(text_edit, 0, 1, 5);
			EXPECT_CARET_AT(text_edit, 1, 2, 5);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Cannot paste if not editable.
			text_edit->set_text("this is\nsome\n\ntext");
			place_caret(text_edit, 0, 4);
			hover_cell(text_edit, 1, 3);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			DS->clipboard_set("no paste");

			{
				ReadOnlyScope read_only(text_edit);
				text_edit->paste_primary_clipboard();
			}
			deliver_messages();
			CHECK(DS->clipboard_get() == "no paste");
			EXPECT_TEXT(text_edit, "this is\nsome\n\ntext");
			EXPECT_CARET(text_edit, 0, 4);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
		}

		SUBCASE("[TextEdit] cut when empty selection clipboard disabled") {
			text_edit->set_empty_selection_clipboard_enabled(false);
			DS->clipboard_set("");

			text_edit->set_text("this is\nsome\n");
			place_caret(text_edit, 0, 6);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			text_edit->cut();
			deliver_messages();
			CHECK(DS->clipboard_get() == "");
			EXPECT_TEXT(text_edit, "this is\nsome\n");
			EXPECT_CARET(text_edit, 0, 6);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
		}

		SUBCASE("[TextEdit] copy when empty selection clipboard disabled") {
			text_edit->set_empty_selection_clipboard_enabled(false);
			DS->clipboard_set("");

			text_edit->set_text("this is\nsome\n");
			place_caret(text_edit, 0, 6);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			text_edit->copy();
			deliver_messages();
			CHECK(DS->clipboard_get() == "");
			EXPECT_TEXT(text_edit, "this is\nsome\n");
			EXPECT_CARET(text_edit, 0, 6);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
		}

		UNWATCH_TEXT_SIGNALS(text_edit);
	}

	SUBCASE("[TextEdit] input") {
		WATCH_TEXT_SIGNALS(text_edit);

		Array lines_edited_args = { { 0, 0 } };

		SUBCASE("[TextEdit] ui_text_newline_above") {
			text_edit->set_text("this is some test text.\nthis is some test text.");
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Insert new line above.
			text_edit->select(0, 0, 0, 4);
			text_edit->add_caret(1, 4);
			EXPECT_CARET_COUNT(text_edit, 2);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 0, 1 }, { 2, 3 } };

			SEND_GUI_ACTION("ui_text_newline_above");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "\nthis is some test text.\n\nthis is some test text.");
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 2, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Undo.
			text_edit->undo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "this is some test text.\nthis is some test text.");
			EXPECT_SELECTION_AT(text_edit, 0, 0, 0, 0, 4);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 4);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, reverse_nested(lines_edited_args));

			// Redo.
			text_edit->redo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "\nthis is some test text.\n\nthis is some test text.");
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 2, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Does not work if not editable.
			place_caret(text_edit, 1, 4);
			text_edit->set_caret_line(3, false, true, -1, 1);
			text_edit->set_caret_column(4, false, 1);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			{
				ReadOnlyScope read_only(text_edit);
				SEND_GUI_ACTION("ui_text_newline_above");
				EXPECT_INPUT_HANDLED(text_edit);
				EXPECT_TEXT(text_edit, "\nthis is some test text.\n\nthis is some test text.");
				EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 1, 4);
				EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 3, 4);
				EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			}

			// Works on first line, empty lines, and only happens at caret for selections.
			text_edit->select(1, 10, 0, 0);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 0, 1 }, { 4, 5 } };

			SEND_GUI_ACTION("ui_text_newline_above");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "\n\nthis is some test text.\n\n\nthis is some test text.");
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 4, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Insert multiple new lines above from one line.
			text_edit->set_text("test");
			place_caret(text_edit, 0, 1);
			text_edit->add_caret(0, 3);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 0, 1 }, { 1, 2 } };

			SEND_GUI_ACTION("ui_text_newline_above");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "\n\ntest");
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
		}

		SUBCASE("[TextEdit] ui_text_newline_blank") {
			text_edit->set_text("this is some test text.\nthis is some test text.");
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Insert new line below.
			text_edit->select(0, 0, 0, 4);
			text_edit->add_caret(1, 4);
			EXPECT_CARET_COUNT(text_edit, 2);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 0, 1 }, { 2, 3 } };

			SEND_GUI_ACTION("ui_text_newline_blank");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "this is some test text.\n\nthis is some test text.\n");
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 1, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 3, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Undo.
			text_edit->undo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "this is some test text.\nthis is some test text.");
			EXPECT_SELECTION_AT(text_edit, 0, 0, 0, 0, 4);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 4);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, reverse_nested(lines_edited_args));

			// Redo.
			text_edit->redo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "this is some test text.\n\nthis is some test text.\n");
			EXPECT_CARET_AT(text_edit, 0, 1, 0);
			EXPECT_NOT_SELECTED_AT(text_edit, 0);
			EXPECT_CARET_AT(text_edit, 1, 3, 0);
			EXPECT_NOT_SELECTED_AT(text_edit, 1);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Does not work if not editable.
			{
				ReadOnlyScope read_only(text_edit);
				SEND_GUI_ACTION("ui_text_newline_blank");
				EXPECT_INPUT_HANDLED(text_edit);
				EXPECT_TEXT(text_edit, "this is some test text.\n\nthis is some test text.\n");
				EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 1, 0);
				EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 3, 0);
				EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			}

			// Insert multiple new lines below from one line.
			text_edit->set_text("test");
			place_caret(text_edit, 0, 1);
			text_edit->add_caret(0, 3);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 0, 1 }, { 0, 1 } };

			SEND_GUI_ACTION("ui_text_newline_blank");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "test\n\n");
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 2, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
		}

		SUBCASE("[TextEdit] ui_text_newline") {
			text_edit->set_text("this is some test text.\nthis is some test text.");
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Insert new line at caret.
			text_edit->select(0, 0, 0, 4);
			text_edit->add_caret(1, 4);
			EXPECT_CARET_COUNT(text_edit, 2);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			// Lines edited: deletion, insert line, insert line.
			lines_edited_args = { { 0, 0 }, { 0, 1 }, { 2, 3 } };

			SEND_GUI_ACTION("ui_text_newline");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "\n is some test text.\nthis\n is some test text.");
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 1, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 3, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Undo.
			text_edit->undo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "this is some test text.\nthis is some test text.");
			EXPECT_SELECTION_AT(text_edit, 0, 0, 0, 0, 4);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 4);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, reverse_nested(lines_edited_args));

			// Redo.
			text_edit->redo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "\n is some test text.\nthis\n is some test text.");
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 1, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 3, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Does not work if not editable.
			{
				ReadOnlyScope read_only(text_edit);
				SEND_GUI_ACTION("ui_text_newline");
				EXPECT_INPUT_HANDLED(text_edit);
				EXPECT_TEXT(text_edit, "\n is some test text.\nthis\n is some test text.");
				EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 1, 0);
				EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 3, 0);
				EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			}
		}

		SUBCASE("[TextEdit] ui_text_backspace_all_to_left") {
			Ref<InputEvent> tmpevent = InputEventKey::create_reference(Key::BACKSPACE | KeyModifierMask::ALT | KeyModifierMask::CMD_OR_CTRL);
			InputMap::get_singleton()->action_add_event("ui_text_backspace_all_to_left", tmpevent);

			text_edit->set_text("\nthis is some test text.\n\nthis is some test text.");
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Remove all text to the left.
			place_caret(text_edit, 1, 5);
			add_carets(text_edit, { { 1, 2 }, { 1, 8 } });
			lines_edited_args = { { 1, 1 } };
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			SEND_GUI_ACTION("ui_text_backspace_all_to_left");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "\nsome test text.\n\nthis is some test text.");
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 1, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Undo.
			text_edit->undo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "\nthis is some test text.\n\nthis is some test text.");
			EXPECT_CARET_COUNT(text_edit, 3);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 1, 5);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 2, 1, 8);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Redo.
			text_edit->redo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "\nsome test text.\n\nthis is some test text.");
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 1, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Acts as a normal backspace with selections.
			text_edit->select(1, 5, 1, 9, 0);
			add_selected_caret(text_edit, { 3, 7 }, { 3, 4 });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 3, 3 }, { 1, 1 } };

			SEND_GUI_ACTION("ui_text_backspace_all_to_left");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "\nsome  text.\n\nthis some test text.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 1, 5);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 3, 4);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Acts as a normal backspace when at the start of a line.
			set_caret_columns(text_edit, { 0, 0 });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 3, 2 }, { 1, 0 } };

			SEND_GUI_ACTION("ui_text_backspace_all_to_left");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "some  text.\nthis some test text.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Does not work if not editable.
			set_caret_columns(text_edit, { text_edit->get_line(0).length(), text_edit->get_line(1).length() });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			{
				ReadOnlyScope read_only(text_edit);
				SEND_GUI_ACTION("ui_text_backspace_all_to_left");
				EXPECT_INPUT_HANDLED(text_edit);
				EXPECT_TEXT(text_edit, "some  text.\nthis some test text.");
				EXPECT_CARET_COUNT(text_edit, 2);
				EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, text_edit->get_line(0).length());
				EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, text_edit->get_line(1).length());
				EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			}

			// Remove entire line content when at the end of the line.
			lines_edited_args = { { 1, 1 }, { 0, 0 } };

			SEND_GUI_ACTION("ui_text_backspace_all_to_left");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "\n");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			text_edit->remove_secondary_carets();

			// Removing newline effectively happens after removing text.
			text_edit->set_text("test\nlines");
			place_caret(text_edit, 1, 0);
			text_edit->add_caret(1, 4);

			SEND_GUI_ACTION("ui_text_backspace_all_to_left");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_TEXT(text_edit, "tests");
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_CARET_AT(text_edit, 0, 0, 4);
			text_edit->remove_secondary_carets();

			// Removing newline effectively happens after removing text, reverse caret order.
			text_edit->set_text("test\nlines");
			place_caret(text_edit, 1, 4);
			text_edit->add_caret(1, 0);

			SEND_GUI_ACTION("ui_text_backspace_all_to_left");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_TEXT(text_edit, "tests");
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_CARET_AT(text_edit, 0, 0, 4);
			text_edit->remove_secondary_carets();

			InputMap::get_singleton()->action_erase_event("ui_text_backspace_all_to_left", tmpevent);
		}

		SUBCASE("[TextEdit] ui_text_backspace_word") {
			text_edit->set_text("\nthis is some test text.\n\nthis is some test text.");
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Acts as a normal backspace with selections.
			text_edit->select(1, 8, 1, 15);
			add_selected_caret(text_edit, { 3, 10 }, { 3, 6 });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 3, 3 }, { 1, 1 } };

			SEND_GUI_ACTION("ui_text_backspace_word");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "\nthis is st text.\n\nthis ime test text.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 1, 8);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 3, 6);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			text_edit->end_complex_operation();

			lines_edited_args = { { 3, 2 }, { 1, 0 } };

			// Start of line should also be a normal backspace.
			set_caret_columns(text_edit, { 0, 0 });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			SEND_GUI_ACTION("ui_text_backspace_word");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "this is st text.\nthis ime test text.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Does not work if not editable.
			{
				ReadOnlyScope read_only(text_edit);
				SEND_GUI_ACTION("ui_text_backspace_word");
				EXPECT_INPUT_HANDLED(text_edit);
				EXPECT_TEXT(text_edit, "this is st text.\nthis ime test text.");
				EXPECT_CARET_COUNT(text_edit, 2);
				EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
				EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 0);
				EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			}

			// Close any open edit action so the removal below starts a new undo step.
			text_edit->start_action(TextEdit::ACTION_NONE);

			// Remove text to the start of the word to the left of the caret.
			set_caret_columns(text_edit, { text_edit->get_line(0).length(), 12 });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 1, 1 }, { 0, 0 } };

			SEND_GUI_ACTION("ui_text_backspace_word");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "this is st \nthis ime t text.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 11);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 9);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Undo.
			text_edit->undo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "this is st text.\nthis ime test text.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 16);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 12);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, reverse_nested(lines_edited_args));

			// Redo.
			text_edit->redo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "this is st \nthis ime t text.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 11);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 9);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Removing newline effectively happens after removing text.
			text_edit->set_text("test\nlines");
			place_caret(text_edit, 1, 0);
			text_edit->add_caret(1, 4);

			SEND_GUI_ACTION("ui_text_backspace_word");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_TEXT(text_edit, "tests");
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_CARET_AT(text_edit, 0, 0, 4);
			text_edit->remove_secondary_carets();

			// Removing newline effectively happens after removing text, reverse caret order.
			text_edit->set_text("test\nlines");
			place_caret(text_edit, 1, 4);
			text_edit->add_caret(1, 0);

			SEND_GUI_ACTION("ui_text_backspace_word");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_TEXT(text_edit, "tests");
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_CARET_AT(text_edit, 0, 0, 4);
			text_edit->remove_secondary_carets();

			// Remove when there are no words, only symbols.
			text_edit->set_text("#{}");
			place_caret(text_edit, 0, 3);

			SEND_GUI_ACTION("ui_text_backspace_word");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_TEXT(text_edit, "");
			EXPECT_CARET_AT(text_edit, 0, 0, 0);
		}

		SUBCASE("[TextEdit] ui_text_backspace_word same line") {
			text_edit->set_text("test longwordtest test");
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Multiple carets on the same line is handled.
			place_caret(text_edit, 0, 4);
			add_carets(text_edit, { { 0, 11 }, { 0, 15 }, { 0, 9 } });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			lines_edited_args = { { 0, 0 }, { 0, 0 } };

			SEND_GUI_ACTION("ui_text_backspace_word");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, " st test");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 0, 1);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			text_edit->undo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "test longwordtest test");
			EXPECT_CARET_COUNT(text_edit, 4);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 4);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 0, 11);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 2, 0, 15);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 3, 0, 9);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, reverse_nested(lines_edited_args));

			text_edit->redo();
			deliver_messages();
			EXPECT_TEXT(text_edit, " st test");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 0, 1);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
		}

		SUBCASE("[TextEdit] ui_text_backspace") {
			text_edit->set_text("\nthis is some test text.\n\nthis is some test text.");
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Remove selected text when there are selections.
			text_edit->select(1, 0, 1, 4);
			text_edit->add_caret(3, 4);
			text_edit->select(3, 5, 3, 2, 1);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 3, 3 }, { 1, 1 } };

			SEND_GUI_ACTION("ui_text_backspace");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "\n is some test text.\n\nthis some test text.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 1, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 3, 2);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Undo remove selection.
			text_edit->undo();
			deliver_messages();
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_TEXT(text_edit, "\nthis is some test text.\n\nthis is some test text.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_SELECTION_AT(text_edit, 0, 1, 0, 1, 4);
			EXPECT_SELECTION_AT(text_edit, 1, 3, 5, 3, 2);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, reverse_nested(lines_edited_args));

			// Redo remove selection.
			text_edit->redo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "\n is some test text.\n\nthis some test text.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 1, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 3, 2);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Remove the newline when at start of line.
			text_edit->set_caret_column(0, false, 1);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 3, 2 }, { 1, 0 } };

			SEND_GUI_ACTION("ui_text_backspace");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, " is some test text.\nthis some test text.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Undo remove newline.
			text_edit->undo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "\n is some test text.\n\nthis some test text.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 1, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 3, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, reverse_nested(lines_edited_args));

			// Redo remove newline.
			text_edit->redo();
			deliver_messages();
			EXPECT_TEXT(text_edit, " is some test text.\nthis some test text.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Does not work if not editable.
			set_caret_columns(text_edit, { text_edit->get_line(0).length(), 15 });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			{
				ReadOnlyScope read_only(text_edit);
				SEND_GUI_ACTION("ui_text_backspace");
				EXPECT_INPUT_HANDLED(text_edit);
				EXPECT_TEXT(text_edit, " is some test text.\nthis some test text.");
				EXPECT_CARET_COUNT(text_edit, 2);
				EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, text_edit->get_line(0).length());
				EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 15);
				EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			}

			// Close any open edit action so the removal below starts a new undo step.
			text_edit->start_action(TextEdit::ACTION_NONE);

			// Backspace removes character to the left.
			lines_edited_args = { { 1, 1 }, { 0, 0 } };

			SEND_GUI_ACTION("ui_text_backspace");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, " is some test text\nthis some testtext.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 18);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 14);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Backspace another character without changing caret.
			SEND_GUI_ACTION("ui_text_backspace");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, " is some test tex\nthis some testext.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 17);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 13);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Undo both backspaces.
			lines_edited_args = { { 1, 1 }, { 0, 0 }, { 1, 1 }, { 0, 0 } };

			text_edit->undo();
			deliver_messages();
			EXPECT_TEXT(text_edit, " is some test text.\nthis some test text.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 19);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 15);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, reverse_nested(lines_edited_args));

			// Redo both backspaces.
			text_edit->redo();
			deliver_messages();
			EXPECT_TEXT(text_edit, " is some test tex\nthis some testext.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 17);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 13);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Backspace with multiple carets that will overlap.
			text_edit->remove_secondary_carets();
			place_caret(text_edit, 0, 8);
			add_carets(text_edit, { { 0, 7 }, { 0, 9 } });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 0, 0 }, { 0, 0 }, { 0, 0 } };

			SEND_GUI_ACTION("ui_text_backspace");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, " is sotest tex\nthis some testext.");
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 0, 6);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Select each line of text, from right to left. Remove selection to column 0.
			text_edit->select(0, text_edit->get_line(0).length(), 0, 0);
			text_edit->add_caret(1, 0);
			text_edit->select(1, text_edit->get_line(1).length(), 1, 0, 1);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 1, 1 }, { 0, 0 } };

			SEND_GUI_ACTION("ui_text_backspace");
			EXPECT_TEXT(text_edit, "\n");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_CARET_CHANGED);

			// Backspace at start of first line does nothing.
			reset_carets(text_edit);
			place_caret(text_edit, 0, 0);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			SEND_GUI_ACTION("ui_text_backspace");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "\n");
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_CARET_WITHOUT_SELECTION(text_edit, 0, 0);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
		}

		SUBCASE("[TextEdit] ui_text_delete_all_to_right") {
			Ref<InputEvent> tmpevent = InputEventKey::create_reference(Key::BACKSPACE | KeyModifierMask::ALT | KeyModifierMask::CMD_OR_CTRL);
			InputMap::get_singleton()->action_add_event("ui_text_delete_all_to_right", tmpevent);

			text_edit->set_text("this is some test text.\nthis is some test text.\n");
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Remove all text to right of caret.
			place_caret(text_edit, 0, 18);
			add_carets(text_edit, { { 0, 16 }, { 0, 20 } });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 0, 0 } };

			SEND_GUI_ACTION("ui_text_delete_all_to_right");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "this is some tes\nthis is some test text.\n");
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 16);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Undo.
			lines_edited_args = { { 0, 0 } };

			text_edit->undo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "this is some test text.\nthis is some test text.\n");
			EXPECT_CARET_COUNT(text_edit, 3);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 18);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 0, 16);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 2, 0, 20);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Redo.
			text_edit->redo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "this is some tes\nthis is some test text.\n");
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 16);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Acts as a normal delete with selections.
			text_edit->select(0, 0, 0, 4);
			add_selected_caret(text_edit, { 1, 8 }, { 1, 4 });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 0, 0 }, { 1, 1 } };

			SEND_GUI_ACTION("ui_text_delete_all_to_right");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, " is some tes\nthissome test text.\n");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 4);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Does nothing when caret is at end of line.
			set_caret_columns(text_edit, { text_edit->get_line(0).length(), text_edit->get_line(1).length() });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			SEND_GUI_ACTION("ui_text_delete_all_to_right");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, " is some tes\nthissome test text.\n");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, text_edit->get_line(0).length());
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, text_edit->get_line(1).length());
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Does not work if not editable.
			set_caret_columns(text_edit, { 0, 0 });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			{
				ReadOnlyScope read_only(text_edit);
				SEND_GUI_ACTION("ui_text_delete_all_to_right");
				EXPECT_INPUT_HANDLED(text_edit);
				EXPECT_TEXT(text_edit, " is some tes\nthissome test text.\n");
				EXPECT_CARET_COUNT(text_edit, 2);
				EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
				EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 0);
				EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			}

			// Delete entire line.
			SEND_GUI_ACTION("ui_text_delete_all_to_right");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "\n\n");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 0);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_CARET_CHANGED);

			InputMap::get_singleton()->action_erase_event("ui_text_delete_all_to_right", tmpevent);
		}

		SUBCASE("[TextEdit] ui_text_delete_word") {
			text_edit->set_caret_mid_grapheme_enabled(true);
			CHECK(text_edit->is_caret_mid_grapheme_enabled());

			text_edit->set_text("this is some test text.\n\nthis is some test text.\n");
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Acts as a normal delete with selections.
			text_edit->select(0, 8, 0, 15);
			add_selected_caret(text_edit, { 2, 10 }, { 2, 6 });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 0, 0 }, { 2, 2 } };

			SEND_GUI_ACTION("ui_text_delete_word");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "this is st text.\n\nthis ime test text.\n");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 8);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 2, 6);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Removes newlines when at end of line.
			set_caret_columns(text_edit, { text_edit->get_line(0).length(), text_edit->get_line(2).length() });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 1, 0 }, { 2, 1 } };

			SEND_GUI_ACTION("ui_text_delete_word");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "this is st text.\nthis ime test text.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, text_edit->get_line(0).length());
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, text_edit->get_line(1).length());
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Does not work if not editable.
			set_caret_columns(text_edit, { 0, 10 });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			{
				ReadOnlyScope read_only(text_edit);
				SEND_GUI_ACTION("ui_text_delete_word");
				EXPECT_INPUT_HANDLED(text_edit);
				EXPECT_TEXT(text_edit, "this is st text.\nthis ime test text.");
				EXPECT_CARET_COUNT(text_edit, 2);
				EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
				EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 10);
				EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			}

			// Close any open edit action so the removal below starts a new undo step.
			text_edit->start_action(TextEdit::ACTION_NONE);

			// Delete to the end of the word right of the caret.
			lines_edited_args = { { 0, 0 }, { 1, 1 } };

			SEND_GUI_ACTION("ui_text_delete_word");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, " is st text.\nthis ime t text.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 10);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_CARET_CHANGED);

			// Undo.
			text_edit->undo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "this is st text.\nthis ime test text.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 10);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED, reverse_nested(lines_edited_args));
			EXPECT_SILENT(SIGNAL_CARET_CHANGED);

			// Redo.
			text_edit->redo();
			deliver_messages();
			EXPECT_TEXT(text_edit, " is st text.\nthis ime t text.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 10);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_CARET_CHANGED);

			// Delete one word with multiple carets.
			text_edit->remove_secondary_carets();
			text_edit->set_text("onelongword test");
			place_caret(text_edit, 0, 6);
			add_carets(text_edit, { { 0, 9 }, { 0, 3 } });
			lines_edited_args = { { 0, 0 } };
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			SEND_GUI_ACTION("ui_text_delete_word");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "one test");
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 3);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Removing newline effectively happens after removing text.
			text_edit->set_text("test\nlines");
			place_caret(text_edit, 0, 2);
			text_edit->add_caret(0, 4);

			SEND_GUI_ACTION("ui_text_delete_word");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_TEXT(text_edit, "telines");
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_CARET_AT(text_edit, 0, 0, 2);
			text_edit->remove_secondary_carets();

			// Removing newline effectively happens after removing text, reverse caret order.
			text_edit->set_text("test\nlines");
			place_caret(text_edit, 0, 4);
			text_edit->add_caret(0, 2);

			SEND_GUI_ACTION("ui_text_delete_word");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_TEXT(text_edit, "telines");
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_CARET_AT(text_edit, 0, 0, 2);
			text_edit->remove_secondary_carets();

			// Remove when there are no words, only symbols.
			text_edit->set_text("#{}");
			place_caret(text_edit, 0, 0);

			SEND_GUI_ACTION("ui_text_delete_word");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_TEXT(text_edit, "");
			EXPECT_CARET_AT(text_edit, 0, 0, 0);
		}

		SUBCASE("[TextEdit] ui_text_delete_word same line") {
			text_edit->set_text("test longwordtest test");
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Multiple carets on the same line is handled.
			place_caret(text_edit, 0, 0);
			add_carets(text_edit, { { 0, 11 }, { 0, 15 }, { 0, 9 } });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			lines_edited_args = { { 0, 0 }, { 0, 0 } };

			SEND_GUI_ACTION("ui_text_delete_word");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, " long test");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 0, 5);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			lines_edited_args = { { 0, 0 }, { 0, 0 } };

			text_edit->undo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "test longwordtest test");
			EXPECT_CARET_COUNT(text_edit, 4);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 0, 11);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 2, 0, 15);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 3, 0, 9);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, reverse_nested(lines_edited_args));

			text_edit->redo();
			deliver_messages();
			EXPECT_TEXT(text_edit, " long test");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 0, 5);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
		}

		SUBCASE("[TextEdit] ui_text_delete") {
			text_edit->set_caret_mid_grapheme_enabled(true);
			CHECK(text_edit->is_caret_mid_grapheme_enabled());

			text_edit->set_text("this is some test text.\n\nthis is some test text.\n");
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Remove selected text when there are selections.
			text_edit->select(0, 0, 0, 4);
			add_selected_caret(text_edit, { 2, 5 }, { 2, 2 });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 0, 0 }, { 2, 2 } };

			SEND_GUI_ACTION("ui_text_delete");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, " is some test text.\n\nthis some test text.\n");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 2, 2);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Undo remove selection.
			text_edit->undo();
			deliver_messages();
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_TEXT(text_edit, "this is some test text.\n\nthis is some test text.\n");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_SELECTION_AT(text_edit, 0, 0, 0, 0, 4);
			EXPECT_SELECTION_AT(text_edit, 1, 2, 5, 2, 2);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, reverse_nested(lines_edited_args));

			// Redo remove selection.
			text_edit->redo();
			deliver_messages();
			EXPECT_TEXT(text_edit, " is some test text.\n\nthis some test text.\n");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 2, 2);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Remove newline when at end of line.
			set_caret_columns(text_edit, { text_edit->get_line(0).length(), text_edit->get_line(2).length() });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			lines_edited_args = { { 1, 0 }, { 2, 1 } };

			SEND_GUI_ACTION("ui_text_delete");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, " is some test text.\nthis some test text.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 19);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 20);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Undo remove newline.
			text_edit->undo();
			deliver_messages();
			EXPECT_TEXT(text_edit, " is some test text.\n\nthis some test text.\n");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 19);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 2, 20);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, reverse_nested(lines_edited_args));

			// Redo remove newline.
			text_edit->redo();
			deliver_messages();
			EXPECT_TEXT(text_edit, " is some test text.\nthis some test text.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 19);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 20);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Does not work if not editable.
			set_caret_columns(text_edit, { 0, 15 });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			{
				ReadOnlyScope read_only(text_edit);
				SEND_GUI_ACTION("ui_text_delete");
				EXPECT_INPUT_HANDLED(text_edit);
				EXPECT_TEXT(text_edit, " is some test text.\nthis some test text.");
				EXPECT_CARET_COUNT(text_edit, 2);
				EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
				EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 15);
				EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			}

			// Close any open edit action so the removal below starts a new undo step.
			text_edit->start_action(TextEdit::EditAction::ACTION_NONE);

			// Delete removes character to the right.
			lines_edited_args = { { 0, 0 }, { 1, 1 } };

			SEND_GUI_ACTION("ui_text_delete");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "is some test text.\nthis some test ext.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 15);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_CARET_CHANGED);

			// Delete another character without changing caret.
			SEND_GUI_ACTION("ui_text_delete");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "s some test text.\nthis some test xt.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 15);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_CARET_CHANGED);

			// Undo both deletes.
			lines_edited_args = { { 0, 0 }, { 1, 1 }, { 0, 0 }, { 1, 1 } };

			text_edit->undo();
			deliver_messages();
			EXPECT_TEXT(text_edit, " is some test text.\nthis some test text.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 15);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED, reverse_nested(lines_edited_args));
			EXPECT_SILENT(SIGNAL_CARET_CHANGED);

			// Redo both deletes.
			text_edit->redo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "s some test text.\nthis some test xt.");
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 15);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED, lines_edited_args);
			EXPECT_SILENT(SIGNAL_CARET_CHANGED);

			// Delete at end of last line does nothing.
			text_edit->remove_secondary_carets();
			place_caret(text_edit, 1, 18);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			SEND_GUI_ACTION("ui_text_delete");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "s some test text.\nthis some test xt.");
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 1, 18);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
		}

		SUBCASE("[TextEdit] ui_text_caret_word_left") {
			text_edit->set_text("\nthis is some test text.\nthis is some test text.");
			place_caret(text_edit, 1, 15);
			text_edit->add_caret(2, 10);
			select_spans(text_edit, { { 1, 10, 1, 15 }, { 2, 15, 2, 10 } });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Deselect to start of previous word when selection is right to left.
			// Select to start of next word when selection is left to right.
#ifdef MACOS_ENABLED
			SEND_GUI_KEY_EVENT(Key::LEFT | KeyModifierMask::ALT | KeyModifierMask::SHIFT);
#else
			SEND_GUI_KEY_EVENT(Key::LEFT | KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT);
#endif
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET_COUNT(text_edit, 2);

			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "me ");
			EXPECT_CARET_AT(text_edit, 0, 1, 13);
			EXPECT_ORIGIN_AT(text_edit, 0, 1, 10);
			CHECK(text_edit->is_caret_after_selection_origin(0));

			EXPECT_SELECTED_AT(text_edit, 1);
			EXPECT_SELECTED_TEXT_AT(text_edit, 1, "some te");
			EXPECT_CARET_AT(text_edit, 1, 2, 8);
			EXPECT_ORIGIN_AT(text_edit, 1, 2, 15);
			CHECK_FALSE(text_edit->is_caret_after_selection_origin(1));

			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Select to start of word with shift.
			text_edit->deselect();
			set_caret_columns(text_edit, { 7, 16 });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

#ifdef MACOS_ENABLED
			SEND_GUI_KEY_EVENT(Key::LEFT | KeyModifierMask::ALT | KeyModifierMask::SHIFT);
#else
			SEND_GUI_KEY_EVENT(Key::LEFT | KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT);
#endif
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET_COUNT(text_edit, 2);

			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "is");
			EXPECT_CARET_AT(text_edit, 0, 1, 5);
			EXPECT_ORIGIN_AT(text_edit, 0, 1, 7);
			CHECK_FALSE(text_edit->is_caret_after_selection_origin(0));

			EXPECT_SELECTED_AT(text_edit, 1);
			EXPECT_SELECTED_TEXT_AT(text_edit, 1, "tes");
			EXPECT_CARET_AT(text_edit, 1, 2, 13);
			EXPECT_ORIGIN_AT(text_edit, 1, 2, 16);
			CHECK_FALSE(text_edit->is_caret_after_selection_origin(1));

			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Deselect and move caret to start of next word without shift.
			SEND_GUI_ACTION("ui_text_caret_word_left");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 1, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 2, 8);
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Moves to end of previous line when at start of line. Does nothing at start of text.
			place_caret(text_edit, 0, 0);
			text_edit->set_caret_column(0, false, 1);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			SEND_GUI_ACTION("ui_text_caret_word_left");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 23);
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Move when there are no words, only symbols.
			text_edit->set_text("#{}");
			place_caret(text_edit, 0, 3);

			SEND_GUI_ACTION("ui_text_caret_word_left");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET_AT(text_edit, 0, 0, 0);
		}

		SUBCASE("[TextEdit] ui_text_caret_left") {
			text_edit->set_text("\nthis is some test text.\nthis is some test text.");
			place_caret(text_edit, 1, 7);
			text_edit->select(1, 3, 1, 7);
			add_selected_caret(text_edit, { 2, 7 }, { 2, 3 });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Remove one character from selection when selection is left to right.
			// Add one character to selection when selection is right to left.
			SEND_GUI_KEY_EVENT(Key::LEFT | KeyModifierMask::SHIFT);
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "s i");
			EXPECT_CARET_AT(text_edit, 0, 1, 6);
			EXPECT_ORIGIN_AT(text_edit, 0, 1, 3);
			CHECK(text_edit->is_caret_after_selection_origin(0));

			EXPECT_SELECTED_AT(text_edit, 1);
			EXPECT_SELECTED_TEXT_AT(text_edit, 1, "is is");
			EXPECT_CARET_AT(text_edit, 1, 2, 2);
			EXPECT_ORIGIN_AT(text_edit, 1, 2, 7);
			CHECK_FALSE(text_edit->is_caret_after_selection_origin(1));

			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Deselect and put caret at selection start without shift.
			SEND_GUI_ACTION("ui_text_caret_left");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 1, 3);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 2, 2);
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Move caret one character to the left.
			SEND_GUI_ACTION("ui_text_caret_left");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 1, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 2, 1);
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Select one character to the left with shift and no existing selection.
			SEND_GUI_KEY_EVENT(Key::LEFT | KeyModifierMask::SHIFT);
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "h");
			EXPECT_CARET_AT(text_edit, 0, 1, 1);
			EXPECT_ORIGIN_AT(text_edit, 0, 1, 2);
			CHECK_FALSE(text_edit->is_caret_after_selection_origin(0));

			EXPECT_SELECTED_AT(text_edit, 1);
			EXPECT_SELECTED_TEXT_AT(text_edit, 1, "t");
			EXPECT_CARET_AT(text_edit, 1, 2, 0);
			EXPECT_ORIGIN_AT(text_edit, 1, 2, 1);
			CHECK_FALSE(text_edit->is_caret_after_selection_origin(1));

			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Moves to end of previous line when at start of line. Does nothing at start of text.
			text_edit->deselect();
			place_caret(text_edit, 0, 0);
			text_edit->set_caret_column(0, false, 1);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			SEND_GUI_ACTION("ui_text_caret_left");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 23);
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Selects to end of previous line when at start of line.
			text_edit->remove_secondary_carets();
			place_caret(text_edit, 1, 0);
			text_edit->select(1, 1, 1, 0);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			SEND_GUI_KEY_EVENT(Key::LEFT | KeyModifierMask::SHIFT);
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "\nt");
			EXPECT_CARET_AT(text_edit, 0, 0, 0);
			EXPECT_ORIGIN_AT(text_edit, 0, 1, 1);
			CHECK_FALSE(text_edit->is_caret_after_selection_origin(0));
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Merge selections when they overlap.
			place_caret(text_edit, 1, 4);
			text_edit->select(1, 6, 1, 4);
			text_edit->add_caret(1, 8);
			text_edit->select(1, 8, 1, 6, 1);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			EXPECT_CARET_COUNT(text_edit, 2);

			SEND_GUI_KEY_EVENT(Key::LEFT | KeyModifierMask::SHIFT);
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "s is ");
			EXPECT_CARET_AT(text_edit, 0, 1, 3);
			EXPECT_ORIGIN_AT(text_edit, 0, 1, 8);
			CHECK_FALSE(text_edit->is_caret_after_selection_origin(0));
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);
		}

		SUBCASE("[TextEdit] ui_text_caret_word_right") {
			text_edit->set_text("this is some test text\n\nthis is some test text");
			place_caret(text_edit, 0, 15);
			text_edit->add_caret(2, 10);
			select_spans(text_edit, { { 0, 10, 0, 15 }, { 2, 15, 2, 10 } });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Select to end of next word when selection is right to left.
			// Deselect to end of previous word when selection is left to right.
#ifdef MACOS_ENABLED
			SEND_GUI_KEY_EVENT(Key::RIGHT | KeyModifierMask::ALT | KeyModifierMask::SHIFT);
#else
			SEND_GUI_KEY_EVENT(Key::RIGHT | KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT);
#endif
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "me test");
			EXPECT_CARET_AT(text_edit, 0, 0, 17);
			EXPECT_ORIGIN_AT(text_edit, 0, 0, 10);
			CHECK(text_edit->is_caret_after_selection_origin(0));

			EXPECT_SELECTED_AT(text_edit, 1);
			EXPECT_SELECTED_TEXT_AT(text_edit, 1, " te");
			EXPECT_CARET_AT(text_edit, 1, 2, 12);
			EXPECT_ORIGIN_AT(text_edit, 1, 2, 15);
			CHECK_FALSE(text_edit->is_caret_after_selection_origin(1));

			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Select to end of word with shift.
			text_edit->deselect();
			set_caret_columns(text_edit, { 13, 15 });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
#ifdef MACOS_ENABLED
			SEND_GUI_KEY_EVENT(Key::RIGHT | KeyModifierMask::ALT | KeyModifierMask::SHIFT);
#else
			SEND_GUI_KEY_EVENT(Key::RIGHT | KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT);
#endif
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "test");
			EXPECT_CARET_AT(text_edit, 0, 0, 17);
			EXPECT_ORIGIN_AT(text_edit, 0, 0, 13);
			CHECK(text_edit->is_caret_after_selection_origin(0));

			EXPECT_SELECTED_AT(text_edit, 1);
			EXPECT_SELECTED_TEXT_AT(text_edit, 1, "st");
			EXPECT_CARET_AT(text_edit, 1, 2, 17);
			EXPECT_ORIGIN_AT(text_edit, 1, 2, 15);
			CHECK(text_edit->is_caret_after_selection_origin(1));

			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Deselect and move caret to end of next word without shift.
			SEND_GUI_ACTION("ui_text_caret_word_right");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 22);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 2, 22);
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Moves to start of next line when at end of line. Does nothing at end of text.
			SEND_GUI_ACTION("ui_text_caret_word_right");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 1, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 2, 22);
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Move when there are no words, only symbols.
			text_edit->set_text("#{}");
			place_caret(text_edit, 0, 0);

			SEND_GUI_ACTION("ui_text_caret_word_right");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET_AT(text_edit, 0, 0, 3);
		}

		SUBCASE("[TextEdit] ui_text_caret_right") {
			text_edit->set_text("this is some test text\n\nthis is some test text");
			place_caret(text_edit, 0, 19);
			text_edit->select(0, 15, 0, 19);
			add_selected_caret(text_edit, { 2, 19 }, { 2, 15 });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Remove one character from selection when selection is right to left.
			// Add one character to selection when selection is left to right.
			SEND_GUI_KEY_EVENT(Key::RIGHT | KeyModifierMask::SHIFT);
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "st te");
			EXPECT_CARET_AT(text_edit, 0, 0, 20);
			EXPECT_ORIGIN_AT(text_edit, 0, 0, 15);
			CHECK(text_edit->is_caret_after_selection_origin(0));

			EXPECT_SELECTED_AT(text_edit, 1);
			EXPECT_SELECTED_TEXT_AT(text_edit, 1, "t t");
			EXPECT_CARET_AT(text_edit, 1, 2, 16);
			EXPECT_ORIGIN_AT(text_edit, 1, 2, 19);
			CHECK_FALSE(text_edit->is_caret_after_selection_origin(1));

			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Deselect and put caret at selection end without shift.
			SEND_GUI_ACTION("ui_text_caret_right");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 20);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 2, 19);
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Move caret one character to the right.
			SEND_GUI_ACTION("ui_text_caret_right");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 0, 21);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 2, 20);
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Select one character to the right with shift and no existing selection.
			SEND_GUI_KEY_EVENT(Key::RIGHT | KeyModifierMask::SHIFT);
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "t");
			EXPECT_CARET_AT(text_edit, 0, 0, 22);
			EXPECT_ORIGIN_AT(text_edit, 0, 0, 21);
			CHECK(text_edit->is_caret_after_selection_origin(0));

			EXPECT_SELECTED_AT(text_edit, 1);
			EXPECT_SELECTED_TEXT_AT(text_edit, 1, "x");
			EXPECT_CARET_AT(text_edit, 1, 2, 21);
			EXPECT_ORIGIN_AT(text_edit, 1, 2, 20);
			CHECK(text_edit->is_caret_after_selection_origin(1));

			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Moves to start of next line when at end of line. Does nothing at end of text.
			text_edit->deselect();
			place_caret(text_edit, 0, 22);
			text_edit->set_caret_column(22, false, 1);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			SEND_GUI_ACTION("ui_text_caret_right");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET_COUNT(text_edit, 2);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 0, 1, 0);
			EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 2, 22);
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Selects to start of next line when at end of line.
			text_edit->remove_secondary_carets();
			place_caret(text_edit, 0, 22);
			text_edit->select(0, 21, 0, 22);
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);

			SEND_GUI_KEY_EVENT(Key::RIGHT | KeyModifierMask::SHIFT);
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "t\n");
			EXPECT_CARET_AT(text_edit, 0, 1, 0);
			EXPECT_ORIGIN_AT(text_edit, 0, 0, 21);
			CHECK(text_edit->is_caret_after_selection_origin(0));
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Merge selections when they overlap.
			place_caret(text_edit, 0, 4);
			text_edit->select(0, 4, 0, 6);
			add_selected_caret(text_edit, { 0, 6 }, { 0, 8 });
			deliver_messages();
			DROP_SIGNALS(SIGNAL_CARET_CHANGED);
			EXPECT_CARET_COUNT(text_edit, 2);

			SEND_GUI_KEY_EVENT(Key::RIGHT | KeyModifierMask::SHIFT);
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET_COUNT(text_edit, 1);
			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, " is s");
			EXPECT_CARET_AT(text_edit, 0, 0, 9);
			EXPECT_ORIGIN_AT(text_edit, 0, 0, 4);
			CHECK(text_edit->is_caret_after_selection_origin(0));
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);
		}

		SUBCASE("[TextEdit] ui_text_caret_up") {
			fill_narrow_wrapped(text_edit, "this is some\nother test\nlines\ngo here\nthis is some\nother test\nlines\ngo here");
			place_caret(text_edit, 3, 7);

			text_edit->add_caret(7, 7);
			EXPECT_CARET_COUNT(text_edit, 2);

			deliver_messages();
			// Lines 0 and 4 are wrapped into 2 parts: 'this is ' and 'some'.
			CHECK(text_edit->is_line_wrapped(0));
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Select + up should select everything to the left on that line.
			SEND_GUI_KEY_EVENT(Key::UP | KeyModifierMask::SHIFT);
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET(text_edit, 2, 5);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "\ngo here");
			EXPECT_SELECTED_AT(text_edit, 0);

			EXPECT_CARET_AT(text_edit, 1, 6, 5);
			EXPECT_SELECTED_TEXT_AT(text_edit, 1, "\ngo here");
			EXPECT_SELECTED_AT(text_edit, 1);
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Should deselect and move up.
			SEND_GUI_ACTION("ui_text_caret_up");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET(text_edit, 1, 8);
			EXPECT_NOT_SELECTED_AT(text_edit, 0);

			EXPECT_CARET_AT(text_edit, 1, 5, 8);
			EXPECT_NOT_SELECTED_AT(text_edit, 1);
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Normal up over wrapped line.
			SEND_GUI_ACTION("ui_text_caret_up");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET(text_edit, 0, 12);
			EXPECT_NOT_SELECTED_AT(text_edit, 0);

			EXPECT_CARET_AT(text_edit, 1, 4, 12);
			EXPECT_NOT_SELECTED_AT(text_edit, 1);
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Normal up over wrapped line to line 0.
			text_edit->set_caret_column(12, false);
			SEND_GUI_ACTION("ui_text_caret_up");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET(text_edit, 0, 7);
			EXPECT_NOT_SELECTED_AT(text_edit, 0);

			EXPECT_CARET_AT(text_edit, 1, 4, 7);
			EXPECT_NOT_SELECTED_AT(text_edit, 1);
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Normal up from column 0 to a wrapped line.
			text_edit->remove_secondary_carets();
			place_caret(text_edit, 5, 0);
			SEND_GUI_ACTION("ui_text_caret_up");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET(text_edit, 4, 8);
			EXPECT_NOT_SELECTED_AT(text_edit, 0);

			// Normal up to column 0 of a wrapped line.
			SEND_GUI_ACTION("ui_text_caret_up");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET(text_edit, 4, 0);
			EXPECT_NOT_SELECTED_AT(text_edit, 0);
		}

		SUBCASE("[TextEdit] ui_text_caret_down") {
			fill_narrow_wrapped(text_edit, "go here\nlines\nother test\nthis is some\ngo here\nlines\nother test\nthis is some");
			place_caret(text_edit, 0, 7);

			text_edit->add_caret(4, 7);
			EXPECT_CARET_COUNT(text_edit, 2);

			deliver_messages();

			// Lines 3 and 7 are wrapped into 2 parts: 'this is ' and 'some'.
			CHECK(text_edit->is_line_wrapped(3));
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			// Select + down should select everything to the right on that line.
			SEND_GUI_KEY_EVENT(Key::DOWN | KeyModifierMask::SHIFT);
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET(text_edit, 1, 5);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "\nlines");
			EXPECT_SELECTED_AT(text_edit, 0);

			EXPECT_CARET_AT(text_edit, 1, 5, 5);
			EXPECT_SELECTED_TEXT_AT(text_edit, 1, "\nlines");
			EXPECT_SELECTED_AT(text_edit, 1);
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Should deselect and move down.
			SEND_GUI_ACTION("ui_text_caret_down");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET(text_edit, 2, 8);
			EXPECT_NOT_SELECTED_AT(text_edit, 0);

			EXPECT_CARET_AT(text_edit, 1, 6, 8);
			EXPECT_NOT_SELECTED_AT(text_edit, 1);
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Normal down over wrapped line.
			SEND_GUI_ACTION("ui_text_caret_down");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET(text_edit, 3, 7);
			EXPECT_NOT_SELECTED_AT(text_edit, 0);

			EXPECT_CARET_AT(text_edit, 1, 7, 7);
			EXPECT_NOT_SELECTED_AT(text_edit, 1);
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Normal down over wrapped line to last wrapped line.
			text_edit->set_caret_column(7, false);
			SEND_GUI_ACTION("ui_text_caret_down");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET(text_edit, 3, 12);
			EXPECT_NOT_SELECTED_AT(text_edit, 0);

			EXPECT_CARET_AT(text_edit, 1, 7, 12);
			EXPECT_NOT_SELECTED_AT(text_edit, 1);
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			// Normal down to column 0 of a wrapped line.
			text_edit->remove_secondary_carets();
			place_caret(text_edit, 3, 0);
			SEND_GUI_ACTION("ui_text_caret_down");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET(text_edit, 3, 8);
			EXPECT_NOT_SELECTED_AT(text_edit, 0);

			// Normal down out of visual column 0 of a wrapped line moves to start of next line.
			SEND_GUI_ACTION("ui_text_caret_down");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET(text_edit, 4, 0);
			EXPECT_NOT_SELECTED_AT(text_edit, 0);
		}

		SUBCASE("[TextEdit] ui_text_caret_document_start") {
			fill_narrow_wrapped(text_edit, "this is some\nother test\nlines\ngo here");
			place_caret(text_edit, 4, 7);

			text_edit->add_caret(3, 2);
			EXPECT_CARET_COUNT(text_edit, 2);

			deliver_messages();

			CHECK(text_edit->is_line_wrapped(0));
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

#ifdef MACOS_ENABLED
			SEND_GUI_KEY_EVENT(Key::UP | KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT);
#else
			SEND_GUI_KEY_EVENT(Key::HOME | KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT);
#endif
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "this is some\nother test\nlines\ngo here");
			EXPECT_CARET(text_edit, 0, 0);
			EXPECT_SELECTED_TEXT(text_edit, "this is some\nother test\nlines\ngo here");
			EXPECT_SELECTED(text_edit);
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);
			EXPECT_CARET_COUNT(text_edit, 1);

			SEND_GUI_ACTION("ui_text_caret_document_start");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "this is some\nother test\nlines\ngo here");
			EXPECT_CARET(text_edit, 0, 0);
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
		}

		SUBCASE("[TextEdit] ui_text_caret_document_end") {
			fill_narrow_wrapped(text_edit, "go here\nlines\nother test\nthis is some");
			place_caret(text_edit, 0, 0);

			text_edit->add_caret(1, 0);
			EXPECT_CARET_COUNT(text_edit, 2);
			deliver_messages();

			CHECK(text_edit->is_line_wrapped(3));
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

#ifdef MACOS_ENABLED
			SEND_GUI_KEY_EVENT(Key::DOWN | KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT);
#else
			SEND_GUI_KEY_EVENT(Key::END | KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT);
#endif
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "go here\nlines\nother test\nthis is some");
			EXPECT_CARET(text_edit, 3, 12);
			EXPECT_SELECTED_TEXT(text_edit, "go here\nlines\nother test\nthis is some");
			EXPECT_SELECTED(text_edit);
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);
			EXPECT_CARET_COUNT(text_edit, 1);

			SEND_GUI_ACTION("ui_text_caret_document_end");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "go here\nlines\nother test\nthis is some");
			EXPECT_CARET(text_edit, 3, 12);
			EXPECT_NOT_SELECTED(text_edit);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
		}

		SUBCASE("[TextEdit] ui_text_caret_line_start") {
			fill_narrow_wrapped(text_edit, "  this is some\n  this is some");
			place_caret(text_edit, 0, text_edit->get_line(0).length());

			text_edit->add_caret(1, text_edit->get_line(1).length());
			EXPECT_CARET_COUNT(text_edit, 2);
			deliver_messages();

			CHECK(text_edit->is_line_wrapped(0));
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

#ifdef MACOS_ENABLED
			SEND_GUI_KEY_EVENT(Key::LEFT | KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT);
#else
			SEND_GUI_KEY_EVENT(Key::HOME | KeyModifierMask::SHIFT);
#endif
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET(text_edit, 0, 10);
			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "some");

			EXPECT_CARET_AT(text_edit, 1, 1, 10);
			EXPECT_SELECTED_AT(text_edit, 1);
			EXPECT_SELECTED_TEXT_AT(text_edit, 1, "some");
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			SEND_GUI_ACTION("ui_text_caret_line_start");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET(text_edit, 0, 2);
			EXPECT_NOT_SELECTED_AT(text_edit, 0);

			EXPECT_CARET_AT(text_edit, 1, 1, 2);
			EXPECT_NOT_SELECTED_AT(text_edit, 1);
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			SEND_GUI_ACTION("ui_text_caret_line_start");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET(text_edit, 0, 0);
			EXPECT_NOT_SELECTED_AT(text_edit, 0);

			EXPECT_CARET_AT(text_edit, 1, 1, 0);
			EXPECT_NOT_SELECTED_AT(text_edit, 1);
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			SEND_GUI_ACTION("ui_text_caret_line_start");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET(text_edit, 0, 2);
			EXPECT_NOT_SELECTED_AT(text_edit, 0);

			EXPECT_CARET_AT(text_edit, 1, 1, 2);
			EXPECT_NOT_SELECTED_AT(text_edit, 1);
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);
		}

		SUBCASE("[TextEdit] ui_text_caret_line_end") {
			fill_narrow_wrapped(text_edit, "  this is some\n  this is some");
			place_caret(text_edit, 0, 0);

			text_edit->add_caret(1, 0);
			EXPECT_CARET_COUNT(text_edit, 2);
			deliver_messages();

			CHECK(text_edit->is_line_wrapped(0));
			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

#ifdef MACOS_ENABLED
			SEND_GUI_KEY_EVENT(Key::RIGHT | KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT);
#else
			SEND_GUI_KEY_EVENT(Key::END | KeyModifierMask::SHIFT);
#endif
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET(text_edit, 0, 9);
			EXPECT_SELECTED_AT(text_edit, 0);
			EXPECT_SELECTED_TEXT_AT(text_edit, 0, "  this is");

			EXPECT_CARET_AT(text_edit, 1, 1, 9);
			EXPECT_SELECTED_AT(text_edit, 1);
			EXPECT_SELECTED_TEXT_AT(text_edit, 1, "  this is");
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);

			SEND_GUI_ACTION("ui_text_caret_line_end");
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET(text_edit, 0, text_edit->get_line(0).length());
			EXPECT_NOT_SELECTED_AT(text_edit, 0);

			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_CARET_AT(text_edit, 1, 1, text_edit->get_line(1).length());
			EXPECT_NOT_SELECTED_AT(text_edit, 1);
			EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
			EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED);
		}

		SUBCASE("[TextEdit] unicode") {
			text_edit->set_text("\n");
			place_caret(text_edit, 0, 0);

			text_edit->add_caret(1, 0);
			EXPECT_CARET_COUNT(text_edit, 2);
			text_edit->insert_text_at_caret("a");
			deliver_messages();

			DROP_SIGNALS(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);

			lines_edited_args = { { 0, 0 }, { 1, 1 } };

			SEND_GUI_KEY_EVENT(Key::A);
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "aA\naA");
			EXPECT_CARET_COLUMN(text_edit, 2);
			CHECK(text_edit->get_caret_column(1) == 2);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Undo reverts both carets.
			text_edit->undo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "a\na");
			EXPECT_CARET_COLUMN(text_edit, 1);
			CHECK(text_edit->get_caret_column(1) == 1);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, reverse_nested(lines_edited_args));

			// Redo.
			text_edit->redo();
			deliver_messages();
			EXPECT_TEXT(text_edit, "aA\naA");
			EXPECT_CARET_COLUMN(text_edit, 2);
			CHECK(text_edit->get_caret_column(1) == 2);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			// Does not work if not editable.
			{
				ReadOnlyScope read_only(text_edit);
				SEND_GUI_KEY_EVENT(Key::A);
				CHECK_FALSE(text_edit->get_viewport()->is_input_handled()); // Should this be handled?
				EXPECT_TEXT(text_edit, "aA\naA");
				EXPECT_CARET_COLUMN(text_edit, 2);
				CHECK(text_edit->get_caret_column(1) == 2);
				EXPECT_SILENT(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
			}

			lines_edited_args = { { 0, 0 }, { 0, 0 }, { 1, 1 }, { 1, 1 } };

			select_spans(text_edit, { { 0, 0, 0, 1 }, { 1, 0, 1, 1 } });
			SEND_GUI_KEY_EVENT(Key::B);
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "BA\nBA");
			EXPECT_CARET_COLUMN(text_edit, 1);
			CHECK(text_edit->get_caret_column(1) == 1);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			SEND_GUI_ACTION("ui_text_toggle_insert_mode");
			CHECK(text_edit->is_overtype_mode_enabled());

			SEND_GUI_KEY_EVENT(Key::B);
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "BB\nBB");
			EXPECT_CARET_COLUMN(text_edit, 2);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);

			select_spans(text_edit, { { 0, 0, 0, 1 }, { 1, 0, 1, 1 } });
			SEND_GUI_KEY_EVENT(Key::A);
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "AB\nAB");
			EXPECT_CARET_COLUMN(text_edit, 1);
			CHECK(text_edit->get_caret_column(1) == 1);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
			text_edit->set_overtype_mode_enabled(false);
			CHECK_FALSE(text_edit->is_overtype_mode_enabled());

			lines_edited_args = { { 0, 0 }, { 1, 1 } };

			SEND_GUI_KEY_EVENT(Key::TAB);
			EXPECT_INPUT_HANDLED(text_edit);
			EXPECT_TEXT(text_edit, "A\tB\nA\tB");
			EXPECT_CARET_COLUMN(text_edit, 2);
			CHECK(text_edit->get_caret_column(1) == 2);
			EXPECT_EDIT_EMITTED(SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED, lines_edited_args);
		}

		UNWATCH_TEXT_SIGNALS(text_edit);
	}

	heap_delete(text_edit);
}

TEST_CASE("[Stage][TextEdit] context menu") {
	TextEdit *text_edit = heap_new(TextEdit);
	Stage::get_singleton()->get_root()->add_child(text_edit);

	text_edit->set_size(Size2(800, 200));
	text_edit->set_line(0, "Lorem ipsum dolor sit amet, consectetur adipiscing elit. Donec vasius mattis leo, sed porta ex lacinia bibendum. Nunc bibendum pellentesque.");
	deliver_messages();

	// A right click opens the menu only when the menu is enabled.
	const struct {
		bool enabled;
		int click_x;
	} clicks[] = { { false, 600 }, { true, 700 } };
	for (const auto &click : clicks) {
		text_edit->set_context_menu_enabled(click.enabled);
		CHECK(text_edit->is_context_menu_enabled() == click.enabled);

		CHECK_FALSE(text_edit->is_menu_visible());
		SEND_GUI_MOUSE_BUTTON_EVENT(Point2i(click.click_x, 10), MouseButton::RIGHT, MouseButtonMask::RIGHT, Key::NONE);
		CHECK(text_edit->is_menu_visible() == click.enabled);
	}

	heap_delete(text_edit);
}

TEST_CASE("[Stage][TextEdit] versioning") {
	TextEdit *text_edit = heap_new(TextEdit);
	Stage::get_singleton()->get_root()->add_child(text_edit);

	// Action undo / redo states are tested in the action test e.g selection_delete.
	expect_history(text_edit, { 0, 0, false, false });

	// Nested complex operations count as one undo step each time they close.
	for (int depth = 0; depth < 3; depth++) {
		text_edit->begin_complex_operation();
	}

	text_edit->insert_text_at_caret("test");
	expect_history(text_edit, { 1, 0, true, false });

	text_edit->end_complex_operation();

	// Can undo and redo mid op.
	text_edit->insert_text_at_caret(" nested");
	expect_history(text_edit, { 2, 0, true, false });
	text_edit->undo();

	CHECK(text_edit->has_redo());
	text_edit->redo();

	text_edit->end_complex_operation();

	text_edit->insert_text_at_caret(" ops");
	expect_history(text_edit, { 3, 0, true, false });

	text_edit->end_complex_operation();

	text_edit->tag_saved_version();
	CHECK(text_edit->get_saved_version() == 3);

	text_edit->undo();
	EXPECT_LINE(text_edit, 0, "");
	expect_history(text_edit, { 0, 3, false, true });

	text_edit->redo();
	EXPECT_LINE(text_edit, 0, "test ops nested");
	expect_history(text_edit, { 3, 3, true, false });

	// Clearing the history keeps the version counter, which may deserve a reset.
	text_edit->clear_undo_history();
	expect_history(text_edit, { 3, 0, false, false });

	SUBCASE("[TextEdit] versioning selection") {
		text_edit->set_text("Orblit Engine\nWaiting for Orblit\nTest Text for multi carat\nLine 4 Text");
		text_edit->set_multiple_carets_enabled(true);

		reset_carets(text_edit);
		place_caret(text_edit, 0, 0);

		EXPECT_CARET_COUNT(text_edit, 1);

		Array caret_index = { 0 };

		for (int i = 1; i < 4; i++) {
			caret_index.push_back(text_edit->add_caret(i, 0));
			CHECK((int)caret_index.back() >= 0);
		}

		EXPECT_CARET_COUNT(text_edit, 4);

		for (int i = 0; i < 4; i++) {
			text_edit->select(i, 0, i, 5, caret_index[i]);
		}

		// One caret per line, each holding the first five characters of its line.
		const auto expect_first_words_selected = [&]() {
			EXPECT_CARET_COUNT(text_edit, 4);
			for (int line = 0; line < 4; line++) {
				const int caret = caret_index[line];
				CHECK(text_edit->has_selection(caret));
				EXPECT_SELECTION_SPAN_AT(text_edit, caret, line, 0, line, 5);
			}
		};
		expect_first_words_selected();
		text_edit->begin_complex_operation();
		text_edit->deselect();
		text_edit->set_text("New Line Text");
		text_edit->select(0, 0, 0, 7, 0);
		text_edit->end_complex_operation();

		EXPECT_CARET_COUNT(text_edit, 1);
		EXPECT_SELECTED_TEXT_AT(text_edit, 0, "New Lin");

		text_edit->undo();
		expect_first_words_selected();
	}

	heap_delete(text_edit);
}

TEST_CASE("[Stage][TextEdit] search") {
	TextEdit *text_edit = heap_new(TextEdit);
	Stage::get_singleton()->get_root()->add_child(text_edit);

	text_edit->set_text("hay needle, hay\nHAY NEEDLE, HAY\nwordword.word.word");
	const int length = text_edit->get_line(1).length();

	constexpr uint32_t MATCH_CASE = TextEdit::SEARCH_MATCH_CASE;
	constexpr uint32_t WHOLE_WORDS = TextEdit::SEARCH_WHOLE_WORDS;
	constexpr uint32_t BACKWARDS = TextEdit::SEARCH_BACKWARDS;
	const Point2i none(-1, -1);

	const SearchCase found_cases[] = {
		{ "test", 0, 0, 0, none },
		{ "test", MATCH_CASE, 0, 0, none },
		{ "test", WHOLE_WORDS, 0, 0, none },
		{ "test", BACKWARDS, 0, 0, none },
		{ "test", 0, 1, length, none },
		{ "test", MATCH_CASE, 1, length, none },
		{ "test", WHOLE_WORDS, 1, length, none },
		{ "test", BACKWARDS, 1, length, none },

		{ "needle", 0, 0, 0, { 4, 0 } },
		{ "needle", 0, 1, length, { 4, 0 } },
		{ "needle", 0, 0, 5, { 4, 1 } },
		{ "needle", BACKWARDS, 0, 0, { 4, 1 } },
		{ "needle", BACKWARDS, 1, 5, { 4, 1 } },
		{ "needle", BACKWARDS, 1, 3, { 4, 0 } },

		{ "needle", MATCH_CASE, 0, 0, { 4, 0 } },
		{ "needle", MATCH_CASE | BACKWARDS, 0, 0, { 4, 0 } },
		{ "needle", WHOLE_WORDS | MATCH_CASE, 0, 0, { 4, 0 } },
		{ "needle", WHOLE_WORDS | MATCH_CASE | BACKWARDS, 0, 0, { 4, 0 } },

		// A whole word search skips a prefix of a longer word.
		{ "need", MATCH_CASE, 0, 0, { 4, 0 } },
		{ "need", MATCH_CASE | BACKWARDS, 0, 0, { 4, 0 } },
		{ "need", WHOLE_WORDS | MATCH_CASE, 0, 0, none },
		{ "need", WHOLE_WORDS | MATCH_CASE | BACKWARDS, 0, 0, none },

		{ "word", WHOLE_WORDS, 2, 0, { 9, 2 } },
		{ "word", WHOLE_WORDS, 2, 10, { 14, 2 } },
		{ ".word", WHOLE_WORDS, 2, 0, { 8, 2 } },
		{ "word.", WHOLE_WORDS, 2, 0, { 9, 2 } },
	};
	for (const SearchCase &search : found_cases) {
		INFO("needle " << search.needle << " from " << search.line << "," << search.column);
		CHECK(text_edit->search(search.needle, search.flags, search.line, search.column) == search.expected);
	}

	// An empty needle and a start outside the text find nothing.
	const SearchCase refused_cases[] = {
		{ "", 0, 0, 0, none },
		{ "needle", 0, -1, 0, none },
		{ "needle", 0, 0, -1, none },
		{ "needle", 0, 100, 0, none },
		{ "needle", 0, 0, 100, none },
	};
	MUTE_ERROR_PRINTING;
	for (const SearchCase &search : refused_cases) {
		CHECK(text_edit->search(search.needle, search.flags, search.line, search.column) == search.expected);
	}
	UNMUTE_ERROR_PRINTING;

	heap_delete(text_edit);
}

TEST_CASE("[Stage][TextEdit] search backwards ends on a partial match at the start of a line") {
	TextEdit *text_edit = heap_new(TextEdit);
	Stage::get_singleton()->get_root()->add_child(text_edit);
	const uint32_t flags = TextEdit::SEARCH_WHOLE_WORDS | TextEdit::SEARCH_MATCH_CASE | TextEdit::SEARCH_BACKWARDS;

	text_edit->set_text("wordword");
	CHECK(text_edit->search("word", flags, 0, 8) == Point2i(-1, -1));

	text_edit->set_text("foobar\nfoo");
	CHECK(text_edit->search("foo", flags, 0, 6) == Point2i(0, 1));

	heap_delete(text_edit);
}

TEST_CASE("[Stage][TextEdit] mouse") {
	TextEdit *text_edit = heap_new(TextEdit);
	Stage::get_singleton()->get_root()->add_child(text_edit);

	text_edit->set_size(Size2(800, 200));

	CHECK(text_edit->get_rect_at_line_column(0, 0).get_position() == Point2i(0, 0));

	text_edit->set_line(0, "A");
	deliver_messages();
	CHECK(text_edit->get_rect_at_line_column(0, 1).get_position().x > 0);

	text_edit->clear(); // Necessary, otherwise the following test cases fail.

	text_edit->set_line(0, "Lorem ipsum dolor sit amet, consectetur adipiscing elit. Donec vasius mattis leo, sed porta ex lacinia bibendum. Nunc bibendum pellentesque.");
	deliver_messages();

	CHECK(text_edit->get_word_at_pos(text_edit->get_pos_at_line_column(0, 1)) == "Lorem");
	CHECK(text_edit->get_word_at_pos(text_edit->get_pos_at_line_column(0, 9)) == "ipsum");

	// Cells outside the text, and the last cell, which is out of view.
	MUTE_ERROR_PRINTING;
	const Vector2i unreachable_cells[] = { { 0, -1 }, { -1, 0 }, { -1, -1 }, { 0, 500 }, { 2, 0 }, { 2, 500 }, { 0, text_edit->get_line(0).length() - 1 } };
	for (const Vector2i &cell : unreachable_cells) {
		CHECK(text_edit->get_pos_at_line_column(cell.x, cell.y) == Point2i(-1, -1));
	}
	UNMUTE_ERROR_PRINTING;

	// Add method to get drawn column count?
	const Point2i start_pos = text_edit->get_pos_at_line_column(0, 0);
	const Point2i end_pos = text_edit->get_pos_at_line_column(0, 104);

	CHECK(text_edit->get_line_column_at_pos(start_pos) == Point2i(0, 0));
	CHECK(text_edit->get_line_column_at_pos(end_pos) == Point2i(103, 0));

	// Should this return Point2i(-1, -1) if its also < 0 not just > vis_lines.
	struct PickCase {
		Point2i offset;
		bool clamp_line;
		Point2i expected;
	};
	const PickCase pick_cases[] = {
		{ { -100, 0 }, false, { 88, 0 } },
		{ { 0, 100 }, false, { -1, -1 } },
		{ { -100, 100 }, false, { -1, -1 } },
		{ { 0, -100 }, false, { 103, 0 } },
		{ { -100, -100 }, false, { 88, 0 } },
		{ { -100, 0 }, true, { 88, 0 } },
		{ { 0, 100 }, true, { 140, 0 } },
		{ { -100, 100 }, true, { 140, 0 } },
		{ { 0, -100 }, true, { 103, 0 } },
		{ { -100, -100 }, true, { 88, 0 } },
	};
	for (const PickCase &pick : pick_cases) {
		CHECK(text_edit->get_line_column_at_pos(end_pos + pick.offset, pick.clamp_line) == pick.expected);
	}

	heap_delete(text_edit);
}

TEST_CASE("[Stage][TextEdit] caret") {
	TextEdit *text_edit = heap_new(TextEdit);
	text_edit->set_context_menu_enabled(false); // Prohibit sending InputEvents to the context menu.
	Stage::get_singleton()->get_root()->add_child(text_edit);

	text_edit->set_size(Size2(800, 200));
	text_edit->grab_focus();
	text_edit->set_line(0, "ffi");

	text_edit->set_caret_mid_grapheme_enabled(true);
	CHECK(text_edit->is_caret_mid_grapheme_enabled());

	// The caret steps through each part of the ligature.
	const struct {
		const char *action;
		int column;
	} grapheme_steps[] = { { "ui_text_caret_right", 1 }, { "ui_text_caret_right", 2 }, { "ui_text_caret_right", 3 }, { "ui_text_caret_left", 2 } };
	for (const auto &step : grapheme_steps) {
		SEND_GUI_ACTION(step.action);
		EXPECT_CARET_COLUMN(text_edit, step.column);
	}

	text_edit->set_line(0, "Lorem  ipsum dolor sit amet, consectetur adipiscing elit. Donec vasius mattis leo, sed porta ex lacinia bibendum. Nunc bibendum pellentesque.");
	for (int i = 0; i < 3; i++) {
		text_edit->insert_line_at(0, "Lorem  ipsum dolor sit amet, consectetur adipiscing elit. Donec vasius mattis leo, sed porta ex lacinia bibendum. Nunc bibendum pellentesque.");
	}
	deliver_messages();

	for (const bool blinks : { false, true }) {
		text_edit->set_caret_blink_enabled(blinks);
		CHECK(text_edit->is_caret_blink_enabled() == blinks);
	}

	text_edit->set_caret_blink_interval(10);
	CHECK(text_edit->get_caret_blink_interval() == 10);

	MUTE_ERROR_PRINTING;
	for (const float refused_interval : { -1.0f, 0.0f }) {
		text_edit->set_caret_blink_interval(refused_interval);
		CHECK(text_edit->get_caret_blink_interval() == 10);
	}
	UNMUTE_ERROR_PRINTING;

	for (const TextEdit::CaretType type : { TextEdit::CaretType::CARET_TYPE_LINE, TextEdit::CaretType::CARET_TYPE_BLOCK, TextEdit::CaretType::CARET_TYPE_LINE }) {
		text_edit->set_caret_type(type);
		CHECK(text_edit->get_caret_type() == type);
	}

	int caret_col = text_edit->get_caret_column();
	for (const bool moves : { false, true }) {
		text_edit->set_move_caret_on_right_click_enabled(moves);
		CHECK(text_edit->is_move_caret_on_right_click_enabled() == moves);

		SEND_GUI_MOUSE_BUTTON_EVENT(Point2i(100, 1), MouseButton::RIGHT, MouseButtonMask::RIGHT, Key::NONE);
		CHECK((text_edit->get_caret_column() != caret_col) == moves);
	}

	text_edit->set_move_caret_on_right_click_enabled(false);
	CHECK_FALSE(text_edit->is_move_caret_on_right_click_enabled());

	// The word is joined across carets. A caret just after a word still reads it, and a gap reads nothing.
	const struct {
		int column;
		int second_caret_column; // Negative for none.
		const char *word;
	} words[] = { { 0, -1, "Lorem" }, { 4, -1, "Lorem" }, { 1, 15, "Lorem\ndolor" }, { 5, -1, "Lorem" }, { 6, -1, "" } };
	for (const auto &entry : words) {
		text_edit->set_caret_column(entry.column);
		if (entry.second_caret_column >= 0) {
			text_edit->add_caret(0, entry.second_caret_column);
		}
		CHECK(text_edit->get_word_under_caret() == entry.word);
		text_edit->remove_secondary_carets();
	}

	// Requests outside the text are clamped.
	for (const Vector2i &line_request : { Vector2i(1, 1), Vector2i(-1, 0), Vector2i(100, 3) }) {
		text_edit->set_caret_line(line_request.x);
		EXPECT_CARET_LINE(text_edit, line_request.y);
	}
	for (const Vector2i &column_request : { Vector2i(-1, 0), Vector2i(10000000, 141) }) {
		text_edit->set_caret_column(column_request.x);
		EXPECT_CARET_COLUMN(text_edit, column_request.y);
	}

	heap_delete(text_edit);
}

TEST_CASE("[Stage][TextEdit] multicaret") {
	TextEdit *text_edit = heap_new(TextEdit);
	Stage::get_singleton()->get_root()->add_child(text_edit);
	text_edit->set_multiple_carets_enabled(true);

	SIGNAL_WATCH(text_edit, "caret_changed");

	text_edit->set_text("this is\nsome test\ntext");
	place_caret(text_edit, 0, 0);
	deliver_messages();
	DROP_SIGNALS(SIGNAL_CARET_CHANGED);

	SUBCASE("[TextEdit] add remove caret") {
		// Overlapping.
		CHECK(text_edit->add_caret(0, 0) == -1);
		deliver_messages();
		EXPECT_SILENT(SIGNAL_CARET_CHANGED);

		// Select.
		text_edit->select(2, 4, 0, 0);

		// A caret cannot start inside the selection or outside the text.
		const Vector2i refused_positions[] = { { 0, 0 }, { 2, 4 }, { 1, 2 }, { -1, 0 }, { 5, 0 }, { 0, 100 } };
		for (const Vector2i &position : refused_positions) {
			CHECK(text_edit->add_caret(position.x, position.y) == -1);
		}

		deliver_messages();
		EXPECT_SILENT(SIGNAL_CARET_CHANGED);

		EXPECT_CARET_COUNT(text_edit, 1);

		text_edit->deselect();
		EXPECT_SILENT(SIGNAL_CARET_CHANGED);

		CHECK(text_edit->add_caret(0, 1) == 1);
		deliver_messages();
		EXPECT_EMITTED(SIGNAL_CARET_CHANGED);
		EXPECT_CARET_COUNT(text_edit, 2);

		EXPECT_CARET_AT(text_edit, 0, 0, 0);

		EXPECT_CARET_AT(text_edit, 1, 0, 1);

		MUTE_ERROR_PRINTING;
		text_edit->remove_caret(-1);
		text_edit->remove_caret(5);
		UNMUTE_ERROR_PRINTING;
		EXPECT_CARET_COUNT(text_edit, 2);
		EXPECT_SILENT(SIGNAL_CARET_CHANGED);

		text_edit->remove_caret(0);
		EXPECT_SILENT(SIGNAL_CARET_CHANGED);
		EXPECT_CARET_COUNT(text_edit, 1);
		EXPECT_CARET_AT(text_edit, 0, 0, 1);

		MUTE_ERROR_PRINTING;
		text_edit->remove_caret(0);
		EXPECT_CARET_COUNT(text_edit, 1);
		UNMUTE_ERROR_PRINTING;
	}

	SUBCASE("[TextEdit] sort carets") {
		const auto expect_caret_order = [&](const Vector<int> &order) {
			CHECK(text_edit->get_sorted_carets() == order);
		};

		// Ascending order.
		text_edit->remove_secondary_carets();
		add_carets(text_edit, { { 0, 1 }, { 1, 0 } });
		expect_caret_order({ 0, 1, 2 });

		// Descending order.
		text_edit->remove_secondary_carets();
		text_edit->set_caret_line(1);
		add_carets(text_edit, { { 0, 1 }, { 0, 0 } });
		expect_caret_order({ 2, 1, 0 });

		// Mixed order.
		text_edit->remove_secondary_carets();
		text_edit->set_caret_line(0);
		add_carets(text_edit, { { 1, 0 }, { 0, 1 }, { 1, 1 } });
		expect_caret_order({ 0, 2, 1, 3 });

		// Overlapping carets.
		text_edit->remove_secondary_carets();
		add_carets(text_edit, { { 0, 1 }, { 1, 2 }, { 0, 2 } });
		text_edit->set_caret_column(1, false, 3);
		expect_caret_order({ 0, 1, 3, 2 });

		// Sorted by selection start.
		text_edit->remove_secondary_carets();
		text_edit->select(1, 3, 1, 5);
		add_selected_caret(text_edit, { 1, 0 }, { 2, 0 });
		expect_caret_order({ 1, 0 });
	}

	SUBCASE("[TextEdit] merge carets") {
		text_edit->set_text("this is some text\nfor selection");
		deliver_messages();

		// Don't merge carets that are not overlapping.
		place_caret(text_edit, 0, 4);
		add_carets(text_edit, { { 0, 6 }, { 1, 6 } });
		text_edit->merge_overlapping_carets();
		EXPECT_CARET_COUNT(text_edit, 3);
		EXPECT_NOT_SELECTED(text_edit);
		EXPECT_CARET_AT(text_edit, 0, 0, 4);
		EXPECT_CARET_AT(text_edit, 1, 0, 6);
		EXPECT_CARET_AT(text_edit, 2, 1, 6);
		text_edit->remove_secondary_carets();

		// Don't merge when in a multicaret edit.
		text_edit->begin_multicaret_edit();
		place_caret(text_edit, 0, 4);
		text_edit->add_caret(0, 4);
		text_edit->merge_overlapping_carets();
		CHECK(text_edit->is_in_mulitcaret_edit());
		EXPECT_NOT_SELECTED(text_edit);
		EXPECT_CARET_COUNT(text_edit, 2);
		EXPECT_CARET_AT(text_edit, 0, 0, 4);
		EXPECT_CARET_AT(text_edit, 1, 0, 4);

		// Merge overlapping carets. Merge at the end of the multicaret edit.
		text_edit->end_multicaret_edit();
		CHECK_FALSE(text_edit->is_in_mulitcaret_edit());
		EXPECT_NOT_SELECTED(text_edit);
		EXPECT_CARET_COUNT(text_edit, 1);
		EXPECT_CARET_AT(text_edit, 0, 0, 4);

		// Don't merge selections that are not overlapping.
		place_caret(text_edit, 0, 4);
		add_carets(text_edit, { { 0, 2 }, { 1, 4 } });
		select_spans(text_edit, { { 0, 4, 1, 2 }, { 0, 2, 0, 3 }, { 1, 4, 1, 8 } });
		text_edit->merge_overlapping_carets();
		EXPECT_CARET_COUNT(text_edit, 3);
		EXPECT_SELECTED_AT(text_edit, 0);
		EXPECT_SELECTED_AT(text_edit, 1);
		EXPECT_SELECTED_AT(text_edit, 2);
		reset_carets(text_edit);

		// Don't merge selections that are only touching.
		place_caret(text_edit, 0, 4);
		text_edit->add_caret(1, 2);
		select_spans(text_edit, { { 0, 4, 1, 2 }, { 1, 2, 1, 5 } });
		text_edit->merge_overlapping_carets();
		EXPECT_CARET_COUNT(text_edit, 2);
		EXPECT_SELECTED_AT(text_edit, 0);
		EXPECT_SELECTED_AT(text_edit, 1);
		reset_carets(text_edit);

		// Merge carets into selection.
		place_caret(text_edit, 0, 3);
		add_carets(text_edit, { { 0, 2 }, { 1, 4 }, { 1, 8 }, { 1, 10 } });
		text_edit->select(0, 2, 1, 8, 0);
		text_edit->merge_overlapping_carets();
		EXPECT_CARET_COUNT(text_edit, 2);
		EXPECT_SELECTED_AT(text_edit, 0);
		EXPECT_SELECTION_SPAN_AT(text_edit, 0, 0, 2, 1, 8);
		CHECK(text_edit->is_caret_after_selection_origin(0));
		EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 10);
		reset_carets(text_edit);

		// Merge partially overlapping selections.
		place_caret(text_edit, 0, 1);
		add_carets(text_edit, { { 0, 2 }, { 0, 3 } });
		select_spans(text_edit, { { 0, 2, 0, 6 }, { 0, 4, 1, 3 }, { 1, 0, 1, 5 } });
		text_edit->merge_overlapping_carets();
		EXPECT_CARET_COUNT(text_edit, 1);
		EXPECT_SELECTED_AT(text_edit, 0);
		EXPECT_SELECTION_SPAN_AT(text_edit, 0, 0, 2, 1, 5);
		CHECK(text_edit->is_caret_after_selection_origin(0));
		reset_carets(text_edit);

		// Merge smaller overlapping selection into a bigger one.
		place_caret(text_edit, 0, 1);
		add_carets(text_edit, { { 0, 2 }, { 0, 3 } });
		select_spans(text_edit, { { 0, 2, 0, 6 }, { 0, 8, 1, 3 }, { 0, 2, 1, 5 } });
		text_edit->merge_overlapping_carets();
		EXPECT_CARET_COUNT(text_edit, 1);
		EXPECT_SELECTED_AT(text_edit, 0);
		EXPECT_SELECTION_SPAN_AT(text_edit, 0, 0, 2, 1, 5);
		CHECK(text_edit->is_caret_after_selection_origin(0));
		reset_carets(text_edit);

		// Merge equal overlapping selections.
		place_caret(text_edit, 0, 1);
		text_edit->add_caret(0, 2);
		select_spans(text_edit, { { 0, 2, 1, 6 }, { 0, 2, 1, 6 } });
		text_edit->merge_overlapping_carets();
		EXPECT_SELECTED_AT(text_edit, 0);
		EXPECT_SELECTION_SPAN_AT(text_edit, 0, 0, 2, 1, 6);
		CHECK(text_edit->is_caret_after_selection_origin(0));
	}

	SUBCASE("[TextEdit] collapse carets") {
		text_edit->set_text("this is some text\nfor selection");

		// Collapse carets in range, dont affect other carets.
		add_carets(text_edit, { { 0, 9 }, { 1, 0 }, { 1, 2 }, { 1, 6 } });
		text_edit->begin_multicaret_edit();

		text_edit->collapse_carets(0, 8, 1, 2);
		EXPECT_CARET_COUNT(text_edit, 5);
		EXPECT_NOT_SELECTED(text_edit);
		EXPECT_CARET_AT(text_edit, 0, 0, 0);
		EXPECT_CARET_AT(text_edit, 1, 0, 8);
		EXPECT_CARET_AT(text_edit, 2, 0, 8);
		EXPECT_CARET_AT(text_edit, 3, 1, 2);
		EXPECT_CARET_AT(text_edit, 4, 1, 6);
		const bool collapsed[] = { false, true, true, false, false };
		for (int caret = 0; caret < 5; caret++) {
			CHECK(text_edit->multicaret_edit_ignore_caret(caret) == collapsed[caret]);
		}

		// Collapsed carets get merged at the end of the edit.
		text_edit->end_multicaret_edit();
		EXPECT_CARET_COUNT(text_edit, 4);
		EXPECT_NOT_SELECTED(text_edit);
		EXPECT_CARET_AT(text_edit, 0, 0, 0);
		EXPECT_CARET_AT(text_edit, 1, 0, 8);
		EXPECT_CARET_AT(text_edit, 2, 1, 2);
		EXPECT_CARET_AT(text_edit, 3, 1, 6);
		text_edit->remove_secondary_carets();

		// Collapse inclusive.
		place_caret(text_edit, 0, 3);
		text_edit->add_caret(1, 2);
		text_edit->collapse_carets(0, 3, 1, 2, true);
		EXPECT_CARET_COUNT(text_edit, 1);
		EXPECT_CARET_WITHOUT_SELECTION(text_edit, 0, 3);
		text_edit->remove_secondary_carets();

		// Deselect if selection was encompassed.
		text_edit->select(0, 5, 0, 7);
		text_edit->collapse_carets(0, 3, 1, 2);
		EXPECT_CARET_WITHOUT_SELECTION(text_edit, 0, 3);

		// Clamp only caret end of selection.
		text_edit->select(0, 1, 0, 7);
		text_edit->collapse_carets(0, 3, 1, 2);
		EXPECT_SELECTION(text_edit, 0, 1, 0, 3);
		text_edit->deselect();

		// Clamp only selection origin end of selection.
		text_edit->select(0, 7, 0, 1);
		text_edit->collapse_carets(0, 3, 1, 2);
		EXPECT_SELECTION(text_edit, 0, 3, 0, 1);
		text_edit->deselect();
	}

	SUBCASE("[TextEdit] add caret at carets") {
		text_edit->remove_secondary_carets();
		place_caret(text_edit, 1, 9);

		// Add caret below. Column will clamp.
		text_edit->add_caret_at_carets(true);
		EXPECT_CARET_COUNT(text_edit, 2);
		EXPECT_NOT_SELECTED(text_edit);
		EXPECT_CARET_AT(text_edit, 0, 1, 9);
		EXPECT_CARET_AT(text_edit, 1, 2, 4);

		// Cannot add below when at last line.
		text_edit->add_caret_at_carets(true);
		EXPECT_CARET_COUNT(text_edit, 2);
		EXPECT_NOT_SELECTED(text_edit);
		EXPECT_CARET_AT(text_edit, 0, 1, 9);
		EXPECT_CARET_AT(text_edit, 1, 2, 4);

		// Add caret above. Column will clamp.
		text_edit->add_caret_at_carets(false);
		EXPECT_CARET_COUNT(text_edit, 3);
		EXPECT_NOT_SELECTED(text_edit);
		EXPECT_CARET_AT(text_edit, 0, 1, 9);
		EXPECT_CARET_AT(text_edit, 1, 2, 4);
		EXPECT_CARET_AT(text_edit, 2, 0, 7);

		// Cannot add above when at first line.
		text_edit->add_caret_at_carets(false);
		EXPECT_CARET_COUNT(text_edit, 3);
		EXPECT_NOT_SELECTED(text_edit);
		EXPECT_CARET_AT(text_edit, 0, 1, 9);
		EXPECT_CARET_AT(text_edit, 1, 2, 4);
		EXPECT_CARET_AT(text_edit, 2, 0, 7);

		// Cannot add below when at the last line for selection.
		text_edit->remove_secondary_carets();
		text_edit->select(2, 1, 2, 4);
		text_edit->add_caret_at_carets(true);
		EXPECT_CARET_COUNT(text_edit, 1);
		EXPECT_SELECTED_AT(text_edit, 0);
		EXPECT_ORIGIN_AT(text_edit, 0, 2, 1);
		EXPECT_CARET_AT(text_edit, 0, 2, 4);

		// Cannot add above when at the first line for selection.
		text_edit->select(0, 1, 0, 4);
		text_edit->add_caret_at_carets(false);
		EXPECT_CARET_COUNT(text_edit, 1);
		EXPECT_SELECTED_AT(text_edit, 0);
		EXPECT_ORIGIN_AT(text_edit, 0, 0, 1);
		EXPECT_CARET_AT(text_edit, 0, 0, 4);

		// Add selection below.
		text_edit->select(0, 0, 0, 4);
		text_edit->add_caret_at_carets(true);
		EXPECT_CARET_COUNT(text_edit, 2);
		EXPECT_SELECTED_AT(text_edit, 0);
		EXPECT_ORIGIN_AT(text_edit, 0, 0, 0);
		EXPECT_CARET_AT(text_edit, 0, 0, 4);
		EXPECT_SELECTED_AT(text_edit, 1);
		EXPECT_ORIGIN_AT(text_edit, 1, 1, 0);
		CHECK(text_edit->get_caret_line(1) == 1);
		CHECK(text_edit->get_caret_column(1) == 3); // In the default font, this is the same position.

		// Add selection below again.
		text_edit->add_caret_at_carets(true);
		EXPECT_CARET_COUNT(text_edit, 3);
		EXPECT_SELECTED_AT(text_edit, 0);
		EXPECT_ORIGIN_AT(text_edit, 0, 0, 0);
		EXPECT_CARET_AT(text_edit, 0, 0, 4);
		EXPECT_SELECTED_AT(text_edit, 1);
		EXPECT_ORIGIN_AT(text_edit, 1, 1, 0);
		EXPECT_CARET_AT(text_edit, 1, 1, 3);
		EXPECT_SELECTED_AT(text_edit, 2);
		EXPECT_ORIGIN_AT(text_edit, 2, 2, 0);
		EXPECT_CARET_AT(text_edit, 2, 2, 4);

		text_edit->set_text("\tthis is\nsome\n\ttest text");
		deliver_messages();

		// Last fit x is preserved when adding below.
		reset_carets(text_edit);
		place_caret(text_edit, 0, 6);
		text_edit->add_caret_at_carets(true);
		text_edit->add_caret_at_carets(true);
		EXPECT_NOT_SELECTED(text_edit);
		EXPECT_CARET_COUNT(text_edit, 3);
		EXPECT_CARET_AT(text_edit, 0, 0, 6);
		EXPECT_CARET_AT(text_edit, 1, 1, 4);
		EXPECT_CARET_AT(text_edit, 2, 2, 6);

		// Last fit x is preserved when adding above.
		reset_carets(text_edit);
		place_caret(text_edit, 2, 9);
		text_edit->add_caret_at_carets(false);
		text_edit->add_caret_at_carets(false);
		EXPECT_NOT_SELECTED(text_edit);
		EXPECT_CARET_COUNT(text_edit, 3);
		EXPECT_CARET_AT(text_edit, 0, 2, 9);
		EXPECT_CARET_AT(text_edit, 1, 1, 4);
		EXPECT_CARET_AT(text_edit, 2, 0, 8);

		// Last fit x is preserved when selection adding below.
		reset_carets(text_edit);
		text_edit->select(0, 8, 0, 5);
		text_edit->add_caret_at_carets(true);
		text_edit->add_caret_at_carets(true);
		EXPECT_CARET_COUNT(text_edit, 3);
		EXPECT_SELECTED_AT(text_edit, 0);
		EXPECT_ORIGIN_AT(text_edit, 0, 0, 8);
		EXPECT_CARET_AT(text_edit, 0, 0, 5);
		EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 4);
		EXPECT_SELECTED_AT(text_edit, 2);
		EXPECT_ORIGIN_AT(text_edit, 2, 2, 7);
		EXPECT_CARET_AT(text_edit, 2, 2, 5);

		// Last fit x is preserved when selection adding above.
		reset_carets(text_edit);
		text_edit->select(2, 9, 2, 5);
		text_edit->add_caret_at_carets(false);
		text_edit->add_caret_at_carets(false);
		EXPECT_CARET_COUNT(text_edit, 3);
		EXPECT_SELECTED_AT(text_edit, 0);
		EXPECT_ORIGIN_AT(text_edit, 0, 2, 9);
		EXPECT_CARET_AT(text_edit, 0, 2, 5);
		EXPECT_CARET_WITHOUT_SELECTION_AT(text_edit, 1, 1, 4);
		EXPECT_SELECTED_AT(text_edit, 2);
		EXPECT_ORIGIN_AT(text_edit, 2, 0, 8);
		EXPECT_CARET_AT(text_edit, 2, 0, 5);

		// Selections are merged when they overlap.
		reset_carets(text_edit);
		text_edit->select(0, 1, 0, 5);
		text_edit->add_caret(1, 0);
		text_edit->select(1, 1, 1, 3, 1);
		text_edit->add_caret_at_carets(true);
		EXPECT_CARET_COUNT(text_edit, 3);
		EXPECT_SELECTED_AT(text_edit, 0);
		EXPECT_ORIGIN_AT(text_edit, 0, 0, 1);
		EXPECT_CARET_AT(text_edit, 0, 0, 5);
		EXPECT_SELECTED_AT(text_edit, 1);
		EXPECT_ORIGIN_AT(text_edit, 1, 1, 1);
		EXPECT_CARET_AT(text_edit, 1, 1, 4);
		EXPECT_SELECTED_AT(text_edit, 2);
		EXPECT_ORIGIN_AT(text_edit, 2, 2, 0);
		EXPECT_CARET_AT(text_edit, 2, 2, 3);

		// Multiline selection.
		reset_carets(text_edit);
		place_caret(text_edit, 0, 1);
		text_edit->select(0, 3, 1, 1);
		text_edit->add_caret_at_carets(true);
		EXPECT_CARET_COUNT(text_edit, 2);
		EXPECT_SELECTED_AT(text_edit, 0);
		EXPECT_ORIGIN_AT(text_edit, 0, 0, 3);
		EXPECT_CARET_AT(text_edit, 0, 1, 1);
		EXPECT_SELECTED_AT(text_edit, 1);
		EXPECT_ORIGIN_AT(text_edit, 1, 1, 3);
		EXPECT_CARET_AT(text_edit, 1, 2, 0);

		text_edit->set_line_wrapping_mode(TextEdit::LineWrappingMode::LINE_WRAPPING_BOUNDARY);
		text_edit->set_size(Size2(50, 100));
		// Line wraps: `\t,this, is\nso,me\n\t,test, ,text`.
		CHECK(text_edit->is_line_wrapped(0));
		deliver_messages();

		// Add caret below on next line wrap.
		reset_carets(text_edit);
		place_caret(text_edit, 0, 4);
		text_edit->add_caret_at_carets(true);
		EXPECT_NOT_SELECTED(text_edit);
		EXPECT_CARET_COUNT(text_edit, 2);
		EXPECT_CARET_AT(text_edit, 0, 0, 4);
		EXPECT_CARET_AT(text_edit, 1, 0, 8);

		// Add caret below from end of line wrap.
		text_edit->add_caret_at_carets(true);
		EXPECT_NOT_SELECTED(text_edit);
		EXPECT_CARET_COUNT(text_edit, 3);
		EXPECT_CARET_AT(text_edit, 0, 0, 4);
		EXPECT_CARET_AT(text_edit, 1, 0, 8);
		EXPECT_CARET_AT(text_edit, 2, 1, 1);

		// Add caret below from last line and not last line wrap.
		reset_carets(text_edit);
		place_caret(text_edit, 2, 5);
		text_edit->add_caret_at_carets(true);
		EXPECT_NOT_SELECTED(text_edit);
		EXPECT_CARET_COUNT(text_edit, 2);
		EXPECT_CARET_AT(text_edit, 0, 2, 5);
		EXPECT_CARET_AT(text_edit, 1, 2, 6);

		// Cannot add caret below from last line last line wrap.
		text_edit->add_caret_at_carets(true);
		EXPECT_NOT_SELECTED(text_edit);
		EXPECT_CARET_COUNT(text_edit, 2);
		EXPECT_CARET_AT(text_edit, 0, 2, 5);
		EXPECT_CARET_AT(text_edit, 1, 2, 6);

		// Add caret above from not first line wrap.
		reset_carets(text_edit);
		place_caret(text_edit, 1, 4);
		text_edit->add_caret_at_carets(false);
		EXPECT_NOT_SELECTED(text_edit);
		EXPECT_CARET_COUNT(text_edit, 2);
		EXPECT_CARET_AT(text_edit, 0, 1, 4);
		EXPECT_CARET_AT(text_edit, 1, 1, 1);

		// Add caret above from first line wrap.
		text_edit->add_caret_at_carets(false);
		EXPECT_NOT_SELECTED(text_edit);
		EXPECT_CARET_COUNT(text_edit, 3);
		EXPECT_CARET_AT(text_edit, 0, 1, 4);
		EXPECT_CARET_AT(text_edit, 1, 1, 1);
		EXPECT_CARET_AT(text_edit, 2, 0, 8);

		// Add caret above from first line and not first line wrap.
		text_edit->add_caret_at_carets(false);
		EXPECT_NOT_SELECTED(text_edit);
		EXPECT_CARET_COUNT(text_edit, 4);
		EXPECT_CARET_AT(text_edit, 0, 1, 4);
		EXPECT_CARET_AT(text_edit, 1, 1, 1);
		EXPECT_CARET_AT(text_edit, 2, 0, 8);
		EXPECT_CARET_AT(text_edit, 3, 0, 4);

		// Cannot add caret above from first line first line wrap.
		reset_carets(text_edit);
		place_caret(text_edit, 0, 0);
		text_edit->add_caret_at_carets(false);
		EXPECT_NOT_SELECTED(text_edit);
		EXPECT_CARET_COUNT(text_edit, 1);
		EXPECT_CARET_AT(text_edit, 0, 0, 0);

		// Does nothing if multiple carets are disabled.
		text_edit->set_multiple_carets_enabled(false);
		text_edit->add_caret_at_carets(true);
		EXPECT_CARET_COUNT(text_edit, 1);
	}

	heap_delete(text_edit);
}

TEST_CASE("[Stage][TextEdit] the down key at the end of the document moves only the caret that is there") {
	TextEdit *text_edit = heap_new(TextEdit);
	Stage::get_singleton()->get_root()->add_child(text_edit);
	text_edit->set_multiple_carets_enabled(true);
	text_edit->grab_focus();

	text_edit->set_text("abcd\nefgh");
	place_caret(text_edit, 0, 1);
	add_carets(text_edit, { Vector2i(1, 1) });
	deliver_messages();

	SEND_GUI_ACTION("ui_text_caret_down");
	EXPECT_CARET_COUNT(text_edit, 2);
	EXPECT_CARET_AT(text_edit, 0, 1, 1);
	EXPECT_CARET_AT(text_edit, 1, 1, 4);

	heap_delete(text_edit);
}

TEST_CASE("[Stage][TextEdit] line wrapping") {
	TextEdit *text_edit = heap_new(TextEdit);
	Stage::get_singleton()->get_root()->add_child(text_edit);
	text_edit->grab_focus();

	// Set size for boundary.
	text_edit->set_size(Size2(800, 200));
	text_edit->set_line(0, "Lorem ipsum dolor sit amet, consectetur adipiscing elit. Donec vasius mattis leo, sed porta ex lacinia bibendum. Nunc bibendum pellentesque.");
	// The line is as long as the box when not wrapped, and wraps once when it is.
	const auto expect_wrap_count = [&](int wraps) {
		CHECK(text_edit->is_line_wrapped(0) == (wraps > 0));
		CHECK(text_edit->get_line_wrap_count(0) == wraps);
		CHECK(text_edit->get_line_wrap_index_at_column(0, 130) == wraps);
		CHECK(text_edit->get_line_wrapped_text(0).size() == wraps + 1);
	};
	expect_wrap_count(0);

	WATCH_TEXT_SIGNALS(text_edit);

	text_edit->set_line_wrapping_mode(TextEdit::LineWrappingMode::LINE_WRAPPING_BOUNDARY);
	EXPECT_SILENT(SIGNAL_TEXT_SET | SIGNAL_LINES_EDITED | SIGNAL_TEXT_CHANGED | SIGNAL_CARET_CHANGED);
	expect_wrap_count(1);

	UNWATCH_TEXT_SIGNALS(text_edit);

	// Lines and columns outside the text report no wrapping.
	MUTE_ERROR_PRINTING;
	for (const int line : { -1, 1 }) {
		CHECK_FALSE(text_edit->is_line_wrapped(line));
		CHECK(text_edit->get_line_wrap_count(line) == 0);
		CHECK(text_edit->get_line_wrapped_text(line).size() == 0);
	}
	for (const Vector2i &cell : { Vector2i(-1, 0), Vector2i(0, -1), Vector2i(1, 0), Vector2i(0, 10000) }) {
		CHECK(text_edit->get_line_wrap_index_at_column(cell.x, cell.y) == 0);
	}
	UNMUTE_ERROR_PRINTING;

	heap_delete(text_edit);
}

TEST_CASE("[Stage][TextEdit] viewport") {
	TextEdit *text_edit = heap_new(TextEdit);
	Stage::get_singleton()->get_root()->add_child(text_edit);

	// No subcases here for performance.
	text_edit->set_size(Size2(800, 600));
	for (int i = 0; i < 50; i++) {
		text_edit->insert_line_at(0, "Lorem ipsum dolor sit amet, consectetur adipiscing elit. Donec vasius mattis leo, sed porta ex lacinia bibendum. Nunc bibendum pellentesque.");
	}
	deliver_messages();

	const int visible_lines = text_edit->get_visible_line_count();
	const int total_visible_lines = text_edit->get_total_visible_line_count();
	const int two_pages = visible_lines * 2;
	CHECK(total_visible_lines == 51);

	const auto wrap_lines = [&]() {
		text_edit->set_line_wrapping_mode(TextEdit::LineWrappingMode::LINE_WRAPPING_BOUNDARY);
		deliver_messages();
		CHECK(text_edit->get_total_visible_line_count() > total_visible_lines);
	};
	const auto unwrap_to_top = [&]() {
		text_edit->set_line_wrapping_mode(TextEdit::LineWrappingMode::LINE_WRAPPING_NONE);
		deliver_messages();
		CHECK(text_edit->get_total_visible_line_count() == total_visible_lines);
		text_edit->set_line_as_first_visible(0);
		deliver_messages();
	};
	const VisibleRange first_page = { 0, visible_lines - 1 };
	const VisibleRange second_page = { visible_lines, two_pages - 1 };

	// First visible line.
	expect_view(text_edit, first_page, 0);

	text_edit->set_line_as_first_visible(visible_lines);
	deliver_messages();
	expect_view(text_edit, second_page, visible_lines);

	request_invalid_positions(text_edit, &TextEdit::set_line_as_first_visible);
	CHECK(text_edit->get_first_visible_line() == visible_lines);

	wrap_lines();
	text_edit->set_line_as_first_visible(5, 1);
	deliver_messages();
	expect_view_exact(text_edit, { 5, visible_lines - 6, 1 }, 11);

	unwrap_to_top();
	expect_view(text_edit, first_page, 0);

	// Last visible line.
	text_edit->set_line_as_last_visible(two_pages);
	deliver_messages();
	expect_view(text_edit, second_page, visible_lines);

	request_invalid_positions(text_edit, &TextEdit::set_line_as_last_visible);
	CHECK(text_edit->get_first_visible_line() == visible_lines);
	CHECK(text_edit->get_last_full_visible_line() == two_pages - 1);

	wrap_lines();
	text_edit->set_line_as_last_visible(visible_lines + 5, 1);
	deliver_messages();
	expect_view(text_edit, { 16, visible_lines + 5 }, 32.0);

	unwrap_to_top();
	expect_view(text_edit, first_page, 0);

	// Center.
	text_edit->set_line_as_center_visible(visible_lines + (visible_lines / 2));
	deliver_messages();
	expect_view_exact(text_edit, second_page, visible_lines);

	request_invalid_positions(text_edit, &TextEdit::set_line_as_last_visible);
	CHECK(text_edit->get_first_visible_line() == visible_lines);
	CHECK(text_edit->get_last_full_visible_line() == two_pages - 1);

	wrap_lines();
	text_edit->set_line_as_center_visible(visible_lines + (visible_lines / 2) + 5, 1);
	deliver_messages();
	expect_view_exact(text_edit, { visible_lines + (visible_lines / 2), two_pages - 1, 1 }, visible_lines * 3);

	// Scroll past eof.
	const int line_count = text_edit->get_line_count();
	text_edit->set_scroll_past_end_of_file_enabled(true);
	deliver_messages();
	text_edit->set_line_as_center_visible(line_count - 1);
	deliver_messages();

	expect_range(text_edit, { two_pages + 3, two_pages + 8 });
	CHECK(Math::is_equal_approx(text_edit->get_v_scroll(), double((visible_lines * 4))) + 6);

	// Turning it off scrolls back to the last page.
	text_edit->set_scroll_past_end_of_file_enabled(false);
	deliver_messages();
	expect_range(text_edit, { two_pages - 3, line_count - 2, 1 });
	CHECK(Math::is_equal_approx(text_edit->get_v_scroll(), text_edit->get_v_scroll_bar()->get_max() - text_edit->get_v_scroll_bar()->get_page()));

	unwrap_to_top();
	expect_view(text_edit, first_page, 0);

	// Moving the caret off screen scrolls vertically. Horizontal scrolling is not covered here.
	// Below.
	deliver_messages();
	CHECK_FALSE(text_edit->is_caret_visible());
	text_edit->set_caret_line(visible_lines + 5, false);
	CHECK_FALSE(text_edit->is_caret_visible());
	text_edit->adjust_viewport_to_caret();
	deliver_messages();
	CHECK(text_edit->is_caret_visible());
	expect_view(text_edit, { 5, visible_lines + 4 }, 5);

	text_edit->center_viewport_to_caret();
	deliver_messages();
	expect_view_exact(text_edit, { visible_lines - 5, two_pages - 6 }, visible_lines - 5);

	// Caret visible, do nothing.
	text_edit->adjust_viewport_to_caret();
	deliver_messages();
	expect_view_exact(text_edit, { visible_lines - 5, two_pages - 6 }, visible_lines - 5);

	// Above.
	text_edit->set_caret_line(1, false);
	deliver_messages();
	text_edit->adjust_viewport_to_caret();
	deliver_messages();
	CHECK(text_edit->is_caret_visible());
	expect_view(text_edit, { 1, visible_lines }, 1);
	CHECK(text_edit->get_caret_wrap_index() == 0);

	text_edit->set_line_as_first_visible(0);
	deliver_messages();
	expect_view(text_edit, first_page, 0);

	text_edit->adjust_viewport_to_caret();
	deliver_messages();
	expect_view(text_edit, first_page, 0);

	// Wrap.
	wrap_lines();
	text_edit->set_caret_line(visible_lines + 5, false, true, 1);
	deliver_messages();
	text_edit->adjust_viewport_to_caret();
	deliver_messages();

	expect_range(text_edit, { (visible_lines / 2) + 6, visible_lines + 5 });
	CHECK(Math::is_equal_approx(text_edit->get_v_scroll(), double((visible_lines + (visible_lines / 2)))) + 1);
	CHECK(text_edit->get_caret_wrap_index() == 1);

	text_edit->center_viewport_to_caret();
	deliver_messages();
	expect_range(text_edit, { visible_lines, two_pages - 11, 1 });
	CHECK(Math::is_equal_approx(text_edit->get_v_scroll(), double((visible_lines * 2))) + 1);

	// Caret visible, do nothing.
	text_edit->adjust_viewport_to_caret();
	deliver_messages();
	expect_range(text_edit, { visible_lines, two_pages - 11, 1 });
	CHECK(Math::is_equal_approx(text_edit->get_v_scroll(), double((visible_lines * 2))) + 1);

	// Above.
	text_edit->set_caret_line(1, false, true, 1);
	deliver_messages();
	text_edit->adjust_viewport_to_caret();
	deliver_messages();
	CHECK(text_edit->is_caret_visible());
	expect_view_exact(text_edit, { 1, (visible_lines / 2) + 1, 1 }, 3);
	CHECK(text_edit->get_caret_wrap_index() == 1);

	text_edit->set_line_as_first_visible(0);
	deliver_messages();
	CHECK(text_edit->is_caret_visible());
	expect_view_exact(text_edit, { 0, visible_lines - 11 }, 0);

	text_edit->adjust_viewport_to_caret();
	deliver_messages();
	expect_view_exact(text_edit, { 0, visible_lines - 11 }, 0);

	unwrap_to_top();
	expect_view_exact(text_edit, first_page, 0);
	CHECK(text_edit->get_caret_wrap_index() == 0);

	// Smooth scroll.
	text_edit->set_v_scroll_speed(10);
	CHECK(text_edit->get_v_scroll_speed() == 10);
	MUTE_ERROR_PRINTING;
	for (const int refused_speed : { -1, 0 }) {
		text_edit->set_v_scroll_speed(refused_speed);
		CHECK(text_edit->get_v_scroll_speed() == 10);
	}
	text_edit->set_v_scroll_speed(1);
	CHECK(text_edit->get_v_scroll_speed() == 1);
	UNMUTE_ERROR_PRINTING;

	// Scroll.
	const int v_scroll = text_edit->get_v_scroll();
	scroll_wheel(MouseButton::WHEEL_DOWN);
	CHECK(text_edit->get_v_scroll() > v_scroll);
	scroll_wheel(MouseButton::WHEEL_UP);
	CHECK(Math::is_equal_approx(text_edit->get_v_scroll(), double(v_scroll)));

	// Smooth scroll speed.
	text_edit->set_smooth_scroll_enabled(true);
	expect_wheel_round_trip(text_edit);
	text_edit->set_v_scroll_speed(10000);
	expect_wheel_round_trip(text_edit);

	MUTE_ERROR_PRINTING;
	for (const Vector2i &position : { Vector2i(-1, 0), Vector2i(1000, 0), Vector2i(1, -1), Vector2i(1, 100) }) {
		CHECK(text_edit->get_scroll_pos_for_line(position.x, position.y) == 0);
	}
	UNMUTE_ERROR_PRINTING;

	// The horizontal scroll is clamped to the widest line.
	for (const Vector2i &request : { Vector2i(-100, 0), Vector2i(10000000, 307) }) {
		text_edit->set_h_scroll(request.x);
		CHECK(text_edit->get_h_scroll() == request.y);
	}
	CHECK(text_edit->get_h_scroll_bar()->get_bound_minimum_size().x == 8);

	text_edit->set_h_scroll(-100);
	CHECK(text_edit->get_h_scroll() == 0);

	text_edit->set_smooth_scroll_enabled(false);
	expect_view_exact(text_edit, first_page, 0);

	text_edit->grab_focus();
	// Page down, similar to VSCode, to end of page then scroll.
	const PageStep wrapped_steps[] = {
		{ "ui_text_scroll_down", 1, 1, visible_lines, false },
		{ "ui_text_scroll_up", 1, 0, visible_lines - 1, false },
		{ "ui_text_caret_page_down", 21, 0, visible_lines - 1, false },
		{ "ui_text_caret_page_down", 41, 20, (visible_lines - 1) * 2, false },
		{ "ui_text_caret_page_up", 21, 20, (visible_lines - 1) * 2, false },
		{ "ui_text_caret_page_up", 1, 1, visible_lines, false },
	};
	run_page_steps(text_edit, wrapped_steps);

	text_edit->set_line_wrapping_mode(TextEdit::LineWrappingMode::LINE_WRAPPING_NONE);
	deliver_messages();

	text_edit->grab_focus();
	const PageStep unwrapped_steps[] = {
		{ "ui_text_scroll_down", 2, 2, visible_lines + 1, true },
		{ "ui_text_scroll_up", 2, 1, visible_lines, false },
		{ "ui_text_caret_page_down", 22, 1, visible_lines, false },
		{ "ui_text_caret_page_down", 42, 21, two_pages - 1, false },
		{ "ui_text_caret_page_up", 22, 21, two_pages - 1, false },
		{ "ui_text_caret_page_up", 2, 2, visible_lines + 1, true },
	};
	run_page_steps(text_edit, unwrapped_steps);

	// Typing and undo / redo should adjust viewport.
	place_caret(text_edit, 0, 0);
	const auto scroll_to_fifth_line = [&]() {
		text_edit->set_line_as_first_visible(5);
		deliver_messages();
		CHECK(text_edit->get_first_visible_line() == 5);
	};
	scroll_to_fifth_line();
	SEND_GUI_KEY_EVENT(Key::A);
	CHECK(text_edit->get_first_visible_line() == 0);

	scroll_to_fifth_line();
	text_edit->undo();
	deliver_messages();
	CHECK(text_edit->get_first_visible_line() == 0);

	scroll_to_fifth_line();
	text_edit->redo();
	deliver_messages();
	CHECK(text_edit->get_first_visible_line() == 0);

	heap_delete(text_edit);
}

TEST_CASE("[Stage][TextEdit] scroll past end of file off clamps the scroll") {
	TextEdit *text_edit = heap_new(TextEdit);
	Stage::get_singleton()->get_root()->add_child(text_edit);

	text_edit->set_size(Size2(400, 200));
	String content;
	for (int i = 0; i < 40; i++) {
		content += (i > 0 ? "\nline " : "line ") + itos(i);
	}
	text_edit->set_text(content);
	text_edit->set_scroll_past_end_of_file_enabled(true);
	deliver_messages();

	const int line_count = text_edit->get_line_count();
	text_edit->set_line_as_first_visible(line_count - 1);
	deliver_messages();
	const int last_page_start = line_count - text_edit->get_visible_line_count();
	CHECK(text_edit->get_first_visible_line() > last_page_start);

	text_edit->set_scroll_past_end_of_file_enabled(false);
	// The scrollbar range shrinks at once, with no frame in between.
	CHECK(text_edit->get_first_visible_line() <= last_page_start);

	heap_delete(text_edit);
}

TEST_CASE("[Stage][TextEdit] small height value") {
	TextEdit *text_edit = heap_new(TextEdit);
	Stage::get_singleton()->get_root()->add_child(text_edit);

	text_edit->set_size(Size2(800, 32));
	text_edit->set_text("0\n1\n2");
	deliver_messages();

	text_edit->set_v_scroll(100);
	CHECK(text_edit->get_v_scroll() < 3);

	heap_delete(text_edit);
}

TEST_CASE("[Stage][TextEdit] fit content scrollbar behavior") {
	TextEdit *text_edit = heap_new(TextEdit);
	Stage::get_singleton()->get_root()->add_child(text_edit);

	text_edit->set_line_wrapping_mode(TextEdit::LineWrappingMode::LINE_WRAPPING_NONE);
	text_edit->set_fit_content_width_enabled(true);
	text_edit->set_fit_content_height_enabled(true);

	const String long_line = "0123456789012345678901234567890123456789012345678901234567890123456789";
	String content;
	for (int i = 0; i < 40; i++) {
		if (i > 0) {
			content += "\n";
		}
		content += long_line;
	}
	text_edit->set_text(content);
	deliver_messages();

	SUBCASE("[TextEdit] fit content without maximum size") {
		text_edit->set_custom_maximum_size(Size2(-1, -1));
		text_edit->set_size(text_edit->get_combined_minimum_size());
		deliver_messages();

		CHECK_FALSE(text_edit->get_h_scroll_bar()->is_visible());
		CHECK_FALSE(text_edit->get_v_scroll_bar()->is_visible());
	}

	SUBCASE("[TextEdit] fit content with maximum size") {
		text_edit->set_custom_maximum_size(Size2(180, 120));
		text_edit->set_size(text_edit->get_combined_maximum_size());
		deliver_messages();

		CHECK(text_edit->get_h_scroll_bar()->is_visible());
		CHECK(text_edit->get_v_scroll_bar()->is_visible());
	}

	heap_delete(text_edit);
}

TEST_CASE("[Stage][TextEdit] setter getters") {
	TextEdit *text_edit = heap_new(TextEdit);
	Stage::get_singleton()->get_root()->add_child(text_edit);

	SUBCASE("[TextEdit] set and get placeholder") {
		text_edit->set_placeholder("test\nplaceholder");
		CHECK(text_edit->get_placeholder() == "test\nplaceholder");

		EXPECT_TEXT(text_edit, "");
		CHECK(text_edit->get_line_count() == 1);
		CHECK(text_edit->get_last_full_visible_line() == 0);
	}

	SUBCASE("[TextEdit] flags can be turned on and off") {
		const FlagProperty flags[] = {
			{ "highlight current line", &TextEdit::set_highlight_current_line, &TextEdit::is_highlight_current_line_enabled },
			{ "highlight all occurrences", &TextEdit::set_highlight_all_occurrences, &TextEdit::is_highlight_all_occurrences_enabled },
			{ "draw control chars", &TextEdit::set_draw_control_chars, &TextEdit::get_draw_control_chars },
			{ "draw tabs", &TextEdit::set_draw_tabs, &TextEdit::is_drawing_tabs },
			{ "draw spaces", &TextEdit::set_draw_spaces, &TextEdit::is_drawing_spaces },
			{ "draw minimap", &TextEdit::set_draw_minimap, &TextEdit::is_drawing_minimap },
		};
		for (const FlagProperty &flag : flags) {
			INFO(flag.name);
			(text_edit->*flag.set)(true);
			CHECK((text_edit->*flag.get)());
			(text_edit->*flag.set)(false);
			CHECK_FALSE((text_edit->*flag.get)());
		}
	}

	SUBCASE("[TextEdit] minimap width") {
		for (const int width : { -1, 1000 }) {
			text_edit->set_minimap_width(width);
			CHECK(text_edit->get_minimap_width() == width);
		}
	}

	SUBCASE("[TextEdit] line color background") {
		// The text has one line, so only line 0 keeps a colour.
		const struct {
			int line;
			Color color;
			Color kept;
		} backgrounds[] = { { -1, Color("#ff0000"), Color() }, { 0, Color("#00ff00"), Color("#00ff00") }, { 1, Color("#0000ff"), Color() } };
		MUTE_ERROR_PRINTING;
		for (const auto &background : backgrounds) {
			text_edit->set_line_background_color(background.line, background.color);
		}
		for (const auto &background : backgrounds) {
			CHECK(text_edit->get_line_background_color(background.line) == background.kept);
		}
		UNMUTE_ERROR_PRINTING;

		text_edit->set_line_background_color(0, Color("#ffff00"));
		CHECK(text_edit->get_line_background_color(0) == Color("#ffff00"));
	}

	heap_delete(text_edit);
}

TEST_CASE("[Stage][TextEdit] gutters") {
	TextEdit *text_edit = heap_new(TextEdit);
	Stage::get_singleton()->get_root()->add_child(text_edit);

	const Array empty_signal_args = { {} };
	const char *const gutter_signals[] = { "gutter_clicked", "gutter_added", "gutter_removed" };
	for (const char *signal : gutter_signals) {
		SIGNAL_WATCH(text_edit, signal);
	}

	SUBCASE("[TextEdit] gutter add and remove") {
		text_edit->set_text("test1\ntest2\ntest3\ntest4");

		text_edit->add_gutter();
		expect_gutters(text_edit, 1, 24);
		CHECK(text_edit->get_gutter_width(0) == 24);
		SIGNAL_CHECK("gutter_added", empty_signal_args);

		text_edit->set_gutter_width(0, 10);
		text_edit->set_gutter_name(0, "test_gutter");
		CHECK(text_edit->get_gutter_width(0) == 10);
		CHECK(text_edit->get_gutter_name(0) == "test_gutter");
		expect_gutters(text_edit, 1, 10);

		// A position below the start appends.
		text_edit->add_gutter(-100);
		text_edit->set_gutter_width(1, 10);
		CHECK(text_edit->get_gutter_width(1) == 10);
		expect_gutters(text_edit, 2, 20);
		CHECK(text_edit->get_gutter_name(0) == "test_gutter");
		SIGNAL_CHECK("gutter_added", empty_signal_args);

		// A gutter that is not drawn takes no width.
		text_edit->set_gutter_draw(1, false);
		CHECK(text_edit->get_total_gutter_width() == 10 + 2);

		text_edit->add_gutter(100);
		expect_gutters(text_edit, 3, 34);
		CHECK(text_edit->get_gutter_width(2) == 24);
		CHECK(text_edit->get_gutter_name(0) == "test_gutter");
		SIGNAL_CHECK("gutter_added", empty_signal_args);

		text_edit->add_gutter(0);
		expect_gutters(text_edit, 4, 58);
		CHECK(text_edit->get_gutter_width(0) == 24);
		SIGNAL_CHECK("gutter_added", empty_signal_args);
		CHECK(text_edit->get_gutter_name(1) == "test_gutter");

		text_edit->remove_gutter(2);
		expect_gutters(text_edit, 3, 58);
		CHECK(text_edit->get_gutter_name(1) == "test_gutter");
		SIGNAL_CHECK("gutter_removed", empty_signal_args);

		text_edit->remove_gutter(0);
		CHECK(text_edit->get_gutter_name(0) == "test_gutter");
		expect_gutters(text_edit, 2, 34);
		SIGNAL_CHECK("gutter_removed", empty_signal_args);

		MUTE_ERROR_PRINTING;
		for (const int out_of_range : { -1, 100 }) {
			text_edit->remove_gutter(out_of_range);
			SIGNAL_CHECK_FALSE("gutter_removed");
			CHECK(text_edit->get_gutter_name(out_of_range) == "");
		}
		UNMUTE_ERROR_PRINTING;
	}

	SUBCASE("[TextEdit] gutter data") {
		text_edit->add_gutter();
		text_edit->set_gutter_type(0, TextEdit::GutterType::GUTTER_TYPE_CUSTOM);
		text_edit->set_gutter_overwritable(0, true);
		text_edit->set_gutter_clickable(0, true);
		text_edit->set_gutter_width(0, 10);
		text_edit->set_gutter_name(0, "test_gutter");

		SIGNAL_CHECK("gutter_added", empty_signal_args);
		CHECK(text_edit->get_gutter_count() == 1);
		CHECK(text_edit->get_gutter_name(0) == "test_gutter");
		CHECK(text_edit->get_gutter_width(0) == 10);
		CHECK(text_edit->is_gutter_clickable(0));
		CHECK(text_edit->is_gutter_overwritable(0));
		CHECK(text_edit->get_gutter_type(0) == TextEdit::GutterType::GUTTER_TYPE_CUSTOM);

		text_edit->set_text("test\ntext");

		// Only the valid slot keeps what was set, the others read back the default.
		MUTE_ERROR_PRINTING;
		for (const GutterSlot &slot : GUTTER_SLOTS) {
			text_edit->set_line_gutter_metadata(slot.line, slot.gutter, "test");
			text_edit->set_line_gutter_text(slot.line, slot.gutter, "test");
			text_edit->set_line_gutter_item_color(slot.line, slot.gutter, Color(1, 0, 0));
			text_edit->set_line_gutter_clickable(slot.line, slot.gutter, true);
		}
		for (const GutterSlot &slot : GUTTER_SLOTS) {
			CHECK(text_edit->get_line_gutter_metadata(slot.line, slot.gutter) == (slot.valid ? Variant("test") : Variant("")));
			CHECK(text_edit->get_line_gutter_text(slot.line, slot.gutter) == (slot.valid ? "test" : ""));
			CHECK(text_edit->get_line_gutter_item_color(slot.line, slot.gutter) == (slot.valid ? Color(1, 0, 0) : Color()));
			CHECK(text_edit->is_line_gutter_clickable(slot.line, slot.gutter) == slot.valid);
		}
		UNMUTE_ERROR_PRINTING;

		// Merging tested via CodeEdit gutters.
	}

	SUBCASE("[TextEdit] gutter mouse") {
		DisplaySystemMock *DS = (DisplaySystemMock *)(DisplaySystem::get_singleton());
		size_for_mouse(text_edit);

		text_edit->set_text("test1\ntest2\ntest3\ntest4");
		text_edit->grab_focus();

		const char *const gutter_names[] = { "test_gutter", "test_gutter_not_clickable", "test_gutter_3" };
		for (int gutter = 0; gutter < 3; gutter++) {
			text_edit->add_gutter();
			text_edit->set_gutter_name(gutter, gutter_names[gutter]);
			text_edit->set_gutter_width(gutter, 10);
			text_edit->set_gutter_clickable(gutter, gutter != 1);
		}
		CHECK(text_edit->get_gutter_count() == 3);

		deliver_messages();
		const int line_height = text_edit->get_line_height();
		const int half_line = line_height / 2;

		// Defaults to none.
		expect_hovered_gutter(text_edit, -1, -1);
		CHECK(DS->get_cursor_shape() == DisplaySystemEnums::CURSOR_ARROW);

		// Hover over gutter.
		hover_at(Point2(5, line_height + half_line));
		expect_hovered_gutter(text_edit, 0, 1);
		SIGNAL_CHECK_FALSE("gutter_clicked");
		CHECK(DS->get_cursor_shape() == DisplaySystemEnums::CURSOR_POINTING_HAND);

		// Click on gutter, and on another line.
		click_at(Point2(5, half_line));
		expect_hovered_gutter(text_edit, 0, 0);
		SIGNAL_CHECK("gutter_clicked", Array({ { 0, 0 } }));
		click_at(Point2(5, line_height * 3 + half_line));
		expect_hovered_gutter(text_edit, 0, 3);
		SIGNAL_CHECK("gutter_clicked", Array({ { 3, 0 } }));

		// Unclickable gutter can be hovered.
		hover_at(Point2(15, line_height + half_line));
		expect_hovered_gutter(text_edit, 1, 1);
		SIGNAL_CHECK_FALSE("gutter_clicked");
		CHECK(DS->get_cursor_shape() == DisplaySystemEnums::CURSOR_ARROW);

		// Unclickable gutter can be clicked.
		click_at(Point2(15, line_height * 2 + half_line));
		expect_hovered_gutter(text_edit, 1, 2);
		SIGNAL_CHECK("gutter_clicked", Array({ { 2, 1 } }));
		CHECK(DS->get_cursor_shape() == DisplaySystemEnums::CURSOR_ARROW);

		// Past the last line there is nothing to hover or click.
		hover_at(Point2(5, line_height * 5));
		expect_hovered_gutter(text_edit, -1, -1);
		SIGNAL_CHECK_FALSE("gutter_clicked");
		CHECK(DS->get_cursor_shape() == DisplaySystemEnums::CURSOR_ARROW);
		click_at(Point2(5, line_height * 5));
		expect_hovered_gutter(text_edit, -1, -1);
		SIGNAL_CHECK_FALSE("gutter_clicked");

		// Mouse exit resets hover.
		hover_at(Point2(5, line_height + half_line));
		expect_hovered_gutter(text_edit, 0, 1);
		hover_at(Point2(-1, -1));
		expect_hovered_gutter(text_edit, -1, -1);

		// Removing gutter updates hover.
		hover_at(Point2(25, line_height + half_line));
		expect_hovered_gutter(text_edit, 2, 1);
		text_edit->remove_gutter(2);
		expect_hovered_gutter(text_edit, -1, -1);

		// Updating size updates hover.
		text_edit->set_gutter_width(1, 20);
		expect_hovered_gutter(text_edit, 1, 1);
	}

	for (const char *signal : gutter_signals) {
		SIGNAL_UNWATCH(text_edit, signal);
	}
	heap_delete(text_edit);
}

TEST_CASE("[Stage][TextEdit] Deleting a selection takes the carets it covers with it") {
	TextEdit *text_edit = heap_new(TextEdit);
	Stage::get_singleton()->get_root()->add_child(text_edit);
	text_edit->set_multiple_carets_enabled(true);
	text_edit->set_text("one\ntwo\nthree");
	// Carets placed by script can overlap. Nothing merges them until the next edit.
	text_edit->add_caret(2, 0);
	text_edit->select(0, 1, 2, 4, 0);

	text_edit->backspace();

	CHECK(text_edit->get_text() == "oe");
	CHECK(text_edit->get_caret_count() == 1);
	CHECK(text_edit->get_caret_line() == 0);
	heap_delete(text_edit);
}

} // namespace TestTextEdit

#endif // ADVANCED_GUI_DISABLED
