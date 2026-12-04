/**************************************************************************/
/*  text_edit.h                                                           */

#pragma once

#include "scene/resources/syntax_highlighter.h"
#include "scene/resources/text_paragraph.h"
#include "scene/stage/timer.h"
#include "scene/ui/alt_code_entry.h"
#include "scene/ui/control.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/scroll_bar.h"

#include <functional>

class TextEdit : public Control {
	ORBLIT_CLASS(TextEdit, Control);

public:
	/* Edit Actions. */
	enum EditAction {
		ACTION_NONE,
		ACTION_TYPING,
		ACTION_BACKSPACE,
		ACTION_DELETE,
	};

	/* Caret. */
	enum CaretType {
		CARET_TYPE_LINE,
		CARET_TYPE_BLOCK
	};

	/* Selection */
	enum SelectionMode {
		SELECTION_MODE_NONE,
		SELECTION_MODE_SHIFT,
		SELECTION_MODE_POINTER,
		SELECTION_MODE_WORD,
		SELECTION_MODE_LINE
	};

	/* Line Wrapping.*/
	enum LineWrappingMode {
		LINE_WRAPPING_NONE,
		LINE_WRAPPING_BOUNDARY
	};

	/* Gutters. */
	enum GutterType {
		GUTTER_TYPE_STRING,
		GUTTER_TYPE_ICON,
		GUTTER_TYPE_CUSTOM
	};

	/* Context Menu. */
	enum MenuItems {
		MENU_CUT,
		MENU_COPY,
		MENU_PASTE,
		MENU_CLEAR,
		MENU_SELECT_ALL,
		MENU_UNDO,
		MENU_REDO,
		MENU_SUBMENU_TEXT_DIR,
		MENU_DIR_INHERITED,
		MENU_DIR_AUTO,
		MENU_DIR_LTR,
		MENU_DIR_RTL,
		MENU_DISPLAY_UCC,
		MENU_SUBMENU_INSERT_UCC,
		MENU_INSERT_LRM,
		MENU_INSERT_RLM,
		MENU_INSERT_LRE,
		MENU_INSERT_RLE,
		MENU_INSERT_LRO,
		MENU_INSERT_RLO,
		MENU_INSERT_PDF,
		MENU_INSERT_ALM,
		MENU_INSERT_LRI,
		MENU_INSERT_RLI,
		MENU_INSERT_FSI,
		MENU_INSERT_PDI,
		MENU_INSERT_ZWJ,
		MENU_INSERT_ZWNJ,
		MENU_INSERT_WJ,
		MENU_INSERT_SHY,
		MENU_EMOJI_AND_SYMBOL,
		MENU_MAX

	};

	/* Search. */
	enum SearchFlags {
		SEARCH_MATCH_CASE = 1,
		SEARCH_WHOLE_WORDS = 2,
		SEARCH_BACKWARDS = 4
	};

private:
	struct GutterInfo {
		GutterType type = GutterType::GUTTER_TYPE_STRING;
		String name = "";
		int width = 24;
		bool draw = true;
		bool clickable = false;
		bool overwritable = false;

		Callable custom_draw_callback;
	};

	class Text {
	public:
		struct Gutter {
			Variant metadata;
			bool clickable = false;

			Ref<Texture2D> icon;
			String text = "";
			Color color = Color(1, 1, 1);
		};

		struct Line {
			String data;
			Array bidi_override;
			Ref<TextParagraph> data_buf;
			Vector<RID> accessibility_text_root_element;

			String ime_data;
			Array ime_bidi_override;

			LocalVector<Gutter> gutters;
			Color background_color = Color(0, 0, 0, 0);
			bool hidden = false;

			// Cached values.
			int line_count = 0;
			int height = 0;
			int width = 0;
			mutable float indent_ofs = -1.0;

			Line() {
				data_buf.instantiate();
			}
		};

	private:
		bool is_dirty = false;

		float _measure_indent_offset(const Line &in_line, bool in_rtl) const;

		LocalVector<Line> text;
		Ref<Font> font;
		int font_size = -1;
		int font_height = 0;

		String language;
		TextSystem::Direction direction = TextSystem::DIRECTION_AUTO;
		BitField<TextSystem::LineBreakFlag> brk_flags = TextSystem::BREAK_MANDATORY;
		bool draw_control_chars = false;
		String custom_word_separators;
		bool use_default_word_separators = true;
		bool use_custom_word_separators = false;
		Callable inline_object_parser;

		mutable bool max_line_width_dirty = true;
		mutable bool max_line_height_dirty = true;
		mutable int max_line_width = 0;
		mutable int max_line_height = 0;
		mutable int total_visible_line_count = 0;
		int width = -1;

		int tab_size = 4;
		int gutter_count = 0;
		bool indent_wrapped_lines = false;

	public:
		void set_tab_size(int in_tab_size);
		int get_tab_size() const;
		void set_indent_wrapped_lines(bool in_enabled);
		bool is_indent_wrapped_lines() const;

		void set_font(const Ref<Font> &in_font);
		void set_font_size(int in_font_size);
		void set_direction_and_language(TextSystem::Direction in_direction, const String &in_language);
		void set_draw_control_chars(bool in_enabled);
		void set_inline_object_parser(const Callable &in_parser);

		int get_line_height() const;
		int get_line_width(int in_line, int in_wrap_index = -1) const;
		int get_max_width() const;
		int get_total_visible_line_count() const;

		void set_use_default_word_separators(bool in_enabled);
		bool is_default_word_separators_enabled() const;

		void set_use_custom_word_separators(bool in_enabled);
		bool is_custom_word_separators_enabled() const;

		void set_custom_word_separators(const String &in_separators);
		String get_enabled_word_separators() const;
		String get_custom_word_separators() const;
		String get_default_word_separators() const;

		void set_width(float in_width_arg);
		float get_width() const;
		void set_brk_flags(BitField<TextSystem::LineBreakFlag> in_flags_arg);
		BitField<TextSystem::LineBreakFlag> get_brk_flags() const;
		int get_line_wrap_amount(int in_line) const;

		const Vector<RID> get_accessibility_elements(int in_line) const;
		void update_accessibility(int in_line, RID in_root);
		void clear_accessibility() {
			for (Line &line : text) {
				line.accessibility_text_root_element.clear();
			}
		}

		Vector<Vector2i> get_line_wrap_ranges(int in_line) const;
		const Ref<TextParagraph> get_line_data(int in_line) const;
		float get_indent_offset(int in_line, bool in_rtl) const;

		void set(int in_line, const String &in_text, const Array &in_bidi_override);
		void set_ime(int in_line, const String &in_text, const Array &in_bidi_override);
		void set_hidden(int in_line, bool in_hidden);
		bool is_hidden(int in_line) const;
		void insert(int in_at, const Vector<String> &in_text, const Vector<Array> &in_bidi_override);
		void remove_range(int in_from_line, int in_to_line);
		int size() const { return text.size(); }
		void clear();
		void swap_additional_data(int in_from_line, int in_to_line);

		void invalidate_cache(int in_line, bool in_text_changed = false);
		void invalidate_font();
		void invalidate_all();
		void invalidate_all_lines();

		_FORCE_INLINE_ const String &operator[](int in_line) const {
			static const String empty;
			RETURN_VALUE_IF_BAD_INDEX(in_line, (int)text.size(), empty);
			return text[in_line].data;
		}
		_FORCE_INLINE_ const String &get_text_with_ime(int in_line) const;

		/* Gutters. */
		void add_gutter(int in_at);
		void remove_gutter(int in_gutter);

		void set_line_gutter_metadata(int in_line, int in_gutter, const Variant &in_metadata) { text[in_line].gutters[in_gutter].metadata = in_metadata; }
		const Variant &get_line_gutter_metadata(int in_line, int in_gutter) const { return text[in_line].gutters[in_gutter].metadata; }

		void set_line_gutter_text(int in_line, int in_gutter, const String &in_text) { text[in_line].gutters[in_gutter].text = in_text; }
		const String &get_line_gutter_text(int in_line, int in_gutter) const { return text[in_line].gutters[in_gutter].text; }

		void set_line_gutter_icon(int in_line, int in_gutter, const Ref<Texture2D> &in_icon) { text[in_line].gutters[in_gutter].icon = in_icon; }
		const Ref<Texture2D> &get_line_gutter_icon(int in_line, int in_gutter) const { return text[in_line].gutters[in_gutter].icon; }

		void set_line_gutter_item_color(int in_line, int in_gutter, const Color &in_color) { text[in_line].gutters[in_gutter].color = in_color; }
		const Color &get_line_gutter_item_color(int in_line, int in_gutter) const { return text[in_line].gutters[in_gutter].color; }

		void set_line_gutter_clickable(int in_line, int in_gutter, bool in_clickable) { text[in_line].gutters[in_gutter].clickable = in_clickable; }
		bool is_line_gutter_clickable(int in_line, int in_gutter) const { return text[in_line].gutters[in_gutter].clickable; }

		/* Line style. */
		void set_line_background_color(int in_line, const Color &in_color) { text[in_line].background_color = in_color; }
		const Color get_line_background_color(int in_line) const { return text[in_line].background_color; }

	private:
		void _refresh_all_lines(bool in_text_changed);
		void _free_accessibility_elements(Line &out_line);
		void _configure_paragraph(Line &out_line);
		Vector2 _get_inline_object_size(float in_width_ratio) const;
		Array _find_inline_objects(const String &in_text) const;
		void _shape_text(Line &out_line);
		void _apply_bidi_override(Line &out_line);
		void _refresh_shaped_fonts(Line &out_line);
		void _resize_inline_objects(Line &out_line);
		void _update_row_count(Line &out_line);
		void _update_height(Line &out_line);
		void _update_width(int in_line, Line &out_line);
	};

	/* Text */
	Text text;
	RID text_ci;
	bool setting_text = false;

	AltCodeEntry alt_code_entry;

	bool tab_input_mode = true;

	// Text properties.
	String ime_text = "";
	Point2 ime_selection;

	// Underline effects.
	struct Underline {
		Color color;
		int start_line;
		int start_column;
		int end_line;
		int end_column;

		bool contains_line(int in_line) const {
			return start_line <= in_line && in_line <= end_line;
		}
	};
	LocalVector<Underline> underlines;
	void _cut_line_from_underline(Underline &out_ul, int in_line);

	// Placeholder
	String placeholder_text = "";
	Array placeholder_bidi_override;
	Ref<TextParagraph> placeholder_data_buf;
	int placeholder_line_height = -1;
	int placeholder_max_width = -1;

	Vector<String> placeholder_wrapped_rows;

	void _update_placeholder();
	bool _using_placeholder() const;

	/* Initialize to opposite first, so we get past the early-out in set_editable. */
	bool editable = false;

	TextDirection text_direction = TEXT_DIRECTION_AUTO;
	TextDirection input_direction = TEXT_DIRECTION_LTR;

	String language = "";

	TextSystem::StructuredTextParser st_parser = TextSystem::STRUCTURED_TEXT_DEFAULT;
	Array st_args;

	void _clear();
	void _update_caches(bool in_invalidate_all = false);

	void _close_ime_window();
	void _update_ime_window_position();
	void _update_ime_text();
	void _show_alt_code_preview();
	void _clear_alt_code_preview();

	// User control.
	bool overtype_mode = false;
	bool context_menu_enabled = true;
	bool emoji_menu_enabled = true;
	bool backspace_deletes_composite_character_enabled = false;
	bool shortcut_keys_enabled = true;
	bool virtual_keyboard_enabled = true;
	bool virtual_keyboard_show_on_focus = true;
	bool middle_mouse_paste_enabled = true;
	bool empty_selection_clipboard_enabled = true;

	// Overridable actions.
	static inline String cut_copy_line = "";

	// Context menu.
	PopupMenu *menu = nullptr;
	PopupMenu *menu_dir = nullptr;
	PopupMenu *menu_ctl = nullptr;

	Callable inline_object_drawer;
	Callable inline_object_click_handler;

	Key _get_menu_action_accelerator(const String &in_action_arg);
	void _generate_context_menu();
	void _update_context_menu();
	void _fill_text_direction_menu();
	void _fill_control_character_menu();
	void _fill_main_menu();
	void _set_menu_item_shortcut(int in_id, const char *in_action);
	void _update_text_direction_checks();

	/* Versioning */
	struct Caret;
	struct TextOperation {
		enum Type {
			TYPE_NONE,
			TYPE_INSERT,
			TYPE_REMOVE
		};
		LocalVector<Caret> start_carets;
		LocalVector<Caret> end_carets;

		Type type = TYPE_NONE;
		int from_line = 0;
		int from_column = 0;
		int to_line = 0;
		int to_column = 0;
		String text;
		uint32_t prev_version = 0;
		uint32_t version = 0;
		bool chain_forward = false;
		bool chain_backward = false;
	};

	bool undo_enabled = true;
	int undo_stack_max_size = 50;

	EditAction current_action = EditAction::ACTION_NONE;
	bool pending_action_end = false;
	bool in_action = false;

	int complex_operation_count = 0;
	bool next_operation_is_complex = false;

	TextOperation current_op;
	List<TextOperation> undo_stack;
	List<TextOperation>::Element *undo_stack_pos = nullptr;

	Timer *idle_detect = nullptr;

	uint32_t version = 0;
	uint32_t saved_version = 0;

	void _push_current_op();
	void _do_text_op(const TextOperation &in_op, bool in_reverse);
	void _clear_redo();
	void _record_edit(TextOperation in_entry);
	void _close_pending_edit();
	bool _has_entry_to_undo() const;
	void _apply_entry_backward();
	void _apply_entry_forward();
	bool _carets_differ_from(const LocalVector<Caret> &in_carets) const;
	void _finish_history_step(bool in_carets_moved);

	/* Search */
	String search_text = "";
	uint32_t search_flags = 0;

	int _find_in_line(const String &in_line, const String &in_key, uint32_t in_search_flags, int in_from_column) const;
	int _get_column_pos_of_word(const String &in_key, const String &in_search, uint32_t in_search_flags, int in_from_column) const;
	Vector2i _get_word_range_at_caret(int in_caret) const;
	Point2i _find_next_occurrence(int in_caret, const String &in_text) const;
	void _add_selection_at_occurrence(int in_caret, const Point2i &in_occurrence);

	float _get_scrolled_rows(float in_y, float in_row_height) const;
	Point2i _get_row_at_offset(int in_from_line, float in_rows) const;
	Point2i _find_position_in_row(int in_line, int in_wrap_index, int in_x, bool in_clamp_column) const;
	int _get_minimap_first_line() const;

	void _cut_underlines_at_line(int in_line);
	void _swap_carets_between_lines(int in_first_line, int in_second_line);
	void _swap_underlines_between_lines(int in_first_line, int in_second_line);
	void _refresh_caret_offsets_on_line(int in_line);
	void _move_carets_off_line(int in_line, bool in_move_down);

	void _drop_text(const String &in_text);
	void _configure_placeholder_paragraph();
	void _measure_placeholder(const String &in_text);
	bool _is_text_empty() const;

	void _remove_all_text();
	void _clear_as_undoable_edit();
	void _clear_and_forget_history();
	String _get_selection_text(int in_caret) const;
	Vector<String> _get_words_touching_caret(int in_caret) const;
	void _replace_selection_with_text(int in_caret, const String &in_text);
	void _remove_selected_text(int in_caret);
	void _erase_overtyped_character(int in_caret);
	void _erase_before_caret(int in_caret);
	Vector<Point2i> _get_clipboard_line_ranges(int in_caret) const;
	String _get_text_of_line_ranges(const Vector<Point2i> &in_ranges) const;
	bool _is_whole_line_paste(const String &in_clipboard) const;

	/* Tooltip. */
	Callable tooltip_callback;

	/* Mouse */
	struct LineDrawingCache {
		int y_offset = 0;
		Vector<int> first_visible_chars;
		Vector<int> last_visible_chars;
	};

	HashMap<int, LineDrawingCache> line_drawing_cache;

	int _get_char_pos_for_line(int in_px, int in_line, int in_wrap_index = 0) const;

	/* Caret. */
	struct Selection {
		bool active = false;

		int origin_line = 0;
		int origin_column = 0;
		int origin_last_fit_x = 0;
		int word_begin_column = 0;
		int word_end_column = 0;
	};

	struct Caret {
		Selection selection;

		Point2 draw_pos;
		bool visible = false;
		int last_fit_x = 0;
		int line = 0;
		int column = 0;
	};

	// LocalVector containing all the carets, index '0' is the "main caret" and should never be removed.
	LocalVector<Caret> carets;

	bool setting_caret_line = false;
	bool caret_pos_dirty = false;
	void _set_caret_pos_dirty(bool in_dirty);

	int multicaret_edit_count = 0;
	bool multicaret_edit_merge_queued = false;
	HashSet<int> multicaret_edit_ignore_carets;

	CaretType caret_type = CaretType::CARET_TYPE_LINE;

	bool draw_caret = true;
	bool draw_caret_when_editable_disabled = false;

	bool caret_blink_enabled = false;
	Timer *caret_blink_timer = nullptr;

	bool move_caret_on_right_click = true;

	bool caret_mid_grapheme_enabled = false;

	bool multi_carets_enabled = true;

	bool drag_action = false;
	bool drag_caret_force_displayed = false;

	void _caret_changed(int in_caret = -1);
	void _emit_caret_changed();

	void _show_virtual_keyboard();
	void _toggle_draw_caret();

	int _get_column_x_offset_for_line(int in_char, int in_line, int in_column) const;
	bool _is_line_col_in_range(int in_line, int in_column, int in_from_line, int in_from_column, int in_to_line, int in_to_column, bool in_include_edges = true) const;

	// The position of a caret and its selection origin as (line, column), and the wrapped row each is on.
	struct CaretStance {
		Vector2i caret;
		Vector2i origin;
		int caret_wrap = 0;
		int origin_wrap = -1;
		bool selected = false;
	};

	// The part of the text whose carets are moved to one position, and where they go.
	struct CollapseArea {
		Vector2i start;
		Vector2i end;
		Vector2i destination;
		bool inclusive = true;
	};

	CaretStance _get_caret_stance(int in_caret) const;
	bool _can_add_caret_beside(const CaretStance &in_stance, bool in_below) const;
	Vector2i _get_row_above(int in_line, int in_wrap) const;
	Vector2i _get_row_below(int in_line, int in_wrap) const;
	int _add_caret_beside(int in_source, const CaretStance &in_stance, bool in_below);
	void _copy_last_fit(int in_from_caret, int in_to_caret);
	void _restore_selection_beside(int in_source, int in_added);
	bool _would_merge_with_main_caret(int in_caret) const;
	void _make_main_caret(int in_caret);

	bool _collapse_caret(int in_caret, const CollapseArea &in_area);
	bool _is_in_collapse_area(int in_line, int in_column, const CollapseArea &in_area) const;
	bool _is_caret_at(int in_caret, const Vector2i &in_position) const;
	void _place_caret(int in_caret, const Vector2i &in_position);
	void _ignore_caret_while_editing(int in_caret);

	Vector2i _get_selection_start(int in_caret) const;
	Vector2i _get_selection_end(int in_caret) const;
	bool _carets_overlap(int in_first, int in_second) const;
	void _absorb_caret(int in_survivor, int in_absorbed);
	void _join_selections(int in_survivor, int in_absorbed);

	void _offset_carets_after(int in_old_line, int in_old_column, int in_new_line, int in_new_column, bool in_include_selection_begin = true, bool in_include_selection_end = true);
	void _offset_underlines_after(int in_old_line, int in_old_column, int in_new_line, int in_new_column);

	void _cancel_drag_and_drop_text();

	/* Selection. */
	SelectionMode selecting_mode = SelectionMode::SELECTION_MODE_NONE;

	bool selecting_enabled = true;
	bool deselect_on_focus_loss_enabled = true;
	bool drag_and_drop_selection_enabled = true;

	bool use_selected_font_color = false;

	bool selection_drag_attempt = false;
	bool dragging_selection = false;
	int drag_and_drop_origin_caret_index = -1;
	int drag_caret_index = -1;

	Timer *click_select_held = nullptr;
	uint64_t last_dblclk = 0;
	Vector2 last_dblclk_pos;

	bool touch_dragging_starting = false;
	bool touch_dragging_in_progress = false;
	bool touch_dragging_deaccel = false;
	Vector2 drag_accum;
	Vector2 drag_from;
	Vector2 drag_speed;
	Vector2 last_drag_accum;
	double time_since_motion = 0.0;
	bool pan_gesture_performed = false;

	enum SelectionHandleDragType {
		SELECTION_HANDLE_NONE,
		SELECTION_HANDLE_START,
		SELECTION_HANDLE_END,
	};

	SelectionHandleDragType selection_handle_drag_type = SELECTION_HANDLE_NONE;
	float selection_handle_radius;
	int dragging_caret_index = -1;
	Vector2 selection_handle_drag_offset;
	bool show_selection_handle = false;
	bool selection_handle_enabled = true;
	Vector<Point2i> _get_selection_handles_pos(int in_cursor) const;
	bool _is_first_column(int in_line, int in_column) const;
	void _draw_selection_handle(Vector2 in_pos_arg) const;

	void _cancel_inertial_scroll();

	void _on_drag_or_mouse_motion_event(Vector2i in_event_position, bool in_is_left_click_or_drag);

	/* Input handlers. Those that return a bool return true when gui_input must stop there. */
	struct ScrollValues {
		double horizontal;
		double vertical;
	};

	ScrollValues _get_scroll_values() const;
	bool _has_scrolled_since(const ScrollValues &in_before) const;
	static bool _is_inline_info_valid(const Variant &in_info);
	static Vector<float> _get_tab_stops(const Ref<Font> &in_font, int in_font_size, int in_tab_size);

	Vector2i _to_layout_position(Vector2i in_position) const;
	int _get_text_begin_x() const;
	void _refresh_hovered_gutter(const Vector2i &in_position);
	void _store_selection_in_primary_clipboard();
	void _end_selection_drag();
	void _begin_word_selection();
	void _popup_context_menu(const Vector2 &in_local_position);
	void _on_context_menu_key();
	void _click_inline_object_at(const Point2i &in_click, int in_click_x);

	bool _on_pointer_event(const Ref<InputEvent> &in_event);
	bool _on_mouse_button_event(const Ref<InputEventMouseButton> &in_button);
	bool _on_button_press(const Ref<InputEventMouseButton> &in_button, const Vector2i &in_position);
	bool _on_button_release(const Ref<InputEventMouseButton> &in_button);
	void _scroll_by_wheel(int in_direction, real_t in_lines);
	void _scroll_horizontally_by(double in_amount);
	void _on_wheel(const Ref<InputEventMouseButton> &in_button, int in_direction);
	void _on_horizontal_wheel(const Ref<InputEventMouseButton> &in_button, int in_direction);
	bool _follows_double_click(const Ref<InputEventMouseButton> &in_button) const;
	bool _on_left_press(const Ref<InputEventMouseButton> &in_button, const Vector2i &in_position);
	bool _on_single_click(const Ref<InputEventMouseButton> &in_button, const Point2i &in_click);
	int _toggle_caret_at_click(const Point2i &in_click, int in_hit_caret);
	void _begin_drag_and_drop_attempt(int in_hit_caret);
	void _move_caret_for_click(int in_caret, const Point2i &in_click, const Point2i &in_previous, bool in_extend_selection);
	void _collapse_selection_to_click_position();
	void _on_middle_press();
	void _on_right_press(const Vector2i &in_position);
	void _move_caret_to_right_click(const Point2i &in_click);
	void _show_drop_caret();

	bool _on_screen_touch_event(const Ref<InputEventScreenTouch> &in_touch);
	int _get_touched_handle(const Vector<Point2i> &in_handles, const Vector2 &in_touch_position) const;
	bool _grab_selection_handle(const Ref<InputEventScreenTouch> &in_touch);
	bool _on_touch_press();
	void _begin_touch_drag();
	bool _is_tap(const Ref<InputEventScreenTouch> &in_touch) const;
	bool _on_tap(const Ref<InputEventScreenTouch> &in_touch);
	bool _tap_on_minimap(const Ref<InputEventScreenTouch> &in_touch);
	void _move_caret_to_tap(const Point2i &in_click);
	void _on_touch_release(bool in_canceled);
	bool _on_screen_drag_event(const Ref<InputEventScreenDrag> &in_drag);
	void _drag_selection_handle(const Vector2 &in_position);
	void _scroll_by_touch_drag(const Vector2 &in_relative_motion);
	void _on_pan_gesture_event(const Ref<InputEventPanGesture> &in_pan);

	void _on_key_event(const Ref<InputEventKey> &in_key);
	bool _run_shortcut(const Ref<InputEventKey> &in_key);
	bool _run_newline_shortcut(const Ref<InputEventKey> &in_key);
	bool _run_scroll_shortcut(const Ref<InputEventKey> &in_key);
	bool _run_editing_shortcut(const Ref<InputEventKey> &in_key);
	bool _run_misc_shortcut(const Ref<InputEventKey> &in_key);
	bool _handle_caret_and_text_key(const Ref<InputEventKey> &in_key);
	bool _handle_tab_key(const Ref<InputEventKey> &in_key);
	bool _type_character(const Ref<InputEventKey> &in_key);

	void _selection_changed(int in_caret = -1);
	void _click_selection_held();

	void _selection_mode_update();
	void _set_anchor_range(int in_caret, int in_begin_column, int in_end_column);
	bool _is_pointer_after_anchor(int in_caret, int in_line, int in_column) const;
	int _get_fixed_anchor_column(int in_caret, int in_line, int in_column) const;
	Vector2i _get_pointed_word(int in_line, int in_column, bool in_initial) const;
	void _copy_selection_to_primary_clipboard();

	void _update_selection_mode_pointer(bool in_initial = false);
	void _update_selection_mode_word(bool in_initial = false);
	void _update_selection_mode_line(bool in_initial = false);

	void _pre_shift_selection(int in_caret);

	bool _selection_contains(int in_caret, int in_line, int in_column, bool in_include_edges = true, bool in_only_selections = true) const;

	/* Line wrapping. */
	LineWrappingMode line_wrapping_mode = LineWrappingMode::LINE_WRAPPING_NONE;
	TextSystem::AutowrapMode autowrap_mode = TextSystem::AUTOWRAP_WORD_SMART;

	int wrap_at_column = 0;

	void _update_wrap_at_column(bool in_force = false);

	/* Viewport. */
	HScrollBar *h_scroll = nullptr;
	VScrollBar *v_scroll = nullptr;

	Vector2i content_size_cache;
	bool fit_content_height = false;
	bool fit_content_width = false;
	bool scroll_past_end_of_file_enabled = false;

	// Smooth scrolling.
	bool smooth_scroll_enabled = false;
	float target_v_scroll = 0.0;
	float v_scroll_speed = 80.0;

	// Scrolling.
	int first_visible_line = 0;
	int first_visible_line_wrap_ofs = 0;
	int first_visible_col = 0;

	bool scrolling = false;
	bool updating_scrolls = false;

	void _update_scrollbars();
	int _get_control_height() const;

	void _stop_scrolling();
	void _stop_scrolling_if_reversed(real_t in_direction);
	void _move_to_scroll_target(bool in_animate);
	void _pull_carets_up_into_view();
	void _pull_carets_down_into_view();
	int _get_text_area_width() const;
	void _place_scrollbars(const Size2 &in_size, const Ref<StyleBox> &in_style);
	void _show_v_scroll(int in_total_rows, int in_visible_rows);
	void _hide_v_scroll();
	void _show_h_scroll(int in_total_width, int in_visible_width);
	void _hide_h_scroll();
	String _get_tooltip_from_callback(const String &in_word) const;
	int _get_row_count_of_line(int in_line) const;
	Point2i _walk_rows_down(int in_line_from, int in_wrap_index_from, int in_rows) const;
	Point2i _walk_rows_up(int in_line_from, int in_wrap_index_from, int in_rows) const;
	void _apply_wrap_width();
	int _get_minimap_right_edge() const;
	bool _is_over_inline_object(const Point2 &in_pos, int in_text_start) const;
	void _scroll_moved(double in_to_val);
	void _update_first_visible_from_scroll();

	double _get_visible_lines_offset() const;
	double _get_v_scroll_offset() const;

	void _scroll_up(real_t in_delta, bool in_animate);
	void _scroll_down(real_t in_delta, bool in_animate);

	void _scroll_lines_up();
	void _scroll_lines_down();

	// The horizontal range that a caret takes, and which of its ends must stay in view first.
	struct CaretExtent {
		int start;
		int end;
		bool prioritize_end;
	};
	CaretExtent _get_caret_extent(int in_caret, bool in_maximize_selection) const;
	void _adjust_viewport_to_caret_horizontally(int in_caret = 0, bool in_maximize_selection = true);

	// Minimap.
	bool draw_minimap = false;

	int minimap_width = 80;
	Point2 minimap_char_size = Point2(1, 2);
	int minimap_line_spacing = 1;

	// Minimap scroll.
	bool minimap_clicked = false;
	bool hovering_minimap = false;
	bool dragging_minimap = false;
	bool can_drag_minimap = false;

	double minimap_scroll_ratio = 0.0;
	double minimap_scroll_click_pos = 0.0;

	void _update_minimap_hover();
	void _update_minimap_click();
	void _update_minimap_drag();

	/* Gutters. */
	LocalVector<GutterInfo> gutters;
	int gutters_width = 0;
	int gutter_padding = 0;
	Vector2i hovered_gutter = Vector2i(-1, -1); // X = gutter index, Y = row.

	void _update_gutter_width();
	Vector2i _get_hovered_gutter(const Point2 &in_mouse_pos) const;

	/* Syntax highlighting. */
	Ref<SyntaxHighlighter> syntax_highlighter;
	HashMap<int, LocalVector<Pair<int64_t, Color>>> syntax_highlighting_cache;

	bool _update_line_syntax_highlighting(int in_line);
	void _clear_syntax_highlighting_cache();
	void _syntax_highlighter_changed();

	/* Visual. */
	struct ThemeCache {
		float base_scale = 1.0;

		/* Search */
		Color search_result_color = Color(1, 1, 1);
		Color search_result_border_color = Color(1, 1, 1);

		/* Caret */
		int caret_width = 1;
		Color caret_color = Color(1, 1, 1);
		Color caret_background_color = Color(0, 0, 0);

		/* Selection */
		Color font_selected_color = Color(0, 0, 0, 0);
		Color selection_color = Color(1, 1, 1);

		/* Other visuals */
		Ref<StyleBox> style_normal;
		Ref<StyleBox> style_focus;
		Ref<StyleBox> style_readonly;

		Ref<Texture2D> tab_icon;
		Ref<Texture2D> space_icon;

		Ref<Font> font;
		int font_size = 16;
		Color font_color = Color(1, 1, 1);
		Color font_readonly_color = Color(1, 1, 1);
		Color font_placeholder_color = Color(1, 1, 1, 0.6);

		int outline_size = 0;
		Color outline_color = Color(1, 1, 1);

		int line_spacing = 1;
		int wrap_offset = 10;

		Color current_line_color = Color(1, 1, 1);
		Color word_highlighted_color = Color(1, 1, 1);

		Ref<AudioStream> focus_sound;
		Ref<AudioStream> caret_moved_sound;
		Ref<AudioStream> caret_move_rejected_sound;
		Ref<AudioStream> text_changed_sound;
		Ref<AudioStream> text_change_rejected_sound;
	} theme_cache;

	bool window_has_focus = true;
	bool first_draw = true;

	bool highlight_current_line = false;
	bool highlight_all_occurrences = false;
	bool draw_control_chars = false;
	bool draw_tabs = false;
	bool draw_spaces = false;

	// Used to avoid spamming `caret_move_rejected_sound` when key repeat is enabled.
	bool last_key_is_echo = false;

	// The rendering system has no call for an unfilled rectangle, so it is drawn here from lines.
	void _draw_rect_unfilled(RID in_canvas_item, const Rect2 &in_rect_arg, const Color &in_color, real_t in_width_arg = -1.0, bool in_antialiased = false) const;

	/* Drawing. The draw pass is split by what it paints. It lives in text_edit_draw.cpp. */
	struct BraceMatchingData {
		int open_match_line = -1;
		int open_match_column = -1;
		bool open_matching = false;
		bool open_mismatch = false;
		int close_match_line = -1;
		int close_match_column = -1;
		bool close_matching = false;
		bool close_mismatch = false;
	};
	struct DrawFrame;
	struct LineDraw;
	struct RowDraw;
	struct GlyphDraw;
	struct SelectionSpan;
	struct MinimapView;
	struct MinimapRow;
	struct MinimapRun;

	/* Brace matching. */
	Point2i _find_closing_bracket(int in_line, int in_column) const;
	Point2i _find_opening_bracket(int in_line, int in_column) const;
	BraceMatchingData _find_brace_match_at(int in_line, int in_column) const;
	LocalVector<BraceMatchingData> _find_brace_matches() const;

	/* Frame set up. */
	void _update_draw_caret();
	void _reset_text_item();
	void _prepare_draw();
	DrawFrame _make_draw_frame();
	void _draw_text_edit();
	void _draw_selection_handles();

	/* Shared drawing helpers. */
	int _skip_hidden_lines(int in_line) const;
	const Pair<int64_t, Color> *_find_syntax_entry(int in_line, int64_t in_column) const;
	void _fill_rect(const Rect2 &in_rect, const Color &in_color) const;

	/* Minimap. */
	MinimapView _make_minimap_view(const DrawFrame &in_frame) const;
	Rect2 _get_minimap_band(const DrawFrame &in_frame, int in_y, int in_height) const;
	Color _get_minimap_viewport_color() const;
	Color _get_minimap_color_at(const MinimapRow &in_row, int in_index) const;
	float _get_minimap_wrap_indent(int in_line, int &out_first_indent_row) const;
	MinimapRun _scan_minimap_run(const DrawFrame &in_frame, const MinimapRow &in_row, int in_start, int in_x) const;
	void _draw_minimap_runs(const DrawFrame &in_frame, const MinimapView &in_view, MinimapRow &io_row);
	void _draw_minimap_row_background(const DrawFrame &in_frame, const MinimapRow &in_row) const;
	void _draw_minimap_line(const DrawFrame &in_frame, const MinimapView &in_view, int in_line, int &io_row);
	void _draw_minimap(const DrawFrame &in_frame);

	/* Rows and lines. */
	bool _has_text_outline() const;
	void _draw_text_rows(const DrawFrame &in_frame);
	LineDraw _make_line_draw(const DrawFrame &in_frame, int in_line);
	int _get_row_top_y(const DrawFrame &in_frame, int in_row) const;
	void _draw_line_rows(const DrawFrame &in_frame, LineDraw &io_line, int &io_row);
	RowDraw _make_row_draw(const DrawFrame &in_frame, const LineDraw &in_line, int in_wrap_index, int in_top_y) const;
	void _draw_row(const DrawFrame &in_frame, LineDraw &io_line, RowDraw &io_row);
	void _draw_row_backgrounds(const DrawFrame &in_frame, int in_line, const RowDraw &in_row) const;
	void _draw_row_gutters(const DrawFrame &in_frame, int in_line, const RowDraw &in_row) const;
	void _draw_gutter_text(int in_line, int in_gutter, const Rect2i &in_cell) const;
	void _draw_gutter_icon(const DrawFrame &in_frame, int in_line, int in_gutter, const Rect2i &in_cell) const;
	void _draw_gutter_custom(const DrawFrame &in_frame, int in_line, int in_gutter, const Rect2i &in_cell) const;
	bool _selection_covers_line(int in_caret, int in_line) const;
	SelectionSpan _get_selection_span(int in_caret, int in_line, const Vector2i &in_row_range) const;
	Vector<Vector2> _get_selection_pieces(const DrawFrame &in_frame, const LineDraw &in_line, const RowDraw &in_row, const SelectionSpan &in_span) const;
	void _draw_row_selections(const DrawFrame &in_frame, const LineDraw &in_line, const RowDraw &in_row) const;
	Vector<Rect2> _find_word_rects(const DrawFrame &in_frame, const RowDraw &in_row, const String &in_word, uint32_t in_flags) const;
	void _draw_row_word_highlights(const DrawFrame &in_frame, const RowDraw &in_row) const;
	void _draw_symbol_lookup_underline(const DrawFrame &in_frame, const RowDraw &in_row) const;

	/* Glyphs. */
	void _collect_brace_marks(const DrawFrame &in_frame, int in_line, RowDraw &io_row) const;
	void _draw_row_glyphs(const DrawFrame &in_frame, LineDraw &io_line, RowDraw &io_row);
	void _draw_glyph_outlines(const DrawFrame &in_frame, const RowDraw &in_row) const;
	void _draw_inline_objects(const DrawFrame &in_frame, const RowDraw &in_row) const;
	void _update_syntax_color(LineDraw &io_line, const Glyph &in_glyph) const;
	Color _get_glyph_color(const LineDraw &in_line, const RowDraw &in_row, const Glyph &in_glyph) const;
	void _draw_brace_underlines(const RowDraw &in_row, GlyphDraw &io_glyph) const;
	void _draw_whitespace_mark(const RowDraw &in_row, const GlyphDraw &in_glyph) const;
	void _draw_glyph_repeats(const DrawFrame &in_frame, RowDraw &io_row, const GlyphDraw &in_glyph);
	bool _draw_glyph_at(const RowDraw &in_row, const GlyphDraw &in_glyph) const;
	Rect2 _get_underline_area(int in_line, const RowDraw &in_row, const Underline &in_underline) const;
	void _draw_row_underlines(const DrawFrame &in_frame, int in_line, const RowDraw &in_row) const;
	void _draw_folded_line_marker(const DrawFrame &in_frame, const LineDraw &in_line, const RowDraw &in_row) const;

	/* Carets and input method marks. */
	void _draw_row_carets(const DrawFrame &in_frame, const LineDraw &in_line, const RowDraw &in_row);
	CaretInfo _get_caret_info(const DrawFrame &in_frame, const RowDraw &in_row, int in_caret) const;
	void _draw_text_caret(const DrawFrame &in_frame, const RowDraw &in_row, int in_caret);
	void _draw_block_caret_rect(const Rect2 &in_rect) const;
	void _draw_block_caret(const DrawFrame &in_frame, const RowDraw &in_row, CaretInfo in_info) const;
	void _draw_end_of_line_caret(const DrawFrame &in_frame, const RowDraw &in_row, Rect2 in_caret, TextSystem::Direction in_direction) const;
	void _draw_line_caret(const DrawFrame &in_frame, const RowDraw &in_row, CaretInfo in_info) const;
	Vector<Rect2> _get_ime_rects(const DrawFrame &in_frame, const RowDraw &in_row, int in_from, int in_to) const;
	void _draw_ime_bars(const Vector<Rect2> &in_rects, int in_caret, float in_thickness);
	void _draw_ime_marks(const DrawFrame &in_frame, const RowDraw &in_row, int in_caret);

	/* Theme. */
	Ref<StyleBox> _get_current_stylebox() const;

	/*** Super internal Core API. Everything builds on it. ***/
	bool text_changed_dirty = false;
	void _text_changed();
	void _emit_text_changed();

	void _insert_text(int in_line, int in_char, const String &in_text, int *out_end_line = nullptr, int *out_end_char = nullptr);
	void _remove_text(int in_from_line, int in_from_column, int in_to_line, int in_to_column);

	void _base_insert_text(int in_line, int in_char, const String &in_text, int &out_end_line, int &out_end_column);
	String _base_get_text(int in_from_line, int in_from_column, int in_to_line, int in_to_column) const;
	void _base_remove_text(int in_from_line, int in_from_column, int in_to_line, int in_to_column);

	/* Input actions. */
	void _swap_current_input_direction();
	void _new_line(bool in_split_current = true, bool in_above = false);

	// How far one left or right key press moves a caret.
	enum class CaretStep {
		CHARACTER,
		WHOLE_WORD,
	};

	// How much one backspace or delete key press removes.
	enum class DeleteSize {
		CHARACTER,
		WHOLE_WORD,
		LINE_EDGE,
	};

	bool _handle_delete_key(const Ref<InputEventKey> &in_key);
	bool _handle_caret_key(const Ref<InputEventKey> &in_key, bool in_extend_selection);

	Vector3i _get_caret_state(int in_caret) const;
	Vector<Vector3i> _get_all_caret_states() const;
	void _extend_or_drop_selection(int in_caret, bool in_extend);
	void _move_each_caret(const std::function<void(int in_caret)> &in_move_caret);

	int _column_left_of(int in_line, int in_column) const;
	int _column_right_of(int in_line, int in_column) const;
	int _word_start_before(int in_line, int in_column) const;
	int _word_end_after(int in_line, int in_column) const;

	void _move_carets_left(CaretStep in_step, bool in_extend_selection);
	void _move_carets_right(CaretStep in_step, bool in_extend_selection);
	void _move_carets_up(bool in_extend_selection);
	void _move_carets_down(bool in_extend_selection);
	void _move_carets_to_line_start(bool in_extend_selection);
	void _move_carets_to_line_end(bool in_extend_selection);
	void _move_carets_by_page(int in_direction, bool in_extend_selection);
	void _move_caret_to_document_start(bool in_extend_selection);
	void _move_caret_to_document_end(bool in_extend_selection);

	void _erase_leftwards_on_caret_line(int in_caret, int in_start_column);
	void _delete_backwards(DeleteSize in_size);
	void _delete_forwards(DeleteSize in_size);
	void _play_caret_moved_sound(const Vector<Vector3i> &in_previous_caret_positions_and_selections);
	bool _has_any_caret_moved(const Vector<Vector3i> &in_previous_caret_positions_and_selections) const;
	bool _clear_carets_and_selection();

	/* Notifications. They live in text_edit_events.cpp. */
	void _on_enter_stage();
	void _on_visibility_changed();
	void _on_look_changed(bool in_text_changed);
	void _on_window_focus_in();
	void _on_window_focus_out();
	void _on_focus_entered();
	void _on_focus_exited();
	void _hide_virtual_keyboard();
	void _on_ime_update();
	void _apply_ime_composition(const String &in_text, const Vector2i &in_selection);
	void _on_drag_begin();
	void _on_drag_end();
	void _on_mouse_exit();

	void _on_internal_frame();
	void _coast_touch_scroll();
	void _track_touch_speed();
	void _step_smooth_scroll();
	void _stop_smooth_scroll();

	// Values that are the same for every row of the accessibility tree.
	struct AccessibilityLayout {
		float top_margin = 0;
		int text_start_x = 0;
		int row_height = 0;
		int first_visible_line = 0;
		Size2 size;
		bool rtl = false;
	};

	// The wrapped rows of one line of text.
	struct AccessibilityRows {
		int line = 0;
		int rows_before = 0;
		int first_indent_row = 0;
		float indent_offset = 0.0;
		Ref<TextParagraph> paragraph;
	};

	void _describe_accessibility();
	void _describe_accessibility_root(const RID &in_root);
	AccessibilityLayout _get_accessibility_layout() const;
	void _describe_accessibility_lines(const RID &in_root);
	void _describe_accessibility_row(const AccessibilityLayout &in_layout, const AccessibilityRows &in_rows, const RID &in_element, int in_row);
	Point2 _get_accessibility_row_origin(const AccessibilityLayout &in_layout, const AccessibilityRows &in_rows, int in_row) const;
	void _describe_accessibility_selection(const RID &in_root);
	RID _get_accessibility_row_at(int in_line, int in_column) const;

protected:
	void _reset_caret_blink_timer();
	void _notification(int in_what);
	static void register_members();

	virtual void _draw_guidelines() {}
	virtual void _update_theme_item_cache() override;

	virtual String _get_accessibility_name() const override;

	/* Internal API for CodeEdit, pending public API. */
	// Brace matching.
	bool highlight_matching_braces_enabled = false;

	// Line hiding.
	bool hiding_enabled = false;

	void _set_hiding_enabled(bool in_enabled);
	bool _is_hiding_enabled() const;

	void _set_line_as_hidden(int in_line, bool in_hidden);
	bool _is_line_hidden(int in_line) const;

	void _unhide_all_lines();
	virtual void _unhide_carets();

	int _get_wrapped_indent_level(int in_line, int &out_first_wrap) const;
	float _get_wrap_indent_offset(int in_line, int in_wrap_index, bool in_rtl) const;

	// Symbol lookup.
	String lookup_symbol_word;
	void _set_symbol_lookup_word(const String &in_symbol);

	// Theme items.
	virtual Color _get_brace_mismatch_color() const { return Color(); }
	virtual Color _get_code_folding_color() const { return Color(); }
	virtual Ref<Texture2D> _get_folded_eol_icon() const { return Ref<Texture2D>(); }

	/* Text manipulation */

	// Overridable actions
	virtual void _handle_unicode_input_internal(const uint32_t in_unicode, int in_caret);
	virtual void _backspace_internal(int in_caret);

	virtual void _cut_internal(int in_caret);
	virtual void _copy_internal(int in_caret);
	virtual void _paste_internal(int in_caret);
	virtual void _paste_primary_clipboard_internal(int in_caret);

	// Groups the edits made while it lives into one undo step. Carets that collide are merged
	// when it ends.
	class EditScope {
		TextEdit *edit;

	public:
		explicit EditScope(TextEdit *in_edit);
		~EditScope();
		// The destructor ends what the constructor began, so copying would end it twice. Moves
		// are not declared for the same reason.
		EditScope(const EditScope &) = delete;
		EditScope &operator=(const EditScope &) = delete;
	};

	// Like EditScope, but the undo step is named by an action, so that typing in a row merges.
	class ActionScope {
		TextEdit *edit;

	public:
		ActionScope(TextEdit *in_edit, EditAction in_action);
		~ActionScope();
		ActionScope(const ActionScope &) = delete;
		ActionScope &operator=(const ActionScope &) = delete;
	};

	// True when a command aimed at in_target (-1 for every caret) leaves in_caret alone: another
	// caret was named, or the caret was folded into a neighbor while the command ran.
	[[nodiscard]] bool _is_caret_skipped(int in_target, int in_caret) const;

	void _accessibility_action_set_selection(const Variant &in_data_arg);
	void _accessibility_action_replace_selected(const Variant &in_data_arg);
	void _accessibility_action_set_value(const Variant &in_data_arg);
	void _accessibility_action_menu(const Variant &in_data_arg);
	void _accessibility_scroll_down(const Variant &in_data_arg);
	void _accessibility_scroll_left(const Variant &in_data_arg);
	void _accessibility_scroll_right(const Variant &in_data_arg);
	void _accessibility_scroll_up(const Variant &in_data_arg);
	void _accessibility_scroll_set(const Variant &in_data_arg);
	void _accessibility_action_scroll_into_view(const Variant &in_data_arg, int in_line, int in_wrap);

	ORBLIT_VIRTUAL2(_handle_unicode_input, int, int)
	ORBLIT_VIRTUAL1(_backspace, int)
	ORBLIT_VIRTUAL1(_cut, int)
	ORBLIT_VIRTUAL1(_copy, int)
	ORBLIT_VIRTUAL1(_paste, int)
	ORBLIT_VIRTUAL1(_paste_primary_clipboard, int)

public:
	void clear_underlines() { underlines.clear(); }
	void add_underline(const Color &in_color, int in_start_line, int in_start_column, int in_end_line, int in_end_column) {
		Underline u;
		u.color = in_color;
		u.start_line = in_start_line;
		u.start_column = in_start_column;
		u.end_line = in_end_line;
		u.end_column = in_end_column;
		underlines.push_back(u);
	}
	void update_underline_color(const Color &in_original_color, const Color &in_new_color) {
		for (Underline &ul : underlines) {
			if (ul.color == in_original_color) {
				ul.color = in_new_color;
			}
		}
	}

	/* General overrides. */
	virtual void unhandled_key_input(const Ref<InputEvent> &in_event) override;
	virtual void gui_input(const Ref<InputEvent> &in_gui_input) override;
	bool alt_input(const Ref<InputEvent> &in_gui_input);
	virtual Size2 get_minimum_size() const override;
	virtual bool is_text_field() const override;
	virtual CursorShape get_cursor_shape(const Point2 &in_pos_arg = Point2i()) const override;
	virtual Variant get_drag_data(const Point2 &in_point) override;
	virtual bool can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const override;
	virtual void drop_data(const Point2 &in_point, const Variant &in_data_arg) override;
	virtual String get_tooltip(const Point2 &in_pos_arg) const override;
	void set_tooltip_request_func(const Callable &in_tooltip_callback);

	/* Text */
	// Text properties.
	RID get_text_canvas_item() const;

	bool has_ime_text() const;
	void cancel_ime();
	void apply_ime();

	void set_editable(bool in_editable);
	bool is_editable() const;

	void set_text_direction(TextDirection in_text_direction);
	TextDirection get_text_direction() const;

	void set_language(const String &in_language);
	String get_language() const;

	void set_structured_text_bidi_override(TextSystem::StructuredTextParser in_parser);
	TextSystem::StructuredTextParser get_structured_text_bidi_override() const;
	void set_structured_text_bidi_override_options(const Array &in_args);
	Array get_structured_text_bidi_override_options() const;

	void set_tab_size(const int in_size_arg);
	int get_tab_size() const;

	void set_indent_wrapped_lines(bool in_enabled);
	bool is_indent_wrapped_lines() const;

	void set_tab_input_mode(bool in_enabled);
	bool get_tab_input_mode() const;

	// User controls
	void set_overtype_mode_enabled(bool in_enabled);
	bool is_overtype_mode_enabled() const;

	void set_context_menu_enabled(bool in_enabled);
	bool is_context_menu_enabled() const;

	void show_emoji_and_symbol_picker();

	void set_emoji_menu_enabled(bool in_enabled);
	bool is_emoji_menu_enabled() const;

	void set_backspace_deletes_composite_character_enabled(bool in_enabled);
	bool is_backspace_deletes_composite_character_enabled() const;

	void set_shortcut_keys_enabled(bool in_enabled);
	bool is_shortcut_keys_enabled() const;

	void set_virtual_keyboard_enabled(bool in_enabled);
	bool is_virtual_keyboard_enabled() const;

	void set_virtual_keyboard_show_on_focus(bool in_show_on_focus);
	bool get_virtual_keyboard_show_on_focus() const;

	void set_middle_mouse_paste_enabled(bool in_enabled);
	bool is_middle_mouse_paste_enabled() const;

	void set_empty_selection_clipboard_enabled(bool in_enabled);
	bool is_empty_selection_clipboard_enabled() const;

	// Text manipulation
	void clear();

	void _set_text(const String &in_text, bool in_emit_signal = false);
	void set_text(const String &in_text);
	String get_text() const;

	int get_line_count() const;

	void set_placeholder(const String &in_text);
	String get_placeholder() const;

	void set_line(int in_line, const String &in_new_text);
	String get_line(int in_line) const;
	String get_line_with_ime(int in_line) const;

	int get_line_width(int in_line, int in_wrap_index = -1) const;
	int get_line_height() const;

	int get_indent_level(int in_line) const;
	int get_first_non_whitespace_column(int in_line) const;

	void swap_lines(int in_from_line, int in_to_line);

	void insert_line_at(int in_line, const String &in_text);
	void remove_line_at(int in_line, bool in_move_carets_down = true);

	void insert_text_at_caret(const String &in_text, int in_caret = -1);
	void insert_text(const String &in_text, int in_line, int in_column, bool in_before_selection_begin = true, bool in_before_selection_end = false);
	void remove_text(int in_from_line, int in_from_column, int in_to_line, int in_to_column);

	int get_last_unhidden_line() const;
	int get_next_visible_line_offset_from(int in_line_from, int in_visible_amount) const;
	Point2i get_next_visible_line_index_offset_from(int in_line_from, int in_wrap_index_from, int in_visible_amount) const;

	void set_inline_object_handlers(const Callable &in_parser, const Callable &in_drawer, const Callable &in_click_handler);

	// Overridable actions
	void handle_unicode_input(const uint32_t in_unicode, int in_caret = -1);
	void backspace(int in_caret = -1);

	void cut(int in_caret = -1);
	void copy(int in_caret = -1);
	void paste(int in_caret = -1);
	void paste_primary_clipboard(int in_caret = -1);

	// Context menu.
	PopupMenu *get_menu() const;
	bool is_menu_visible() const;
	void menu_option(int in_option);

	/* Versioning */
	void start_action(EditAction in_action_arg);
	void end_action();
	EditAction get_current_action() const;

	void begin_complex_operation();
	void end_complex_operation();

	bool has_undo() const;
	bool has_redo() const;
	void undo();
	void redo();
	void clear_undo_history();

	bool is_insert_text_operation() const;

	void tag_saved_version();

	uint32_t get_version() const;
	uint32_t get_saved_version() const;

	/* Search */
	void set_search_text(const String &in_search_text);
	void set_search_flags(uint32_t in_flags_arg);

	Point2i search(const String &in_key, uint32_t in_search_flags, int in_from_line, int in_from_column) const;

	/* Mouse */
	Point2 get_local_mouse_pos() const;

	String get_word_at_pos(const Vector2 &in_pos_arg) const;
	String get_word(int in_line, int in_column) const;

	Point2i get_line_column_at_pos(const Point2i &in_pos_arg, bool in_clamp_line = true, bool in_clamp_column = true) const;
	Point2i get_pos_at_line_column(int in_line, int in_column) const;
	Rect2i get_rect_at_line_column(int in_line, int in_column) const;
	int get_line_start_margin() const;

	int get_minimap_line_at_pos(const Point2i &in_pos_arg) const;

	bool is_dragging_cursor() const;
	bool is_mouse_over_selection(bool in_edges = true, int in_caret = -1) const;

	/* Caret */
	void set_caret_type(CaretType in_type_arg);
	CaretType get_caret_type() const;

	void set_caret_blink_enabled(bool in_enabled);
	bool is_caret_blink_enabled() const;

	void set_caret_blink_interval(const float in_interval);
	float get_caret_blink_interval() const;

	void set_draw_caret_when_editable_disabled(bool in_enable);
	bool is_drawing_caret_when_editable_disabled() const;

	void set_move_caret_on_right_click_enabled(bool in_enabled);
	bool is_move_caret_on_right_click_enabled() const;

	void set_caret_mid_grapheme_enabled(bool in_enabled);
	bool is_caret_mid_grapheme_enabled() const;

	void set_multiple_carets_enabled(bool in_enabled);
	bool is_multiple_carets_enabled() const;

	int add_caret(int in_line, int in_column);
	void remove_caret(int in_caret);
	void remove_drag_caret();
	void remove_secondary_carets();
	int get_caret_count() const;
	void add_caret_at_carets(bool in_below);

	Vector<int> get_sorted_carets(bool in_include_ignored_carets = false) const;
	void collapse_carets(int in_from_line, int in_from_column, int in_to_line, int in_to_column, bool in_inclusive = false);

	void merge_overlapping_carets();
	void begin_multicaret_edit();
	void end_multicaret_edit();
	bool is_in_mulitcaret_edit() const;
	bool multicaret_edit_ignore_caret(int in_caret) const;

	bool is_caret_visible(int in_caret = 0) const;
	Point2 get_caret_draw_pos(int in_caret = 0) const;

	void set_caret_line(int in_line, bool in_adjust_viewport = true, bool in_can_be_hidden = true, int in_wrap_index = 0, int in_caret = 0);
	int get_caret_line(int in_caret = 0) const;

	void set_caret_column(int in_column, bool in_adjust_viewport = true, int in_caret = 0);
	int get_caret_column(int in_caret = 0) const;
	int get_next_composite_character_column(int in_line, int in_column) const;
	int get_previous_composite_character_column(int in_line, int in_column) const;

	int get_caret_wrap_index(int in_caret = 0) const;

	String get_word_under_caret(int in_caret = -1) const;

	/* Selection. */
	void set_selecting_enabled(bool in_enabled);
	bool is_selecting_enabled() const;

	void set_deselect_on_focus_loss_enabled(bool in_enabled);
	bool is_deselect_on_focus_loss_enabled() const;

	void set_drag_and_drop_selection_enabled(bool in_enabled);
	bool is_drag_and_drop_selection_enabled() const;

	void set_selection_mode(SelectionMode in_mode);
	SelectionMode get_selection_mode() const;

	void select_all();
	void select_word_under_caret(int in_caret = -1);
	void add_selection_for_next_occurrence();
	void skip_selection_for_next_occurrence();
	void select(int in_origin_line, int in_origin_column, int in_caret_line, int in_caret_column, int in_caret = 0);

	bool has_selection(int in_caret = -1) const;

	String get_selected_text(int in_caret = -1);
	int get_selection_at_line_column(int in_line, int in_column, bool in_include_edges = true, bool in_only_selections = true) const;
	Vector<Point2i> get_line_ranges_from_carets(bool in_only_selections = false, bool in_merge_adjacent = true) const;
	TypedArray<Vector2i> get_line_ranges_from_carets_typed_array(bool in_only_selections = false, bool in_merge_adjacent = true) const;

	void set_selection_origin_line(int in_line, bool in_can_be_hidden = true, int in_wrap_index = -1, int in_caret = 0);
	void set_selection_origin_column(int in_column, int in_caret = 0);
	int get_selection_origin_line(int in_caret = 0) const;
	int get_selection_origin_column(int in_caret = 0) const;

	int get_selection_from_line(int in_caret = 0) const;
	int get_selection_from_column(int in_caret = 0) const;
	int get_selection_to_line(int in_caret = 0) const;
	int get_selection_to_column(int in_caret = 0) const;

	bool is_caret_after_selection_origin(int in_caret = 0) const;

	void deselect(int in_caret = -1);
	void delete_selection(int in_caret = -1);

	void set_selection_handle_enabled(bool in_enabled);
	bool is_selection_handle_enabled() const;

	/* Line wrapping. */
	void set_line_wrapping_mode(LineWrappingMode in_wrapping_mode);
	LineWrappingMode get_line_wrapping_mode() const;

	void set_autowrap_mode(TextSystem::AutowrapMode in_mode);
	TextSystem::AutowrapMode get_autowrap_mode() const;

	bool is_line_wrapped(int in_line) const;
	int get_line_wrap_count(int in_line) const;
	int get_line_wrap_index_at_column(int in_line, int in_column) const;

	Vector<String> get_line_wrapped_text(int in_line) const;

	/* Viewport. */
	// Scrolling.
	void set_smooth_scroll_enabled(bool in_enabled);
	bool is_smooth_scroll_enabled() const;

	void set_scroll_past_end_of_file_enabled(bool in_enabled);
	bool is_scroll_past_end_of_file_enabled() const;

	VScrollBar *get_v_scroll_bar() const;
	HScrollBar *get_h_scroll_bar() const;

	void set_v_scroll(double in_scroll);
	double get_v_scroll() const;

	void set_h_scroll(int in_scroll);
	int get_h_scroll() const;

	void set_v_scroll_speed(float in_speed);
	float get_v_scroll_speed() const;

	void set_fit_content_height_enabled(bool in_enabled);
	bool is_fit_content_height_enabled() const;

	void set_fit_content_width_enabled(bool in_enabled);
	bool is_fit_content_width_enabled() const;

	double get_scroll_pos_for_line(int in_line, int in_wrap_index = 0) const;

	// Visible lines.
	void set_line_as_first_visible(int in_line, int in_wrap_index = 0);
	int get_first_visible_line() const;

	void set_line_as_center_visible(int in_line, int in_wrap_index = 0);

	void set_line_as_last_visible(int in_line, int in_wrap_index = 0);
	int get_last_full_visible_line() const;
	int get_last_full_visible_line_wrap_index() const;

	int get_visible_line_count() const;
	int get_visible_line_count_in_range(int in_from, int in_to) const;
	int get_total_visible_line_count() const;

	// Auto Adjust
	bool is_line_in_viewport(int in_line) const;
	void adjust_viewport_to_caret(int in_caret = 0);
	void center_viewport_to_caret(int in_caret = 0);

	// Minimap
	void set_draw_minimap(bool in_enabled);
	bool is_drawing_minimap() const;

	void set_minimap_width(int in_minimap_width);
	int get_minimap_width() const;

	int get_minimap_visible_lines() const;

	/* Gutters. */
	void add_gutter(int in_at = -1);
	void remove_gutter(int in_gutter);
	int get_gutter_count() const;
	Vector2i get_hovered_gutter() const { return hovered_gutter; }

	void set_gutter_name(int in_gutter, const String &in_name_arg);
	String get_gutter_name(int in_gutter) const;

	void set_gutter_type(int in_gutter, GutterType in_type_arg);
	GutterType get_gutter_type(int in_gutter) const;

	void set_gutter_width(int in_gutter, int in_width_arg);
	int get_gutter_width(int in_gutter) const;
	int get_total_gutter_width() const;

	void set_gutter_draw(int in_gutter, bool in_draw);
	bool is_gutter_drawn(int in_gutter) const;

	void set_gutter_clickable(int in_gutter, bool in_clickable);
	bool is_gutter_clickable(int in_gutter) const;

	void set_gutter_overwritable(int in_gutter, bool in_overwritable);
	bool is_gutter_overwritable(int in_gutter) const;

	void merge_gutters(int in_from_line, int in_to_line);

	void set_gutter_custom_draw(int in_gutter, const Callable &in_draw_callback);

	// Line gutters.
	void set_line_gutter_metadata(int in_line, int in_gutter, const Variant &in_metadata);
	Variant get_line_gutter_metadata(int in_line, int in_gutter) const;

	void set_line_gutter_text(int in_line, int in_gutter, const String &in_text);
	String get_line_gutter_text(int in_line, int in_gutter) const;

	void set_line_gutter_icon(int in_line, int in_gutter, const Ref<Texture2D> &in_icon);
	Ref<Texture2D> get_line_gutter_icon(int in_line, int in_gutter) const;

	void set_line_gutter_item_color(int in_line, int in_gutter, const Color &in_color);
	Color get_line_gutter_item_color(int in_line, int in_gutter) const;

	void set_line_gutter_clickable(int in_line, int in_gutter, bool in_clickable);
	bool is_line_gutter_clickable(int in_line, int in_gutter) const;

	// Line style
	void set_line_background_color(int in_line, const Color &in_color);
	Color get_line_background_color(int in_line) const;

	/* Syntax Highlighting. */
	void set_syntax_highlighter(Ref<SyntaxHighlighter> in_syntax_highlighter);
	Ref<SyntaxHighlighter> get_syntax_highlighter() const;

	/* Visual. */
	void set_highlight_current_line(bool in_enabled);
	bool is_highlight_current_line_enabled() const;

	void set_highlight_all_occurrences(bool in_enabled);
	bool is_highlight_all_occurrences_enabled() const;

	void set_draw_control_chars(bool in_enabled);
	bool get_draw_control_chars() const;

	void set_draw_tabs(bool in_enabled);
	bool is_drawing_tabs() const;

	void set_draw_spaces(bool in_enabled);
	bool is_drawing_spaces() const;

	Color get_font_color() const;

	/* Behavior */

	String get_default_word_separators() const;

	void set_use_default_word_separators(bool in_enabled);
	bool is_default_word_separators_enabled() const;

	void set_custom_word_separators(const String &in_separators);
	void set_use_custom_word_separators(bool in_enabled);
	bool is_custom_word_separators_enabled() const;

	String get_custom_word_separators() const;

	TextEdit(const String &in_placeholder = String());
	~TextEdit();
};

DECLARE_VARIANT_ENUM(TextEdit::EditAction);
DECLARE_VARIANT_ENUM(TextEdit::CaretType);
DECLARE_VARIANT_ENUM(TextEdit::LineWrappingMode);
DECLARE_VARIANT_ENUM(TextEdit::SelectionMode);
DECLARE_VARIANT_ENUM(TextEdit::GutterType);
DECLARE_VARIANT_ENUM(TextEdit::MenuItems);
DECLARE_VARIANT_ENUM(TextEdit::SearchFlags);
