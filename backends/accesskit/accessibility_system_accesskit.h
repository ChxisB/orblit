/**************************************************************************/
/*  accessibility_system_accesskit.h                                      */

#pragma once

#ifdef ACCESSKIT_ENABLED

#include "core/containers/rid_owner.h"
#include "systems/display/accessibility_system.h"

#include <accesskit.h>

class AccessibilitySystemAccessKit : public AccessibilitySystem {
	ORBLIT_SOFTCLASS(AccessibilitySystemAccessKit, AccessibilitySystem);

	static AccessibilitySystem *create_func(Error &out_error_arg);

	struct AccessibilityElement {
		HashMap<accesskit_action, Callable> actions;

		DisplaySystemEnums::WindowID window_id = DisplaySystemEnums::INVALID_WINDOW_ID;
		RID parent;
		LocalVector<RID> children;
		Vector3i run;
		Variant meta;
		String name;
		String name_extra_info;
		Variant value;
		int64_t flags = 0;

		accesskit_role role = ACCESSKIT_ROLE_UNKNOWN;
		accesskit_node *node = nullptr;
	};
	mutable RID_PtrOwner<AccessibilityElement> rid_owner{ 65536, 1048576 };

	struct WindowData {
		// Adapter.
#ifdef WINDOWS_ENABLED
		accesskit_windows_subclassing_adapter *adapter = nullptr;
#endif
#ifdef MACOS_ENABLED
		accesskit_macos_subclassing_adapter *adapter = nullptr;
#endif
#ifdef LINUXBSD_ENABLED
		accesskit_unix_adapter *adapter = nullptr;
#endif
#ifdef ANDROID_ENABLED
		accesskit_android_adapter *adapter = nullptr;
		jobject host = nullptr;
#endif
#ifdef APPLE_EMBEDDED_ENABLED
		accesskit_ios_subclassing_adapter *adapter = nullptr;
#endif

		RID root_id;
		bool initial_update_completed = false;
		HashSet<RID> update;
		Callable activate;
		Callable deactivate;
		bool activated = false;
	};

	RID focus;

	HashMap<DisplaySystemEnums::WindowID, WindowData> windows;

	HashMap<AccessibilitySystemEnums::AccessibilityRole, accesskit_role> role_map;
	HashMap<AccessibilitySystemEnums::AccessibilityAction, accesskit_action> action_map;

	_FORCE_INLINE_ accesskit_role _accessibility_role(AccessibilitySystemEnums::AccessibilityRole in_role) const;
	_FORCE_INLINE_ accesskit_action _accessibility_action(AccessibilitySystemEnums::AccessibilityAction in_action_arg) const;

	void _free_recursive(WindowData *in_wd, const RID &in_id_arg);
	_FORCE_INLINE_ void _ensure_node(const RID &in_id_arg, AccessibilityElement *in_ae);

	static void _accessibility_action_callback(struct accesskit_action_request *in_request, void *in_user_data);
	static accesskit_tree_update *_accessibility_initial_tree_update_callback(void *in_user_data);
	static void _accessibility_deactivation_callback(void *in_user_data);
	static accesskit_tree_update *_accessibility_build_tree_update(void *in_user_data);

	bool in_accessibility_update = false;
	Callable update_cb;

public:
	bool is_supported() const override { return true; }

	bool window_create(DisplaySystemEnums::WindowID in_window_id, void *in_handle_arg) override;
	void window_destroy(DisplaySystemEnums::WindowID in_window_id) override;
	bool has_window(DisplaySystemEnums::WindowID in_window_id) override;

	RID create_element(DisplaySystemEnums::WindowID in_window_id, AccessibilitySystemEnums::AccessibilityRole in_role) override;
	RID create_sub_element(const RID &in_parent_rid, AccessibilitySystemEnums::AccessibilityRole in_role, int in_insert_pos = -1) override;
	virtual RID create_sub_text_edit_elements(const RID &in_parent_rid, const RID &in_shaped_text, float in_min_height, int in_insert_pos = -1, bool in_is_last_line = false) override;
	bool has_element(const RID &in_id_arg) const override;
	void free_element(const RID &in_id_arg) override;

	void element_set_meta(const RID &in_id_arg, const Variant &in_meta) override;
	Variant element_get_meta(const RID &in_id_arg) const override;

	void update_if_active(const Callable &in_callable) override;

	void update_set_focus(const RID &in_id_arg) override;
	RID get_window_root(DisplaySystemEnums::WindowID in_window_id) const override;

	void set_window_rect(DisplaySystemEnums::WindowID in_window_id, const Rect2 &in_rect_out, const Rect2 &in_rect_in) override;
	void set_window_focused(DisplaySystemEnums::WindowID in_window_id, bool in_focused) override;
	void set_window_callbacks(DisplaySystemEnums::WindowID in_window_id, const Callable &in_activate_callable, const Callable &in_deativate_callable) override;
	void window_activation_completed(DisplaySystemEnums::WindowID in_window_id) override;
	void window_deactivation_completed(DisplaySystemEnums::WindowID in_window_id) override;

	void update_set_role(const RID &in_id_arg, AccessibilitySystemEnums::AccessibilityRole in_role) override;
	void update_set_name(const RID &in_id_arg, const String &in_name_arg) override;
	void update_set_braille_label(const RID &in_id_arg, const String &in_name_arg) override;
	void update_set_braille_role_description(const RID &in_id_arg, const String &in_description) override;
	void update_set_extra_info(const RID &in_id_arg, const String &in_name_extra_info) override;
	void update_set_description(const RID &in_id_arg, const String &in_description) override;
	void update_set_value(const RID &in_id_arg, const String &in_value) override;
	void update_set_tooltip(const RID &in_id_arg, const String &in_tooltip) override;
	void update_set_bounds(const RID &in_id_arg, const Rect2 &in_rect_arg) override;
	void update_set_transform(const RID &in_id_arg, const Transform2D &in_transform) override;
	void update_add_child(const RID &in_id_arg, const RID &in_child_id) override;
	void update_add_related_controls(const RID &in_id_arg, const RID &in_related_id) override;
	void update_add_related_details(const RID &in_id_arg, const RID &in_related_id) override;
	void update_add_related_described_by(const RID &in_id_arg, const RID &in_related_id) override;
	void update_add_related_flow_to(const RID &in_id_arg, const RID &in_related_id) override;
	void update_add_related_labeled_by(const RID &in_id_arg, const RID &in_related_id) override;
	void update_add_related_radio_group(const RID &in_id_arg, const RID &in_related_id) override;
	void update_set_active_descendant(const RID &in_id_arg, const RID &in_other_id) override;
	void update_set_next_on_line(const RID &in_id_arg, const RID &in_other_id) override;
	void update_set_previous_on_line(const RID &in_id_arg, const RID &in_other_id) override;
	void update_set_member_of(const RID &in_id_arg, const RID &in_group_id) override;
	void update_set_in_page_link_target(const RID &in_id_arg, const RID &in_other_id) override;
	void update_set_error_message(const RID &in_id_arg, const RID &in_other_id) override;
	void update_set_live(const RID &in_id_arg, AccessibilitySystemEnums::AccessibilityLiveMode in_live) override;
	void update_add_action(const RID &in_id_arg, AccessibilitySystemEnums::AccessibilityAction in_action_arg, const Callable &in_callable) override;
	void update_add_custom_action(const RID &in_id_arg, int in_action_id, const String &in_action_description) override;
	void update_set_table_row_count(const RID &in_id_arg, int in_count) override;
	void update_set_table_column_count(const RID &in_id_arg, int in_count) override;
	void update_set_table_row_index(const RID &in_id_arg, int in_index) override;
	void update_set_table_column_index(const RID &in_id_arg, int in_index) override;
	void update_set_table_cell_position(const RID &in_id_arg, int in_row_index_arg, int in_column_index) override;
	void update_set_table_cell_span(const RID &in_id_arg, int in_row_span, int in_column_span) override;
	void update_set_list_item_count(const RID &in_id_arg, int in_size_arg) override;
	void update_set_list_item_index(const RID &in_id_arg, int in_index) override;
	void update_set_list_item_level(const RID &in_id_arg, int in_level) override;
	void update_set_list_item_selected(const RID &in_id_arg, bool in_selected) override;
	void update_set_list_item_expanded(const RID &in_id_arg, bool in_expanded) override;
	void update_set_popup_type(const RID &in_id_arg, AccessibilitySystemEnums::AccessibilityPopupType in_popup) override;
	void update_set_checked(const RID &in_id_arg, bool in_checekd) override;
	void update_set_num_value(const RID &in_id_arg, double in_position) override;
	void update_set_num_range(const RID &in_id_arg, double in_min, double in_max) override;
	void update_set_num_step(const RID &in_id_arg, double in_step_arg) override;
	void update_set_num_jump(const RID &in_id_arg, double in_jump) override;
	void update_set_scroll_x(const RID &in_id_arg, double in_position) override;
	void update_set_scroll_x_range(const RID &in_id_arg, double in_min, double in_max) override;
	void update_set_scroll_y(const RID &in_id_arg, double in_position) override;
	void update_set_scroll_y_range(const RID &in_id_arg, double in_min, double in_max) override;
	void update_set_text_decorations(const RID &in_id_arg, bool in_underline, bool in_strikethrough, bool in_overline, const Color &in_color) override;
	void update_set_text_align(const RID &in_id_arg, HorizontalAlignment in_align) override;
	void update_set_text_selection(const RID &in_id_arg, const RID &in_text_start_id, int in_start_char, const RID &in_text_end_id, int in_end_char) override;
	void update_set_flag(const RID &in_id_arg, AccessibilitySystemEnums::AccessibilityFlags p_flag, bool in_value) override;
	void update_set_classname(const RID &in_id_arg, const String &in_classname) override;
	void update_set_placeholder(const RID &in_id_arg, const String &in_placeholder) override;
	void update_set_language(const RID &in_id_arg, const String &in_language) override;
	void update_set_text_orientation(const RID &in_id_arg, bool in_vertical) override;
	void update_set_list_orientation(const RID &in_id_arg, bool in_vertical) override;
	void update_set_shortcut(const RID &in_id_arg, const String &in_shortcut) override;
	void update_set_url(const RID &in_id_arg, const String &in_url) override;
	void update_set_role_description(const RID &in_id_arg, const String &in_description) override;
	void update_set_state_description(const RID &in_id_arg, const String &in_description) override;
	void update_set_color_value(const RID &in_id_arg, const Color &in_color) override;
	void update_set_background_color(const RID &in_id_arg, const Color &in_color) override;
	void update_set_foreground_color(const RID &in_id_arg, const Color &in_color) override;

	void *native_create_node_info(DisplaySystemEnums::WindowID in_window_id, void *in_host, int in_view_id) override;
	void *native_find_focus(DisplaySystemEnums::WindowID in_window_id, void *in_host, int in_focus_type) override;
	bool native_perform_action(DisplaySystemEnums::WindowID in_window_id, void *in_host, int in_view_id, int in_action_arg, void *in_arguments) override;
	bool native_on_hover(DisplaySystemEnums::WindowID in_window_id, void *in_host, int in_action_arg, float in_x_arg, float in_y_arg) override;

	static void register_create_func();

	AccessibilitySystemAccessKit();
	~AccessibilitySystemAccessKit();
};

#endif // ACCESSKIT_ENABLED
