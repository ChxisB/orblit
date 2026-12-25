/**************************************************************************/
/*  tree.h                                                                */

#pragma once

#include "scene/resources/text_paragraph.h"
#include "scene/ui/control.h"
#include "systems/display/accessibility_system.h" // IWYU pragma: keep. Tree's source files use it.

// The editors the tree opens over a cell.
class HSlider;
class LineEdit;
class TextEdit;
class Popup;
class PopupMenu;
class VBoxContainer;

class HScrollBar;
class Timer;
class Tree;
class VScrollBar;

class TreeItem : public Object {
	ORBLIT_CLASS(TreeItem, Object);

public:
	enum TreeCellMode {
		CELL_MODE_STRING, // Text, edited in place.
		CELL_MODE_CHECK, // A check box with a label.
		CELL_MODE_RANGE, // A number, or a choice from comma separated text.
		CELL_MODE_ICON, // An icon only.
		CELL_MODE_CUSTOM, // Drawn and edited by the owner.
	};

private:
	friend class Tree;

	struct Cell {
		struct Button {
			Ref<Texture2D> texture;
			int id = 0;
			bool disabled = false;
			Color color = Color(1, 1, 1, 1);
			String tooltip;
			String description; // Read out in place of the texture.
			mutable RID accessibility_button_element;

			void free_accessibility_element() const;
		};

		TreeCellMode mode = TreeItem::CELL_MODE_STRING;
		mutable RID accessibility_cell_element;

		// The text and how it is shaped.
		String text;
		String suffix;
		String xl_text; // `text` after translation.
		Entity::AutoTranslateMode auto_translate_mode = Entity::AUTO_TRANSLATE_MODE_INHERIT;
		Ref<TextParagraph> text_buf;
		bool dirty = true; // `text_buf` needs shaping again.
		HorizontalAlignment text_alignment = HORIZONTAL_ALIGNMENT_LEFT;
		Control::TextDirection text_direction = Control::TEXT_DIRECTION_INHERITED;
		String language;
		Array st_args;
		TextSystem::StructuredTextParser st_parser = TextSystem::STRUCTURED_TEXT_DEFAULT;
		bool edit_multiline = false;
		BitField<TextSystem::LineBreakFlag> autowrap_trim_flags = TextSystem::BREAK_TRIM_START_EDGE_SPACES | TextSystem::BREAK_TRIM_END_EDGE_SPACES;
		TextSystem::AutowrapMode autowrap_mode = TextSystem::AUTOWRAP_OFF;
		Ref<Font> custom_font;
		int custom_font_size = -1;

		// The icon.
		Ref<Texture2D> icon;
		Rect2i icon_region;
		Ref<Texture2D> icon_overlay;
		Color icon_color = Color(1, 1, 1);
		int icon_max_w = 0;

		// Check and range values.
		bool checked = false;
		bool indeterminate = false;
		double val = 0.0;
		double step = 1.0;
		double min = 0.0;
		double max = 100.0;
		bool expr = false; // The slider maps positions exponentially.

		// What the user can do.
		bool editable = false;
		bool selectable = true;
		bool selected = false;
		bool expand_right = false;
		bool custom_button = false;

		// Drawing overrides. A `custom_*` flag says its color is set.
		Color color;
		bool custom_color = false;
		Color bg_color;
		bool custom_bg_color = false;
		bool custom_bg_outline = false;
		Ref<StyleBox> custom_stylebox;
		Callable custom_draw_callback;

		// Layout cache.
		Rect2 focus_rect;
		Size2i cached_minimum_size;
		bool cached_minimum_size_dirty = true;

		Variant meta;
		String tooltip;
		String description;
		Vector<Button> buttons;

		Cell() {
			text_buf.instantiate();
			text_buf->set_text_overrun_behavior(TextSystem::OVERRUN_TRIM_ELLIPSIS);
		}

		// Drops what one cell mode holds, so the next mode starts from nothing.
		void reset_content();

		Size2 get_icon_size() const;
		void draw_icon(const RID &in_where, const Point2 &in_pos_arg, const Size2 &in_size_arg = Size2(), const Rect2i &in_region_arg = Rect2i(), const Color &in_color = Color()) const;
	};

	mutable RID accessibility_row_element;
	mutable bool accessibility_row_dirty = true;

	// Where the item sits.
	Tree *tree = nullptr; // The control that shows it.
	bool is_root = false;
	TreeItem *parent = nullptr;
	TreeItem *first_child = nullptr;
	TreeItem *last_child = nullptr;
	TreeItem *prev = nullptr; // Previous sibling, found on demand.
	TreeItem *next = nullptr; // Next sibling.
	LocalVector<TreeItem *> children_cache; // For indexed access. Empty means not built.

	Vector<Cell> cells;

	bool visible = true;
	bool parent_visible_in_tree = true;
	bool collapsed = false; // Hides the children.
	bool disable_folding = false;
	bool accepts_children = true;
	int custom_min_height = 0;

	// Left by the last draw.
	int cached_label_height = 0;
	int cached_start = 0;
	int cached_total_end = 0;
	Point2 sticky_offset;
	Rect2 focus_rect;

	TreeItem(Tree *in_tree_arg);

	void _changed_notify(int in_cell);
	void _changed_notify();
	void _cell_selected(int in_cell, bool in_set_as_cursor);
	void _cell_deselected(int in_cell);
	void _handle_visibility_changed(bool in_visible);
	void _propagate_visibility_changed(bool in_parent_visible_in_tree);

	void _change_tree(Tree *in_tree_arg);

	// The accessibility elements are rebuilt on demand, so a row that leaves its tree or loses its cells frees them.
	void _free_cell_elements();
	void _free_accessibility_elements();

	// Linking a new child. The splice finds the sibling before the slot and the register step links the child in.
	void _splice_child(TreeItem *in_child, int in_index, TreeItem *&out_prev);
	void _register_child(TreeItem *in_child, TreeItem *in_prev, int in_index);

	// The size of a cell is the sum of its parts, with the tallest part setting the height.
	struct CellMeasure {
		Size2 size;
		int content_height = 0;

		void add(real_t in_width, real_t in_height);
	};

	void _measure_text(Tree *in_tree, int in_col, CellMeasure &io_measure);
	void _measure_mode_decoration(Tree *in_tree, int in_col, CellMeasure &io_measure);
	void _measure_icon_and_buttons(Tree *in_tree, int in_col, CellMeasure &io_measure);
	Size2 _measure_cell(Tree *in_tree, int in_col);

	_FORCE_INLINE_ void _create_children_cache() {
		if (!children_cache.is_empty()) {
			return;
		}
		for (TreeItem *child = first_child; child; child = child->next) {
			children_cache.push_back(child);
		}
	}

	// Takes the item out of its sibling list and its parent. The item keeps its own links.
	_FORCE_INLINE_ void _unlink_from_tree() {
		_free_accessibility_elements();
		TreeItem *before = get_prev();
		if (before) {
			before->next = next;
		}
		if (next) {
			next->prev = before;
		}
		if (!parent) {
			return;
		}
		if (!parent->children_cache.is_empty()) {
			parent->children_cache.erase(this);
		}
		if (parent->first_child == this) {
			parent->first_child = next;
		}
		if (parent->last_child == this) {
			parent->last_child = before;
		}
	}

	bool _is_any_collapsed(bool in_only_visible);
	bool _can_show_fold(bool in_only_visible);
	bool _contains(const TreeItem *in_item) const;
	void _pull_cursor_here();
	void _invalidate_cell_sizes();
	TreeItem *_get_deepest_last(bool in_include_invisible);

	// Puts an unlinked item between two siblings. Either may be null at an end of the list.
	void _link_between(TreeItem *in_parent, TreeItem *in_prev, TreeItem *in_next);
	void _move_beside(TreeItem *in_item, bool in_after);

protected:
	static void register_members();

	// The script form of get_range_config().
	Dictionary _get_range_config(int in_column) {
		double range_min = 0.0;
		double range_max = 0.0;
		double range_step = 0.0;
		get_range_config(in_column, range_min, range_max, range_step);

		Dictionary config;
		config["min"] = range_min;
		config["max"] = range_max;
		config["step"] = range_step;
		config["expr"] = false;
		return config;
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
	void _take_check_state_of_children(int in_column);
	void _emit_check_propagated(int in_column);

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

	// Folding.
	bool is_collapsed() { return collapsed; }
	void set_collapsed(bool in_collapsed);
	void uncollapse_tree();
	void set_collapsed_recursive(bool in_collapsed);
	bool is_any_collapsed(bool in_only_visible = false);

	// Visibility.
	bool is_visible_in_tree() const { return visible && parent_visible_in_tree; }
	bool is_visible() { return visible; }
	void set_visible(bool in_visible);

	void set_custom_minimum_height(int in_height_arg);
	int get_custom_minimum_height() const { return custom_min_height; }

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
	bool is_folding_disabled() const { return disable_folding; }

	void set_accept_children(bool in_allowed);
	bool is_accepting_children() const;

	Size2 get_minimum_size(int in_column);

	// Item manipulation.
	TreeItem *create_child(int in_index = -1);
	void add_child(TreeItem *in_item);
	void remove_child(TreeItem *in_item);

	// Walking the tree.
	TreeItem *get_parent() const { return parent; }
	TreeItem *get_next() const { return next; }
	TreeItem *get_prev();
	Tree *get_tree() const { return tree; }
	TreeItem *get_first_child() const { return first_child; }
	TreeItem *get_last_child() const { return last_child; }

	TreeItem *get_next_visible(bool in_wrap = false);
	TreeItem *get_prev_visible(bool in_wrap = false);
	TreeItem *get_next_in_tree(bool in_wrap = false);
	TreeItem *get_prev_in_tree(bool in_wrap = false);

	// Children.
	int get_child_count();
	TreeItem *get_child(int in_index);
	int get_index();
	int get_visible_child_count();
	TypedArray<TreeItem> get_children();
	void clear_children();

#ifdef DEV_ENABLED
	// Checks `children_cache` against the sibling list.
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
		SELECT_SINGLE, // One cell.
		SELECT_ROW, // One whole row.
		SELECT_MULTI // Any number of cells.
	};

	enum DropModeFlags {
		DROP_MODE_DISABLED = 0,
		DROP_MODE_ON_ITEM = 1, // Drop onto a row.
		DROP_MODE_INBETWEEN = 2 // Drop between rows.
	};

	enum ScrollHintMode {
		SCROLL_HINT_MODE_DISABLED,
		SCROLL_HINT_MODE_BOTH,
		SCROLL_HINT_MODE_TOP,
		SCROLL_HINT_MODE_BOTTOM,
	};

private:
	friend class TreeItem;

	static constexpr int COLUMN_NOT_FOUND = -100;

	struct ColumnInfo {
		// The title above the column.
		String title;
		String xl_title; // `title` after translation.
		String title_tooltip;
		HorizontalAlignment title_alignment = HORIZONTAL_ALIGNMENT_CENTER;
		Control::TextDirection text_direction = Control::TEXT_DIRECTION_INHERITED;
		String language;
		Ref<TextParagraph> text_buf;

		// Sizing.
		bool expand = true;
		int expand_ratio = 1;
		int custom_min_width = 0;
		bool clip_content = false;
		mutable int cached_minimum_width = 0;
		mutable bool cached_minimum_width_dirty = true;

		mutable RID accessibility_col_element;

		ColumnInfo() {
			text_buf.instantiate();
		}
	};

	Vector<ColumnInfo> columns;
	bool show_column_titles = false;

	TreeItem *root = nullptr;
	bool hide_root = false;
	int blocked = 0; // Above zero while a click is handled, so its signals cannot rebuild the tree.

	// Selection and the cursor.
	SelectMode select_mode = SELECT_SINGLE;
	TreeItem *selected_item = nullptr;
	int selected_col = -1;
	int selected_button = -1;
	TreeItem *shift_anchor = nullptr;
	TreeItem *single_select_defer = nullptr; // Selected alone if the mouse is released without a drag.
	int single_select_defer_column = 0;

	// The cell being edited.
	TreeItem *edited_item = nullptr;
	int edited_col = -1;
	TreeItem *popup_edited_item = nullptr;
	int popup_edited_item_col = -1;
	bool popup_edit_committed = true;
	Rect2 custom_popup_rect;

	// The press in progress.
	TreeItem *popup_pressing_edited_item = nullptr; // Edited on release.
	int popup_pressing_edited_item_column = -1;
	bool pressing_for_editor = false;
	int pressed_button = -1;
	Vector2 pressing_pos;
	bool propagate_mouse_activated = false;

	bool is_mouse_hovering = false;
	Vector2 hovered_pos = Vector2(-1.0, -1.0);

	// Dragging a range value with the mouse.
	bool range_drag_enabled = false;
	float range_drag_base = 0.0;
	Vector2 range_drag_capture_pos;

	// Repeats a range step while an arrow is held.
	Timer *range_click_timer = nullptr;
	TreeItem *range_item_last = nullptr;
	bool range_up_last = false;
	void _range_click_timeout();

	// Dropping onto the tree.
	int drop_mode_flags = 0;
	TreeItem *drop_mode_over = nullptr;
	int drop_mode_section = 0;
	bool drop_mode_unchanged = false;
	bool dragging_within_self = false;

	float content_scale_factor = 0.0;
	int scroll_pending = 0;

	// Rows pinned to the top while their children scroll past.
	int sticky_stack_end = 0;
	LocalVector<TreeItem *> sticky_candidates;
	LocalVector<TreeItem *> sticky_list;

	// Draw layers.
	RID stylebox_ci; // Native styleboxes.
	RID content_ci; // Rows.
	RID custom_ci; // Custom cell content.
	RID header_ci; // Column headers.
	RID last_sticky_ci; // The last pinned row, which can slide partly under the others.
	RID drop_indicator_ci;
	RID accessibility_scroll_element;

	// The editors opened over a cell.
	Popup *popup_editor = nullptr;
	VBoxContainer *popup_editor_vb = nullptr;
	LineEdit *line_editor = nullptr;
	TextEdit *text_editor = nullptr;
	HSlider *value_editor = nullptr;
	bool updating_value_editor = false;
	PopupMenu *popup_menu = nullptr;
	uint64_t focus_in_id = 0;

	int compute_item_height(TreeItem *in_item) const;
	int get_item_height(TreeItem *in_item) const;
	Point2i convert_rtl_position(const Point2i &in_pos_arg, int in_width_arg = 0) const;
	Point2 convert_rtl_position(const Point2 &in_pos_arg, int in_width_arg = 0) const;
	Rect2i convert_rtl_rect(const Rect2i &in_rect_arg) const;
	void _update_all();
	void update_column(int in_col);
	void update_item_cell(TreeItem *in_item, int in_col) const;
	void update_item_cache(TreeItem *in_item) const;
	int draw_item(const Point2i &in_pos_arg, const Point2 &in_draw_ofs, const Size2 &in_draw_size, TreeItem *in_item, int &out_self_height, const RID &in_ci);

	/* Drawing an item row, in tree_draw.cpp. */

	// Where one item is painted. Row content goes to `ci` and styleboxes to `stylebox_ci`.
	struct ItemPaint {
		TreeItem *item = nullptr;
		Point2i pos; // Top left of the item in tree coordinates.
		Point2 draw_ofs;
		Size2 draw_size;
		RID ci;
		RID stylebox_ci;
		int self_height = 0; // Item height without the row separation.
		int label_h = 0; // Item height with the row separation.
	};

	// The part of a row that one cell owns. Empty cells to its right can be merged into it.
	struct CellSlot {
		int x = 0;
		int width = 0; // Room for the label, after the buttons.
		int width_with_buttons = 0;
		int buttons_width = 0;
		int merged_width = 0;
		int merged_columns = 0;
		int text_width = 0;
	};

	struct CellHover {
		bool row = false;
		bool cell = false;
		bool button = false;
	};

	struct CellInk {
		Color text;
		Color outline;
		int outline_size = 0;
		Color icon;
	};

	// A cell's content rectangle, after margins and right to left mirroring.
	struct CellPaint {
		int col = 0;
		Rect2i rect;
		CellInk ink;
		int text_width = 0;
	};

	struct BranchLineStyle {
		Color color;
		float width = 0.0;
		float shift = 0.0;
	};

	// The corner where the line from a parent turns towards one child.
	struct BranchBend {
		RID ci;
		Point2i parent;
		Point2i root;
		bool has_room = false;
		bool draw_horizontal = false;
	};

	struct BranchLines {
		float prev_ofs = 0.0;
		float prev_highlight_ofs = 0.0;
		bool sibling_selected = false;
	};

	struct ChildRow {
		TreeItem *item = nullptr;
		Point2 pos;
		int self_height = 0;
		bool draw_horizontal = false;
	};

	real_t _get_draw_height(const Size2 &in_draw_size) const;
	real_t _get_row_bottom(const ItemPaint &in_paint) const;
	void _update_row_height(ItemPaint &io_paint) const;
	static bool _is_mergeable_cell(const TreeItem::Cell &in_cell);
	int _count_merged_columns(const TreeItem *in_item, int in_col) const;
	Size2 _get_button_size(const TreeItem::Cell::Button &in_button) const;
	int _get_buttons_width(const TreeItem::Cell &in_cell) const;
	int _get_cell_text_width(const TreeItem::Cell &in_cell, int in_label_width) const;
	CellSlot _get_cell_slot(const TreeItem *in_item, int in_col, int in_ofs, real_t in_visible_width) const;
	CellHover _get_cell_hover(const TreeItem *in_item, int in_col) const;
	CellInk _get_cell_ink(const TreeItem::Cell &in_cell, const CellHover &in_hover) const;
	Rect2i _get_slot_rect(const ItemPaint &in_paint, const CellSlot &in_slot) const;
	Rect2i _get_cell_rect(const ItemPaint &in_paint, int in_col, const CellSlot &in_slot) const;
	Rect2i _get_background_rect(const ItemPaint &in_paint, int in_col, const CellSlot &in_slot, const Rect2i &in_cell_rect) const;
	const Ref<StyleBox> &_get_selected_style(bool in_hovered) const;
	const Ref<StyleBox> &_get_hovered_style(bool in_dimmed) const;
	const Ref<Texture2D> &_get_check_texture(const TreeItem::Cell &in_cell) const;
	Point2 _get_text_origin(const TreeItem::Cell &in_cell, const Rect2i &in_rect) const;

	void _draw_item_cells(ItemPaint &io_paint);
	void _draw_row_highlight(const ItemPaint &in_paint, const CellSlot &in_slot, const CellHover &in_hover) const;
	void _draw_cell(const ItemPaint &in_paint, int in_col, const CellSlot &in_slot, const CellHover &in_hover);
	void _draw_cell_hover(const ItemPaint &in_paint, int in_col, const Rect2i &in_cell_rect, const CellHover &in_hover) const;
	void _draw_cell_selection(const ItemPaint &in_paint, int in_col, const Rect2i &in_cell_rect, const CellHover &in_hover);
	void _draw_cell_decorations(const ItemPaint &in_paint, int in_col, const CellSlot &in_slot, const Rect2i &in_cell_rect) const;
	void _draw_cell_content(const ItemPaint &in_paint, const CellPaint &in_cell) const;
	void _draw_cell_label(const RID &in_ci, const TreeItem::Cell &in_cell, const Rect2i &in_rect, const CellInk &in_ink) const;
	void _draw_cell_text(const RID &in_ci, const TreeItem::Cell &in_cell, const Point2 &in_origin, const CellInk &in_ink) const;
	void _draw_check_cell(const ItemPaint &in_paint, const CellPaint &in_cell) const;
	void _draw_range_cell(const ItemPaint &in_paint, const CellPaint &in_cell) const;
	void _draw_icon_cell(const ItemPaint &in_paint, const CellPaint &in_cell) const;
	void _draw_custom_cell(const ItemPaint &in_paint, const CellPaint &in_cell) const;
	void _call_custom_draw(TreeItem *in_item, const TreeItem::Cell &in_cell, const Rect2i &in_rect) const;
	void _draw_cell_buttons(const ItemPaint &in_paint, int in_col, const CellSlot &in_slot) const;
	void _draw_folding_arrow(const ItemPaint &in_paint) const;

	BranchLineStyle _make_branch_line_style(const Color &in_color, int in_base_width) const;
	bool _has_branch_line(const TreeItem *in_child) const;
	BranchBend _get_branch_bend(const ItemPaint &in_paint, const ChildRow &in_row) const;
	void _add_branch_horizontal(const BranchBend &in_bend, real_t in_end_x, const BranchLineStyle &in_style) const;
	void _add_branch_vertical(const BranchBend &in_bend, const BranchLineStyle &in_style, real_t in_from_y, real_t in_to_y) const;
	void _draw_branch_line(const ItemPaint &in_paint, const ChildRow &in_row, BranchLines &io_lines) const;
	bool _draw_children(const ItemPaint &in_paint, Point2 in_children_pos, int &io_htotal, int &io_htotal_raw);
	void _draw_clipped_arrow(const RID &in_ci, const Ref<Texture2D> &in_arrow, const Point2 &in_pos, int in_overhang) const;

	/* Drawing a whole frame of the tree, in tree_frame.cpp. */

	struct FrameLayout {
		Rect2 content_rect;
		Point2 draw_ofs; // Where rows start, below the column titles.
		Size2 draw_size;
		int title_height = 0;
		Rect2 main_clip_rect;
		Rect2 header_clip_rect;
	};

	// Where a drop lands, and the line style its indicator is drawn with.
	struct DropIndicator {
		Point2 draw_ofs;
		Point2 item_pos; // The target row in tree coordinates, before scrolling.
		Rect2 rect; // The target's first cell on screen.
		int cell_ofs = 0;
		int cell_width = 0;
		BranchLineStyle line;
		real_t join_nudge = 0;
		real_t stub_height = 0;
	};

	int _count_ancestors(const TreeItem *in_item) const;
	int _get_item_depth(const TreeItem *in_item) const;
	int _widen_for_title(int in_column, int in_width) const;
	int _widen_for_rows(int in_column, int in_width) const;
	FrameLayout _get_frame_layout() const;
	void _reset_layer(const RID &in_layer, const Rect2 &in_clip_rect) const;
	void _reset_layers(const FrameLayout &in_layout) const;
	void _draw_frame();
	const Ref<StyleBox> &_get_title_style(int in_col) const;
	real_t _get_title_text_x(int in_col, real_t in_title_width, const Ref<StyleBox> &in_style) const;
	void _draw_column_title(int in_col, const Rect2 &in_rect);
	void _draw_column_titles(const FrameLayout &in_layout);
	bool _can_stick(TreeItem *in_item) const;
	void _stack_sticky_items(Vector2 &out_last_ofs);
	void _draw_sticky_items(const FrameLayout &in_layout);
	void _draw_scroll_hint(const FrameLayout &in_layout);

	void _add_drop_line(const Point2 &in_from, const Point2 &in_to, const BranchLineStyle &in_style) const;
	real_t _get_folding_line_x(real_t in_x, const TreeItem *in_item, const Point2 &in_draw_ofs) const;
	bool _find_height_above(TreeItem *in_item, const TreeItem *in_ancestor, real_t &out_height);
	int _get_descendants_height(TreeItem *in_item);
	DropIndicator _get_drop_indicator(const Point2 &in_draw_ofs) const;
	void _draw_drop_indicator(const Point2 &in_draw_ofs);
	void _draw_drop_outline(const DropIndicator &in_indicator) const;
	void _draw_drop_unchanged(const DropIndicator &in_indicator);
	void _draw_drop_between(const DropIndicator &in_indicator);
	void _draw_drop_as_child(const DropIndicator &in_indicator, int in_descendants_height, real_t in_line_end_x);
	void _draw_drop_as_sibling(const DropIndicator &in_indicator, int in_total_height, real_t in_line_end_x);

	/* Keyboard, mouse and touch input, in tree_input.cpp. */

	struct TitleHit {
		bool in_band = false; // The point is on the row of column titles.
		int column = -1;
	};
	using SelectableFinder = TreeItem *(Tree::*)(TreeItem *, int);

	void _track_native_touch(const Ref<InputEvent> &in_event);
	static bool _is_shift_held(const Ref<InputEventKey> &in_key);
	void _keep_cursor_inside();
	bool _has_cursor_button() const;
	void _emit_cursor_button_clicked();
	void _place_cursor_on(TreeItem *in_item);
	TreeItem *_find_selectable_below(TreeItem *in_item, int in_col);
	TreeItem *_find_selectable_above(TreeItem *in_item, int in_col);
	bool _jump_cursor_to(TreeItem *in_target, int in_col, SelectableFinder in_find_selectable);

	// The key handlers return true when gui_input must stop there.
	bool _handle_key_action(const Ref<InputEvent> &in_event, const Ref<InputEventKey> &in_key);
	bool _handle_step_in(const Ref<InputEventKey> &in_key);
	bool _handle_step_out(const Ref<InputEventKey> &in_key);
	void _handle_step_up(const Ref<InputEventKey> &in_key);
	void _handle_step_down(const Ref<InputEventKey> &in_key);
	bool _handle_page_down();
	bool _handle_page_up();
	bool _handle_home();
	bool _handle_end();
	bool _handle_select_action();
	void _handle_accept_action();
	bool _handle_search_key(const Ref<InputEventKey> &in_key);

	bool _is_pressing_range_cell() const;
	void _start_range_drag(const Ref<InputEventMouseMotion> &in_motion);
	void _continue_range_drag(const Ref<InputEventMouseMotion> &in_motion);
	void _handle_mouse_motion(const Ref<InputEventMouseMotion> &in_motion);
	TitleHit _hit_test_titles(const Ref<InputEventMouseButton> &in_event, Point2 &out_body_pos) const;
	void _finish_editor_press(const Ref<InputEventMouseButton> &in_event);
	void _finish_left_press(const Ref<InputEventMouseButton> &in_event);
	void _finish_button_click(const Ref<InputEventMouseButton> &in_event);
	void _handle_mouse_release(const Ref<InputEventMouseButton> &in_event);
	void _handle_empty_press(const Ref<InputEventMouseButton> &in_event);
	void _handle_click(const Ref<InputEventMouseButton> &in_event);
	void _handle_wheel(const Ref<InputEventMouseButton> &in_event);
	void _handle_mouse_button(const Ref<InputEventMouseButton> &in_event);
	void _handle_pan_gesture(const Ref<InputEventPanGesture> &in_gesture);

	/* Mouse clicks on rows, in tree_click.cpp. */

	// What a click is made of. The search for the clicked row hands it down.
	struct ClickContext {
		Size2 limit;
		bool double_click = false;
		MouseButton button = MouseButton::NONE;
		Ref<InputEventWithModifiers> mods;
	};

	// Where the click is, relative to the row being looked at.
	struct ClickCursor {
		Point2i pos;
		int x_ofs = 0;
		int y_ofs = 0;
	};

	struct ClickedCell {
		TreeItem *item = nullptr;
		int col = 0;
		int col_width = 0;
		int col_ofs = 0;
		int x = 0; // Click position inside the cell.
		int item_h = 0;
		bool already_selected = false;
		bool already_cursor = false;
		bool is_sticky = false;
	};

	void _toggle_folding(TreeItem *in_item, const Ref<InputEventWithModifiers> &in_mods);
	void _cancel_button_press();
	void _press_cell_button(TreeItem *in_item, int in_col, int in_button_index);
	void _toggle_cell_selection(const ClickContext &in_click, const ClickedCell &in_cell);
	void _select_range_to(const ClickContext &in_click, const ClickedCell &in_cell);
	void _defer_single_select(const ClickedCell &in_cell);
	void _select_only_cell(const ClickContext &in_click, const ClickedCell &in_cell);
	bool _select_clicked_cell(const ClickContext &in_click, const ClickedCell &in_cell);
	void _toggle_check_cell(const ClickContext &in_click, const ClickedCell &in_cell);
	void _open_choice_popup(const ClickCursor &in_cursor, const ClickedCell &in_cell);
	bool _step_range_cell(const ClickContext &in_click, const ClickCursor &in_cursor, const ClickedCell &in_cell);
	bool _click_range_cell(const ClickContext &in_click, const ClickCursor &in_cursor, const ClickedCell &in_cell, bool &io_bring_up_editor);
	void _click_custom_cell(const ClickContext &in_click, const ClickCursor &in_cursor, const ClickedCell &in_cell);
	void _edit_clicked_cell(const ClickContext &in_click, const ClickCursor &in_cursor, const ClickedCell &in_cell);
	void _click_row(const ClickContext &in_click, const ClickCursor &in_cursor, TreeItem *in_item, int in_item_h, bool in_is_sticky);
	int _find_click(const ClickContext &in_click, const ClickCursor &in_cursor, TreeItem *in_item, bool in_is_sticky);
	void _click_tree(const ClickContext &in_click, const Point2i &in_pos);

	/* Hover tracking and drop targets, in tree_hover.cpp. */

	// What was hovered before an update, to tell what changed.
	struct HoverState {
		bool header_row = false;
		int header_column = 0;
		TreeItem *item = nullptr;
		int column = -1;
		int button_index = -1;
	};

	HoverState _get_hover_state() const;
	void _update_header_hover();
	bool _has_selected_ancestor(const TreeItem *in_item) const;
	bool _is_drop_in_place() const;
	void _update_drop_target(TreeItem *in_hovered, int in_section);
	void _update_row_hover(const HoverState &in_old);
	void _redraw_for_hover_change(const HoverState &in_old);

	/* Starting an edit on the selected cell, in tree_edit.cpp. */

	struct EditTarget {
		TreeItem *item = nullptr;
		int col = 0;
		Rect2 rect; // The cell's focus rectangle, scaled for the popup's viewport.
		real_t popup_scale = 1.0;
	};

	EditTarget _get_edit_target(TreeItem *in_item, int in_col) const;
	void _show_edit_popup(const Rect2 &in_rect, real_t in_popup_scale);
	void _edit_check_cell(const EditTarget &in_target);
	void _edit_custom_cell(const EditTarget &in_target);
	void _edit_choice_cell(const EditTarget &in_target);
	void _edit_line_cell(const EditTarget &in_target);
	void _edit_multiline_cell(const EditTarget &in_target);

	/* Committing an edit, in tree_edit.cpp. */

	bool _is_edit_finished() const;
	TreeItem::Cell *_get_edited_cell();
	void _finish_edit(bool in_hide_focus);
	static void _set_range_from_text(TreeItem::Cell &io_cell, const String &in_text);
	void _line_editor_submit(String in_text);
	void _apply_multiline_edit(bool in_hide_focus = false);
	void _text_editor_popup_modal_close();
	void _text_editor_gui_input(const Ref<InputEvent> &in_event);

	/* Selecting items and moving the cursor, in tree_select.cpp. */

	// One visit of select_single_item to a row. It carries what every cell of the row needs to decide.
	struct SelectPass {
		TreeItem *selected = nullptr;
		TreeItem *current = nullptr;
		TreeItem::Cell *selected_cell = nullptr;
		bool *in_range = nullptr;
		bool force_deselect = false;
	};

	void select_single_item(TreeItem *in_selected, TreeItem *in_current, int in_col, TreeItem *in_prev = nullptr, bool *out_in_range = nullptr, bool in_force_deselect = false);
	void _select_row_mode_cell(const SelectPass &in_pass, int in_col, TreeItem::Cell &io_cell, bool &io_emitted_row);
	void _select_chosen_cell(const SelectPass &in_pass, int in_col);
	void _select_other_cell(const SelectPass &in_pass, int in_col, TreeItem::Cell &io_cell);
	void _select_cells_of_row(const SelectPass &in_pass);
	void _move_cursor_column(int in_step);
	void _collapse_or_go_to_parent();
	void _expand_or_go_to_next_row();
	void _step_cursor_to(TreeItem *in_target, SelectableFinder in_find_selectable);
	void _shift_select_cell(TreeItem *in_item, int in_col);
	void _shift_deselect_cell(TreeItem *in_item, int in_col);

	/* Items leaving the tree and building the control, in tree_item.cpp and tree.cpp. */

	void _forget_item(TreeItem *in_item);
	RID _create_draw_layer();
	void _create_edit_popup();
	void _create_scroll_bars();
	void _create_timers();
	TreeItem *_create_root();

	// What has to happen after a change.
	void _queue_refresh();
	void _row_changed(TreeItem *in_item);
	void _column_sizing_changed(int in_column);
	void _reshape_column_title(int in_column);
	void _set_cursor(TreeItem *in_item, int in_column);

	// Notification handlers.
	void _on_mouse_exit();
	void _on_drag_begin();
	void _on_drag_end();
	void _follow_with_popup_editor();
	void _repeat_range_click(const Point2 &in_pos);

	// The editors a cell opens.
	void value_editor_changed(double in_value);
	void _create_popup_menu();
	void _update_popup_menu(const TreeItem::Cell &in_cell);
	void _create_value_editor();
	void _update_value_editor(const TreeItem::Cell &in_cell);
	String _get_range_cell_text(const TreeItem::Cell &in_cell) const;
	String _get_cell_display_text(TreeItem *in_item, int in_col) const;

	void popup_select(int in_option);

	void item_edited(int in_column, TreeItem *in_item, MouseButton in_custom_mouse_index = MouseButton::NONE);
	void item_changed(int in_column, TreeItem *in_item);
	void item_selected(int in_column, TreeItem *in_item, bool in_set_as_cursor);
	void item_deselected(int in_column, TreeItem *in_item);
	void update_min_size_for_item_change();

	void propagate_set_columns(TreeItem *in_item);

	struct ThemeCache {
		// The control itself.
		Ref<StyleBox> panel_style;
		float base_scale = 1.0;
		Ref<StyleBox> focus_style;
		Ref<AudioStream> focus_sound;

		// Row text.
		Ref<Font> font;
		int font_size = 0;
		Color font_color;
		Color font_disabled_color;
		Color font_outline_color;
		int font_outline_size = 0;

		// Hovered rows.
		Ref<StyleBox> hovered;
		Color font_hovered_color;
		Ref<StyleBox> hovered_dimmed;
		Color font_hovered_dimmed_color;
		Ref<AudioStream> item_hovered_sound;

		// Selected rows and the cursor.
		Ref<StyleBox> selected;
		Color font_selected_color;
		Ref<StyleBox> selected_focus;
		Ref<StyleBox> hovered_selected;
		Color font_hovered_selected_color;
		Ref<StyleBox> hovered_selected_focus;
		Ref<StyleBox> cursor;
		Ref<StyleBox> cursor_unfocus;
		Ref<AudioStream> item_selected_sound;

		// The chip behind the icon of a row.
		Ref<StyleBox> icon_chip;
		Ref<StyleBox> icon_chip_selected;
		Color icon_chip_selected_modulate;

		// Column titles.
		Ref<Font> tb_font;
		int tb_font_size = 0;
		Color title_button_color;
		Ref<StyleBox> title_button_pressed;
		Ref<StyleBox> title_button_hover;
		Ref<StyleBox> title_button;

		// Buttons in custom cells.
		Ref<StyleBox> custom_button;
		Color custom_button_font_highlight;
		Ref<StyleBox> custom_button_hover;
		Ref<StyleBox> custom_button_pressed;
		Ref<StyleBox> button_hover;
		int button_margin = 0;
		Ref<StyleBox> button_pressed;

		// Check cells, enabled then disabled.
		Ref<Texture2D> checked;
		Ref<Texture2D> unchecked;
		Ref<Texture2D> indeterminate;
		Ref<Texture2D> checked_disabled;
		Ref<Texture2D> unchecked_disabled;
		Ref<Texture2D> indeterminate_disabled;

		// Choice and range cells.
		Ref<Texture2D> select_arrow;
		Ref<Texture2D> updown;

		// Folding arrows.
		Ref<Texture2D> arrow_collapsed_mirrored;
		Ref<Texture2D> arrow_collapsed;
		Ref<Texture2D> arrow;

		// Lines that join parents to children, and row guides.
		int draw_relationship_lines = 0;
		Color relationship_line_color;
		int relationship_line_width = 0;
		Color parent_hl_line_color;
		int parent_hl_line_width = 0;
		int parent_hl_line_margin = 0;
		Color children_hl_line_color;
		int children_hl_line_width = 0;
		int draw_guides = 0;
		Color guide_color;

		// Dropping.
		Color drop_position_color;
		Color drop_on_item_color;
		int dragging_unfold_wait_msec = 500;

		// Spacing inside a row.
		int item_margin = 0;
		int h_separation = 0;
		int v_separation = 0;
		int inner_item_margin_top = 0;
		int inner_item_margin_right = 0;
		int inner_item_margin_bottom = 0;
		int inner_item_margin_left = 0;
		int check_h_separation = 0;
		int icon_h_separation = 0;
		int icon_max_width = 0;
		Point2 offset; // The scroll position.

		// Scrolling.
		Ref<Texture2D> scroll_hint;
		Color scroll_hint_color;
		int scroll_max_sticky_items = 5;
		int scroll_border = 0;
		int scroll_speed = 0;
		int scrollbar_h_separation = 0;
		int scrollbar_v_separation = 0;
		int scrollbar_margin_left = -1;
		int scrollbar_margin_top = -1;
		int scrollbar_margin_right = -1;
		int scrollbar_margin_bottom = -1;
	} theme_cache;

	struct Cache {
		enum ClickType {
			CLICK_NONE,
			CLICK_TITLE,
			CLICK_BUTTON,
		};

		// What was pressed, kept until release.
		ClickType click_type = Cache::CLICK_NONE;
		Point2 click_pos;
		TreeItem *click_item = nullptr;
		int click_column = 0;
		int click_index = -1;
		int click_id = -1;

		// What is under the mouse.
		TreeItem *hover_item = nullptr;
		int hover_column = -1;
		int hover_button_index_in_column = -1;
		bool hover_header_row = false;
		int hover_header_column = -1;

		int font_height = -1;
		bool rtl = false;
	} cache;

	int _get_title_button_height() const;
	int _get_offset_below_sticky(const TreeItem *in_item, int in_y_offset) const;
	Size2 _get_cell_icon_size(const TreeItem::Cell &in_cell) const;

	// Scrolling.
	HScrollBar *h_scroll = nullptr;
	bool h_scroll_enabled = true;
	VScrollBar *v_scroll = nullptr;
	bool v_scroll_enabled = true;

	void _scroll_moved(float in_value);
	void update_scrollbars();
	Size2 get_internal_min_size() const;

	// Keyboard search.
	bool cursor_can_exit_tree = true;
	uint64_t last_keypress = 0;
	String incr_search;
	void _do_incr_search(const String &in_add);
	void _incr_search_as_needed(const Ref<InputEventKey> &in_event_key);

	TreeItem *_search_item_text(TreeItem *in_at, const String &in_find, int *out_col, bool in_selectable, bool in_backwards = false);

	/* Hit testing, in tree_lookup.cpp. */

	// The row under a point. The height is what the search used up, so a parent can skip the rows it passed.
	struct RowSearch {
		TreeItem *item = nullptr;
		int column = -1;
		int section = COLUMN_NOT_FOUND;
		int height = 0;
	};

	struct ColumnSpan {
		int column = -1;
		int offset = 0;
		int width = 0;
		real_t x = 0;
	};

	struct ButtonHit {
		TreeItem *item = nullptr;
		int column = -1;
		int button = -1;
		int section = -1;
	};

	struct FindColumnButtonResult {
		int column_index = -1;
		int button_index = -1;
		int column_width = -1;
		int column_offset = -1;
		int pos_x = -1;
	};

	// What decides where a drop lands inside one row.
	struct DropProbe {
		bool item_accepts = false;
		bool parent_accepts = false;
		bool has_children = false;
		bool can_have_siblings = false;
		bool over_content = false;
		real_t y = 0;
		int height = 0;

		int side() const { return y < height / 2 ? -1 : 1; }
	};

	int _get_hit_width(int in_col, int in_merged) const;
	ColumnSpan _find_column_at_x(const TreeItem *in_item, real_t in_x) const;
	int _find_button_in_column(const TreeItem::Cell &in_cell, int in_x, int &io_width) const;
	FindColumnButtonResult _find_column_and_button_at_pos(int in_x_arg, const TreeItem *in_item, int in_x_ofs, int in_x_limit) const;
	int _get_drop_target_depth(int in_item_depth, real_t in_x) const;
	int _get_mixed_drop_section(const DropProbe &in_probe) const;
	int _get_drop_section_in_row(TreeItem *in_item, int in_depth, const Point2 &in_pos, int in_height) const;
	bool _search_sticky_rows(const Point2 &in_pos, RowSearch &out_result) const;
	RowSearch _search_rows(TreeItem *in_item, const Point2 &in_pos, bool in_check_sticky) const;
	RowSearch _find_row_at(const Point2 &in_pos) const;
	ButtonHit _find_button_hit(const Point2 &in_pos) const;
	bool _is_over_header(const Point2 &in_pos) const;
	String _get_header_tooltip(const Point2 &in_pos) const;
	String _get_cell_tooltip(TreeItem *in_item, int in_col) const;
	real_t _get_column_left(int in_column) const;
	Rect2 _clamp_button_rect(const Rect2 &in_column, const Rect2 &in_button, int in_buttons_width) const;
	Rect2 _get_button_rect(const TreeItem::Cell &in_cell, int in_button, const Rect2 &in_column) const;
	const Rect2 &_get_focus_rect(const TreeItem *in_item, int in_col) const;
	void _set_focus_rect(TreeItem *in_item, int in_col, const Rect2 &in_rect);

	// Touch scrolling, which keeps moving after the finger lifts.
	bool using_native_touch = true;
	bool drag_touching = false;
	bool drag_touching_deaccel = false;
	float drag_from = 0.0;
	float drag_accum = 0.0;
	float drag_speed = 0.0;
	bool scrolling = false; // The middle of a drag that may scroll.
	bool click_handled = false;

	// Behavior set by the owner.
	bool hide_folding = false;
	bool enable_recursive_folding = true;
	bool enable_drag_unfolding = true;
	bool enable_auto_tooltip = true;
	bool allow_reselect = false;
	bool allow_rmb_select = false;
	bool allow_search = true;
	bool force_edit_checkbox_only_on_checkbox = false;
	ScrollHintMode scroll_hint_mode = SCROLL_HINT_MODE_DISABLED;
	bool tile_scroll_hint = false;

	// Unfolds a folded row that a drag rests on.
	Timer *dropping_unfold_timer = nullptr;
	void _on_dropping_unfold_timer_timeout();
	void _reset_drop_mode_over();

	// Hover is worked out once per frame, however many changes ask for it.
	bool hovered_update_queued = false;
	void _determine_hovered_item();
	void _queue_update_hovered_item();

	bool _is_branch_selected(TreeItem *in_from) const;
	bool _is_sibling_branch_selected(TreeItem *in_from) const;
	int _count_selected_items(TreeItem *in_from) const;
	void _go_left();
	void _go_right();
	void _go_up();
	void _go_down();
	void _shift_select_range(TreeItem *new_item);

	/* Scrolling, in tree_scroll.cpp. */

	struct ScrollbarLayout {
		bool show_vertical = false;
		bool show_horizontal = false;
		Size2 page;
	};

	// The vertical extent of one row in scroll space.
	struct RowSpan {
		bool is_valid = false;
		int top = 0;
		int height = 0;
		int visible = 0;
	};

	bool _scroll(bool in_horizontal, float in_pages);

	Rect2 _get_panel_content_rect() const;
	Rect2 _get_scrollbar_layout_rect() const;
	Rect2 _get_content_rect() const; // Considering the background stylebox and scrollbars.
	ScrollbarLayout _decide_scrollbars(const Rect2 &in_panel, int in_title_height, const Size2 &in_internal_min) const;
	void _place_scrollbars(const ScrollbarLayout &in_layout);
	RowSpan _get_row_span(TreeItem *in_item, const Size2 &in_area) const;
	void _reveal_cursor_row(const Size2 &in_area, double &out_moved);
	void _reveal_cursor_column(const Size2 &in_area, double &out_moved);
	void _stop_touch_scrolling();
	void _coast_after_touch_drag();
	void _scroll_when_dragging_near_edge();
	void _scroll_on_frame();

	/* Accessibility tree, in tree_accessibility.cpp. */

	struct AccessibilityWalk {
		Point2 ofs;
		int row = 0;
	};

	void _check_item_accessibility(TreeItem *in_item, PackedStringArray &out_warnings, int &out_row_arg) const;

	static void _forget_item_elements(TreeItem *in_item);
	void _forget_accessibility_elements();
	void _update_accessibility();
	void _update_accessibility_columns(const RID &in_tree_element, int in_header_height);
	void _update_accessibility_scroll_area(const RID &in_tree_element);
	void _update_accessibility_branch(TreeItem *in_item, int in_level, AccessibilityWalk &io_walk);
	void _update_accessibility_row(TreeItem *in_item, int in_level, AccessibilityWalk &io_walk);
	void _update_accessibility_cells(TreeItem *in_item, int in_row, real_t in_row_height);
	void _update_accessibility_cell(TreeItem *in_item, int in_col, int in_row);
	void _update_accessibility_cell_value(TreeItem *in_item, int in_col);
	void _update_accessibility_buttons(TreeItem *in_item, int in_col, Vector2 in_right_edge);

protected:
	virtual void _update_theme_item_cache() override;

	// A subclass can keep room at the end of a row and draw there.
	virtual int _get_row_tail_width(const TreeItem *in_item) const { return 0; }
	virtual void _draw_row_tail(const TreeItem *in_item, const RID &in_canvas_item, const Rect2 &in_row) const {}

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

	// Items.
	void clear();
	TreeItem *create_item(TreeItem *in_parent = nullptr, int in_index = -1);
	TreeItem *get_root() const { return root; }
	TreeItem *get_last_item() const;
	void set_hide_root(bool in_enabled);
	bool is_root_hidden() const;

	// Selection and the cursor.
	void set_select_mode(SelectMode in_mode);
	SelectMode get_select_mode() const;
	void set_selected(TreeItem *in_item, int in_column = 0);
	TreeItem *get_selected() const { return selected_item; }
	TreeItem *get_next_selected(TreeItem *in_item);
	int get_selected_column() const { return selected_col; }
	bool is_anything_selected();
	void deselect_all();
	int get_pressed_button() const { return pressed_button; }
	void set_cursor_can_exit_tree(bool in_enable);
	void ensure_cursor_is_visible();

	// Columns.
	int get_columns() const { return columns.size(); }
	void set_columns(int in_columns);
	int get_column_width(int in_column) const;
	int get_column_minimum_width(int in_column) const;
	void set_column_custom_minimum_width(int in_column, int in_min_width);
	bool is_column_expanding(int in_column) const;
	void set_column_expand(int in_column, bool in_expand);
	int get_column_expand_ratio(int in_column) const;
	void set_column_expand_ratio(int in_column, int in_ratio);
	bool is_column_clipping_content(int in_column) const;
	void set_column_clip_content(int in_column, bool in_fit);

	// Column titles.
	void set_column_titles_visible(bool in_show);
	bool are_column_titles_visible() const;
	String get_column_title(int in_column) const;
	void set_column_title(int in_column, const String &in_title);
	String get_column_title_tooltip_text(int in_column) const;
	void set_column_title_tooltip_text(int in_column, const String &in_tooltip);
	HorizontalAlignment get_column_title_alignment(int in_column) const;
	void set_column_title_alignment(int in_column, HorizontalAlignment in_alignment);
	Control::TextDirection get_column_title_direction(int in_column) const;
	void set_column_title_direction(int in_column, Control::TextDirection in_text_direction);
	String get_column_title_language(int in_column) const;
	void set_column_title_language(int in_column, const String &in_language);

	// Editing.
	bool edit_selected(bool in_force_edit = false);
	bool is_editing();
	TreeItem *get_edited() const { return edited_item; }
	int get_edited_column() const { return edited_col; }
	Rect2 get_custom_popup_rect() const;
	RID get_custom_drawing_canvas_item() const { return custom_ci; }
	void set_editor_selection(int in_from_line, int in_to_line, int in_from_column = -1, int in_to_column = -1, int in_caret = 0);

	Rect2 get_item_rect(TreeItem *in_item, int in_column = -1, int in_button = -1) const;
	int get_item_offset(TreeItem *in_item) const;

	// First item that starts with the text, from the current focused item down and wraps around.
	TreeItem *search_item_text(const String &in_find, int *out_col = nullptr, bool in_selectable = false);
	// First item that matches the whole text, from the first item down.
	TreeItem *get_item_with_text(const String &in_find) const;
	TreeItem *get_item_with_metadata(const Variant &in_find, int in_column = -1) const;

	// Scrolling.
	Point2 get_scroll() const;
	void scroll_to_item(TreeItem *in_item, bool in_center_on_item = false);
	VScrollBar *get_vscroll_bar() { return v_scroll; }
	bool is_h_scroll_enabled() const;
	void set_h_scroll_enabled(bool in_enable);
	bool is_v_scroll_enabled() const;
	void set_v_scroll_enabled(bool in_enable);
	ScrollHintMode get_scroll_hint_mode() const;
	void set_scroll_hint_mode(ScrollHintMode in_mode);
	bool is_scroll_hint_tiled();
	void set_tile_scroll_hint(bool in_enable);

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
