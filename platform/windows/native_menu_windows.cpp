/**************************************************************************/
/*  native_menu_windows.cpp                                               */

#include "native_menu_windows.h"

#include "display_system_windows.h"

#include "scene/resources/image_texture.h"

HBITMAP NativeMenuWindows::_make_bitmap(const Ref<Image> &in_img) const {
	in_img->convert(Image::FORMAT_RGBA8);

	Vector2i texture_size = in_img->get_size();
	UINT image_size = texture_size.width * texture_size.height;

	COLORREF *buffer = nullptr;

	BITMAPV5HEADER bi;
	ZeroMemory(&bi, sizeof(bi));
	bi.bV5Size = sizeof(bi);
	bi.bV5Width = texture_size.width;
	bi.bV5Height = -texture_size.height;
	bi.bV5Planes = 1;
	bi.bV5BitCount = 32;
	bi.bV5Compression = BI_BITFIELDS;
	bi.bV5RedMask = 0x00ff0000;
	bi.bV5GreenMask = 0x0000ff00;
	bi.bV5BlueMask = 0x000000ff;
	bi.bV5AlphaMask = 0xff000000;

	HDC dc = GetDC(nullptr);
	HBITMAP bitmap = CreateDIBSection(dc, reinterpret_cast<BITMAPINFO *>(&bi), DIB_RGB_COLORS, reinterpret_cast<void **>(&buffer), nullptr, 0);
	for (UINT index = 0; index < image_size; index++) {
		int row_index = std::floor(index / texture_size.width);
		int column_index = (index % int(texture_size.width));
		const Color &c = in_img->get_pixel(column_index, row_index);
		*(buffer + index) = c.to_argb32();
	}
	ReleaseDC(nullptr, dc);

	return bitmap;
}

void NativeMenuWindows::_menu_activate(HMENU in_menu, int in_index) const {
	if (menu_lookup.has(in_menu)) {
		MenuData *md = menus.get_or_null(menu_lookup[in_menu]);
		if (md) {
			int count = GetMenuItemCount(md->menu);
			if (in_index >= 0 && in_index < count) {
				MENUITEMINFOW item;
				ZeroMemory(&item, sizeof(item));
				item.cbSize = sizeof(item);
				item.fMask = MIIM_STATE | MIIM_DATA;
				if (GetMenuItemInfoW(md->menu, in_index, true, &item)) {
					MenuItemData *item_data = (MenuItemData *)item.dwItemData;
					if (item_data) {
						if (item_data->callback.is_valid()) {
							Variant ret;
							Callable::CallError ce;
							const Variant *args[1] = { &item_data->meta };

							item_data->callback.callp(args, 1, ret, ce);
							if (ce.error != Callable::CallError::CALL_OK) {
								PRINT_ERROR(vformat("Failed to execute menu callback: %s.", Variant::get_callable_error_text(item_data->callback, args, 1, ce)));
							}
						}
					}
				}
			}
		}
	}
}

bool NativeMenuWindows::has_feature(Feature in_feature) const {
	switch (in_feature) {
		// case FEATURE_GLOBAL_MENU:
		// case FEATURE_OPEN_CLOSE_CALLBACK:
		// case FEATURE_HOVER_CALLBACK:
		// case FEATURE_KEY_CALLBACK:
		case FEATURE_POPUP_MENU:
			return true;
		default:
			return false;
	}
}

bool NativeMenuWindows::has_system_menu(SystemMenus in_menu_id) const {
	return false;
}

RID NativeMenuWindows::get_system_menu(SystemMenus in_menu_id) const {
	return RID();
}

RID NativeMenuWindows::create_menu() {
	MenuData *md = heap_new(MenuData);
	md->menu = CreatePopupMenu();

	MENUINFO menu_info;
	ZeroMemory(&menu_info, sizeof(menu_info));
	menu_info.cbSize = sizeof(menu_info);
	menu_info.fMask = MIM_STYLE;
	menu_info.dwStyle = MNS_NOTIFYBYPOS;
	SetMenuInfo(md->menu, &menu_info);

	RID rid = menus.make_rid(md);
	menu_lookup[md->menu] = rid;
	return rid;
}

bool NativeMenuWindows::has_menu(const RID &in_rid) const {
	return menus.owns(in_rid);
}

void NativeMenuWindows::free_menu(const RID &in_rid) {
	MenuData *md = menus.get_or_null(in_rid);
	if (md) {
		clear(in_rid);
		DestroyMenu(md->menu);
		menus.free(in_rid);
		menu_lookup.erase(md->menu);
		heap_delete(md);
	}
}

Size2 NativeMenuWindows::get_size(const RID &in_rid) const {
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, Size2());

	Size2 size;
	int count = GetMenuItemCount(md->menu);
	for (int i = 0; i < count; i++) {
		RECT rect;
		if (GetMenuItemRect(nullptr, md->menu, i, &rect)) {
			size.x = MAX(size.x, rect.right - rect.left);
			size.y += rect.bottom - rect.top;
		}
	}
	return size;
}

void NativeMenuWindows::popup(const RID &in_rid, const Vector2i &in_position) {
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);

	HWND hwnd = (HWND)DisplaySystem::get_singleton()->window_get_native_handle(DisplaySystemEnums::WINDOW_HANDLE, DisplaySystemEnums::MAIN_WINDOW_ID);
	UINT flags = TPM_HORIZONTAL | TPM_LEFTALIGN | TPM_TOPALIGN | TPM_LEFTBUTTON | TPM_VERPOSANIMATION;
	if (md->is_rtl) {
		flags |= TPM_LAYOUTRTL;
	}
	SetForegroundWindow(hwnd);
	TrackPopupMenuEx(md->menu, flags, in_position.x, in_position.y, hwnd, nullptr);

	if (md->close_cb.is_valid()) {
		Variant ret;
		Callable::CallError ce;
		md->close_cb.callp(nullptr, 0, ret, ce);
		if (ce.error != Callable::CallError::CALL_OK) {
			PRINT_ERROR(vformat("Failed to execute popup close callback: %s.", Variant::get_callable_error_text(md->close_cb, nullptr, 0, ce)));
		}
	}

	PostMessage(hwnd, WM_NULL, 0, 0);
}

void NativeMenuWindows::set_interface_direction(const RID &in_rid, bool in_is_rtl) {
	MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);

	if (md->is_rtl == in_is_rtl) {
		return;
	}
	md->is_rtl = in_is_rtl;
}

void NativeMenuWindows::set_popup_open_callback(const RID &in_rid, const Callable &in_callback) {
	// Not supported.
}

Callable NativeMenuWindows::get_popup_open_callback(const RID &in_rid) const {
	// Not supported.
	return Callable();
}

void NativeMenuWindows::set_popup_close_callback(const RID &in_rid, const Callable &in_callback) {
	MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);

	md->close_cb = in_callback;
}

Callable NativeMenuWindows::get_popup_close_callback(const RID &in_rid) const {
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, Callable());

	return md->close_cb;
}

void NativeMenuWindows::set_minimum_width(const RID &in_rid, float in_width_arg) {
	// Not supported.
}

float NativeMenuWindows::get_minimum_width(const RID &in_rid) const {
	// Not supported.
	return 0.f;
}

bool NativeMenuWindows::is_opened(const RID &in_rid) const {
	// Not supported.
	return false;
}

int NativeMenuWindows::add_submenu_item(const RID &in_rid, const String &in_label, const RID &in_submenu_rid, const Variant &in_tag, int in_index) {
	MenuData *md = menus.get_or_null(in_rid);
	MenuData *md_sub = menus.get_or_null(in_submenu_rid);
	RETURN_VALUE_IF_NULL(md, -1);
	RETURN_VALUE_IF_NULL(md_sub, -1);
	RETURN_VALUE_IF_MSG(md->menu == md_sub->menu, -1, "Can't set submenu to self!");

	if (in_index == -1) {
		in_index = GetMenuItemCount(md->menu);
	} else {
		in_index = CLAMP(in_index, 0, GetMenuItemCount(md->menu));
	}

	MenuItemData *item_data = heap_new(MenuItemData);
	item_data->meta = in_tag;
	item_data->checkable_type = CHECKABLE_TYPE_NONE;
	item_data->max_states = 0;
	item_data->state = 0;

	Char16String label = in_label.utf16();
	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_FTYPE | MIIM_STRING | MIIM_DATA | MIIM_SUBMENU;
	item.fType = MFT_STRING;
	item.hSubMenu = md_sub->menu;
	item.dwItemData = (ULONG_PTR)item_data;
	item.dwTypeData = (LPWSTR)label.get_data();

	if (!InsertMenuItemW(md->menu, in_index, true, &item)) {
		heap_delete(item_data);
		return -1;
	}
	return in_index;
}

int NativeMenuWindows::add_item(const RID &in_rid, const String &in_label, const Callable &in_callback, const Callable &in_key_callback, const Variant &in_tag, Key in_accel, int in_index) {
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, -1);

	if (in_index == -1) {
		in_index = GetMenuItemCount(md->menu);
	} else {
		in_index = CLAMP(in_index, 0, GetMenuItemCount(md->menu));
	}

	MenuItemData *item_data = heap_new(MenuItemData);
	item_data->callback = in_callback;
	item_data->meta = in_tag;
	item_data->checkable_type = CHECKABLE_TYPE_NONE;
	item_data->max_states = 0;
	item_data->state = 0;

	Char16String label = in_label.utf16();
	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_FTYPE | MIIM_STRING | MIIM_DATA;
	item.fType = MFT_STRING;
	item.dwItemData = (ULONG_PTR)item_data;
	item.dwTypeData = (LPWSTR)label.get_data();

	if (!InsertMenuItemW(md->menu, in_index, true, &item)) {
		heap_delete(item_data);
		return -1;
	}
	return in_index;
}

int NativeMenuWindows::add_check_item(const RID &in_rid, const String &in_label, const Callable &in_callback, const Callable &in_key_callback, const Variant &in_tag, Key in_accel, int in_index) {
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, -1);

	if (in_index == -1) {
		in_index = GetMenuItemCount(md->menu);
	} else {
		in_index = CLAMP(in_index, 0, GetMenuItemCount(md->menu));
	}

	MenuItemData *item_data = heap_new(MenuItemData);
	item_data->callback = in_callback;
	item_data->meta = in_tag;
	item_data->checkable_type = CHECKABLE_TYPE_CHECK_BOX;
	item_data->max_states = 0;
	item_data->state = 0;

	Char16String label = in_label.utf16();
	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_FTYPE | MIIM_STRING | MIIM_DATA;
	item.fType = MFT_STRING;
	item.dwItemData = (ULONG_PTR)item_data;
	item.dwTypeData = (LPWSTR)label.get_data();

	if (!InsertMenuItemW(md->menu, in_index, true, &item)) {
		heap_delete(item_data);
		return -1;
	}
	return in_index;
}

int NativeMenuWindows::add_icon_item(const RID &in_rid, const Ref<Texture2D> &in_icon, const String &in_label, const Callable &in_callback, const Callable &in_key_callback, const Variant &in_tag, Key in_accel, int in_index) {
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, -1);

	if (in_index == -1) {
		in_index = GetMenuItemCount(md->menu);
	} else {
		in_index = CLAMP(in_index, 0, GetMenuItemCount(md->menu));
	}

	MenuItemData *item_data = heap_new(MenuItemData);
	item_data->callback = in_callback;
	item_data->meta = in_tag;
	item_data->checkable_type = CHECKABLE_TYPE_NONE;
	item_data->max_states = 0;
	item_data->state = 0;
	if (in_icon.is_valid() && in_icon->get_width() > 0 && in_icon->get_height() > 0 && in_icon->get_image().is_valid()) {
		item_data->img = in_icon->get_image();
		item_data->img = item_data->img->duplicate();
		if (item_data->img->is_compressed()) {
			item_data->img->decompress();
		}
		item_data->bmp = _make_bitmap(item_data->img);
	}

	Char16String label = in_label.utf16();
	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_FTYPE | MIIM_STRING | MIIM_DATA | MIIM_BITMAP;
	item.fType = MFT_STRING;
	item.dwItemData = (ULONG_PTR)item_data;
	item.dwTypeData = (LPWSTR)label.get_data();
	item.hbmpItem = item_data->bmp;

	if (!InsertMenuItemW(md->menu, in_index, true, &item)) {
		heap_delete(item_data);
		return -1;
	}
	return in_index;
}

int NativeMenuWindows::add_icon_check_item(const RID &in_rid, const Ref<Texture2D> &in_icon, const String &in_label, const Callable &in_callback, const Callable &in_key_callback, const Variant &in_tag, Key in_accel, int in_index) {
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, -1);

	if (in_index == -1) {
		in_index = GetMenuItemCount(md->menu);
	} else {
		in_index = CLAMP(in_index, 0, GetMenuItemCount(md->menu));
	}

	MenuItemData *item_data = heap_new(MenuItemData);
	item_data->callback = in_callback;
	item_data->meta = in_tag;
	item_data->checkable_type = CHECKABLE_TYPE_CHECK_BOX;
	item_data->max_states = 0;
	item_data->state = 0;
	if (in_icon.is_valid() && in_icon->get_width() > 0 && in_icon->get_height() > 0 && in_icon->get_image().is_valid()) {
		item_data->img = in_icon->get_image();
		item_data->img = item_data->img->duplicate();
		if (item_data->img->is_compressed()) {
			item_data->img->decompress();
		}
		item_data->bmp = _make_bitmap(item_data->img);
	}

	Char16String label = in_label.utf16();
	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_FTYPE | MIIM_STRING | MIIM_DATA | MIIM_BITMAP;
	item.fType = MFT_STRING;
	item.dwItemData = (ULONG_PTR)item_data;
	item.dwTypeData = (LPWSTR)label.get_data();
	item.hbmpItem = item_data->bmp;

	if (!InsertMenuItemW(md->menu, in_index, true, &item)) {
		heap_delete(item_data);
		return -1;
	}
	return in_index;
}

int NativeMenuWindows::add_radio_check_item(const RID &in_rid, const String &in_label, const Callable &in_callback, const Callable &in_key_callback, const Variant &in_tag, Key in_accel, int in_index) {
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, -1);

	if (in_index == -1) {
		in_index = GetMenuItemCount(md->menu);
	} else {
		in_index = CLAMP(in_index, 0, GetMenuItemCount(md->menu));
	}

	MenuItemData *item_data = heap_new(MenuItemData);
	item_data->callback = in_callback;
	item_data->meta = in_tag;
	item_data->checkable_type = CHECKABLE_TYPE_RADIO_BUTTON;
	item_data->max_states = 0;
	item_data->state = 0;

	Char16String label = in_label.utf16();
	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_FTYPE | MIIM_STRING | MIIM_DATA;
	item.fType = MFT_STRING | MFT_RADIOCHECK;
	item.dwItemData = (ULONG_PTR)item_data;
	item.dwTypeData = (LPWSTR)label.get_data();

	if (!InsertMenuItemW(md->menu, in_index, true, &item)) {
		heap_delete(item_data);
		return -1;
	}
	return in_index;
}

int NativeMenuWindows::add_icon_radio_check_item(const RID &in_rid, const Ref<Texture2D> &in_icon, const String &in_label, const Callable &in_callback, const Callable &in_key_callback, const Variant &in_tag, Key in_accel, int in_index) {
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, -1);

	if (in_index == -1) {
		in_index = GetMenuItemCount(md->menu);
	} else {
		in_index = CLAMP(in_index, 0, GetMenuItemCount(md->menu));
	}

	MenuItemData *item_data = heap_new(MenuItemData);
	item_data->callback = in_callback;
	item_data->meta = in_tag;
	item_data->checkable_type = CHECKABLE_TYPE_RADIO_BUTTON;
	item_data->max_states = 0;
	item_data->state = 0;
	if (in_icon.is_valid() && in_icon->get_width() > 0 && in_icon->get_height() > 0 && in_icon->get_image().is_valid()) {
		item_data->img = in_icon->get_image();
		item_data->img = item_data->img->duplicate();
		if (item_data->img->is_compressed()) {
			item_data->img->decompress();
		}
		item_data->bmp = _make_bitmap(item_data->img);
	}

	Char16String label = in_label.utf16();
	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_FTYPE | MIIM_STRING | MIIM_DATA | MIIM_BITMAP;
	item.fType = MFT_STRING | MFT_RADIOCHECK;
	item.dwItemData = (ULONG_PTR)item_data;
	item.dwTypeData = (LPWSTR)label.get_data();
	item.hbmpItem = item_data->bmp;

	if (!InsertMenuItemW(md->menu, in_index, true, &item)) {
		heap_delete(item_data);
		return -1;
	}
	return in_index;
}

int NativeMenuWindows::add_multistate_item(const RID &in_rid, const String &in_label, int in_max_states, int in_default_state, const Callable &in_callback, const Callable &in_key_callback, const Variant &in_tag, Key in_accel, int in_index) {
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, -1);

	if (in_index == -1) {
		in_index = GetMenuItemCount(md->menu);
	} else {
		in_index = CLAMP(in_index, 0, GetMenuItemCount(md->menu));
	}

	MenuItemData *item_data = heap_new(MenuItemData);
	item_data->callback = in_callback;
	item_data->meta = in_tag;
	item_data->checkable_type = CHECKABLE_TYPE_NONE;
	item_data->max_states = in_max_states;
	item_data->state = in_default_state;

	Char16String label = in_label.utf16();
	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_FTYPE | MIIM_STRING | MIIM_DATA;
	item.fType = MFT_STRING;
	item.dwItemData = (ULONG_PTR)item_data;
	item.dwTypeData = (LPWSTR)label.get_data();

	if (!InsertMenuItemW(md->menu, in_index, true, &item)) {
		heap_delete(item_data);
		return -1;
	}
	return in_index;
}

int NativeMenuWindows::add_separator(const RID &in_rid, int in_index) {
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, -1);

	if (in_index == -1) {
		in_index = GetMenuItemCount(md->menu);
	} else {
		in_index = CLAMP(in_index, 0, GetMenuItemCount(md->menu));
	}

	MenuItemData *item_data = heap_new(MenuItemData);
	item_data->checkable_type = CHECKABLE_TYPE_NONE;
	item_data->max_states = 0;
	item_data->state = 0;

	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_FTYPE | MIIM_DATA;
	item.fType = MFT_SEPARATOR;
	item.dwItemData = (ULONG_PTR)item_data;

	if (!InsertMenuItemW(md->menu, in_index, true, &item)) {
		heap_delete(item_data);
		return -1;
	}
	return in_index;
}

int NativeMenuWindows::find_item_index_with_text(const RID &in_rid, const String &in_text) const {
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, -1);

	MENUITEMINFOW item;
	int count = GetMenuItemCount(md->menu);
	for (int i = 0; i < count; i++) {
		ZeroMemory(&item, sizeof(item));
		item.cbSize = sizeof(item);
		item.fMask = MIIM_STRING;
		item.dwTypeData = nullptr;
		if (GetMenuItemInfoW(md->menu, i, true, &item)) {
			item.cch++;
			Char16String str;
			str.resize_uninitialized(item.cch);
			item.dwTypeData = (LPWSTR)str.ptrw();
			if (GetMenuItemInfoW(md->menu, i, true, &item)) {
				if (String::utf16((const char16_t *)str.get_data()) == in_text) {
					return i;
				}
			}
		}
	}
	return -1;
}

int NativeMenuWindows::find_item_index_with_tag(const RID &in_rid, const Variant &in_tag) const {
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, -1);

	MENUITEMINFOW item;
	int count = GetMenuItemCount(md->menu);
	for (int i = 0; i < count; i++) {
		ZeroMemory(&item, sizeof(item));
		item.cbSize = sizeof(item);
		item.fMask = MIIM_DATA;
		if (GetMenuItemInfoW(md->menu, i, true, &item)) {
			MenuItemData *item_data = (MenuItemData *)item.dwItemData;
			if (item_data) {
				if (item_data->meta == in_tag) {
					return i;
				}
			}
		}
	}
	return -1;
}

bool NativeMenuWindows::is_item_checked(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, false);
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, false);
	int count = GetMenuItemCount(md->menu);
	RETURN_VALUE_IF(in_idx_arg >= count, false);

	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_STATE | MIIM_DATA;
	if (GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
		MenuItemData *item_data = (MenuItemData *)item.dwItemData;
		if (item_data) {
			return item_data->checked;
		}
	}
	return false;
}

bool NativeMenuWindows::is_item_checkable(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, false);
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, false);
	int count = GetMenuItemCount(md->menu);
	RETURN_VALUE_IF(in_idx_arg >= count, false);

	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_DATA;
	if (GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
		MenuItemData *item_data = (MenuItemData *)item.dwItemData;
		if (item_data) {
			return item_data->checkable_type == CHECKABLE_TYPE_CHECK_BOX;
		}
	}
	return false;
}

bool NativeMenuWindows::is_item_radio_checkable(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, false);
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, false);
	int count = GetMenuItemCount(md->menu);
	RETURN_VALUE_IF(in_idx_arg >= count, false);

	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_DATA;
	if (GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
		MenuItemData *item_data = (MenuItemData *)item.dwItemData;
		if (item_data) {
			return item_data->checkable_type == CHECKABLE_TYPE_RADIO_BUTTON;
		}
	}
	return false;
}

Callable NativeMenuWindows::get_item_callback(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, Callable());
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, Callable());
	int count = GetMenuItemCount(md->menu);
	RETURN_VALUE_IF(in_idx_arg >= count, Callable());

	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_DATA;
	if (GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
		MenuItemData *item_data = (MenuItemData *)item.dwItemData;
		if (item_data) {
			return item_data->callback;
		}
	}
	return Callable();
}

Callable NativeMenuWindows::get_item_key_callback(const RID &in_rid, int in_idx_arg) const {
	// Not supported.
	return Callable();
}

Variant NativeMenuWindows::get_item_tag(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, Variant());
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, Variant());
	int count = GetMenuItemCount(md->menu);
	RETURN_VALUE_IF(in_idx_arg >= count, Variant());

	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_DATA;
	if (GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
		MenuItemData *item_data = (MenuItemData *)item.dwItemData;
		if (item_data) {
			return item_data->meta;
		}
	}
	return Variant();
}

String NativeMenuWindows::get_item_text(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, String());
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, String());
	int count = GetMenuItemCount(md->menu);
	RETURN_VALUE_IF(in_idx_arg >= count, String());

	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_STRING;
	item.dwTypeData = nullptr;
	if (GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
		item.cch++;
		Char16String str;
		str.resize_uninitialized(item.cch);
		item.dwTypeData = (LPWSTR)str.ptrw();
		if (GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
			return String::utf16((const char16_t *)str.get_data());
		}
	}
	return String();
}

RID NativeMenuWindows::get_item_submenu(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, RID());
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, RID());
	int count = GetMenuItemCount(md->menu);
	RETURN_VALUE_IF(in_idx_arg >= count, RID());

	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_SUBMENU;
	if (GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
		if (menu_lookup.has(item.hSubMenu)) {
			return menu_lookup[item.hSubMenu];
		}
	}
	return RID();
}

Key NativeMenuWindows::get_item_accelerator(const RID &in_rid, int in_idx_arg) const {
	// Not supported.
	return Key::NONE;
}

bool NativeMenuWindows::is_item_disabled(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, false);
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, false);
	int count = GetMenuItemCount(md->menu);
	RETURN_VALUE_IF(in_idx_arg >= count, false);

	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_STATE;
	if (GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
		return (item.fState & MFS_DISABLED) == MFS_DISABLED;
	}
	return false;
}

bool NativeMenuWindows::is_item_hidden(const RID &in_rid, int in_idx_arg) const {
	// Not supported.
	return false;
}

String NativeMenuWindows::get_item_tooltip(const RID &in_rid, int in_idx_arg) const {
	// Not supported.
	return String();
}

int NativeMenuWindows::get_item_state(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, -1);
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, -1);
	int count = GetMenuItemCount(md->menu);
	RETURN_VALUE_IF(in_idx_arg >= count, -1);

	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_DATA;
	if (GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
		MenuItemData *item_data = (MenuItemData *)item.dwItemData;
		if (item_data) {
			return item_data->state;
		}
	}
	return -1;
}

int NativeMenuWindows::get_item_max_states(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, -1);
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, -1);
	int count = GetMenuItemCount(md->menu);
	RETURN_VALUE_IF(in_idx_arg >= count, -1);

	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_DATA;
	if (GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
		MenuItemData *item_data = (MenuItemData *)item.dwItemData;
		if (item_data) {
			return item_data->max_states;
		}
	}
	return -1;
}

Ref<Texture2D> NativeMenuWindows::get_item_icon(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, Ref<Texture2D>());
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, Ref<Texture2D>());
	int count = GetMenuItemCount(md->menu);
	RETURN_VALUE_IF(in_idx_arg >= count, Ref<Texture2D>());

	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_DATA;
	if (GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
		MenuItemData *item_data = (MenuItemData *)item.dwItemData;
		if (item_data) {
			return ImageTexture::create_from_image(item_data->img);
		}
	}
	return Ref<Texture2D>();
}

int NativeMenuWindows::get_item_indentation_level(const RID &in_rid, int in_idx_arg) const {
	// Not supported.
	return 0;
}

void NativeMenuWindows::set_item_checked(const RID &in_rid, int in_idx_arg, bool in_checked) {
	RETURN_IF(in_idx_arg < 0);
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int count = GetMenuItemCount(md->menu);
	RETURN_IF(in_idx_arg >= count);

	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_STATE | MIIM_DATA;
	if (GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
		MenuItemData *item_data = (MenuItemData *)item.dwItemData;
		if (item_data) {
			item_data->checked = in_checked;
			if (in_checked) {
				item.fState |= MFS_CHECKED;
			} else {
				item.fState &= ~MFS_CHECKED;
			}
		}
		SetMenuItemInfoW(md->menu, in_idx_arg, true, &item);
	}
}

void NativeMenuWindows::set_item_checkable(const RID &in_rid, int in_idx_arg, bool in_checkable) {
	RETURN_IF(in_idx_arg < 0);
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int count = GetMenuItemCount(md->menu);
	RETURN_IF(in_idx_arg >= count);

	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_FTYPE | MIIM_DATA;
	if (GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
		MenuItemData *item_data = (MenuItemData *)item.dwItemData;
		if (item_data) {
			item.fType &= ~MFT_RADIOCHECK;
			item_data->checkable_type = (in_checkable) ? CHECKABLE_TYPE_CHECK_BOX : CHECKABLE_TYPE_NONE;
			SetMenuItemInfoW(md->menu, in_idx_arg, true, &item);
		}
	}
}

void NativeMenuWindows::set_item_radio_checkable(const RID &in_rid, int in_idx_arg, bool in_checkable) {
	RETURN_IF(in_idx_arg < 0);
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int count = GetMenuItemCount(md->menu);
	RETURN_IF(in_idx_arg >= count);

	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_FTYPE | MIIM_DATA;
	if (GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
		MenuItemData *item_data = (MenuItemData *)item.dwItemData;
		if (item_data) {
			if (in_checkable) {
				item.fType |= MFT_RADIOCHECK;
				item_data->checkable_type = CHECKABLE_TYPE_CHECK_BOX;
			} else {
				item.fType &= ~MFT_RADIOCHECK;
				item_data->checkable_type = CHECKABLE_TYPE_NONE;
			}
			SetMenuItemInfoW(md->menu, in_idx_arg, true, &item);
		}
	}
}

void NativeMenuWindows::set_item_callback(const RID &in_rid, int in_idx_arg, const Callable &in_callback) {
	RETURN_IF(in_idx_arg < 0);
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int count = GetMenuItemCount(md->menu);
	RETURN_IF(in_idx_arg >= count);

	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_DATA;
	if (GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
		MenuItemData *item_data = (MenuItemData *)item.dwItemData;
		if (item_data) {
			item_data->callback = in_callback;
		}
	}
}

void NativeMenuWindows::set_item_key_callback(const RID &in_rid, int in_idx_arg, const Callable &in_key_callback) {
	// Not supported.
}

void NativeMenuWindows::set_item_hover_callbacks(const RID &in_rid, int in_idx_arg, const Callable &in_callback) {
	// Not supported.
}

void NativeMenuWindows::set_item_tag(const RID &in_rid, int in_idx_arg, const Variant &in_tag) {
	RETURN_IF(in_idx_arg < 0);
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int count = GetMenuItemCount(md->menu);
	RETURN_IF(in_idx_arg >= count);

	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_DATA;
	if (GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
		MenuItemData *item_data = (MenuItemData *)item.dwItemData;
		if (item_data) {
			item_data->meta = in_tag;
		}
	}
}

void NativeMenuWindows::set_item_text(const RID &in_rid, int in_idx_arg, const String &in_text) {
	RETURN_IF(in_idx_arg < 0);
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int count = GetMenuItemCount(md->menu);
	RETURN_IF(in_idx_arg >= count);

	Char16String label = in_text.utf16();
	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_FTYPE | MIIM_STRING | MIIM_DATA;
	if (GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
		item.dwTypeData = (LPWSTR)label.get_data();
		SetMenuItemInfoW(md->menu, in_idx_arg, true, &item);
	}
}

void NativeMenuWindows::set_item_submenu(const RID &in_rid, int in_idx_arg, const RID &in_submenu_rid) {
	RETURN_IF(in_idx_arg < 0);
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int count = GetMenuItemCount(md->menu);
	RETURN_IF(in_idx_arg >= count);

	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_SUBMENU;
	if (GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
		if (in_submenu_rid.is_valid()) {
			MenuData *md_sub = menus.get_or_null(in_submenu_rid);
			RETURN_IF_NULL(md_sub);
			RETURN_IF_MSG(md->menu == md_sub->menu, "Can't set submenu to self!");
			item.hSubMenu = md_sub->menu;
		} else {
			item.hSubMenu = nullptr;
		}
		SetMenuItemInfoW(md->menu, in_idx_arg, true, &item);
	}
}

void NativeMenuWindows::set_item_accelerator(const RID &in_rid, int in_idx_arg, Key in_keycode) {
	// Not supported.
}

void NativeMenuWindows::set_item_disabled(const RID &in_rid, int in_idx_arg, bool in_disabled) {
	RETURN_IF(in_idx_arg < 0);
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int count = GetMenuItemCount(md->menu);
	RETURN_IF(in_idx_arg >= count);

	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_STATE;
	if (GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
		if (in_disabled) {
			item.fState |= MFS_DISABLED;
		} else {
			item.fState &= ~MFS_DISABLED;
		}
		SetMenuItemInfoW(md->menu, in_idx_arg, true, &item);
	}
}

void NativeMenuWindows::set_item_hidden(const RID &in_rid, int in_idx_arg, bool in_hidden) {
	// Not supported.
}

void NativeMenuWindows::set_item_tooltip(const RID &in_rid, int in_idx_arg, const String &in_tooltip) {
	// Not supported.
}

void NativeMenuWindows::set_item_state(const RID &in_rid, int in_idx_arg, int in_state_arg) {
	RETURN_IF(in_idx_arg < 0);
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int count = GetMenuItemCount(md->menu);
	RETURN_IF(in_idx_arg >= count);

	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_DATA;
	if (GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
		MenuItemData *item_data = (MenuItemData *)item.dwItemData;
		if (item_data) {
			item_data->state = in_state_arg;
		}
	}
}

void NativeMenuWindows::set_item_max_states(const RID &in_rid, int in_idx_arg, int in_max_states) {
	RETURN_IF(in_idx_arg < 0);
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int count = GetMenuItemCount(md->menu);
	RETURN_IF(in_idx_arg >= count);

	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_DATA;
	if (GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
		MenuItemData *item_data = (MenuItemData *)item.dwItemData;
		if (item_data) {
			item_data->max_states = in_max_states;
		}
	}
}

void NativeMenuWindows::set_item_icon(const RID &in_rid, int in_idx_arg, const Ref<Texture2D> &in_icon) {
	RETURN_IF(in_idx_arg < 0);
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int count = GetMenuItemCount(md->menu);
	RETURN_IF(in_idx_arg >= count);

	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_DATA | MIIM_BITMAP;
	if (GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
		MenuItemData *item_data = (MenuItemData *)item.dwItemData;
		if (item_data) {
			if (item_data->bmp) {
				DeleteObject(item_data->bmp);
			}
			if (in_icon.is_valid() && in_icon->get_width() > 0 && in_icon->get_height() > 0 && in_icon->get_image().is_valid()) {
				item_data->img = in_icon->get_image();
				item_data->img = item_data->img->duplicate();
				if (item_data->img->is_compressed()) {
					item_data->img->decompress();
				}
				item_data->bmp = _make_bitmap(item_data->img);
			} else {
				item_data->img = Ref<Image>();
				item_data->bmp = nullptr;
			}
			item.hbmpItem = item_data->bmp;
			SetMenuItemInfoW(md->menu, in_idx_arg, true, &item);
		}
	}
}

void NativeMenuWindows::set_item_indentation_level(const RID &in_rid, int in_idx_arg, int in_level) {
	// Not supported.
}

int NativeMenuWindows::set_item_index(const RID &in_rid, int in_idx_arg, int in_target_idx) {
	RETURN_VALUE_IF(in_idx_arg < 0, -1);
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, -1);
	int count = GetMenuItemCount(md->menu);
	RETURN_VALUE_IF(in_idx_arg >= count, -1);
	RETURN_VALUE_IF_BAD_INDEX(in_target_idx, count, -1);

	// Get item text separately.
	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_STRING;
	item.dwTypeData = nullptr;
	Char16String str;
	if (!GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
		return -1;
	}
	item.cch++;
	str.resize_uninitialized(item.cch);
	item.dwTypeData = (LPWSTR)str.ptrw();
	if (!GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
		return -1;
	}

	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_FTYPE | MIIM_DATA | MIIM_STRING | MIIM_STATE | MIIM_SUBMENU | MIIM_BITMAP;
	if (!GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
		return -1;
	}

	item.dwTypeData = (LPWSTR)str.get_data();

	if (!RemoveMenu(md->menu, in_idx_arg, MF_BYPOSITION)) {
		return -1;
	}
	if (!InsertMenuItemW(md->menu, in_target_idx, true, &item)) {
		// Delete item if failed to insert.
		MenuItemData *item_data = (MenuItemData *)item.dwItemData;
		if (item_data) {
			if (item_data->bmp) {
				DeleteObject(item_data->bmp);
			}
			heap_delete(item_data);
		}
		return -1;
	}

	return in_target_idx;
}

int NativeMenuWindows::get_item_count(const RID &in_rid) const {
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, 0);

	return GetMenuItemCount(md->menu);
}

bool NativeMenuWindows::is_system_menu(const RID &in_rid) const {
	return false;
}

void NativeMenuWindows::remove_item(const RID &in_rid, int in_idx_arg) {
	RETURN_IF(in_idx_arg < 0);
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int count = GetMenuItemCount(md->menu);
	RETURN_IF(in_idx_arg >= count);

	MENUITEMINFOW item;
	ZeroMemory(&item, sizeof(item));
	item.cbSize = sizeof(item);
	item.fMask = MIIM_DATA;
	if (GetMenuItemInfoW(md->menu, in_idx_arg, true, &item)) {
		MenuItemData *item_data = (MenuItemData *)item.dwItemData;
		if (item_data) {
			if (item_data->bmp) {
				DeleteObject(item_data->bmp);
			}
			heap_delete(item_data);
		}
	}
	RemoveMenu(md->menu, in_idx_arg, MF_BYPOSITION);
}

void NativeMenuWindows::clear(const RID &in_rid) {
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);

	MENUITEMINFOW item;
	int count = GetMenuItemCount(md->menu);
	for (int i = 0; i < count; i++) {
		ZeroMemory(&item, sizeof(item));
		item.cbSize = sizeof(item);
		item.fMask = MIIM_DATA;
		if (GetMenuItemInfoW(md->menu, 0, true, &item)) {
			MenuItemData *item_data = (MenuItemData *)item.dwItemData;
			if (item_data) {
				if (item_data->bmp) {
					DeleteObject(item_data->bmp);
				}
				heap_delete(item_data);
			}
		}
		RemoveMenu(md->menu, 0, MF_BYPOSITION);
	}
}

NativeMenuWindows::NativeMenuWindows() {}

NativeMenuWindows::~NativeMenuWindows() {}
