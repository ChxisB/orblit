/**************************************************************************/
/*  tree.h                                                                */

#pragma once

#include "scene/resources/text_paragraph.h"
#include "scene/ui/control.h"
#include "systems/display/accessibility_system.h"

class VBoxContainer;
class HScrollBar;
class HSlider;
class LineEdit;
class Popup;
class PopupMenu;
class TextEdit;
class Timer;
class Tree;
class VScrollBar;

class TreeItem : public Object {
	ORBLIT_CLASS(TreeItem, Object);

public:
	enum TreeCellMode {
		CELL_MODE_STRING,
		CELL_MODE_CHECK,
		CELL_MODE_RANGE,
		CELL_MODE_ICON,
		CELL_MODE_CUSTOM,
	};

private:
	friend class Tree;

	struct Cell {
		mutable RID accessibility_cell_element;
		TreeCellMode mode = TreeItem::CELL_MODE_STRING;

		Ref<Texture2D> icon;
		Ref<Texture2D> icon_overlay;
		Rect2i icon_region;
		String text;
		String xl_text;
		Entity::AutoTranslateMode auto_translate_mode = Entity::AUTO_TRANSLATE_MODE_INHERIT;
		String description;
		bool edit_multiline = false;
		String suffix;
		Ref<TextParagraph> text_buf;
		String language;
		TextSystem::StructuredTextParser st_parser = TextSystem::STRUCTURED_TEXT_DEFAULT;
		Array st_args;
		Control::TextDirection text_direction = Control::TEXT_DIRECTION_INHERITED;
		TextSystem::AutowrapMode autowrap_mode = TextSystem::AUTOWRAP_OFF;
		BitField<TextSystem::LineBreakFlag> autowrap_trim_flags = TextSystem::BREAK_TRIM_START_EDGE_SPACES | TextSystem::BREAK_TRIM_END_EDGE_SPACES;
		bool dirty = true;
		double min = 0.0;
		double max = 100.0;
		double step = 1.0;
		double val = 0.0;
		int icon_max_w = 0;
		bool expr = false;
		bool checked = false;
		bool indeterminate = false;
		bool editable = false;
		bool selected = false;
		bool selectable = true;
		bool custom_color = false;
		Color color;
		bool custom_bg_color = false;
		bool custom_bg_outline = false;
		Color bg_color;
		bool custom_button = false;
		bool expand_right = false;
		Color icon_color = Color(1, 1, 1);
		Ref<StyleBox> custom_stylebox;

		Rect2 focus_rect;
		Size2i cached_minimum_size;
		bool cached_minimum_size_dirty = true;

		HorizontalAlignment text_alignment = HORIZONTAL_ALIGNMENT_LEFT;

		Variant meta;
		String tooltip;

		Callable custom_draw_callback;

		struct Button {
			mutable RID accessibility_button_element;
			int id = 0;
			bool disabled = false;
			Ref<Texture2D> texture;
			Color color = Color(1, 1, 1, 1);
			String tooltip;
			String description;
		};

		Vector<Button> buttons;

		Ref<Font> custom_font;
		int custom_font_size = -1;

		Cell() {
			text_buf.instantiate();
			text_buf->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
		}

		Size2 get_icon_size() const;
		void draw_icon(const RID &in_where, const Point2 &in_pos_arg, const Size2 &in_size_arg = Size2(), const Rect2i &in_region_arg = Rect2i(), const Color &in_color = Color()) const;
	};

	mutable RID accessibility_row_element;
	mutable bool accessibility_row_dirty = true;

	Vector<Cell> cells;

	Rect2 focus_rect;
	bool collapsed = false; // Won't show children.
	bool visible = true;
	bool parent_visible_in_tree = true;
	bool disable_folding = false;
	bool accepts_children = true;
	int custom_min_height = 0;

	TreeItem *parent = nullptr; // Parent item.
	TreeItem *prev = nullptr; // Previous in list.
	TreeItem *next = nullptr; // Next in list.
	TreeItem *first_child = nullptr;
	TreeItem *last_child = nullptr;

	int cached_start = 0;
	int cached_label_height = 0;
	int cached_total_end = 0;
	Point2 sticky_offset;

	LocalVector<TreeItem *> children_cache;
	bool is_root = false; // For tree root.
	Tree *tree = nullptr; // Tree (for reference).

	TreeItem(Tree *in_tree_arg);

	void _changed_notify(int in_cell);
	void _changed_notify();
	void _cell_selected(int in_cell, bool in_set_as_cursor);
	void _cell_deselected(int in_cell);
	void _handle_visibility_changed(bool in_visible);
	void _propagate_visibility_changed(bool in_parent_visible_in_tree);

	void _change_tree(Tree *in_tree_arg);

	_FORCE_INLINE_ void _create_children_cache() {
		if (children_cache.is_empty()) {
			TreeItem *c = first_child;
			while (c) {
				children_cache.push_back(c);
				c = c->next;
			}
		}
	}

	_FORCE_INLINE_ void _unlink_from_tree() {
		if (accessibility_row_element.is_valid()) {
			AccessibilitySystem::get_singleton()->free_element(accessibility_row_element);
			accessibility_row_element = RID();
		}
		for (Cell &cell : cells) {
			if (cell.accessibility_cell_element.is_valid()) {
				AccessibilitySystem::get_singleton()->free_element(cell.accessibility_cell_element);
				cell.accessibility_cell_element = RID();
			}
			for (Cell::Button &btn : cell.buttons) {
				if (btn.accessibility_button_element.is_valid()) {
					AccessibilitySystem::get_singleton()->free_element(btn.accessibility_button_element);
					btn.accessibility_button_element = RID();
				}
			}
		}
		TreeItem *p = get_prev();
		if (p) {
			p->next = next;
		}
		if (next) {
			next->prev = p;
		}
		if (parent) {
			if (!parent->children_cache.is_empty()) {
				parent->children_cache.erase(this);
			}
			if (parent->first_child == this) {
				parent->first_child = next;
			}
			if (parent->last_child == this) {
				parent->last_child = prev;
			}
		}
	}

	bool _is_any_collapsed(bool in_only_visible);

protected:
	static void register_members();

	// Bind helpers.
	Dictionary _get_range_config(int in_column) {
		Dictionary d;
		double min = 0.0, max = 0.0, step = 0.0;
		get_range_config(in_column, min, max, step);
		d["min"] = min;
		d["max"] = max;
		d["step"] = step;
		d["expr"] = false;

		return d;
	}

	void _call_recursive_bind(const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg);

public:
	// Cell mode.
	void set_cell_mode(int in_column, TreeCellMode in_mode);
	TreeCellMode get_cell_mode(int in_column) const;

	// Auto translate mode.
	void set_auto_translate_mode(int in_column, Entity::AutoTranslateMode in_mode);
	Entity::AutoTranslateMode get_auto_translate_mode(int in_column) const;

	// Multiline editable.
	void set_edit_multiline(int in_column, bool in_multiline);
	bool is_edit_multiline(int in_column) const;

	// Check mode.
	void set_checked(int in_column, bool in_checked);
	void set_indeterminate(int in_column, bool in_indeterminate);
	bool is_checked(int in_column) const;
	bool is_indeterminate(int in_column) const;

	void propagate_check(int in_column, bool in_emit_signal = true);

	String atr(int in_column, const String &in_text) const;

private:
	// Check helpers.
	void _propagate_check_through_children(int in_column, bool in_checked, bool in_emit_signal);
	void _propagate_check_through_parents(int in_column, bool in_emit_signal);

	TreeItem *_get_prev_in_tree(bool in_wrap = false, bool in_include_invisible = false);
	TreeItem *_get_next_in_tree(bool in_wrap = false, bool in_include_invisible = false);

public:
	void set_text(int in_column, String in_text);
	String get_text(int in_column) const;

	Ref<TextParagraph> _get_text_buf(int in_column) const;

	void set_description(int in_column, String in_text);
	String get_description(int in_column) const;

	void set_text_direction(int in_column, Control::TextDirection in_text_direction);
	Control::TextDirection get_text_direction(int in_column) const;

	void set_autowrap_mode(int in_column, TextSystem::AutowrapMode in_mode);
	TextSystem::AutowrapMode get_autowrap_mode(int in_column) const;

	void set_autowrap_trim_flags(int in_column, BitField<TextSystem::LineBreakFlag> in_flags_arg);
	BitField<TextSystem::LineBreakFlag> get_autowrap_trim_flags(int in_column) const;

	void set_text_overrun_behavior(int in_column, TextSystem::OverrunBehavior in_behavior);
	TextSystem::OverrunBehavior get_text_overrun_behavior(int in_column) const;

	void set_structured_text_bidi_override(int in_column, TextSystem::StructuredTextParser in_parser);
	TextSystem::StructuredTextParser get_structured_text_bidi_override(int in_column) const;

	void set_structured_text_bidi_override_options(int in_column, const Array &in_args);
	Array get_structured_text_bidi_override_options(int in_column) const;

	void set_language(int in_column, const String &in_language);
	String get_language(int in_column) const;

	void set_suffix(int in_column, String in_suffix);
	String get_suffix(int in_column) const;

	void set_icon(int in_column, const Ref<Texture2D> &in_icon);
	Ref<Texture2D> get_icon(int in_column) const;

	void set_icon_overlay(int in_column, const Ref<Texture2D> &in_icon_overlay);
	Ref<Texture2D> get_icon_overlay(int in_column) const;

	void set_icon_region(int in_column, const Rect2 &in_icon_region);
	Rect2 get_icon_region(int in_column) const;

	void set_icon_modulate(int in_column, const Color &in_modulate);
	Color get_icon_modulate(int in_column) const;

	void set_icon_max_width(int in_column, int in_max);
	int get_icon_max_width(int in_column) const;

	void clear_buttons();
	void add_button(int in_column, const Ref<Texture2D> &in_button, int in_id_arg = -1, bool in_disabled = false, const String &in_tooltip = "", const String &in_description = "");
	int get_button_count(int in_column) const;
	String get_button_tooltip_text(int in_column, int in_index) const;
	Ref<Texture2D> get_button(int in_column, int in_index) const;
	int get_button_id(int in_column, int in_index) const;
	void erase_button(int in_column, int in_index);
	int get_button_by_id(int in_column, int in_id_arg) const;
	Color get_button_color(int in_column, int in_index) const;
	void set_button_tooltip_text(int in_column, int in_index, const String &in_tooltip);
	void set_button(int in_column, int in_index, const Ref<Texture2D> &in_button);
	void set_button_description(int in_column, int in_index, const String &in_description);
	void set_button_color(int in_column, int in_index, const Color &in_color);
	void set_button_disabled(int in_column, int in_index, bool in_disabled);
	bool is_button_disabled(int in_column, int in_index) const;

	// Range works for mode number or mode combo.
	void set_range(int in_column, double in_value);
	double get_range(int in_column) const;

	void set_range_config(int in_column, double in_min, double in_max, double in_step_arg, bool in_exp = false);
	void get_range_config(int in_column, double &out_min, double &out_max_arg, double &out_step) const;
	bool is_range_exponential(int in_column) const;

	void set_metadata(int in_column, const Variant &in_meta);
	Variant get_metadata(int in_column) const;

	void set_custom_draw_callback(int in_column, const Callable &in_callback);
	Callable get_custom_draw_callback(int in_column) const;

	void set_collapsed(bool in_collapsed);
	bool is_collapsed();

	void set_collapsed_recursive(bool in_collapsed);
	bool is_any_collapsed(bool in_only_visible = false);

	void set_visible(bool in_visible);
	bool is_visible();
	bool is_visible_in_tree() const;

	void uncollapse_tree();

	void set_custom_minimum_height(int in_height_arg);
	int get_custom_minimum_height() const;

	void set_custom_stylebox(int in_column, const Ref<StyleBox> &in_stylebox);
	Ref<StyleBox> get_custom_stylebox(int in_column) const;

	void set_selectable(int in_column, bool in_selectable);
	bool is_selectable(int in_column) const;

	bool is_selected(int in_column);
	bool is_any_column_selected() const;
	void select(int in_column, bool in_set_as_cursor = true);
	void deselect(int in_column);
	void set_as_cursor(int in_column);

	void set_editable(int in_column, bool in_editable);
	bool is_editable(int in_column);

	void set_custom_color(int in_column, const Color &in_color);
	Color get_custom_color(int in_column) const;
	void clear_custom_color(int in_column);

	void set_custom_font(int in_column, const Ref<Font> &in_font);
	Ref<Font> get_custom_font(int in_column) const;

	void set_custom_font_size(int in_column, int in_font_size);
	int get_custom_font_size(int in_column) const;

	void set_custom_bg_color(int in_column, const Color &in_color, bool in_bg_outline = false);
	void clear_custom_bg_color(int in_column);
	Color get_custom_bg_color(int in_column) const;

	void set_custom_as_button(int in_column, bool in_button);
	bool is_custom_set_as_button(int in_column) const;

	void set_tooltip_text(int in_column, const String &in_tooltip);
	String get_tooltip_text(int in_column) const;

	void set_text_alignment(int in_column, HorizontalAlignment in_alignment);
	HorizontalAlignment get_text_alignment(int in_column) const;

	void set_expand_right(int in_column, bool in_enable);
	bool get_expand_right(int in_column) const;

	void set_disable_folding(bool in_disable);
	bool is_folding_disabled() const;

	void set_accept_children(bool in_allowed);
	bool is_accepting_children() const;

	Size2 get_minimum_size(int in_column);

	// Item manipulation.
	TreeItem *create_child(int in_index = -1);
	void add_child(TreeItem *in_item);
	void remove_child(TreeItem *in_item);

	Tree *get_tree() const;

	TreeItem *get_prev();
	TreeItem *get_next() const;
	TreeItem *get_parent() const;
	TreeItem *get_first_child() const;
	TreeItem *get_last_child() const;

	TreeItem *get_prev_in_tree(bool in_wrap = false);
	TreeItem *get_next_in_tree(bool in_wrap = false);

	TreeItem *get_prev_visible(bool in_wrap = false);
	TreeItem *get_next_visible(bool in_wrap = false);

	TreeItem *get_child(int in_index);
	int get_visible_child_count();
	int get_child_count();
	TypedArray<TreeItem> get_children();
	void clear_children();
	int get_index();

#ifdef DEV_ENABLED
	// This debugging code can be removed once the current refactoring of this class is complete.
	void validate_cache() const;
#else
	void validate_cache() const {}
#endif

	void move_before(TreeItem *in_item);
	void move_after(TreeItem *in_item);

	void call_recursive(const StringName &in_method, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg);

	~TreeItem();
};

DECLARE_VARIANT_ENUM(TreeItem::TreeCellMode);

class Tree : public Control {
	ORBLIT_CLASS(Tree, Control);

public:
	enum SelectMode {
		SELECT_SINGLE,
		SELECT_ROW,
		SELECT_MULTI
	};

	enum DropModeFlags {
		DROP_MODE_DISABLED = 0,
		DROP_MODE_ON_ITEM = 1,
		DROP_MODE_INBETWEEN = 2
	};

	enum ScrollHintMode {
		SCROLL_HINT_MODE_DISABLED,
		SCROLL_HINT_MODE_BOTH,
		SCROLL_HINT_MODE_TOP,
		SCROLL_HINT_MODE_BOTTOM,
	};

private:
	friend class TreeItem;

	TreeItem *root = nullptr;
	TreeItem *popup_edited_item = nullptr;
	TreeItem *selected_item = nullptr;
	TreeItem *edited_item = nullptr;
	TreeItem *shift_anchor = nullptr;

	TreeItem *popup_pressing_edited_item = nullptr; // Candidate.
	int popup_pressing_edited_item_column = -1;

	TreeItem *drop_mode_over = nullptr;
	int drop_mode_section = 0;
	bool drop_mode_unchanged = false;
	bool dragging_within_self = false;

	TreeItem *single_select_defer = nullptr;
	int single_select_defer_column = 0;

	int pressed_button = -1;
	bool pressing_for_editor = false;
	Vector2 pressing_pos;

	Vector2 hovered_pos = Vector2(-1.0, -1.0);
	bool is_mouse_hovering = false;

	float range_drag_base = 0.0;
	bool range_drag_enabled = false;
	Vector2 range_drag_capture_pos;

	bool propagate_mouse_activated = false;
	float content_scale_factor = 0.0;

	int sticky_stack_end = 0;
	LocalVector<TreeItem *> sticky_candidates;
	LocalVector<TreeItem *> sticky_list;

	Rect2 custom_popup_rect;
	int edited_col = -1;
	int selected_col = -1;
	int selected_button = -1;
	int popup_edited_item_col = -1;
	bool hide_root = false;
	SelectMode select_mode = SELECT_SINGLE;

	int blocked = 0;

	int drop_mode_flags = 0;
	static constexpr int COLUMN_NOT_FOUND = -100;

	struct ColumnInfo {
		mutable RID accessibility_col_element;
		int custom_min_width = 0;
		int expand_ratio = 1;
		bool expand = true;
		bool clip_content = false;
		String title_tooltip;
		String title;
		String xl_title;
		HorizontalAlignment title_alignment = HORIZONTAL_ALIGNMENT_CENTER;
		Ref<TextParagraph> text_buf;
		String language;
		Control::TextDirection text_direction = Control::TEXT_DIRECTION_INHERITED;

		mutable int cached_minimum_width = 0;
		mutable bool cached_minimum_width_dirty = true;

		ColumnInfo() {
			text_buf.instantiate();
		}
	};

	bool show_column_titles = false;

	bool popup_edit_committed = true;
	int scroll_pending = 0;
	RID accessibility_scroll_element;
	RID stylebox_ci; // Separate canvas item for drawing native styleboxes.
	RID custom_ci; // Separate canvas item for drawing custom content.
	RID header_ci; // Separate canvas item for drawing column headers.
	RID content_ci; // Separate canvas item for drawing tree rows.
	RID last_sticky_ci; // Separate canvas item for drawing the last sticky item, which can partially hide underneath other sticky items.
	RID drop_indicator_ci;

	VBoxContainer *popup_editor_vb = nullptr;
	Popup *popup_editor = nullptr;
	LineEdit *line_editor = nullptr;
	TextEdit *text_editor = nullptr;
	HSlider *value_editor = nullptr;
	bool updating_value_editor = false;
	uint64_t focus_in_id = 0;
	PopupMenu *popup_menu = nullptr;

	Vector<ColumnInfo> columns;

	Timer *range_click_timer = nullptr;
	TreeItem *range_item_last = nullptr;
	bool range_up_last = false;
	void _range_click_timeout();

	int compute_item_height(TreeItem *in_item) const;
	int get_item_height(TreeItem *in_item) const;
	Point2i convert_rtl_position(const Point2i &in_pos_arg, int in_width_arg = 0) const;
	Point2 convert_rtl_position(const Point2 &in_pos_arg, int in_width_arg = 0) const;
	Rect2i convert_rtl_rect(const Rect2i &in_rect_arg) const;
	void _update_all();
	void update_column(int in_col);
	void update_item_cell(TreeItem *in_item, int in_col) const;
	void update_item_cache(TreeItem *in_item) const;
	void draw_item_rect(const TreeItem::Cell &in_cell, const Rect2i &in_rect_arg, const Color &in_color, const Color &in_icon_color, int in_ol_size, const Color &in_ol_color, const RID &in_ci) const;
	int draw_item(const Point2i &in_pos_arg, const Point2 &in_draw_ofs, const Size2 &in_draw_size, TreeItem *in_item, int &out_self_height, const RID &in_ci);
	void select_single_item(TreeItem *in_selected, TreeItem *in_current, int in_col, TreeItem *in_prev = nullptr, bool *out_in_range = nullptr, bool in_force_deselect = false);
	int propagate_mouse_event(const Point2i &in_pos_arg, int x_ofs, int y_ofs, const Size2 in_limit, bool in_double_click, TreeItem *in_item, MouseButton in_button, const Ref<InputEventWithModifiers> &in_mod, bool in_first_call = true, bool in_skip_children = false);
	void _line_editor_submit(String in_text);
	void _apply_multiline_edit(bool in_hide_focus = false);
	void _text_editor_popup_modal_close();
	void _text_editor_gui_input(const Ref<InputEvent> &in_event);
	void value_editor_changed(double in_value);
	void _update_popup_menu(const TreeItem::Cell &in_cell);
	void _update_value_editor(const TreeItem::Cell &in_cell);
	String _get_range_cell_text(const TreeItem::Cell &in_cell) const;

	void popup_select(int in_option);

	void item_edited(int in_column, TreeItem *in_item, MouseButton in_custom_mouse_index = MouseButton::NONE);
	void item_changed(int in_column, TreeItem *in_item);
	void item_selected(int in_column, TreeItem *in_item, bool in_set_as_cursor);
	void item_deselected(int in_column, TreeItem *in_item);
	void update_min_size_for_item_change();

	void propagate_set_columns(TreeItem *in_item);

	struct ThemeCache {
		Ref<StyleBox> panel_style;
		Ref<StyleBox> focus_style;

		Ref<Font> font;
		Ref<Font> tb_font;
		int font_size = 0;
		int tb_font_size = 0;

		Ref<StyleBox> hovered;
		Ref<StyleBox> hovered_dimmed;
		Ref<StyleBox> hovered_selected;
		Ref<StyleBox> hovered_selected_focus;
		Ref<StyleBox> selected;
		Ref<StyleBox> selected_focus;
		Ref<StyleBox> cursor;
		Ref<StyleBox> cursor_unfocus;
		Ref<StyleBox> button_hover;
		Ref<StyleBox> button_pressed;
		Ref<StyleBox> title_button;
		Ref<StyleBox> title_button_hover;
		Ref<StyleBox> title_button_pressed;
		Ref<StyleBox> custom_button;
		Ref<StyleBox> custom_button_hover;
		Ref<StyleBox> custom_button_pressed;

		Color title_button_color;

		Ref<Texture2D> checked;
		Ref<Texture2D> unchecked;
		Ref<Texture2D> checked_disabled;
		Ref<Texture2D> unchecked_disabled;
		Ref<Texture2D> indeterminate;
		Ref<Texture2D> indeterminate_disabled;
		Ref<Texture2D> arrow;
		Ref<Texture2D> arrow_collapsed;
		Ref<Texture2D> arrow_collapsed_mirrored;
		Ref<Texture2D> select_arrow;
		Ref<Texture2D> updown;
		Ref<Texture2D> scroll_hint;

		Color font_color;
		Color font_hovered_color;
		Color font_hovered_dimmed_color;
		Color font_hovered_selected_color;
		Color font_selected_color;
		Color font_disabled_color;
		Color guide_color;
		Color drop_on_item_color;
		Color drop_position_color;
		Color relationship_line_color;
		Color parent_hl_line_color;
		Color children_hl_line_color;
		Color custom_button_font_highlight;
		Color font_outline_color;
		Color scroll_hint_color;

		float base_scale = 1.0;
		int font_outline_size = 0;

		int h_separation = 0;
		int v_separation = 0;
		int inner_item_margin_bottom = 0;
		int inner_item_margin_left = 0;
		int inner_item_margin_right = 0;
		int inner_item_margin_top = 0;
		int item_margin = 0;
		int check_h_separation = 0;
		int icon_h_separation = 0;
		int button_margin = 0;
		int icon_max_width = 0;
		Point2 offset;

		int draw_relationship_lines = 0;
		int relationship_line_width = 0;
		int parent_hl_line_width = 0;
		int children_hl_line_width = 0;
		int parent_hl_line_margin = 0;
		int draw_guides = 0;

		int dragging_unfold_wait_msec = 500;

		int scroll_border = 0;
		int scroll_speed = 0;
		int scroll_max_sticky_items = 5;

		int scrollbar_margin_top = -1;
		int scrollbar_margin_right = -1;
		int scrollbar_margin_bottom = -1;
		int scrollbar_margin_left = -1;
		int scrollbar_h_separation = 0;
		int scrollbar_v_separation = 0;

		Ref<AudioStream> focus_sound;
		Ref<AudioStream> item_hovered_sound;
		Ref<AudioStream> item_selected_sound;
	} theme_cache;

	struct Cache {
		enum ClickType {
			CLICK_NONE,
			CLICK_TITLE,
			CLICK_BUTTON,
		};

		ClickType click_type = Cache::CLICK_NONE;
		int click_index = -1;
		int click_id = -1;
		TreeItem *click_item = nullptr;
		int click_column = 0;
		int hover_header_column = -1;
		bool hover_header_row = false;
		Point2 click_pos;

		TreeItem *hover_item = nullptr;
		int hover_column = -1;
		int hover_button_index_in_column = -1;

		bool rtl = false;
		int font_height = -1;
	} cache;

	int _get_title_button_height() const;
	int _get_offset_below_sticky(const TreeItem *in_item, int in_y_offset) const;
	Size2 _get_cell_icon_size(const TreeItem::Cell &in_cell) const;

	void _scroll_moved(float in_value);
	HScrollBar *h_scroll = nullptr;
	VScrollBar *v_scroll = nullptr;

	bool h_scroll_enabled = true;
	bool v_scroll_enabled = true;

	Size2 get_internal_min_size() const;
	void update_scrollbars();

	Rect2 search_item_rect(TreeItem *in_from, TreeItem *in_item);
	uint64_t last_keypress = 0;
	String incr_search;
	bool cursor_can_exit_tree = true;
	void _do_incr_search(const String &in_add);
	void _incr_search_as_needed(const Ref<InputEventKey> &in_event_key);

	TreeItem *_search_item_text(TreeItem *in_at, const String &in_find, int *out_col, bool in_selectable, bool in_backwards = false);

	TreeItem *_find_item_at_pos(TreeItem *in_item, const Point2 &in_pos_arg, int &out_column, int &out_height_arg, int &out_section, bool in_sticky_check = true) const;

	void _find_button_at_pos(const Point2 &in_pos_arg, TreeItem *&out_item, int &out_column, int &out_index_arg, int &out_section) const;

	struct FindColumnButtonResult {
		int column_index = -1;
		int button_index = -1;
		int column_width = -1;
		int column_offset = -1;
		int pos_x = -1;
	};

	FindColumnButtonResult _find_column_and_button_at_pos(int in_x_arg, const TreeItem *in_item, int in_x_ofs, int in_x_limit) const;

	float drag_speed = 0.0;
	float drag_from = 0.0;
	float drag_accum = 0.0;
	bool drag_touching = false;
	bool drag_touching_deaccel = false;
	bool click_handled = false;
	bool allow_rmb_select = false;
	bool scrolling = false;
	bool using_native_touch = true;

	ScrollHintMode scroll_hint_mode = SCROLL_HINT_MODE_DISABLED;
	bool tile_scroll_hint = false;

	bool allow_reselect = false;
	bool allow_search = true;

	bool force_edit_checkbox_only_on_checkbox = false;

	bool hide_folding = false;

	bool enable_recursive_folding = true;

	bool enable_drag_unfolding = true;
	Timer *dropping_unfold_timer = nullptr;
	void _on_dropping_unfold_timer_timeout();
	void _reset_drop_mode_over();

	bool enable_auto_tooltip = true;

	bool hovered_update_queued = false;
	void _determine_hovered_item();
	void _queue_update_hovered_item();

	int _count_selected_items(TreeItem *in_from) const;
	bool _is_branch_selected(TreeItem *in_from) const;
	bool _is_sibling_branch_selected(TreeItem *in_from) const;
	void _go_left();
	void _go_right();
	void _go_down();
	void _go_up();
	void _shift_select_range(TreeItem *new_item);

	bool _scroll(bool in_horizontal, float in_pages);

	Rect2 _get_scrollbar_layout_rect() const;
	Rect2 _get_content_rect() const; // Considering the background stylebox and scrollbars.
	Rect2 _get_item_focus_rect(const TreeItem *in_item) const;

	void _check_item_accessibility(TreeItem *in_item, PackedStringArray &out_warnings, int &out_row_arg) const;

	void _accessibility_clean_info(TreeItem *in_item);
	void _accessibility_update_item(Point2 &out_ofs, TreeItem *in_item, int &out_row_arg, int in_level);

protected:
	virtual void _update_theme_item_cache() override;

	void _notification(int in_what);
	static void register_members();

	void _accessibility_action_scroll_down(const Variant &in_data_arg);
	void _accessibility_action_scroll_left(const Variant &in_data_arg);
	void _accessibility_action_scroll_right(const Variant &in_data_arg);
	void _accessibility_action_scroll_up(const Variant &in_data_arg);
	void _accessibility_action_scroll_set(const Variant &in_data_arg);
	void _accessibility_action_scroll_into_view(const Variant &in_data_arg, TreeItem *in_item, int in_col);
	void _accessibility_action_focus(const Variant &in_data_arg, TreeItem *in_item, int in_col);
	void _accessibility_action_blur(const Variant &in_data_arg, TreeItem *in_item, int in_col);
	void _accessibility_action_collapse(const Variant &in_data_arg, TreeItem *in_item);
	void _accessibility_action_expand(const Variant &in_data_arg, TreeItem *in_item);
	void _accessibility_action_set_text_value(const Variant &in_data_arg, TreeItem *in_item, int in_col);
	void _accessibility_action_set_num_value(const Variant &in_data_arg, TreeItem *in_item, int in_col);
	void _accessibility_action_set_bool_value(const Variant &in_data_arg, TreeItem *in_item, int in_col);
	void _accessibility_action_set_inc(const Variant &in_data_arg, TreeItem *in_item, int in_col);
	void _accessibility_action_set_dec(const Variant &in_data_arg, TreeItem *in_item, int in_col);
	void _accessibility_action_edit_custom(const Variant &in_data_arg, TreeItem *in_item, int in_col);
	void _accessibility_action_button_press(const Variant &in_data_arg, TreeItem *in_item, int in_col, int in_btn);

public:
	PackedStringArray get_accessibility_configuration_warnings() const override;
	virtual RID get_focused_accessibility_element() const override;

	virtual void set_self_modulate(const Color &in_self_modulate) override;

	virtual void gui_input(const Ref<InputEvent> &in_event) override;

	virtual String get_tooltip(const Point2 &in_pos_arg) const override;
	virtual AutoTranslateMode get_tooltip_auto_translate_mode_at(const Point2 &in_at) const override;

	virtual bool can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const override;
	virtual Variant get_drag_data(const Point2 &in_point) override;
	TreeItem *get_item_at_position(const Point2 &in_pos_arg) const;
	int get_column_at_position(const Point2 &in_pos_arg) const;
	int get_drop_section_at_position(const Point2 &in_pos_arg) const;
	int get_button_id_at_position(const Point2 &in_pos_arg) const;

	void clear();

	TreeItem *create_item(TreeItem *in_parent = nullptr, int in_index = -1);
	TreeItem *get_root() const;
	TreeItem *get_last_item() const;

	void set_column_custom_minimum_width(int in_column, int in_min_width);
	void set_column_expand(int in_column, bool in_expand);
	void set_column_expand_ratio(int in_column, int in_ratio);
	void set_column_clip_content(int in_column, bool in_fit);
	int get_column_minimum_width(int in_column) const;
	int get_column_width(int in_column) const;
	int get_column_expand_ratio(int in_column) const;

	bool is_column_expanding(int in_column) const;
	bool is_column_clipping_content(int in_column) const;

	void set_hide_root(bool in_enabled);
	bool is_root_hidden() const;
	TreeItem *get_next_selected(TreeItem *in_item);
	TreeItem *get_selected() const;
	void set_selected(TreeItem *in_item, int in_column = 0);
	int get_selected_column() const;
	int get_pressed_button() const;
	void set_select_mode(SelectMode in_mode);
	SelectMode get_select_mode() const;
	void deselect_all();
	bool is_anything_selected();

	void set_columns(int in_columns);
	int get_columns() const;

	void set_column_title(int in_column, const String &in_title);
	String get_column_title(int in_column) const;

	void set_column_title_tooltip_text(int in_column, const String &in_tooltip);
	String get_column_title_tooltip_text(int in_column) const;

	void set_column_title_alignment(int in_column, HorizontalAlignment in_alignment);
	HorizontalAlignment get_column_title_alignment(int in_column) const;

	void set_column_title_direction(int in_column, Control::TextDirection in_text_direction);
	Control::TextDirection get_column_title_direction(int in_column) const;

	void set_column_title_language(int in_column, const String &in_language);
	String get_column_title_language(int in_column) const;

	void set_column_titles_visible(bool in_show);
	bool are_column_titles_visible() const;

	RID get_custom_drawing_canvas_item() const { return custom_ci; }

	TreeItem *get_edited() const;
	int get_edited_column() const;

	void ensure_cursor_is_visible();

	Rect2 get_custom_popup_rect() const;

	int get_item_offset(TreeItem *in_item) const;
	Rect2 get_item_rect(TreeItem *in_item, int in_column = -1, int in_button = -1) const;
	bool edit_selected(bool in_force_edit = false);
	bool is_editing();
	void set_editor_selection(int in_from_line, int in_to_line, int in_from_column = -1, int in_to_column = -1, int in_caret = 0);

	// First item that starts with the text, from the current focused item down and wraps around.
	TreeItem *search_item_text(const String &in_find, int *out_col = nullptr, bool in_selectable = false);
	// First item that matches the whole text, from the first item down.
	TreeItem *get_item_with_text(const String &in_find) const;
	TreeItem *get_item_with_metadata(const Variant &in_find, int in_column = -1) const;

	Point2 get_scroll() const;
	void scroll_to_item(TreeItem *in_item, bool in_center_on_item = false);
	void set_h_scroll_enabled(bool in_enable);
	bool is_h_scroll_enabled() const;
	void set_v_scroll_enabled(bool in_enable);
	bool is_v_scroll_enabled() const;

	void set_scroll_hint_mode(ScrollHintMode in_mode);
	ScrollHintMode get_scroll_hint_mode() const;

	void set_tile_scroll_hint(bool in_enable);
	bool is_scroll_hint_tiled();

	void set_cursor_can_exit_tree(bool in_enable);

	VScrollBar *get_vscroll_bar() { return v_scroll; }

	void set_hide_folding(bool in_hide);
	bool is_folding_hidden() const;

	void set_enable_recursive_folding(bool in_enable);
	bool is_recursive_folding_enabled() const;

	void set_enable_drag_unfolding(bool in_enable);
	bool is_drag_unfolding_enabled() const;

	void set_drop_mode_flags(int in_flags_arg);
	int get_drop_mode_flags() const;

	void set_edit_checkbox_cell_only_when_checkbox_is_pressed(bool in_enable);
	bool get_edit_checkbox_cell_only_when_checkbox_is_pressed() const;

	void set_allow_rmb_select(bool in_allow);
	bool get_allow_rmb_select() const;

	void set_allow_reselect(bool in_allow);
	bool get_allow_reselect() const;

	void set_allow_search(bool in_allow);
	bool get_allow_search() const;

	void set_auto_tooltip(bool in_enable);
	bool is_auto_tooltip_enabled() const;

	Size2 get_minimum_size() const override;

	Tree();
	~Tree();
};

DECLARE_VARIANT_ENUM(Tree::SelectMode);
DECLARE_VARIANT_ENUM(Tree::DropModeFlags);
DECLARE_VARIANT_ENUM(Tree::ScrollHintMode);
