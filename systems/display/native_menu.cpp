/**************************************************************************/
/*  native_menu.cpp                                                       */

#include "native_menu.h"

#include "core/object/class_registry.h"
#include "scene/resources/texture.h"

NativeMenu *NativeMenu::singleton = nullptr;

void NativeMenu::register_members() {
	ClassRegistry::bind_method(D_METHOD("has_feature", "feature"), &NativeMenu::has_feature);

	ClassRegistry::bind_method(D_METHOD("has_system_menu", "menu_id"), &NativeMenu::has_system_menu);
	ClassRegistry::bind_method(D_METHOD("get_system_menu", "menu_id"), &NativeMenu::get_system_menu);
	ClassRegistry::bind_method(D_METHOD("get_system_menu_name", "menu_id"), &NativeMenu::get_system_menu_name);

	ClassRegistry::bind_method(D_METHOD("get_system_menu_text", "menu_id"), &NativeMenu::get_system_menu_text);
	ClassRegistry::bind_method(D_METHOD("set_system_menu_text", "menu_id", "name"), &NativeMenu::set_system_menu_text);

	ClassRegistry::bind_method(D_METHOD("create_menu"), &NativeMenu::create_menu);
	ClassRegistry::bind_method(D_METHOD("has_menu", "rid"), &NativeMenu::has_menu);
	ClassRegistry::bind_method(D_METHOD("free_menu", "rid"), &NativeMenu::free_menu);

	ClassRegistry::bind_method(D_METHOD("get_size", "rid"), &NativeMenu::get_size);
	ClassRegistry::bind_method(D_METHOD("popup", "rid", "position"), &NativeMenu::popup);

	ClassRegistry::bind_method(D_METHOD("set_interface_direction", "rid", "is_rtl"), &NativeMenu::set_interface_direction);
	ClassRegistry::bind_method(D_METHOD("set_popup_open_callback", "rid", "callback"), &NativeMenu::set_popup_open_callback);
	ClassRegistry::bind_method(D_METHOD("get_popup_open_callback", "rid"), &NativeMenu::get_popup_open_callback);
	ClassRegistry::bind_method(D_METHOD("set_popup_close_callback", "rid", "callback"), &NativeMenu::set_popup_close_callback);
	ClassRegistry::bind_method(D_METHOD("get_popup_close_callback", "rid"), &NativeMenu::get_popup_close_callback);
	ClassRegistry::bind_method(D_METHOD("set_minimum_width", "rid", "width"), &NativeMenu::set_minimum_width);
	ClassRegistry::bind_method(D_METHOD("get_minimum_width", "rid"), &NativeMenu::get_minimum_width);

	ClassRegistry::bind_method(D_METHOD("is_opened", "rid"), &NativeMenu::is_opened);

	ClassRegistry::bind_method(D_METHOD("add_submenu_item", "rid", "label", "submenu_rid", "tag", "index"), &NativeMenu::add_submenu_item, DEFVAL(Variant()), DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("add_item", "rid", "label", "callback", "key_callback", "tag", "accelerator", "index"), &NativeMenu::add_item, DEFVAL(Callable()), DEFVAL(Callable()), DEFVAL(Variant()), DEFVAL(Key::NONE), DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("add_check_item", "rid", "label", "callback", "key_callback", "tag", "accelerator", "index"), &NativeMenu::add_check_item, DEFVAL(Callable()), DEFVAL(Callable()), DEFVAL(Variant()), DEFVAL(Key::NONE), DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("add_icon_item", "rid", "icon", "label", "callback", "key_callback", "tag", "accelerator", "index"), &NativeMenu::add_icon_item, DEFVAL(Callable()), DEFVAL(Callable()), DEFVAL(Variant()), DEFVAL(Key::NONE), DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("add_icon_check_item", "rid", "icon", "label", "callback", "key_callback", "tag", "accelerator", "index"), &NativeMenu::add_icon_check_item, DEFVAL(Callable()), DEFVAL(Callable()), DEFVAL(Variant()), DEFVAL(Key::NONE), DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("add_radio_check_item", "rid", "label", "callback", "key_callback", "tag", "accelerator", "index"), &NativeMenu::add_radio_check_item, DEFVAL(Callable()), DEFVAL(Callable()), DEFVAL(Variant()), DEFVAL(Key::NONE), DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("add_icon_radio_check_item", "rid", "icon", "label", "callback", "key_callback", "tag", "accelerator", "index"), &NativeMenu::add_icon_radio_check_item, DEFVAL(Callable()), DEFVAL(Callable()), DEFVAL(Variant()), DEFVAL(Key::NONE), DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("add_multistate_item", "rid", "label", "max_states", "default_state", "callback", "key_callback", "tag", "accelerator", "index"), &NativeMenu::add_multistate_item, DEFVAL(Callable()), DEFVAL(Callable()), DEFVAL(Variant()), DEFVAL(Key::NONE), DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("add_separator", "rid", "index"), &NativeMenu::add_separator, DEFVAL(-1));

	ClassRegistry::bind_method(D_METHOD("find_item_index_with_text", "rid", "text"), &NativeMenu::find_item_index_with_text);
	ClassRegistry::bind_method(D_METHOD("find_item_index_with_tag", "rid", "tag"), &NativeMenu::find_item_index_with_tag);
	ClassRegistry::bind_method(D_METHOD("find_item_index_with_submenu", "rid", "submenu_rid"), &NativeMenu::find_item_index_with_submenu);

	ClassRegistry::bind_method(D_METHOD("is_item_checked", "rid", "idx"), &NativeMenu::is_item_checked);
	ClassRegistry::bind_method(D_METHOD("is_item_indeterminate", "rid", "idx"), &NativeMenu::is_item_indeterminate);
	ClassRegistry::bind_method(D_METHOD("is_item_checkable", "rid", "idx"), &NativeMenu::is_item_checkable);
	ClassRegistry::bind_method(D_METHOD("is_item_radio_checkable", "rid", "idx"), &NativeMenu::is_item_radio_checkable);
	ClassRegistry::bind_method(D_METHOD("get_item_callback", "rid", "idx"), &NativeMenu::get_item_callback);
	ClassRegistry::bind_method(D_METHOD("get_item_key_callback", "rid", "idx"), &NativeMenu::get_item_key_callback);
	ClassRegistry::bind_method(D_METHOD("get_item_tag", "rid", "idx"), &NativeMenu::get_item_tag);
	ClassRegistry::bind_method(D_METHOD("get_item_text", "rid", "idx"), &NativeMenu::get_item_text);
	ClassRegistry::bind_method(D_METHOD("get_item_submenu", "rid", "idx"), &NativeMenu::get_item_submenu);
	ClassRegistry::bind_method(D_METHOD("get_item_accelerator", "rid", "idx"), &NativeMenu::get_item_accelerator);
	ClassRegistry::bind_method(D_METHOD("is_item_disabled", "rid", "idx"), &NativeMenu::is_item_disabled);
	ClassRegistry::bind_method(D_METHOD("is_item_hidden", "rid", "idx"), &NativeMenu::is_item_hidden);
	ClassRegistry::bind_method(D_METHOD("get_item_tooltip", "rid", "idx"), &NativeMenu::get_item_tooltip);
	ClassRegistry::bind_method(D_METHOD("get_item_state", "rid", "idx"), &NativeMenu::get_item_state);
	ClassRegistry::bind_method(D_METHOD("get_item_max_states", "rid", "idx"), &NativeMenu::get_item_max_states);
	ClassRegistry::bind_method(D_METHOD("get_item_icon", "rid", "idx"), &NativeMenu::get_item_icon);
	ClassRegistry::bind_method(D_METHOD("get_item_indentation_level", "rid", "idx"), &NativeMenu::get_item_indentation_level);

	ClassRegistry::bind_method(D_METHOD("set_item_checked", "rid", "idx", "checked"), &NativeMenu::set_item_checked);
	ClassRegistry::bind_method(D_METHOD("set_item_indeterminate", "rid", "idx", "indeterminate"), &NativeMenu::set_item_indeterminate);
	ClassRegistry::bind_method(D_METHOD("set_item_checkable", "rid", "idx", "checkable"), &NativeMenu::set_item_checkable);
	ClassRegistry::bind_method(D_METHOD("set_item_radio_checkable", "rid", "idx", "checkable"), &NativeMenu::set_item_radio_checkable);
	ClassRegistry::bind_method(D_METHOD("set_item_callback", "rid", "idx", "callback"), &NativeMenu::set_item_callback);
	ClassRegistry::bind_method(D_METHOD("set_item_hover_callbacks", "rid", "idx", "callback"), &NativeMenu::set_item_hover_callbacks);
	ClassRegistry::bind_method(D_METHOD("set_item_key_callback", "rid", "idx", "key_callback"), &NativeMenu::set_item_key_callback);
	ClassRegistry::bind_method(D_METHOD("set_item_tag", "rid", "idx", "tag"), &NativeMenu::set_item_tag);
	ClassRegistry::bind_method(D_METHOD("set_item_text", "rid", "idx", "text"), &NativeMenu::set_item_text);
	ClassRegistry::bind_method(D_METHOD("set_item_submenu", "rid", "idx", "submenu_rid"), &NativeMenu::set_item_submenu);
	ClassRegistry::bind_method(D_METHOD("set_item_accelerator", "rid", "idx", "keycode"), &NativeMenu::set_item_accelerator);
	ClassRegistry::bind_method(D_METHOD("set_item_disabled", "rid", "idx", "disabled"), &NativeMenu::set_item_disabled);
	ClassRegistry::bind_method(D_METHOD("set_item_hidden", "rid", "idx", "hidden"), &NativeMenu::set_item_hidden);
	ClassRegistry::bind_method(D_METHOD("set_item_tooltip", "rid", "idx", "tooltip"), &NativeMenu::set_item_tooltip);
	ClassRegistry::bind_method(D_METHOD("set_item_state", "rid", "idx", "state"), &NativeMenu::set_item_state);
	ClassRegistry::bind_method(D_METHOD("set_item_max_states", "rid", "idx", "max_states"), &NativeMenu::set_item_max_states);
	ClassRegistry::bind_method(D_METHOD("set_item_icon", "rid", "idx", "icon"), &NativeMenu::set_item_icon);
	ClassRegistry::bind_method(D_METHOD("set_item_indentation_level", "rid", "idx", "level"), &NativeMenu::set_item_indentation_level);
	ClassRegistry::bind_method(D_METHOD("set_item_index", "rid", "idx", "target_idx"), &NativeMenu::set_item_index);

	ClassRegistry::bind_method(D_METHOD("get_item_count", "rid"), &NativeMenu::get_item_count);
	ClassRegistry::bind_method(D_METHOD("is_system_menu", "rid"), &NativeMenu::is_system_menu);

	ClassRegistry::bind_method(D_METHOD("remove_item", "rid", "idx"), &NativeMenu::remove_item);
	ClassRegistry::bind_method(D_METHOD("clear", "rid"), &NativeMenu::clear);

	BIND_ENUM_VALUE(FEATURE_GLOBAL_MENU);
	BIND_ENUM_VALUE(FEATURE_POPUP_MENU);
	BIND_ENUM_VALUE(FEATURE_OPEN_CLOSE_CALLBACK);
	BIND_ENUM_VALUE(FEATURE_HOVER_CALLBACK);
	BIND_ENUM_VALUE(FEATURE_KEY_CALLBACK);

	BIND_ENUM_VALUE(INVALID_MENU_ID);
	BIND_ENUM_VALUE(MAIN_MENU_ID);
	BIND_ENUM_VALUE(APPLICATION_MENU_ID);
	BIND_ENUM_VALUE(WINDOW_MENU_ID);
	BIND_ENUM_VALUE(HELP_MENU_ID);
	BIND_ENUM_VALUE(DOCK_MENU_ID);
}

bool NativeMenu::has_feature(Feature in_feature) const {
	return false;
}

bool NativeMenu::has_system_menu(SystemMenus in_menu_id) const {
	return false;
}

RID NativeMenu::get_system_menu(SystemMenus in_menu_id) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return RID();
}

String NativeMenu::get_system_menu_name(SystemMenus in_menu_id) const {
	switch (in_menu_id) {
		case MAIN_MENU_ID:
			return "Main menu";
		case APPLICATION_MENU_ID:
			return "Application menu";
		case WINDOW_MENU_ID:
			return "Window menu";
		case HELP_MENU_ID:
			return "Help menu";
		case DOCK_MENU_ID:
			return "Dock menu";
		default:
			return "Invalid";
	}
}

String NativeMenu::get_system_menu_text(SystemMenus in_menu_id) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return String();
}

void NativeMenu::set_system_menu_text(SystemMenus in_menu_id, const String &in_name_arg) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}

RID NativeMenu::create_menu() {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return RID();
}

bool NativeMenu::has_menu(const RID &in_rid) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return false;
}

void NativeMenu::free_menu(const RID &in_rid) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}

Size2 NativeMenu::get_size(const RID &in_rid) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return Size2();
}

void NativeMenu::popup(const RID &in_rid, const Vector2i &in_position) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}

void NativeMenu::set_interface_direction(const RID &in_rid, bool in_is_rtl) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}

void NativeMenu::set_popup_open_callback(const RID &in_rid, const Callable &in_callback) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}

Callable NativeMenu::get_popup_open_callback(const RID &in_rid) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return Callable();
}

void NativeMenu::set_popup_close_callback(const RID &in_rid, const Callable &in_callback) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}

Callable NativeMenu::get_popup_close_callback(const RID &in_rid) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return Callable();
}

bool NativeMenu::is_opened(const RID &in_rid) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return false;
}

void NativeMenu::set_minimum_width(const RID &in_rid, float in_width_arg) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}

float NativeMenu::get_minimum_width(const RID &in_rid) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return 0.f;
}

int NativeMenu::add_submenu_item(const RID &in_rid, const String &in_label, const RID &in_submenu_rid, const Variant &in_tag, int in_index) {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return -1;
}

int NativeMenu::add_item(const RID &in_rid, const String &in_label, const Callable &in_callback, const Callable &in_key_callback, const Variant &in_tag, Key in_accel, int in_index) {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return -1;
}

int NativeMenu::add_check_item(const RID &in_rid, const String &in_label, const Callable &in_callback, const Callable &in_key_callback, const Variant &in_tag, Key in_accel, int in_index) {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return -1;
}

int NativeMenu::add_icon_item(const RID &in_rid, const Ref<Texture2D> &in_icon, const String &in_label, const Callable &in_callback, const Callable &in_key_callback, const Variant &in_tag, Key in_accel, int in_index) {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return -1;
}

int NativeMenu::add_icon_check_item(const RID &in_rid, const Ref<Texture2D> &in_icon, const String &in_label, const Callable &in_callback, const Callable &in_key_callback, const Variant &in_tag, Key in_accel, int in_index) {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return -1;
}

int NativeMenu::add_radio_check_item(const RID &in_rid, const String &in_label, const Callable &in_callback, const Callable &in_key_callback, const Variant &in_tag, Key in_accel, int in_index) {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return -1;
}

int NativeMenu::add_icon_radio_check_item(const RID &in_rid, const Ref<Texture2D> &in_icon, const String &in_label, const Callable &in_callback, const Callable &in_key_callback, const Variant &in_tag, Key in_accel, int in_index) {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return -1;
}

int NativeMenu::add_multistate_item(const RID &in_rid, const String &in_label, int in_max_states, int in_default_state, const Callable &in_callback, const Callable &in_key_callback, const Variant &in_tag, Key in_accel, int in_index) {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return -1;
}

int NativeMenu::add_separator(const RID &in_rid, int in_index) {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return -1;
}

int NativeMenu::find_item_index_with_text(const RID &in_rid, const String &in_text) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return -1;
}

int NativeMenu::find_item_index_with_tag(const RID &in_rid, const Variant &in_tag) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return -1;
}

int NativeMenu::find_item_index_with_submenu(const RID &in_rid, const RID &in_submenu_rid) const {
	if (!has_menu(in_rid) || !has_menu(in_submenu_rid)) {
		return -1;
	}
	int count = get_item_count(in_rid);
	for (int i = 0; i < count; i++) {
		if (in_submenu_rid == get_item_submenu(in_rid, i)) {
			return i;
		}
	}
	return -1;
}

bool NativeMenu::is_item_checked(const RID &in_rid, int in_idx_arg) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return false;
}

bool NativeMenu::is_item_indeterminate(const RID &in_rid, int in_idx_arg) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return false;
}

bool NativeMenu::is_item_checkable(const RID &in_rid, int in_idx_arg) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return false;
}

bool NativeMenu::is_item_radio_checkable(const RID &in_rid, int in_idx_arg) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return false;
}

Callable NativeMenu::get_item_callback(const RID &in_rid, int in_idx_arg) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return Callable();
}

Callable NativeMenu::get_item_key_callback(const RID &in_rid, int in_idx_arg) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return Callable();
}

Variant NativeMenu::get_item_tag(const RID &in_rid, int in_idx_arg) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return Variant();
}

String NativeMenu::get_item_text(const RID &in_rid, int in_idx_arg) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return String();
}

RID NativeMenu::get_item_submenu(const RID &in_rid, int in_idx_arg) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return RID();
}

Key NativeMenu::get_item_accelerator(const RID &in_rid, int in_idx_arg) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return Key::NONE;
}

bool NativeMenu::is_item_disabled(const RID &in_rid, int in_idx_arg) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return false;
}

bool NativeMenu::is_item_hidden(const RID &in_rid, int in_idx_arg) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return false;
}

String NativeMenu::get_item_tooltip(const RID &in_rid, int in_idx_arg) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return String();
}

int NativeMenu::get_item_state(const RID &in_rid, int in_idx_arg) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return -1;
}

int NativeMenu::get_item_max_states(const RID &in_rid, int in_idx_arg) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return -1;
}

Ref<Texture2D> NativeMenu::get_item_icon(const RID &in_rid, int in_idx_arg) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return Ref<Texture2D>();
}

int NativeMenu::get_item_indentation_level(const RID &in_rid, int in_idx_arg) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return 0;
}

void NativeMenu::set_item_checked(const RID &in_rid, int in_idx_arg, bool in_checked) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}

void NativeMenu::set_item_indeterminate(const RID &in_rid, int in_idx_arg, bool in_indeterminate) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}

void NativeMenu::set_item_checkable(const RID &in_rid, int in_idx_arg, bool in_checkable) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}

void NativeMenu::set_item_radio_checkable(const RID &in_rid, int in_idx_arg, bool in_checkable) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}

void NativeMenu::set_item_callback(const RID &in_rid, int in_idx_arg, const Callable &in_callback) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}

void NativeMenu::set_item_key_callback(const RID &in_rid, int in_idx_arg, const Callable &in_key_callback) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}

void NativeMenu::set_item_hover_callbacks(const RID &in_rid, int in_idx_arg, const Callable &in_callback) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}

void NativeMenu::set_item_tag(const RID &in_rid, int in_idx_arg, const Variant &in_tag) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}

void NativeMenu::set_item_text(const RID &in_rid, int in_idx_arg, const String &in_text) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}

void NativeMenu::set_item_submenu(const RID &in_rid, int in_idx_arg, const RID &in_submenu_rid) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}

void NativeMenu::set_item_accelerator(const RID &in_rid, int in_idx_arg, Key in_keycode) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}

void NativeMenu::set_item_disabled(const RID &in_rid, int in_idx_arg, bool in_disabled) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}

void NativeMenu::set_item_hidden(const RID &in_rid, int in_idx_arg, bool in_hidden) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}

void NativeMenu::set_item_tooltip(const RID &in_rid, int in_idx_arg, const String &in_tooltip) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}

void NativeMenu::set_item_state(const RID &in_rid, int in_idx_arg, int in_state_arg) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}

void NativeMenu::set_item_max_states(const RID &in_rid, int in_idx_arg, int in_max_states) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}

void NativeMenu::set_item_icon(const RID &in_rid, int in_idx_arg, const Ref<Texture2D> &in_icon) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}

void NativeMenu::set_item_indentation_level(const RID &in_rid, int in_idx_arg, int in_level) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}

int NativeMenu::set_item_index(const RID &in_rid, int in_idx_arg, int in_target_idx) {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return -1;
}

int NativeMenu::get_item_count(const RID &in_rid) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return 0;
}

bool NativeMenu::is_system_menu(const RID &in_rid) const {
	PRINT_WARNING("Global menus are not supported on this platform.");
	return false;
}

void NativeMenu::remove_item(const RID &in_rid, int in_idx_arg) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}

void NativeMenu::clear(const RID &in_rid) {
	PRINT_WARNING("Global menus are not supported on this platform.");
}
