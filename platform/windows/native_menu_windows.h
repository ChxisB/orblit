/**************************************************************************/
/*  native_menu_windows.h                                                 */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/rid_owner.h"
#include "core/io/image.h"
#include "systems/display/native_menu.h"

#include <windows.h>

class NativeMenuWindows : public NativeMenu {
	ORBLIT_CLASS(NativeMenuWindows, NativeMenu)

	enum GlobalMenuCheckType {
		CHECKABLE_TYPE_NONE,
		CHECKABLE_TYPE_CHECK_BOX,
		CHECKABLE_TYPE_RADIO_BUTTON,
	};

	struct MenuItemData {
		Callable callback;
		Variant meta;
		GlobalMenuCheckType checkable_type;
		bool checked = false;
		int max_states = 0;
		int state = 0;
		Ref<Image> img;
		HBITMAP bmp = nullptr;
	};

	struct MenuData {
		HMENU menu = nullptr;

		Callable close_cb;
		bool is_rtl = false;
	};

	mutable RID_PtrOwner<MenuData> menus;
	HashMap<HMENU, RID> menu_lookup;

	HBITMAP _make_bitmap(const Ref<Image> &in_img) const;

public:
	void _menu_activate(HMENU in_menu, int in_index) const;

	virtual bool has_feature(Feature in_feature) const override;

	virtual bool has_system_menu(SystemMenus in_menu_id) const override;
	virtual RID get_system_menu(SystemMenus in_menu_id) const override;

	virtual RID create_menu() override;
	virtual bool has_menu(const RID &in_rid) const override;
	virtual void free_menu(const RID &in_rid) override;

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

	NativeMenuWindows();
	~NativeMenuWindows();
};
