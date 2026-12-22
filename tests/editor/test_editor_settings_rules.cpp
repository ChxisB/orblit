/**************************************************************************/
/*  test_editor_settings_rules.cpp                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_settings_rules)

#ifdef TOOLS_ENABLED

#include "core/os/keyboard.h"
#include "core/os/os.h"
#include "editor/settings/editor_settings_rules.h"

namespace TestEditorSettingsRules {

using namespace EditorSettingsRules;

static Ref<InputEventKey> make_key(Key in_keycode) {
	return InputEventKey::create_reference(in_keycode);
}

TEST_CASE("[Editor][EditorSettingsRules] Known external editors get their own flags") {
	CHECK(guess_external_editor_flags("/usr/bin/code") == "{project} --goto {file}:{line}:{col}");
	CHECK(guess_external_editor_flags("/Applications/VSCodium") == "{project} --goto {file}:{line}:{col}");
	CHECK(guess_external_editor_flags("C:/Tools/Sublime_Text.exe") == "{project} {file}:{line}:{col}");
	CHECK(guess_external_editor_flags("/usr/bin/gvim") == "\"+call cursor({line}, {col})\" {file}");
	CHECK(guess_external_editor_flags("/usr/bin/emacs") == "emacs +{line}:{col} {file}");
	CHECK(guess_external_editor_flags("/opt/atom") == "{file}:{line}");
	CHECK(guess_external_editor_flags("/usr/bin/kate") == "{file} --line {line} --column {col}");
	CHECK(guess_external_editor_flags("/opt/rider") == "{project} --line {line} {file}");
}

TEST_CASE("[Editor][EditorSettingsRules] An unknown external editor gets no flags") {
	CHECK(guess_external_editor_flags("/usr/bin/notepad").is_empty());
	CHECK(guess_external_editor_flags("").is_empty());
}

TEST_CASE("[Editor][EditorSettingsRules] A known editor with a long name falls back to the file flag") {
	// The matched text is "jetbrains rider", which is not the plain name "rider".
	CHECK(guess_external_editor_flags("/opt/JetBrains Rider") == "{file}");
}

TEST_CASE("[Editor][EditorSettingsRules] The remote host is kept when it is a local address") {
	List<IPAddress> addresses;
	addresses.push_back(IPAddress("10.0.0.4"));
	addresses.push_back(IPAddress("192.168.1.20"));

	const RemoteHostChoice choice = pick_remote_host(addresses, "192.168.1.20");
	CHECK(choice.hints == "10.0.0.4,192.168.1.20");
	CHECK(choice.selected == "192.168.1.20");
}

TEST_CASE("[Editor][EditorSettingsRules] A remote host that is gone falls back to the loopback address") {
	List<IPAddress> addresses;
	addresses.push_back(IPAddress("10.0.0.4"));

	CHECK(pick_remote_host(addresses, "172.16.0.9").selected == "127.0.0.1");
	CHECK(pick_remote_host(List<IPAddress>(), "10.0.0.4").hints.is_empty());
}

TEST_CASE("[Editor][EditorSettingsRules] Link local addresses are not offered") {
	List<IPAddress> addresses;
	addresses.push_back(IPAddress("169.254.10.3"));
	addresses.push_back(IPAddress("fe80:0:0:0:1:2:3:4"));
	addresses.push_back(IPAddress("10.0.0.4"));

	const RemoteHostChoice choice = pick_remote_host(addresses, "169.254.10.3");
	CHECK(choice.hints == "10.0.0.4");
	CHECK(choice.selected == "127.0.0.1");
}

TEST_CASE("[Editor][EditorSettingsRules] Only the favorites that end with a slash are folders") {
	Vector<String> favorites;
	favorites.push_back("res://levels/");
	favorites.push_back("res://main.oscn");
	favorites.push_back("res://art/");

	const Vector<String> folders = get_folder_favorites(favorites);
	REQUIRE(folders.size() == 2);
	CHECK(folders[0] == "res://levels/");
	CHECK(folders[1] == "res://art/");
	CHECK(get_folder_favorites(Vector<String>()).is_empty());
}

TEST_CASE("[Editor][EditorSettingsRules] A shortcut is saved only when it differs from its default") {
	Ref<Shortcut> shortcut;
	shortcut.instantiate();
	Array defaults;
	defaults.push_back(make_key(Key::A));
	shortcut->set_events(defaults);

	// Never given a default to compare with, so the loaded events are kept.
	CHECK(should_save_shortcut(shortcut));

	shortcut->set_meta("original", defaults.duplicate(true));
	CHECK_FALSE(should_save_shortcut(shortcut));

	Array changed;
	changed.push_back(make_key(Key::B));
	shortcut->set_events(changed);
	CHECK(should_save_shortcut(shortcut));

	// Clearing the events is a change too.
	shortcut->set_events(Array());
	CHECK(should_save_shortcut(shortcut));
}

TEST_CASE("[Editor][EditorSettingsRules] An action override that equals the defaults is not stored") {
	List<Ref<InputEvent>> defaults;
	defaults.push_back(make_key(Key::SPACE));

	List<Ref<InputEvent>> same;
	same.push_back(make_key(Key::SPACE));
	Array key_events;
	CHECK_FALSE(get_override_key_events(same, defaults, key_events));
	CHECK(key_events.size() == 1);

	List<Ref<InputEvent>> changed;
	changed.push_back(make_key(Key::ENTER));
	CHECK(get_override_key_events(changed, defaults, key_events));
	REQUIRE(key_events.size() == 1);
	CHECK(Ref<InputEventKey>(key_events[0])->get_keycode() == Key::ENTER);
}

TEST_CASE("[Editor][EditorSettingsRules] An action override keeps only its key events") {
	List<Ref<InputEvent>> defaults;
	defaults.push_back(make_key(Key::SPACE));

	List<Ref<InputEvent>> events;
	Ref<InputEventMouseButton> click;
	click.instantiate();
	events.push_back(click);
	events.push_back(make_key(Key::SPACE));

	Array key_events;
	CHECK_FALSE(get_override_key_events(events, defaults, key_events));
	CHECK(key_events.size() == 1);
}

TEST_CASE("[Editor][EditorSettingsRules] Built-in events are compared in order and by key only") {
	List<Ref<InputEvent>> builtin;
	builtin.push_back(make_key(Key::A));
	builtin.push_back(make_key(Key::B));

	TypedArray<InputEvent> events;
	events.push_back(make_key(Key::A));
	events.push_back(make_key(Key::B));
	CHECK(is_same_as_builtin(events, &builtin));

	TypedArray<InputEvent> swapped;
	swapped.push_back(make_key(Key::B));
	swapped.push_back(make_key(Key::A));
	CHECK_FALSE(is_same_as_builtin(swapped, &builtin));

	TypedArray<InputEvent> shorter;
	shorter.push_back(make_key(Key::A));
	CHECK_FALSE(is_same_as_builtin(shorter, &builtin));
}

TEST_CASE("[Editor][EditorSettingsRules] Without a built-in list nothing can differ") {
	TypedArray<InputEvent> events;
	events.push_back(make_key(Key::A));
	CHECK(is_same_as_builtin(events, nullptr));
}

TEST_CASE("[Editor][EditorSettingsRules] Key codes become key events") {
	PackedInt32Array codes;
	codes.push_back((int32_t)Key::A);
	codes.push_back((int32_t)Key::NONE);
	codes.push_back((int32_t)(KeyModifierMask::CTRL | Key::S));

	const Array events = make_key_events(codes, false);
	REQUIRE(events.size() == 2);
	CHECK(Ref<InputEventKey>(events[0])->get_keycode() == Key::A);
	CHECK(Ref<InputEventKey>(events[1])->get_keycode_with_modifiers() == (KeyModifierMask::CTRL | Key::S));
	CHECK(Ref<InputEventKey>(events[0])->get_physical_keycode() == Key::NONE);

	const Array physical = make_key_events(codes, true);
	REQUIRE(physical.size() == 2);
	CHECK(Ref<InputEventKey>(physical[0])->get_physical_keycode() == Key::A);
}

TEST_CASE("[Editor][EditorSettingsRules] Delete follows the meta key convention of the OS") {
	PackedInt32Array codes;
	codes.push_back((int32_t)Key::KEY_DELETE);

	const Array events = make_key_events(codes, false);
	REQUIRE(events.size() == 1);
	const Key expected = OS::prefer_meta_over_ctrl() ? (KeyModifierMask::META | Key::BACKSPACE) : Key::KEY_DELETE;
	CHECK(Ref<InputEventKey>(events[0])->get_keycode_with_modifiers() == expected);
}

TEST_CASE("[Editor][EditorSettingsRules] Theme choices list the custom themes after the built-in ones") {
	CHECK(get_theme_choices(Vector<String>()) == "Default,Orblit 2,Custom");

	Vector<String> files;
	files.push_back("Zebra.tet");
	files.push_back("alpha.tet");
	files.push_back("notes.txt");
	files.push_back("Default.tet");
	files.push_back("CUSTOM.tet");
	files.push_back("orblit 2.tet");
	CHECK(get_theme_choices(files) == "Default,Orblit 2,Custom,Zebra,alpha");
}

TEST_CASE("[Editor][EditorSettingsRules] The settings file name carries the version") {
	CHECK(get_settings_file_name(2, 7) == "editor_settings-2.7.ores");
}

TEST_CASE("[Editor][EditorSettingsRules] The newest existing settings file is chosen") {
	const auto only_minor_four = [](const String &in_name) { return in_name == "editor_settings-2.4.ores"; };
	CHECK(find_settings_file_name(2, 7, only_minor_four) == "editor_settings-2.4.ores");

	const auto all_exist = [](const String &) { return true; };
	CHECK(find_settings_file_name(2, 7, all_exist) == "editor_settings-2.7.ores");

	// With no file at all the name of minor 0 comes back, so a new file gets a sane name.
	const auto none_exist = [](const String &) { return false; };
	CHECK(find_settings_file_name(2, 7, none_exist) == "editor_settings-2.0.ores");
	CHECK(find_settings_file_name(2, 0, none_exist) == "editor_settings-2.0.ores");
}

} //namespace TestEditorSettingsRules

#endif // TOOLS_ENABLED
