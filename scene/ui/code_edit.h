/**************************************************************************/
/*  code_edit.h                                                           */

#pragma once

#include "core/object/script_language.h"
#include "scene/ui/text_edit.h"

class CodeEdit : public TextEdit {
	ORBLIT_CLASS(CodeEdit, TextEdit)

public:
	// ScriptLanguage::CodeCompletionKind in core/object/script_language.h holds the same values.
	enum CodeCompletionKind {
		KIND_CLASS,
		KIND_FUNCTION,
		KIND_SIGNAL,
		KIND_VARIABLE,
		KIND_MEMBER,
		KIND_ENUM,
		KIND_CONSTANT,
		KIND_ENTITY_PATH,
		KIND_FILE_PATH,
		KIND_PLAIN_TEXT,
		KIND_KEYWORD,
	};

	// Lower sorts first. ScriptLanguage::CodeCompletionLocation holds the same values.
	enum CodeCompletionLocation {
		LOCATION_LOCAL = 0,
		LOCATION_PARENT_MASK = 1 << 8,
		LOCATION_OTHER_USER_CODE = 1 << 9,
		LOCATION_OTHER = 1 << 10,
	};

private:
	// The indentation text copied to a new line, and the column where the copied indentation ended.
	struct LeadingIndent {
		String text;
		int end_column = 0;
	};

	// A key that types its partner. Open keys are unique and kept longest first.
	struct BracePair {
		String open_key;
		String close_key;
	};

	// Bits of the metadata that a line keeps for the main gutter.
	enum MainGutterType {
		MAIN_GUTTER_BREAKPOINT = 0x01,
		MAIN_GUTTER_BOOKMARK = 0x02,
		MAIN_GUTTER_EXECUTING = 0x04
	};

	enum DelimiterType {
		TYPE_STRING,
		TYPE_COMMENT,
	};

	// The keys around a string or a comment.
	struct Delimiter {
		DelimiterType type = TYPE_STRING;
		String start_key;
		String end_key;
		bool line_only = true;
	};

	struct CodeCompletionOption {
		String display;
		String insert_text;
		CodeCompletionKind kind = KIND_PLAIN_TEXT;
		int location = LOCATION_OTHER;
		Color font_color;
		Ref<Resource> icon;
		Variant default_value;
		Vector<Pair<int, int>> matches;
		bool matches_dirty = true; // Must be set when mutating `matches`, so that sorting characteristics are recalculated.

		TypedArray<int> get_option_characteristics(const String &in_base);
		void clear_characteristics();
		TypedArray<int> get_option_cached_characteristics() const;
		// Sets `matches` to the best arrangement of the typed characters inside `display`.
		// Returns false when the typed characters do not appear in order. Lowercase text is passed in once per filter.
		[[nodiscard]] bool match_typed_text(const String &in_typed, const String &in_typed_lower);
		// Re-quotes the text of an option offered inside a string.
		void fit_to_string(bool in_single_quote);
		[[nodiscard]] Dictionary to_dictionary() const;
		[[nodiscard]] static CodeCompletionOption from_dictionary(const Variant &in_dictionary);

	private:
		TypedArray<int> characteristics;
	};

	// Orders completion options from the best match to the worst.
	struct CodeCompletionOptionCompare {
		_FORCE_INLINE_ bool operator()(const CodeCompletionOption &in_left, const CodeCompletionOption &in_right) const;
	};

	// Where the completion list goes. Nothing is stored until the caller assigns it.
	struct CompletionPlacement {
		Rect2i rect;
		int visible_rows = 0;
		int scroll_width = 0;
		int first_row = 0;
	};

	// What the completion filter knows about the text before the caret.
	struct CompletionQuery {
		String typed; // The text before the caret that options must match.
		int string_delimiter = -1; // Index into `delimiters` when the caret is inside a string.
		bool single_quote = false; // The string around the caret is single quoted.
		bool follows_word = false; // The caret follows a word and spaces, as in "func |".
	};

	// Filled from the theme, see register_members().
	struct ThemeCache {
		// The text area.
		Ref<StyleBox> style_normal;
		Ref<StyleBox> style_readonly;
		Ref<Font> font;
		int font_size = 16;
		int line_spacing = 1;
		Color brace_mismatch_color;
		Color line_length_guideline_color;

		// Main gutter marks, each an icon and its tint.
		Ref<Texture2D> breakpoint_icon;
		Color breakpoint_color = Color(1, 1, 1);
		Ref<Texture2D> bookmark_icon;
		Color bookmark_color = Color(1, 1, 1);
		Ref<Texture2D> executing_line_icon;
		Color executing_line_color = Color(1, 1, 1);

		Color line_number_color = Color(1, 1, 1);

		// Folding.
		Ref<Texture2D> can_fold_icon;
		Ref<Texture2D> folded_icon;
		Ref<Texture2D> can_fold_code_region_icon;
		Ref<Texture2D> folded_code_region_icon;
		Ref<Texture2D> folded_eol_icon;
		Color code_folding_color = Color(1, 1, 1);
		Color folded_code_region_color = Color(1, 1, 1);

		// The completion list.
		Ref<StyleBox> code_completion_style;
		Color code_completion_background_color = Color(0, 0, 0, 0);
		Color code_completion_selected_color = Color(0, 0, 0, 0);
		Color code_completion_existing_color = Color(0, 0, 0, 0);
		Color code_completion_scroll_color = Color(0, 0, 0, 0);
		Color code_completion_scroll_hovered_color = Color(0, 0, 0, 0);
		Ref<Texture2D> completion_color_bg;
		int code_completion_icon_separation = 0;
		int code_completion_max_width = 0;
		int code_completion_max_lines = 7;
		int code_completion_scroll_width = 0;

		// The code hint.
		Ref<StyleBox> code_hint_style;
		Color code_hint_color;
	} theme_cache;

	// Indentation.
	int indent_size = 4;
	bool indent_using_spaces = false;
	String indent_text = "\t"; // One level as it is typed. Follows the two above.
	bool auto_indent = false;
	HashSet<char32_t> auto_indent_prefixes; // A line that ends in one of these indents the next one.

	Vector<BracePair> auto_brace_completion_pairs;
	bool auto_brace_completion_enabled = false;

	// Gutter indexes. They move when other gutters are added or removed.
	int main_gutter = -1;
	int line_number_gutter = -1;
	int fold_gutter = -1;
	bool draw_breakpoints = false;
	bool draw_bookmarks = false;
	bool draw_executing_lines = false;
	// Kept apart from the gutter marks, so that a breakpoint can follow its line through an edit.
	HashMap<int, bool> breakpointed_lines;

	// Line numbers are shaped when first drawn.
	HashMap<int, RID> line_number_text_cache;
	int line_number_digits = 1;
	int line_numbers_min_digits = 3;
	String line_number_padding = " ";

	bool line_folding_enabled = false;
	String code_region_start_tag = "region";
	String code_region_end_tag = "endregion";
	// A line comment key followed by a tag. Both are empty without a line comment delimiter.
	String code_region_start_string;
	String code_region_end_string;

	Vector<Delimiter> delimiters;
	bool setting_delimiters = false;
	/*
	 * One map per line, from a column marker to a delimiter index. A marker sits one past the
	 * column where a region starts or ends, and -1 means a region ended there. Column 0 marks an
	 * empty line that lies inside a region. The last marker of a line is the region still open at
	 * the end of that line, or no region if the line has no markers.
	 *
	 * For the text below, with `#` for comments and `"` for strings:
	 *
	 *   0: x = 1
	 *   1: # note
	 *   2: s = "a" + "b
	 *   3:
	 *   4: c"
	 *
	 * the cache holds, as marker = value:
	 *
	 *   0: (empty)
	 *   1: 1 = comment, 7 = end
	 *   2: 5 = string, 7 = end, 11 = string
	 *   3: 0 = string
	 *   4: 2 = end
	 */
	Vector<RBMap<int, int>> delimiter_cache;

	String code_hint;
	bool code_hint_draw_below = true;
	// A hint is placed on its first draw and keeps that x position until it is set again.
	static constexpr int HINT_UNPLACED = -0xFFFF;
	int code_hint_xpos = HINT_UNPLACED;

	// Completion. Options are submitted, then become the sources, and the ones that match are listed.
	bool code_completion_enabled = false;
	bool code_completion_active = false;
	bool code_completion_forced = false;
	List<CodeCompletionOption> code_completion_option_submitted;
	List<CodeCompletionOption> code_completion_option_sources;
	Vector<CodeCompletionOption> code_completion_options;
	HashSet<char32_t> code_completion_prefixes;
	// The text the list was built for, and where the caret was.
	String code_completion_base;
	String code_completion_line;
	int code_completion_caret_line = 0;
	int code_completion_caret_column = 0;
	// The list and its scrollbar as drawn, and what the pointer is doing on them.
	Rect2i code_completion_rect;
	Rect2i code_completion_scroll_rect;
	int code_completion_line_ofs = 0;
	int code_completion_longest_line = 0;
	int code_completion_current_selected = 0;
	int code_completion_force_item_center = -1; // The row the list stays centered on, or -1.
	float code_completion_pan_offset = 0.0f;
	Vector2 completion_touch_drag_accum;
	bool is_code_completion_scroll_hovered = false;
	bool is_code_completion_scroll_pressed = false;
	bool is_code_completion_drag_started = false;
	// Accessibility elements of the list, one per option.
	Vector<RID> code_completion_ac_items;
	RID code_completion_ac_scroll_element;
	RID code_completion_ac_root_element;

	TypedArray<int> line_length_guideline_columns;

	bool symbol_lookup_on_click_enabled = false;
	Point2i symbol_lookup_pos; // Column and line.
	String symbol_lookup_word;
	String symbol_lookup_new_word; // Waits for set_symbol_lookup_word_as_valid().

	bool symbol_tooltip_on_hover_enabled = false;
	Point2i symbol_tooltip_pos; // Column and line.
	String symbol_tooltip_word;
	Timer *symbol_tooltip_timer = nullptr;

	// What the edits since the last text change did to line numbers, so that
	// breakpoints can follow their lines. The first edited line is -1 while
	// nothing was edited.
	int first_edited_line = -1;
	int edited_line_shift = 0;

	// Setting up, in the order the constructor and the notifications call them.
	void _install_default_syntax();
	void _add_hidden_custom_gutter(const String &in_name, const Callable &in_draw);
	void _add_symbol_tooltip_timer();
	void _listen_to_own_signals();
	void _on_start();
	void _on_theme_changed();
	void _apply_project_settings();
	void _forget_completion_accessibility_elements();

	// Reactions to the text and the caret.
	void _lines_edited_from(int in_line_before, int in_line_after);
	void _text_changed();
	void _text_set();
	void _follow_moved_breakpoints();
	void _line_col_changed();
	void _on_symbol_tooltip_timer_timeout();

	// Indenting and new lines.
	void _update_indent_text();
	[[nodiscard]] int _calculate_spaces_till_next_left_indent(int in_column) const;
	[[nodiscard]] int _calculate_spaces_till_next_right_indent(int in_column) const;
	[[nodiscard]] String _get_indent_step(int in_line) const;
	[[nodiscard]] int _get_unindent_width(int in_line) const;
	[[nodiscard]] String _convert_leading_indent(const String &in_line) const;
	[[nodiscard]] String _space_groups_to_tabs(const String &in_leading) const;
	[[nodiscard]] LeadingIndent _read_leading_indent(const String &in_line, int in_column_limit) const;
	// The character of the indent prefix that ends the text between two columns, or -1 for none.
	[[nodiscard]] int _find_trailing_indent_prefix(int in_line, int in_from_column, int in_to_column) const;
	void _new_line(bool in_split_current_line = true, bool in_above = false);
	void _start_new_line_at_caret(int in_caret, bool in_split_current_line, bool in_above);
	void _insert_new_line_text(int in_caret, const String &in_text, bool in_split_current_line, bool in_above);

	// Moving and joining lines.
	// The first caret whose selection ends at column 0 of the line after in_line, or -1.
	[[nodiscard]] int _find_caret_selection_ending_after(int in_line) const;
	void _shift_selection_end_line(int in_caret, int in_delta);
	void _join_with_next_line(int in_line, const String &in_separator);
	void _unfold_if_hidden(int in_line);

	[[nodiscard]] int _find_brace_pair_by_open_key(const String &in_open_key) const;
	[[nodiscard]] int _get_auto_brace_pair_open_at_pos(int in_line, int in_col) const;
	[[nodiscard]] int _get_auto_brace_pair_close_at_pos(int in_line, int in_col) const;

	// Gutters.
	void _update_gutter_indexes();
	void _gutter_clicked(int in_line, int in_gutter);
	[[nodiscard]] bool _is_bookmark_only() const { return draw_bookmarks && !draw_executing_lines && !draw_breakpoints; }
	void _update_draw_main_gutter();
	void _main_gutter_draw_callback(int in_line, int in_gutter, const Rect2 &in_region_arg);
	void _draw_breakpoint_mark(int in_line, bool in_hovering, const Rect2 &in_region);
	void _draw_bookmark_mark(int in_line, bool in_hovering, const Rect2 &in_region);
	void _set_main_gutter_mark(int in_line, MainGutterType in_mark, bool in_marked);
	[[nodiscard]] bool _has_main_gutter_mark(int in_line, MainGutterType in_mark) const;
	[[nodiscard]] PackedInt32Array _get_lines_with_mark(MainGutterType in_mark) const;
	void _clear_main_gutter_marks(MainGutterType in_mark);

	[[nodiscard]] int _count_line_number_digits() const;
	void _update_line_number_digits();
	void _update_line_number_gutter_width();
	void _line_number_draw_callback(int in_line, int in_gutter, const Rect2 &in_region_arg);
	[[nodiscard]] RID _shape_line_number(int in_line);
	void _clear_line_number_text_cache();

	void _fold_gutter_draw_callback(int in_line, int in_gutter, const Rect2 &in_region_arg);

	// Folding. A fold hides the lines after its first one, up to an end line.
	bool _fold_line(int in_line);
	bool _unfold_line(int in_line);
	void _announce_fold_change(bool in_changed);
	// The line that closes the region opened on in_line, or -1. Regions nest.
	[[nodiscard]] int _find_code_region_end(int in_line) const;
	// Whether a line carries on a block of one line comments or strings.
	[[nodiscard]] bool _continues_block(int in_line, bool in_is_comment) const;
	[[nodiscard]] bool _can_fold_delimited_block(int in_line, bool in_is_comment) const;
	[[nodiscard]] bool _has_deeper_block_after(int in_line) const;
	// The three below are only asked about a line that can fold.
	[[nodiscard]] int _find_fold_end(int in_line) const;
	[[nodiscard]] int _find_delimited_fold_end(int in_line, bool in_is_comment) const;
	[[nodiscard]] int _find_indented_fold_end(int in_line) const;
	void _update_code_region_tags();
	[[nodiscard]] bool _is_line_tagged(int in_line, const String &in_tag) const;

	// The delimiter list.
	void _add_delimiter(const String &in_start_key, const String &in_end_key, bool in_line_only, DelimiterType in_type_arg);
	void _remove_delimiter(const String &in_start_key, DelimiterType in_type_arg);
	void _set_delimiters(const TypedArray<String> &in_delimiters, DelimiterType in_type_arg);
	void _clear_delimiters(DelimiterType in_type_arg);
	void _apply_delimiter_change(DelimiterType in_type_arg);
	[[nodiscard]] int _find_delimiter(const String &in_start_key) const;
	[[nodiscard]] bool _has_delimiter(const String &in_start_key, DelimiterType in_type_arg) const;
	[[nodiscard]] TypedArray<String> _get_delimiters(DelimiterType in_type_arg) const;

	// The delimiter cache.
	void _update_delimiter_cache(int in_from_line = 0, int in_to_line = -1);
	void _resize_delimiter_cache(int in_from_line, int in_to_line);
	void _scan_line_delimiters(int in_line);
	[[nodiscard]] int _get_line_end_region(int in_line) const;
	[[nodiscard]] int _find_delimiter_starting_at(const String &in_text, int in_pos) const;
	[[nodiscard]] bool _region_runs_to_line_end(int in_region, int in_pos_after_start, int in_line_length) const;
	[[nodiscard]] int _is_in_delimiter(int in_line, int in_column, DelimiterType in_type_arg) const;
	[[nodiscard]] int _find_region_at_column(int in_line, int in_column, DelimiterType in_type_arg) const;
	[[nodiscard]] int _find_region_over_line(int in_line, DelimiterType in_type_arg) const;
	// Whether a marker is a real start or end, not one that only carries a region over its line.
	[[nodiscard]] bool _is_boundary_marker(int in_line, int in_marker) const;
	[[nodiscard]] Point2 _find_region_start_above(int in_line, int in_marker) const;
	[[nodiscard]] Point2 _find_region_end_below(int in_line, int in_marker) const;

	// Drawing and accessibility for the hint and the list live in code_edit_popup.cpp.
	real_t _measure_text(const String &in_text) const;
	bool _has_completion_list() const;
	[[nodiscard]] Size2 _get_code_hint_size(const Vector<String> &in_lines) const;
	[[nodiscard]] CompletionPlacement _place_completion_list(real_t in_hint_height) const;
	void _fit_completion_vertically(CompletionPlacement &out_placed, real_t in_hint_height) const;
	void _fit_completion_horizontally(CompletionPlacement &out_placed) const;
	void _draw_code_popups();
	void _draw_code_hint(RID in_canvas_item, const Vector<String> &in_lines, const Size2 &in_size);
	void _draw_hint_parameter_span(RID in_canvas_item, const Point2 &in_baseline, real_t in_width, int in_font_height);
	void _draw_code_completion(RID in_canvas_item, real_t in_hint_height);
	void _draw_completion_row(RID in_canvas_item, int in_option, int in_row);
	void _draw_completion_matches(RID in_canvas_item, const CodeCompletionOption &in_option, const Point2 &in_text_origin);
	void _update_completion_accessibility();
	void _hide_completion_accessibility();
	void _show_completion_accessibility();

	// Input handling lives in code_edit_input.cpp. A handler returns true when it used up the event.
	bool _handle_touch(const Ref<InputEvent> &in_event);
	[[nodiscard]] bool _get_completion_scroll_delta(const Ref<InputEvent> &in_event, real_t &out_delta) const;
	bool _handle_completion_scroll(const Ref<InputEvent> &in_event);
	bool _handle_mouse_button(const Ref<InputEvent> &in_event);
	bool _finish_completion_drag(const Ref<InputEventMouseButton> &in_button);
	bool _handle_completion_click(const Ref<InputEventMouseButton> &in_button);
	void _click_completion_list(const Ref<InputEventMouseButton> &in_button);
	void _click_completion_scrollbar(const Ref<InputEventMouseButton> &in_button);
	bool _unfold_clicked_line(const Ref<InputEventMouseButton> &in_button);
	void _emit_symbol_lookup_for_click(const Ref<InputEventMouseButton> &in_button);
	bool _handle_mouse_motion(const Ref<InputEvent> &in_event);
	void _track_symbol_lookup_hover(const Ref<InputEventMouseMotion> &in_motion, const Vector2i &in_pos);
	void _track_symbol_tooltip_hover(const Vector2i &in_pos);
	void _request_symbol_validation(const Point2i &in_line_column);
	void _handle_key_input(const Ref<InputEvent> &in_event, const Ref<InputEventKey> &in_key);
	bool _handle_lookup_modifier_key(const Ref<InputEventKey> &in_key);
	bool _handle_completion_query_key(const Ref<InputEventKey> &in_key);
	bool _handle_completion_key(const Ref<InputEventKey> &in_key);
	bool _handle_completion_navigation_key(const Ref<InputEventKey> &in_key);
	bool _handle_hint_key(const Ref<InputEventKey> &in_key);
	bool _handle_indent_or_newline_key(const Ref<InputEventKey> &in_key);
	[[nodiscard]] bool _is_completion_filter_key(const Ref<InputEventKey> &in_key) const;
	[[nodiscard]] bool _is_caret_motion_key(const Ref<InputEventKey> &in_key) const;
	void _select_completion_option(int in_option);
	void _press_completion_row(real_t in_y);
	void _update_scroll_selected_line(float in_mouse_y);
	[[nodiscard]] Vector2i _mirror_for_rtl(const Point2 &in_pos) const;
	[[nodiscard]] bool _is_over_folded_eol_icon(int in_line, int in_column, real_t in_x) const;

	// Completion filtering and ranking live in code_edit_completion.cpp.
	void _filter_code_completion_candidates_impl();
	void _filter_through_script(const String &in_line);
	[[nodiscard]] bool _is_completion_blocked(const String &in_line) const;
	[[nodiscard]] int _find_string_opening_column(int in_delimiter) const;
	[[nodiscard]] bool _read_completion_query(const String &in_line, CompletionQuery &out_query) const;
	[[nodiscard]] bool _has_completion_prefix_before(const String &in_line, int in_column) const;
	[[nodiscard]] Vector<CodeCompletionOption> _match_option_sources(const CompletionQuery &in_query);
	[[nodiscard]] real_t _get_option_width(const CodeCompletionOption &in_option) const;
	[[nodiscard]] bool _should_reset_selected_option_for_new_options(const Vector<CodeCompletionOption> &in_new_options) const;
	void _publish_completion_options(const Vector<CodeCompletionOption> &in_options, const String &in_line);

	// Deciding whether to ask for options.
	[[nodiscard]] bool _has_only_quoted_options() const;
	[[nodiscard]] bool _is_completion_trigger(int in_column) const;

	// Confirming an option edits every caret in two steps: put the text in, then settle the brackets around it.
	void _complete_at_carets(const CodeCompletionOption &in_chosen, bool in_replace);
	void _replace_with_completion(int in_caret, const String &in_insert_text);
	void _merge_completion_into_text(int in_caret, const String &in_insert_text);
	[[nodiscard]] Point2i _get_completion_replace_end(int in_line, int in_column) const;
	void _settle_brackets_after_completion(int in_caret, const CodeCompletionOption &in_option);
	void _resolve_open_bracket(int in_caret, int in_open_pair, int in_close_pair, bool in_repeats_option_end);
	void _collapse_pair_around_caret(int in_caret);
	[[nodiscard]] bool _is_option_end_after_caret(int in_caret, const CodeCompletionOption &in_option) const;

	// Colors and icons that TextEdit draws with.
	virtual Color _get_brace_mismatch_color() const override { return theme_cache.brace_mismatch_color; }
	virtual Color _get_code_folding_color() const override { return theme_cache.code_folding_color; }
	virtual Ref<Texture2D> _get_folded_eol_icon() const override { return theme_cache.folded_eol_icon; }

protected:
	static void register_members();
	void _notification(int in_what);

	// TextEdit behavior that editing code replaces.
	virtual void _handle_unicode_input_internal(const uint32_t in_unicode, int in_caret) override;
	virtual void _backspace_internal(int in_caret) override;
	virtual void _cut_internal(int in_caret) override;
	virtual void _draw_guidelines() override;
	virtual void _unhide_carets() override;
	virtual RID get_focused_accessibility_element() const override;

	void _type_at_caret(int in_caret, const String &in_typed);
	void _remove_character_after_caret(int in_caret);
	void _type_over_selection(int in_caret, const String &in_typed, const String &in_selected_text);
	void _type_with_brace_completion(int in_caret, const String &in_typed);

	// The text that one backspace removes, from the first position to the second.
	struct BackspaceSpan {
		int from_line = 0;
		int from_column = 0;
		int to_line = 0;
		int to_column = 0;
	};
	void _backspace_at_caret(int in_caret);
	[[nodiscard]] BackspaceSpan _get_backspace_span(int in_caret) const;

	ORBLIT_VIRTUAL1(_confirm_code_completion, bool)
	ORBLIT_VIRTUAL1(_request_code_completion, bool)
	ORBLIT_VIRTUAL1RC(TypedArray<Dictionary>, _filter_code_completion_candidates, TypedArray<Dictionary>)

public:
	CodeEdit();
	~CodeEdit();

	virtual CursorShape get_cursor_shape(const Point2 &in_pos_arg = Point2i()) const override;
	virtual void gui_input(const Ref<InputEvent> &in_gui_input) override;

	// Completion.
	void set_code_completion_enabled(bool in_enable) { code_completion_enabled = in_enable; }
	[[nodiscard]] bool is_code_completion_enabled() const { return code_completion_enabled; }
	void set_code_completion_prefixes(const TypedArray<String> &in_prefixes);
	[[nodiscard]] TypedArray<String> get_code_completion_prefixes() const;

	// The whole text, with U+FFFF where the caret is.
	[[nodiscard]] String get_text_for_code_completion() const { return get_text_with_cursor_char(get_caret_line(), get_caret_column()); }
	void request_code_completion(bool in_force = false);
	void add_code_completion_option(CodeCompletionKind in_type_arg, const String &in_display_text, const String &in_insert_text, const Color &in_text_color = Color(1, 1, 1), const Ref<Resource> &in_icon = Ref<Resource>(), const Variant &in_value = Variant(), int in_location = LOCATION_OTHER);
	void update_code_completion_options(bool in_forced = false);
	void confirm_code_completion(bool in_replace_arg = false);
	void cancel_code_completion();

	[[nodiscard]] TypedArray<Dictionary> get_code_completion_options() const;
	[[nodiscard]] Dictionary get_code_completion_option(int in_index) const;
	[[nodiscard]] int get_code_completion_selected_index() const { return code_completion_active ? code_completion_current_selected : -1; }
	void set_code_completion_selected_index(int in_index);
	[[nodiscard]] Rect2i get_code_completion_rect() const { return code_completion_rect; }

	// Code hint.
	void set_code_hint(const String &in_hint);
	void set_code_hint_draw_below(bool in_below);

	// Symbol lookup and tooltip.
	void set_symbol_lookup_on_click_enabled(bool in_enabled);
	[[nodiscard]] bool is_symbol_lookup_on_click_enabled() const { return symbol_lookup_on_click_enabled; }
	void set_symbol_lookup_word_as_valid(bool in_valid);
	[[nodiscard]] String get_lookup_word(int in_line, int in_column) const;
	// The whole text, with U+FFFF at the given place or under the pointer.
	[[nodiscard]] String get_text_with_cursor_char(int in_line, int in_column) const;
	[[nodiscard]] String get_text_for_symbol_lookup() const;
	void set_symbol_tooltip_on_hover_enabled(bool in_enabled);
	[[nodiscard]] bool is_symbol_tooltip_on_hover_enabled() const { return symbol_tooltip_on_hover_enabled; }

	// Indentation.
	void set_indent_size(const int in_size_arg);
	[[nodiscard]] int get_indent_size() const { return indent_size; }
	void set_indent_using_spaces(const bool in_use_spaces);
	[[nodiscard]] bool is_indent_using_spaces() const { return indent_using_spaces; }
	void set_auto_indent_enabled(bool in_enabled) { auto_indent = in_enabled; }
	[[nodiscard]] bool is_auto_indent_enabled() const { return auto_indent; }
	void set_auto_indent_prefixes(const TypedArray<String> &in_prefixes);
	[[nodiscard]] TypedArray<String> get_auto_indent_prefixes() const;

	void do_indent();
	void indent_lines();
	void unindent_lines();
	void convert_indent(int in_from_line = -1, int in_to_line = -1);

	// Brace pairs.
	void set_auto_brace_completion_enabled(bool in_enabled) { auto_brace_completion_enabled = in_enabled; }
	[[nodiscard]] bool is_auto_brace_completion_enabled() const { return auto_brace_completion_enabled; }
	void set_highlight_matching_braces_enabled(bool in_enabled) {
		highlight_matching_braces_enabled = in_enabled;
		queue_redraw();
	}
	[[nodiscard]] bool is_highlight_matching_braces_enabled() const { return highlight_matching_braces_enabled; }

	void add_auto_brace_completion_pair(const String &in_open_key, const String &in_close_key);
	void set_auto_brace_completion_pairs(const Dictionary &in_auto_brace_completion_pairs);
	[[nodiscard]] Dictionary get_auto_brace_completion_pairs() const;
	[[nodiscard]] bool has_auto_brace_completion_open_key(const String &in_open_key) const { return _find_brace_pair_by_open_key(in_open_key) != -1; }
	[[nodiscard]] bool has_auto_brace_completion_close_key(const String &in_close_key) const;
	[[nodiscard]] String get_auto_brace_completion_close_key(const String &in_open_key) const;

	// Main gutter: what it draws, then the marks on each line.
	void set_draw_breakpoints_gutter(bool in_draw);
	[[nodiscard]] bool is_drawing_breakpoints_gutter() const { return draw_breakpoints; }
	void set_draw_bookmarks_gutter(bool in_draw);
	[[nodiscard]] bool is_drawing_bookmarks_gutter() const { return draw_bookmarks; }
	void set_draw_executing_lines_gutter(bool in_draw);
	[[nodiscard]] bool is_drawing_executing_lines_gutter() const { return draw_executing_lines; }

	void set_line_as_breakpoint(int in_line, bool in_breakpointed);
	[[nodiscard]] bool is_line_breakpointed(int in_line) const { return _has_main_gutter_mark(in_line, MAIN_GUTTER_BREAKPOINT); }
	[[nodiscard]] PackedInt32Array get_breakpointed_lines() const { return _get_lines_with_mark(MAIN_GUTTER_BREAKPOINT); }
	void clear_breakpointed_lines();

	void set_line_as_bookmarked(int in_line, bool in_bookmarked);
	[[nodiscard]] bool is_line_bookmarked(int in_line) const { return _has_main_gutter_mark(in_line, MAIN_GUTTER_BOOKMARK); }
	[[nodiscard]] PackedInt32Array get_bookmarked_lines() const { return _get_lines_with_mark(MAIN_GUTTER_BOOKMARK); }
	void clear_bookmarked_lines() { _clear_main_gutter_marks(MAIN_GUTTER_BOOKMARK); }

	void set_line_as_executing(int in_line, bool in_executing);
	[[nodiscard]] bool is_line_executing(int in_line) const { return _has_main_gutter_mark(in_line, MAIN_GUTTER_EXECUTING); }
	[[nodiscard]] PackedInt32Array get_executing_lines() const { return _get_lines_with_mark(MAIN_GUTTER_EXECUTING); }
	void clear_executing_lines() { _clear_main_gutter_marks(MAIN_GUTTER_EXECUTING); }

	// Line numbers.
	void set_draw_line_numbers(bool in_draw) { set_gutter_draw(line_number_gutter, in_draw); }
	[[nodiscard]] bool is_draw_line_numbers_enabled() const { return is_gutter_drawn(line_number_gutter); }
	void set_line_numbers_zero_padded(bool in_zero_padded);
	[[nodiscard]] bool is_line_numbers_zero_padded() const { return line_number_padding == "0"; }
	void set_line_numbers_min_digits(int in_count);
	[[nodiscard]] int get_line_numbers_min_digits() const { return line_numbers_min_digits; }

	// Folding and code regions.
	void set_draw_fold_gutter(bool in_draw);
	[[nodiscard]] bool is_drawing_fold_gutter() const { return is_gutter_drawn(fold_gutter); }
	void set_line_folding_enabled(bool in_enabled);
	[[nodiscard]] bool is_line_folding_enabled() const { return line_folding_enabled; }

	[[nodiscard]] bool can_fold_line(int in_line) const;
	[[nodiscard]] bool is_line_folded(int in_line) const;
	[[nodiscard]] int get_folded_line_header(int in_line) const;
	[[nodiscard]] PackedInt32Array get_folded_lines() const;
	[[nodiscard]] TypedArray<int> get_folded_lines_bind() const;
	void fold_line(int in_line);
	void unfold_line(int in_line);
	void toggle_foldable_line(int in_line);
	void toggle_foldable_lines_at_carets();
	void fold_all_lines();
	void unfold_all_lines();

	void create_code_region();
	void set_code_region_tags(const String &in_start = "region", const String &in_end_arg = "endregion");
	[[nodiscard]] String get_code_region_start_tag() const { return code_region_start_tag; }
	[[nodiscard]] String get_code_region_end_tag() const { return code_region_end_tag; }
	[[nodiscard]] bool is_line_code_region_start(int in_line) const;
	[[nodiscard]] bool is_line_code_region_end(int in_line) const;

	// Delimiters. Strings and comments share one list, told apart by type.
	void add_string_delimiter(const String &in_start_key, const String &in_end_key, bool in_line_only = false) { _add_delimiter(in_start_key, in_end_key, in_line_only, TYPE_STRING); }
	void add_comment_delimiter(const String &in_start_key, const String &in_end_key, bool in_line_only = false) { _add_delimiter(in_start_key, in_end_key, in_line_only, TYPE_COMMENT); }
	void remove_string_delimiter(const String &in_start_key) { _remove_delimiter(in_start_key, TYPE_STRING); }
	void remove_comment_delimiter(const String &in_start_key) { _remove_delimiter(in_start_key, TYPE_COMMENT); }
	[[nodiscard]] bool has_string_delimiter(const String &in_start_key) const { return _has_delimiter(in_start_key, TYPE_STRING); }
	[[nodiscard]] bool has_comment_delimiter(const String &in_start_key) const { return _has_delimiter(in_start_key, TYPE_COMMENT); }
	void set_string_delimiters(const TypedArray<String> &in_string_delimiters) { _set_delimiters(in_string_delimiters, TYPE_STRING); }
	void set_comment_delimiters(const TypedArray<String> &in_comment_delimiters) { _set_delimiters(in_comment_delimiters, TYPE_COMMENT); }
	void clear_string_delimiters() { _clear_delimiters(TYPE_STRING); }
	void clear_comment_delimiters() { _clear_delimiters(TYPE_COMMENT); }
	[[nodiscard]] TypedArray<String> get_string_delimiters() const { return _get_delimiters(TYPE_STRING); }
	[[nodiscard]] TypedArray<String> get_comment_delimiters() const { return _get_delimiters(TYPE_COMMENT); }
	[[nodiscard]] int is_in_string(int in_line, int in_column = -1) const { return _is_in_delimiter(in_line, in_column, TYPE_STRING); }
	[[nodiscard]] int is_in_comment(int in_line, int in_column = -1) const { return _is_in_delimiter(in_line, in_column, TYPE_COMMENT); }

	[[nodiscard]] String get_delimiter_start_key(int in_delimiter_idx) const;
	[[nodiscard]] String get_delimiter_end_key(int in_delimiter_idx) const;
	// Column and line, with -1 for what is not found.
	[[nodiscard]] Point2 get_delimiter_start_position(int in_line, int in_column) const;
	[[nodiscard]] Point2 get_delimiter_end_position(int in_line, int in_column) const;

	void set_line_length_guidelines(TypedArray<int> in_guideline_columns);
	[[nodiscard]] TypedArray<int> get_line_length_guidelines() const { return line_length_guideline_columns; }

	// Editing whole lines. Each acts on the lines of every caret, as one undo step.
	void duplicate_lines();
	void duplicate_selection();
	void delete_lines();
	void join_lines(const String &in_line_ending = " ");
	void move_lines_up();
	void move_lines_down();
};

DECLARE_VARIANT_ENUM(CodeEdit::CodeCompletionKind);
DECLARE_VARIANT_ENUM(CodeEdit::CodeCompletionLocation);
