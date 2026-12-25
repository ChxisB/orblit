/**************************************************************************/
/*  item_list.h                                                           */

#pragma once

#include "scene/property_list_helper.h"
#include "scene/resources/text_paragraph.h"
#include "scene/ui/control.h"
#include "scene/ui/scroll_bar.h"

class ItemList : public Control {
	ORBLIT_CLASS(ItemList, Control);

public:
	enum IconMode {
		ICON_MODE_TOP,
		ICON_MODE_LEFT
	};

	enum SelectMode {
		SELECT_SINGLE,
		SELECT_MULTI,
		SELECT_TOGGLE,
	};

	enum ScrollHintMode {
		SCROLL_HINT_MODE_DISABLED,
		SCROLL_HINT_MODE_BOTH,
		SCROLL_HINT_MODE_TOP,
		SCROLL_HINT_MODE_BOTTOM,
	};

private:
	struct Item {
		mutable RID accessibility_item_element;
		mutable bool accessibility_item_dirty = true;

		Ref<Texture2D> icon;
		bool icon_transposed = false;
		Rect2i icon_region;
		Color icon_modulate = Color(1, 1, 1, 1);
		Ref<Texture2D> tag_icon;
		String text;
		String xl_text;
		Ref<TextParagraph> text_buf;
		String language;
		TextDirection text_direction = TEXT_DIRECTION_AUTO;
		AutoTranslateMode auto_translate_mode = AUTO_TRANSLATE_MODE_INHERIT;

		bool selectable = true;
		bool selected = false;
		bool disabled = false;
		bool tooltip_enabled = true;
		Variant metadata;
		String tooltip;
		Color custom_fg;
		Color custom_bg = Color(0.0, 0.0, 0.0, 0.0);

		int column = 0;
		Rect2 rect_cache;
		Rect2 min_rect_cache;

		Size2 get_icon_size() const;

		bool operator<(const Item &in_another) const { return text < in_another.text; }

		Item() {
			text_buf.instantiate();
		}

		Item(bool in_dummy) {}
	};
	RID accessibility_scroll_element;

	static inline PropertyListHelper base_property_helper;
	PropertyListHelper property_helper;

	int current = -1;
	int hovered = -1;
	int prev_hovered = -1;
	int shift_anchor = -1;

	bool shape_changed = true;

	bool ensure_selected_visible = false;
	bool same_column_width = false;
	bool allow_search = true;

	bool auto_width = false;
	float auto_width_value = 0.0;

	bool auto_height = false;
	float auto_height_value = 0.0;

	bool wraparound_items = true;

	Vector<Item> items;
	Vector<int> separators;

	SelectMode select_mode = SELECT_SINGLE;
	IconMode icon_mode = ICON_MODE_LEFT;
	VScrollBar *scroll_bar_v = nullptr;
	HScrollBar *scroll_bar_h = nullptr;
	TextSystem::OverrunBehavior text_overrun_behavior = TextSystem::OVERRUN_TRIM_ELLIPSIS;

	ScrollHintMode scroll_hint_mode = SCROLL_HINT_MODE_DISABLED;
	bool tile_scroll_hint = false;

	uint64_t search_time_msec = 0;
	String search_string;

	int current_columns = 1;
	int fixed_column_width = 0;
	int max_text_lines = 1;
	int max_columns = 1;

	Size2 fixed_icon_size;
	Size2 fixed_tag_icon_size;

	int defer_select_single = -1;
	bool allow_rmb_select = false;
	bool allow_reselect = false;

	real_t icon_scale = 1.0;

	bool do_autoscroll_to_bottom = false;

protected:
	// The parts of one item of a grid, in the list's own coordinates.
	struct ItemTile {
		int index = -1;
		Rect2 icon_box;
		Rect2 label_box;
	};

	// A subclass draws behind an item of a grid, and places its tag.
	virtual void _draw_tile_backdrop(const ItemTile &in_tile) {}
	virtual void _draw_tile_badge(const ItemTile &in_tile, const Ref<Texture2D> &in_tag, const Rect2 &in_default) { draw_texture_rect(in_tag, in_default); }

private:
	// What one redraw needs about the view.
	struct DrawFrame {
		Size2 size;
		Vector2 origin;
		Rect2 clip;
		int item_width = 0;
		bool rtl = false;
	};

	// How one attempt at laying out the rows went.
	struct RowPass {
		bool fits = true;
		int width = 0;
		int row_height = 0;
		int open_columns = 0;
		real_t row_top = 0;
	};

	struct ScrollRange {
		float h_page = 0;
		float h_max = 0;
		float v_page = 0;
		float v_max = 0;
	};

	bool _wraps_text() const;
	void _apply_break_flags(const Item &in_item) const;
	void _request_layout();
	void _items_changed();
	void _set_selected(int in_idx_arg, bool in_selected);
	bool _can_select(int in_idx_arg) const;
	void _free_accessibility_element(int in_idx_arg);

	void _play_select_sound(int in_idx_arg);
	void _emit_item_clicked(int in_idx_arg, const Ref<InputEventMouseButton> &in_button);
	bool _try_finish_deferred_select(const Ref<InputEventMouseButton> &in_button);
	void _hover_item_at(const Point2 &in_pos_arg);
	bool _try_press_item(const Ref<InputEventMouseButton> &in_button);
	void _press_item(int in_idx_arg, const Ref<InputEventMouseButton> &in_button);
	void _select_range_to(int in_idx_arg, const Ref<InputEventMouseButton> &in_button);
	void _press_one_item(int in_idx_arg, const Ref<InputEventMouseButton> &in_button);
	void _toggle_pressed_item(int in_idx_arg);
	void _click_item(int in_idx_arg, const Ref<InputEventMouseButton> &in_button);
	bool _try_scroll_with_wheel(const Ref<InputEventMouseButton> &in_button);
	void _pan_by_gesture(const Ref<InputEvent> &in_event);

	void _handle_action(const Ref<InputEvent> &in_event);
	bool _try_open_item_menu(const Ref<InputEvent> &in_event);
	bool _try_vertical_action(const Ref<InputEvent> &in_event);
	bool _try_horizontal_action(const Ref<InputEvent> &in_event);
	bool _try_extend_selection(const Ref<InputEvent> &in_event, const StringName &in_action, int in_to);
	void _go_to_item(int in_idx_arg);
	int _next_selectable(int in_from, int in_step) const;
	int _next_in_row(int in_from, int in_step) const;
	void _step_to(int in_idx_arg);
	bool _try_jump_to_match(int in_from, int in_step);
	void _move_up();
	void _move_down();
	void _move_left();
	void _move_right();
	void _jump_page(int in_direction);
	void _toggle_current();
	void _activate_current();
	int _find_typed_match() const;
	void _search_by_typing(const Ref<InputEvent> &in_event);

	void _forget_accessibility_elements();
	void _update_accessibility();
	void _describe_accessibility_list(const RID &in_list);
	void _place_accessibility_scroller(const RID &in_list);
	void _update_accessibility_item(int in_idx_arg);
	void _retranslate_items();
	void _reshape_items();

	int _scroll_bar_margin(int in_themed, Side in_side) const;
	void _place_scroll_bars();
	void _reveal_current_item();
	DrawFrame _draw_frame() const;
	void _draw_list();
	void _draw_separators(const DrawFrame &in_frame);
	int _first_item_below(real_t in_top) const;
	void _draw_items(const DrawFrame &in_frame);
	void _draw_cursor(const DrawFrame &in_frame, Rect2 in_area);
	void _draw_item(const DrawFrame &in_frame, int in_idx_arg, const Rect2 &in_area);
	Ref<StyleBox> _item_style(int in_idx_arg) const;
	Color _item_text_color(int in_idx_arg) const;
	Size2 _shown_icon_size(const Item &in_item) const;
	Rect2 _mirrored(const DrawFrame &in_frame, Rect2 in_rect) const;
	Rect2 _icon_box(const DrawFrame &in_frame, const Item &in_item, const Size2 &in_icon_size) const;
	Vector2 _label_offset(const Item &in_item, const Size2 &in_icon_size) const;
	Rect2 _label_box_below(const DrawFrame &in_frame, const Item &in_item, Vector2 in_offset) const;
	ItemTile _item_tile(const DrawFrame &in_frame, int in_idx_arg, const Size2 &in_icon_size) const;
	void _draw_item_art(const DrawFrame &in_frame, int in_idx_arg, const Size2 &in_icon_size);
	Rect2 _icon_target(const DrawFrame &in_frame, const Item &in_item, const Size2 &in_icon_size) const;
	void _draw_item_icon(const DrawFrame &in_frame, const Item &in_item, const Size2 &in_icon_size);
	Rect2 _tag_target(const DrawFrame &in_frame, const Item &in_item) const;
	void _draw_item_text(const DrawFrame &in_frame, int in_idx_arg, const Size2 &in_icon_size);
	void _draw_text_below_icon(const DrawFrame &in_frame, const Item &in_item, Vector2 in_offset, const Color &in_color);
	void _draw_text_beside_icon(const DrawFrame &in_frame, const Item &in_item, Vector2 in_offset, const Size2 &in_icon_size, const Color &in_color);
	bool _has_text_room(const DrawFrame &in_frame, const Item &in_item, const Size2 &in_icon_size) const;
	void _draw_text_outline(const Item &in_item, const Vector2 &in_position);
	void _draw_scroll_hints();
	void _draw_focus_outline(Size2 in_size);

	Size2 _measure_item(const Item &in_item) const;
	void _add_label_size(const Item &in_item, Size2 &io_content) const;
	float _size_items();
	void _set_row_height(int in_last, int in_count, int in_height);
	RowPass _place_rows(int in_fit_width, float in_widest);
	ScrollRange _scroll_range(const Size2 &in_size, const RowPass &in_pass) const;
	void _apply_vertical_range(const ScrollRange &in_range, int in_bar_width);
	void _apply_horizontal_range(const ScrollRange &in_range);
	void _apply_row_pass(const RowPass &in_pass);
	Rect2 _hit_rect(int in_idx_arg) const;

	void _scroll_changed(double);
	void _shape_text(int in_idx_arg);
	void _mouse_exited();
	void _shift_range_select(int in_from, int in_to);

	int _get_available_item_width() const;

	String _atr(int in_idx_arg, const String &in_text) const;

protected:
	struct ThemeCache {
		int h_separation = 0;
		int v_separation = 0;
		int scrollbar_margin_left = -1;
		int scrollbar_margin_top = -1;
		int scrollbar_margin_right = -1;
		int scrollbar_margin_bottom = -1;
		int scrollbar_h_separation = 0;

		Ref<StyleBox> panel_style;
		Ref<StyleBox> focus_style;

		Ref<Font> font;
		int font_size = 0;
		Color font_color;
		Color font_hovered_color;
		Color font_hovered_selected_color;
		Color font_selected_color;
		int font_outline_size = 0;
		Color font_outline_color;
		Color font_disabled_color;
		Color font_disabled_hovered_color;

		int line_separation = 0;
		int icon_margin = 0;
		Ref<StyleBox> hovered_style;
		Ref<StyleBox> hovered_selected_style;
		Ref<StyleBox> hovered_selected_focus_style;
		Ref<StyleBox> selected_style;
		Ref<StyleBox> selected_focus_style;
		Ref<StyleBox> cursor_style;
		Ref<StyleBox> cursor_focus_style;
		Ref<StyleBox> disabled_style;
		Ref<StyleBox> disabled_hovered_style;
		Color guide_color;

		Ref<Texture2D> scroll_hint;
		Color scroll_hint_color;

		Ref<AudioStream> focus_sound;
		Ref<AudioStream> item_hovered_sound;
		Ref<AudioStream> item_selected_sound;
		Ref<AudioStream> item_selected_disabled_sound;
	} theme_cache;

	void _notification(int in_what);
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const { return property_helper.property_get_value(in_name_arg, out_ret); }
	void _get_property_list(List<PropertyInfo> *in_list_arg) const { property_helper.get_property_list(in_list_arg); }
	bool _property_can_revert(const StringName &in_name_arg) const { return property_helper.property_can_revert(in_name_arg); }
	bool _property_get_revert(const StringName &in_name_arg, Variant &out_property) const { return property_helper.property_get_revert(in_name_arg, out_property); }
	static void register_members();

	void _accessibility_action_scroll_set(const Variant &in_data_arg);
	void _accessibility_action_scroll_up(const Variant &in_data_arg);
	void _accessibility_action_scroll_down(const Variant &in_data_arg);
	void _accessibility_action_scroll_left(const Variant &in_data_arg);
	void _accessibility_action_scroll_right(const Variant &in_data_arg);
	void _accessibility_action_scroll_into_view(const Variant &in_data_arg, int in_index);
	void _accessibility_action_focus(const Variant &in_data_arg, int in_index);
	void _accessibility_action_blur(const Variant &in_data_arg, int in_index);

public:
	virtual RID get_focused_accessibility_element() const override;

	virtual void gui_input(const Ref<InputEvent> &in_event) override;

	int add_item(const String &in_item, const Ref<Texture2D> &in_texture = Ref<Texture2D>(), bool in_selectable = true);
	int add_icon_item(const Ref<Texture2D> &in_item, bool in_selectable = true);

	void set_item_text(int in_idx_arg, const String &in_text);
	String get_item_text(int in_idx_arg) const;

	void set_item_text_direction(int in_idx_arg, TextDirection in_text_direction);
	TextDirection get_item_text_direction(int in_idx_arg) const;

	void set_item_language(int in_idx_arg, const String &in_language);
	String get_item_language(int in_idx_arg) const;

	void set_item_auto_translate_mode(int in_idx_arg, AutoTranslateMode in_mode);
	AutoTranslateMode get_item_auto_translate_mode(int in_idx_arg) const;

	void set_item_icon(int in_idx_arg, const Ref<Texture2D> &in_icon);
	Ref<Texture2D> get_item_icon(int in_idx_arg) const;

	void set_item_icon_transposed(int in_idx_arg, const bool transposed);
	bool is_item_icon_transposed(int in_idx_arg) const;

	void set_item_icon_region(int in_idx_arg, const Rect2 &in_region_arg);
	Rect2 get_item_icon_region(int in_idx_arg) const;

	void set_item_icon_modulate(int in_idx_arg, const Color &in_modulate);
	Color get_item_icon_modulate(int in_idx_arg) const;

	void set_item_selectable(int in_idx_arg, bool in_selectable);
	bool is_item_selectable(int in_idx_arg) const;

	void set_item_disabled(int in_idx_arg, bool in_disabled);
	bool is_item_disabled(int in_idx_arg) const;

	void set_item_metadata(int in_idx_arg, const Variant &in_metadata);
	Variant get_item_metadata(int in_idx_arg) const;

	void set_item_tag_icon(int in_idx_arg, const Ref<Texture2D> &in_tag_icon);

	void set_item_tooltip_enabled(int in_idx_arg, const bool in_enabled);
	bool is_item_tooltip_enabled(int in_idx_arg) const;

	void set_item_tooltip(int in_idx_arg, const String &in_tooltip);
	String get_item_tooltip(int in_idx_arg) const;

	void set_item_custom_bg_color(int in_idx_arg, const Color &in_custom_bg_color);
	Color get_item_custom_bg_color(int in_idx_arg) const;

	void set_item_custom_fg_color(int in_idx_arg, const Color &in_custom_fg_color);
	Color get_item_custom_fg_color(int in_idx_arg) const;

	Rect2 get_item_rect(int in_idx_arg, bool in_expand = true) const;

	void set_text_overrun_behavior(TextSystem::OverrunBehavior in_behavior);
	TextSystem::OverrunBehavior get_text_overrun_behavior() const;

	void select(int in_idx_arg, bool in_single = true);
	void deselect(int in_idx_arg);
	void deselect_all();
	bool is_selected(int in_idx_arg) const;
	Vector<int> get_selected_items();
	bool is_anything_selected();

	void set_current(int in_current);
	int get_current() const;

	void move_item(int in_from_idx, int in_to_idx);

	void set_item_count(int in_count);
	int get_item_count() const;
	void remove_item(int in_idx_arg);

	void clear();

	void set_fixed_column_width(int in_size_arg);
	int get_fixed_column_width() const;

	void set_same_column_width(bool in_enable);
	bool is_same_column_width() const;

	void set_max_text_lines(int in_lines);
	int get_max_text_lines() const;

	void set_max_columns(int in_amount);
	int get_max_columns() const;

	void set_select_mode(SelectMode in_mode);
	SelectMode get_select_mode() const;

	void set_icon_mode(IconMode in_mode);
	IconMode get_icon_mode() const;

	void set_fixed_icon_size(const Size2i &in_size_arg);
	Size2i get_fixed_icon_size() const;

	void set_fixed_tag_icon_size(const Size2i &in_size_arg);

	void set_allow_rmb_select(bool in_allow);
	bool get_allow_rmb_select() const;

	void set_allow_reselect(bool in_allow);
	bool get_allow_reselect() const;

	void set_allow_search(bool in_allow);
	bool get_allow_search() const;

	void ensure_current_is_visible();
	void center_on_current(bool in_center_verically = true, bool in_center_horizontally = true);

	void sort_items_by_text();
	int find_metadata(const Variant &in_metadata) const;

	virtual String get_tooltip(const Point2 &in_pos_arg) const override;
	virtual AutoTranslateMode get_tooltip_auto_translate_mode_at(const Point2 &in_at) const override;
	int get_item_at_position(const Point2 &in_pos_arg, bool in_exact = false) const;
	bool is_pos_at_end_of_items(const Point2 &in_pos_arg) const;

	void set_icon_scale(real_t in_scale);
	real_t get_icon_scale() const;

	void set_auto_width(bool in_enable);
	bool has_auto_width() const;

	void set_auto_height(bool in_enable);
	bool has_auto_height() const;

	void set_wraparound_items(bool in_enable);
	bool has_wraparound_items() const;

	Size2 get_minimum_size() const override;

	void set_autoscroll_to_bottom(const bool in_enable);

	void force_update_list_size();

	VScrollBar *get_v_scroll_bar() { return scroll_bar_v; }
	HScrollBar *get_h_scroll_bar() { return scroll_bar_h; }

	void set_scroll_hint_mode(ScrollHintMode in_mode);
	ScrollHintMode get_scroll_hint_mode() const;

	void set_tile_scroll_hint(bool in_enable);
	bool is_scroll_hint_tiled();

	ItemList();
	~ItemList();
};

DECLARE_VARIANT_ENUM(ItemList::SelectMode);
DECLARE_VARIANT_ENUM(ItemList::IconMode);
DECLARE_VARIANT_ENUM(ItemList::ScrollHintMode);
