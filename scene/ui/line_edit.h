/**************************************************************************/
/*  line_edit.h                                                           */

#pragma once

#include "scene/ui/alt_code_entry.h"
#include "scene/ui/control.h"
#include "scene/ui/popup_menu.h"

class LineEdit : public Control {
	ORBLIT_CLASS(LineEdit, Control);

public:
	enum MenuItems {
		// Clipboard, selection and history.
		MENU_CUT,
		MENU_COPY,
		MENU_PASTE,
		MENU_CLEAR,
		MENU_SELECT_ALL,
		MENU_UNDO,
		MENU_REDO,
		// The writing direction submenu.
		MENU_SUBMENU_TEXT_DIR,
		MENU_DIR_INHERITED,
		MENU_DIR_AUTO,
		MENU_DIR_LTR,
		MENU_DIR_RTL,
		// Control characters: showing them, and the submenu that inserts them.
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
		// Only listed where the platform has a picker.
		MENU_EMOJI_AND_SYMBOL,
		MENU_MAX
	};

	// The same values as the platform's own list, so that one converts to the other by a cast.
	enum VirtualKeyboardType {
		KEYBOARD_TYPE_DEFAULT = DisplaySystemEnums::KEYBOARD_TYPE_DEFAULT,
		KEYBOARD_TYPE_MULTILINE = DisplaySystemEnums::KEYBOARD_TYPE_MULTILINE,
		KEYBOARD_TYPE_NUMBER = DisplaySystemEnums::KEYBOARD_TYPE_NUMBER,
		KEYBOARD_TYPE_NUMBER_DECIMAL = DisplaySystemEnums::KEYBOARD_TYPE_NUMBER_DECIMAL,
		KEYBOARD_TYPE_PHONE = DisplaySystemEnums::KEYBOARD_TYPE_PHONE,
		KEYBOARD_TYPE_EMAIL_ADDRESS = DisplaySystemEnums::KEYBOARD_TYPE_EMAIL_ADDRESS,
		KEYBOARD_TYPE_PASSWORD = DisplaySystemEnums::KEYBOARD_TYPE_PASSWORD,
		KEYBOARD_TYPE_URL = DisplaySystemEnums::KEYBOARD_TYPE_URL,
	};

	enum ExpandMode {
		EXPAND_MODE_ORIGINAL_SIZE,
		EXPAND_MODE_FIT_TO_TEXT,
		EXPAND_MODE_FIT_TO_LINE_EDIT,
	};

private:
	// The text and what stands in for it.
	String text;
	String placeholder;
	String placeholder_translated;
	String secret_character = U"•";
	int max_length = 0; // 0 for no maximum.
	bool pass = false; // The characters are shown as the secret character.

	// Shaping. `full_width` is the width of the shaped text, used to scroll and to size the field.
	RID text_rid;
	float full_width = 0.0;
	HorizontalAlignment alignment = HORIZONTAL_ALIGNMENT_LEFT;
	String language;
	TextDirection text_direction = TEXT_DIRECTION_AUTO;
	// The typing direction, which picks the side of a split caret to follow.
	TextDirection input_direction = TEXT_DIRECTION_LTR;
	TextSystem::StructuredTextParser st_parser = TextSystem::STRUCTURED_TEXT_DEFAULT;
	Array st_args;
	bool draw_control_chars = false;
	bool expand_to_text_length = false;
	RID accessibility_text_root_element;

	// The editing session.
	bool editing = false;
	bool editable = false;
	bool keep_editing_on_text_submit = false;
	bool window_has_focus = true;
	bool shortcut_keys_enabled = true;
	bool select_all_on_focus = false;
	bool pending_select_all_on_focus = false;
	bool virtual_keyboard_enabled = true;
	bool virtual_keyboard_show_on_focus = true;
	VirtualKeyboardType virtual_keyboard_type = KEYBOARD_TYPE_DEFAULT;
	bool backspace_deletes_composite_character_enabled = false;
	// Set while an echoed key is handled, so a held key plays `caret_move_rejected_sound` once.
	bool last_key_is_echo = false;
	bool text_changed_dirty = false; // A `text_changed` signal is waiting for the frame to end.

	// Composition by an input method or by Alt codes.
	AltCodeEntry alt_code_entry;
	String ime_text;
	Point2 ime_selection;

	// The caret.
	int caret_column = 0;
	float scroll_offset = 0.0;
	bool caret_mid_grapheme_enabled = false;
	bool caret_blink_enabled = false;
	bool caret_force_displayed = false;
	bool caret_can_draw = false;
	bool draw_caret = true; // Off half of the time while blinking.
	float caret_blink_interval = 0.65;
	double caret_blink_timer = 0.0;

	// Selecting and dragging.
	struct Selection {
		bool enabled = false; // Columns `begin` to `end` are selected.
		int begin = 0;
		int end = 0;
		int start_column = 0; // Where a drag or a Shift selection grows from.
		bool creating = false; // The mouse button is down and moving it selects.
		bool double_click = false; // The selection grows by whole words.
		bool drag_attempt = false; // The press was inside the selection, so moving drags the text.
	} selection;
	bool selecting_enabled = true;
	bool deselect_on_focus_loss_enabled = true;
	bool drag_and_drop_selection_enabled = true;
	bool middle_mouse_paste_enabled = true;
	bool drag_action = false; // A drag is under way somewhere in the window.
	bool drag_caret_force_displayed = false; // A drag hovers over this field.
	uint64_t last_dblclk = 0;
	Vector2 last_dblclk_pos;

	// The undo history.
	struct TextOperation {
		int caret_column = 0;
		float scroll_offset = 0.0;
		String text;
	};
	List<TextOperation> undo_stack;
	List<TextOperation>::Element *undo_stack_pos = nullptr;

	// The context menu.
	bool context_menu_enabled = true;
	bool emoji_menu_enabled = true;
	PopupMenu *menu = nullptr;
	PopupMenu *menu_dir = nullptr;
	PopupMenu *menu_ctl = nullptr;

	// The frame, the right icon and the clear button.
	bool flat = false;
	Ref<Texture2D> right_icon;
	ExpandMode icon_expand_mode = EXPAND_MODE_ORIGINAL_SIZE;
	float right_icon_scale = 1.0;
	bool clear_button_enabled = false;
	struct ClearButtonStatus {
		bool press_attempt = false;
		bool pressing_inside = false;
	} clear_button_status;

	struct ThemeCache {
		// The frame around the field.
		Ref<StyleBox> normal;
		Ref<StyleBox> read_only;
		Ref<StyleBox> focus;
		float base_scale = 1.0;

		// Text.
		Ref<Font> font;
		int font_size = 0;
		int font_outline_size = 0;
		int minimum_character_width = 0;
		Color font_color;
		Color font_uneditable_color;
		Color font_selected_color;
		Color font_outline_color;
		Color font_placeholder_color;

		// Caret and selection.
		int caret_width = 0;
		Color caret_color;
		Color selection_color;

		// Sounds for focus and text, then for the caret.
		Ref<AudioStream> focus_sound;
		Ref<AudioStream> text_changed_sound;
		Ref<AudioStream> text_change_rejected_sound;
		Ref<AudioStream> text_submitted_sound;
		Ref<AudioStream> caret_moved_sound;
		Ref<AudioStream> caret_move_rejected_sound;

		// Clear button.
		Ref<Texture2D> clear_icon;
		Color clear_button_color;
		Color clear_button_color_pressed;
	} theme_cache;

	enum class DeleteSpan {
		CHARACTER,
		WHOLE_WORD,
		LINE_EDGE,
	};

	struct FieldLayout;

	static void _register_text_methods();
	static void _register_caret_methods();
	static void _register_option_methods();
	static void _register_enums_and_signals();
	static void _register_properties();
	static void _register_theme_items();

	// The editing session and what the field shows. See line_edit.cpp.
	void _edit(bool in_show_virtual_keyboard = true, bool in_hide_focus = false);
	void _select_all_for_edit();
	void _follow_editable();
	void _on_focus_enter();
	void _on_focus_exit();
	void _on_drag_end();
	void _finish_drag_out();
	void _set_window_has_focus(bool in_focused);
	void _on_resized();
	void _hide_drop_caret();
	void _texture_changed(); // The icon at the right edge changed, so the text area and size follow.
	String _get_displayed_text() const;
	void _shape();
	void _reshape_and_redraw();
	void _replace_text(const String &in_text);
	void clear_internal();

	DisplaySystemEnums::WindowID _get_ime_window() const;
	void _close_ime_window();
	void _update_ime_window_position();
	void _on_os_ime_update();
	void _compose(const String &in_composed, const Vector2i &in_selection);
	bool _uses_virtual_keyboard() const;

	void _advance_caret_blink();
	void _reset_caret_blink_timer();
	void _validate_caret_can_draw();
	void _follow_editor_caret_settings();
	void _apply_editor_caret_settings();
	void _editor_settings_changed();

	// Changing the text, the selection and the caret. See line_edit_editing.cpp.
	void _swap_current_input_direction();
	int _get_previous_word_start(int in_column) const;
	int _get_next_word_end(int in_column) const;
	void _move_caret_to(int in_column, bool in_select);
	void _move_caret_left(bool in_select, bool in_move_by_word = false);
	void _move_caret_right(bool in_select, bool in_move_by_word = false);
	void _move_caret_start(bool in_select);
	void _move_caret_end(bool in_select);
	void _play_caret_moved_sound(bool in_valid);
	void shift_selection_check_pre(bool);
	void shift_selection_check_post(bool);
	void selection_fill_at_caret();
	void _backspace(DeleteSpan in_span);
	void _delete(DeleteSpan in_span);
	void _limit_to_max_length(String &io_text);
	void _restore_undo_state();
	void _create_undo_state();
	void _clear_undo_stack();
	void _clear_redo();
	void _text_changed();
	void _emit_text_change();
	void _queue_text_changed(bool in_changed);

	// Mouse, keyboard and drag handling. See line_edit_input.cpp.
	bool _handle_alt_code_key(const Ref<InputEventKey> &in_key);
	void _show_alt_code_preview();
	void _clear_alt_code_preview();
	void _submit_alt_code();
	bool _handle_clipboard_shortcut(const Ref<InputEvent> &in_event);
	void _on_mouse_button(const Ref<InputEventMouseButton> &in_button);
	void _on_right_press(const Ref<InputEventMouseButton> &in_button);
	void _on_middle_press(const Ref<InputEventMouseButton> &in_button);
	void _on_left_press(const Ref<InputEventMouseButton> &in_button);
	void _on_left_release(const Ref<InputEventMouseButton> &in_button);
	void _on_mouse_motion(const Ref<InputEventMouseMotion> &in_motion);
	void _start_pointer_selection(const Ref<InputEventMouseButton> &in_button);
	void _select_whole_text();
	void _select_word_at_caret(const Point2 &in_position);
	void _expand_selection_to_words();
	void _copy_selection_to_primary_clipboard();
	void _on_key(const Ref<InputEventKey> &in_key);
	bool _handle_submit_or_cancel_key(const Ref<InputEventKey> &in_key);
	bool _handle_history_key(const Ref<InputEventKey> &in_key);
	bool _handle_delete_key(const Ref<InputEventKey> &in_key);
	bool _handle_caret_key(const Ref<InputEventKey> &in_key);

	// Measuring the text and placing the caret. See line_edit_layout.cpp.
	bool _is_showing_placeholder() const;
	bool _is_clear_button_shown() const;
	bool _has_edge_icon() const;
	Ref<Texture2D> _get_edge_icon() const;
	Point2 _get_edge_icon_size() const;
	Point2 _get_right_icon_size(Ref<Texture2D> in_right_icon) const;
	int _get_text_start_x(const Ref<StyleBox> &in_style, float in_room_after_text) const;
	int _get_caret_text_start_x() const;
	float _get_caret_edge_x(const CaretInfo &in_caret) const;
	Point2 _get_caret_popup_anchor() const;
	void _scroll_to_show_caret();
	void _fit_to_width();
	void set_caret_at_pixel_pos(int in_x_arg);
	Vector2 get_caret_pixel_pos() const;
	[[nodiscard]] float get_scroll_offset() const { return scroll_offset; }

	// Drawing and accessibility. See line_edit_draw.cpp.
	int _get_drawn_text_start_x(const Ref<StyleBox> &in_style) const;
	FieldLayout _get_field_layout() const;
	Vector2 _get_baseline_origin(const FieldLayout &in_layout) const;
	Rect2 _get_empty_field_caret(const FieldLayout &in_layout, int in_caret_width) const;
	void _draw_field();
	void _draw_edge_icon(const RID &in_canvas_item, const FieldLayout &in_layout);
	void _draw_selection(const RID &in_canvas_item, const FieldLayout &in_layout);
	void _draw_text(const RID &in_canvas_item, const FieldLayout &in_layout);
	void _draw_carets(const RID &in_canvas_item, const FieldLayout &in_layout);
	void _draw_normal_caret(const RID &in_canvas_item, const FieldLayout &in_layout, const Vector2 &in_origin, int in_caret_width);
	void _draw_caret_direction_markers(const RID &in_canvas_item, const CaretInfo &in_caret, const Vector2 &in_origin, int in_caret_width);
	void _draw_ime_underline(const RID &in_canvas_item, const FieldLayout &in_layout, const Vector2 &in_origin, const Vector<Vector2> &in_spans, int in_thickness);
	void _update_accessibility();

	// The context menu. See line_edit_menu.cpp.
	void _generate_context_menu();
	void _update_context_menu();
	void _popup_context_menu(const Point2 &in_screen_position);
	void _check_direction_items();
	void _check_control_chars_item();

protected:
	static void register_members();
	void _notification(int in_what);
	virtual void _update_theme_item_cache() override;
	void _validate_property(PropertyInfo &in_property) const;
	virtual String _get_accessibility_name() const override;

	virtual void gui_input(const Ref<InputEvent> &in_event) override;
	virtual void unhandled_key_input(const Ref<InputEvent> &in_event) override;
	bool _is_over_clear_button(const Point2 &in_pos_arg) const;

	void _accessibility_action_menu(const Variant &in_data_arg);
	void _accessibility_action_set_value(const Variant &in_data_arg);
	void _accessibility_action_replace_selected(const Variant &in_data_arg);
	void _accessibility_action_set_selection(const Variant &in_data_arg);

public:
	// Editing session.
	void edit(bool in_hide_focus = false);
	void unedit();
	[[nodiscard]] bool is_editing() const { return editing; }
	void set_keep_editing_on_text_submit(bool in_enabled) { keep_editing_on_text_submit = in_enabled; }
	[[nodiscard]] bool is_editing_kept_on_text_submit() const { return keep_editing_on_text_submit; }
	void set_editable(bool in_editable);
	[[nodiscard]] bool is_editable() const { return editable; }
	virtual bool is_text_field() const override { return true; }

	// Text.
	void _set_text(String in_text, bool in_emit_signal = false);
	void set_text(String in_text);
	[[nodiscard]] String get_text() const { return text; }
	void set_text_with_selection(const String &in_text); // Set text, while preserving selection.
	void insert_text_at_caret(String in_text);
	void delete_char();
	void delete_text(int in_from_column, int in_to_column);
	void clear();
	void set_max_length(int in_max_length);
	[[nodiscard]] int get_max_length() const { return max_length; }
	void set_placeholder(String in_text);
	[[nodiscard]] String get_placeholder() const { return placeholder; }

	// Secrets.
	void set_secret(bool in_secret);
	[[nodiscard]] bool is_secret() const { return pass; }
	void set_secret_character(const String &in_string_arg);
	[[nodiscard]] String get_secret_character() const { return secret_character; }

	// Input method composition and on-screen keyboard.
	[[nodiscard]] bool has_ime_text() const { return !ime_text.is_empty(); }
	void cancel_ime();
	void apply_ime();
	void show_virtual_keyboard();
	void set_virtual_keyboard_enabled(bool in_enable) { virtual_keyboard_enabled = in_enable; }
	[[nodiscard]] bool is_virtual_keyboard_enabled() const { return virtual_keyboard_enabled; }
	void set_virtual_keyboard_show_on_focus(bool in_show_on_focus) { virtual_keyboard_show_on_focus = in_show_on_focus; }
	[[nodiscard]] bool get_virtual_keyboard_show_on_focus() const { return virtual_keyboard_show_on_focus; }
	void set_virtual_keyboard_type(VirtualKeyboardType in_type_arg) { virtual_keyboard_type = in_type_arg; }
	[[nodiscard]] VirtualKeyboardType get_virtual_keyboard_type() const { return virtual_keyboard_type; }

	// Shaping and layout.
	void set_horizontal_alignment(HorizontalAlignment in_alignment);
	[[nodiscard]] HorizontalAlignment get_horizontal_alignment() const { return alignment; }
	void set_text_direction(TextDirection in_text_direction);
	[[nodiscard]] TextDirection get_text_direction() const { return text_direction; }
	void set_language(const String &in_language);
	[[nodiscard]] String get_language() const { return language; }
	void set_draw_control_chars(bool in_draw_control_chars);
	[[nodiscard]] bool get_draw_control_chars() const { return draw_control_chars; }
	void set_structured_text_bidi_override(TextSystem::StructuredTextParser in_parser);
	[[nodiscard]] TextSystem::StructuredTextParser get_structured_text_bidi_override() const { return st_parser; }
	void set_structured_text_bidi_override_options(const Array &in_args);
	[[nodiscard]] Array get_structured_text_bidi_override_options() const { return st_args; }
	void set_expand_to_text_length_enabled(bool in_enabled);
	[[nodiscard]] bool is_expand_to_text_length_enabled() const { return expand_to_text_length; }
	virtual Size2 get_minimum_size() const override;

	// Caret.
	void set_caret_column(int in_column);
	[[nodiscard]] int get_caret_column() const { return caret_column; }
	int get_next_composite_character_column(int in_column) const;
	int get_previous_composite_character_column(int in_column) const;
	void set_caret_mid_grapheme_enabled(const bool in_enabled) { caret_mid_grapheme_enabled = in_enabled; }
	[[nodiscard]] bool is_caret_mid_grapheme_enabled() const { return caret_mid_grapheme_enabled; }
	void set_caret_blink_enabled(const bool in_enabled);
	[[nodiscard]] bool is_caret_blink_enabled() const { return caret_blink_enabled; }
	void set_caret_blink_interval(const float in_interval);
	[[nodiscard]] float get_caret_blink_interval() const { return caret_blink_interval; }
	void set_caret_force_displayed(const bool in_enabled);
	[[nodiscard]] bool is_caret_force_displayed() const { return caret_force_displayed; }

	// Selection.
	void set_selecting_enabled(bool in_enabled);
	[[nodiscard]] bool is_selecting_enabled() const { return selecting_enabled; }
	void set_select_all_on_focus(bool in_enabled) { select_all_on_focus = in_enabled; }
	[[nodiscard]] bool is_select_all_on_focus() const { return select_all_on_focus; }
	void clear_pending_select_all_on_focus() { pending_select_all_on_focus = false; } // For other controls, e.g. SpinBox.
	void set_deselect_on_focus_loss_enabled(const bool in_enabled);
	[[nodiscard]] bool is_deselect_on_focus_loss_enabled() const { return deselect_on_focus_loss_enabled; }
	void select(int in_from = 0, int in_to = -1);
	void select_all();
	void deselect();
	void selection_delete();
	bool has_selection() const;
	int get_selection_from_column() const;
	int get_selection_to_column() const;
	String get_selected_text();

	// Clipboard and history.
	void cut_text();
	void copy_text();
	void paste_text();
	bool has_undo() const;
	void undo();
	bool has_redo() const;
	void redo();
	void set_shortcut_keys_enabled(bool in_enabled) { shortcut_keys_enabled = in_enabled; }
	[[nodiscard]] bool is_shortcut_keys_enabled() const { return shortcut_keys_enabled; }
	void set_middle_mouse_paste_enabled(bool in_enabled) { middle_mouse_paste_enabled = in_enabled; }
	[[nodiscard]] bool is_middle_mouse_paste_enabled() const { return middle_mouse_paste_enabled; }
	void set_backspace_deletes_composite_character_enabled(bool in_enabled) { backspace_deletes_composite_character_enabled = in_enabled; }
	[[nodiscard]] bool is_backspace_deletes_composite_character_enabled() const { return backspace_deletes_composite_character_enabled; }

	// Drag and drop.
	void set_drag_and_drop_selection_enabled(const bool in_enabled) { drag_and_drop_selection_enabled = in_enabled; }
	[[nodiscard]] bool is_drag_and_drop_selection_enabled() const { return drag_and_drop_selection_enabled; }
	virtual Variant get_drag_data(const Point2 &in_point) override;
	virtual void drop_data(const Point2 &in_point, const Variant &in_data_arg) override;
	virtual bool can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const override;
	virtual CursorShape get_cursor_shape(const Point2 &in_pos_arg) const override;

	// Context menu.
	void menu_option(int in_option);
	PopupMenu *get_menu() const;
	bool is_menu_visible() const;
	void set_context_menu_enabled(bool in_enable) { context_menu_enabled = in_enable; }
	[[nodiscard]] bool is_context_menu_enabled() { return context_menu_enabled; }
	void set_emoji_menu_enabled(bool in_enabled) { emoji_menu_enabled = in_enabled; }
	[[nodiscard]] bool is_emoji_menu_enabled() const { return emoji_menu_enabled; }
	void show_emoji_and_symbol_picker();

	// Frame, right icon and clear button.
	void set_flat(bool in_enabled);
	[[nodiscard]] bool is_flat() const { return flat; }
	void set_right_icon(const Ref<Texture2D> &in_icon);
	[[nodiscard]] Ref<Texture2D> get_right_icon() { return right_icon; }
	void set_icon_expand_mode(ExpandMode in_mode);
	[[nodiscard]] ExpandMode get_icon_expand_mode() const { return icon_expand_mode; }
	void set_right_icon_scale(float in_scale);
	[[nodiscard]] float get_right_icon_scale() const { return right_icon_scale; }
	void set_clear_button_enabled(bool in_enabled);
	[[nodiscard]] bool is_clear_button_enabled() const { return clear_button_enabled; }

	PackedStringArray get_configuration_warnings() const override;

	LineEdit(const String &in_placeholder = String());
	~LineEdit();
};

DECLARE_VARIANT_ENUM(LineEdit::MenuItems);
DECLARE_VARIANT_ENUM(LineEdit::VirtualKeyboardType);
DECLARE_VARIANT_ENUM(LineEdit::ExpandMode);
