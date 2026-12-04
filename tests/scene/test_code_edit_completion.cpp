/**************************************************************************/
/*  test_code_edit_completion.cpp                                         */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_code_edit_completion)

#ifndef ADVANCED_GUI_DISABLED

#include "scene/ui/code_edit.h"
#include "systems/text/text_system.h"
#include "tests/display_system_mock.h"
#include "tests/scene/code_edit_rows.h"
#include "tests/scene/message_delivery.h"
#include "tests/scene/text_edit_checks.h"
#include "tests/signal_watcher.h"

namespace TestCodeEditCompletion {

using namespace CodeEditRows;

struct BracePair {
	const char *open;
	const char *close;
};

const BracePair SAMPLE_PAIRS[] = {
	{ "[", "]" },
	{ "'", "'" },
	{ ";", "'" },
	{ "'''", "'''" },
};

Dictionary make_pairs(const BracePair *in_pairs, int in_count) {
	Dictionary pairs;
	for (int i = 0; i < in_count; i++) {
		pairs[in_pairs[i].open] = in_pairs[i].close;
	}
	return pairs;
}

void type_keys(const Vector<Key> &in_keys) {
	for (const Key key : in_keys) {
		SEND_GUI_KEY_EVENT(key);
	}
}

// Completion lists only draw when the text server can lay out dynamic fonts.
bool can_lay_out_completion_list() {
	return TS->has_feature(TextSystem::FEATURE_FONT_DYNAMIC) && TS->has_feature(TextSystem::FEATURE_SIMPLE_LAYOUT);
}

TEST_CASE("[Stage][CodeEdit] auto brace pairs are stored and looked up") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_auto_brace_completion_enabled(true);
	CHECK(edit->is_auto_brace_completion_enabled());
	edit->set_highlight_matching_braces_enabled(true);
	CHECK(edit->is_highlight_matching_braces_enabled());

	edit->set_auto_brace_completion_pairs(make_pairs(SAMPLE_PAIRS, 4));
	const Dictionary stored = edit->get_auto_brace_completion_pairs();
	CHECK(stored.size() == 4);
	for (const BracePair &pair : SAMPLE_PAIRS) {
		INFO(pair.open);
		CHECK(stored[pair.open] == pair.close);
		CHECK(edit->has_auto_brace_completion_open_key(pair.open));
		CHECK(edit->has_auto_brace_completion_close_key(pair.close));
		CHECK(edit->get_auto_brace_completion_close_key(pair.open) == pair.close);
	}
	CHECK_FALSE(edit->has_auto_brace_completion_open_key("("));
	CHECK_FALSE(edit->has_auto_brace_completion_close_key(")"));
	CHECK(edit->get_auto_brace_completion_close_key("(").is_empty());
}

TEST_CASE("[Stage][CodeEdit] auto brace pairs reject unusable keys") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_auto_brace_completion_pairs(make_pairs(SAMPLE_PAIRS, 4));

	const BracePair rejected[] = {
		{ "[", "]" }, // The open key exists already.
		{ "[", "" },
		{ "", "]" },
		{ "", "" },
		{ "a", "]" }, // Keys must be symbols.
		{ "[", "a" },
		{ "a", "a" },
	};
	MUTE_ERROR_PRINTING;
	for (const BracePair &pair : rejected) {
		INFO(pair.open << " " << pair.close);
		edit->add_auto_brace_completion_pair(pair.open, pair.close);
		CHECK(edit->get_auto_brace_completion_pairs().size() == 4);
	}
	UNMUTE_ERROR_PRINTING;
}

struct TypingRow {
	const char *name;
	Vector<Key> keys;
	String expected_line;
	int expected_column;
};

TEST_CASE("[Stage][CodeEdit] typing a brace key completes the pair") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_auto_brace_completion_enabled(true);
	edit->set_auto_brace_completion_pairs(make_pairs(SAMPLE_PAIRS, 4));
	edit->add_comment_delimiter("#", "");

	const TypingRow rows[] = {
		{ "opening bracket adds its closing bracket", { Key::BRACKETLEFT }, "[]", 1 },
		{ "closing bracket steps over the one that was added", { Key::BRACKETLEFT, Key::BRACKETRIGHT }, "[]", 2 },
		{ "quote after a letter stays single", { Key::A, Key::APOSTROPHE }, "A'", 2 },
		{ "quote in a comment stays single", { Key::NUMBERSIGN, Key::APOSTROPHE }, "#'", 2 },
		{ "double quote inside a single quoted string stays single", { Key::APOSTROPHE, Key::QUOTEDBL }, "'\"'", 2 },
	};
	for (const TypingRow &row : rows) {
		INFO(row.name);
		edit->clear();
		type_keys(row.keys);
		CHECK(edit->get_line(0) == row.expected_line);
		CHECK(edit->get_caret_column() == row.expected_column);
	}
}

TEST_CASE("[Stage][CodeEdit] a second quote grows the pair to a triple quote") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_auto_brace_completion_enabled(true);
	edit->set_auto_brace_completion_pairs(make_pairs(SAMPLE_PAIRS, 4));

	type_keys({ Key::APOSTROPHE });
	CHECK(edit->get_line(0) == "''");
	CHECK(edit->get_caret_column() == 1);

	// Stepping out of the pair first means the next quote starts the long pair.
	press_action("ui_text_caret_right");
	type_keys({ Key::APOSTROPHE });
	CHECK(edit->get_line(0) == "''''''");
	CHECK(edit->get_caret_column() == 3);

	press_action("ui_text_backspace");
	CHECK(edit->get_line(0).is_empty());
}

struct WrapRow {
	const char *name;
	String text;
	Caret selection;
	Key key;
	String expected_text;
	Caret after;
};

TEST_CASE("[Stage][CodeEdit] typing over a selection") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_auto_brace_completion_enabled(true);
	edit->set_auto_brace_completion_pairs(make_pairs(SAMPLE_PAIRS, 4));

	const WrapRow rows[] = {
		{ "an opening bracket wraps one line", "abc", Caret::selecting(0, 0, 0, 3), Key::BRACKETLEFT, "[abc]", Caret::at(0, 4) },
		{ "an opening bracket wraps several lines", "abc\nabc", Caret::selecting(0, 0, 1, 3), Key::BRACKETLEFT, "[abc\nabc]", Caret::at(1, 3) },
		{ "a key that is no brace replaces the selection", "abc", Caret::selecting(0, 0, 0, 3), Key::KEY_1, "1", Caret::at(0, 1) },
		{ "the short quote wraps although a triple quote also exists", "''abc", Caret::selecting(0, 2, 0, 5), Key::APOSTROPHE, "'''abc'", Caret::at(0, 6) },
	};
	for (const WrapRow &row : rows) {
		INFO(row.name);
		edit->set_text(row.text);
		put_carets(edit, { row.selection });
		type_keys({ row.key });
		expect_state(edit, row.expected_text, { row.after });
	}
}

TEST_CASE("[Stage][CodeEdit] a triple quote alone does not wrap a selection") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_auto_brace_completion_enabled(true);
	const BracePair only_triple[] = { { "[", "]" }, { ";", "'" }, { "'''", "'''" } };
	edit->set_auto_brace_completion_pairs(make_pairs(only_triple, 3));
	CHECK_FALSE(edit->has_auto_brace_completion_open_key("'"));

	edit->set_text("''abc");
	put_carets(edit, { Caret::selecting(0, 2, 0, 5) });
	type_keys({ Key::APOSTROPHE });
	CHECK(edit->get_text() == "'''");
}

struct ConfirmRow {
	const char *name;
	CodeEdit::CodeCompletionKind kind;
	String text;
	int caret_column;
	bool brace_completion;
	String option;
	String expected_line;
	int expected_column;
};

TEST_CASE("[Stage][CodeEdit] confirming a completion next to existing braces") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_code_completion_enabled(true);

	const CodeEdit::CodeCompletionKind function = CodeEdit::KIND_FUNCTION;
	const CodeEdit::CodeCompletionKind path = CodeEdit::KIND_ENTITY_PATH;
	const ConfirmRow rows[] = {
		{ "call with braces, completion on", function, "(te)", 3, true, "test()", "(test())", 7 },
		{ "call with open brace, completion on", function, "(te)", 3, true, "test(", "(test())", 6 },
		{ "call with braces, completion off", function, "(te)", 3, false, "test()", "(test())", 7 },
		{ "call with open brace, completion off", function, "(te)", 3, false, "test(", "(test()", 6 },
		{ "quoted path, completion on", path, "\"\"", 1, true, "\"test\"", "\"test\"", 6 },
		{ "path with an open quote, completion on", path, "\"\"", 1, true, "\"test", "\"\"test\"", 7 },
		{ "quoted path, completion off", path, "\"\"", 1, false, "\"test\"", "\"test\"", 6 },
		{ "path with an open quote, completion off", path, "\"\"", 1, false, "\"test", "\"\"test\"", 7 },
	};
	for (const ConfirmRow &row : rows) {
		INFO(row.name);
		edit->set_auto_brace_completion_enabled(row.brace_completion);
		edit->set_text(row.text);
		edit->set_caret_column(row.caret_column);
		edit->add_code_completion_option(row.kind, row.option, row.option);
		edit->update_code_completion_options();
		edit->confirm_code_completion();
		CHECK(edit->get_line(0) == row.expected_line);
		CHECK(edit->get_caret_column() == row.expected_column);
	}
}

TEST_CASE("[Stage][CodeEdit] completion prefixes keep single distinct characters") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_code_completion_enabled(true);
	CHECK(edit->is_code_completion_enabled());

	TypedArray<String> prefixes = { "", ".", ".", ",," };
	MUTE_ERROR_PRINTING;
	edit->set_code_completion_prefixes(prefixes);
	UNMUTE_ERROR_PRINTING;

	prefixes = edit->get_code_completion_prefixes();
	CHECK(prefixes.size() == 2);
	CHECK(prefixes.has("."));
	CHECK(prefixes.has(","));
}

TEST_CASE("[Stage][CodeEdit] completion text marks the caret") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_text("test\ntest");
	CHECK(edit->get_text_for_code_completion() == String::chr(0xFFFF) + "test\ntest");
}

TEST_CASE("[Stage][CodeEdit] completion requests") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	SIGNAL_WATCH(edit, "code_completion_requested");
	edit->set_code_completion_enabled(true);
	const Array requested_once = { {} };

	edit->request_code_completion();
	SIGNAL_CHECK_FALSE("code_completion_requested");

	edit->request_code_completion(true);
	SIGNAL_CHECK("code_completion_requested", requested_once);

	press_action("ui_text_completion_query");
	SIGNAL_CHECK("code_completion_requested", requested_once);

	TypedArray<String> prefixes = { "." };
	edit->set_code_completion_prefixes(prefixes);

	// A prefix at the caret asks for completion without being forced.
	edit->insert_text_at_caret(".");
	edit->request_code_completion();
	SIGNAL_CHECK("code_completion_requested", requested_once);

	edit->insert_text_at_caret(" ");
	edit->request_code_completion();
	SIGNAL_CHECK("code_completion_requested", requested_once);

	// Accepting a completion that ends in a prefix opens the next list.
	edit->clear();
	edit->insert_text_at_caret("t");
	edit->add_code_completion_option(CodeEdit::KIND_CLASS, "test.", "test.");
	edit->update_code_completion_options();
	edit->confirm_code_completion();
	CHECK(edit->get_line(0) == "test.");
	SIGNAL_CHECK("code_completion_requested", requested_once);

	SIGNAL_UNWATCH(edit, "code_completion_requested");
}

void offer_items(CodeEdit *in_edit) {
	in_edit->add_code_completion_option(CodeEdit::KIND_CLASS, "item_0.", "item_0", Color(1, 0, 0), Ref<Resource>(), Color(1, 0, 0));
	in_edit->add_code_completion_option(CodeEdit::KIND_VARIABLE, "item_1.", "item_1");
	in_edit->add_code_completion_option(CodeEdit::KIND_VARIABLE, "item_2.", "item_2");
}

// Types "i" and opens a list of three items under the caret.
void open_item_list(CodeEdit *in_edit) {
	in_edit->clear();
	in_edit->insert_text_at_caret("i");
	offer_items(in_edit);
	in_edit->update_code_completion_options();
}

TEST_CASE("[Stage][CodeEdit] options only appear after an update") {
	if (!can_lay_out_completion_list()) {
		return;
	}
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	CHECK(edit->get_code_completion_selected_index() == -1);
	edit->set_code_completion_enabled(true);
	CHECK(edit->get_code_completion_selected_index() == -1);

	// With nothing offered there is nothing to select.
	edit->update_code_completion_options();
	edit->set_code_completion_selected_index(1);
	CHECK(edit->get_code_completion_selected_index() == -1);
	CHECK(edit->get_code_completion_option(0).size() == 0);
	CHECK(edit->get_code_completion_options().size() == 0);

	// Adding does not touch the list that is shown.
	edit->add_code_completion_option(CodeEdit::KIND_VARIABLE, "item_0.", "item_0");
	edit->set_code_completion_selected_index(1);
	CHECK(edit->get_code_completion_selected_index() == -1);
	CHECK(edit->get_code_completion_options().size() == 0);

	// The update shows the option added before it. Options added after it wait for the next update.
	edit->insert_text_at_caret("i");
	edit->update_code_completion_options();
	offer_items(edit);
	MUTE_ERROR_PRINTING;
	edit->set_code_completion_selected_index(1);
	UNMUTE_ERROR_PRINTING;
	CHECK(edit->get_code_completion_selected_index() == 0);
	CHECK(edit->get_code_completion_options().size() == 1);

	press_action("ui_cancel");
	CHECK(edit->get_code_completion_selected_index() == -1);

	edit->update_code_completion_options();
	CHECK(edit->get_code_completion_selected_index() == 0);
	edit->set_code_completion_selected_index(1);
	CHECK(edit->get_code_completion_selected_index() == 1);
	CHECK(edit->get_code_completion_options().size() == 3);
}

struct OptionField {
	const char *key;
	Variant value;
};

TEST_CASE("[Stage][CodeEdit] completion option data") {
	if (!can_lay_out_completion_list()) {
		return;
	}
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_code_completion_enabled(true);
	open_item_list(edit);

	const Dictionary option = edit->get_code_completion_option(0);
	CHECK(option.size() == 7);

	// The option records what was passed to add_code_completion_option.
	const OptionField expected_fields[] = {
		{ "kind", (int)CodeEdit::KIND_CLASS },
		{ "display_text", "item_0." },
		{ "insert_text", "item_0" },
		{ "font_color", Color(1, 0, 0) },
		{ "icon", Ref<Resource>() },
		{ "default_value", Color(1, 0, 0) },
	};
	for (const OptionField &field : expected_fields) {
		INFO(field.key);
		CHECK(option.has(field.key));
		CHECK(option[field.key] == field.value);
	}
}

TEST_CASE("[Stage][CodeEdit] moving to the line start or end closes the list") {
	if (!can_lay_out_completion_list()) {
		return;
	}
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_code_completion_enabled(true);
	edit->set_size(Size2(100, 100));

	open_item_list(edit);
	press_action("ui_text_caret_line_start");
	edit->update_code_completion_options();
	CHECK(edit->get_code_completion_selected_index() == -1);
	CHECK(edit->get_caret_column() == 0);

	open_item_list(edit);
	press_action("ui_text_caret_line_end");
	edit->update_code_completion_options();
	CHECK(edit->get_code_completion_selected_index() == -1);
	CHECK(edit->get_caret_column() == 1);
}

struct SelectionStep {
	const char *name;
	void (*send)();
	int expected_index;
};

TEST_CASE("[Stage][CodeEdit] keys move the selection in the list") {
	if (!can_lay_out_completion_list()) {
		return;
	}
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_code_completion_enabled(true);
	edit->set_size(Size2(100, 100));
	open_item_list(edit);

	// Each step starts from where the previous one ended.
	const SelectionStep steps[] = {
		{ "page down goes to the last item", []() { press_action("ui_page_down"); }, 2 },
		{ "page up goes to the first item", []() { press_action("ui_page_up"); }, 0 },
		{ "up from the first item wraps to the last", []() { press_action("ui_up"); }, 2 },
		{ "down from the last item wraps to the first", []() { press_action("ui_down"); }, 0 },
		{ "typing a letter keeps the item", []() { SEND_GUI_KEY_EVENT(Key::T); }, 0 },
		{ "left keeps the item", []() { press_action("ui_left"); }, 0 },
		{ "right keeps the item", []() { press_action("ui_right"); }, 0 },
		{ "backspace keeps the item", []() { press_action("ui_text_backspace"); }, 0 },
	};
	for (const SelectionStep &step : steps) {
		INFO(step.name);
		step.send();
		CHECK(edit->get_code_completion_selected_index() == step.expected_index);
	}
}

TEST_CASE("[Stage][CodeEdit] mouse moves, selects and confirms in the list") {
	if (!can_lay_out_completion_list()) {
		return;
	}
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_code_completion_enabled(true);
	edit->set_size(Size2(100, 100));
	edit->set_auto_brace_completion_enabled(false);
	open_item_list(edit);

	// The list only knows where it is after a draw, and the draw is queued.
	deliver_messages();

	// The list opens under the caret, one line below it.
	Point2 first_row = edit->get_caret_draw_pos();
	first_row.y += edit->get_line_height();
	SEND_GUI_MOUSE_BUTTON_EVENT(first_row, MouseButton::WHEEL_DOWN, MouseButtonMask::NONE, Key::NONE);
	CHECK(edit->get_code_completion_selected_index() == 1);
	SEND_GUI_MOUSE_BUTTON_EVENT(first_row, MouseButton::WHEEL_UP, MouseButtonMask::NONE, Key::NONE);
	CHECK(edit->get_code_completion_selected_index() == 0);

	Point2 second_row = first_row;
	second_row.y += edit->get_line_height();
	SEND_GUI_MOUSE_BUTTON_EVENT(second_row, MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE);
	SEND_GUI_MOUSE_BUTTON_RELEASED_EVENT(second_row, MouseButton::LEFT, MouseButtonMask::NONE, Key::NONE);
	CHECK(edit->get_code_completion_selected_index() == 1);

	SEND_GUI_DOUBLE_CLICK(second_row, Key::NONE);
	CHECK(edit->get_code_completion_selected_index() == -1);
	CHECK(edit->get_line(0) == "item_1");
}

TEST_CASE("[Stage][CodeEdit] confirming does nothing in a read-only editor") {
	if (!can_lay_out_completion_list()) {
		return;
	}
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_code_completion_enabled(true);
	edit->set_auto_brace_completion_enabled(false);
	edit->insert_text_at_caret("i");
	edit->add_code_completion_option(CodeEdit::KIND_CLASS, "item_0.", "item_0");
	edit->update_code_completion_options();

	edit->set_editable(false);
	edit->confirm_code_completion();
	CHECK(edit->get_line(0) == "i");
}

struct ReplaceRow {
	const char *name;
	const char *action;
	String text;
	String option;
	String expected_line;
	int expected_column;
};

// An expected column of -1 means the row does not check the caret.
const ReplaceRow REPLACE_ROWS[] = {
	{ "replace the word", "ui_text_completion_replace", "item_1 test", "item_0", "item_0 test", -1 },
	{ "replace a word inside a string", "ui_text_completion_replace", "\"item_1 test\"", "item_0", "\"item_0\"", -1 },
	{ "replace a word in a string that has no end", "ui_text_completion_replace", "\"item_1 test", "item_0", "\"item_0\" test", -1 },
	{ "accept inserts at the caret", "ui_text_completion_accept", "item_1 test", "item_0", "item_01 test", -1 },
	{ "accept inside a string inserts the same way", "ui_text_completion_accept", "\"item_1 test\"", "item_0", "\"item_0\"1 test\"", -1 },
	{ "replace, text ends with an open brace", "ui_text_completion_replace", "item_1( test", "item_0", "item_0( test", 6 },
	{ "replace, both end with an open brace", "ui_text_completion_replace", "item_1( test", "item_0(", "item_0( test", 7 },
	{ "replace, option ends with both braces", "ui_text_completion_replace", "item_1 test", "item_0()", "item_0() test", 8 },
	{ "replace, text ends with both braces", "ui_text_completion_replace", "item_1() test", "item_0", "item_0() test", 6 },
	{ "replace, both end with both braces", "ui_text_completion_replace", "item_1() test", "item_0()", "item_0() test", 8 },
};

void run_replace_rows(CodeEdit *in_edit, bool in_brace_completion) {
	in_edit->set_auto_brace_completion_enabled(in_brace_completion);
	for (const ReplaceRow &row : REPLACE_ROWS) {
		INFO(row.name);
		in_edit->clear();
		in_edit->insert_text_at_caret(row.text);
		in_edit->set_caret_column(2);
		in_edit->add_code_completion_option(CodeEdit::KIND_CLASS, row.option, row.option);
		in_edit->update_code_completion_options();
		press_action(row.action);
		CHECK(in_edit->get_line(0) == row.expected_line);
		if (row.expected_column >= 0) {
			CHECK(in_edit->get_caret_column() == row.expected_column);
		}
	}
}

TEST_CASE("[Stage][CodeEdit] replacing and accepting a completion without brace completion") {
	if (!can_lay_out_completion_list()) {
		return;
	}
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_code_completion_enabled(true);
	run_replace_rows(edit, false);

	// The option ends in an open brace and the text has none.
	edit->clear();
	edit->insert_text_at_caret("item_1 test");
	edit->set_caret_column(2);
	edit->add_code_completion_option(CodeEdit::KIND_CLASS, "item_0(", "item_0(");
	edit->update_code_completion_options();
	press_action("ui_text_completion_replace");
	CHECK(edit->get_line(0) == "item_0( test");
	CHECK(edit->get_caret_column() == 7);
}

TEST_CASE("[Stage][CodeEdit] replacing a completion with brace completion") {
	if (!can_lay_out_completion_list()) {
		return;
	}
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_code_completion_enabled(true);
	run_replace_rows(edit, true);

	// The option ends in an open brace, so the closing brace is added.
	edit->clear();
	edit->insert_text_at_caret("item_1 test");
	edit->set_caret_column(2);
	edit->add_code_completion_option(CodeEdit::KIND_CLASS, "item_0(", "item_0(");
	edit->update_code_completion_options();
	press_action("ui_text_completion_replace");
	CHECK(edit->get_line(0) == "item_0() test");
	CHECK(edit->get_caret_column() == 7);
}

struct Offered {
	const char *display;
	const char *insert;
	int location;
};

Offered plain(const char *in_text) {
	return { in_text, in_text, CodeEdit::LOCATION_OTHER };
}

Offered local(const char *in_text) {
	return { in_text, in_text, CodeEdit::LOCATION_LOCAL };
}

void offer(CodeEdit *in_edit, const Vector<Offered> &in_options) {
	for (const Offered &option : in_options) {
		in_edit->add_code_completion_option(CodeEdit::KIND_VARIABLE, option.display, option.insert, Color(1, 1, 1), Ref<Resource>(), Variant(), option.location);
	}
	in_edit->update_code_completion_options();
}

struct OrderRow {
	const char *name;
	Vector<Offered> options;
	const char *expected;
};

TEST_CASE("[Stage][CodeEdit] the best match is confirmed first") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	const OrderRow rows[] = {
		{ "fewer gaps in the match", { plain("test"), plain("tset") }, "test" },
		{ "a match at the start", { plain("test"), plain("stest") }, "test" },
		{ "fewer gaps beat a match at the start", { plain("tset"), plain("stest") }, "stest" },
		{ "the same capitalization", { plain("test"), plain("Test") }, "test" },
		{ "a match at the start beats capitalization", { plain("Test"), { "stest_bis", "test_bis", CodeEdit::LOCATION_OTHER } }, "Test" },
		{ "a nearer location", { plain("test"), local("test_bis") }, "test_bis" },
		{ "capitalization beats location", { plain("test"), local("Test") }, "test" },
		{ "a match closer to the start", { plain("stest"), plain("sstest") }, "stest" },
		{ "location beats a match closer to the start", { plain("stest"), local("sstest") }, "sstest" },
	};
	for (const OrderRow &row : rows) {
		INFO(row.name);
		edit->clear();
		edit->insert_text_at_caret("te");
		edit->set_caret_column(2);
		offer(edit, row.options);
		edit->confirm_code_completion();
		CHECK(edit->get_line(0) == row.expected);
	}
}

struct ListStep {
	const char *name;
	int select_before; // -1 keeps the current selection.
	Vector<Offered> options;
	int expected_index;
};

TEST_CASE("[Stage][CodeEdit] the selection survives list updates that leave it alone") {
	StagedCodeEdit staged;
	CodeEdit *edit = staged.get();
	edit->set_code_completion_enabled(true);
	edit->insert_text_at_caret("te");
	edit->set_caret_column(2);

	// Each step offers a new list after the one before it.
	const ListStep steps[] = {
		{ "a first list selects its first item", -1, { plain("te1"), plain("te3") }, 0 },
		{ "an item added at the end", -1, { plain("te1"), plain("te3"), plain("te4") }, 0 },
		{ "items added after the selected one", 2, { plain("te1"), plain("te3"), plain("te4"), plain("te5"), plain("te6") }, 2 },
		{ "an item removed after the selected one", -1, { plain("te1"), plain("te3"), plain("te4"), plain("te5") }, 2 },
		{ "an item changed after the selected one", -1, { plain("te1"), plain("te3"), plain("te4"), plain("te6") }, 2 },
		{ "an item changed before the selected one", -1, { plain("te2"), plain("te3"), plain("te4"), plain("te6") }, 0 },
		{ "an item removed before the selected one", 2, { plain("te3"), plain("te4"), plain("te6") }, 0 },
	};
	for (const ListStep &step : steps) {
		INFO(step.name);
		if (step.select_before >= 0) {
			edit->set_code_completion_selected_index(step.select_before);
		}
		offer(edit, step.options);
		CHECK(edit->get_code_completion_selected_index() == step.expected_index);
	}
}

} // namespace TestCodeEditCompletion

#endif // ADVANCED_GUI_DISABLED
