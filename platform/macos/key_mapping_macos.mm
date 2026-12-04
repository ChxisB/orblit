/**************************************************************************/
/*  key_mapping_macos.mm                                                  */

#import "key_mapping_macos.h"

#include "core/containers/hash_map.h"
#include "core/string/ustring.h"

#import <Carbon/Carbon.h>
#import <Cocoa/Cocoa.h>

namespace {

struct PhysicalKey {
	unsigned int code;
	Key key;
	KeyLocation location = KeyLocation::UNSPECIFIED;
};

// Keys by the position they have on the board, whatever the layout prints.
// Where two positions give one key, the first is the one a shortcut maps to.
const PhysicalKey PHYSICAL_KEYS[] = {
	{ kVK_ANSI_A, Key::A },
	{ kVK_ANSI_S, Key::S },
	{ kVK_ANSI_D, Key::D },
	{ kVK_ANSI_F, Key::F },
	{ kVK_ANSI_H, Key::H },
	{ kVK_ANSI_G, Key::G },
	{ kVK_ANSI_Z, Key::Z },
	{ kVK_ANSI_X, Key::X },
	{ kVK_ANSI_C, Key::C },
	{ kVK_ANSI_V, Key::V },
	{ kVK_ISO_Section, Key::SECTION },
	{ kVK_ANSI_B, Key::B },
	{ kVK_ANSI_Q, Key::Q },
	{ kVK_ANSI_W, Key::W },
	{ kVK_ANSI_E, Key::E },
	{ kVK_ANSI_R, Key::R },
	{ kVK_ANSI_Y, Key::Y },
	{ kVK_ANSI_T, Key::T },
	{ kVK_ANSI_1, Key::KEY_1 },
	{ kVK_ANSI_2, Key::KEY_2 },
	{ kVK_ANSI_3, Key::KEY_3 },
	{ kVK_ANSI_4, Key::KEY_4 },
	{ kVK_ANSI_6, Key::KEY_6 },
	{ kVK_ANSI_5, Key::KEY_5 },
	{ kVK_ANSI_Equal, Key::EQUAL },
	{ kVK_ANSI_9, Key::KEY_9 },
	{ kVK_ANSI_7, Key::KEY_7 },
	{ kVK_ANSI_Minus, Key::MINUS },
	{ kVK_ANSI_8, Key::KEY_8 },
	{ kVK_ANSI_0, Key::KEY_0 },
	{ kVK_ANSI_RightBracket, Key::BRACKETRIGHT },
	{ kVK_ANSI_O, Key::O },
	{ kVK_ANSI_U, Key::U },
	{ kVK_ANSI_LeftBracket, Key::BRACKETLEFT },
	{ kVK_ANSI_I, Key::I },
	{ kVK_ANSI_P, Key::P },
	{ kVK_Return, Key::ENTER },
	{ kVK_ANSI_L, Key::L },
	{ kVK_ANSI_J, Key::J },
	{ kVK_ANSI_Quote, Key::APOSTROPHE },
	{ kVK_ANSI_K, Key::K },
	{ kVK_ANSI_Semicolon, Key::SEMICOLON },
	{ kVK_ANSI_Backslash, Key::BACKSLASH },
	{ kVK_ANSI_Comma, Key::COMMA },
	{ kVK_ANSI_Slash, Key::SLASH },
	{ kVK_ANSI_N, Key::N },
	{ kVK_ANSI_M, Key::M },
	{ kVK_ANSI_Period, Key::PERIOD },
	{ kVK_Tab, Key::TAB },
	{ kVK_Space, Key::SPACE },
	{ kVK_ANSI_Grave, Key::QUOTELEFT },
	{ kVK_Delete, Key::BACKSPACE },
	{ kVK_Escape, Key::ESCAPE },

	{ kVK_RightCommand, Key::META, KeyLocation::RIGHT },
	{ kVK_Command, Key::META, KeyLocation::LEFT },
	{ kVK_Shift, Key::SHIFT, KeyLocation::LEFT },
	{ kVK_CapsLock, Key::CAPSLOCK },
	{ kVK_Option, Key::ALT, KeyLocation::LEFT },
	{ kVK_Control, Key::CTRL, KeyLocation::LEFT },
	{ kVK_RightShift, Key::SHIFT, KeyLocation::RIGHT },
	{ kVK_RightOption, Key::ALT, KeyLocation::RIGHT },
	{ kVK_RightControl, Key::CTRL, KeyLocation::RIGHT },

	{ kVK_ANSI_KeypadDecimal, Key::KP_PERIOD },
	{ kVK_ANSI_KeypadMultiply, Key::KP_MULTIPLY },
	{ kVK_ANSI_KeypadPlus, Key::KP_ADD },
	{ kVK_ANSI_KeypadClear, Key::NUMLOCK },
	{ kVK_ANSI_KeypadDivide, Key::KP_DIVIDE },
	{ kVK_ANSI_KeypadEnter, Key::KP_ENTER },
	{ kVK_ANSI_KeypadMinus, Key::KP_SUBTRACT },
	{ kVK_ANSI_KeypadEquals, Key::EQUAL },
	{ kVK_ANSI_Keypad0, Key::KP_0 },
	{ kVK_ANSI_Keypad1, Key::KP_1 },
	{ kVK_ANSI_Keypad2, Key::KP_2 },
	{ kVK_ANSI_Keypad3, Key::KP_3 },
	{ kVK_ANSI_Keypad4, Key::KP_4 },
	{ kVK_ANSI_Keypad5, Key::KP_5 },
	{ kVK_ANSI_Keypad6, Key::KP_6 },
	{ kVK_ANSI_Keypad7, Key::KP_7 },
	{ kVK_ANSI_Keypad8, Key::KP_8 },
	{ kVK_ANSI_Keypad9, Key::KP_9 },
	{ kVK_JIS_KeypadComma, Key::COMMA },

	{ kVK_VolumeUp, Key::VOLUMEUP },
	{ kVK_VolumeDown, Key::VOLUMEDOWN },
	{ kVK_Mute, Key::VOLUMEMUTE },
	{ kVK_JIS_Yen, Key::YEN },
	{ kVK_JIS_Underscore, Key::UNDERSCORE },
	{ kVK_JIS_Eisu, Key::JIS_EISU },
	{ kVK_JIS_Kana, Key::JIS_KANA },
	{ kVK_ContextualMenu, Key::MENU },

	{ kVK_F1, Key::F1 },
	{ kVK_F2, Key::F2 },
	{ kVK_F3, Key::F3 },
	{ kVK_F4, Key::F4 },
	{ kVK_F5, Key::F5 },
	{ kVK_F6, Key::F6 },
	{ kVK_F7, Key::F7 },
	{ kVK_F8, Key::F8 },
	{ kVK_F9, Key::F9 },
	{ kVK_F10, Key::F10 },
	{ kVK_F11, Key::F11 },
	{ kVK_F12, Key::F12 },
	{ kVK_F13, Key::F13 },
	{ kVK_F14, Key::F14 },
	{ kVK_F15, Key::F15 },
	{ kVK_F16, Key::F16 },
	{ kVK_F17, Key::F17 },
	{ kVK_F18, Key::F18 },
	{ kVK_F19, Key::F19 },
	{ kVK_F20, Key::F20 },

	// The Help key sits where other boards have Insert.
	{ kVK_Help, Key::INSERT },
	{ kVK_Home, Key::HOME },
	{ kVK_PageUp, Key::PAGEUP },
	{ kVK_ForwardDelete, Key::KEY_DELETE },
	{ kVK_End, Key::END },
	{ kVK_PageDown, Key::PAGEDOWN },
	{ kVK_LeftArrow, Key::LEFT },
	{ kVK_RightArrow, Key::RIGHT },
	{ kVK_DownArrow, Key::DOWN },
	{ kVK_UpArrow, Key::UP },
};

// What a menu shows for keys that do not print their own character.
const struct {
	Key key;
	char32_t character;
} MENU_CHARACTERS[] = {
	{ Key::ESCAPE, 0x001B },
	{ Key::TAB, 0x0009 },
	{ Key::BACKTAB, 0x007F },
	{ Key::BACKSPACE, 0x0008 },
	{ Key::ENTER, 0x000D },
	{ Key::KEY_DELETE, 0x007F },
	{ Key::HOME, 0x2196 },
	{ Key::END, 0x2198 },
	{ Key::PAGEUP, 0x21DE },
	{ Key::PAGEDOWN, 0x21DF },
	{ Key::LEFT, 0x001C },
	{ Key::RIGHT, 0x001D },
	{ Key::UP, 0x001E },
	{ Key::DOWN, 0x001F },
	{ Key::INSERT, NSInsertFunctionKey },
	{ Key::PAUSE, NSPauseFunctionKey },
	{ Key::PRINT, NSPrintScreenFunctionKey },
	{ Key::SYSREQ, NSSysReqFunctionKey },
	{ Key::CLEAR, NSClearLineFunctionKey },
	{ Key::NUMLOCK, NSClearLineFunctionKey },
	{ Key::SCROLLLOCK, NSScrollLockFunctionKey },
	{ Key::MENU, NSMenuFunctionKey },
	{ Key::HELP, NSHelpFunctionKey },
	{ Key::STOP, NSStopFunctionKey },
	{ Key::LAUNCH0, NSUserFunctionKey },
};

const struct {
	KeyModifierMask modifier;
	unsigned int flag;
} MODIFIER_FLAGS[] = {
	{ KeyModifierMask::CTRL, NSEventModifierFlagControl },
	{ KeyModifierMask::ALT, NSEventModifierFlagOption },
	{ KeyModifierMask::SHIFT, NSEventModifierFlagShift },
	{ KeyModifierMask::META, NSEventModifierFlagCommand },
	{ KeyModifierMask::KPAD, NSEventModifierFlagNumericPad },
};

HashMap<unsigned int, const PhysicalKey *> keys_by_code;
HashMap<Key, unsigned int> codes_by_key;
HashMap<Key, char32_t> menu_characters;

// Printable keys show themselves, except that menus want letters in lower case.
char32_t printable_character(Key in_key) {
	const char32_t code = static_cast<char32_t>(in_key);
	if (code >= 'A' && code <= 'Z') {
		return code - 'A' + 'a';
	}
	// No key has the value of a lower case letter.
	const bool is_lower_case = code >= 'a' && code <= 'z';
	return code >= ' ' && code <= '~' && !is_lower_case ? code : 0;
}

// The character the current layout types for a key, or 0 if it types none.
char32_t layout_character(unsigned int in_code, UInt32 in_modifiers) {
	TISInputSourceRef keyboard = TISCopyCurrentKeyboardInputSource();
	if (!keyboard) {
		return 0;
	}

	UniChar chars[256] = {};
	UniCharCount length = 0;
	CFDataRef layout = (CFDataRef)TISGetInputSourceProperty(keyboard, kTISPropertyUnicodeKeyLayoutData);
	if (layout) {
		UInt32 dead_keys = 0;
		const OSStatus status = UCKeyTranslate((const UCKeyboardLayout *)CFDataGetBytePtr(layout),
				in_code, kUCKeyActionDisplay, in_modifiers, LMGetKbdType(), kUCKeyTranslateNoDeadKeysBit,
				&dead_keys, std_size(chars), &length, chars);
		if (status != noErr) {
			length = 0;
		}
	}
	// The layout data belongs to the input source, so release it last.
	CFRelease(keyboard);

	const String typed = String::utf16((const char16_t *)chars, length);
	return typed.is_empty() ? 0 : typed[0];
}

} // namespace

void KeyMappingMacOS::initialize() {
	for (const PhysicalKey &physical : PHYSICAL_KEYS) {
		keys_by_code[physical.code] = &physical;
		if (!codes_by_key.has(physical.key)) {
			codes_by_key[physical.key] = physical.code;
		}
	}
	for (const auto &row : MENU_CHARACTERS) {
		menu_characters[row.key] = row.character;
	}
}

bool KeyMappingMacOS::is_numpad_key(unsigned int in_key) {
	switch (in_key) {
		case kVK_ANSI_KeypadDecimal:
		case kVK_ANSI_KeypadMultiply:
		case kVK_ANSI_KeypadPlus:
		case kVK_ANSI_KeypadClear:
		case kVK_ANSI_KeypadDivide:
		case kVK_ANSI_KeypadEnter:
		case kVK_ANSI_KeypadMinus:
		case kVK_ANSI_KeypadEquals:
		case kVK_ANSI_Keypad0:
		case kVK_ANSI_Keypad1:
		case kVK_ANSI_Keypad2:
		case kVK_ANSI_Keypad3:
		case kVK_ANSI_Keypad4:
		case kVK_ANSI_Keypad5:
		case kVK_ANSI_Keypad6:
		case kVK_ANSI_Keypad7:
		case kVK_ANSI_Keypad8:
		case kVK_ANSI_Keypad9:
		case kVK_JIS_KeypadComma:
			return true;
		default:
			return false;
	}
}

Key KeyMappingMacOS::translate_key(unsigned int in_key) {
	const PhysicalKey *const *physical = keys_by_code.getptr(in_key);
	return physical ? (*physical)->key : Key::NONE;
}

unsigned int KeyMappingMacOS::unmap_key(Key in_key) {
	const unsigned int *code = codes_by_key.getptr(in_key);
	return code ? *code : 127;
}

Key KeyMappingMacOS::remap_key(unsigned int in_key, unsigned int in_state_arg, bool in_unicode) {
	const Key physical = translate_key(in_key);
	// The keypad means the same on every layout.
	if (is_numpad_key(in_key)) {
		return physical;
	}
	const char32_t typed = layout_character(in_key, in_unicode ? 0 : (in_state_arg >> 8) & 0xFF);
	if (!typed) {
		return physical;
	}
	return in_unicode ? fix_key_label(typed, physical) : fix_keycode(typed, physical);
}

KeyLocation KeyMappingMacOS::translate_location(unsigned int in_key) {
	const PhysicalKey *const *physical = keys_by_code.getptr(in_key);
	return physical ? (*physical)->location : KeyLocation::UNSPECIFIED;
}

String KeyMappingMacOS::keycode_get_native_string(Key in_keycode) {
	if (in_keycode >= Key::F1 && in_keycode <= Key::F35) {
		return String::chr(NSF1FunctionKey + ((uint32_t)in_keycode - (uint32_t)Key::F1));
	}
	const char32_t *special = menu_characters.getptr(in_keycode);
	const char32_t character = special ? *special : printable_character(in_keycode);
	return character ? String::chr(character) : String();
}

unsigned int KeyMappingMacOS::keycode_get_native_mask(Key in_keycode) {
	unsigned int mask = 0;
	for (const auto &row : MODIFIER_FLAGS) {
		if ((in_keycode & row.modifier) != Key::NONE) {
			mask |= row.flag;
		}
	}
	return mask;
}
