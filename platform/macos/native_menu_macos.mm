/**************************************************************************/
/*  native_menu_macos.mm                                                  */

#import "native_menu_macos.h"

#import "display_system_macos.h"
#import "key_mapping_macos.h"
#import "menu_item.h"

#include "core/object/callable_mp.h"
#include "scene/resources/image_texture.h"

void NativeMenuMacOS::_register_system_menus(NSMenu *in_main_menu, NSMenu *in_application_menu, NSMenu *in_window_menu, NSMenu *in_help_menu, NSMenu *in_dock_menu) {
	{
		MenuData *md = heap_new(MenuData);
		md->menu = in_main_menu;
		md->is_system = true;
		main_menu = menus.make_rid(md);
		main_menu_ns = in_main_menu;
		menu_lookup[md->menu] = main_menu;
	}
	{
		MenuData *md = heap_new(MenuData);
		md->menu = in_application_menu;
		md->is_system = true;
		application_menu = menus.make_rid(md);
		application_menu_ns = in_application_menu;
		menu_lookup[md->menu] = application_menu;
	}
	{
		MenuData *md = heap_new(MenuData);
		md->menu = in_window_menu;
		md->is_system = true;
		window_menu = menus.make_rid(md);
		window_menu_ns = in_window_menu;
		menu_lookup[md->menu] = window_menu;
	}
	{
		MenuData *md = heap_new(MenuData);
		md->menu = in_help_menu;
		md->is_system = true;
		help_menu = menus.make_rid(md);
		help_menu_ns = in_help_menu;
		menu_lookup[md->menu] = help_menu;
	}
	{
		MenuData *md = heap_new(MenuData);
		md->menu = in_dock_menu;
		md->is_system = true;
		dock_menu = menus.make_rid(md);
		dock_menu_ns = in_dock_menu;
		menu_lookup[md->menu] = dock_menu;
	}
}

NSMenu *NativeMenuMacOS::_get_dock_menu() {
	MenuData *md = menus.get_or_null(dock_menu);
	if (md) {
		return md->menu;
	}
	return nullptr;
}

void NativeMenuMacOS::_menu_open(NSMenu *in_menu) {
	if (menu_lookup.has(in_menu)) {
		MenuData *md = menus.get_or_null(menu_lookup[in_menu]);
		if (md) {
			// Note: Set "is_open" flag, but do not call callback, menu items can't be modified during this call and "_menu_need_update" will be called right before it.
			md->is_open = true;
		}
	}
}

void NativeMenuMacOS::_menu_need_update(NSMenu *in_menu) {
	if (menu_lookup.has(in_menu)) {
		MenuData *md = menus.get_or_null(menu_lookup[in_menu]);
		if (md) {
			// Note: "is_open" flag is set by "_menu_open", this method is always called before menu is shown, but might be called for the other reasons as well.
			if (md->open_cb.is_valid()) {
				Variant ret;
				Callable::CallError ce;

				// Callback is called directly, since it's expected to modify menu items before it's shown.
				md->open_cb.callp(nullptr, 0, ret, ce);
				if (ce.error != Callable::CallError::CALL_OK) {
					PRINT_ERROR(vformat("Failed to execute menu open callback: %s.", Variant::get_callable_error_text(md->open_cb, nullptr, 0, ce)));
				}
			}
		}
	}
}

void NativeMenuMacOS::_menu_close(NSMenu *in_menu) {
	if (menu_lookup.has(in_menu)) {
		MenuData *md = menus.get_or_null(menu_lookup[in_menu]);
		if (md) {
			md->is_open = false;

			// Callback called deferred, since it should not modify menu items during "_menu_close" call.
			member_callable(this, &NativeMenuMacOS::_menu_close_cb).call_deferred(menu_lookup[in_menu]);
		}
	}
}

void NativeMenuMacOS::_menu_close_cb(const RID &in_rid) {
	MenuData *md = menus.get_or_null(in_rid);
	if (md->close_cb.is_valid()) {
		Variant ret;
		Callable::CallError ce;

		md->close_cb.callp(nullptr, 0, ret, ce);
		if (ce.error != Callable::CallError::CALL_OK) {
			PRINT_ERROR(vformat("Failed to execute menu close callback: %s.", Variant::get_callable_error_text(md->close_cb, nullptr, 0, ce)));
		}
	}
}

bool NativeMenuMacOS::_is_menu_opened(NSMenu *in_menu) const {
	if (menu_lookup.has(in_menu)) {
		const MenuData *md = menus.get_or_null(menu_lookup[in_menu]);
		if (md && md->is_open) {
			return true;
		}
	}
	for (NSInteger i = (in_menu == [NSApp mainMenu]) ? 1 : 0; i < [in_menu numberOfItems]; i++) {
		const NSMenuItem *menu_item = [in_menu itemAtIndex:i];
		if ([menu_item submenu]) {
			if (_is_menu_opened([menu_item submenu])) {
				return true;
			}
		}
	}
	return false;
}

int NativeMenuMacOS::_get_system_menu_start(const NSMenu *in_menu) const {
	if (in_menu == [NSApp mainMenu]) { // Skip Apple menu.
		return 1;
	}
	if (in_menu == application_menu_ns || in_menu == window_menu_ns || in_menu == help_menu_ns) {
		int count = [in_menu numberOfItems];
		for (int i = 0; i < count; i++) {
			NSMenuItem *menu_item = [in_menu itemAtIndex:i];
			if (menu_item.tag == MENU_TAG_START) {
				return i + 1;
			}
		}
	}
	return 0;
}

int NativeMenuMacOS::_get_system_menu_count(const NSMenu *in_menu) const {
	if (in_menu == [NSApp mainMenu]) { // Skip Apple, Window and Help menu.
		return [in_menu numberOfItems] - 3;
	}
	if (in_menu == application_menu_ns || in_menu == window_menu_ns || in_menu == help_menu_ns) {
		int start = 0;
		int count = [in_menu numberOfItems];
		for (int i = 0; i < count; i++) {
			NSMenuItem *menu_item = [in_menu itemAtIndex:i];
			if (menu_item.tag == MENU_TAG_START) {
				start = i + 1;
			}
			if (menu_item.tag == MENU_TAG_END) {
				return i - start;
			}
		}
	}
	return [in_menu numberOfItems];
}

void NativeMenuMacOS::_update_align(MenuData *in_md) {
	int item_start = _get_system_menu_start(in_md->menu);
	int item_count = _get_system_menu_count(in_md->menu);

	bool has_icon = false;
	for (int i = item_start; i < item_start + item_count; i++) {
		NSMenuItem *menu_item = [in_md->menu itemAtIndex:i];
		if (!menu_item) {
			continue;
		}
		const OrblitMenuItem *obj = [menu_item representedObject];
		if (obj && obj->img.is_valid()) {
			has_icon = true;
			break;
		}
	}
	for (int i = item_start; i < item_start + item_count; i++) {
		NSMenuItem *menu_item = [in_md->menu itemAtIndex:i];
		if (!menu_item) {
			continue;
		}
		const OrblitMenuItem *obj = [menu_item representedObject];
		if (obj) {
			if (has_icon && !obj->img.is_valid()) {
				[menu_item setIndentationLevel:obj->indent + 2];
			} else {
				[menu_item setIndentationLevel:obj->indent];
			}
		}
	}
}

bool NativeMenuMacOS::has_feature(Feature in_feature) const {
	switch (in_feature) {
		case FEATURE_GLOBAL_MENU:
		case FEATURE_POPUP_MENU:
		case FEATURE_OPEN_CLOSE_CALLBACK:
		case FEATURE_HOVER_CALLBACK:
		case FEATURE_KEY_CALLBACK:
			return true;
		default:
			return false;
	}
}

bool NativeMenuMacOS::has_system_menu(SystemMenus in_menu_id) const {
	switch (in_menu_id) {
		case MAIN_MENU_ID:
		case APPLICATION_MENU_ID:
		case WINDOW_MENU_ID:
		case HELP_MENU_ID:
		case DOCK_MENU_ID:
			return true;
		default:
			return false;
	}
}

RID NativeMenuMacOS::get_system_menu(SystemMenus in_menu_id) const {
	switch (in_menu_id) {
		case MAIN_MENU_ID:
			return main_menu;
		case APPLICATION_MENU_ID:
			return application_menu;
		case WINDOW_MENU_ID:
			return window_menu;
		case HELP_MENU_ID:
			return help_menu;
		case DOCK_MENU_ID:
			return dock_menu;
		default:
			return RID();
	}
}

String NativeMenuMacOS::get_system_menu_text(SystemMenus in_menu_id) const {
	NSMenu *menu = nullptr;
	switch (in_menu_id) {
		case WINDOW_MENU_ID: {
			menu = window_menu_ns;
		} break;
		case HELP_MENU_ID: {
			menu = help_menu_ns;
		} break;
		default:
			return String();
	}
	if (!menu) {
		return String();
	}
	return String::utf8([[menu title] UTF8String]);
}

void NativeMenuMacOS::set_system_menu_text(SystemMenus in_menu_id, const String &in_name_arg) {
	NSMenu *menu = nullptr;
	switch (in_menu_id) {
		case WINDOW_MENU_ID: {
			menu = window_menu_ns;
		} break;
		case HELP_MENU_ID: {
			menu = help_menu_ns;
		} break;
		default:
			return;
	}
	if (!menu || !main_menu_ns) {
		return;
	}
	[menu setTitle:[NSString stringWithUTF8String:in_name_arg.utf8().get_data()]];
	int idx = [main_menu_ns indexOfItemWithSubmenu:(NSMenu *)menu];
	NSMenuItem *menu_item = [main_menu_ns itemAtIndex:idx];
	if (menu_item) {
		[menu_item setTitle:[NSString stringWithUTF8String:in_name_arg.utf8().get_data()]];
	}
}

RID NativeMenuMacOS::create_menu() {
	MenuData *md = heap_new(MenuData);
	md->menu = [[NSMenu alloc] initWithTitle:@""];
	[md->menu setAutoenablesItems:NO];
	DisplaySystemMacOS *ds = (DisplaySystemMacOS *)DisplaySystem::get_singleton();
	if (ds) {
		ds->set_menu_delegate(md->menu);
	}
	RID rid = menus.make_rid(md);
	menu_lookup[md->menu] = rid;
	return rid;
}

bool NativeMenuMacOS::has_menu(const RID &in_rid) const {
	return menus.owns(in_rid);
}

void NativeMenuMacOS::free_menu(const RID &in_rid) {
	MenuData *md = menus.get_or_null(in_rid);
	if (md && !md->is_system) {
		clear(in_rid);
		menus.free(in_rid);
		menu_lookup.erase(md->menu);
		md->menu = nullptr;
		heap_delete(md);
	}
}

NSMenu *NativeMenuMacOS::get_native_menu_handle(const RID &in_rid) {
	MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, nullptr);

	return md->menu;
}

Size2 NativeMenuMacOS::get_size(const RID &in_rid) const {
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, Size2());

	return Size2(md->menu.size.width, md->menu.size.height) * DisplaySystem::get_singleton()->screen_get_max_scale();
}

void NativeMenuMacOS::popup(const RID &in_rid, const Vector2i &in_position) {
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);

	DisplaySystemMacOS *ds = (DisplaySystemMacOS *)DisplaySystem::get_singleton();
	if (ds) {
		Point2i position = in_position;
		// macOS native y-coordinate relative to _get_screens_origin() is negative,
		// Orblit passes a positive value.
		position.y *= -1;
		position += ds->_get_screens_origin();
		position /= ds->screen_get_max_scale();

		[md->menu popUpMenuPositioningItem:nil atLocation:NSMakePoint(position.x, position.y - 5) inView:nil]; // Menu vertical position doesn't include rounded corners, add `5` display pixels to better align it with Orblit buttons.

		ds->release_pressed_events(); // Note: context menu block main loop and consume events, pressed keys and mouse buttons should be released manually.
		ds->sync_mouse_state();
	}
}

void NativeMenuMacOS::set_interface_direction(const RID &in_rid, bool in_is_rtl) {
	MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);

	md->menu.userInterfaceLayoutDirection = in_is_rtl ? NSUserInterfaceLayoutDirectionRightToLeft : NSUserInterfaceLayoutDirectionLeftToRight;
}

void NativeMenuMacOS::set_popup_open_callback(const RID &in_rid, const Callable &in_callback) {
	MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);

	md->open_cb = in_callback;
}

Callable NativeMenuMacOS::get_popup_open_callback(const RID &in_rid) const {
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, Callable());

	return md->open_cb;
}

void NativeMenuMacOS::set_popup_close_callback(const RID &in_rid, const Callable &in_callback) {
	MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);

	md->close_cb = in_callback;
}

Callable NativeMenuMacOS::get_popup_close_callback(const RID &in_rid) const {
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, Callable());

	return md->close_cb;
}

void NativeMenuMacOS::set_minimum_width(const RID &in_rid, float in_width_arg) {
	MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);

	md->menu.minimumWidth = in_width_arg / DisplaySystem::get_singleton()->screen_get_max_scale();
}

float NativeMenuMacOS::get_minimum_width(const RID &in_rid) const {
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, 0.0);

	return md->menu.minimumWidth * DisplaySystem::get_singleton()->screen_get_max_scale();
}

bool NativeMenuMacOS::is_opened(const RID &in_rid) const {
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, false);

	return md->is_open;
}

int NativeMenuMacOS::add_submenu_item(const RID &in_rid, const String &in_label, const RID &in_submenu_rid, const Variant &in_tag, int in_index) {
	MenuData *md = menus.get_or_null(in_rid);
	MenuData *md_sub = menus.get_or_null(in_submenu_rid);
	RETURN_VALUE_IF_NULL(md, -1);
	RETURN_VALUE_IF_NULL(md_sub, -1);
	RETURN_VALUE_IF_MSG(md->menu == md_sub->menu, -1, "Can't set submenu to self!");
	RETURN_VALUE_IF_MSG([md_sub->menu supermenu], -1, "Can't set submenu to menu that is already a submenu of some other menu!");

	NSMenuItem *menu_item;
	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	if (in_index < 0) {
		in_index = item_start + item_count;
	} else {
		in_index += item_start;
		in_index = CLAMP(in_index, item_start, item_start + item_count);
	}
	menu_item = [md->menu insertItemWithTitle:[NSString stringWithUTF8String:in_label.utf8().get_data()] action:nil keyEquivalent:@"" atIndex:in_index];

	OrblitMenuItem *obj = [[OrblitMenuItem alloc] init];
	obj->meta = in_tag;
	[menu_item setRepresentedObject:obj];

	[md_sub->menu setTitle:[NSString stringWithUTF8String:in_label.utf8().get_data()]];
	[md->menu setSubmenu:md_sub->menu forItem:menu_item];
	_update_align(md);

	return in_index - item_start;
}

NSMenuItem *NativeMenuMacOS::_menu_add_item(NSMenu *in_menu, const String &in_label, Key in_accel, int in_index, int *out_out) {
	if (in_menu) {
		String keycode = KeyMappingMacOS::keycode_get_native_string(in_accel & KeyModifierMask::CODE_MASK);
		NSMenuItem *menu_item;
		int item_start = _get_system_menu_start(in_menu);
		int item_count = _get_system_menu_count(in_menu);
		if (in_index < 0) {
			in_index = item_start + item_count;
		} else {
			in_index += item_start;
			in_index = CLAMP(in_index, item_start, item_start + item_count);
		}
		menu_item = [in_menu insertItemWithTitle:[NSString stringWithUTF8String:in_label.utf8().get_data()] action:@selector(globalMenuCallback:) keyEquivalent:[NSString stringWithUTF8String:keycode.utf8().get_data()] atIndex:in_index];
		*out_out = in_index - item_start;
		return menu_item;
	}
	return nullptr;
}

int NativeMenuMacOS::add_item(const RID &in_rid, const String &in_label, const Callable &in_callback, const Callable &in_key_callback, const Variant &in_tag, Key in_accel, int in_index) {
	MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, -1);

	int out = -1;
	NSMenuItem *menu_item = _menu_add_item(md->menu, in_label, in_accel, in_index, &out);
	if (menu_item) {
		OrblitMenuItem *obj = [[OrblitMenuItem alloc] init];
		obj->callback = in_callback;
		obj->key_callback = in_key_callback;
		obj->meta = in_tag;
		obj->accel = in_accel;
		[menu_item setKeyEquivalentModifierMask:KeyMappingMacOS::keycode_get_native_mask(in_accel)];
		[menu_item setRepresentedObject:obj];
		_update_align(md);
	}
	return out;
}

int NativeMenuMacOS::add_check_item(const RID &in_rid, const String &in_label, const Callable &in_callback, const Callable &in_key_callback, const Variant &in_tag, Key in_accel, int in_index) {
	MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, -1);

	int out = -1;
	NSMenuItem *menu_item = _menu_add_item(md->menu, in_label, in_accel, in_index, &out);
	if (menu_item) {
		OrblitMenuItem *obj = [[OrblitMenuItem alloc] init];
		obj->callback = in_callback;
		obj->key_callback = in_key_callback;
		obj->meta = in_tag;
		obj->checkable_type = CHECKABLE_TYPE_CHECK_BOX;
		obj->accel = in_accel;
		[menu_item setKeyEquivalentModifierMask:KeyMappingMacOS::keycode_get_native_mask(in_accel)];
		[menu_item setRepresentedObject:obj];
		_update_align(md);
	}
	return out;
}

int NativeMenuMacOS::add_icon_item(const RID &in_rid, const Ref<Texture2D> &in_icon, const String &in_label, const Callable &in_callback, const Callable &in_key_callback, const Variant &in_tag, Key in_accel, int in_index) {
	MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, -1);

	int out = -1;
	NSMenuItem *menu_item = _menu_add_item(md->menu, in_label, in_accel, in_index, &out);
	if (menu_item) {
		OrblitMenuItem *obj = [[OrblitMenuItem alloc] init];
		obj->callback = in_callback;
		obj->key_callback = in_key_callback;
		obj->meta = in_tag;
		obj->accel = in_accel;
		DisplaySystemMacOS *ds = (DisplaySystemMacOS *)DisplaySystem::get_singleton();
		if (ds && in_icon.is_valid() && in_icon->get_width() > 0 && in_icon->get_height() > 0 && in_icon->get_image().is_valid()) {
			obj->img = in_icon->get_image();
			obj->img = obj->img->duplicate();
			if (obj->img->is_compressed()) {
				obj->img->decompress();
			}
			NSImage *image = ds->_convert_to_nsimg(obj->img);
			[image setSize:NSMakeSize(16, 16)];
			[menu_item setImage:image];
#if (__MAC_OS_X_VERSION_MAX_ALLOWED < 270000)
			if ([menu_item respondsToSelector:@selector(preferredImageVisibility)]) {
				[menu_item setValue:@(1) forKey:@"preferredImageVisibility"];
			}
#else
			if (@available(macOS 27.0, *)) {
				menu_item.preferredImageVisibility = NSMenuItemImageVisibilityVisible;
			}
#endif
		}
		[menu_item setKeyEquivalentModifierMask:KeyMappingMacOS::keycode_get_native_mask(in_accel)];
		[menu_item setRepresentedObject:obj];
		_update_align(md);
	}
	return out;
}

int NativeMenuMacOS::add_icon_check_item(const RID &in_rid, const Ref<Texture2D> &in_icon, const String &in_label, const Callable &in_callback, const Callable &in_key_callback, const Variant &in_tag, Key in_accel, int in_index) {
	MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, -1);

	int out = -1;
	NSMenuItem *menu_item = _menu_add_item(md->menu, in_label, in_accel, in_index, &out);
	if (menu_item) {
		OrblitMenuItem *obj = [[OrblitMenuItem alloc] init];
		obj->callback = in_callback;
		obj->key_callback = in_key_callback;
		obj->meta = in_tag;
		obj->checkable_type = CHECKABLE_TYPE_CHECK_BOX;
		obj->accel = in_accel;
		DisplaySystemMacOS *ds = (DisplaySystemMacOS *)DisplaySystem::get_singleton();
		if (ds && in_icon.is_valid() && in_icon->get_width() > 0 && in_icon->get_height() > 0 && in_icon->get_image().is_valid()) {
			obj->img = in_icon->get_image();
			obj->img = obj->img->duplicate();
			if (obj->img->is_compressed()) {
				obj->img->decompress();
			}
			NSImage *image = ds->_convert_to_nsimg(obj->img);
			[image setSize:NSMakeSize(16, 16)];
			[menu_item setImage:image];
#if (__MAC_OS_X_VERSION_MAX_ALLOWED < 270000)
			if ([menu_item respondsToSelector:@selector(preferredImageVisibility)]) {
				[menu_item setValue:@(1) forKey:@"preferredImageVisibility"];
			}
#else
			if (@available(macOS 27.0, *)) {
				menu_item.preferredImageVisibility = NSMenuItemImageVisibilityVisible;
			}
#endif
		}
		[menu_item setKeyEquivalentModifierMask:KeyMappingMacOS::keycode_get_native_mask(in_accel)];
		[menu_item setRepresentedObject:obj];
		_update_align(md);
	}
	return out;
}

int NativeMenuMacOS::add_radio_check_item(const RID &in_rid, const String &in_label, const Callable &in_callback, const Callable &in_key_callback, const Variant &in_tag, Key in_accel, int in_index) {
	MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, -1);

	int out = -1;
	NSMenuItem *menu_item = _menu_add_item(md->menu, in_label, in_accel, in_index, &out);
	if (menu_item) {
		OrblitMenuItem *obj = [[OrblitMenuItem alloc] init];
		obj->callback = in_callback;
		obj->key_callback = in_key_callback;
		obj->meta = in_tag;
		obj->checkable_type = CHECKABLE_TYPE_RADIO_BUTTON;
		obj->accel = in_accel;
		[menu_item setKeyEquivalentModifierMask:KeyMappingMacOS::keycode_get_native_mask(in_accel)];
		[menu_item setRepresentedObject:obj];
		_update_align(md);
	}
	return out;
}

int NativeMenuMacOS::add_icon_radio_check_item(const RID &in_rid, const Ref<Texture2D> &in_icon, const String &in_label, const Callable &in_callback, const Callable &in_key_callback, const Variant &in_tag, Key in_accel, int in_index) {
	MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, -1);

	int out = -1;
	NSMenuItem *menu_item = _menu_add_item(md->menu, in_label, in_accel, in_index, &out);
	if (menu_item) {
		OrblitMenuItem *obj = [[OrblitMenuItem alloc] init];
		obj->callback = in_callback;
		obj->key_callback = in_key_callback;
		obj->meta = in_tag;
		obj->checkable_type = CHECKABLE_TYPE_RADIO_BUTTON;
		obj->accel = in_accel;
		DisplaySystemMacOS *ds = (DisplaySystemMacOS *)DisplaySystem::get_singleton();
		if (ds && in_icon.is_valid() && in_icon->get_width() > 0 && in_icon->get_height() > 0 && in_icon->get_image().is_valid()) {
			obj->img = in_icon->get_image();
			obj->img = obj->img->duplicate();
			if (obj->img->is_compressed()) {
				obj->img->decompress();
			}
			NSImage *image = ds->_convert_to_nsimg(obj->img);
			[image setSize:NSMakeSize(16, 16)];
			[menu_item setImage:image];
#if (__MAC_OS_X_VERSION_MAX_ALLOWED < 270000)
			if ([menu_item respondsToSelector:@selector(preferredImageVisibility)]) {
				[menu_item setValue:@(1) forKey:@"preferredImageVisibility"];
			}
#else
			if (@available(macOS 27.0, *)) {
				menu_item.preferredImageVisibility = NSMenuItemImageVisibilityVisible;
			}
#endif
		}
		[menu_item setKeyEquivalentModifierMask:KeyMappingMacOS::keycode_get_native_mask(in_accel)];
		[menu_item setRepresentedObject:obj];
		_update_align(md);
	}
	return out;
}

int NativeMenuMacOS::add_multistate_item(const RID &in_rid, const String &in_label, int in_max_states, int in_default_state, const Callable &in_callback, const Callable &in_key_callback, const Variant &in_tag, Key in_accel, int in_index) {
	MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, -1);

	int out = -1;
	NSMenuItem *menu_item = _menu_add_item(md->menu, in_label, in_accel, in_index, &out);
	if (menu_item) {
		OrblitMenuItem *obj = [[OrblitMenuItem alloc] init];
		obj->callback = in_callback;
		obj->key_callback = in_key_callback;
		obj->meta = in_tag;
		obj->max_states = in_max_states;
		obj->state = in_default_state;
		obj->accel = in_accel;
		[menu_item setKeyEquivalentModifierMask:KeyMappingMacOS::keycode_get_native_mask(in_accel)];
		[menu_item setRepresentedObject:obj];
		_update_align(md);
	}
	return out;
}

int NativeMenuMacOS::add_separator(const RID &in_rid, int in_index) {
	MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, -1);

	if (md->menu == [NSApp mainMenu]) { // Do not add separators into main menu.
		return -1;
	}
	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	if (in_index < 0) {
		in_index = item_start + item_count;
	} else {
		in_index += item_start;
		in_index = CLAMP(in_index, item_start, item_start + item_count);
	}
	[md->menu insertItem:[NSMenuItem separatorItem] atIndex:in_index];
	return in_index - item_start;
}

int NativeMenuMacOS::find_item_index_with_text(const RID &in_rid, const String &in_text) const {
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, -1);

	int item_start = _get_system_menu_start(md->menu);
	int index = [md->menu indexOfItemWithTitle:[NSString stringWithUTF8String:in_text.utf8().get_data()]];
	if (index >= 0) {
		return index - item_start;
	}
	return -1;
}

int NativeMenuMacOS::find_item_index_with_tag(const RID &in_rid, const Variant &in_tag) const {
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, -1);

	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	for (NSInteger i = item_start; i < item_start + item_count; i++) {
		const NSMenuItem *menu_item = [md->menu itemAtIndex:i];
		if (menu_item) {
			const OrblitMenuItem *obj = [menu_item representedObject];
			if (obj && obj->meta == in_tag) {
				return i - item_start;
			}
		}
	}
	return -1;
}

bool NativeMenuMacOS::is_item_checked(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, false);

	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, false);

	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_VALUE_IF(in_idx_arg >= item_start + item_count, false);
	const NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		const OrblitMenuItem *obj = [menu_item representedObject];
		if (obj) {
			return obj->checked;
		}
	}
	return false;
}

bool NativeMenuMacOS::is_item_indeterminate(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, false);

	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, false);

	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_VALUE_IF(in_idx_arg >= item_start + item_count, false);
	const NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		const OrblitMenuItem *obj = [menu_item representedObject];
		if (obj) {
			return obj->indeterminate;
		}
	}
	return false;
}

bool NativeMenuMacOS::is_item_checkable(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, false);

	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, false);

	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_VALUE_IF(in_idx_arg >= item_start + item_count, false);
	const NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		OrblitMenuItem *obj = [menu_item representedObject];
		if (obj) {
			return obj->checkable_type == CHECKABLE_TYPE_CHECK_BOX;
		}
	}
	return false;
}

bool NativeMenuMacOS::is_item_radio_checkable(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, false);

	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, false);

	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_VALUE_IF(in_idx_arg >= item_start + item_count, false);
	const NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		OrblitMenuItem *obj = [menu_item representedObject];
		if (obj) {
			return obj->checkable_type == CHECKABLE_TYPE_RADIO_BUTTON;
		}
	}
	return false;
}

Callable NativeMenuMacOS::get_item_callback(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, Callable());

	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, Callable());

	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_VALUE_IF(in_idx_arg >= item_start + item_count, Callable());
	const NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		OrblitMenuItem *obj = [menu_item representedObject];
		if (obj) {
			return obj->callback;
		}
	}
	return Callable();
}

Callable NativeMenuMacOS::get_item_key_callback(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, Callable());

	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, Callable());

	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_VALUE_IF(in_idx_arg >= item_start + item_count, Callable());
	const NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		OrblitMenuItem *obj = [menu_item representedObject];
		if (obj) {
			return obj->key_callback;
		}
	}
	return Callable();
}

Variant NativeMenuMacOS::get_item_tag(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, Variant());

	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, Variant());

	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_VALUE_IF(in_idx_arg >= item_start + item_count, Variant());
	const NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		OrblitMenuItem *obj = [menu_item representedObject];
		if (obj) {
			return obj->meta;
		}
	}
	return Variant();
}

String NativeMenuMacOS::get_item_text(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, String());

	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, String());

	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_VALUE_IF(in_idx_arg >= item_start + item_count, String());
	const NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		return String::utf8([[menu_item title] UTF8String]);
	}
	return String();
}

RID NativeMenuMacOS::get_item_submenu(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, RID());

	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, RID());

	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_VALUE_IF(in_idx_arg >= item_start + item_count, RID());
	const NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		NSMenu *sub_menu = [menu_item submenu];
		if (sub_menu && menu_lookup.has(sub_menu)) {
			return menu_lookup[sub_menu];
		}
	}
	return RID();
}

Key NativeMenuMacOS::get_item_accelerator(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, Key::NONE);

	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, Key::NONE);

	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_VALUE_IF(in_idx_arg >= item_start + item_count, Key::NONE);
	const NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		String ret = String::utf8([[menu_item keyEquivalent] UTF8String]);
		Key keycode = find_keycode(ret);
		NSUInteger mask = [menu_item keyEquivalentModifierMask];
		if (mask & NSEventModifierFlagControl) {
			keycode |= KeyModifierMask::CTRL;
		}
		if (mask & NSEventModifierFlagOption) {
			keycode |= KeyModifierMask::ALT;
		}
		if (mask & NSEventModifierFlagShift) {
			keycode |= KeyModifierMask::SHIFT;
		}
		if (mask & NSEventModifierFlagCommand) {
			keycode |= KeyModifierMask::META;
		}
		if (mask & NSEventModifierFlagNumericPad) {
			keycode |= KeyModifierMask::KPAD;
		}
		return keycode;
	}
	return Key::NONE;
}

bool NativeMenuMacOS::is_item_disabled(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, false);

	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, false);

	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_VALUE_IF(in_idx_arg >= item_start + item_count, false);
	const NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		return ![menu_item isEnabled];
	}
	return false;
}

bool NativeMenuMacOS::is_item_hidden(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, false);

	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, false);

	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_VALUE_IF(in_idx_arg >= item_start + item_count, false);
	const NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		return [menu_item isHidden];
	}
	return false;
}

String NativeMenuMacOS::get_item_tooltip(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, String());

	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, String());

	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_VALUE_IF(in_idx_arg >= item_start + item_count, String());
	const NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		return String::utf8([[menu_item toolTip] UTF8String]);
	}
	return String();
}

int NativeMenuMacOS::get_item_state(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, 0);

	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, 0);

	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_VALUE_IF(in_idx_arg >= item_start + item_count, 0);
	const NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		OrblitMenuItem *obj = [menu_item representedObject];
		if (obj) {
			return obj->state;
		}
	}
	return 0;
}

int NativeMenuMacOS::get_item_max_states(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, 0);

	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, 0);

	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_VALUE_IF(in_idx_arg >= item_start + item_count, 0);
	const NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		OrblitMenuItem *obj = [menu_item representedObject];
		if (obj) {
			return obj->max_states;
		}
	}
	return 0;
}

Ref<Texture2D> NativeMenuMacOS::get_item_icon(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, Ref<Texture2D>());

	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, Ref<Texture2D>());

	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_VALUE_IF(in_idx_arg >= item_start + item_count, Ref<Texture2D>());
	const NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		OrblitMenuItem *obj = [menu_item representedObject];
		if (obj) {
			if (obj->img.is_valid()) {
				return ImageTexture::create_from_image(obj->img);
			}
		}
	}
	return Ref<Texture2D>();
}

int NativeMenuMacOS::get_item_indentation_level(const RID &in_rid, int in_idx_arg) const {
	RETURN_VALUE_IF(in_idx_arg < 0, 0);

	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, 0);

	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_VALUE_IF(in_idx_arg >= item_start + item_count, 0);
	const NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		return [menu_item indentationLevel];
	}
	return 0;
}

void NativeMenuMacOS::set_item_checked(const RID &in_rid, int in_idx_arg, bool in_checked) {
	RETURN_IF(in_idx_arg < 0);

	MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_IF(in_idx_arg >= item_start + item_count);
	NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		OrblitMenuItem *obj = [menu_item representedObject];
		if (obj) {
			obj->checked = in_checked;
			obj->indeterminate = false;
			if (in_checked) {
				[menu_item setState:NSControlStateValueOn];
			} else {
				[menu_item setState:NSControlStateValueOff];
			}
		}
	}
}

void NativeMenuMacOS::set_item_indeterminate(const RID &in_rid, int in_idx_arg, bool in_indeterminate) {
	RETURN_IF(in_idx_arg < 0);

	MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_IF(in_idx_arg >= item_start + item_count);
	NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		OrblitMenuItem *obj = [menu_item representedObject];
		if (obj) {
			obj->indeterminate = in_indeterminate;
			obj->checked = false;
			if (in_indeterminate) {
				[menu_item setState:NSControlStateValueMixed];
			} else {
				[menu_item setState:NSControlStateValueOff];
			}
		}
	}
}

void NativeMenuMacOS::set_item_checkable(const RID &in_rid, int in_idx_arg, bool in_checkable) {
	RETURN_IF(in_idx_arg < 0);

	MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_IF(in_idx_arg >= item_start + item_count);
	NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		OrblitMenuItem *obj = [menu_item representedObject];
		RETURN_IF_NULL(obj);
		obj->checkable_type = (in_checkable) ? CHECKABLE_TYPE_CHECK_BOX : CHECKABLE_TYPE_NONE;
	}
}

void NativeMenuMacOS::set_item_radio_checkable(const RID &in_rid, int in_idx_arg, bool in_checkable) {
	RETURN_IF(in_idx_arg < 0);

	MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_IF(in_idx_arg >= item_start + item_count);
	NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		OrblitMenuItem *obj = [menu_item representedObject];
		RETURN_IF_NULL(obj);
		obj->checkable_type = (in_checkable) ? CHECKABLE_TYPE_RADIO_BUTTON : CHECKABLE_TYPE_NONE;
	}
}

void NativeMenuMacOS::set_item_callback(const RID &in_rid, int in_idx_arg, const Callable &in_callback) {
	RETURN_IF(in_idx_arg < 0);

	MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_IF(in_idx_arg >= item_start + item_count);
	NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		OrblitMenuItem *obj = [menu_item representedObject];
		RETURN_IF_NULL(obj);
		obj->callback = in_callback;
	}
}

void NativeMenuMacOS::set_item_key_callback(const RID &in_rid, int in_idx_arg, const Callable &in_key_callback) {
	RETURN_IF(in_idx_arg < 0);

	MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_IF(in_idx_arg >= item_start + item_count);
	NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		OrblitMenuItem *obj = [menu_item representedObject];
		RETURN_IF_NULL(obj);
		obj->key_callback = in_key_callback;
	}
}

void NativeMenuMacOS::set_item_hover_callbacks(const RID &in_rid, int in_idx_arg, const Callable &in_callback) {
	RETURN_IF(in_idx_arg < 0);

	MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_IF(in_idx_arg >= item_start + item_count);
	NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		OrblitMenuItem *obj = [menu_item representedObject];
		RETURN_IF_NULL(obj);
		obj->hover_callback = in_callback;
	}
}

void NativeMenuMacOS::set_item_tag(const RID &in_rid, int in_idx_arg, const Variant &in_tag) {
	RETURN_IF(in_idx_arg < 0);

	MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_IF(in_idx_arg >= item_start + item_count);
	NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		OrblitMenuItem *obj = [menu_item representedObject];
		RETURN_IF_NULL(obj);
		obj->meta = in_tag;
	}
}

void NativeMenuMacOS::set_item_text(const RID &in_rid, int in_idx_arg, const String &in_text) {
	RETURN_IF(in_idx_arg < 0);

	MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_IF(in_idx_arg >= item_start + item_count);
	NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		[menu_item setTitle:[NSString stringWithUTF8String:in_text.utf8().get_data()]];
		NSMenu *sub_menu = [menu_item submenu];
		if (sub_menu) {
			[sub_menu setTitle:[NSString stringWithUTF8String:in_text.utf8().get_data()]];
		}
	}
}

void NativeMenuMacOS::set_item_submenu(const RID &in_rid, int in_idx_arg, const RID &in_submenu_rid) {
	RETURN_IF(in_idx_arg < 0);

	MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);

	if (in_submenu_rid.is_valid()) {
		MenuData *md_sub = menus.get_or_null(in_submenu_rid);
		RETURN_IF_NULL(md_sub);
		RETURN_IF_MSG(md->menu == md_sub->menu, "Can't set submenu to self!");
		RETURN_IF_MSG([md_sub->menu supermenu], "Can't set submenu to menu that is already a submenu of some other menu!");

		int item_start = _get_system_menu_start(md->menu);
		int item_count = _get_system_menu_count(md->menu);
		in_idx_arg += item_start;
		RETURN_IF(in_idx_arg >= item_start + item_count);
		NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
		if (menu_item) {
			[md->menu setSubmenu:md_sub->menu forItem:menu_item];
			[menu_item setAction:nil];
			[menu_item setKeyEquivalent:@""];
		}
	} else {
		int item_start = _get_system_menu_start(md->menu);
		int item_count = _get_system_menu_count(md->menu);
		in_idx_arg += item_start;
		RETURN_IF(in_idx_arg >= item_start + item_count);
		NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
		if (menu_item) {
			if ([menu_item submenu] && _is_menu_opened([menu_item submenu])) {
				PRINT_ERROR("Can't remove open menu!");
				return;
			}
			OrblitMenuItem *obj = [menu_item representedObject];
			if (obj) {
				String keycode = KeyMappingMacOS::keycode_get_native_string(obj->accel & KeyModifierMask::CODE_MASK);
				[md->menu setSubmenu:nil forItem:menu_item];
				[menu_item setAction:@selector(globalMenuCallback:)];
				[menu_item setKeyEquivalent:[NSString stringWithUTF8String:keycode.utf8().get_data()]];
			}
		}
	}
}

void NativeMenuMacOS::set_item_accelerator(const RID &in_rid, int in_idx_arg, Key in_keycode) {
	RETURN_IF(in_idx_arg < 0);

	MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_IF(in_idx_arg >= item_start + item_count);
	NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		OrblitMenuItem *obj = [menu_item representedObject];
		if (obj) {
			obj->accel = in_keycode;
			NSMenu *sub_menu = [menu_item submenu];
			if (!sub_menu) {
				if (in_keycode == Key::NONE) {
					[menu_item setKeyEquivalent:@""];
				} else {
					[menu_item setKeyEquivalentModifierMask:KeyMappingMacOS::keycode_get_native_mask(in_keycode)];
					String keycode = KeyMappingMacOS::keycode_get_native_string(in_keycode & KeyModifierMask::CODE_MASK);
					[menu_item setKeyEquivalent:[NSString stringWithUTF8String:keycode.utf8().get_data()]];
				}
			}
		}
	}
}

void NativeMenuMacOS::set_item_disabled(const RID &in_rid, int in_idx_arg, bool in_disabled) {
	RETURN_IF(in_idx_arg < 0);

	MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_IF(in_idx_arg >= item_start + item_count);
	NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		OrblitMenuItem *obj = [menu_item representedObject];
		if (obj) {
			obj->enabled = !in_disabled;
			[menu_item setEnabled:(!in_disabled)];
		}
	}
}

void NativeMenuMacOS::set_item_hidden(const RID &in_rid, int in_idx_arg, bool in_hidden) {
	RETURN_IF(in_idx_arg < 0);

	MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_IF(in_idx_arg >= item_start + item_count);
	NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		[menu_item setHidden:in_hidden];
	}
}

void NativeMenuMacOS::set_item_tooltip(const RID &in_rid, int in_idx_arg, const String &in_tooltip) {
	RETURN_IF(in_idx_arg < 0);

	MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_IF(in_idx_arg >= item_start + item_count);
	NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		[menu_item setToolTip:[NSString stringWithUTF8String:in_tooltip.utf8().get_data()]];
	}
}

void NativeMenuMacOS::set_item_state(const RID &in_rid, int in_idx_arg, int in_state_arg) {
	RETURN_IF(in_idx_arg < 0);

	MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_IF(in_idx_arg >= item_start + item_count);
	NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		OrblitMenuItem *obj = [menu_item representedObject];
		RETURN_IF_NULL(obj);
		obj->state = in_state_arg;
	}
}

void NativeMenuMacOS::set_item_max_states(const RID &in_rid, int in_idx_arg, int in_max_states) {
	RETURN_IF(in_idx_arg < 0);

	MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_IF(in_idx_arg >= item_start + item_count);
	NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		OrblitMenuItem *obj = [menu_item representedObject];
		RETURN_IF_NULL(obj);
		obj->max_states = in_max_states;
	}
}

void NativeMenuMacOS::set_item_icon(const RID &in_rid, int in_idx_arg, const Ref<Texture2D> &in_icon) {
	RETURN_IF(in_idx_arg < 0);

	MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_IF(in_idx_arg >= item_start + item_count);
	NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		OrblitMenuItem *obj = [menu_item representedObject];
		RETURN_IF_NULL(obj);
		DisplaySystemMacOS *ds = (DisplaySystemMacOS *)DisplaySystem::get_singleton();
		if (ds && in_icon.is_valid() && in_icon->get_width() > 0 && in_icon->get_height() > 0 && in_icon->get_image().is_valid()) {
			obj->img = in_icon->get_image();
			obj->img = obj->img->duplicate();
			if (obj->img->is_compressed()) {
				obj->img->decompress();
			}
			NSImage *image = ds->_convert_to_nsimg(obj->img);
			[image setSize:NSMakeSize(16, 16)];
			[menu_item setImage:image];
#if (__MAC_OS_X_VERSION_MAX_ALLOWED < 270000)
			if ([menu_item respondsToSelector:@selector(preferredImageVisibility)]) {
				[menu_item setValue:@(1) forKey:@"preferredImageVisibility"];
			}
#else
			if (@available(macOS 27.0, *)) {
				menu_item.preferredImageVisibility = NSMenuItemImageVisibilityVisible;
			}
#endif
		} else {
			obj->img = Ref<Image>();
			[menu_item setImage:nil];
		}
		_update_align(md);
	}
}

void NativeMenuMacOS::set_item_indentation_level(const RID &in_rid, int in_idx_arg, int in_level) {
	RETURN_IF(in_idx_arg < 0);

	MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_IF(in_idx_arg >= item_start + item_count);
	NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if (menu_item) {
		OrblitMenuItem *obj = [menu_item representedObject];
		if (obj) {
			obj->indent = in_level;
			_update_align(md);
		}
	}
}

int NativeMenuMacOS::set_item_index(const RID &in_rid, int in_idx_arg, int in_target_idx) {
	RETURN_VALUE_IF(in_idx_arg < 0, -1);

	MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, -1);
	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_VALUE_IF(in_idx_arg >= item_start + item_count, -1);
	RETURN_VALUE_IF_BAD_INDEX(in_target_idx, item_count, -1);
	in_target_idx += item_start;

	NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if ([menu_item submenu] && _is_menu_opened([menu_item submenu])) {
		RETURN_VALUE_AFTER_ERROR_MSG(-1, "Can't move open menu!");
	}
	if (menu_item) {
		[md->menu removeItemAtIndex:in_idx_arg];
		[md->menu insertItem:menu_item atIndex:in_target_idx];
	}
	return in_target_idx - item_start;
}

int NativeMenuMacOS::get_item_count(const RID &in_rid) const {
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, 0);

	return _get_system_menu_count(md->menu);
}

bool NativeMenuMacOS::is_system_menu(const RID &in_rid) const {
	const MenuData *md = menus.get_or_null(in_rid);
	RETURN_VALUE_IF_NULL(md, false);

	return md->is_system;
}

void NativeMenuMacOS::remove_item(const RID &in_rid, int in_idx_arg) {
	RETURN_IF(in_idx_arg < 0);

	MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	int item_start = _get_system_menu_start(md->menu);
	int item_count = _get_system_menu_count(md->menu);
	in_idx_arg += item_start;
	RETURN_IF(in_idx_arg >= item_start + item_count);
	NSMenuItem *menu_item = [md->menu itemAtIndex:in_idx_arg];
	if ([menu_item submenu] && _is_menu_opened([menu_item submenu])) {
		PRINT_ERROR("Can't remove open menu!");
		return;
	}
	[md->menu removeItemAtIndex:in_idx_arg];
	_update_align(md);
}

void NativeMenuMacOS::clear(const RID &in_rid) {
	MenuData *md = menus.get_or_null(in_rid);
	RETURN_IF_NULL(md);
	RETURN_IF_MSG(_is_menu_opened(md->menu), "Can't remove open menu!");

	if (in_rid == application_menu || in_rid == window_menu || in_rid == help_menu) {
		int start = _get_system_menu_start(md->menu);
		int count = _get_system_menu_count(md->menu);
		for (int i = start + count - 1; i >= start; i--) {
			[md->menu removeItemAtIndex:i];
		}
	} else {
		[md->menu removeAllItems];
	}

	if (in_rid == main_menu) {
		// Restore Apple, Window and Help menu.
		MenuData *md_app = menus.get_or_null(application_menu);
		if (md_app) {
			NSMenuItem *menu_item = [md->menu addItemWithTitle:@"" action:nil keyEquivalent:@""];
			[md->menu setSubmenu:md_app->menu forItem:menu_item];
		}
		MenuData *md_win = menus.get_or_null(window_menu);
		if (md_win) {
			NSMenuItem *menu_item = [md->menu addItemWithTitle:@"Window" action:nil keyEquivalent:@""];
			[md->menu setSubmenu:md_win->menu forItem:menu_item];
		}
		MenuData *md_hlp = menus.get_or_null(help_menu);
		if (md_hlp) {
			NSMenuItem *menu_item = [md->menu addItemWithTitle:@"Help" action:nil keyEquivalent:@""];
			[md->menu setSubmenu:md_hlp->menu forItem:menu_item];
		}
	}
}

NativeMenuMacOS::NativeMenuMacOS() {}

NativeMenuMacOS::~NativeMenuMacOS() {
	if (main_menu.is_valid()) {
		MenuData *md = menus.get_or_null(main_menu);
		if (md) {
			clear(main_menu);
			menus.free(main_menu);
			menu_lookup.erase(md->menu);
			md->menu = nullptr;
			main_menu_ns = nullptr;
			heap_delete(md);
		}
	}
	if (application_menu.is_valid()) {
		MenuData *md = menus.get_or_null(application_menu);
		if (md) {
			clear(application_menu);
			menus.free(application_menu);
			menu_lookup.erase(md->menu);
			md->menu = nullptr;
			application_menu_ns = nullptr;
			heap_delete(md);
		}
	}
	if (window_menu.is_valid()) {
		MenuData *md = menus.get_or_null(window_menu);
		if (md) {
			clear(window_menu);
			menus.free(window_menu);
			menu_lookup.erase(md->menu);
			md->menu = nullptr;
			window_menu_ns = nullptr;
			heap_delete(md);
		}
	}
	if (help_menu.is_valid()) {
		MenuData *md = menus.get_or_null(help_menu);
		if (md) {
			clear(help_menu);
			menus.free(help_menu);
			menu_lookup.erase(md->menu);
			md->menu = nullptr;
			help_menu_ns = nullptr;
			heap_delete(md);
		}
	}
	if (dock_menu.is_valid()) {
		MenuData *md = menus.get_or_null(dock_menu);
		if (md) {
			clear(dock_menu);
			menus.free(dock_menu);
			menu_lookup.erase(md->menu);
			md->menu = nullptr;
			dock_menu_ns = nullptr;
			heap_delete(md);
		}
	}
}
