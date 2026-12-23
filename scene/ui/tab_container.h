/**************************************************************************/
/*  tab_container.h                                                       */

#pragma once

#include "scene/property_list_helper.h"
#include "scene/ui/container.h"
#include "scene/ui/tab_bar.h"

class Button;
class HBoxContainer;
class Popup;

class TabContainer : public Container {
	ORBLIT_CLASS(TabContainer, Container);

public:
	enum TabPosition {
		POSITION_TOP,
		POSITION_BOTTOM,
		POSITION_MAX,
	};

private:
	inline static StringName TAB_CONTAINER_META;

	HBoxContainer *internal_container = nullptr;
	TabBar *tab_bar = nullptr;
	Button *popup_button = nullptr;

	bool tabs_visible = true;
	TabPosition tabs_position = POSITION_TOP;
	mutable ObjectID popup_obj_id;
	bool use_hidden_tabs_for_min_size = false;
	bool theme_changing = false;
	Vector<Control *> children_removing;
	bool drag_to_rearrange_enabled = false;
	// Set the default setup current tab to be an invalid index.
	int setup_current_tab = -2;
	bool updating_visibility = false;
	// Shown at the left of the current tab, so two tabs can be seen together.
	ObjectID side_control_id;
	int side_gap = 0;
	int side_least = 0;
	// The share of the width the side control takes.
	float side_ratio = 0.5;
	bool dragging_side = false;

	struct ThemeCache {
		int side_margin = 0;

		Ref<StyleBox> panel_style;
		Ref<StyleBox> tabbar_style;

		Ref<Texture2D> menu_icon;
		Ref<Texture2D> menu_hl_icon;

		// TabBar overrides.
		int icon_separation = 0;
		int tab_separation = 0;
		int icon_max_width = 0;
		int outline_size = 0;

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

		Color font_selected_color;
		Color font_hovered_color;
		Color font_unselected_color;
		Color font_disabled_color;
		Color font_outline_color;

		Color icon_selected_color;
		Color icon_hovered_color;
		Color icon_unselected_color;
		Color icon_disabled_color;

		Ref<AudioStream> focus_sound;
		Ref<AudioStream> hover_sound;
		Ref<AudioStream> pressed_sound;
		Ref<AudioStream> pressed_disabled_sound;
		Ref<AudioStream> drag_started_sound;
		Ref<AudioStream> drag_ended_sound;

		Ref<Font> tab_font;
		int tab_font_size;
	} theme_cache;
	struct CachedTab {
		bool has_title = false;
		String title;
		Ref<Texture2D> icon;
		bool disabled = false;
		bool hidden = false;
	};

	static inline PropertyListHelper base_property_helper;
	PropertyListHelper property_helper;

	mutable Vector<CachedTab> pending_tabs;
	CachedTab *get_pending_tab(int in_idx_arg) const;

	HashMap<Entity *, RID> tab_panels;

	bool _is_tab_bar_owned() const;
	int _get_internal_container_height() const;
	Control *_as_tab_control(Entity *in_child) const;
	Vector<Control *> _get_tab_controls() const;
	Control *_get_side_control() const;
	void _fit_side_by_side(Control *in_current, Control *in_side) const;
	float _get_fitted_side_ratio(float in_ratio) const;
	bool _is_in_side_gap(const Point2 &in_pos_arg) const;
	void _on_theme_changed();
	void _repaint_call_deferred();
	void _repaint();
	void _repaint_internal();
	void _refresh_tab_indices();
	void _refresh_tab_names();
	void _update_margins();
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

	void _popup_button_hovered(bool in_hover);
	void _popup_button_pressed();

	Size2 _get_minimum_size(bool in_use_desired_sizes) const;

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
	static TabContainer *get_tab_bar_container(TabBar *in_tab_bar);

	virtual bool accessibility_override_tree_hierarchy() const override { return true; }

	HBoxContainer *get_internal_container() const { return internal_container; }
	TabBar *get_tab_bar() const;

	int get_tab_idx_at_point(const Point2 &in_point) const;
	int get_tab_idx_from_control(Control *in_child) const;

	void set_tab_alignment(TabBar::AlignmentMode in_alignment);
	TabBar::AlignmentMode get_tab_alignment() const;

	void set_tab_sizing(TabBar::SizingMode in_sizing);
	TabBar::SizingMode get_tab_sizing() const;

	void set_tabs_position(TabPosition in_tab_position);
	TabPosition get_tabs_position() const;

	void set_tab_focus_mode(FocusMode in_focus_mode);
	FocusMode get_tab_focus_mode() const;

	void set_clip_tabs(bool in_clip_tabs);
	bool get_clip_tabs() const;

	void set_tabs_visible(bool in_visible);
	bool are_tabs_visible() const;

	void set_tab_title(int in_tab, const String &in_title);
	String get_tab_title(int in_tab) const;

	void set_tab_tooltip(int in_tab, const String &in_tooltip);
	String get_tab_tooltip(int in_tab) const;

	void set_tab_icon(int in_tab, const Ref<Texture2D> &in_icon);
	Ref<Texture2D> get_tab_icon(int in_tab) const;

	void set_tab_icon_max_width(int in_tab, int in_width_arg);
	int get_tab_icon_max_width(int in_tab) const;

	void set_tab_disabled(int in_tab, bool in_disabled);
	bool is_tab_disabled(int in_tab) const;

	void set_tab_hidden(int in_tab, bool in_hidden);
	bool is_tab_hidden(int in_tab) const;

	void set_tab_metadata(int in_tab, const Variant &in_metadata);
	Variant get_tab_metadata(int in_tab) const;

	void set_tab_button_icon(int in_tab, const Ref<Texture2D> &in_icon);
	Ref<Texture2D> get_tab_button_icon(int in_tab) const;

	int get_tab_count() const;
	void set_current_tab(int in_current);
	int get_current_tab() const;
	int get_previous_tab() const;

	bool select_previous_available();
	bool select_next_available();

	void set_deselect_enabled(bool in_enabled);
	bool get_deselect_enabled() const;

	Control *get_tab_control(int in_idx_arg) const;
	Control *get_current_tab_control() const;

	// The gap between the pair is a drag line. Each side keeps at least in_least pixels while the width allows.
	void set_side_tab(int in_tab, int in_gap = 0, int in_least = 0);
	int get_side_tab() const;
	void set_side_ratio(float in_ratio);
	float get_side_ratio() const;

	virtual void gui_input(const Ref<InputEvent> &in_event) override;
	virtual CursorShape get_cursor_shape(const Point2 &in_pos_arg = Point2i()) const override;

	virtual Size2 get_minimum_size() const override;
	virtual Size2 get_inner_combined_maximum_size() const override;
	virtual Size2 get_desired_size() const override;

	void set_popup(Entity *in_popup);
	Popup *get_popup() const;

	void move_tab_from_tab_container(TabContainer *in_from, int in_from_index, int in_to_index = -1);

	void set_switch_on_drag_hover(bool in_enabled);
	bool get_switch_on_drag_hover() const;
	void set_drag_to_rearrange_enabled(bool in_enabled);
	bool get_drag_to_rearrange_enabled() const;
	void set_tabs_rearrange_group(int in_group_id);
	int get_tabs_rearrange_group() const;
	void set_use_hidden_tabs_for_min_size(bool in_use_hidden_tabs);
	bool get_use_hidden_tabs_for_min_size() const;

	virtual Vector<int> get_allowed_size_flags_horizontal() const override;
	virtual Vector<int> get_allowed_size_flags_vertical() const override;

	TabContainer();
};

DECLARE_VARIANT_ENUM(TabContainer::TabPosition);
