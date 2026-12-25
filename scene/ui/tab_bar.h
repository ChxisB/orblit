/**************************************************************************/
/*  tab_bar.h                                                             */

#pragma once

#include "scene/property_list_helper.h"
#include "scene/resources/text_line.h"
#include "scene/ui/control.h"

#include <climits> // INT_MAX

class HBoxContainer;
class Timer;

// A row of tabs with scroll arrows, per-tab buttons and drag-to-rearrange.
//
// Tab positions are cached in `Tab` and rebuilt by `_relayout()` after any
// change that can move or resize a tab. Drawing and hit testing only read
// that cache, so every mutator must finish by relaying out.
//
// The implementation is split by concern: `tab_bar.cpp` (storage and
// selection), `tab_bar_layout.cpp` (sizes and scrolling), `tab_bar_draw.cpp`,
// `tab_bar_input.cpp` and `tab_bar_drag_drop.cpp`.
class TabBar : public Control {
	ORBLIT_CLASS(TabBar, Control);

public:
	enum AlignmentMode {
		ALIGNMENT_LEFT,
		ALIGNMENT_CENTER,
		ALIGNMENT_RIGHT,
		ALIGNMENT_MAX,
	};

	enum CloseButtonDisplayPolicy {
		CLOSE_BUTTON_SHOW_NEVER,
		CLOSE_BUTTON_SHOW_ACTIVE_ONLY,
		CLOSE_BUTTON_SHOW_ALWAYS,
		CLOSE_BUTTON_MAX
	};

	// Indexes the per-tab font color overrides and picks the theme colors.
	enum DrawMode {
		DRAW_NORMAL,
		DRAW_PRESSED,
		DRAW_HOVER,
		DRAW_DISABLED,
		DRAW_MAX,
	};

	enum SizingMode {
		TAB_SIZING_FIT_CONTENT,
		TAB_SIZING_UNIFORM,
		TAB_SIZING_JUSTIFY,
		TAB_SIZING_EXPAND,
		TAB_SIZING_MAX
	};

private:
	struct Tab {
		// Created on demand. A stale element is pushed to the accessibility
		// system again on the next update.
		mutable RID accessibility_element;
		mutable bool accessibility_stale = true;

		// Indexed by DrawMode. A color with zero alpha means "no override".
		Color font_color_overrides[DrawMode::DRAW_MAX] = { Color(0, 0, 0, 0), Color(0, 0, 0, 0), Color(0, 0, 0, 0), Color(0, 0, 0, 0) };

		String text;
		String tooltip;
		String language;
		Control::TextDirection text_direction = Control::TEXT_DIRECTION_INHERITED;
		Ref<TextLine> shaped_text;

		Ref<Texture2D> icon;
		int icon_max_width = 0;
		Ref<Texture2D> right_button;

		bool disabled = false;
		bool hidden = false;
		Variant metadata;

		// Layout results, valid after the last `_layout_tabs()`.
		bool truncated = false;
		int x_offset = 0; // Left edge in left-to-right coordinates.
		int width = 0; // Final width, buttons included.
		int text_width = 0;

		// Set while drawing and read by hit testing.
		Rect2 right_button_rect;
		Rect2 close_button_rect;

		bool is_selectable() const { return !disabled && !hidden; }

		// Properties are registered against a default Tab that never shapes text.
		struct DefaultsOnly {};
		Tab() { shaped_text.instantiate(); }
		explicit Tab(DefaultsOnly) {}
	};

	// Value is the number of tabs one scroll step moves, so a direction can be
	// used as a step.
	enum class ScrollArrow {
		TOWARD_START = -1,
		NO_ARROW = 0,
		TOWARD_END = 1,
	};

	enum class ButtonHit {
		NO_BUTTON,
		RIGHT_BUTTON,
		CLOSE_BUTTON,
	};

	// Horizontal room the layout may use. `with_buttons` leaves space for the
	// two scroll arrows. `per_tab_max` is INT_MAX when tabs are not capped.
	struct WidthBudget {
		int without_buttons = 0;
		int with_buttons = 0;
		int per_tab_max = INT_MAX;
	};

	struct WidthTotals {
		int visible_count = 0;
		int sum = 0;
		int widest = 0;
	};

	// How the non-FIT_CONTENT sizing modes stretch the visible tabs.
	struct StretchPlan {
		bool stretches = false;
		int uniform_width = 0;
		float justify_ratio = 1.0f;
		int spare_pixels = 0; // Handed out one per tab, from the first tab.
	};

	static inline PropertyListHelper base_property_helper;
	PropertyListHelper property_helper;

	// Scrolling. Tabs in [first_drawn_tab, last_drawn_tab] are laid out.
	int first_drawn_tab = 0;
	int last_drawn_tab = 0;
	ScrollArrow highlighted_arrow = ScrollArrow::NO_ARROW;
	bool scroll_buttons_shown = false;
	bool tabs_clipped_at_end = false;

	Vector<Tab> tabs;
	int current_tab = -1;
	int previous_tab = -1;

	AlignmentMode tab_alignment = ALIGNMENT_LEFT;
	SizingMode tab_sizing = TAB_SIZING_FIT_CONTENT;
	bool clip_tabs = true;

	int right_button_hover = -1;
	bool right_button_pressed = false;
	int close_button_hover = -1;
	bool close_button_pressed = false;
	CloseButtonDisplayPolicy close_policy = CLOSE_BUTTON_SHOW_NEVER;
	bool close_with_middle_mouse = true;

	bool tab_style_v_flip = false;
	bool select_with_rmb = false;
	bool deselect_enabled = false;
	bool switch_on_release = false;

	int hovered_tab = -1;
	int max_tab_width = 0;
	bool scrolling_enabled = true;
	bool drag_to_rearrange_enabled = false;
	bool valid_drag_over = false; // A droppable tab is being dragged over this bar.
	bool scroll_to_selected = true;
	int tabs_rearrange_group = -1;
	bool switch_on_drag_hover = true;

	// Touch scrolling. Armed on press, active once the finger moved far enough.
	bool touch_scroll_armed = false;
	bool touch_scroll_active = false;
	Vector2 touch_scroll_accum;
	int touch_pressed_tab = -1;
	bool drag_drop_allowed = true;
	bool long_press_drag = false;
	static constexpr float TOUCH_SCROLL_START_DISTANCE = 8.0f;
	static constexpr float TOUCH_SCROLL_STEP = 40.0f;

	// A current tab chosen before the first layout is kept until the tab count is known.
	static const int NO_DEFERRED_TAB = -2;
	bool startup_complete = false;
	int deferred_current_tab = NO_DEFERRED_TAB;

	static constexpr float GAMEPAD_FIRST_REPEAT_DELAY = 0.5f;
	static constexpr float GAMEPAD_REPEAT_INTERVAL = 1.0f / 20;
	float gamepad_repeat_countdown = GAMEPAD_FIRST_REPEAT_DELAY;

	struct ThemeCache {
		int h_separation = 0;
		int tab_separation = 0;
		int icon_max_width = 0;
		int hover_switch_wait_msec = 500;

		Ref<StyleBox> tab_unselected_style;
		Ref<StyleBox> tab_hovered_style;
		Ref<StyleBox> tab_selected_style;
		Ref<StyleBox> tab_disabled_style;
		Ref<StyleBox> tab_focus_style;
		Ref<StyleBox> tab_group_style;

		Ref<Texture2D> increment_icon;
		Ref<Texture2D> increment_hl_icon;
		Ref<Texture2D> decrement_icon;
		Ref<Texture2D> decrement_hl_icon;
		Ref<Texture2D> drop_mark_icon;
		Color drop_mark_color;

		Ref<Font> font;
		int font_size;
		int outline_size = 0;

		Color font_selected_color;
		Color font_hovered_color;
		Color font_unselected_color;
		Color font_disabled_color;
		Color font_outline_color;

		Color icon_selected_color;
		Color icon_hovered_color;
		Color icon_unselected_color;
		Color icon_disabled_color;

		Ref<Texture2D> close_icon;
		Ref<StyleBox> button_pressed_style;
		Ref<StyleBox> button_hl_style;

		Ref<AudioStream> focus_sound;
		Ref<AudioStream> hover_sound;
		Ref<AudioStream> pressed_sound;
		Ref<AudioStream> pressed_disabled_sound;
		Ref<AudioStream> drag_started_sound;
		Ref<AudioStream> drag_ended_sound;
	} theme_cache;

	Timer *hover_switch_timer = nullptr;

	// Sizes, in tab_bar_layout.cpp.
	bool _shows_close_button(int in_tab) const;
	int _get_scroll_buttons_width() const;
	int _get_room_beside_buttons() const;
	Size2 _get_icon_size(int in_tab) const;
	int _get_natural_tab_width(int in_tab) const;
	void _add_tab_content_size(int in_tab, const Ref<StyleBox> &in_style, int in_vertical_margin, Size2 &io_size) const;
	int _fit_span_beside_buttons(int in_room) const;

	// Layout, in tab_bar_layout.cpp.
	void _relayout();
	void _layout_tabs();
	WidthBudget _measure_width_budget() const;
	void _measure_natural_widths();
	WidthTotals _total_visible_widths() const;
	int _sum_scaled_widths(float in_ratio) const;
	StretchPlan _plan_stretch(const WidthTotals &in_totals, int in_room) const;
	int _stretched_width(int in_natural, const StretchPlan &in_plan) const;
	void _fit_text_to_cap(Tab &io_tab, int in_natural_width, int in_cap);
	void _apply_final_widths(const StretchPlan &in_plan, int in_per_tab_max);
	void _drop_tabs_until_buttons_fit(int &io_span, const WidthBudget &in_budget);
	int _place_tabs(const WidthBudget &in_budget);
	void _align_tabs(int in_span, const WidthBudget &in_budget);
	void _change_hovered_tab(int in_tab);
	void _clear_button_hover();
	void _refresh_hover();
	void _trim_excess_scroll();
	void _scroll_forward_to_show(int in_tab);

	// Drawing, in tab_bar_draw.cpp.
	DrawMode _get_style_mode(int in_tab) const;
	DrawMode _get_color_mode(int in_tab) const;
	Ref<StyleBox> _get_style(DrawMode in_mode) const;
	Color _get_font_color(int in_tab, DrawMode in_mode) const;
	Color _get_icon_color(DrawMode in_mode) const;
	void _draw_tab_frame(const Ref<StyleBox> &in_style, const Rect2 &in_rect, bool in_focused);
	float _draw_tab_icon(int in_tab, float in_x, const Rect2 &in_content, const Color &in_color);
	float _draw_tab_title(int in_tab, float in_x, const Rect2 &in_content, const Color &in_color);
	Rect2 _place_button(const Ref<Texture2D> &in_icon, float in_x, const Rect2 &in_content) const;
	void _draw_tab_button(const Ref<Texture2D> &in_icon, const Rect2 &in_rect, bool in_hovered, bool in_pressed);
	void _draw_tab(int in_tab, float in_x, bool in_focused);
	void _draw_scroll_arrow(const Ref<Texture2D> &in_texture, float in_x, bool in_enabled);
	void _draw_scroll_buttons();
	Rect2 _get_drawn_tabs_rect() const;
	void _draw_tabs();

	// Pointer, touch and keyboard input, in tab_bar_input.cpp.
	ScrollArrow _get_arrow_at(const Point2 &in_pos) const;
	bool _can_scroll(ScrollArrow in_arrow) const;
	bool _press_scroll_button(const Point2 &in_pos);
	void _update_scroll_button_highlight(const Point2 &in_pos);
	void _scroll_by_wheel(const InputEventMouseButton &in_button);
	void _scroll_by_touch_drag(const Vector2 &in_motion);
	bool _is_droppable_drag_at(const Point2 &in_pos) const;
	void _mark_drag_over();
	ButtonHit _get_button_hit(int in_tab, const Point2 &in_pos) const;
	void _arm_button(ButtonHit in_hit);
	void _fire_button_signal(const StringName &in_signal, int in_tab);
	void _release_pressed_buttons();
	void _activate_tab(int in_tab);
	void _handle_mouse_motion(const InputEventMouseMotion &in_motion);
	bool _click_at(const Point2 &in_pos, MouseButton in_button);
	bool _handle_mouse_button(const InputEventMouseButton &in_button);
	void _handle_screen_drag(const InputEventScreenDrag &in_drag);
	void _begin_touch(const Point2 &in_pos);
	void _complete_touch_tap(const Point2 &in_pos);
	void _end_touch(const Point2 &in_pos);
	void _end_long_press(const Point2 &in_pos);
	void _handle_screen_touch(const InputEventScreenTouch &in_touch);
	int _get_available_tab_toward(bool in_toward_end) const;
	bool _navigate_to(int in_tab);
	void _handle_navigation_action(const Ref<InputEvent> &in_event);
	bool _handle_pointer_event(const Ref<InputEvent> &in_event);
	void _on_mouse_exited();

	// Drag and drop, in tab_bar_drag_drop.cpp.
	void _add_drag_icon(HBoxContainer *in_preview, int in_tab) const;
	void _add_drag_title(HBoxContainer *in_preview, int in_tab) const;
	TabBar *_get_rearrange_partner(const EntityPath &in_path) const;
	int _get_drop_slot_in_bar(int in_dragged_tab, int in_hovered_tab, const Point2 &in_point) const;
	int _get_drop_slot_from_other_bar(int in_hovered_tab, const Point2 &in_point) const;
	void _on_hover_switch_timeout();
	int _get_drop_mark_x_beside(int in_closest_tab, float in_mouse_x) const;
	int _get_drop_mark_x_at_row_end(float in_mouse_x) const;
	int _get_drop_mark_x() const;

	// Text, storage and selection, in tab_bar.cpp.
	void _shape_title(int in_tab);
	void _relayout_and_follow_selection();
	void _relayout_after_metrics_change();
	void _request_resize();
	void _repeat_gamepad_navigation();
	void _reset_to_empty();
	void _clamp_scroll_window();
	int _find_selectable_near(int in_tab) const;
	bool _has_selectable_tab() const;
	bool _can_clear_selection() const;

	// Accessibility, in tab_bar.cpp.
	RID _ensure_tab_element(int in_tab, RID in_bar) const;
	void _publish_tab_accessibility(int in_tab, RID in_bar);
	void _update_accessibility();
	void _forget_accessibility_elements();
	void _free_tab_accessibility(int in_tab);
	void _on_accessibility_scroll_into_view(const Variant &in_data, int in_tab);
	void _on_accessibility_focus(const Variant &in_data, int in_tab);

protected:
	virtual void gui_input(const Ref<InputEvent> &in_event) override;
	virtual String get_tooltip(const Point2 &in_pos) const override;

	bool _set(const StringName &in_name, const Variant &in_value) { return property_helper.property_set_value(in_name, in_value); }
	bool _get(const StringName &in_name, Variant &out_ret) const { return property_helper.property_get_value(in_name, out_ret); }
	void _get_property_list(List<PropertyInfo> *out_list) const { property_helper.get_property_list(out_list); }
	bool _property_can_revert(const StringName &in_name) const { return property_helper.property_can_revert(in_name); }
	bool _property_get_revert(const StringName &in_name, Variant &out_property) const { return property_helper.property_get_revert(in_name, out_property); }

	void _notification(int in_what);
	static void register_members();

	Variant get_drag_data(const Point2 &in_point) override;
	bool can_drop_data(const Point2 &in_point, const Variant &in_data) const override;
	void drop_data(const Point2 &in_point, const Variant &in_data) override;

	void _move_tab_from(TabBar *in_from_bar, int in_from_index, int in_to_index);

public:
	RID get_tab_accessibility_element(int in_tab) const;
	virtual RID get_focused_accessibility_element() const override;

	// Drag and drop entry points shared with TabContainer and the dock tabs.
	// `in_type` names the kind of tab so unrelated tab strips reject each other.
	Variant _handle_get_drag_data(const String &in_type, const Point2 &in_point);
	bool _handle_can_drop_data(const String &in_type, const Point2 &in_point, const Variant &in_data) const;
	void _handle_drop_data(const String &in_type, const Point2 &in_point, const Variant &in_data, const Callable &in_move_tab_callback, const Callable &in_move_tab_from_other_callback);
	void _draw_tab_drop(RID in_canvas_item);
	void _handle_switch_on_hover(const Variant &in_data) const;

	void add_tab(const String &in_title = "", const Ref<Texture2D> &in_icon = Ref<Texture2D>());
	void remove_tab(int in_tab);
	void clear_tabs();
	void move_tab(int in_from, int in_to);
	void set_tab_count(int in_count);
	int get_tab_count() const { return tabs.size(); }

	void set_current_tab(int in_tab);
	int get_current_tab() const { return current_tab; }
	int get_previous_tab() const { return previous_tab; }
	int get_hovered_tab() const { return hovered_tab; }
	int get_previous_available(int in_from = -1) const;
	int get_next_available(int in_from = -1) const;
	bool select_previous_available();
	bool select_next_available();

	void set_tab_title(int in_tab, const String &in_title);
	String get_tab_title(int in_tab) const;
	void set_tab_tooltip(int in_tab, const String &in_tooltip);
	String get_tab_tooltip(int in_tab) const;
	void set_tab_text_direction(int in_tab, Control::TextDirection in_direction);
	Control::TextDirection get_tab_text_direction(int in_tab) const;
	void set_tab_language(int in_tab, const String &in_language);
	String get_tab_language(int in_tab) const;
	void set_tab_icon(int in_tab, const Ref<Texture2D> &in_icon);
	Ref<Texture2D> get_tab_icon(int in_tab) const;
	void set_tab_icon_max_width(int in_tab, int in_width);
	int get_tab_icon_max_width(int in_tab) const;
	void set_tab_button_icon(int in_tab, const Ref<Texture2D> &in_icon);
	Ref<Texture2D> get_tab_button_icon(int in_tab) const;
	void set_tab_disabled(int in_tab, bool in_disabled);
	bool is_tab_disabled(int in_tab) const;
	void set_tab_hidden(int in_tab, bool in_hidden);
	bool is_tab_hidden(int in_tab) const;
	void set_tab_metadata(int in_tab, const Variant &in_metadata);
	Variant get_tab_metadata(int in_tab) const;

	void set_font_color_override_all(int in_tab, const Color &in_color);
	void set_font_color_override(int in_tab, DrawMode in_mode, const Color &in_color);
	Color get_font_color_override(int in_tab, DrawMode in_mode) const;

	int get_tab_idx_at_point(const Point2 &in_point) const;
	int get_closest_tab_idx_to_point(const Point2 &in_point) const;
	Rect2 get_tab_rect(int in_tab) const;

	void set_tab_alignment(AlignmentMode in_alignment);
	AlignmentMode get_tab_alignment() const { return tab_alignment; }
	void set_tab_sizing(SizingMode in_sizing);
	SizingMode get_tab_sizing() const { return tab_sizing; }
	void set_clip_tabs(bool in_clip_tabs);
	bool get_clip_tabs() const { return clip_tabs; }
	void set_tab_style_v_flip(bool in_flip) { tab_style_v_flip = in_flip; }
	void set_max_tab_width(int in_width);
	int get_max_tab_width() const { return max_tab_width; }

	void set_tab_close_display_policy(CloseButtonDisplayPolicy in_policy);
	CloseButtonDisplayPolicy get_tab_close_display_policy() const { return close_policy; }
	void set_close_with_middle_mouse(bool in_enabled) { close_with_middle_mouse = in_enabled; }
	bool get_close_with_middle_mouse() const { return close_with_middle_mouse; }

	void set_tab_offset(int in_offset);
	int get_tab_offset() const;
	bool get_offset_buttons_visible() const;
	void ensure_tab_visible(int in_tab);
	void set_scrolling_enabled(bool in_enabled) { scrolling_enabled = in_enabled; }
	bool get_scrolling_enabled() const { return scrolling_enabled; }
	void set_scroll_to_selected(bool in_enabled);
	bool get_scroll_to_selected() const { return scroll_to_selected; }

	void set_drag_to_rearrange_enabled(bool in_enabled) { drag_to_rearrange_enabled = in_enabled; }
	bool get_drag_to_rearrange_enabled() const { return drag_to_rearrange_enabled; }
	void set_tabs_rearrange_group(int in_group_id) { tabs_rearrange_group = in_group_id; }
	int get_tabs_rearrange_group() const { return tabs_rearrange_group; }
	void set_switch_on_drag_hover(bool in_enabled) { switch_on_drag_hover = in_enabled; }
	bool get_switch_on_drag_hover() const { return switch_on_drag_hover; }

	void set_select_with_rmb(bool in_enabled) { select_with_rmb = in_enabled; }
	bool get_select_with_rmb() const { return select_with_rmb; }
	void set_deselect_enabled(bool in_enabled);
	bool get_deselect_enabled() const { return deselect_enabled; }
	void set_switch_on_release(bool in_switch) { switch_on_release = in_switch; }

	Size2 get_minimum_size() const override;
	Size2 get_desired_size() const override;

	TabBar();
};

DECLARE_VARIANT_ENUM(TabBar::AlignmentMode);
DECLARE_VARIANT_ENUM(TabBar::SizingMode);
DECLARE_VARIANT_ENUM(TabBar::CloseButtonDisplayPolicy);
