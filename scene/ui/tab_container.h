/**************************************************************************/
/*  tab_container.h                                                       */

#pragma once

#include "scene/property_list_helper.h"
#include "scene/ui/container.h"
#include "scene/ui/tab_bar.h"

class Button;
class HBoxContainer;
class Popup;

// Pages under one row of tabs. Every child that takes part in layout is a page with its own tab.
// The tab bar owns the tabs. This class owns the pages and keeps the two in step.
class TabContainer : public Container {
	ORBLIT_CLASS(TabContainer, Container);

public:
	enum TabPosition {
		POSITION_TOP,
		POSITION_BOTTOM,
		POSITION_MAX,
	};

private:
	// What a scene sets on a tab before the child for it has been added.
	struct CachedTab {
		bool has_title = false;
		String title;
		Ref<Texture2D> icon;
		bool disabled = false;
		bool hidden = false;
	};

	// Grouped by the part of the container each item styles. All but the first three groups are
	// handed on to the tab bar.
	struct ThemeCache {
		// The page area.
		Ref<StyleBox> panel_style;

		// The header row.
		Ref<StyleBox> tabbar_style;
		int side_margin = 0;

		// The popup menu button.
		Ref<Texture2D> menu_icon;
		Ref<Texture2D> menu_hl_icon;

		// Tab text.
		Ref<Font> tab_font;
		int tab_font_size = 0;
		int outline_size = 0;
		Color font_outline_color;

		// Box, text color and icon color for each state of a tab.
		Ref<StyleBox> tab_selected_style;
		Color font_selected_color;
		Color icon_selected_color;
		Ref<StyleBox> tab_hovered_style;
		Color font_hovered_color;
		Color icon_hovered_color;
		Ref<StyleBox> tab_unselected_style;
		Color font_unselected_color;
		Color icon_unselected_color;
		Ref<StyleBox> tab_disabled_style;
		Color font_disabled_color;
		Color icon_disabled_color;
		Ref<StyleBox> tab_focus_style;
		Ref<StyleBox> tab_group_style;

		// Spacing inside and between tabs.
		int icon_separation = 0;
		int tab_separation = 0;
		int icon_max_width = 0;

		// Scroll buttons.
		Ref<Texture2D> increment_icon;
		Ref<Texture2D> increment_hl_icon;
		Ref<Texture2D> decrement_icon;
		Ref<Texture2D> decrement_hl_icon;

		// Where a dragged tab would land.
		Ref<Texture2D> drop_mark_icon;
		Color drop_mark_color;

		Ref<AudioStream> focus_sound;
		Ref<AudioStream> hover_sound;
		Ref<AudioStream> pressed_sound;
		Ref<AudioStream> pressed_disabled_sound;
		Ref<AudioStream> drag_started_sound;
		Ref<AudioStream> drag_ended_sound;
	} theme_cache;

	inline static StringName TAB_CONTAINER_META;
	static inline PropertyListHelper base_property_helper;
	PropertyListHelper property_helper;

	// The row above or below the pages. It holds the tab bar and the popup button.
	HBoxContainer *internal_container = nullptr;
	TabBar *tab_bar = nullptr;
	Button *popup_button = nullptr;
	mutable ObjectID popup_obj_id;

	bool tabs_visible = true;
	TabPosition tabs_position = POSITION_TOP;
	bool use_hidden_tabs_for_min_size = false;
	bool drag_to_rearrange_enabled = false;
	bool theme_changing = false;
	bool updating_visibility = false;
	// A current tab chosen before entering the stage. Below -1 means there is none.
	int setup_current_tab = -2;
	// Children on their way out, which the tab bar's signals must not see.
	Vector<Control *> children_removing;
	mutable Vector<CachedTab> pending_tabs;
	HashMap<Entity *, RID> tab_panels;

	// Shown at the left of the current tab, so two tabs can be seen together.
	ObjectID side_control_id;
	int side_gap = 0;
	int side_least = 0;
	// The share of the width the side control takes.
	float side_ratio = 0.5;
	bool dragging_side = false;

	void _create_header();
	void _create_tab_bar();

	// Pages and their tabs.
	[[nodiscard]] Control *_as_tab_control(Entity *in_child) const;
	[[nodiscard]] Vector<Control *> _get_tab_controls() const;
	[[nodiscard]] bool _is_title_property(const String &in_name, int &out_index) const;
	[[nodiscard]] bool _is_pending_tab(const Control *in_child) const { return !in_child && !is_ready(); }
	CachedTab *get_pending_tab(int in_idx_arg) const;
	void _apply_pending_tab(int in_index);
	void _add_tab_for(Control *in_page);
	void _remove_tab_of(Control *in_page);
	void _watch_page(Control *in_page);
	void _unwatch_page(Entity *in_page);
	void _refresh_tab_indices();
	void _refresh_tab_names();
	void _refresh_tab_extent();
	void _apply_queued_state();
	void _show_current_only();
	void _leave_hidden_tab(Control *in_page);
	void _update_accessibility(const RID &in_element);
	void _describe_tab_panel(const RID &in_element, Entity *in_page, int in_index);

	// Signals of the tab bar.
	void _on_tab_changed(int in_tab);
	void _on_tab_clicked(int in_tab);
	void _on_tab_hovered(int in_tab);
	void _on_tab_selected(int in_tab);
	void _on_tab_button_pressed(int in_tab);
	void _on_active_tab_rearranged(int in_tab);
	void _on_tab_visibility_changed(Control *in_child);

	Variant _get_drag_data_fw(const Point2 &in_point, Control *in_from_control);
	bool _can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from_control) const;
	void _drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from_control);
	void _drag_move_tab(int in_from_index, int in_to_index);
	void _drag_move_tab_from(TabBar *in_from_tabbar, int in_from_index, int in_to_index);

	// Popup button.
	void _create_popup_button();
	void _place_popup_button();
	void _popup_button_hovered(bool in_hover);
	void _popup_button_pressed();
	[[nodiscard]] Vector2 _get_popup_position(const Popup *in_popup) const;

	// Theme.
	void _on_theme_changed();
	void _forward_theme_styles();
	void _forward_theme_icons();
	void _forward_theme_colors();
	void _forward_theme_text();
	void _forward_theme_sounds();
	static void _register_theme_items();
	static void _register_properties();
	static void _register_tab_properties();

	// Layout, in tab_container_layout.cpp.
	[[nodiscard]] bool _is_tab_bar_owned() const;
	[[nodiscard]] int _get_header_height() const;
	[[nodiscard]] Size2 _get_header_style_margins() const;
	void _on_direction_changed();
	void _draw_backgrounds();
	void _repaint_call_deferred();
	void _repaint();
	void _repaint_internal();
	void _place_header();
	void _show_pages();
	void _fill_page_area(Control *in_page) const;
	void _update_margins();
	[[nodiscard]] bool _has_room_for_side_margin(int in_style_margins) const;
	[[nodiscard]] bool _takes_side_margin() const;
	[[nodiscard]] Size2 _get_minimum_size(bool in_use_desired_sizes) const;
	[[nodiscard]] Size2 _get_header_minimum_size(bool in_use_desired_sizes) const;
	[[nodiscard]] Size2 _get_pages_minimum_size(bool in_use_desired_sizes) const;
	[[nodiscard]] Size2 _get_tab_bar_maximum_size() const;

	// The pair of tabs shown side by side, in tab_container_layout.cpp.
	[[nodiscard]] Control *_get_side_control() const;
	void _fit_side_by_side(Control *in_current, Control *in_side) const;
	[[nodiscard]] float _get_fitted_side_ratio(float in_ratio) const;
	[[nodiscard]] bool _is_in_side_gap(const Point2 &in_pos_arg) const;

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value) { return property_helper.property_set_value(in_name_arg, in_value); }
	bool _get(const StringName &in_name_arg, Variant &out_ret) const { return property_helper.property_get_value(in_name_arg, out_ret); }
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;
	bool _property_can_revert(const StringName &in_name_arg) const { return property_helper.property_can_revert(in_name_arg); }
	bool _property_get_revert(const StringName &in_name_arg, Variant &out_property) const;

	void _maximum_size_changed();

	void _notification(int in_what);
	virtual void add_child_notify(Entity *in_child) override;
	virtual void move_child_notify(Entity *in_child) override;
	virtual void remove_child_notify(Entity *in_child) override;
	static void register_members();

public:
	[[nodiscard]] static TabContainer *get_tab_bar_container(TabBar *in_tab_bar);

	virtual bool accessibility_override_tree_hierarchy() const override { return true; }

	[[nodiscard]] HBoxContainer *get_internal_container() const { return internal_container; }
	[[nodiscard]] TabBar *get_tab_bar() const { return tab_bar; }

	// Pages.
	[[nodiscard]] int get_tab_count() const { return tab_bar->get_tab_count(); }
	[[nodiscard]] Control *get_tab_control(int in_idx_arg) const;
	[[nodiscard]] Control *get_current_tab_control() const { return get_tab_control(tab_bar->get_current_tab()); }
	[[nodiscard]] int get_tab_idx_at_point(const Point2 &in_point) const { return tab_bar->get_tab_idx_at_point(in_point); }
	[[nodiscard]] int get_tab_idx_from_control(Control *in_child) const;
	void move_tab_from_tab_container(TabContainer *in_from, int in_from_index, int in_to_index = -1);

	// Selection.
	void set_current_tab(int in_current);
	[[nodiscard]] int get_current_tab() const;
	[[nodiscard]] int get_previous_tab() const { return tab_bar->get_previous_tab(); }
	bool select_previous_available() { return tab_bar->select_previous_available(); }
	bool select_next_available() { return tab_bar->select_next_available(); }
	void set_deselect_enabled(bool in_enabled) { tab_bar->set_deselect_enabled(in_enabled); }
	[[nodiscard]] bool get_deselect_enabled() const { return tab_bar->get_deselect_enabled(); }

	// One tab.
	void set_tab_title(int in_tab, const String &in_title);
	[[nodiscard]] String get_tab_title(int in_tab) const { return tab_bar->get_tab_title(in_tab); }
	void set_tab_tooltip(int in_tab, const String &in_tooltip) { tab_bar->set_tab_tooltip(in_tab, in_tooltip); }
	[[nodiscard]] String get_tab_tooltip(int in_tab) const { return tab_bar->get_tab_tooltip(in_tab); }
	void set_tab_icon(int in_tab, const Ref<Texture2D> &in_icon);
	[[nodiscard]] Ref<Texture2D> get_tab_icon(int in_tab) const { return tab_bar->get_tab_icon(in_tab); }
	void set_tab_icon_max_width(int in_tab, int in_width_arg);
	[[nodiscard]] int get_tab_icon_max_width(int in_tab) const { return tab_bar->get_tab_icon_max_width(in_tab); }
	void set_tab_disabled(int in_tab, bool in_disabled);
	[[nodiscard]] bool is_tab_disabled(int in_tab) const { return tab_bar->is_tab_disabled(in_tab); }
	void set_tab_hidden(int in_tab, bool in_hidden);
	[[nodiscard]] bool is_tab_hidden(int in_tab) const { return tab_bar->is_tab_hidden(in_tab); }
	void set_tab_metadata(int in_tab, const Variant &in_metadata) { tab_bar->set_tab_metadata(in_tab, in_metadata); }
	[[nodiscard]] Variant get_tab_metadata(int in_tab) const { return tab_bar->get_tab_metadata(in_tab); }
	void set_tab_button_icon(int in_tab, const Ref<Texture2D> &in_icon);
	[[nodiscard]] Ref<Texture2D> get_tab_button_icon(int in_tab) const { return tab_bar->get_tab_button_icon(in_tab); }

	// Look and behavior of the tab row.
	void set_tab_alignment(TabBar::AlignmentMode in_alignment);
	[[nodiscard]] TabBar::AlignmentMode get_tab_alignment() const { return tab_bar->get_tab_alignment(); }
	void set_tab_sizing(TabBar::SizingMode in_sizing);
	[[nodiscard]] TabBar::SizingMode get_tab_sizing() const { return tab_bar->get_tab_sizing(); }
	void set_tabs_position(TabPosition in_tab_position);
	[[nodiscard]] TabPosition get_tabs_position() const { return tabs_position; }
	void set_tabs_visible(bool in_visible);
	[[nodiscard]] bool are_tabs_visible() const { return tabs_visible; }
	void set_tab_focus_mode(FocusMode in_focus_mode) { tab_bar->set_focus_mode(in_focus_mode); }
	[[nodiscard]] FocusMode get_tab_focus_mode() const { return tab_bar->get_focus_mode(); }
	void set_clip_tabs(bool in_clip_tabs) { tab_bar->set_clip_tabs(in_clip_tabs); }
	[[nodiscard]] bool get_clip_tabs() const { return tab_bar->get_clip_tabs(); }
	void set_switch_on_drag_hover(bool in_enabled) { tab_bar->set_switch_on_drag_hover(in_enabled); }
	[[nodiscard]] bool get_switch_on_drag_hover() const { return tab_bar->get_switch_on_drag_hover(); }
	void set_drag_to_rearrange_enabled(bool in_enabled) { drag_to_rearrange_enabled = in_enabled; }
	[[nodiscard]] bool get_drag_to_rearrange_enabled() const { return drag_to_rearrange_enabled; }
	void set_tabs_rearrange_group(int in_group_id) { tab_bar->set_tabs_rearrange_group(in_group_id); }
	[[nodiscard]] int get_tabs_rearrange_group() const { return tab_bar->get_tabs_rearrange_group(); }
	void set_use_hidden_tabs_for_min_size(bool in_use_hidden_tabs);
	[[nodiscard]] bool get_use_hidden_tabs_for_min_size() const { return use_hidden_tabs_for_min_size; }

	void set_popup(Entity *in_popup);
	[[nodiscard]] Popup *get_popup() const;

	// The gap between the pair is a drag line. Each side keeps at least in_least pixels while the width allows.
	void set_side_tab(int in_tab, int in_gap = 0, int in_least = 0);
	[[nodiscard]] int get_side_tab() const;
	void set_side_ratio(float in_ratio);
	[[nodiscard]] float get_side_ratio() const { return side_ratio; }

	virtual void gui_input(const Ref<InputEvent> &in_event) override;
	[[nodiscard]] virtual CursorShape get_cursor_shape(const Point2 &in_pos_arg = Point2i()) const override;

	virtual Size2 get_minimum_size() const override;
	virtual Size2 get_inner_combined_maximum_size() const override;
	virtual Size2 get_desired_size() const override;

	virtual Vector<int> get_allowed_size_flags_horizontal() const override;
	virtual Vector<int> get_allowed_size_flags_vertical() const override;

	TabContainer();
};

DECLARE_VARIANT_ENUM(TabContainer::TabPosition);
