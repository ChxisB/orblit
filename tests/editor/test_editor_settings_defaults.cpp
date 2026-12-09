/**************************************************************************/
/*  test_editor_settings_defaults.cpp                                     */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_settings_defaults)

#ifdef TOOLS_ENABLED

#include "core/input/input_map.h"
#include "core/variant/typed_array.h"
#include "editor/settings/editor_settings.h"

namespace TestEditorSettingsDefaults {

static Ref<EditorSettings> make_settings() {
	Ref<EditorSettings> settings;
	settings.instantiate();
	return settings;
}

static int index_of(const List<PropertyInfo> &in_list, const String &in_name) {
	int index = 0;
	for (const PropertyInfo &info : in_list) {
		if (info.name == in_name) {
			return index;
		}
		index++;
	}
	return -1;
}

static PropertyInfo find_info(const List<PropertyInfo> &in_list, const String &in_name) {
	for (const PropertyInfo &info : in_list) {
		if (info.name == in_name) {
			return info;
		}
	}
	return PropertyInfo();
}

TEST_CASE("[Editor][EditorSettings] A new settings object holds the defaults") {
	Ref<EditorSettings> settings = make_settings();
	CHECK(settings->has_setting("interface/editor/fonts/main_font_size"));
	CHECK(int(settings->get_setting("interface/editor/fonts/main_font_size")) == 13);
	CHECK(bool(settings->get_setting("docks/scene_tree/auto_expand_to_selected")));
	CHECK(String(settings->get_setting("interface/theme/color_preset")) == "Ember");
	CHECK(int(settings->get_setting("network/debug/remote_port")) == 6007);
	CHECK_FALSE(settings->has_setting("interface/editor/fonts/no_such_setting"));
}

TEST_CASE("[Editor][EditorSettings] A default can be reverted to") {
	Ref<EditorSettings> settings = make_settings();
	CHECK(settings->has_default_value("interface/editor/fonts/main_font_size"));
	CHECK(settings->property_can_revert("interface/editor/fonts/main_font_size"));
	CHECK(int(settings->property_get_revert("interface/editor/fonts/main_font_size")) == 13);
	CHECK_FALSE(settings->property_can_revert("interface/editor/fonts/no_such_setting"));
}

TEST_CASE("[Editor][EditorSettings] Hints and flags reach the property list") {
	Ref<EditorSettings> settings = make_settings();
	List<PropertyInfo> list;
	settings->get_property_list(&list);

	const PropertyInfo size = find_info(list, "interface/editor/fonts/main_font_size");
	CHECK(size.type == Variant::INT);
	CHECK(size.hint == PROPERTY_HINT_RANGE);
	CHECK(size.hint_string == "8,48,1");
	CHECK((size.usage & PROPERTY_USAGE_EDITOR_BASIC_SETTING) != 0);

	const PropertyInfo wayland = find_info(list, "run/platforms/linuxbsd/prefer_wayland");
	CHECK((wayland.usage & PROPERTY_USAGE_RESTART_IF_CHANGED) != 0);

	const PropertyInfo hinting = find_info(list, "interface/editor/localization/ui_layout_direction");
	CHECK((hinting.usage & PROPERTY_USAGE_RESTART_IF_CHANGED) != 0);
	CHECK((hinting.usage & PROPERTY_USAGE_EDITOR_BASIC_SETTING) == 0);
}

TEST_CASE("[Editor][EditorSettings] Settings are listed in the order they were defined") {
	Ref<EditorSettings> settings = make_settings();
	List<PropertyInfo> list;
	settings->get_property_list(&list);

	const int first = index_of(list, "interface/editor/localization/localize_settings");
	const int font = index_of(list, "interface/editor/fonts/main_font_size");
	const int run = index_of(list, "run/output/max_lines");
	const int last = index_of(list, "project_manager/default_renderer");
	CHECK(first >= 0);
	CHECK(first < font);
	CHECK(font < run);
	CHECK(run < last);
}

TEST_CASE("[Editor][EditorSettings] The Orblit 2 text theme has a fixed order") {
	const HashMap<StringName, Color> colors = EditorSettings::get_orblit2_text_editor_theme();
	CHECK(colors.size() == 42);
	CHECK(colors.begin()->key == "text_editor/theme/highlighting/symbol_color");
	CHECK(colors.has("text_editor/theme/highlighting/error_underline_color"));
	CHECK(colors["text_editor/theme/highlighting/caret_background_color"] == Color(0, 0, 0));
}

TEST_CASE("[Editor][EditorSettings] Only customized shortcuts are saved") {
	Ref<EditorSettings> settings = make_settings();

	Ref<Shortcut> untouched;
	untouched.instantiate();
	Array defaults;
	defaults.push_back(InputEventKey::create_reference(Key::F9));
	untouched->set_events(defaults);
	settings->add_shortcut("test/untouched", untouched);

	Ref<Shortcut> customized;
	customized.instantiate();
	customized->set_events(defaults);
	settings->add_shortcut("test/customized", customized);
	Array changed;
	changed.push_back(InputEventKey::create_reference(Key::F10));
	customized->set_events(changed);

	const Array saved = settings->get("shortcuts");
	REQUIRE(saved.size() == 1);
	CHECK(String(Dictionary(saved[0])["name"]) == "test/customized");
}

TEST_CASE("[Editor][EditorSettings] Shortcuts that come from the settings file are kept") {
	Ref<EditorSettings> settings = make_settings();

	Dictionary entry;
	entry["name"] = "test/loaded";
	Array events;
	events.push_back(InputEventKey::create_reference(Key::F11));
	entry["shortcuts"] = events;
	Array stored;
	stored.push_back(entry);
	settings->set("shortcuts", stored);

	CHECK(settings->has_shortcut("test/loaded"));
	const Array saved = settings->get("shortcuts");
	REQUIRE(saved.size() == 1);
	CHECK(String(Dictionary(saved[0])["name"]) == "test/loaded");
}

TEST_CASE("[Editor][EditorSettings] An action override equal to the built-in list is forgotten") {
	Ref<EditorSettings> settings = make_settings();
	const List<Ref<InputEvent>> *builtin = InputMap::get_singleton()->get_builtins_with_feature_overrides_applied().getptr("ui_accept");
	REQUIRE(builtin);

	TypedArray<InputEvent> custom;
	custom.push_back(InputEventKey::create_reference(Key::F12));
	settings->set_builtin_action_override("ui_accept", custom);
	CHECK(settings->get_builtin_action_overrides("ui_accept").size() == 1);
	const Array saved = settings->get("builtin_action_overrides");
	CHECK(saved.size() == 1);

	TypedArray<InputEvent> original;
	for (const Ref<InputEvent> &event : *builtin) {
		original.push_back(event);
	}
	settings->set_builtin_action_override("ui_accept", original);
	CHECK(settings->get_builtin_action_overrides("ui_accept").size() == 0);
	CHECK(Array(settings->get("builtin_action_overrides")).size() == 0);
}

TEST_CASE("[Editor][EditorSettings] Setting nil removes a setting") {
	Ref<EditorSettings> settings = make_settings();
	settings->set_setting("test_group/value", 4);
	CHECK(settings->has_setting("test_group/value"));
	settings->set_setting("test_group/value", Variant());
	CHECK_FALSE(settings->has_setting("test_group/value"));
}

} //namespace TestEditorSettingsDefaults

#endif // TOOLS_ENABLED
