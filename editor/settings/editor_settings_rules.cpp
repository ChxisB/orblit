/**************************************************************************/
/*  editor_settings_rules.cpp                                             */

#include "editor_settings_rules.h"

#include "core/os/keyboard.h"
#include "core/os/os.h"
#include "core/string/regex.h"

namespace EditorSettingsRules {

namespace {

struct EditorFlags {
	const char *names[6];
	const char *flags;
};

// Each row lists the matched editor names, in lower case, and the flags that open a file at a line.
const EditorFlags EDITOR_FLAGS[] = {
	{ { "subl", "sublime text", "sublime_text", "zed", "zedit", "zeditor" }, "{project} {file}:{line}:{col}" },
	{ { "vim", "gvim" }, "\"+call cursor({line}, {col})\" {file}" },
	{ { "emacs" }, "emacs +{line}:{col} {file}" },
	{ { "atom" }, "{file}:{line}" },
	{ { "geany", "kate" }, "{file} --line {line} --column {col}" },
	{ { "code", "visual studio code", "codium", "vscodium" }, "{project} --goto {file}:{line}:{col}" },
};

String get_flags_of_editor(const String &in_editor) {
	if (in_editor.begins_with("rider")) {
		return "{project} --line {line} {file}";
	}
	for (const EditorFlags &entry : EDITOR_FLAGS) {
		for (const char *name : entry.names) {
			if (name && in_editor == name) {
				return entry.flags;
			}
		}
	}
	return "{file}";
}

bool is_link_local(const String &in_address) {
	return in_address.begins_with("fe80:0:0:0:") || in_address.begins_with("169.254.");
}

} //namespace

String guess_external_editor_flags(const String &in_exec_path) {
	static const char *const KNOWN_EDITORS = R"((?:jetbrains\s*)?rider(?:\s*(eap|\d{4}\.\d+|\d{4}\.\d+\s*dev)?)?|visual\s*studio\s*code|subl(ime\s*text)?|sublime_text|zed(it(or)?)?|(g)?vim|emacs|atom|geany|kate|code|(vs)?codium)";
	Ref<RegEx> regex = RegEx::create_from_string(KNOWN_EDITORS);
	Ref<RegExMatch> found = regex->search(in_exec_path.to_lower().get_file().get_basename());
	if (found.is_null()) {
		return String();
	}
	return get_flags_of_editor(found->get_string(0).to_lower());
}

RemoteHostChoice pick_remote_host(const List<IPAddress> &in_addresses, const String &in_current) {
	RemoteHostChoice choice;
	choice.selected = "127.0.0.1";
	for (const IPAddress &address : in_addresses) {
		const String text = String(address);
		if (is_link_local(text)) {
			continue;
		}
		if (address == in_current) {
			choice.selected = text;
		}
		if (!choice.hints.is_empty()) {
			choice.hints += ",";
		}
		choice.hints += text;
	}
	return choice;
}

Vector<String> get_folder_favorites(const Vector<String> &in_favorites) {
	Vector<String> folders;
	for (const String &favorite : in_favorites) {
		if (favorite.ends_with("/")) {
			folders.push_back(favorite);
		}
	}
	return folders;
}

bool should_save_shortcut(const Ref<Shortcut> &in_shortcut) {
	// A shortcut without the original events still holds what was loaded from the settings file.
	// It is kept even when its events are empty, so a customized shortcut is never reset.
	if (!in_shortcut->has_meta("original")) {
		return true;
	}
	return !Shortcut::is_event_array_equal(in_shortcut->get_meta("original"), in_shortcut->get_events());
}

bool get_override_key_events(const List<Ref<InputEvent>> &in_events, const List<Ref<InputEvent>> &in_defaults, Array &out_key_events) {
	Array defaults;
	for (const Ref<InputEvent> &event : in_defaults) {
		if (event.is_valid()) {
			defaults.append(event);
		}
	}
	// The editor only stores key events.
	out_key_events.clear();
	for (const Ref<InputEvent> &event : in_events) {
		Ref<InputEventKey> key_event = event;
		if (key_event.is_valid()) {
			out_key_events.append(key_event);
		}
	}
	return !Shortcut::is_event_array_equal(out_key_events, defaults);
}

bool is_same_as_builtin(const TypedArray<InputEvent> &in_events, const List<Ref<InputEvent>> *in_builtin) {
	if (!in_builtin) {
		return true;
	}
	List<Ref<InputEventKey>> builtin_keys;
	for (Ref<InputEventKey> key_event : *in_builtin) {
		if (key_event.is_valid()) {
			builtin_keys.push_back(key_event);
		}
	}
	if (in_events.size() != builtin_keys.size()) {
		return false;
	}
	int index = 0;
	for (const Ref<InputEventKey> &key_event : builtin_keys) {
		if (!key_event->is_match(in_events[index++])) {
			return false;
		}
	}
	return true;
}

Array make_key_events(const PackedInt32Array &in_keycodes, bool in_physical) {
	Array events;
	for (int i = 0; i < in_keycodes.size(); i++) {
		Key keycode = (Key)in_keycodes[i];
		if (OS::prefer_meta_over_ctrl() && keycode == Key::KEY_DELETE) {
			keycode = KeyModifierMask::META | Key::BACKSPACE;
		}
		if (keycode != Key::NONE) {
			events.push_back(InputEventKey::create_reference(keycode, in_physical));
		}
	}
	return events;
}

bool is_default_theme_name(const String &in_lower_name) {
	return in_lower_name == "default" || in_lower_name == "orblit 2" || in_lower_name == "custom";
}

String get_theme_choices(const Vector<String> &in_file_names) {
	PackedStringArray custom_names;
	for (const String &file : in_file_names) {
		if (file.get_extension() != "tet") {
			continue;
		}
		const String name = file.get_basename();
		if (!is_default_theme_name(name.to_lower())) {
			custom_names.push_back(name);
		}
	}
	String choices = "Default,Orblit 2,Custom";
	if (!custom_names.is_empty()) {
		custom_names.sort();
		choices += "," + String(",").join(custom_names);
	}
	return choices;
}

String get_settings_file_name(int in_major, int in_minor) {
	return vformat("editor_settings-%d.%d.ores", in_major, in_minor);
}

} //namespace EditorSettingsRules
