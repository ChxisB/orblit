/**************************************************************************/
/*  accessibility_system_dummy.h                                          */

#pragma once

#include "systems/display/accessibility_system.h"

class AccessibilitySystemDummy : public AccessibilitySystem {
	ORBLIT_SOFTCLASS(AccessibilitySystemDummy, AccessibilitySystem)
	friend class AccessibilitySystem;

protected:
	static AccessibilitySystem *create_func(Error &out_error_arg) {
		out_error_arg = OK;
		return heap_new(AccessibilitySystemDummy);
	}

public:
	virtual bool window_create(DisplaySystemEnums::WindowID in_window_id, void *in_handle_arg) override { return true; }
	virtual void window_destroy(DisplaySystemEnums::WindowID in_window_id) override {}
	virtual bool has_window(DisplaySystemEnums::WindowID in_window_id) override { return true; }

	virtual RID create_element(DisplaySystemEnums::WindowID in_window_id, AccessibilitySystemEnums::AccessibilityRole in_role) override { return RID(); }
	virtual RID create_sub_element(const RID &in_parent_rid, AccessibilitySystemEnums::AccessibilityRole in_role, int in_insert_pos = -1) override { return RID(); }
	virtual RID create_sub_text_edit_elements(const RID &in_parent_rid, const RID &in_shaped_text, float in_min_height, int in_insert_pos = -1, bool in_is_last_line = false) override { return RID(); }
	virtual bool has_element(const RID &in_id_arg) const override { return false; }
	virtual void free_element(const RID &in_id_arg) override {}

	virtual void element_set_meta(const RID &in_id_arg, const Variant &in_meta) override {}
	virtual Variant element_get_meta(const RID &in_id_arg) const override { return Variant(); }

	virtual void update_if_active(const Callable &in_callable) override {}

	virtual RID get_window_root(DisplaySystemEnums::WindowID in_window_id) const override { return RID(); }
	virtual void update_set_focus(const RID &in_id_arg) override {}

	virtual void set_window_rect(DisplaySystemEnums::WindowID in_window_id, const Rect2 &in_rect_out, const Rect2 &in_rect_in) override {}
	virtual void set_window_focused(DisplaySystemEnums::WindowID in_window_id, bool in_focused) override {}
	virtual void set_window_callbacks(DisplaySystemEnums::WindowID in_window_id, const Callable &in_activate_callable, const Callable &in_deativate_callable) override {}
	virtual void window_activation_completed(DisplaySystemEnums::WindowID in_window_id) override {}
	virtual void window_deactivation_completed(DisplaySystemEnums::WindowID in_window_id) override {}

	virtual void update_set_role(const RID &in_id_arg, AccessibilitySystemEnums::AccessibilityRole in_role) override {}
	virtual void update_set_name(const RID &in_id_arg, const String &in_name_arg) override {}
	virtual void update_set_braille_label(const RID &in_id_arg, const String &in_name_arg) override {}
	virtual void update_set_braille_role_description(const RID &in_id_arg, const String &in_description) override {}
	virtual void update_set_extra_info(const RID &in_id_arg, const String &in_name_extra_info) override {}
	virtual void update_set_description(const RID &in_id_arg, const String &in_description) override {}
	virtual void update_set_value(const RID &in_id_arg, const String &in_value) override {}
	virtual void update_set_tooltip(const RID &in_id_arg, const String &in_tooltip) override {}
	virtual void update_set_bounds(const RID &in_id_arg, const Rect2 &in_rect_arg) override {}
	virtual void update_set_transform(const RID &in_id_arg, const Transform2D &in_transform) override {}
	virtual void update_add_child(const RID &in_id_arg, const RID &in_child_id) override {}
	virtual void update_add_related_controls(const RID &in_id_arg, const RID &in_related_id) override {}
	virtual void update_add_related_details(const RID &in_id_arg, const RID &in_related_id) override {}
	virtual void update_add_related_described_by(const RID &in_id_arg, const RID &in_related_id) override {}
	virtual void update_add_related_flow_to(const RID &in_id_arg, const RID &in_related_id) override {}
	virtual void update_add_related_labeled_by(const RID &in_id_arg, const RID &in_related_id) override {}
	virtual void update_add_related_radio_group(const RID &in_id_arg, const RID &in_related_id) override {}
	virtual void update_set_active_descendant(const RID &in_id_arg, const RID &in_other_id) override {}
	virtual void update_set_next_on_line(const RID &in_id_arg, const RID &in_other_id) override {}
	virtual void update_set_previous_on_line(const RID &in_id_arg, const RID &in_other_id) override {}
	virtual void update_set_member_of(const RID &in_id_arg, const RID &in_group_id) override {}
	virtual void update_set_in_page_link_target(const RID &in_id_arg, const RID &in_other_id) override {}
	virtual void update_set_error_message(const RID &in_id_arg, const RID &in_other_id) override {}
	virtual void update_set_live(const RID &in_id_arg, AccessibilitySystemEnums::AccessibilityLiveMode in_live) override {}
	virtual void update_add_action(const RID &in_id_arg, AccessibilitySystemEnums::AccessibilityAction in_action_arg, const Callable &in_callable) override {}
	virtual void update_add_custom_action(const RID &in_id_arg, int in_action_id, const String &in_action_description) override {}
	virtual void update_set_table_row_count(const RID &in_id_arg, int in_count) override {}
	virtual void update_set_table_column_count(const RID &in_id_arg, int in_count) override {}
	virtual void update_set_table_row_index(const RID &in_id_arg, int in_index) override {}
	virtual void update_set_table_column_index(const RID &in_id_arg, int in_index) override {}
	virtual void update_set_table_cell_position(const RID &in_id_arg, int in_row_index_arg, int in_column_index) override {}
	virtual void update_set_table_cell_span(const RID &in_id_arg, int in_row_span, int in_column_span) override {}
	virtual void update_set_list_item_count(const RID &in_id_arg, int in_size_arg) override {}
	virtual void update_set_list_item_index(const RID &in_id_arg, int in_index) override {}
	virtual void update_set_list_item_level(const RID &in_id_arg, int in_level) override {}
	virtual void update_set_list_item_selected(const RID &in_id_arg, bool in_selected) override {}
	virtual void update_set_list_item_expanded(const RID &in_id_arg, bool in_expanded) override {}
	virtual void update_set_popup_type(const RID &in_id_arg, AccessibilitySystemEnums::AccessibilityPopupType in_popup) override {}
	virtual void update_set_checked(const RID &in_id_arg, bool in_checekd) override {}
	virtual void update_set_num_value(const RID &in_id_arg, double in_position) override {}
	virtual void update_set_num_range(const RID &in_id_arg, double in_min, double in_max) override {}
	virtual void update_set_num_step(const RID &in_id_arg, double in_step_arg) override {}
	virtual void update_set_num_jump(const RID &in_id_arg, double in_jump) override {}
	virtual void update_set_scroll_x(const RID &in_id_arg, double in_position) override {}
	virtual void update_set_scroll_x_range(const RID &in_id_arg, double in_min, double in_max) override {}
	virtual void update_set_scroll_y(const RID &in_id_arg, double in_position) override {}
	virtual void update_set_scroll_y_range(const RID &in_id_arg, double in_min, double in_max) override {}
	virtual void update_set_text_decorations(const RID &in_id_arg, bool in_underline, bool in_strikethrough, bool in_overline, const Color &in_color) override {}
	virtual void update_set_text_align(const RID &in_id_arg, HorizontalAlignment in_align) override {}
	virtual void update_set_text_selection(const RID &in_id_arg, const RID &in_text_start_id, int in_start_char, const RID &in_text_end_id, int in_end_char) override {}
	virtual void update_set_flag(const RID &in_id_arg, AccessibilitySystemEnums::AccessibilityFlags p_flag, bool in_value) override {}
	virtual void update_set_classname(const RID &in_id_arg, const String &in_classname) override {}
	virtual void update_set_placeholder(const RID &in_id_arg, const String &in_placeholder) override {}
	virtual void update_set_language(const RID &in_id_arg, const String &in_language) override {}
	virtual void update_set_text_orientation(const RID &in_id_arg, bool in_vertical) override {}
	virtual void update_set_list_orientation(const RID &in_id_arg, bool in_vertical) override {}
	virtual void update_set_shortcut(const RID &in_id_arg, const String &in_shortcut) override {}
	virtual void update_set_url(const RID &in_id_arg, const String &in_url) override {}
	virtual void update_set_role_description(const RID &in_id_arg, const String &in_description) override {}
	virtual void update_set_state_description(const RID &in_id_arg, const String &in_description) override {}
	virtual void update_set_color_value(const RID &in_id_arg, const Color &in_color) override {}
	virtual void update_set_background_color(const RID &in_id_arg, const Color &in_color) override {}
	virtual void update_set_foreground_color(const RID &in_id_arg, const Color &in_color) override {}

	virtual void *native_create_node_info(DisplaySystemEnums::WindowID in_window_id, void *in_host, int in_view_id) override { return nullptr; }
	virtual void *native_find_focus(DisplaySystemEnums::WindowID in_window_id, void *in_host, int in_focus_type) override { return nullptr; }
	virtual bool native_perform_action(DisplaySystemEnums::WindowID in_window_id, void *in_host, int in_view_id, int in_action_arg, void *in_arguments) override { return false; }
	virtual bool native_on_hover(DisplaySystemEnums::WindowID in_window_id, void *in_host, int in_action_arg, float in_x_arg, float in_y_arg) override { return false; }

	AccessibilitySystemDummy() {}
	virtual ~AccessibilitySystemDummy() {}
};
