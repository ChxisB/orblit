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

	// Keep synced with DisplaySystemEnums::VirtualKeyboardType enum.
	enum VirtualKeyboardType {
		KEYBOARD_TYPE_DEFAULT,
		KEYBOARD_TYPE_MULTILINE,
		KEYBOARD_TYPE_NUMBER,
		KEYBOARD_TYPE_NUMBER_DECIMAL,
		KEYBOARD_TYPE_PHONE,
		KEYBOARD_TYPE_EMAIL_ADDRESS,
		KEYBOARD_TYPE_PASSWORD,
		KEYBOARD_TYPE_URL
	};

	enum ExpandMode {
		EXPAND_MODE_ORIGINAL_SIZE,
		EXPAND_MODE_FIT_TO_TEXT,
		EXPAND_MODE_FIT_TO_LINE_EDIT,
	};

private:
	HorizontalAlignment alignment = HORIZONTAL_ALIGNMENT_LEFT;

	bool editing = false;
	bool keep_editing_on_text_submit = false;
	bool editable = false;
	bool pass = false;
	bool text_changed_dirty = false;
	ExpandMode icon_expand_mode = EXPAND_MODE_ORIGINAL_SIZE;

	AltCodeEntry alt_code_entry;

	String undo_text;
	String text;
	String placeholder;
	String placeholder_translated;
	String secret_character = U"•";
	String ime_text;
	Point2 ime_selection;

	RID text_rid;
	RID accessibility_text_root_element;
	float full_width = 0.0;

	bool selecting_enabled = true;
	bool deselect_on_focus_loss_enabled = true;
	bool drag_and_drop_selection_enabled = true;

	bool context_menu_enabled = true;
	bool emoji_menu_enabled = true;
	bool backspace_deletes_composite_character_enabled = false;
	PopupMenu *menu = nullptr;
	PopupMenu *menu_dir = nullptr;
	PopupMenu *menu_ctl = nullptr;

	bool caret_mid_grapheme_enabled = false;

	int caret_column = 0;
	float scroll_offset = 0.0;
	int max_length = 0; // 0 for no maximum.

	String language;
	TextDirection text_direction = TEXT_DIRECTION_AUTO;
	TextDirection input_direction = TEXT_DIRECTION_LTR;
	TextSystem::StructuredTextParser st_parser = TextSystem::STRUCTURED_TEXT_DEFAULT;
	Array st_args;
	bool draw_control_chars = false;

	bool expand_to_text_length = false;
	bool window_has_focus = true;

	bool clear_button_enabled = false;

	bool shortcut_keys_enabled = true;

	bool virtual_keyboard_enabled = true;
	bool virtual_keyboard_show_on_focus = true;
	VirtualKeyboardType virtual_keyboard_type = KEYBOARD_TYPE_DEFAULT;

	bool middle_mouse_paste_enabled = true;

	bool drag_action = false;
	bool drag_caret_force_displayed = false;

	Ref<Texture2D> right_icon;
	bool flat = false;
	float right_icon_scale = 1.0;

	struct Selection {
		int begin = 0;
		int end = 0;
		int start_column = 0;
		bool enabled = false;
		bool creating = false;
		bool double_click = false;
		bool drag_attempt = false;
	} selection;

	struct TextOperation {
		int caret_column = 0;
		float scroll_offset = 0.0;
		String text;
	};
	List<TextOperation> undo_stack;
	List<TextOperation>::Element *undo_stack_pos = nullptr;

	struct ClearButtonStatus {
		bool press_attempt = false;
		bool pressing_inside = false;
	} clear_button_status;

	uint64_t last_dblclk = 0;
	Vector2 last_dblclk_pos;

	bool caret_blink_enabled = false;
	bool caret_force_displayed = false;
	bool draw_caret = true;
	float caret_blink_interval = 0.65;
	double caret_blink_timer = 0.0;
	bool caret_can_draw = false;

	// Used to avoid spamming `caret_move_rejected_sound` when key repeat is enabled.
	bool last_key_is_echo = false;

	bool pending_select_all_on_focus = false;
	bool select_all_on_focus = false;

	struct ThemeCache {
		Ref<StyleBox> normal;
		Ref<StyleBox> read_only;
		Ref<StyleBox> focus;

		Ref<Font> font;
		int font_size = 0;
		Color font_color;
		Color font_uneditable_color;
		Color font_selected_color;
		int font_outline_size;
		Color font_outline_color;
		Color font_placeholder_color;
		int caret_width = 0;
		Color caret_color;
		int minimum_character_width = 0;
		Color selection_color;

		Ref<Texture2D> clear_icon;
		Color clear_button_color;
		Color clear_button_color_pressed;

		Ref<AudioStream> focus_sound;
		Ref<AudioStream> caret_moved_sound;
		Ref<AudioStream> caret_move_rejected_sound;
		Ref<AudioStream> text_submitted_sound;
		Ref<AudioStream> text_changed_sound;
		Ref<AudioStream> text_change_rejected_sound;

		float base_scale = 1.0;
	} theme_cache;

	enum class DeleteSpan {
		CHARACTER,
		WHOLE_WORD,
		LINE_EDGE,
	};

	struct FieldLayout;

	DisplaySystemEnums::WindowID _get_ime_window() const;
	void _close_ime_window();
	void _update_ime_window_position();
	bool _handle_alt_code_key(const Ref<InputEventKey> &in_key);
	void _show_alt_code_preview();
	void _clear_alt_code_preview();
	void _submit_alt_code();

	void _clear_undo_stack();
	void _clear_redo();
	void _create_undo_state();

	Key _get_menu_action_accelerator(const String &in_action_arg);
	void _generate_context_menu();
	void _update_context_menu();

	String _get_displayed_text() const;
	void _shape();
	void _fit_to_width();
	void _text_changed();
	void _emit_text_change();

	void shift_selection_check_pre(bool);
	void shift_selection_check_post(bool);

	void selection_fill_at_caret();
	void set_scroll_offset(float in_pos_arg);
	float get_scroll_offset() const;

	void set_caret_at_pixel_pos(int in_x_arg);
	Vector2 get_caret_pixel_pos() const;

	void _reset_caret_blink_timer();
	void _toggle_draw_caret();
	void _validate_caret_can_draw();

	void clear_internal();

	void _editor_settings_changed();

	void _swap_current_input_direction();
	void _move_caret_left(bool in_select, bool in_move_by_word = false);
	void _move_caret_right(bool in_select, bool in_move_by_word = false);
	void _move_caret_start(bool in_select);
	void _move_caret_end(bool in_select);
	void _backspace(DeleteSpan in_span);
	void _delete(DeleteSpan in_span);
	void _texture_changed();
	void _play_caret_moved_sound(bool in_valid);

	void _edit(bool in_show_virtual_keyboard = true, bool in_hide_focus = false);
	Point2 _get_right_icon_size(Ref<Texture2D> in_right_icon) const;

	bool _is_showing_placeholder() const;
	bool _is_clear_button_shown() const;
	bool _has_edge_icon() const;
	Ref<Texture2D> _get_edge_icon() const;
	Point2 _get_edge_icon_size() const;
	int _get_text_start_x(const Ref<StyleBox> &in_style, float in_room_after_text) const;
	int _get_caret_text_start_x() const;
	int _get_drawn_text_start_x(const Ref<StyleBox> &in_style) const;
	float _get_caret_edge_x(const CaretInfo &in_caret) const;
	Point2 _get_caret_popup_anchor() const;
	void _scroll_to_show_caret();

	int _get_previous_word_start(int in_column) const;
	int _get_next_word_end(int in_column) const;
	void _move_caret_to(int in_column, bool in_select);
	void _limit_to_max_length(String &io_text);
	void _restore_undo_state();
	void _queue_text_changed(bool in_changed);

	void _on_mouse_button(const Ref<InputEventMouseButton> &in_button);
	void _on_right_press(const Ref<InputEventMouseButton> &in_button);
	void _on_middle_press(const Ref<InputEventMouseButton> &in_button);
	void _on_left_press(const Ref<InputEventMouseButton> &in_button);
	void _on_left_release(const Ref<InputEventMouseButton> &in_button);
	void _on_mouse_motion(const Ref<InputEventMouseMotion> &in_motion);
	void _on_key(const Ref<InputEventKey> &in_key);
	void _start_pointer_selection(const Ref<InputEventMouseButton> &in_button);
	void _select_whole_text();
	void _select_word_at_caret(const Point2 &in_position);
	void _expand_selection_to_words();
	void _copy_selection_to_primary_clipboard();
	bool _handle_clipboard_shortcut(const Ref<InputEvent> &in_event);
	bool _handle_submit_or_cancel_key(const Ref<InputEventKey> &in_key);
	bool _handle_history_key(const Ref<InputEventKey> &in_key);
	bool _handle_delete_key(const Ref<InputEventKey> &in_key);
	bool _handle_caret_key(const Ref<InputEventKey> &in_key);

	void _popup_context_menu(const Point2 &in_screen_position);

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

	void _follow_editor_caret_settings();
	void _apply_editor_caret_settings();
	void _set_window_has_focus(bool in_focused);
	void _advance_caret_blink();
	void _on_focus_enter();
	void _on_focus_exit();
	void _on_os_ime_update();
	void _on_drag_end();

protected:
	bool _is_over_clear_button(const Point2 &in_pos_arg) const;

	virtual void _update_theme_item_cache() override;

	void _notification(int in_what);
	void _validate_property(PropertyInfo &in_property) const;
	static void register_members();

	virtual void unhandled_key_input(const Ref<InputEvent> &in_event) override;
	virtual void gui_input(const Ref<InputEvent> &in_event) override;

	void _accessibility_action_set_selection(const Variant &in_data_arg);
	void _accessibility_action_replace_selected(const Variant &in_data_arg);
	void _accessibility_action_set_value(const Variant &in_data_arg);
	void _accessibility_action_menu(const Variant &in_data_arg);

	virtual String _get_accessibility_name() const override;

public:
	void edit(bool in_hide_focus = false);
	void unedit();
	bool is_editing() const;
	void set_keep_editing_on_text_submit(bool in_enabled);
	bool is_editing_kept_on_text_submit() const;

	bool has_ime_text() const;
	void cancel_ime();
	void apply_ime();

	void set_horizontal_alignment(HorizontalAlignment in_alignment);
	HorizontalAlignment get_horizontal_alignment() const;

	virtual Variant get_drag_data(const Point2 &in_point) override;
	virtual bool can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const override;
	virtual void drop_data(const Point2 &in_point, const Variant &in_data_arg) override;

	virtual CursorShape get_cursor_shape(const Point2 &in_pos_arg) const override;

	void menu_option(int in_option);
	void set_context_menu_enabled(bool in_enable);
	bool is_context_menu_enabled();
	PopupMenu *get_menu() const;
	bool is_menu_visible() const;

	void show_emoji_and_symbol_picker();

	void set_emoji_menu_enabled(bool in_enabled);
	bool is_emoji_menu_enabled() const;

	void set_backspace_deletes_composite_character_enabled(bool in_enabled);
	bool is_backspace_deletes_composite_character_enabled() const;

	void select(int in_from = 0, int in_to = -1);
	void select_all();
	void selection_delete();
	void deselect();
	bool has_selection() const;
	String get_selected_text();
	int get_selection_from_column() const;
	int get_selection_to_column() const;

	void delete_char();
	void delete_text(int in_from_column, int in_to_column);

	void _set_text(String in_text, bool in_emit_signal = false);
	void set_text(String in_text);
	String get_text() const;
	void set_text_with_selection(const String &in_text); // Set text, while preserving selection.

	void set_text_direction(TextDirection in_text_direction);
	TextDirection get_text_direction() const;

	void set_language(const String &in_language);
	String get_language() const;

	void set_draw_control_chars(bool in_draw_control_chars);
	bool get_draw_control_chars() const;

	void set_structured_text_bidi_override(TextSystem::StructuredTextParser in_parser);
	TextSystem::StructuredTextParser get_structured_text_bidi_override() const;

	void set_structured_text_bidi_override_options(const Array &in_args);
	Array get_structured_text_bidi_override_options() const;

	void set_placeholder(String in_text);
	String get_placeholder() const;

	void set_caret_column(int in_column);
	int get_caret_column() const;
	int get_next_composite_character_column(int in_column) const;
	int get_previous_composite_character_column(int in_column) const;

	void set_max_length(int in_max_length);
	int get_max_length() const;

	void insert_text_at_caret(String in_text);
	void clear();

	void set_caret_mid_grapheme_enabled(const bool in_enabled);
	bool is_caret_mid_grapheme_enabled() const;

	bool is_caret_blink_enabled() const;
	void set_caret_blink_enabled(const bool in_enabled);

	float get_caret_blink_interval() const;
	void set_caret_blink_interval(const float in_interval);

	void set_caret_force_displayed(const bool in_enabled);
	bool is_caret_force_displayed() const;

	void copy_text();
	void cut_text();
	void paste_text();
	bool has_undo() const;
	bool has_redo() const;
	void undo();
	void redo();

	void set_editable(bool in_editable);
	bool is_editable() const;

	void set_secret(bool in_secret);
	bool is_secret() const;

	void set_secret_character(const String &in_string_arg);
	String get_secret_character() const;

	virtual Size2 get_minimum_size() const override;

	void set_expand_to_text_length_enabled(bool in_enabled);
	bool is_expand_to_text_length_enabled() const;

	void set_clear_button_enabled(bool in_enabled);
	bool is_clear_button_enabled() const;

	void set_shortcut_keys_enabled(bool in_enabled);
	bool is_shortcut_keys_enabled() const;

	void set_virtual_keyboard_enabled(bool in_enable);
	bool is_virtual_keyboard_enabled() const;

	void set_virtual_keyboard_show_on_focus(bool in_show_on_focus);
	bool get_virtual_keyboard_show_on_focus() const;

	void set_virtual_keyboard_type(VirtualKeyboardType in_type_arg);
	VirtualKeyboardType get_virtual_keyboard_type() const;

	void set_middle_mouse_paste_enabled(bool in_enabled);
	bool is_middle_mouse_paste_enabled() const;

	void set_selecting_enabled(bool in_enabled);
	bool is_selecting_enabled() const;

	void set_deselect_on_focus_loss_enabled(const bool in_enabled);
	bool is_deselect_on_focus_loss_enabled() const;

	void set_drag_and_drop_selection_enabled(const bool in_enabled);
	bool is_drag_and_drop_selection_enabled() const;

	void set_right_icon(const Ref<Texture2D> &in_icon);
	Ref<Texture2D> get_right_icon();

	void set_icon_expand_mode(ExpandMode in_mode);
	ExpandMode get_icon_expand_mode() const;

	void set_right_icon_scale(float in_scale);
	float get_right_icon_scale() const;

	void set_flat(bool in_enabled);
	bool is_flat() const;

	void set_select_all_on_focus(bool in_enabled);
	bool is_select_all_on_focus() const;
	void clear_pending_select_all_on_focus(); // For other controls, e.g. SpinBox.

	virtual bool is_text_field() const override;

	PackedStringArray get_configuration_warnings() const override;

	void show_virtual_keyboard();

	LineEdit(const String &in_placeholder = String());
	~LineEdit();
};

DECLARE_VARIANT_ENUM(LineEdit::MenuItems);
DECLARE_VARIANT_ENUM(LineEdit::VirtualKeyboardType);
DECLARE_VARIANT_ENUM(LineEdit::ExpandMode);
