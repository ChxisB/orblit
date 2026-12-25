/**************************************************************************/
/*  popup_menu.h                                                          */

#pragma once

#include "core/input/shortcut.h"
#include "scene/property_list_helper.h"
#include "scene/resources/text_line.h"
#include "scene/ui/popup.h"
#include "scene/ui/scroll_container.h"
#include "systems/display/native_menu.h"

class LineEdit;
class PanelContainer;
class PopupMenuItems;
class Timer;
class VBoxContainer;

class PopupMenu : public Popup {
	ORBLIT_CLASS(PopupMenu, Popup);

	// The rows control forwards input and tooltips here.
	friend class PopupMenuItems;
	// Both buttons compare against item defaults to decide what to save.
	friend class MenuButton;
	friend class OptionButton;

	static inline PropertyListHelper base_property_helper;
	static HashMap<NativeMenu::SystemMenus, PopupMenu *> system_menus;

	static constexpr float DRAG_THRESHOLD = 8.0f; // Pixels a touch travels before it scrolls.
	static constexpr float CLOSE_SUSPENDED_TIMER_DELAY = 0.5f;
	static constexpr float DEFAULT_GAMEPAD_EVENT_DELAY_MS = 0.5f;
	static constexpr float GAMEPAD_EVENT_REPEAT_RATE_MS = 1.0f / 20;

	struct Item {
		// The label as set, and as shown after translation.
		String text;
		String xl_text;
		String language;
		Control::TextDirection text_direction = Control::TEXT_DIRECTION_AUTO;
		AutoTranslateMode auto_translate_mode = AUTO_TRANSLATE_MODE_INHERIT;

		// Shaped lines, rebuilt when the item is dirty.
		Ref<TextLine> text_buf;
		Ref<TextLine> accel_text_buf;
		bool dirty = true;

		Ref<Texture2D> icon;
		int icon_max_width = 0;
		Color icon_modulate = Color(1, 1, 1, 1);

		// What picking the item does to its mark or state.
		enum {
			CHECKABLE_TYPE_NONE,
			CHECKABLE_TYPE_CHECK_BOX,
			CHECKABLE_TYPE_RADIO_BUTTON,
		} checkable_type = CHECKABLE_TYPE_NONE;
		bool checked = false;
		bool indeterminate = false;
		int max_states = 0;
		int state = 0;

		// Keys that pick the item without opening the menu.
		Key accel = Key::NONE;
		Ref<Shortcut> shortcut;
		bool shortcut_is_global = false;
		bool shortcut_is_disabled = false;
		bool allow_echo = false;

		PopupMenu *submenu = nullptr;
		bool submenu_bound = false; // The native menu already links the submenu.

		int id = 0;
		Variant metadata;
		String tooltip;
		int indent = 0;
		bool separator = false;
		bool disabled = false;
		bool visible = true;

		// Row position and height from the last layout.
		int _ofs_cache = 0;
		int _height_cache = 0;

		mutable RID accessibility_item_element;
		mutable bool accessibility_item_dirty = true;

		[[nodiscard]] Size2 get_icon_size() const { return icon.is_null() ? Size2() : icon->get_size(); }

		Item() {
			text_buf.instantiate();
			accel_text_buf.instantiate();
		}

		// Skips shaping objects for items that only supply default values.
		Item(bool in_dummy) {}
	};

	// The columns every row of the menu shares.
	struct ItemColumns {
		bool rtl = false;
		float width = 0;
		real_t icon = 0;
		real_t check = 0;
		bool has_check_gutter = false;
		bool gutter_compact = false;
	};

	struct ItemRow {
		int index = 0;
		Point2 origin;
		float height = 0;
		Size2 icon_size;
		bool highlighted = false;
	};

	struct TextOutline {
		int size = 0;
		Color color;
	};

	// Where this menu and the opening item are, read before the submenu pops up.
	struct SubmenuAnchor {
		Point2 menu_position;
		Size2 panel_size;
		float item_top = 0;
		float item_height = 0;
		float separation = 0;
	};

	struct SubmenuPlacement {
		Point2 position;
		bool on_left = false;
	};

	// The entity whose zoom the menu follows.
	struct ScaleSource {
		Entity *entity = nullptr;
		bool scales_with_parent = true;
	};

	enum class PickKind {
		PLAIN,
		CHECKABLE,
		MULTISTATE,
	};

	mutable Vector<Item> items;
	PropertyListHelper property_helper;
	HashMap<Ref<Shortcut>, int> shortcut_refcount;

	// Highlight and pick state.
	int mouse_over = -1;
	int prev_mouse_over = -1;
	bool activated_by_keyboard = false;
	BitField<MouseButtonMask> initial_button_mask = MouseButtonMask::NONE;
	bool during_grabbed_click = false;
	bool is_scrolling = false;
	uint64_t popup_time_msec = 0;
	bool hide_on_item_selection = true;
	bool hide_on_checkable_item_selection = true;
	bool hide_on_multistate_item_selection = false;

	// Touch scrolling.
	bool touch_dragging = false;
	Vector2 touch_drag_accum;
	int touch_pressed_item = -1;

	// Held gamepad direction.
	float gamepad_event_delay_ms = DEFAULT_GAMEPAD_EVENT_DELAY_MS;
	bool joypad_event_process = false;

	// The chain of open submenus.
	int submenu_over = -1;
	int this_submenu_index = -1; // The parent row that opened this menu. -1 on the root.
	int active_submenu_index = -1; // The row whose submenu is open. -1 when none is.
	bool is_active_submenu_left = false;
	Vector<Point2> active_submenu_target_line;
	Point2 last_submenu_mouse_position;
	Point2 panel_offset_start;
	List<Rect2> autohide_areas;
	float submenu_timer_popup_delay = 0.2f;
	Timer *submenu_timer = nullptr;

	// Delayed close while the pointer heads for an open submenu.
	Timer *close_suspended_timer = nullptr;
	bool close_was_suspended = false;
	int submenu_mouse_exited_ticks_msec = -1;
	bool mouse_movement_was_tested = false;

	// Typing to search, and the optional search bar.
	bool allow_search = true;
	uint64_t search_time_msec = 0;
	String search_string;
	bool search_bar_enabled = false;
	int search_bar_min_item_count = 0;
	bool search_bar_fuzzy_search_enabled = true;
	int search_bar_fuzzy_search_max_misses = 2;

	// Mirror in the native menu bar.
	RID global_menu;
	RID system_menu;
	NativeMenu::SystemMenus system_menu_id = NativeMenu::INVALID_MENU_ID;
	bool prefer_native = false;

	mutable Rect2i pre_popup_rect; // The window rect before shadow margins.
	bool shrink_height = true;
	bool shrink_width = true;

	PanelContainer *panel = nullptr;
	VBoxContainer *vbox_container = nullptr;
	LineEdit *search_bar = nullptr;
	ScrollContainer *scroll_container = nullptr;
	PopupMenuItems *control = nullptr;
	RID accessibility_scroll_element;

	struct ThemeCache {
		// Menu body, highlight and search bar.
		Ref<StyleBox> panel_style;
		Ref<StyleBox> hover_style;
		Ref<StyleBox> checked_row_style;
		Ref<Texture2D> search;
		int search_bar_separation = 0;

		// Spacing between and inside rows.
		int v_separation = 0;
		int h_separation = 0;
		int indent = 0;
		int item_start_padding = 0;
		int item_end_padding = 0;
		int icon_max_width = 0;
		int gutter_compact = 0;

		// Row text.
		Ref<Font> font;
		int font_size = 0;
		int font_outline_size = 0;
		Color font_color;
		Color font_hover_color;
		Color font_disabled_color;
		Color font_accelerator_color;
		Color font_outline_color;

		// Check and radio marks, then their disabled forms.
		Ref<Texture2D> checked;
		Ref<Texture2D> unchecked;
		Ref<Texture2D> indeterminate;
		Ref<Texture2D> radio_checked;
		Ref<Texture2D> radio_unchecked;
		Ref<Texture2D> checked_disabled;
		Ref<Texture2D> unchecked_disabled;
		Ref<Texture2D> indeterminate_disabled;
		Ref<Texture2D> radio_checked_disabled;
		Ref<Texture2D> radio_unchecked_disabled;

		Ref<Texture2D> submenu;
		Ref<Texture2D> submenu_mirrored;

		// Plain and labeled separators.
		Ref<StyleBox> separator_style;
		Ref<StyleBox> labeled_separator_left;
		Ref<StyleBox> labeled_separator_right;
		Ref<Font> font_separator;
		int font_separator_size = 0;
		int font_separator_outline_size = 0;
		Color font_separator_color;
		Color font_separator_outline_color;

		Ref<AudioStream> focus_sound;
		Ref<AudioStream> item_hovered_sound;
		Ref<AudioStream> item_activated_sound;
		Ref<AudioStream> item_activated_disabled_sound;
	} theme_cache;

	// Item construction and removal.
	Item _make_item(const String &in_label, int in_id_arg, Key in_accel = Key::NONE) const;
	Item _make_shortcut_item(const Ref<Shortcut> &in_shortcut, int in_id_arg, bool in_global);
	void _append_item(const Item &in_item);
	void _add_prepared_item(const Item &in_item);
	void _release_item(Item &out_item);
	void _ref_shortcut(Ref<Shortcut> in_sc);
	void _unref_shortcut(Ref<Shortcut> in_sc);
	void _shortcut_changed();
	bool _set_item_accelerator(int in_index, const Ref<InputEventKey> &in_ie);
	void _set_item_checkable_type(int in_index, int in_checkable_type);
	int _get_item_checkable_type(int in_index) const;

	// Refresh after a change.
	void _menu_changed();
	void _layout_changed();
	void _rows_changed();
	void _refresh_rows();
	void _set_hovered_item(int in_index);
	void _retranslate_item(int in_index);
	void _retranslate_items();
	void _apply_theme();
	String _atr(int in_idx_arg, const String &in_text) const;

	// Measuring.
	String _get_accel_text(const Item &in_item) const;
	bool _has_accelerator(const Item &in_item) const;
	Size2 _get_item_icon_size(int in_idx_arg) const;
	int _get_item_height(int in_idx_arg) const;
	int _get_items_total_height() const;
	Size2 _get_items_minimum_size() const;
	Size2 _get_shadow_margin() const;
	void _shape_item(int in_idx_arg) const;
	int _get_mouse_over(const Point2 &in_over) const;

	// Drawing.
	ItemColumns _measure_item_columns() const;
	Texture2D *_get_check_mark(const Item &in_item) const;
	real_t _get_label_indent(const ItemColumns &in_columns) const;
	void _draw_items();
	void _draw_item_row(const ItemColumns &in_columns, const ItemRow &in_row);
	void _draw_separator(const ItemColumns &in_columns, const ItemRow &in_row, const Point2 &in_cursor);
	void _draw_separator_line(const Ref<StyleBox> &in_style, const Point2 &in_position, float in_length, float in_row_height);
	void _draw_separator_content(const ItemColumns &in_columns, const ItemRow &in_row, const Point2 &in_cursor);
	void _draw_regular_content(const ItemColumns &in_columns, const ItemRow &in_row, const Point2 &in_cursor);
	void _draw_check_mark(const ItemColumns &in_columns, const ItemRow &in_row, const Point2 &in_cursor);
	void _draw_item_icon(const ItemColumns &in_columns, const ItemRow &in_row, const Point2 &in_cursor, real_t in_lead);
	void _draw_submenu_arrow(const ItemColumns &in_columns, const ItemRow &in_row, const Point2 &in_cursor);
	void _draw_item_label(const ItemColumns &in_columns, const ItemRow &in_row, const Point2 &in_cursor);
	void _draw_item_accelerator(const ItemColumns &in_columns, const ItemRow &in_row, const Point2 &in_cursor);
	void _draw_text_line(const Ref<TextLine> &in_line, const Point2 &in_position, const TextOutline &in_outline, const Color &in_color);

	// Window and lifecycle.
	ScaleSource _find_scale_source() const;
	float _get_popup_scale(Entity *in_source) const;
	void _fit_to_contents(float in_scale);
	void _update_shadow_offsets() const;
	void _forget_popup_rect_if_resized();
	void _restore_popup_rect();
	void _on_entered_stage();
	void _on_popped_up();
	void _on_shown();
	void _on_hidden();
	void _close_pressed();
	void _close_if_pointer_left_area();

	// Submenus.
	void _activate_submenu(int in_over, bool in_by_keyboard = false);
	SubmenuAnchor _measure_submenu_anchor(int in_over) const;
	SubmenuPlacement _get_submenu_placement(const SubmenuAnchor &in_anchor, const PopupMenu *in_submenu) const;
	void _focus_first_enabled_item();
	void _register_safe_rect(PopupMenu *in_submenu) const;
	void _set_submenu_target_line(const PopupMenu *in_submenu);
	void _add_submenu_autohide_areas(PopupMenu *in_submenu, const SubmenuAnchor &in_anchor) const;
	bool _is_in_autohide_area(const Point2 &in_position) const;
	bool _try_leave_submenu(const Point2 &in_position);
	bool _try_hover_submenu_item(int in_over, const Point2 &in_position);
	bool _try_close_nested_submenu(PopupMenu *in_submenu);
	bool _is_mouse_moving_toward_submenu(const Vector2 &in_relative, bool in_is_submenu_left, const Vector2 &in_mouse_position, const Vector<Point2> &in_active_submenu_target_line) const;
	void _cancel_submenu_close();
	void _close_unless_approaching(PopupMenu *in_parent, const Point2 &in_pointer);
	void _close_or_suspend();
	void _close_suspended_timeout();
	void _submenu_timeout();
	void _submenu_hidden();
	PopupMenu *_get_submenu_at(int in_index) const;
	void _hide_submenus();

	// Input.
	bool _handle_action_press(const Ref<InputEvent> &in_event, bool in_is_joypad);
	bool _try_start_gamepad_repeat(const Ref<InputEvent> &in_event, const StringName &in_action);
	bool _try_repeat_gamepad_move();
	void _repeat_focus_step(int in_step);
	bool _try_step_out(const Ref<InputEvent> &in_event);
	bool _try_step_into_submenu(const Ref<InputEvent> &in_event);
	bool _try_forward_to_menu_bar(const Ref<InputEvent> &in_event);
	void _input_from_window_internal(const Ref<InputEvent> &in_event);
	void _handle_pointer_event(const Ref<InputEvent> &in_event);
	void _handle_mouse_button(const Ref<InputEventMouseButton> &in_button, const Rect2 &in_area);
	void _handle_mouse_motion(const Ref<InputEventMouseMotion> &in_motion, const Rect2 &in_area);
	void _handle_touch(const Ref<InputEventScreenTouch> &in_touch, const Rect2 &in_area);
	void _handle_drag(const Ref<InputEventScreenDrag> &in_drag);
	void _mouse_over_update(const Point2 &in_over);
	Rect2 _get_item_clickable_area() const;
	bool _try_close_outside_panel(const Point2 &in_position);
	int _try_press_at(const Point2 &in_position, const Rect2 &in_area);
	void _release_click(const Point2 &in_position, const Rect2 &in_area);
	void _release_touch(const Point2 &in_position, const Rect2 &in_area);
	void _accessibility_action_click(const Variant &in_data_arg, int in_idx_arg);

	// Focus and picking.
	bool _is_item_selectable(int in_index) const;
	bool _can_press_item(int in_index) const;
	int _find_selectable_item(int in_from, int in_to, int in_step) const;
	int _find_wrapping_item(int in_step) const;
	bool _highlight_first_available_item(int in_from = 0, int in_to = -1, bool in_reversed = false);
	void _move_focus_to(int in_index);
	void _highlight_item(int in_index);
	void _focus_next_item();
	void _focus_previous_item();
	void _accept_focused_item();
	void _open_or_activate(int in_index);
	void _play_activation_sound(int in_index);
	PickKind _get_pick_kind(int in_index) const;
	bool _closes_on_pick(PickKind in_kind) const;
	bool _is_triggered_by(int in_index, const Ref<InputEvent> &in_event, bool in_for_global_only) const;

	// Search.
	void _search_by_typing(const Ref<InputEventKey> &in_key);
	void _extend_search_string(char32_t in_typed);
	void _focus_next_match();
	void _update_search_bar_visibility();
	void _search_bar_text_changed(const String &in_new_text);
	void _search_bar_focus_entered();
	void _return_focus_to_search_bar();
	void _reset_search_bar();
	void _filter_items(const String &in_query);
	bool _has_visible_item() const;
	void _show_all_items();
	void _reveal_item(int in_index);

	// Native menu mirror.
	bool _is_edited_in_editor() const;
	RID _create_global_menu();
	void _native_popup(const Rect2i &in_rect_arg);
	int _add_native_entry(int in_index);
	void _mirror_new_item(int in_index);
	void _mirror_bound_item(int in_index);
	void _bind_submenu(int in_index);
	void _hide_native_submenu(int in_index);
	void _link_native_submenu(int in_native_index, PopupMenu *in_submenu);
	bool _has_usable_shortcut(const Item &in_item) const;
	void _set_native_shortcut(int in_native_index, const Item &in_item);
	void _set_native_accelerator(int in_native_index, const Item &in_item);
	void _set_native_checkable(int in_native_index, const Item &in_item);
	void _clear_native_items();

	// Accessibility tree.
	void _drop_accessibility_elements();
	void _update_accessibility();
	void _update_item_elements();
	void _describe_item(int in_index, const Rect2 &in_bounds, int in_position);

protected:
	void _notification(int in_what);
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const { return property_helper.property_get_value(in_name_arg, out_ret); }
	void _get_property_list(List<PropertyInfo> *in_list_arg) const { property_helper.get_property_list(in_list_arg); }
	bool _property_can_revert(const StringName &in_name_arg) const { return property_helper.property_can_revert(in_name_arg); }
	bool _property_get_revert(const StringName &in_name_arg, Variant &out_property) const { return property_helper.property_get_revert(in_name_arg, out_property); }
	static void register_members();

	Size2 _get_contents_minimum_size() const override;
	void _pre_popup(const Size2i &in_size_arg) override;
	Rect2i _popup_adjust_rect() const override;
	void _popup_base(const Rect2i &in_bounds_arg = Rect2i()) override;
	void _input_from_window(const Ref<InputEvent> &in_event) override;
	void add_child_notify(Entity *in_child) override;
	void remove_child_notify(Entity *in_child) override;
	String _get_accessibility_name() const override;

public:
	// The POT scene parser reads saved item properties in groups of this size.
	static const int ITEM_PROPERTY_SIZE = 10;

	RID get_focused_accessibility_element() const override;
	void _parent_focused() override;
	void set_visible(bool in_visible) override;
#ifdef TOOLS_ENABLED
	PackedStringArray get_configuration_warnings() const override;
#endif

	RID bind_global_menu();
	void unbind_global_menu();
	[[nodiscard]] bool is_system_menu() const;
	[[nodiscard]] bool is_native_menu() const;
	void set_system_menu(NativeMenu::SystemMenus in_system_menu_id);
	[[nodiscard]] NativeMenu::SystemMenus get_system_menu() const { return system_menu_id; }

	void add_item(const String &in_label, int in_id_arg = -1, Key in_accel = Key::NONE);
	void add_icon_item(const Ref<Texture2D> &in_icon, const String &in_label, int in_id_arg = -1, Key in_accel = Key::NONE);
	void add_check_item(const String &in_label, int in_id_arg = -1, Key in_accel = Key::NONE);
	void add_icon_check_item(const Ref<Texture2D> &in_icon, const String &in_label, int in_id_arg = -1, Key in_accel = Key::NONE);
	void add_radio_check_item(const String &in_label, int in_id_arg = -1, Key in_accel = Key::NONE);
	void add_icon_radio_check_item(const Ref<Texture2D> &in_icon, const String &in_label, int in_id_arg = -1, Key in_accel = Key::NONE);

	void add_multistate_item(const String &in_label, int in_max_states, int in_default_state = 0, int in_id_arg = -1, Key in_accel = Key::NONE);

	void add_shortcut(const Ref<Shortcut> &in_shortcut, int in_id_arg = -1, bool in_global = false, bool in_allow_echo = false);
	void add_icon_shortcut(const Ref<Texture2D> &in_icon, const Ref<Shortcut> &in_shortcut, int in_id_arg = -1, bool in_global = false, bool in_allow_echo = false);
	void add_check_shortcut(const Ref<Shortcut> &in_shortcut, int in_id_arg = -1, bool in_global = false);
	void add_icon_check_shortcut(const Ref<Texture2D> &in_icon, const Ref<Shortcut> &in_shortcut, int in_id_arg = -1, bool in_global = false);
	void add_radio_check_shortcut(const Ref<Shortcut> &in_shortcut, int in_id_arg = -1, bool in_global = false);
	void add_icon_radio_check_shortcut(const Ref<Texture2D> &in_icon, const Ref<Shortcut> &in_shortcut, int in_id_arg = -1, bool in_global = false);

	void add_submenu_entity_item(const String &in_label, PopupMenu *in_submenu, int in_id_arg = -1);

	void set_item_text(int in_idx_arg, const String &in_text);

	void set_item_text_direction(int in_idx_arg, Control::TextDirection in_text_direction);
	void set_item_language(int in_idx_arg, const String &in_language);
	void set_item_auto_translate_mode(int in_idx_arg, AutoTranslateMode in_mode);
	void set_item_icon(int in_idx_arg, const Ref<Texture2D> &in_icon);
	void set_item_icon_max_width(int in_idx_arg, int in_width_arg);
	void set_item_icon_modulate(int in_idx_arg, const Color &in_modulate);
	void set_item_checked(int in_idx_arg, bool in_checked);
	void set_item_indeterminate(int in_idx_arg, bool in_indeterminate);
	void set_item_id(int in_idx_arg, int in_id_arg);
	void set_item_accelerator(int in_idx_arg, Key in_accel);
	void set_item_metadata(int in_idx_arg, const Variant &in_meta);
	void set_item_disabled(int in_idx_arg, bool in_disabled);
	void set_item_submenu_entity(int in_idx_arg, PopupMenu *in_submenu);
	void set_item_as_separator(int in_idx_arg, bool in_separator);
	void set_item_as_checkable(int in_idx_arg, bool in_checkable);
	void set_item_as_radio_checkable(int in_idx_arg, bool in_radio_checkable);
	void set_item_tooltip(int in_idx_arg, const String &in_tooltip);
	void set_item_shortcut(int in_idx_arg, const Ref<Shortcut> &in_shortcut, bool in_global = false);
	void set_item_indent(int in_idx_arg, int in_indent_arg);
	void set_item_max_states(int in_idx_arg, int in_max_states);
	void set_item_multistate(int in_idx_arg, int in_state_arg);
	void toggle_item_multistate(int in_idx_arg);
	void set_item_shortcut_disabled(int in_idx_arg, bool in_disabled);
	void set_item_index(int in_idx_arg, int in_target_idx);

	void toggle_item_checked(int in_idx_arg);

	String get_item_text(int in_idx_arg) const;
	String get_item_xl_text(int in_idx_arg) const;
	Control::TextDirection get_item_text_direction(int in_idx_arg) const;
	String get_item_language(int in_idx_arg) const;
	AutoTranslateMode get_item_auto_translate_mode(int in_idx_arg) const;
	int get_item_idx_from_text(const String &text) const;
	Ref<Texture2D> get_item_icon(int in_idx_arg) const;
	int get_item_icon_max_width(int in_idx_arg) const;
	Color get_item_icon_modulate(int in_idx_arg) const;
	bool is_item_checked(int in_idx_arg) const;
	bool is_item_indeterminate(int in_idx_arg) const;
	int get_item_id(int in_idx_arg) const;
	int get_item_index(int in_id_arg) const;
	Key get_item_accelerator(int in_idx_arg) const;
	Variant get_item_metadata(int in_idx_arg) const;
	bool is_item_disabled(int in_idx_arg) const;
	PopupMenu *get_item_submenu_entity(int in_idx_arg) const;
	bool is_item_separator(int in_idx_arg) const;
	bool is_item_checkable(int in_idx_arg) const;
	bool is_item_radio_checkable(int in_idx_arg) const;
	bool is_item_shortcut_disabled(int in_idx_arg) const;
	bool is_item_shortcut_global(int in_idx_arg) const;
	String get_item_tooltip(int in_idx_arg) const;
	Ref<Shortcut> get_item_shortcut(int in_idx_arg) const;
	int get_item_indent(int in_idx_arg) const;
	int get_item_max_states(int in_idx_arg) const;
	int get_item_state(int in_idx_arg) const;

	void set_focused_item(int in_idx_arg);
	[[nodiscard]] int get_focused_item() const { return mouse_over; }

	void set_item_count(int in_count);
	[[nodiscard]] int get_item_count() const { return items.size(); }

	void set_prefer_native_menu(bool in_enabled);
	[[nodiscard]] bool is_prefer_native_menu() const { return prefer_native; }

	void set_search_bar_enabled(bool in_enabled);
	[[nodiscard]] bool is_search_bar_enabled() const { return search_bar_enabled; }

	void set_search_bar_min_item_count(int in_count);
	[[nodiscard]] int get_search_bar_min_item_count() const { return search_bar_min_item_count; }

	void set_search_bar_fuzzy_search_enabled(bool in_enabled) { search_bar_fuzzy_search_enabled = in_enabled; }
	[[nodiscard]] bool is_search_bar_fuzzy_search_enabled() const { return search_bar_fuzzy_search_enabled; }

	void set_search_bar_fuzzy_search_max_misses(int in_max_misses);
	[[nodiscard]] int get_search_bar_fuzzy_search_max_misses() const { return search_bar_fuzzy_search_max_misses; }

	void scroll_to_item(int in_idx_arg);

	bool activate_item_by_event(const Ref<InputEvent> &in_event, bool in_for_global_only = false);
	void activate_item(int in_idx_arg);

	void _about_to_popup();
	void _about_to_close();

	void remove_item(int in_idx_arg);

	void add_separator(const String &in_text = String(), int in_id_arg = -1);

	void clear(bool in_free_submenus = true);

	void add_autohide_area(const Rect2 &in_area) { autohide_areas.push_back(in_area); }
	void clear_autohide_areas() { autohide_areas.clear(); }

	// Whether picking a plain, checkable or multistate item closes the menu.
	void set_hide_on_item_selection(bool in_enabled) { hide_on_item_selection = in_enabled; }
	[[nodiscard]] bool is_hide_on_item_selection() const { return hide_on_item_selection; }
	void set_hide_on_checkable_item_selection(bool in_enabled) { hide_on_checkable_item_selection = in_enabled; }
	[[nodiscard]] bool is_hide_on_checkable_item_selection() const { return hide_on_checkable_item_selection; }
	void set_hide_on_multistate_item_selection(bool in_enabled) { hide_on_multistate_item_selection = in_enabled; }
	[[nodiscard]] bool is_hide_on_multistate_item_selection() const { return hide_on_multistate_item_selection; }

	void set_submenu_popup_delay(float in_time);
	[[nodiscard]] float get_submenu_popup_delay() const;

	void set_allow_search(bool in_allow) { allow_search = in_allow; }
	[[nodiscard]] bool get_allow_search() const { return allow_search; }

	void set_shrink_height(bool in_shrink) { shrink_height = in_shrink; }
	[[nodiscard]] bool get_shrink_height() const { return shrink_height; }
	void set_shrink_width(bool in_shrink) { shrink_width = in_shrink; }
	[[nodiscard]] bool get_shrink_width() const { return shrink_width; }

	PopupMenu();
	~PopupMenu() override;
};

// Draws nothing itself. The menu paints its rows onto this scrolled control.
class PopupMenuItems final : public Control {
	ORBLIT_CLASS(PopupMenuItems, Control);

	PopupMenu *popup = nullptr;

public:
	explicit PopupMenuItems(PopupMenu *in_popup) :
			popup(in_popup) {}

	RID get_focused_accessibility_element() const override;
	void gui_input(const Ref<InputEvent> &in_event) override;
	String get_tooltip(const Point2 &in_pos_arg) const override;
};
