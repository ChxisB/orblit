/**************************************************************************/
/*  accessibility_system.h                                                */

#pragma once

#include "core/object/object.h"
#include "core/variant/type_info.h"
#include "systems/display/accessibility_system_enums.h"
#include "systems/display/display_system_enums.h"

class AccessibilitySystem : public Object {
	ORBLIT_CLASS(AccessibilitySystem, Object)

public:
	typedef AccessibilitySystem *(*CreateFunction)(Error &out_error_arg);

protected:
	static inline AccessibilitySystem *singleton = nullptr;
	static inline AccessibilitySystemEnums::AccessibilityMode accessibility_mode = AccessibilitySystemEnums::AccessibilityMode::ACCESSIBILITY_AUTO;

	static void register_members();

	enum {
		MAX_SYSTEMS = 64
	};

	struct AccessibilitySystemCreate {
		const char *name;
		CreateFunction create_function;
	};

	static AccessibilitySystemCreate system_create_functions[MAX_SYSTEMS];
	static int system_create_count;

public:
	_FORCE_INLINE_ static AccessibilitySystemEnums::AccessibilityMode get_mode() { return accessibility_mode; }
	static void set_mode(AccessibilitySystemEnums::AccessibilityMode in_mode) { accessibility_mode = in_mode; }

	_FORCE_INLINE_ static AccessibilitySystem *get_singleton() { return singleton; }

	virtual bool is_supported() const { return false; }

	virtual bool window_create(DisplaySystemEnums::WindowID in_window_id, void *in_handle_arg) = 0;
	virtual void window_destroy(DisplaySystemEnums::WindowID in_window_id) = 0;
	virtual bool has_window(DisplaySystemEnums::WindowID in_window_id) = 0;

	virtual RID create_element(DisplaySystemEnums::WindowID in_window_id, AccessibilitySystemEnums::AccessibilityRole in_role) = 0;
	virtual RID create_sub_element(const RID &in_parent_rid, AccessibilitySystemEnums::AccessibilityRole in_role, int in_insert_pos = -1) = 0;
	virtual RID create_sub_text_edit_elements(const RID &in_parent_rid, const RID &in_shaped_text, float in_min_height, int in_insert_pos = -1, bool in_is_last_line = false) = 0;
	virtual bool has_element(const RID &in_id_arg) const = 0;
	virtual void free_element(const RID &in_id_arg) = 0;

	virtual void element_set_meta(const RID &in_id_arg, const Variant &in_meta) = 0;
	virtual Variant element_get_meta(const RID &in_id_arg) const = 0;

	virtual void update_if_active(const Callable &in_callable) = 0;

	virtual RID get_window_root(DisplaySystemEnums::WindowID in_window_id) const = 0;
	virtual void update_set_focus(const RID &in_id_arg) = 0;

	virtual void set_window_rect(DisplaySystemEnums::WindowID in_window_id, const Rect2 &in_rect_out, const Rect2 &in_rect_in) = 0;
	virtual void set_window_focused(DisplaySystemEnums::WindowID in_window_id, bool in_focused) = 0;
	virtual void set_window_callbacks(DisplaySystemEnums::WindowID in_window_id, const Callable &in_activate_callable, const Callable &in_deativate_callable) = 0;
	virtual void window_activation_completed(DisplaySystemEnums::WindowID in_window_id) = 0;
	virtual void window_deactivation_completed(DisplaySystemEnums::WindowID in_window_id) = 0;

	virtual void update_set_role(const RID &in_id_arg, AccessibilitySystemEnums::AccessibilityRole in_role) = 0;
	virtual void update_set_name(const RID &in_id_arg, const String &in_name_arg) = 0;
	virtual void update_set_braille_label(const RID &in_id_arg, const String &in_name_arg) = 0;
	virtual void update_set_braille_role_description(const RID &in_id_arg, const String &in_description) = 0;
	virtual void update_set_extra_info(const RID &in_id_arg, const String &in_name_extra_info) = 0;
	virtual void update_set_description(const RID &in_id_arg, const String &in_description) = 0;
	virtual void update_set_value(const RID &in_id_arg, const String &in_value) = 0;
	virtual void update_set_tooltip(const RID &in_id_arg, const String &in_tooltip) = 0;
	virtual void update_set_bounds(const RID &in_id_arg, const Rect2 &in_rect_arg) = 0;
	virtual void update_set_transform(const RID &in_id_arg, const Transform2D &in_transform) = 0;
	virtual void update_add_child(const RID &in_id_arg, const RID &in_child_id) = 0;
	virtual void update_add_related_controls(const RID &in_id_arg, const RID &in_related_id) = 0;
	virtual void update_add_related_details(const RID &in_id_arg, const RID &in_related_id) = 0;
	virtual void update_add_related_described_by(const RID &in_id_arg, const RID &in_related_id) = 0;
	virtual void update_add_related_flow_to(const RID &in_id_arg, const RID &in_related_id) = 0;
	virtual void update_add_related_labeled_by(const RID &in_id_arg, const RID &in_related_id) = 0;
	virtual void update_add_related_radio_group(const RID &in_id_arg, const RID &in_related_id) = 0;
	virtual void update_set_active_descendant(const RID &in_id_arg, const RID &in_other_id) = 0;
	virtual void update_set_next_on_line(const RID &in_id_arg, const RID &in_other_id) = 0;
	virtual void update_set_previous_on_line(const RID &in_id_arg, const RID &in_other_id) = 0;
	virtual void update_set_member_of(const RID &in_id_arg, const RID &in_group_id) = 0;
	virtual void update_set_in_page_link_target(const RID &in_id_arg, const RID &in_other_id) = 0;
	virtual void update_set_error_message(const RID &in_id_arg, const RID &in_other_id) = 0;
	virtual void update_set_live(const RID &in_id_arg, AccessibilitySystemEnums::AccessibilityLiveMode in_live) = 0;
	virtual void update_add_action(const RID &in_id_arg, AccessibilitySystemEnums::AccessibilityAction in_action_arg, const Callable &in_callable) = 0;
	virtual void update_add_custom_action(const RID &in_id_arg, int in_action_id, const String &in_action_description) = 0;
	virtual void update_set_table_row_count(const RID &in_id_arg, int in_count) = 0;
	virtual void update_set_table_column_count(const RID &in_id_arg, int in_count) = 0;
	virtual void update_set_table_row_index(const RID &in_id_arg, int in_index) = 0;
	virtual void update_set_table_column_index(const RID &in_id_arg, int in_index) = 0;
	virtual void update_set_table_cell_position(const RID &in_id_arg, int in_row_index_arg, int in_column_index) = 0;
	virtual void update_set_table_cell_span(const RID &in_id_arg, int in_row_span, int in_column_span) = 0;
	virtual void update_set_list_item_count(const RID &in_id_arg, int in_size_arg) = 0;
	virtual void update_set_list_item_index(const RID &in_id_arg, int in_index) = 0;
	virtual void update_set_list_item_level(const RID &in_id_arg, int in_level) = 0;
	virtual void update_set_list_item_selected(const RID &in_id_arg, bool in_selected) = 0;
	virtual void update_set_list_item_expanded(const RID &in_id_arg, bool in_expanded) = 0;
	virtual void update_set_popup_type(const RID &in_id_arg, AccessibilitySystemEnums::AccessibilityPopupType in_popup) = 0;
	virtual void update_set_checked(const RID &in_id_arg, bool in_checekd) = 0;
	virtual void update_set_num_value(const RID &in_id_arg, double in_position) = 0;
	virtual void update_set_num_range(const RID &in_id_arg, double in_min, double in_max) = 0;
	virtual void update_set_num_step(const RID &in_id_arg, double in_step_arg) = 0;
	virtual void update_set_num_jump(const RID &in_id_arg, double in_jump) = 0;
	virtual void update_set_scroll_x(const RID &in_id_arg, double in_position) = 0;
	virtual void update_set_scroll_x_range(const RID &in_id_arg, double in_min, double in_max) = 0;
	virtual void update_set_scroll_y(const RID &in_id_arg, double in_position) = 0;
	virtual void update_set_scroll_y_range(const RID &in_id_arg, double in_min, double in_max) = 0;
	virtual void update_set_text_decorations(const RID &in_id_arg, bool in_underline, bool in_strikethrough, bool in_overline, const Color &in_color) = 0;
	virtual void update_set_text_align(const RID &in_id_arg, HorizontalAlignment in_align) = 0;
	virtual void update_set_text_selection(const RID &in_id_arg, const RID &in_text_start_id, int in_start_char, const RID &in_text_end_id, int in_end_char) = 0;
	virtual void update_set_flag(const RID &in_id_arg, AccessibilitySystemEnums::AccessibilityFlags p_flag, bool in_value) = 0;
	virtual void update_set_classname(const RID &in_id_arg, const String &in_classname) = 0;
	virtual void update_set_placeholder(const RID &in_id_arg, const String &in_placeholder) = 0;
	virtual void update_set_language(const RID &in_id_arg, const String &in_language) = 0;
	virtual void update_set_text_orientation(const RID &in_id_arg, bool in_vertical) = 0;
	virtual void update_set_list_orientation(const RID &in_id_arg, bool in_vertical) = 0;
	virtual void update_set_shortcut(const RID &in_id_arg, const String &in_shortcut) = 0;
	virtual void update_set_url(const RID &in_id_arg, const String &in_url) = 0;
	virtual void update_set_role_description(const RID &in_id_arg, const String &in_description) = 0;
	virtual void update_set_state_description(const RID &in_id_arg, const String &in_description) = 0;
	virtual void update_set_color_value(const RID &in_id_arg, const Color &in_color) = 0;
	virtual void update_set_background_color(const RID &in_id_arg, const Color &in_color) = 0;
	virtual void update_set_foreground_color(const RID &in_id_arg, const Color &in_color) = 0;

	virtual void *native_create_node_info(DisplaySystemEnums::WindowID in_window_id, void *in_host, int in_view_id) = 0;
	virtual void *native_find_focus(DisplaySystemEnums::WindowID in_window_id, void *in_host, int in_focus_type) = 0;
	virtual bool native_perform_action(DisplaySystemEnums::WindowID in_window_id, void *in_host, int in_view_id, int in_action_arg, void *in_arguments) = 0;
	virtual bool native_on_hover(DisplaySystemEnums::WindowID in_window_id, void *in_host, int in_action_arg, float in_x_arg, float in_y_arg) = 0;

	static void register_create_function(const char *in_name_arg, CreateFunction in_function);
	static int get_create_function_count();
	static const char *get_create_function_name(int in_index);
	static AccessibilitySystem *create(int in_index, Error &out_error_arg);

	AccessibilitySystem();
	virtual ~AccessibilitySystem();
};

VARIANT_ENUM_CAST_EXT(AccessibilitySystemEnums::AccessibilityAction, AccessibilitySystem::AccessibilityAction)
VARIANT_ENUM_CAST_EXT(AccessibilitySystemEnums::AccessibilityFlags, AccessibilitySystem::AccessibilityFlags)
VARIANT_ENUM_CAST_EXT(AccessibilitySystemEnums::AccessibilityLiveMode, AccessibilitySystem::AccessibilityLiveMode)
VARIANT_ENUM_CAST_EXT(AccessibilitySystemEnums::AccessibilityPopupType, AccessibilitySystem::AccessibilityPopupType)
VARIANT_ENUM_CAST_EXT(AccessibilitySystemEnums::AccessibilityRole, AccessibilitySystem::AccessibilityRole)
VARIANT_ENUM_CAST_EXT(AccessibilitySystemEnums::AccessibilityScrollUnit, AccessibilitySystem::AccessibilityScrollUnit)
VARIANT_ENUM_CAST_EXT(AccessibilitySystemEnums::AccessibilityScrollHint, AccessibilitySystem::AccessibilityScrollHint)
