/**************************************************************************/
/*  text_edit_checks.h                                                    */

#pragma once

#include "scene/ui/text_edit.h"
#include "tests/scene/message_delivery.h"
#include "tests/signal_watcher.h"
#include "tests/test_macros.h"

// Shared assertions for the TextEdit and CodeEdit tests.
//
// Every macro expands to plain CHECK calls, so a failure points at the test
// line that used the macro and each property is still one assertion.

// The signals that text and caret edits report. Combine them with `|`.
enum TextSignal : int {
	SIGNAL_TEXT_SET = 1 << 0,
	SIGNAL_LINES_EDITED = 1 << 1,
	SIGNAL_TEXT_CHANGED = 1 << 2,
	SIGNAL_CARET_CHANGED = 1 << 3,
};

// Moves the main caret to a line and column.
inline void place_caret(TextEdit *in_edit, int in_line, int in_column) {
	in_edit->set_caret_line(in_line);
	in_edit->set_caret_column(in_column);
}

// Adds one secondary caret per (line, column) position, in order.
inline void add_carets(TextEdit *in_edit, std::initializer_list<Vector2i> in_positions) {
	for (const Vector2i &position : in_positions) {
		in_edit->add_caret(position.x, position.y);
	}
}

namespace TextEditChecks {

struct SignalEntry {
	int flag;
	const char *name;
};

inline constexpr SignalEntry SIGNAL_ENTRIES[] = {
	{ SIGNAL_TEXT_SET, "text_set" },
	{ SIGNAL_LINES_EDITED, "lines_edited_from" },
	{ SIGNAL_TEXT_CHANGED, "text_changed" },
	{ SIGNAL_CARET_CHANGED, "caret_changed" },
};

// Every signal except `lines_edited_from` is expected to fire once with no
// arguments. The line edit ranges differ per edit, so the test passes them.
inline void expect_emitted(int in_signals, const Array &in_edit_ranges, int in_test_line) {
	INFO("signals checked at test line " << in_test_line);
	const Array fired_once_without_arguments = { {} };
	for (const SignalEntry &entry : SIGNAL_ENTRIES) {
		if (in_signals & entry.flag) {
			INFO("signal " << entry.name);
			const Array &expected = entry.flag == SIGNAL_LINES_EDITED ? in_edit_ranges : fired_once_without_arguments;
			CHECK(SignalWatcher::get_singleton()->check(entry.name, expected));
		}
	}
}

inline void expect_silent(int in_signals, int in_test_line) {
	INFO("signals checked at test line " << in_test_line);
	for (const SignalEntry &entry : SIGNAL_ENTRIES) {
		if (in_signals & entry.flag) {
			INFO("signal " << entry.name);
			CHECK(SignalWatcher::get_singleton()->check_false(entry.name));
		}
	}
}

inline void drop_signals(int in_signals) {
	for (const SignalEntry &entry : SIGNAL_ENTRIES) {
		if (in_signals & entry.flag) {
			SignalWatcher::get_singleton()->discard_signal(entry.name);
		}
	}
}

} // namespace TextEditChecks

#define EXPECT_EMITTED(m_signals) TextEditChecks::expect_emitted(m_signals, Array(), __LINE__)
#define EXPECT_EDIT_EMITTED(m_signals, m_edit_ranges) TextEditChecks::expect_emitted(m_signals, m_edit_ranges, __LINE__)
#define EXPECT_SILENT(m_signals) TextEditChecks::expect_silent(m_signals, __LINE__)
#define DROP_SIGNALS(m_signals) TextEditChecks::drop_signals(m_signals)

#define WATCH_TEXT_SIGNALS(m_edit) \
	do { \
		for (const TextEditChecks::SignalEntry &entry : TextEditChecks::SIGNAL_ENTRIES) { \
			SIGNAL_WATCH(m_edit, entry.name); \
		} \
	} while (false)

#define UNWATCH_TEXT_SIGNALS(m_edit) \
	do { \
		for (const TextEditChecks::SignalEntry &entry : TextEditChecks::SIGNAL_ENTRIES) { \
			SIGNAL_UNWATCH(m_edit, entry.name); \
		} \
	} while (false)

#define EXPECT_CARET(m_edit, m_line, m_column) \
	do { \
		CHECK((m_edit)->get_caret_line() == (m_line)); \
		CHECK((m_edit)->get_caret_column() == (m_column)); \
	} while (false)

#define EXPECT_CARET_AT(m_edit, m_caret, m_line, m_column) \
	do { \
		CHECK((m_edit)->get_caret_line(m_caret) == (m_line)); \
		CHECK((m_edit)->get_caret_column(m_caret) == (m_column)); \
	} while (false)

#define EXPECT_ORIGIN(m_edit, m_line, m_column) \
	do { \
		CHECK((m_edit)->get_selection_origin_line() == (m_line)); \
		CHECK((m_edit)->get_selection_origin_column() == (m_column)); \
	} while (false)

#define EXPECT_ORIGIN_AT(m_edit, m_caret, m_line, m_column) \
	do { \
		CHECK((m_edit)->get_selection_origin_line(m_caret) == (m_line)); \
		CHECK((m_edit)->get_selection_origin_column(m_caret) == (m_column)); \
	} while (false)

// A selection that starts at the origin and ends at the caret.
#define EXPECT_SELECTION(m_edit, m_origin_line, m_origin_column, m_line, m_column) \
	do { \
		CHECK((m_edit)->has_selection()); \
		EXPECT_CARET(m_edit, m_line, m_column); \
		EXPECT_ORIGIN(m_edit, m_origin_line, m_origin_column); \
	} while (false)

#define EXPECT_SELECTION_AT(m_edit, m_caret, m_origin_line, m_origin_column, m_line, m_column) \
	do { \
		CHECK((m_edit)->has_selection(m_caret)); \
		EXPECT_CARET_AT(m_edit, m_caret, m_line, m_column); \
		EXPECT_ORIGIN_AT(m_edit, m_caret, m_origin_line, m_origin_column); \
	} while (false)

#define EXPECT_CARET_WITHOUT_SELECTION(m_edit, m_line, m_column) \
	do { \
		CHECK_FALSE((m_edit)->has_selection()); \
		EXPECT_CARET(m_edit, m_line, m_column); \
	} while (false)

#define EXPECT_CARET_WITHOUT_SELECTION_AT(m_edit, m_caret, m_line, m_column) \
	do { \
		CHECK_FALSE((m_edit)->has_selection(m_caret)); \
		EXPECT_CARET_AT(m_edit, m_caret, m_line, m_column); \
	} while (false)

// The selected span in reading order, whichever end holds the caret.
#define EXPECT_SELECTION_SPAN(m_edit, m_from_line, m_from_column, m_to_line, m_to_column) \
	do { \
		CHECK((m_edit)->get_selection_from_line() == (m_from_line)); \
		CHECK((m_edit)->get_selection_from_column() == (m_from_column)); \
		CHECK((m_edit)->get_selection_to_line() == (m_to_line)); \
		CHECK((m_edit)->get_selection_to_column() == (m_to_column)); \
	} while (false)

#define EXPECT_SELECTION_SPAN_AT(m_edit, m_caret, m_from_line, m_from_column, m_to_line, m_to_column) \
	do { \
		CHECK((m_edit)->get_selection_from_line(m_caret) == (m_from_line)); \
		CHECK((m_edit)->get_selection_from_column(m_caret) == (m_from_column)); \
		CHECK((m_edit)->get_selection_to_line(m_caret) == (m_to_line)); \
		CHECK((m_edit)->get_selection_to_column(m_caret) == (m_to_column)); \
	} while (false)

#define EXPECT_TEXT(m_edit, m_expected) CHECK((m_edit)->get_text() == (m_expected))
#define EXPECT_CARET_LINE(m_edit, m_line) CHECK((m_edit)->get_caret_line() == (m_line))
#define EXPECT_CARET_COLUMN(m_edit, m_column) CHECK((m_edit)->get_caret_column() == (m_column))
#define EXPECT_CARET_COUNT(m_edit, m_count) CHECK((m_edit)->get_caret_count() == (m_count))
#define EXPECT_SELECTED(m_edit) CHECK((m_edit)->has_selection())
#define EXPECT_SELECTED_AT(m_edit, m_caret) CHECK((m_edit)->has_selection(m_caret))
#define EXPECT_NOT_SELECTED(m_edit) CHECK_FALSE((m_edit)->has_selection())
#define EXPECT_NOT_SELECTED_AT(m_edit, m_caret) CHECK_FALSE((m_edit)->has_selection(m_caret))
#define EXPECT_SELECTED_TEXT(m_edit, m_expected) CHECK((m_edit)->get_selected_text() == (m_expected))
#define EXPECT_SELECTED_TEXT_AT(m_edit, m_caret, m_expected) CHECK((m_edit)->get_selected_text(m_caret) == (m_expected))
#define EXPECT_INPUT_HANDLED(m_edit) CHECK((m_edit)->get_viewport()->is_input_handled())
#define EXPECT_LINE(m_edit, m_index, m_expected) CHECK((m_edit)->get_line(m_index) == (m_expected))
