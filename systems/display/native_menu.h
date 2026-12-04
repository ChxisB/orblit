/**************************************************************************/
/*  native_menu.h                                                         */

#pragma once

#include "core/object/object.h"
#include "core/os/keyboard.h"
#include "core/variant/callable.h"
#include "core/variant/type_info.h"

class Texture2D;

class NativeMenu : public Object {
	ORBLIT_CLASS(NativeMenu, Object)

	static NativeMenu *singleton;

protected:
	static void register_members();

public:
	_FORCE_INLINE_ static NativeMenu *get_singleton() {
		return singleton;
	}

	enum Feature {
		FEATURE_GLOBAL_MENU,
		FEATURE_POPUP_MENU,
		FEATURE_OPEN_CLOSE_CALLBACK,
		FEATURE_HOVER_CALLBACK,
		FEATURE_KEY_CALLBACK,
	};

	enum SystemMenus {
		INVALID_MENU_ID,
		MAIN_MENU_ID,
		APPLICATION_MENU_ID,
		WINDOW_MENU_ID,
		HELP_MENU_ID,
		DOCK_MENU_ID,
	};

	virtual bool has_feature(Feature in_feature) const;

	virtual bool has_system_menu(SystemMenus in_menu_id) const;
	virtual RID get_system_menu(SystemMenus in_menu_id) const;
	virtual String get_system_menu_name(SystemMenus in_menu_id) const;

	virtual String get_system_menu_text(SystemMenus in_menu_id) const;
	virtual void set_system_menu_text(SystemMenus in_menu_id, const String &in_name_arg);

	virtual RID create_menu();
	virtual bool has_menu(const RID &in_rid) const;
	virtual void free_menu(const RID &in_rid);

	virtual Size2 get_size(const RID &in_rid) const;
	virtual void popup(const RID &in_rid, const Vector2i &in_position);

	virtual void set_interface_direction(const RID &in_rid, bool in_is_rtl);

	virtual void set_popup_open_callback(const RID &in_rid, const Callable &in_callback);
	virtual Callable get_popup_open_callback(const RID &in_rid) const;
	virtual void set_popup_close_callback(const RID &in_rid, const Callable &in_callback);
	virtual Callable get_popup_close_callback(const RID &in_rid) const;
	virtual void set_minimum_width(const RID &in_rid, float in_width_arg);
	virtual float get_minimum_width(const RID &in_rid) const;

	virtual bool is_opened(const RID &in_rid) const;

	virtual int add_submenu_item(const RID &in_rid, const String &in_label, const RID &in_submenu_rid, const Variant &in_tag = Variant(), int in_index = -1);
	virtual int add_item(const RID &in_rid, const String &in_label, const Callable &in_callback = Callable(), const Callable &in_key_callback = Callable(), const Variant &in_tag = Variant(), Key in_accel = Key::NONE, int in_index = -1);
	virtual int add_check_item(const RID &in_rid, const String &in_label, const Callable &in_callback = Callable(), const Callable &in_key_callback = Callable(), const Variant &in_tag = Variant(), Key in_accel = Key::NONE, int in_index = -1);
	virtual int add_icon_item(const RID &in_rid, const Ref<Texture2D> &in_icon, const String &in_label, const Callable &in_callback = Callable(), const Callable &in_key_callback = Callable(), const Variant &in_tag = Variant(), Key in_accel = Key::NONE, int in_index = -1);
	virtual int add_icon_check_item(const RID &in_rid, const Ref<Texture2D> &in_icon, const String &in_label, const Callable &in_callback = Callable(), const Callable &in_key_callback = Callable(), const Variant &in_tag = Variant(), Key in_accel = Key::NONE, int in_index = -1);
	virtual int add_radio_check_item(const RID &in_rid, const String &in_label, const Callable &in_callback = Callable(), const Callable &in_key_callback = Callable(), const Variant &in_tag = Variant(), Key in_accel = Key::NONE, int in_index = -1);
	virtual int add_icon_radio_check_item(const RID &in_rid, const Ref<Texture2D> &in_icon, const String &in_label, const Callable &in_callback = Callable(), const Callable &in_key_callback = Callable(), const Variant &in_tag = Variant(), Key in_accel = Key::NONE, int in_index = -1);
	virtual int add_multistate_item(const RID &in_rid, const String &in_label, int in_max_states, int in_default_state, const Callable &in_callback = Callable(), const Callable &in_key_callback = Callable(), const Variant &in_tag = Variant(), Key in_accel = Key::NONE, int in_index = -1);
	virtual int add_separator(const RID &in_rid, int in_index = -1);

	virtual int find_item_index_with_text(const RID &in_rid, const String &in_text) const;
	virtual int find_item_index_with_tag(const RID &in_rid, const Variant &in_tag) const;
	virtual int find_item_index_with_submenu(const RID &in_rid, const RID &in_submenu_rid) const;

	virtual bool is_item_checked(const RID &in_rid, int in_idx_arg) const;
	virtual bool is_item_indeterminate(const RID &in_rid, int in_idx_arg) const;
	virtual bool is_item_checkable(const RID &in_rid, int in_idx_arg) const;
	virtual bool is_item_radio_checkable(const RID &in_rid, int in_idx_arg) const;
	virtual Callable get_item_callback(const RID &in_rid, int in_idx_arg) const;
	virtual Callable get_item_key_callback(const RID &in_rid, int in_idx_arg) const;
	virtual Variant get_item_tag(const RID &in_rid, int in_idx_arg) const;
	virtual String get_item_text(const RID &in_rid, int in_idx_arg) const;
	virtual RID get_item_submenu(const RID &in_rid, int in_idx_arg) const;
	virtual Key get_item_accelerator(const RID &in_rid, int in_idx_arg) const;
	virtual bool is_item_disabled(const RID &in_rid, int in_idx_arg) const;
	virtual bool is_item_hidden(const RID &in_rid, int in_idx_arg) const;
	virtual String get_item_tooltip(const RID &in_rid, int in_idx_arg) const;
	virtual int get_item_state(const RID &in_rid, int in_idx_arg) const;
	virtual int get_item_max_states(const RID &in_rid, int in_idx_arg) const;
	virtual Ref<Texture2D> get_item_icon(const RID &in_rid, int in_idx_arg) const;
	virtual int get_item_indentation_level(const RID &in_rid, int in_idx_arg) const;

	virtual void set_item_checked(const RID &in_rid, int in_idx_arg, bool in_checked);
	virtual void set_item_indeterminate(const RID &in_rid, int in_idx_arg, bool in_indeterminate);
	virtual void set_item_checkable(const RID &in_rid, int in_idx_arg, bool in_checkable);
	virtual void set_item_radio_checkable(const RID &in_rid, int in_idx_arg, bool in_checkable);
	virtual void set_item_callback(const RID &in_rid, int in_idx_arg, const Callable &in_callback);
	virtual void set_item_key_callback(const RID &in_rid, int in_idx_arg, const Callable &in_key_callback);
	virtual void set_item_hover_callbacks(const RID &in_rid, int in_idx_arg, const Callable &in_callback);
	virtual void set_item_tag(const RID &in_rid, int in_idx_arg, const Variant &in_tag);
	virtual void set_item_text(const RID &in_rid, int in_idx_arg, const String &in_text);
	virtual void set_item_submenu(const RID &in_rid, int in_idx_arg, const RID &in_submenu_rid);
	virtual void set_item_accelerator(const RID &in_rid, int in_idx_arg, Key in_keycode);
	virtual void set_item_disabled(const RID &in_rid, int in_idx_arg, bool in_disabled);
	virtual void set_item_hidden(const RID &in_rid, int in_idx_arg, bool in_hidden);
	virtual void set_item_tooltip(const RID &in_rid, int in_idx_arg, const String &in_tooltip);
	virtual void set_item_state(const RID &in_rid, int in_idx_arg, int in_state_arg);
	virtual void set_item_max_states(const RID &in_rid, int in_idx_arg, int in_max_states);
	virtual void set_item_icon(const RID &in_rid, int in_idx_arg, const Ref<Texture2D> &in_icon);
	virtual void set_item_indentation_level(const RID &in_rid, int in_idx_arg, int in_level);
	virtual int set_item_index(const RID &in_rid, int in_idx_arg, int in_target_idx);

	virtual int get_item_count(const RID &in_rid) const;
	virtual bool is_system_menu(const RID &in_rid) const;

	virtual void remove_item(const RID &in_rid, int in_idx_arg);
	virtual void clear(const RID &in_rid);

	NativeMenu() {
		singleton = this;
	}

	~NativeMenu() {
		singleton = nullptr;
	}
};

DECLARE_VARIANT_ENUM(NativeMenu::Feature);
DECLARE_VARIANT_ENUM(NativeMenu::SystemMenus);
