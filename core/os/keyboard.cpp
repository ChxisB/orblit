/**************************************************************************/
/*  keyboard.cpp                                                          */

#include "keyboard.h"

#include "core/os/os.h"
#include "core/string/ustring.h"

// A key and the name shown for it. Several rows may name the same key.
struct KeyName {
	Key code;
	const char *text;
};

// The row with a null text ends the table. Rows are packed three to a line, and
// clang-format would put each on its own line.
// clang-format off
static const KeyName key_names[] = {
	{ Key::ESCAPE, "Escape" }, { Key::TAB, "Tab" }, { Key::BACKTAB, "Backtab" },
	{ Key::BACKSPACE, "Backspace" }, { Key::ENTER, "Enter" }, { Key::KP_ENTER, "Kp Enter" },
	{ Key::INSERT, "Insert" }, { Key::KEY_DELETE, "Delete" }, { Key::PAUSE, "Pause" },
	{ Key::PRINT, "Print" }, { Key::SYSREQ, "SysReq" }, { Key::CLEAR, "Clear" },
	{ Key::HOME, "Home" }, { Key::END, "End" }, { Key::LEFT, "Left" },
	{ Key::UP, "Up" }, { Key::RIGHT, "Right" }, { Key::DOWN, "Down" },
	{ Key::PAGEUP, "PageUp" }, { Key::PAGEDOWN, "PageDown" }, { Key::SHIFT, "Shift" },
	{ Key::CTRL, "Ctrl" },
	// Every platform lists all of its names. A lookup by key code takes the
	// first row, so the name a platform shows comes first. A lookup by text
	// matches any row, so shortcuts typed with another platform's name load.
#if defined(MACOS_ENABLED)
	{ Key::META, "Command" }, { Key::META, "Windows" }, { Key::META, "Meta" },
	{ Key::CMD_OR_CTRL, "Command" }, { Key::ALT, "Option" }, { Key::ALT, "Alt" },
#elif defined(WINDOWS_ENABLED)
	{ Key::META, "Windows" }, { Key::META, "Command" }, { Key::META, "Meta" },
	{ Key::CMD_OR_CTRL, "Ctrl" }, { Key::ALT, "Alt" }, { Key::ALT, "Option" },
#else
	{ Key::META, "Meta" }, { Key::META, "Windows" }, { Key::META, "Command" },
	{ Key::CMD_OR_CTRL, "Ctrl" }, { Key::ALT, "Alt" }, { Key::ALT, "Option" },
#endif
	{ Key::CAPSLOCK, "CapsLock" }, { Key::NUMLOCK, "NumLock" }, { Key::SCROLLLOCK, "ScrollLock" },
	{ Key::F1, "F1" }, { Key::F2, "F2" }, { Key::F3, "F3" },
	{ Key::F4, "F4" }, { Key::F5, "F5" }, { Key::F6, "F6" },
	{ Key::F7, "F7" }, { Key::F8, "F8" }, { Key::F9, "F9" },
	{ Key::F10, "F10" }, { Key::F11, "F11" }, { Key::F12, "F12" },
	{ Key::F13, "F13" }, { Key::F14, "F14" }, { Key::F15, "F15" },
	{ Key::F16, "F16" }, { Key::F17, "F17" }, { Key::F18, "F18" },
	{ Key::F19, "F19" }, { Key::F20, "F20" }, { Key::F21, "F21" },
	{ Key::F22, "F22" }, { Key::F23, "F23" }, { Key::F24, "F24" },
	{ Key::F25, "F25" }, { Key::F26, "F26" }, { Key::F27, "F27" },
	{ Key::F28, "F28" }, { Key::F29, "F29" }, { Key::F30, "F30" },
	{ Key::F31, "F31" }, { Key::F32, "F32" }, { Key::F33, "F33" },
	{ Key::F34, "F34" }, { Key::F35, "F35" }, { Key::KP_MULTIPLY, "Kp Multiply" },
	{ Key::KP_DIVIDE, "Kp Divide" }, { Key::KP_SUBTRACT, "Kp Subtract" }, { Key::KP_PERIOD, "Kp Period" },
	{ Key::KP_ADD, "Kp Add" }, { Key::KP_0, "Kp 0" }, { Key::KP_1, "Kp 1" },
	{ Key::KP_2, "Kp 2" }, { Key::KP_3, "Kp 3" }, { Key::KP_4, "Kp 4" },
	{ Key::KP_5, "Kp 5" }, { Key::KP_6, "Kp 6" }, { Key::KP_7, "Kp 7" },
	{ Key::KP_8, "Kp 8" }, { Key::KP_9, "Kp 9" }, { Key::MENU, "Menu" },
	{ Key::HYPER, "Hyper" }, { Key::HELP, "Help" }, { Key::BACK, "Back" },
	{ Key::FORWARD, "Forward" }, { Key::STOP, "Stop" }, { Key::REFRESH, "Refresh" },
	{ Key::VOLUMEDOWN, "VolumeDown" }, { Key::VOLUMEMUTE, "VolumeMute" }, { Key::VOLUMEUP, "VolumeUp" },
	{ Key::MEDIAPLAY, "MediaPlay" }, { Key::MEDIASTOP, "MediaStop" }, { Key::MEDIAPREVIOUS, "MediaPrevious" },
	{ Key::MEDIANEXT, "MediaNext" }, { Key::MEDIARECORD, "MediaRecord" }, { Key::HOMEPAGE, "HomePage" },
	{ Key::FAVORITES, "Favorites" }, { Key::SEARCH, "Search" }, { Key::STANDBY, "StandBy" },
	{ Key::OPENURL, "OpenURL" }, { Key::LAUNCHMAIL, "LaunchMail" }, { Key::LAUNCHMEDIA, "LaunchMedia" },
	{ Key::LAUNCH0, "Launch0" }, { Key::LAUNCH1, "Launch1" }, { Key::LAUNCH2, "Launch2" },
	{ Key::LAUNCH3, "Launch3" }, { Key::LAUNCH4, "Launch4" }, { Key::LAUNCH5, "Launch5" },
	{ Key::LAUNCH6, "Launch6" }, { Key::LAUNCH7, "Launch7" }, { Key::LAUNCH8, "Launch8" },
	{ Key::LAUNCH9, "Launch9" }, { Key::LAUNCHA, "LaunchA" }, { Key::LAUNCHB, "LaunchB" },
	{ Key::LAUNCHC, "LaunchC" }, { Key::LAUNCHD, "LaunchD" }, { Key::LAUNCHE, "LaunchE" },
	{ Key::LAUNCHF, "LaunchF" }, { Key::GLOBE, "Globe" }, { Key::KEYBOARD, "On-screen keyboard" },
	{ Key::JIS_EISU, "JIS Eisu" }, { Key::JIS_KANA, "JIS Kana" }, { Key::UNKNOWN, "Unknown" },
	{ Key::SPACE, "Space" }, { Key::EXCLAM, "Exclam" }, { Key::QUOTEDBL, "QuoteDbl" },
	{ Key::NUMBERSIGN, "NumberSign" }, { Key::DOLLAR, "Dollar" }, { Key::PERCENT, "Percent" },
	{ Key::AMPERSAND, "Ampersand" }, { Key::APOSTROPHE, "Apostrophe" }, { Key::PARENLEFT, "ParenLeft" },
	{ Key::PARENRIGHT, "ParenRight" }, { Key::ASTERISK, "Asterisk" }, { Key::PLUS, "Plus" },
	{ Key::COMMA, "Comma" }, { Key::MINUS, "Minus" }, { Key::PERIOD, "Period" },
	{ Key::SLASH, "Slash" }, { Key::KEY_0, "0" }, { Key::KEY_1, "1" },
	{ Key::KEY_2, "2" }, { Key::KEY_3, "3" }, { Key::KEY_4, "4" },
	{ Key::KEY_5, "5" }, { Key::KEY_6, "6" }, { Key::KEY_7, "7" },
	{ Key::KEY_8, "8" }, { Key::KEY_9, "9" }, { Key::COLON, "Colon" },
	{ Key::SEMICOLON, "Semicolon" }, { Key::LESS, "Less" }, { Key::EQUAL, "Equal" },
	{ Key::GREATER, "Greater" }, { Key::QUESTION, "Question" }, { Key::AT, "At" },
	{ Key::A, "A" }, { Key::B, "B" }, { Key::C, "C" },
	{ Key::D, "D" }, { Key::E, "E" }, { Key::F, "F" },
	{ Key::G, "G" }, { Key::H, "H" }, { Key::I, "I" },
	{ Key::J, "J" }, { Key::K, "K" }, { Key::L, "L" },
	{ Key::M, "M" }, { Key::N, "N" }, { Key::O, "O" },
	{ Key::P, "P" }, { Key::Q, "Q" }, { Key::R, "R" },
	{ Key::S, "S" }, { Key::T, "T" }, { Key::U, "U" },
	{ Key::V, "V" }, { Key::W, "W" }, { Key::X, "X" },
	{ Key::Y, "Y" }, { Key::Z, "Z" }, { Key::BRACKETLEFT, "BracketLeft" },
	{ Key::BACKSLASH, "BackSlash" }, { Key::BRACKETRIGHT, "BracketRight" }, { Key::ASCIICIRCUM, "AsciiCircum" },
	{ Key::UNDERSCORE, "UnderScore" }, { Key::QUOTELEFT, "QuoteLeft" }, { Key::BRACELEFT, "BraceLeft" },
	{ Key::BAR, "Bar" }, { Key::BRACERIGHT, "BraceRight" }, { Key::ASCIITILDE, "AsciiTilde" },
	{ Key::YEN, "Yen" }, { Key::SECTION, "Section" }, { Key::NONE, nullptr },
};
// clang-format on

static const KeyName *first_name_for_key(Key in_code) {
	for (const KeyName *row = key_names; row->text; row++) {
		if (row->code == in_code) {
			return row;
		}
	}
	return nullptr;
}

static const KeyName *first_key_named(const String &in_text) {
	for (const KeyName *row = key_names; row->text; row++) {
		if (in_text.nocasecmp_to(row->text) == 0) {
			return row;
		}
	}
	return nullptr;
}

// Keys in the special range that carry no character. The special keys are
// numbered in a few runs with gaps for codes that were never assigned, so the
// test is a handful of inclusive ranges counted from the special bit.
struct SpecialKeyRun {
	int first;
	int last;
};

static constexpr SpecialKeyRun CHARACTERLESS_RUNS[] = {
	{ 0x01, 0x3E }, // Escape to F35.
	{ 0x42, 0x43 }, // Menu and Hyper.
	{ 0x45, 0x45 }, // Help.
	{ 0x48, 0x4E }, // Browser keys and volume.
	{ 0x54, 0x73 }, // Media, launch keys, Globe and the JIS keys.
};

bool keycode_has_unicode(Key in_keycode) {
	// Any extra bit, such as a modifier, lands outside every run.
	const int offset = (int)in_keycode ^ (int)Key::SPECIAL;
	for (const SpecialKeyRun &run : CHARACTERLESS_RUNS) {
		if (offset >= run.first && offset <= run.last) {
			return false;
		}
	}
	return true;
}

// Modifier names come first, in the order a shortcut reads: Ctrl, Alt, Shift, Meta.
// CMD_OR_CTRL stands for Ctrl, or for Meta on a platform that prefers Meta.
static void append_modifier_names(Key in_code, Vector<String> &out_names) {
	const auto has_modifier = [&](KeyModifierMask in_mask) {
		return (in_code & in_mask) != Key::NONE;
	};
	const bool cmd_or_ctrl = has_modifier(KeyModifierMask::CMD_OR_CTRL);
	const bool meta_preferred = OS::prefer_meta_over_ctrl();

	if (cmd_or_ctrl && !meta_preferred) {
		out_names.push_back(find_keycode_name(Key::CTRL));
	}
	if (has_modifier(KeyModifierMask::CTRL)) {
		out_names.push_back(find_keycode_name(Key::CTRL));
	}
	if (has_modifier(KeyModifierMask::ALT)) {
		out_names.push_back(find_keycode_name(Key::ALT));
	}
	if (has_modifier(KeyModifierMask::SHIFT)) {
		out_names.push_back(find_keycode_name(Key::SHIFT));
	}
	if (cmd_or_ctrl && meta_preferred) {
		out_names.push_back(find_keycode_name(Key::META));
	}
	if (has_modifier(KeyModifierMask::META)) {
		out_names.push_back(find_keycode_name(Key::META));
	}
}

String keycode_get_string(Key in_code_arg) {
	Vector<String> parts;
	append_modifier_names(in_code_arg, parts);

	const Key key_only = in_code_arg & KeyModifierMask::CODE_MASK;
	if ((char32_t)key_only != 0) {
		const KeyName *named = first_name_for_key(key_only);
		// A key without a table row is a character, shown as itself.
		parts.push_back(named ? String(named->text) : String::chr((char32_t)key_only));
	}
	return String("+").join(parts);
}

String keycode_compact_text(const String &in_text) {
	if (!OS::prefer_meta_over_ctrl()) {
		return in_text;
	}
	static const struct {
		Key key;
		const char32_t *glyph;
	} GLYPHS[] = { { Key::CTRL, U"⌃" }, { Key::ALT, U"⌥" }, { Key::SHIFT, U"⇧" }, { Key::META, U"⌘" } };
	// Mac keycaps show punctuation as the mark, not the word.
	static const struct {
		Key key;
		const char32_t *mark;
	} MARKS[] = { { Key::COMMA, U"," }, { Key::PERIOD, U"." }, { Key::SLASH, U"/" }, { Key::BACKSLASH, U"\\" }, { Key::BRACKETLEFT, U"[" }, { Key::BRACKETRIGHT, U"]" } };
	String text = in_text;
	for (const auto &entry : MARKS) {
		const String suffix = String("+") + find_keycode_name(entry.key);
		if (text.ends_with(suffix)) {
			text = text.substr(0, text.length() - suffix.length()) + "+" + entry.mark;
		}
	}
	for (const auto &entry : GLYPHS) {
		text = text.replace(String(find_keycode_name(entry.key)) + "+", entry.glyph);
	}
	return text;
}

Key find_keycode(const String &in_codestr) {
	const Vector<String> parts = in_codestr.split("+");
	if (parts.is_empty()) {
		return Key::NONE;
	}

	const KeyName *named = first_key_named(parts[parts.size() - 1]);
	Key keycode = named ? named->code : Key::NONE;

	static const struct {
		Key name_of;
		KeyModifierMask mask;
	} MODIFIER_WORDS[] = {
		{ Key::SHIFT, KeyModifierMask::SHIFT },
		{ Key::CTRL, KeyModifierMask::CTRL },
		{ Key::META, KeyModifierMask::META },
		{ Key::ALT, KeyModifierMask::ALT },
	};
	for (int i = 0; i < parts.size() - 1; i++) {
		for (const auto &word : MODIFIER_WORDS) {
			if (parts[i].nocasecmp_to(find_keycode_name(word.name_of)) == 0) {
				keycode |= word.mask;
				break;
			}
		}
	}
	return keycode;
}

const char *find_keycode_name(Key in_keycode) {
	const KeyName *named = first_name_for_key(in_keycode);
	return named ? named->text : "";
}

int keycode_get_count() {
	int count = 0;
	while (key_names[count].text) {
		count++;
	}
	return count;
}

int keycode_get_value_by_index(int in_index) {
	return (int)key_names[in_index].code;
}

const char *keycode_get_name_by_index(int in_index) {
	return key_names[in_index].text;
}

char32_t fix_unicode(char32_t in_char) {
	if (in_char >= 0x20 && in_char != 0x7F) {
		return in_char;
	}
	return 0;
}

// Letters map to their capital key code, since A and a are the same key.
Key fix_keycode(char32_t in_char, Key in_key) {
	if (in_char >= 0x20 && in_char <= 0x7E) {
		return (Key)String::char_uppercase(in_char);
	}
	return in_key;
}

Key fix_key_label(char32_t in_char, Key in_key) {
	if (in_char >= 0x20 && in_char != 0x7F) {
		return (Key)String::char_uppercase(in_char);
	}
	return in_key;
}
