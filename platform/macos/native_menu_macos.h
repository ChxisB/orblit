/**************************************************************************/
/*  native_menu_macos.h                                                   */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/rid_owner.h"
#include "systems/display/native_menu.h"

#import <AppKit/AppKit.h>
#import <ApplicationServices/ApplicationServices.h>

class NativeMenuMacOS : public NativeMenu {
	ORBLIT_CLASS(NativeMenuMacOS, NativeMenu)

	struct MenuData {
		NSMenu *menu = nullptr;

		Callable open_cb;
		Callable close_cb;
		bool is_open = false;
		bool is_system = false;
	};

	mutable RID_PtrOwner<MenuData> menus;
	HashMap<NSMenu *, RID> menu_lookup;

	NSMenu *main_menu_ns = nullptr;
	NSMenu *application_menu_ns = nullptr;
	NSMenu *window_menu_ns = nullptr;
	NSMenu *help_menu_ns = nullptr;
	NSMenu *dock_menu_ns = nullptr;

	RID main_menu;
	RID application_menu;
	RID window_menu;
	RID help_menu;
	RID dock_menu;

	void _update_align(MenuData *in_md);

	int _get_system_menu_start(const NSMenu *in_menu) const;
	int _get_system_menu_count(const NSMenu *in_menu) const;
	bool _is_menu_opened(NSMenu *in_menu) const;
	NSMenuItem *_menu_add_item(NSMenu *in_menu, const String &in_label, Key in_accel, int in_index, int *out_out);

public:
	void _register_system_menus(NSMenu *in_main_menu, NSMenu *in_application_menu, NSMenu *in_window_menu, NSMenu *in_help_menu, NSMenu *in_dock_menu);
	NSMenu *_get_dock_menu();

	void _menu_need_update(NSMenu *in_menu);
	void _menu_open(NSMenu *in_menu);
	void _menu_close(NSMenu *in_menu);
	void _menu_close_cb(const RID &in_rid);

	virtual bool has_feature(Feature in_feature) const override;

	virtual bool has_system_menu(SystemMenus in_menu_id) const override;
	virtual RID get_system_menu(SystemMenus in_menu_id) const override;

	virtual RID create_menu() override;
	virtual bool has_menu(const RID &in_rid) const override;
	virtual void free_menu(const RID &in_rid) override;

	NSMenu *get_native_menu_handle(const RID &in_rid);

	virtual String get_system_menu_text(SystemMenus in_menu_id) const override;
	virtual void set_system_menu_text(SystemMenus in_menu_id, const String &in_name_arg) override;

	virtual Size2 get_size(const RID &in_rid) const override;
	virtual void popup(const RID &in_rid, const Vector2i &in_position) override;

	virtual void set_interface_direction(const RID &in_rid, bool in_is_rtl) override;
	virtual void set_popup_open_callback(const RID &in_rid, const Callable &in_callback) override;
	virtual Callable get_popup_open_callback(const RID &in_rid) const override;
	virtual void set_popup_close_callback(const RID &in_rid, const Callable &in_callback) override;
	virtual Callable get_popup_close_callback(const RID &in_rid) const override;
	virtual void set_minimum_width(const RID &in_rid, float in_width_arg) override;
	virtual float get_minimum_width(const RID &in_rid) const override;

	virtual bool is_opened(const RID &in_rid) const override;

	virtual int add_submenu_item(const RID &in_rid, const String &in_label, const RID &in_submenu_rid, const Variant &in_tag = Variant(), int in_index = -1) override;
	virtual int add_item(const RID &in_rid, const String &in_label, const Callable &in_callback = Callable(), const Callable &in_key_callback = Callable(), const Variant &in_tag = Variant(), Key in_accel = Key::NONE, int in_index = -1) override;
	virtual int add_check_item(const RID &in_rid, const String &in_label, const Callable &in_callback = Callable(), const Callable &in_key_callback = Callable(), const Variant &in_tag = Variant(), Key in_accel = Key::NONE, int in_index = -1) override;
	virtual int add_icon_item(const RID &in_rid, const Ref<Texture2D> &in_icon, const String &in_label, const Callable &in_callback = Callable(), const Callable &in_key_callback = Callable(), const Variant &in_tag = Variant(), Key in_accel = Key::NONE, int in_index = -1) override;
	virtual int add_icon_check_item(const RID &in_rid, const Ref<Texture2D> &in_icon, const String &in_label, const Callable &in_callback = Callable(), const Callable &in_key_callback = Callable(), const Variant &in_tag = Variant(), Key in_accel = Key::NONE, int in_index = -1) override;
	virtual int add_radio_check_item(const RID &in_rid, const String &in_label, const Callable &in_callback = Callable(), const Callable &in_key_callback = Callable(), const Variant &in_tag = Variant(), Key in_accel = Key::NONE, int in_index = -1) override;
	virtual int add_icon_radio_check_item(const RID &in_rid, const Ref<Texture2D> &in_icon, const String &in_label, const Callable &in_callback = Callable(), const Callable &in_key_callback = Callable(), const Variant &in_tag = Variant(), Key in_accel = Key::NONE, int in_index = -1) override;
	virtual int add_multistate_item(const RID &in_rid, const String &in_label, int in_max_states, int in_default_state, const Callable &in_callback = Callable(), const Callable &in_key_callback = Callable(), const Variant &in_tag = Variant(), Key in_accel = Key::NONE, int in_index = -1) override;
	virtual int add_separator(const RID &in_rid, int in_index = -1) override;

	virtual int find_item_index_with_text(const RID &in_rid, const String &in_text) const override;
	virtual int find_item_index_with_tag(const RID &in_rid, const Variant &in_tag) const override;

	virtual bool is_item_checked(const RID &in_rid, int in_idx_arg) const override;
	virtual bool is_item_indeterminate(const RID &in_rid, int in_idx_arg) const override;
	virtual bool is_item_checkable(const RID &in_rid, int in_idx_arg) const override;
	virtual bool is_item_radio_checkable(const RID &in_rid, int in_idx_arg) const override;
	virtual Callable get_item_callback(const RID &in_rid, int in_idx_arg) const override;
	virtual Callable get_item_key_callback(const RID &in_rid, int in_idx_arg) const override;
	virtual Variant get_item_tag(const RID &in_rid, int in_idx_arg) const override;
	virtual String get_item_text(const RID &in_rid, int in_idx_arg) const override;
	virtual RID get_item_submenu(const RID &in_rid, int in_idx_arg) const override;
	virtual Key get_item_accelerator(const RID &in_rid, int in_idx_arg) const override;
	virtual bool is_item_disabled(const RID &in_rid, int in_idx_arg) const override;
	virtual bool is_item_hidden(const RID &in_rid, int in_idx_arg) const override;
	virtual String get_item_tooltip(const RID &in_rid, int in_idx_arg) const override;
	virtual int get_item_state(const RID &in_rid, int in_idx_arg) const override;
	virtual int get_item_max_states(const RID &in_rid, int in_idx_arg) const override;
	virtual Ref<Texture2D> get_item_icon(const RID &in_rid, int in_idx_arg) const override;
	virtual int get_item_indentation_level(const RID &in_rid, int in_idx_arg) const override;

	virtual void set_item_checked(const RID &in_rid, int in_idx_arg, bool in_checked) override;
	virtual void set_item_indeterminate(const RID &in_rid, int in_idx_arg, bool in_cindeterminate) override;
	virtual void set_item_checkable(const RID &in_rid, int in_idx_arg, bool in_checkable) override;
	virtual void set_item_radio_checkable(const RID &in_rid, int in_idx_arg, bool in_checkable) override;
	virtual void set_item_callback(const RID &in_rid, int in_idx_arg, const Callable &in_callback) override;
	virtual void set_item_key_callback(const RID &in_rid, int in_idx_arg, const Callable &in_key_callback) override;
	virtual void set_item_hover_callbacks(const RID &in_rid, int in_idx_arg, const Callable &in_callback) override;
	virtual void set_item_tag(const RID &in_rid, int in_idx_arg, const Variant &in_tag) override;
	virtual void set_item_text(const RID &in_rid, int in_idx_arg, const String &in_text) override;
	virtual void set_item_submenu(const RID &in_rid, int in_idx_arg, const RID &in_submenu_rid) override;
	virtual void set_item_accelerator(const RID &in_rid, int in_idx_arg, Key in_keycode) override;
	virtual void set_item_disabled(const RID &in_rid, int in_idx_arg, bool in_disabled) override;
	virtual void set_item_hidden(const RID &in_rid, int in_idx_arg, bool in_hidden) override;
	virtual void set_item_tooltip(const RID &in_rid, int in_idx_arg, const String &in_tooltip) override;
	virtual void set_item_state(const RID &in_rid, int in_idx_arg, int in_state_arg) override;
	virtual void set_item_max_states(const RID &in_rid, int in_idx_arg, int in_max_states) override;
	virtual void set_item_icon(const RID &in_rid, int in_idx_arg, const Ref<Texture2D> &in_icon) override;
	virtual void set_item_indentation_level(const RID &in_rid, int in_idx_arg, int in_level) override;
	virtual int set_item_index(const RID &in_rid, int in_idx_arg, int in_target_idx) override;

	virtual int get_item_count(const RID &in_rid) const override;
	virtual bool is_system_menu(const RID &in_rid) const override;

	virtual void remove_item(const RID &in_rid, int in_idx_arg) override;
	virtual void clear(const RID &in_rid) override;

	NativeMenuMacOS();
	~NativeMenuMacOS();
};
