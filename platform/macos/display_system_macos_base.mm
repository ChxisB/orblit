/**************************************************************************/
/*  display_system_macos_base.mm                                          */

#import "display_system_macos_base.h"

#import "application_delegate.h"
#import "key_mapping_macos.h"
#import "tts_macos.h"

#include "backends/png/png_driver_common.h"
#include "core/config/project_settings.h"
#include "core/os/main_loop.h"
#include "core/os/os.h"

#if defined(RD_ENABLED)
#include "systems/rendering/rendering_context_driver.h"
#include "systems/rendering/rendering_device.h"
#endif

#import <Carbon/Carbon.h>

void DisplaySystemMacOSBase::_mouse_update_mode() {
	DisplaySystemEnums::MouseMode wanted_mouse_mode = mouse_mode_override_enabled
			? mouse_mode_override
			: mouse_mode_base;

	if (wanted_mouse_mode == mouse_mode) {
		return;
	}

	DisplaySystemEnums::MouseMode prev_mode = mouse_mode;
	mouse_mode = wanted_mouse_mode;
	_mouse_apply_mode(prev_mode, wanted_mouse_mode);
}

void DisplaySystemMacOSBase::mouse_set_mode(DisplaySystemEnums::MouseMode in_mode) {
	RETURN_IF_BAD_INDEX(in_mode, DisplaySystemEnums::MouseMode::MOUSE_MODE_MAX);
	if (in_mode == mouse_mode_base) {
		return;
	}
	mouse_mode_base = in_mode;
	_mouse_update_mode();
}

DisplaySystemEnums::MouseMode DisplaySystemMacOSBase::mouse_get_mode() const {
	return mouse_mode;
}

void DisplaySystemMacOSBase::mouse_set_mode_override(DisplaySystemEnums::MouseMode in_mode) {
	RETURN_IF_BAD_INDEX(in_mode, DisplaySystemEnums::MouseMode::MOUSE_MODE_MAX);
	if (in_mode == mouse_mode_override) {
		return;
	}
	mouse_mode_override = in_mode;
	_mouse_update_mode();
}

DisplaySystemEnums::MouseMode DisplaySystemMacOSBase::mouse_get_mode_override() const {
	return mouse_mode_override;
}

void DisplaySystemMacOSBase::mouse_set_mode_override_enabled(bool in_override_enabled) {
	if (in_override_enabled == mouse_mode_override_enabled) {
		return;
	}
	mouse_mode_override_enabled = in_override_enabled;
	_mouse_update_mode();
}

bool DisplaySystemMacOSBase::mouse_is_mode_override_enabled() const {
	return mouse_mode_override_enabled;
}

void DisplaySystemMacOSBase::clipboard_set(const String &in_text) {
	_THREAD_SAFE_METHOD_

	NSString *copiedString = [NSString stringWithUTF8String:in_text.utf8().get_data()];
	NSArray *copiedStringArray = [NSArray arrayWithObject:copiedString];

	NSPasteboard *pasteboard = [NSPasteboard generalPasteboard];
	[pasteboard clearContents];
	[pasteboard writeObjects:copiedStringArray];
}

String DisplaySystemMacOSBase::clipboard_get() const {
	_THREAD_SAFE_METHOD_

	NSPasteboard *pasteboard = [NSPasteboard generalPasteboard];
	NSArray *classArray = [NSArray arrayWithObject:[NSString class]];
	NSDictionary *options = [NSDictionary dictionary];

	BOOL ok = [pasteboard canReadObjectForClasses:classArray options:options];

	if (!ok) {
		return "";
	}

	NSArray *objectsToPaste = [pasteboard readObjectsForClasses:classArray options:options];
	if (!objectsToPaste || [objectsToPaste count] < 1) {
		return "";
	}
	NSString *string = [objectsToPaste objectAtIndex:0];

	String ret;
	ret.append_utf8([string UTF8String]);
	return ret;
}

Ref<Image> DisplaySystemMacOSBase::clipboard_get_image() const {
	Ref<Image> image;
	NSPasteboard *pasteboard = [NSPasteboard generalPasteboard];
	NSString *result = [pasteboard availableTypeFromArray:[NSArray arrayWithObjects:NSPasteboardTypeTIFF, NSPasteboardTypePNG, nil]];
	if (!result) {
		return image;
	}
	NSData *data = [pasteboard dataForType:result];
	if (!data) {
		return image;
	}
	NSBitmapImageRep *bitmap = [NSBitmapImageRep imageRepWithData:data];
	NSData *pngData = [bitmap representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
	image.instantiate();
	PNGDriverCommon::png_to_image((const uint8_t *)pngData.bytes, pngData.length, false, image);
	return image;
}

bool DisplaySystemMacOSBase::clipboard_has() const {
	NSPasteboard *pasteboard = [NSPasteboard generalPasteboard];
	NSArray *classArray = [NSArray arrayWithObject:[NSString class]];
	NSDictionary *options = [NSDictionary dictionary];
	return [pasteboard canReadObjectForClasses:classArray options:options];
}

bool DisplaySystemMacOSBase::clipboard_has_image() const {
	NSPasteboard *pasteboard = [NSPasteboard generalPasteboard];
	NSString *result = [pasteboard availableTypeFromArray:[NSArray arrayWithObjects:NSPasteboardTypeTIFF, NSPasteboardTypePNG, nil]];
	return result;
}

CGDirectDisplayID DisplaySystemMacOSBase::_get_display_id_for_screen(NSScreen *in_screen) {
#if __MAC_OS_X_VERSION_MAX_ALLOWED >= 260000
	if (@available(macOS 26.0, *)) {
		return [in_screen CGDirectDisplayID];
	} else {
		return [[in_screen deviceDescription][@"NSScreenNumber"] unsignedIntValue];
	}
#else
	return [[in_screen deviceDescription][@"NSScreenNumber"] unsignedIntValue];
#endif
}

void DisplaySystemMacOSBase::initialize_tts() const {
	const_cast<DisplaySystemMacOSBase *>(this)->tts = [[TTS_MacOS alloc] init];
}

bool DisplaySystemMacOSBase::tts_is_speaking() const {
	if (unlikely(!tts)) {
		initialize_tts();
	}
	RETURN_VALUE_IF_NULL(tts, false);
	return [tts isSpeaking];
}

bool DisplaySystemMacOSBase::tts_is_paused() const {
	if (unlikely(!tts)) {
		initialize_tts();
	}
	RETURN_VALUE_IF_NULL(tts, false);
	return [tts isPaused];
}

TypedArray<Dictionary> DisplaySystemMacOSBase::tts_get_voices() const {
	if (unlikely(!tts)) {
		initialize_tts();
	}
	RETURN_VALUE_IF_NULL(tts, TypedArray<Dictionary>());
	return [tts getVoices];
}

void DisplaySystemMacOSBase::tts_speak(const String &in_text, const String &in_voice, int in_volume, float in_pitch, float in_rate, int64_t in_utterance_id, bool in_interrupt) {
	if (unlikely(!tts)) {
		initialize_tts();
	}
	RETURN_IF_NULL(tts);
	[tts speak:in_text voice:in_voice volume:in_volume pitch:in_pitch rate:in_rate utterance_id:in_utterance_id interrupt:in_interrupt];
}

void DisplaySystemMacOSBase::tts_pause() {
	if (unlikely(!tts)) {
		initialize_tts();
	}
	RETURN_IF_NULL(tts);
	[tts pauseSpeaking];
}

void DisplaySystemMacOSBase::tts_resume() {
	if (unlikely(!tts)) {
		initialize_tts();
	}
	RETURN_IF_NULL(tts);
	[tts resumeSpeaking];
}

void DisplaySystemMacOSBase::tts_stop() {
	if (unlikely(!tts)) {
		initialize_tts();
	}
	RETURN_IF_NULL(tts);
	[tts stopSpeaking];
}

void DisplaySystemMacOSBase::_update_keyboard_layouts() const {
	kbd_layouts.clear();
	current_layout = 0;

	TISInputSourceRef cur_source = TISCopyCurrentKeyboardInputSource();
	NSString *cur_name = (__bridge NSString *)TISGetInputSourceProperty(cur_source, kTISPropertyLocalizedName);
	CFRelease(cur_source);

	// Enum IME layouts.
	NSDictionary *filter_ime = @{ (NSString *)kTISPropertyInputSourceType : (NSString *)kTISTypeKeyboardInputMode };
	NSArray *list_ime = (__bridge NSArray *)TISCreateInputSourceList((__bridge CFDictionaryRef)filter_ime, false);
	for (NSUInteger i = 0; i < [list_ime count]; i++) {
		LayoutInfo ly;
		NSString *name = (__bridge NSString *)TISGetInputSourceProperty((__bridge TISInputSourceRef)[list_ime objectAtIndex:i], kTISPropertyLocalizedName);
		ly.name.append_utf8([name UTF8String]);

		NSArray *langs = (__bridge NSArray *)TISGetInputSourceProperty((__bridge TISInputSourceRef)[list_ime objectAtIndex:i], kTISPropertyInputSourceLanguages);
		ly.code.append_utf8([(NSString *)[langs objectAtIndex:0] UTF8String]);
		kbd_layouts.push_back(ly);

		if ([name isEqualToString:cur_name]) {
			current_layout = kbd_layouts.size() - 1;
		}
	}

	// Enum plain keyboard layouts.
	NSDictionary *filter_kbd = @{ (NSString *)kTISPropertyInputSourceType : (NSString *)kTISTypeKeyboardLayout };
	NSArray *list_kbd = (__bridge NSArray *)TISCreateInputSourceList((__bridge CFDictionaryRef)filter_kbd, false);
	for (NSUInteger i = 0; i < [list_kbd count]; i++) {
		LayoutInfo ly;
		NSString *name = (__bridge NSString *)TISGetInputSourceProperty((__bridge TISInputSourceRef)[list_kbd objectAtIndex:i], kTISPropertyLocalizedName);
		ly.name.append_utf8([name UTF8String]);

		NSArray *langs = (__bridge NSArray *)TISGetInputSourceProperty((__bridge TISInputSourceRef)[list_kbd objectAtIndex:i], kTISPropertyInputSourceLanguages);
		ly.code.append_utf8([(NSString *)[langs objectAtIndex:0] UTF8String]);
		kbd_layouts.push_back(ly);

		if ([name isEqualToString:cur_name]) {
			current_layout = kbd_layouts.size() - 1;
		}
	}

	keyboard_layout_dirty = false;
}

void DisplaySystemMacOSBase::_keyboard_layout_changed(CFNotificationCenterRef center, void *observer, CFStringRef name, const void *object, CFDictionaryRef user_info) {
	DisplaySystemMacOSBase *ds = (DisplaySystemMacOSBase *)DisplaySystem::get_singleton();
	if (ds) {
		ds->keyboard_layout_dirty = true;
	}
}

int DisplaySystemMacOSBase::keyboard_get_layout_count() const {
	if (keyboard_layout_dirty) {
		_update_keyboard_layouts();
	}
	return kbd_layouts.size();
}

void DisplaySystemMacOSBase::keyboard_set_current_layout(int in_index) {
	if (keyboard_layout_dirty) {
		_update_keyboard_layouts();
	}

	RETURN_IF_BAD_INDEX(in_index, kbd_layouts.size());

	NSString *cur_name = [NSString stringWithUTF8String:kbd_layouts[in_index].name.utf8().get_data()];

	NSDictionary *filter_kbd = @{ (NSString *)kTISPropertyInputSourceType : (NSString *)kTISTypeKeyboardLayout };
	NSArray *list_kbd = (__bridge NSArray *)TISCreateInputSourceList((__bridge CFDictionaryRef)filter_kbd, false);
	for (NSUInteger i = 0; i < [list_kbd count]; i++) {
		NSString *name = (__bridge NSString *)TISGetInputSourceProperty((__bridge TISInputSourceRef)[list_kbd objectAtIndex:i], kTISPropertyLocalizedName);
		if ([name isEqualToString:cur_name]) {
			TISSelectInputSource((__bridge TISInputSourceRef)[list_kbd objectAtIndex:i]);
			break;
		}
	}

	NSDictionary *filter_ime = @{ (NSString *)kTISPropertyInputSourceType : (NSString *)kTISTypeKeyboardInputMode };
	NSArray *list_ime = (__bridge NSArray *)TISCreateInputSourceList((__bridge CFDictionaryRef)filter_ime, false);
	for (NSUInteger i = 0; i < [list_ime count]; i++) {
		NSString *name = (__bridge NSString *)TISGetInputSourceProperty((__bridge TISInputSourceRef)[list_ime objectAtIndex:i], kTISPropertyLocalizedName);
		if ([name isEqualToString:cur_name]) {
			TISSelectInputSource((__bridge TISInputSourceRef)[list_ime objectAtIndex:i]);
			break;
		}
	}
}

int DisplaySystemMacOSBase::keyboard_get_current_layout() const {
	if (keyboard_layout_dirty) {
		_update_keyboard_layouts();
	}

	return current_layout;
}

String DisplaySystemMacOSBase::keyboard_get_layout_language(int in_index) const {
	if (keyboard_layout_dirty) {
		_update_keyboard_layouts();
	}

	RETURN_VALUE_IF_BAD_INDEX(in_index, kbd_layouts.size(), "");
	return kbd_layouts[in_index].code;
}

String DisplaySystemMacOSBase::keyboard_get_layout_name(int in_index) const {
	if (keyboard_layout_dirty) {
		_update_keyboard_layouts();
	}

	RETURN_VALUE_IF_BAD_INDEX(in_index, kbd_layouts.size(), "");
	return kbd_layouts[in_index].name;
}

Key DisplaySystemMacOSBase::keyboard_get_keycode_from_physical(Key in_keycode) const {
	if (in_keycode == Key::PAUSE || in_keycode == Key::NONE) {
		return in_keycode;
	}

	Key modifiers = in_keycode & KeyModifierMask::MODIFIER_MASK;
	Key keycode_no_mod = in_keycode & KeyModifierMask::CODE_MASK;
	unsigned int macos_keycode = KeyMappingMacOS::unmap_key(keycode_no_mod);
	return (Key)(KeyMappingMacOS::remap_key(macos_keycode, 0, false) | modifiers);
}

Key DisplaySystemMacOSBase::keyboard_get_label_from_physical(Key in_keycode) const {
	if (in_keycode == Key::PAUSE || in_keycode == Key::NONE) {
		return in_keycode;
	}

	Key modifiers = in_keycode & KeyModifierMask::MODIFIER_MASK;
	Key keycode_no_mod = in_keycode & KeyModifierMask::CODE_MASK;
	unsigned int macos_keycode = KeyMappingMacOS::unmap_key(keycode_no_mod);
	return (Key)(KeyMappingMacOS::remap_key(macos_keycode, 0, true) | modifiers);
}

void DisplaySystemMacOSBase::show_emoji_and_symbol_picker() const {
	[[NSApplication sharedApplication] orderFrontCharacterPalette:nil];
}

bool DisplaySystemMacOSBase::is_dark_mode_supported() const {
	return true;
}

bool DisplaySystemMacOSBase::is_dark_mode() const {
	if (![[NSUserDefaults standardUserDefaults] objectForKey:@"AppleInterfaceStyle"]) {
		return false;
	} else {
		return ([[[NSUserDefaults standardUserDefaults] stringForKey:@"AppleInterfaceStyle"] isEqual:@"Dark"]);
	}
}

Color DisplaySystemMacOSBase::get_accent_color() const {
	__block NSColor *color = nullptr;
	[NSApp.effectiveAppearance performAsCurrentDrawingAppearance:^{
		color = [[NSColor controlAccentColor] colorUsingColorSpace:[NSColorSpace genericRGBColorSpace]];
	}];
	if (!color) {
		color = [[NSColor controlAccentColor] colorUsingColorSpace:[NSColorSpace genericRGBColorSpace]];
	}
	if (color) {
		CGFloat components[4];
		[color getRed:&components[0] green:&components[1] blue:&components[2] alpha:&components[3]];
		return Color(components[0], components[1], components[2], components[3]);
	} else {
		return Color(0, 0, 0, 0);
	}
}

Color DisplaySystemMacOSBase::get_base_color() const {
	__block NSColor *color = nullptr;
	[NSApp.effectiveAppearance performAsCurrentDrawingAppearance:^{
		color = [[NSColor windowBackgroundColor] colorUsingColorSpace:[NSColorSpace genericRGBColorSpace]];
	}];
	if (!color) {
		color = [[NSColor controlColor] colorUsingColorSpace:[NSColorSpace genericRGBColorSpace]];
	}
	if (color) {
		CGFloat components[4];
		[color getRed:&components[0] green:&components[1] blue:&components[2] alpha:&components[3]];
		return Color(components[0], components[1], components[2], components[3]);
	} else {
		return Color(0, 0, 0, 0);
	}
}

void DisplaySystemMacOSBase::set_system_theme_change_callback(const Callable &in_callable) {
	system_theme_changed = in_callable;
}

bool DisplaySystemMacOSBase::screen_is_kept_on() const {
	return (screen_keep_on_assertion);
}

void DisplaySystemMacOSBase::screen_set_keep_on(bool in_enable) {
	if (screen_keep_on_assertion) {
		IOPMAssertionRelease(screen_keep_on_assertion);
		screen_keep_on_assertion = kIOPMNullAssertionID;
	}

	if (in_enable) {
		String app_name_string = GET_PROJECT_SETTING("application/config/name");
		NSString *name = [NSString stringWithUTF8String:(app_name_string.is_empty() ? "Orblit Engine" : app_name_string.utf8().get_data())];
		NSString *reason = @"Orblit Engine running with display/window/energy_saving/keep_screen_on = true";
		IOPMAssertionCreateWithDescription(kIOPMAssertPreventUserIdleDisplaySleep, (__bridge CFStringRef)name, (__bridge CFStringRef)reason, (__bridge CFStringRef)reason, nullptr, 0, nullptr, &screen_keep_on_assertion);
	}
}

int DisplaySystemMacOSBase::accessibility_should_increase_contrast() const {
	return [(OrblitApplicationDelegate *)[[NSApplication sharedApplication] delegate] getHighContrast];
}

int DisplaySystemMacOSBase::accessibility_should_reduce_animation() const {
	return [(OrblitApplicationDelegate *)[[NSApplication sharedApplication] delegate] getReduceMotion];
}

int DisplaySystemMacOSBase::accessibility_should_reduce_transparency() const {
	return [(OrblitApplicationDelegate *)[[NSApplication sharedApplication] delegate] getReduceTransparency];
}

int DisplaySystemMacOSBase::accessibility_screen_reader_active() const {
	return [(OrblitApplicationDelegate *)[[NSApplication sharedApplication] delegate] getVoiceOver];
}

void DisplaySystemMacOSBase::update_im_text(const Point2i &in_selection, const String &in_text) {
	im_selection = in_selection;
	im_text = in_text;

	OS::get_singleton()->get_main_loop()->notification(MainLoop::NOTIFICATION_OS_IME_UPDATE);
}

Point2i DisplaySystemMacOSBase::ime_get_selection() const {
	return im_selection;
}

String DisplaySystemMacOSBase::ime_get_text() const {
	return im_text;
}

DisplaySystemEnums::CursorShape DisplaySystemMacOSBase::cursor_get_shape() const {
	return cursor_shape;
}

void DisplaySystemMacOSBase::beep() const {
	NSBeep();
}

int DisplaySystemMacOSBase::get_primary_screen() const {
	return 0;
}

float DisplaySystemMacOSBase::screen_get_refresh_rate(int in_screen) const {
	_THREAD_SAFE_METHOD_

	in_screen = _get_screen_index(in_screen);
	int screen_count = get_screen_count();
	RETURN_VALUE_IF_BAD_INDEX(in_screen, screen_count, SCREEN_REFRESH_RATE_FALLBACK);

	NSArray *screenArray = [NSScreen screens];
	if ((NSUInteger)in_screen < [screenArray count]) {
		NSScreen *screen = [screenArray objectAtIndex:in_screen];
		const CGDisplayModeRef displayMode = CGDisplayCopyDisplayMode(_get_display_id_for_screen(screen));
		const double displayRefreshRate = CGDisplayModeGetRefreshRate(displayMode);
		CGDisplayModeRelease(displayMode);
		return (float)displayRefreshRate;
	}
	PRINT_ERROR("An error occurred while trying to get the screen refresh rate.");
	return SCREEN_REFRESH_RATE_FALLBACK;
}

void DisplaySystemMacOSBase::emit_system_theme_changed() {
	if (system_theme_changed.is_valid()) {
		Variant ret;
		Callable::CallError ce;
		system_theme_changed.callp(nullptr, 0, ret, ce);
		if (ce.error != Callable::CallError::CALL_OK) {
			PRINT_ERROR(vformat("Failed to execute system theme changed callback: %s.", Variant::get_callable_error_text(system_theme_changed, nullptr, 0, ce)));
		}
	}
}

// MARK: - HDR / EDR

void DisplaySystemMacOSBase::_update_hdr_output(DisplaySystemEnums::WindowID in_window_arg, const HDROutput &in_hdr_arg) {
#ifdef RD_ENABLED
	if (!rendering_context) {
		return;
	}

	CGFloat max_potential_edr, max_edr;
	window_get_edr_values(in_window_arg, &max_potential_edr, &max_edr);
	bool desired_hdr_enabled = in_hdr_arg.requested && max_potential_edr > 1.0f;
	bool current_hdr_enabled = rendering_context->window_get_hdr_output_enabled(in_window_arg);
	bool hdr_state_changed = false;
	if (current_hdr_enabled != desired_hdr_enabled) {
		rendering_context->window_set_hdr_output_enabled(in_window_arg, desired_hdr_enabled);
		hdr_state_changed = true;
	}

	float new_reference_luminance = _calculate_current_reference_luminance(max_potential_edr, max_edr);
	float current_ref_luminance = rendering_context->window_get_hdr_output_reference_luminance(in_window_arg);
	if (!Math::is_equal_approx(current_ref_luminance, new_reference_luminance)) {
		rendering_context->window_set_hdr_output_reference_luminance(in_window_arg, new_reference_luminance);
		rendering_context->window_set_hdr_output_linear_luminance_scale(in_window_arg, new_reference_luminance);
		hdr_state_changed = true;
	}

	float new_max_luminance = in_hdr_arg.is_auto_max_luminance() ? max_potential_edr * HARDWARE_REFERENCE_LUMINANCE_NITS : in_hdr_arg.max_luminance;
	float current_max_luminance = rendering_context->window_get_hdr_output_max_luminance(in_window_arg);
	if (!Math::is_equal_approx(current_max_luminance, new_max_luminance)) {
		rendering_context->window_set_hdr_output_max_luminance(in_window_arg, new_max_luminance);
		hdr_state_changed = true;
	}

	if (hdr_state_changed) {
		send_window_event_by_id(DisplaySystemEnums::WINDOW_EVENT_OUTPUT_MAX_LINEAR_VALUE_CHANGED, in_window_arg);
	}
#endif
}

bool DisplaySystemMacOSBase::window_is_hdr_output_supported(DisplaySystemEnums::WindowID in_window_arg) const {
	_THREAD_SAFE_METHOD_

	RETURN_VALUE_IF(!has_window(in_window_arg), false);
	bool renderer_supports_hdr_output = false;
	bool surface_supports_hdr_output = false;
#if defined(RD_ENABLED)
	if (rendering_device && rendering_device->has_feature(RenderingDevice::Features::SUPPORTS_HDR_OUTPUT)) {
		renderer_supports_hdr_output = true;
		surface_supports_hdr_output = rendering_device->screen_get_hdr_output_supported(in_window_arg);
	}
#endif
	if (!renderer_supports_hdr_output) {
		return false;
	}

	if (!surface_supports_hdr_output) {
		return false;
	}

	CGFloat max_potential_edr;
	window_get_edr_values(in_window_arg, &max_potential_edr, nullptr);
	return max_potential_edr > 1.0f;
}

void DisplaySystemMacOSBase::window_request_hdr_output(const bool in_enabled, DisplaySystemEnums::WindowID in_window_arg) {
	_THREAD_SAFE_METHOD_

	RETURN_IF(!has_window(in_window_arg));
	if (in_enabled) {
		bool renderer_supports_hdr_output = false;
		bool surface_supports_hdr_output = false;
#if defined(RD_ENABLED)
		if (rendering_device && rendering_device->has_feature(RenderingDevice::Features::SUPPORTS_HDR_OUTPUT)) {
			renderer_supports_hdr_output = true;
			surface_supports_hdr_output = rendering_device->screen_get_hdr_output_supported(in_window_arg);
		}
#endif
		if (!renderer_supports_hdr_output) {
			PRINT_WARNING("HDR output requested, but is not supported by the renderer or rendering device driver.");
			return;
		}

		if (!surface_supports_hdr_output) {
			PRINT_WARNING("HDR output requested, but the window does not support an HDR format.");
			return;
		}
	}

	HDROutput &hdr = _get_hdr_output(in_window_arg);
	hdr.requested = in_enabled;
	_update_hdr_output(in_window_arg, hdr);
}

bool DisplaySystemMacOSBase::window_is_hdr_output_requested(DisplaySystemEnums::WindowID in_window_arg) const {
	_THREAD_SAFE_METHOD_

	RETURN_VALUE_IF(!has_window(in_window_arg), false);
	return _get_hdr_output(in_window_arg).requested;
}

bool DisplaySystemMacOSBase::window_is_hdr_output_enabled(DisplaySystemEnums::WindowID in_window_arg) const {
	_THREAD_SAFE_METHOD_

	RETURN_VALUE_IF(!has_window(in_window_arg), false);
#if defined(RD_ENABLED)
	if (rendering_context) {
		return rendering_context->window_get_hdr_output_enabled(in_window_arg);
	}
#endif

	return false;
}

void DisplaySystemMacOSBase::window_set_hdr_output_reference_luminance(const float in_reference_luminance, DisplaySystemEnums::WindowID in_window_arg) {
	PRINT_ERROR_ONCE("Manually setting reference white luminance is not supported on Apple devices, as they provide a user-facing brightness setting that directly controls reference white luminance.");
}

float DisplaySystemMacOSBase::window_get_hdr_output_reference_luminance(DisplaySystemEnums::WindowID in_window_arg) const {
	return -1.0f; // Always auto-adjusted by the OS on Apple platforms.
}

constexpr float DisplaySystemMacOSBase::_calculate_current_reference_luminance(CGFloat in_max_potential_edr_value, CGFloat in_max_edr_value) const {
	return (in_max_potential_edr_value * HARDWARE_REFERENCE_LUMINANCE_NITS) / in_max_edr_value;
}

float DisplaySystemMacOSBase::window_get_hdr_output_current_reference_luminance(DisplaySystemEnums::WindowID in_window_arg) const {
	_THREAD_SAFE_METHOD_

	RETURN_VALUE_IF(!has_window(in_window_arg), 0.0);
#if defined(RD_ENABLED)
	if (rendering_context) {
		return rendering_context->window_get_hdr_output_reference_luminance(in_window_arg);
	}
#endif
	return 200.0f;
}

void DisplaySystemMacOSBase::window_set_hdr_output_max_luminance(const float in_max_luminance, DisplaySystemEnums::WindowID in_window_arg) {
	_THREAD_SAFE_METHOD_

	RETURN_IF(!has_window(in_window_arg));
	HDROutput &hdr = _get_hdr_output(in_window_arg);

	if (hdr.max_luminance == in_max_luminance) {
		return;
	}
	hdr.max_luminance = in_max_luminance;
	_update_hdr_output(in_window_arg, hdr);
}

float DisplaySystemMacOSBase::window_get_hdr_output_max_luminance(DisplaySystemEnums::WindowID in_window_arg) const {
	_THREAD_SAFE_METHOD_

	RETURN_VALUE_IF(!has_window(in_window_arg), 0.0);
	return _get_hdr_output(in_window_arg).max_luminance;
}

float DisplaySystemMacOSBase::window_get_hdr_output_current_max_luminance(DisplaySystemEnums::WindowID in_window_arg) const {
	_THREAD_SAFE_METHOD_

	RETURN_VALUE_IF(!has_window(in_window_arg), 0.0);
	const HDROutput &hdr = _get_hdr_output(in_window_arg);
	if (hdr.is_auto_max_luminance()) {
		CGFloat max_potential_edr;
		window_get_edr_values(in_window_arg, &max_potential_edr, nullptr);
		return max_potential_edr * HARDWARE_REFERENCE_LUMINANCE_NITS;
	}
	return hdr.max_luminance;
}

float DisplaySystemMacOSBase::window_get_output_max_linear_value(DisplaySystemEnums::WindowID in_window_arg) const {
	_THREAD_SAFE_METHOD_

	RETURN_VALUE_IF(!has_window(in_window_arg), 1.0);
#if defined(RD_ENABLED)
	if (rendering_context) {
		return rendering_context->window_get_output_max_linear_value(in_window_arg);
	}
#endif

	return 1.0f; // SDR
}

DisplaySystemMacOSBase::DisplaySystemMacOSBase() {
	KeyMappingMacOS::initialize();

	// Init TTS
	bool tts_enabled = GET_PROJECT_SETTING("audio/general/text_to_speech");
	if (tts_enabled) {
		initialize_tts();
	}

	screen_set_keep_on(GET_PROJECT_SETTING("display/window/energy_saving/keep_screen_on"));

	// Register to be notified on keyboard layout changes.
	CFNotificationCenterAddObserver(CFNotificationCenterGetDistributedCenter(),
			nullptr, _keyboard_layout_changed,
			kTISNotifySelectedKeyboardInputSourceChanged, nullptr,
			CFNotificationSuspensionBehaviorDeliverImmediately);
}

DisplaySystemMacOSBase::~DisplaySystemMacOSBase() {
	if (screen_keep_on_assertion) {
		IOPMAssertionRelease(screen_keep_on_assertion);
		screen_keep_on_assertion = kIOPMNullAssertionID;
	}

	CFNotificationCenterRemoveObserver(CFNotificationCenterGetDistributedCenter(), nullptr, kTISNotifySelectedKeyboardInputSourceChanged, nullptr);
}
