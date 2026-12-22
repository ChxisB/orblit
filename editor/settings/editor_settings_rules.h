/**************************************************************************/
/*  editor_settings_rules.h                                               */

#pragma once

#include "core/containers/list.h"
#include "core/containers/vector.h"
#include "core/input/input_event.h"
#include "core/input/shortcut.h"
#include "core/io/ip_address.h"
#include "core/variant/array.h"
#include "core/variant/typed_array.h"

// The rules of the editor settings that need no editor around them: external editor flags,
// the remote host choices, shortcut saving and the names of the settings and theme files.
namespace EditorSettingsRules {

// The command line flags that open a file at a line in a known external editor.
// The result is empty when the path does not look like a known editor.
[[nodiscard]] String guess_external_editor_flags(const String &in_exec_path);

struct RemoteHostChoice {
	String hints; // Comma separated addresses for the enum hint.
	String selected; // The current address when it is usable, else the loopback address.
};

// Link local addresses cannot be reached from other machines, so they are not offered.
[[nodiscard]] RemoteHostChoice pick_remote_host(const List<IPAddress> &in_addresses, const String &in_current);

// The favorites that are folders. A folder path ends with a slash.
[[nodiscard]] Vector<String> get_folder_favorites(const Vector<String> &in_favorites);

// A shortcut is stored when the user changed it, or when it never had a default to compare with.
[[nodiscard]] bool should_save_shortcut(const Ref<Shortcut> &in_shortcut);

// Fills `out_key_events` with the key events of an action override.
// Returns false when they equal the defaults, because then nothing needs to be stored.
[[nodiscard]] bool get_override_key_events(const List<Ref<InputEvent>> &in_events, const List<Ref<InputEvent>> &in_defaults, Array &out_key_events);

// True when `in_events` is the built-in list, key events only and in the same order.
// With no built-in list there is nothing to differ from.
[[nodiscard]] bool is_same_as_builtin(const TypedArray<InputEvent> &in_events, const List<Ref<InputEvent>> *in_builtin);

// One key event per key code. Key::NONE gives none. Delete becomes Cmd+Backspace where Cmd replaces Ctrl.
[[nodiscard]] Array make_key_events(const PackedInt32Array &in_keycodes, bool in_physical);

// The built-in text editor themes. The name must be in lower case.
[[nodiscard]] bool is_default_theme_name(const String &in_lower_name);

// The enum hint of the text editor themes: the three built-in ones, then the custom files by name.
// Only the files with the "tet" extension count, and the built-in names are skipped.
[[nodiscard]] String get_theme_choices(const Vector<String> &in_file_names);

[[nodiscard]] String get_settings_file_name(int in_major, int in_minor);

// The settings file of the newest minor version that exists, counting down to minor 0.
// When none exists the name of minor 0 comes back.
template <typename Exists>
[[nodiscard]] String find_settings_file_name(int in_major, int in_minor, const Exists &in_exists) {
	int minor = in_minor;
	String name = get_settings_file_name(in_major, minor);
	while (minor > 0 && !in_exists(name)) {
		name = get_settings_file_name(in_major, --minor);
	}
	return name;
}

} //namespace EditorSettingsRules
