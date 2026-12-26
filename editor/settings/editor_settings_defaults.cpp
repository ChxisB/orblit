/**************************************************************************/
/*  editor_settings_defaults.cpp                                          */

#include "core/io/certs_compressed.gen.h"
#include "core/os/os.h"
#include "core/version.h"
#include "editor/docks/dock_tab_container.h"
#include "editor/editor_node.h"
#include "editor/inspector/editor_property_name_processor.h"
#include "editor/project_manager/engine_update_label.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_theme_manager.h"
#include "scene/resources/animation.h"
#include "scene/ui/color_picker.h"
#include "systems/display/display_system.h"

#include <initializer_list>

namespace {

enum RowFlags : uint8_t {
	NO_FLAGS = 0,
	BASIC = 1,
	RESTART = 2,
};

constexpr uint32_t USAGE_RESTART = PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_RESTART_IF_CHANGED;
constexpr uint32_t USAGE_BASIC = PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_EDITOR_BASIC_SETTING;
constexpr uint32_t USAGE_BASIC_RESTART = USAGE_RESTART | PROPERTY_USAGE_EDITOR_BASIC_SETTING;

// One setting with its default. A row with a type also registers a property hint.
// A row without a type is a plain default and the inspector derives the info.
struct SettingRow {
	StringName key;
	Variant value;
	uint8_t flags = NO_FLAGS;
	Variant::Type type = Variant::NIL;
	PropertyHint hint = PROPERTY_HINT_NONE;
	String hint_string = "";
	uint32_t usage = PROPERTY_USAGE_DEFAULT;
};

bool detect_android_editor() {
#ifdef ANDROID_ENABLED
	return !OS::get_singleton()->has_feature("xr_editor");
#else
	return false;
#endif
}

// Appends one "Screen N:index" choice for every screen that is connected.
String with_screen_choices(String in_hints) {
	const int count = DisplaySystem::get_singleton()->get_screen_count();
	for (int i = 0; i < count; i++) {
		in_hints += ",Screen " + itos(i + 1) + ":" + itos(i);
	}
	return in_hints;
}

String tablet_driver_hints() {
#ifdef WINDOWS_ENABLED
	String tablet_hints = "Use Project Settings:-1";
	for (int i = 0; i < DisplaySystem::get_singleton()->tablet_get_driver_count(); i++) {
		String drv_name = DisplaySystem::get_singleton()->tablet_get_driver_name(i);
		if (EditorPropertyNameProcessor::get_singleton()) {
			drv_name = EditorPropertyNameProcessor::get_singleton()->process_name(drv_name, EditorPropertyNameProcessor::STYLE_CAPITALIZED); // Note: EditorPropertyNameProcessor is not available when doctool is used, but this value is not part of docs.
		}
		tablet_hints += vformat(",%s:%d", drv_name, i);
	}
	return tablet_hints;
#else
	return "Default:-1";
#endif
}

// The highlight colors that the simple settings page shows. Names are relative to the highlighting group.
bool is_basic_highlight_color(const StringName &in_key) {
	static const char *const BASIC_COLORS[] = {
		"symbol_color",
		"keyword_color",
		"control_flow_keyword_color",
		"base_type_color",
		"engine_type_color",
		"user_type_color",
		"comment_color",
		"doc_comment_color",
		"string_color",
		"string_placeholder_color",
		"background_color",
		"text_color",
		"line_number_color",
		"safe_line_number_color",
		"caret_color",
		"caret_background_color",
		"text_selected_color",
		"selection_color",
		"brace_mismatch_color",
		"current_line_color",
		"line_length_guideline_color",
		"word_highlighted_color",
		"number_color",
		"function_color",
		"member_variable_color",
		"mark_color",
		"warning_underline_color",
		"error_underline_color",
	};
	const String group = "text_editor/theme/highlighting/";
	const String name = in_key;
	if (!name.begins_with(group)) {
		return false;
	}
	const String leaf = name.substr(group.length());
	for (const char *color : BASIC_COLORS) {
		if (leaf == color) {
			return true;
		}
	}
	return false;
}

// Hints of the game embed choice. The XR and Android editors offer fewer modes.
String game_embed_mode_choices() {
#ifdef ANDROID_ENABLED
	if (OS::get_singleton()->has_feature("xr_editor")) {
		return "Disabled:-1";
	}
	return "Disabled:-1,Auto (based on screen size):0,Enabled:1";
#else
	return "Disabled:-1,Use Per-Project Configuration:0,Embed Game:1,Make Game Workspace Floating:2";
#endif
}

} //namespace

class EditorSettingsDefaults final {
	EditorSettings &settings;
	const bool is_android_editor = detect_android_editor();
	const bool has_touchscreen_ui = DisplaySystem::get_singleton()->is_touchscreen_available();

	void add(std::initializer_list<SettingRow> in_rows);

	void add_window_settings();
	void add_font_settings();
	void add_behavior_settings();
	void add_inspector_settings();
	void add_theme_settings();
	void add_touch_and_tab_settings();
	void add_filesystem_settings();
	void add_dock_settings();
	void add_text_editor_colors();
	void add_text_editor_appearance();
	void add_text_editor_behavior();
	void add_gizmo_settings();
	void add_spatial_view_settings();
	void add_planar_settings();
	void add_animation_audio_shader_settings();
	void add_visual_and_export_settings();
	void add_run_settings();
	void add_network_and_debugger_settings();
	void add_project_manager_settings();

public:
	explicit EditorSettingsDefaults(EditorSettings &in_settings) :
			settings(in_settings) {}

	void load();
	void apply_extra_config(const Ref<ConfigFile> &in_extra_config);
};

void EditorSettingsDefaults::add(std::initializer_list<SettingRow> in_rows) {
	for (const SettingRow &row : in_rows) {
		settings._initial_set(row.key, row.value, (row.flags & BASIC) != 0);
		if (row.type != Variant::NIL) {
			settings.hints[row.key] = PropertyInfo(row.type, row.key, row.hint, row.hint_string, row.usage);
		}
		if ((row.flags & RESTART) != 0) {
			settings.set_restart_if_changed(row.key, true);
		}
	}
}

void EditorSettingsDefaults::add_window_settings() {
	const String dock_tab_style_hint = "Text Only,Icon Only,Text and Icon";
	add({
			{ "interface/editor/localization/localize_settings", true, NO_FLAGS, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "interface/editor/docks/dock_tab_style", DockTabContainer::TabStyle::TEXT_ONLY, BASIC, Variant::INT, PROPERTY_HINT_ENUM, dock_tab_style_hint },
			{ "interface/editor/docks/bottom_dock_tab_style", DockTabContainer::TabStyle::TEXT_AND_ICON, BASIC, Variant::INT, PROPERTY_HINT_ENUM, dock_tab_style_hint },
			{ "interface/editor/docks/main_screen_dock_tab_style", is_android_editor ? DockTabContainer::TabStyle::ICON_ONLY : DockTabContainer::TabStyle::TEXT_AND_ICON, BASIC, Variant::INT, PROPERTY_HINT_ENUM, dock_tab_style_hint },
			{ "interface/editor/localization/ui_layout_direction", 0, NO_FLAGS, Variant::INT, PROPERTY_HINT_ENUM, "Based on Application Locale,Left-to-Right,Right-to-Left,Based on System Locale", USAGE_RESTART },
	});

	// The first choice names the scale that "Auto" gives on this display.
	const String display_scale_hint_string = vformat("Auto (%d%%),75%%,100%%,125%%,150%%,175%%,200%%,Custom", Math::round(EditorSettings::get_auto_display_scale() * 100));
	add({
			{ "interface/editor/appearance/display_scale", 0, NO_FLAGS, Variant::INT, PROPERTY_HINT_ENUM, display_scale_hint_string, USAGE_BASIC_RESTART },
			{ "interface/editor/appearance/custom_display_scale", 1.0, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0.5,3,0.01", USAGE_BASIC_RESTART },
	});

	const String ed_screen_hints = with_screen_choices("Auto (Remembers last position):-5,Screen With Mouse Pointer:-4,Screen With Keyboard Focus:-3,Primary Screen:-2");
	const String tablet_hints = tablet_driver_hints();
	const String project_manager_screen_hints = with_screen_choices("Screen With Mouse Pointer:-4,Screen With Keyboard Focus:-3,Primary Screen:-2");
	const String update_hint = vformat("Disable Update Checks,Auto (%s),Check Newest Preview,Check Newest Stable,Check Newest Patch", (str_compare(ORBLIT_VERSION_STATUS, "stable") == 0) ? "Stable" : "Preview");
	add({
			{ "interface/editor/appearance/editor_screen", EditorSettings::InitialScreen::INITIAL_SCREEN_AUTO, NO_FLAGS, Variant::INT, PROPERTY_HINT_ENUM, ed_screen_hints },
			{ "interface/editor/input/tablet_driver", -1, NO_FLAGS, Variant::INT, PROPERTY_HINT_ENUM, tablet_hints },
			{ "interface/editor/appearance/project_manager_screen", EditorSettings::InitialScreen::INITIAL_SCREEN_PRIMARY, NO_FLAGS, Variant::INT, PROPERTY_HINT_ENUM, project_manager_screen_hints },
			{ "network/connection/check_for_updates", EngineUpdateLabel::UpdateMode::AUTO, BASIC, Variant::INT, PROPERTY_HINT_ENUM, update_hint },
			{ "interface/editor/appearance/use_embedded_menu", false, NO_FLAGS, Variant::BOOL, PROPERTY_HINT_NONE, "", USAGE_BASIC },
			{ "interface/editor/appearance/use_native_file_dialogs", false, NO_FLAGS, Variant::BOOL, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT },
			{ "interface/editor/appearance/expand_to_title", true, NO_FLAGS, Variant::BOOL, PROPERTY_HINT_NONE, "", USAGE_BASIC_RESTART },
			{ "interface/editor/appearance/max_sticky_tree_items", 6, BASIC, Variant::INT, PROPERTY_HINT_RANGE, "0,16" },
	});
}

void EditorSettingsDefaults::add_font_settings() {
#ifdef MACOS_ENABLED
	const String font_hinting_hint = "Auto (None),None,Light,Normal";
#else
	const String font_hinting_hint = "Auto (Light),None,Light,Normal";
#endif
	add({
			{ "interface/editor/fonts/main_font_size", 13, BASIC, Variant::INT, PROPERTY_HINT_RANGE, "8,48,1" },
			{ "interface/editor/fonts/code_font_size", 14, BASIC, Variant::INT, PROPERTY_HINT_RANGE, "8,48,1" },
			{ "interface/editor/fonts/main_font_custom_opentype_features", "" },
			{ "interface/editor/fonts/code_font_contextual_ligatures", 1, NO_FLAGS, Variant::INT, PROPERTY_HINT_ENUM, "Enabled,Disable Contextual Alternates (Coding Ligatures),Use Custom OpenType Feature Set" },
			{ "interface/editor/fonts/code_font_custom_opentype_features", "" },
			{ "interface/editor/fonts/code_font_custom_variations", "" },
			{ "interface/editor/fonts/font_antialiasing", 1, BASIC, Variant::INT, PROPERTY_HINT_ENUM, "None,Grayscale,LCD Subpixel" },
			{ "interface/editor/fonts/font_hinting", 0, BASIC, Variant::INT, PROPERTY_HINT_ENUM, font_hinting_hint },
			{ "interface/editor/fonts/font_subpixel_positioning", 1, NO_FLAGS, Variant::INT, PROPERTY_HINT_ENUM, "Disabled,Auto,One Half of a Pixel,One Quarter of a Pixel" },
			{ "interface/editor/fonts/font_disable_embedded_bitmaps", true, NO_FLAGS, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "interface/editor/fonts/font_allow_msdf", true, NO_FLAGS, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "interface/editor/fonts/main_font", "", NO_FLAGS, Variant::STRING, PROPERTY_HINT_GLOBAL_FILE, "*.ttf,*.otf,*.woff,*.woff2,*.pfb,*.pfm" },
			{ "interface/editor/fonts/main_font_bold", "", NO_FLAGS, Variant::STRING, PROPERTY_HINT_GLOBAL_FILE, "*.ttf,*.otf,*.woff,*.woff2,*.pfb,*.pfm" },
			{ "interface/editor/fonts/code_font", "", NO_FLAGS, Variant::STRING, PROPERTY_HINT_GLOBAL_FILE, "*.ttf,*.otf,*.woff,*.woff2,*.pfb,*.pfm" },
	});
}

void EditorSettingsDefaults::add_behavior_settings() {
	add({
			{ "interface/editor/timers/dragging_hover_wait_seconds", 0.5, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0.01,10,0.01,or_greater,suffix:s" },
			{ "interface/editor/behavior/separate_distraction_mode", false, BASIC },
			{ "interface/editor/behavior/automatically_open_screenshots", true, BASIC },
			{ "interface/editor/display/single_window_mode", false, NO_FLAGS, Variant::BOOL, PROPERTY_HINT_NONE, "", USAGE_BASIC_RESTART },
			{ "interface/editor/input/mouse_extra_buttons_navigate_history", true },
			{ "interface/editor/behavior/save_each_scene_on_quit", true, BASIC },
			{ "interface/editor/behavior/save_on_focus_loss", false, BASIC, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "interface/editor/appearance/accept_dialog_cancel_ok_buttons", 0, NO_FLAGS, Variant::INT, PROPERTY_HINT_ENUM, vformat("Auto (%s),Cancel First,OK First", DisplaySystem::get_singleton()->get_swap_cancel_ok() ? "OK First" : "Cancel First"), USAGE_RESTART },
	});

#ifdef DEV_ENABLED
	const String toggle_hint = "Auto (Enabled),Enabled,Disabled";
#else
	const String toggle_hint = "Auto (Disabled),Enabled,Disabled";
#endif
	add({
			{ "interface/editor/behavior/show_internal_errors_in_toast_notifications", 0, NO_FLAGS, Variant::INT, PROPERTY_HINT_ENUM, toggle_hint },
			{ "interface/editor/appearance/show_update_spinner", 0, NO_FLAGS, Variant::INT, PROPERTY_HINT_ENUM, toggle_hint },
			{ "interface/editor/display/keep_screen_on", false, BASIC },
			{ "interface/editor/timers/low_processor_mode_sleep_usec", 6900, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "1,100000,1", USAGE_RESTART },
			{ "interface/editor/timers/unfocused_low_processor_mode_sleep_usec", 100000, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "1,1000000,1", USAGE_RESTART },
			{ "interface/editor/behavior/import_resources_when_unfocused", false, BASIC, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "interface/editor/display/vsync_mode", 1, BASIC, Variant::INT, PROPERTY_HINT_ENUM, "Disabled,Enabled,Adaptive,Mailbox" },
			{ "interface/editor/display/update_continuously", false, NO_FLAGS, Variant::BOOL, PROPERTY_HINT_NONE, "" },
	});

	add({
			{ "interface/editor/appearance/collapse_main_menu", is_android_editor, NO_FLAGS, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "interface/editor/appearance/show_renderer_selector", false, NO_FLAGS, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "docks/scene_tree/derive_script_globals_by_name", true },
			{ "docks/scene_tree/ask_before_revoking_unique_name", true },
	});
}

void EditorSettingsDefaults::add_inspector_settings() {
	PackedStringArray open_in_new_inspector_defaults;
	open_in_new_inspector_defaults.push_back("Script"); // The script editor needs this.
	add({
			{ "interface/inspector/max_array_dictionary_items_per_page", 20, BASIC, Variant::INT, PROPERTY_HINT_RANGE, "10,100,1" },
			{ "interface/inspector/show_low_level_opentype_features", false, NO_FLAGS, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "interface/inspector/float_drag_speed", 5.0, BASIC, Variant::FLOAT, PROPERTY_HINT_RANGE, "0.1,100,0.01" },
			{ "interface/inspector/integer_drag_speed", 0.5, BASIC, Variant::FLOAT, PROPERTY_HINT_RANGE, "0.1,10,0.01" },
			{ "interface/inspector/nested_color_mode", 0, BASIC, Variant::INT, PROPERTY_HINT_ENUM, "Containers & Resources,Resources,External Resources" },
			{ "interface/inspector/delimitate_all_container_and_resources", true, NO_FLAGS, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "interface/inspector/default_property_name_style", EditorPropertyNameProcessor::STYLE_CAPITALIZED, NO_FLAGS, Variant::INT, PROPERTY_HINT_ENUM, "Raw (e.g. \"z_index\"),Capitalized (e.g. \"Z Index\"),Localized (e.g. \"Z Index\")", PROPERTY_USAGE_DEFAULT },
			{ "interface/inspector/default_float_step", 0.001, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0.0000001,1,0.0000001", USAGE_BASIC },
			{ "interface/inspector/disable_folding", false, NO_FLAGS, Variant::BOOL, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT },
			{ "interface/inspector/auto_unfold_foreign_scenes", true, NO_FLAGS, Variant::BOOL, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT },
			{ "interface/inspector/horizontal_vector2_editing", false, NO_FLAGS, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "interface/inspector/horizontal_vector_types_editing", true, NO_FLAGS, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "interface/inspector/open_resources_in_current_inspector", true, NO_FLAGS, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "interface/inspector/resources_to_open_in_new_inspector", open_in_new_inspector_defaults },
			{ "interface/accessibility/accessibility_support", 0, BASIC | RESTART, Variant::INT, PROPERTY_HINT_ENUM, "Auto (When Screen Reader is Running),Always Active,Disabled" },
			{ "interface/accessibility/property_descriptions", true, BASIC, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "interface/inspector/default_color_picker_mode", (int32_t)ColorPicker::MODE_RGB, BASIC, Variant::INT, PROPERTY_HINT_ENUM, "RGB,HSV,RAW,OKHSL" },
			{ "interface/inspector/default_color_picker_shape", (int32_t)ColorPicker::SHAPE_VHS_CIRCLE, BASIC, Variant::INT, PROPERTY_HINT_ENUM, "HSV Rectangle,HSV Rectangle Wheel,VHS Circle,OKHSL Circle,OK HS Rectangle:5,OK HL Rectangle" },
			{ "interface/inspector/color_picker_show_intensity", true, BASIC, Variant::BOOL, PROPERTY_HINT_NONE, "" },
	});
}

void EditorSettingsDefaults::add_theme_settings() {
	add({
			{ "interface/theme/follow_system_theme", false, BASIC, Variant::BOOL, PROPERTY_HINT_ENUM, "" },
			{ "interface/theme/style", "Modern", BASIC, Variant::STRING, PROPERTY_HINT_ENUM, "Modern,Classic" },
			{ "interface/theme/color_preset", "Ember", BASIC, Variant::STRING, PROPERTY_HINT_ENUM, "Ember,Graphite,Orchid,Tide,Breeze Dark,Orblit 2,Orblit 3,Gray,Light,Solarized (Dark),Solarized (Light),Black (OLED),Custom" },
			{ "interface/theme/spacing_preset", "Default", BASIC, Variant::STRING, PROPERTY_HINT_ENUM, "Compact,Default,Spacious,Custom" },
			{ "interface/theme/icon_and_font_color", 0, NO_FLAGS, Variant::INT, PROPERTY_HINT_ENUM, "Auto,Dark,Light" },
			{ "interface/theme/base_color", Color::hex(0x17120Fff), BASIC, Variant::COLOR, PROPERTY_HINT_NONE, "" },
			{ "interface/theme/accent_color", Color(1.0, 0.478, 0.0), BASIC, Variant::COLOR, PROPERTY_HINT_NONE, "" },
			{ "interface/theme/use_system_accent_color", false, BASIC, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "interface/theme/contrast", 0.3, BASIC, Variant::FLOAT, PROPERTY_HINT_RANGE, "-1,1,0.01" },
			{ "interface/theme/draw_extra_borders", false, NO_FLAGS, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "interface/theme/icon_saturation", 2.0, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0,2,0.01" },
			{ "interface/theme/draw_relationship_lines", (int32_t)EditorThemeManager::RELATIONSHIP_SELECTED_ONLY, NO_FLAGS, Variant::INT, PROPERTY_HINT_ENUM, "None,Selected Only,All" },
			{ "interface/theme/relationship_line_opacity", 0.1, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0.00,1,0.01" },
			{ "interface/theme/border_size", 0, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "0,2,1" },
			{ "interface/theme/corner_radius", 8, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "0,12,1" },
			{ "interface/theme/base_spacing", 4, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "0,8,1" },
			{ "interface/theme/additional_spacing", 0, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "0,8,1" },
			{ "interface/theme/use_monospace_font_for_editor_symbols", true, BASIC, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "interface/theme/custom_theme", "", NO_FLAGS, Variant::STRING, PROPERTY_HINT_GLOBAL_FILE, "*.oresb,*.ores,*.theme", PROPERTY_USAGE_DEFAULT },
	});
}

void EditorSettingsDefaults::add_touch_and_tab_settings() {
	// The XR editor keeps the touch helpers off even though it reports a touch screen.
	const bool is_native_touchscreen = has_touchscreen_ui && !OS::get_singleton()->has_feature("xr_editor");
	const String touch_actions_panel_hints = "Disabled:0,Embedded Panel:1,Floating Panel:2";
	add({
			{ "interface/touchscreen/enable_touch_optimizations", is_native_touchscreen, NO_FLAGS, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "interface/touchscreen/enable_long_press_as_right_click", is_native_touchscreen, RESTART, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "interface/touchscreen/haptic_on_long_press", is_native_touchscreen, RESTART, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "interface/touchscreen/enable_pan_and_scale_gestures", has_touchscreen_ui, RESTART, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "interface/touchscreen/scale_gizmo_handles", has_touchscreen_ui ? 2 : 1, RESTART, Variant::FLOAT, PROPERTY_HINT_RANGE, "1,5,1" },
			{ "interface/touchscreen/touch_actions_panel", 1, BASIC, Variant::INT, PROPERTY_HINT_ENUM, touch_actions_panel_hints },
			{ "interface/scene_tabs/display_close_button", 1, NO_FLAGS, Variant::INT, PROPERTY_HINT_ENUM, "Never,If Tab Active,Always" },
			{ "interface/scene_tabs/show_thumbnail_on_hover", true },
			{ "interface/scene_tabs/maximum_width", 350, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "0,9999,1", PROPERTY_USAGE_DEFAULT },
			{ "interface/scene_tabs/show_script_button", false, BASIC },
			{ "interface/scene_tabs/restore_scenes_on_load", true, BASIC },
			{ "interface/scene_tabs/auto_select_current_scene_file", false, BASIC, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "interface/multi_window/enable", true, BASIC | RESTART, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "interface/multi_window/restore_windows_on_load", true, BASIC, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "interface/multi_window/maximize_window", false, BASIC, Variant::BOOL, PROPERTY_HINT_NONE, "" },
	});
}

void EditorSettingsDefaults::add_filesystem_settings() {
	const String fs_dir_default_project_path = OS::get_singleton()->has_environment("HOME") ? OS::get_singleton()->get_environment("HOME") : OS::get_singleton()->get_system_dir(OS::SYSTEM_DIR_DOCUMENTS);
	add({
			{ "filesystem/external_programs/raster_image_editor", "", BASIC, Variant::STRING, PROPERTY_HINT_GLOBAL_FILE, "" },
			{ "filesystem/external_programs/vector_image_editor", "", BASIC, Variant::STRING, PROPERTY_HINT_GLOBAL_FILE, "" },
			{ "filesystem/external_programs/audio_editor", "", BASIC, Variant::STRING, PROPERTY_HINT_GLOBAL_FILE, "" },
			{ "filesystem/external_programs/spatial_model_editor", "", BASIC, Variant::STRING, PROPERTY_HINT_GLOBAL_FILE, "" },
			{ "filesystem/external_programs/terminal_emulator", "", BASIC, Variant::STRING, PROPERTY_HINT_GLOBAL_FILE, "" },
			{ "filesystem/external_programs/terminal_emulator_flags", "", NO_FLAGS, Variant::STRING, PROPERTY_HINT_PLACEHOLDER_TEXT, "Call flags with placeholder: {directory}." },
			{ "filesystem/directories/autoscan_project_path", "", NO_FLAGS, Variant::STRING, PROPERTY_HINT_GLOBAL_DIR, "" },
			{ "filesystem/directories/default_project_path", fs_dir_default_project_path, BASIC, Variant::STRING, PROPERTY_HINT_GLOBAL_DIR, "" },
			{ "filesystem/on_save/compress_binary_resources", true },
			{ "filesystem/on_save/safe_save_on_backup_then_rename", true },
			{ "filesystem/on_save/warn_on_saving_large_text_resources", true },
			{ "filesystem/file_server/port", 6010 },
			{ "filesystem/file_server/password", "" },
			{ "filesystem/file_dialog/show_hidden_files", false },
			{ "filesystem/file_dialog/display_mode", 0, NO_FLAGS, Variant::INT, PROPERTY_HINT_ENUM, "Thumbnails,List" },
			{ "filesystem/file_dialog/thumbnail_size", 64, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "32,128,16" },
			{ "filesystem/quick_open_dialog/max_results", 100, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "0,10000,1", PROPERTY_USAGE_DEFAULT },
			{ "filesystem/quick_open_dialog/instant_preview", false },
			{ "filesystem/quick_open_dialog/show_search_highlight", true },
			{ "filesystem/quick_open_dialog/enable_fuzzy_matching", true },
			{ "filesystem/quick_open_dialog/max_fuzzy_misses", 2, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "0,10,1", PROPERTY_USAGE_DEFAULT },
			{ "filesystem/quick_open_dialog/include_addons", false },
			{ "filesystem/quick_open_dialog/default_display_mode", 0, NO_FLAGS, Variant::INT, PROPERTY_HINT_ENUM, "Adaptive,Last Used" },
			{ "filesystem/import/blender/blender_path", "", NO_FLAGS, Variant::STRING, PROPERTY_HINT_GLOBAL_FILE, "", USAGE_BASIC_RESTART },
			{ "filesystem/import/blender/rpc_port", 6011, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "0,65535,1", USAGE_RESTART },
			{ "filesystem/import/blender/rpc_server_uptime", 5, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0,300,1,or_greater,suffix:s", USAGE_RESTART },
			{ "filesystem/import/fbx/fbx2gltf_path", "", NO_FLAGS, Variant::STRING, PROPERTY_HINT_GLOBAL_FILE, "", USAGE_RESTART },
			{ "filesystem/tools/oidn/oidn_denoise_path", "", NO_FLAGS, Variant::STRING, PROPERTY_HINT_GLOBAL_DIR, "", PROPERTY_USAGE_DEFAULT },
	});
}

void EditorSettingsDefaults::add_dock_settings() {
	add({
			{ "docks/scene_tree/ask_before_deleting_related_animation_tracks", true },
			{ "docks/scene_tree/start_create_dialog_fully_expanded", false },
			{ "docks/scene_tree/auto_expand_to_selected", true },
			{ "docks/scene_tree/center_node_on_reparent", false },
			{ "docks/scene_tree/hide_filtered_out_parents", true },
			{ "docks/scene_tree/accessibility_warnings", false },
			{ "docks/filesystem/thumbnail_size", 64, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "32,224,16" },
			{ "docks/filesystem/always_show_folders", true },
			{ "docks/filesystem/textfile_extensions", "txt,md,cfg,ini,log,json,yml,yaml,toml,xml,c,h,cpp,hpp" },
			{ "docks/filesystem/other_file_extensions", "ico,icns" },
			{ "docks/filesystem/automatically_open_created_scripts", true },
			{ "docks/filesystem/ask_before_moving_files", true },
			{ "docks/property_editor/auto_refresh_interval", 0.2, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0.01,1,0.001" },
			{ "docks/property_editor/subresource_hue_tint", 0.75, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0,1,0.01" },
	});
}

void EditorSettingsDefaults::add_text_editor_colors() {
	add({
			{ "text_editor/theme/color_theme", "Default", BASIC, Variant::STRING, PROPERTY_HINT_ENUM, "Default,Orblit 2,Custom" },
	});

	// EditorThemeManager overwrites these, but they stay visible in a few edge cases.
	const HashMap<StringName, Color> text_colors = EditorSettings::get_orblit2_text_editor_theme();
	for (const KeyValue<StringName, Color> &text_color : text_colors) {
		const uint8_t flags = is_basic_highlight_color(text_color.key) ? BASIC : NO_FLAGS;
		add({ { text_color.key, text_color.value, flags, Variant::COLOR, PROPERTY_HINT_NONE, "" } });
	}
}

void EditorSettingsDefaults::add_text_editor_appearance() {
	add({
			{ "text_editor/appearance/enable_inline_color_picker", true, BASIC, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "text_editor/appearance/breadcrumbs/show_breadcrumbs", true, BASIC },
			{ "text_editor/appearance/caret/type", 0, NO_FLAGS, Variant::INT, PROPERTY_HINT_ENUM, "Line,Block" },
			{ "text_editor/appearance/caret/caret_blink", true, BASIC },
			{ "text_editor/appearance/caret/caret_blink_interval", 0.5, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0.1,10,0.01" },
			{ "text_editor/appearance/caret/highlight_current_line", true, BASIC },
			{ "text_editor/appearance/caret/highlight_all_occurrences", true, BASIC },
			{ "text_editor/appearance/guidelines/show_line_length_guidelines", true, BASIC },
			{ "text_editor/appearance/guidelines/show_indent_guides", true, BASIC },
			{ "text_editor/appearance/guidelines/line_length_guideline_soft_column", 80, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "20,160,1" },
			{ "text_editor/appearance/guidelines/line_length_guideline_hard_column", 100, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "20,160,1" },
			{ "text_editor/appearance/gutters/show_line_numbers", true, BASIC },
			{ "text_editor/appearance/gutters/line_numbers_zero_padded", false, BASIC },
			{ "text_editor/appearance/gutters/highlight_type_safe_lines", true, BASIC },
			{ "text_editor/appearance/gutters/show_info_gutter", true, BASIC },
			{ "text_editor/appearance/minimap/show_minimap", true, BASIC },
			{ "text_editor/appearance/minimap/minimap_width", 80, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "50,250,1" },
			{ "text_editor/appearance/drag_and_drop_info/show_drag_and_drop_info", true, BASIC },
			{ "text_editor/appearance/lines/code_folding", true, BASIC },
			{ "text_editor/appearance/lines/word_wrap", 0, BASIC, Variant::INT, PROPERTY_HINT_ENUM, "None,Boundary" },
			{ "text_editor/appearance/lines/autowrap_mode", 3, NO_FLAGS, Variant::INT, PROPERTY_HINT_ENUM, "Arbitrary:1,Word:2,Word (Smart):3" },
			{ "text_editor/appearance/whitespace/draw_tabs", true, BASIC },
			{ "text_editor/appearance/whitespace/draw_spaces", false, BASIC },
			{ "text_editor/appearance/whitespace/line_spacing", 4, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "-10,50,1" },
	});
}

void EditorSettingsDefaults::add_text_editor_behavior() {
	PackedStringArray extensions;
	extensions.push_back("oshader");
	add({
			{ "text_editor/behavior/general/empty_selection_clipboard", true },
			{ "text_editor/behavior/general/find_in_file_extensions", extensions },
			{ "text_editor/behavior/navigation/move_caret_on_right_click", true, BASIC },
			{ "text_editor/behavior/navigation/scroll_past_end_of_file", false, BASIC },
			{ "text_editor/behavior/navigation/smooth_scrolling", true, BASIC },
			{ "text_editor/behavior/navigation/v_scroll_speed", 80, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "1,10000,1" },
			{ "text_editor/behavior/navigation/drag_and_drop_selection", true, BASIC },
			{ "text_editor/behavior/navigation/stay_in_script_editor_on_node_selected", true, BASIC },
			{ "text_editor/behavior/navigation/open_script_when_connecting_signal_to_existing_method", true, BASIC },
			{ "text_editor/behavior/navigation/use_default_word_separators", true },
			{ "text_editor/behavior/navigation/use_custom_word_separators", false },
			{ "text_editor/behavior/navigation/custom_word_separators", "" },
			{ "text_editor/behavior/indent/type", 0, BASIC, Variant::INT, PROPERTY_HINT_ENUM, "Tabs,Spaces" },
			{ "text_editor/behavior/indent/size", 4, BASIC, Variant::INT, PROPERTY_HINT_RANGE, "1,64,1" },
			{ "text_editor/behavior/indent/auto_indent", true },
			{ "text_editor/behavior/indent/indent_wrapped_lines", true },
			{ "text_editor/behavior/files/trim_trailing_whitespace_on_save", false },
			{ "text_editor/behavior/files/trim_final_newlines_on_save", true },
			{ "text_editor/behavior/files/autosave_interval_secs", 0 },
			{ "text_editor/behavior/files/restore_scripts_on_load", true },
			{ "text_editor/behavior/files/convert_indent_on_save", true },
			{ "text_editor/behavior/files/auto_reload_scripts_on_external_change", true },
			{ "text_editor/behavior/files/auto_reload_and_parse_scripts_on_save", true },
			{ "text_editor/behavior/files/open_dominant_script_on_scene_change", false, BASIC },
			{ "text_editor/behavior/files/drop_preload_resources_as_uid", true, BASIC },
			{ "text_editor/behavior/diagnostics/enable_tooltips", true, BASIC },
			{ "text_editor/behavior/documentation/enable_tooltips", true, BASIC },
			{ "text_editor/script_list/show_members_overview", true, BASIC },
			{ "text_editor/script_list/sort_members_outline_alphabetically", false, BASIC },
			{ "text_editor/script_list/script_temperature_enabled", true },
			{ "text_editor/script_list/script_temperature_history_size", 15 },
			{ "text_editor/script_list/highlight_scene_scripts", true },
			{ "text_editor/script_list/group_help_pages", true },
			{ "text_editor/script_list/sort_scripts_by", 0, NO_FLAGS, Variant::INT, PROPERTY_HINT_ENUM, "None:2,Name:0,Path:1" },
			{ "text_editor/script_list/list_script_names_as", 0, NO_FLAGS, Variant::INT, PROPERTY_HINT_ENUM, "Name,Parent Directory And Name,Full Path" },
			{ "text_editor/external/exec_path", "", BASIC, Variant::STRING, PROPERTY_HINT_GLOBAL_FILE, "" },
			{ "text_editor/external/exec_flags", "{file}", BASIC, Variant::STRING, PROPERTY_HINT_PLACEHOLDER_TEXT, "Call flags with placeholders: {project}, {file}, {col}, {line}." },
			{ "text_editor/completion/idle_parse_delay", 1.5, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0.1,10,0.01" },
			{ "text_editor/completion/idle_parse_delay_with_errors_found", 0.5, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0.1,5,0.01" },
			{ "text_editor/completion/auto_brace_complete", true, BASIC },
			{ "text_editor/completion/code_complete_enabled", true, BASIC },
			{ "text_editor/completion/code_complete_delay", 0.3, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0.01,5,0.01,or_greater" },
			{ "text_editor/completion/put_callhint_tooltip_below_current_line", true },
			{ "text_editor/completion/complete_file_paths", true },
			{ "text_editor/completion/add_type_hints", true, BASIC },
			{ "text_editor/completion/add_string_name_literals", false, BASIC },
			{ "text_editor/completion/add_node_path_literals", false, BASIC },
			{ "text_editor/completion/use_single_quotes", false, BASIC },
			{ "text_editor/completion/colorize_suggestions", true },
			{ "text_editor/external/use_external_editor", false, BASIC },
			{ "text_editor/external/exec_path", "" },
			{ "text_editor/help/show_help_index", true },
			{ "text_editor/help/help_font_size", 16, BASIC, Variant::INT, PROPERTY_HINT_RANGE, "8,48,1" },
			{ "text_editor/help/help_source_font_size", 15, BASIC, Variant::INT, PROPERTY_HINT_RANGE, "8,48,1" },
			{ "text_editor/help/help_title_font_size", 23, BASIC, Variant::INT, PROPERTY_HINT_RANGE, "8,64,1" },
			{ "text_editor/help/sort_functions_alphabetically", true },
			{ "text_editor/help/show_property_setters_and_getters", false },
	});
}

void EditorSettingsDefaults::add_gizmo_settings() {
	add({
			{ "editors/grid_map/pick_distance", 5000.0, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "1,8192,0.1,or_greater" },
			{ "editors/grid_map/preview_size", 64, BASIC, Variant::INT, PROPERTY_HINT_RANGE, "16,128,1" },
			{ "editors/spatial/primary_grid_color", Color(0.56, 0.56, 0.56, 0.5), BASIC, Variant::COLOR, PROPERTY_HINT_NONE, "" },
			{ "editors/spatial/secondary_grid_color", Color(0.38, 0.38, 0.38, 0.5), BASIC, Variant::COLOR, PROPERTY_HINT_NONE, "" },
			{ "editors/spatial/toolbar_position", 3, BASIC, Variant::INT, PROPERTY_HINT_ENUM, "Left,Top,Right,Bottom" },
			// The three dots on the 3D toolbar write this, so the settings window does not list it.
			{ "editors/spatial/toolbar_hidden_tools", PackedStringArray({ "pick_list", "ruler", "lock", "group", "local_space", "trackball", "keep_children", "environment" }), NO_FLAGS, Variant::PACKED_STRING_ARRAY, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE },
			{ "editors/spatial/selection_box_color", Color(1.0, 0.5, 0), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT },
			{ "editors/spatial/active_selection_box_color", Color(1.5, 0.75, 0, 1.0), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT },
			{ "editors/spatial_gizmos/gizmo_colors/instantiated", Color(0.7, 0.7, 0.7, 0.6), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_colors/joint", Color(0.5, 0.8, 1), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_colors/aabb", Color(0.28, 0.8, 0.82), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_colors/stream_player_3d", Color(0.4, 0.8, 1), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_colors/camera", Color(0.8, 0.4, 0.8), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_colors/decal", Color(0.6, 0.5, 1.0), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_colors/fog_volume", Color(0.5, 0.7, 1), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_colors/particles", Color(0.8, 0.7, 0.4), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_colors/particle_attractor", Color(1, 0.7, 0.5), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_colors/particle_collision", Color(0.5, 0.7, 1), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_colors/joint_body_a", Color(0.6, 0.8, 1), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_colors/joint_body_b", Color(0.6, 0.9, 1), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_colors/lightmap_lines", Color(0.5, 0.6, 1), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_colors/lightprobe_lines", Color(0.5, 0.6, 1), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_colors/occluder", Color(0.8, 0.5, 1), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_colors/reflection_probe", Color(0.6, 1, 0.5), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_colors/visibility_notifier", Color(0.8, 0.5, 0.7), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_colors/voxel_gi", Color(0.5, 1, 0.6), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_colors/path_tilt", Color(1.0, 1.0, 0.4, 0.9), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_colors/skeleton", Color(1, 0.8, 0.4), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_colors/selected_bone", Color(0.8, 0.3, 0.0), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_colors/csg", Color(0.0, 0.4, 1, 0.15), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_colors/gridmap_grid", Color(0.8, 0.5, 0.1), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "" },
			{ "editors/spatial_gizmos/gizmo_colors/spring_bone_joint", Color(0.8, 0.9, 0.6), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_colors/spring_bone_collision", Color(0.6, 0.8, 0.9), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_colors/spring_bone_inside_collision", Color(0.9, 0.6, 0.8), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_colors/ik_chain", Color(0.6, 0.9, 0.8), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_settings/bone_axis_length", (float)0.1 },
			{ "editors/spatial_gizmos/gizmo_settings/bone_shape", 1, NO_FLAGS, Variant::INT, PROPERTY_HINT_ENUM, "Wire,Octahedron" },
			{ "editors/spatial_gizmos/gizmo_settings/path3d_tilt_disk_size", 0.8, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0.01,4.0,0.001,or_greater", PROPERTY_USAGE_DEFAULT },
			{ "editors/spatial_gizmos/gizmo_settings/lightmap_gi_probe_size", 0.4, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0.0,1.0,0.001,or_greater", USAGE_RESTART },
			{ "editors/spatial_gizmos/gizmo_settings/show_collision_shapes_only_when_selected", false },
	});
}

void EditorSettingsDefaults::add_spatial_view_settings() {
#ifdef ANDROID_ENABLED
	const bool show_navigation_gizmo = true;
#else
	const bool show_navigation_gizmo = false;
#endif
	add({
			{ "editors/spatial/primary_grid_steps", 8, BASIC, Variant::INT, PROPERTY_HINT_RANGE, "1,100,1" },
			{ "editors/spatial/grid_size", 200, BASIC, Variant::INT, PROPERTY_HINT_RANGE, "1,2000,1" },
			{ "editors/spatial/grid_division_level_max", 2, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "-1,3,1" },
			{ "editors/spatial/grid_division_level_min", 0, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "-2,2,1" },
			{ "editors/spatial/grid_division_level_bias", -0.2, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "-1.0,0.5,0.1" },
			{ "editors/spatial/grid_xz_plane", true },
			{ "editors/spatial/grid_xy_plane", false },
			{ "editors/spatial/grid_yz_plane", false },
			{ "editors/spatial/default_fov", 70.0, BASIC, Variant::FLOAT, PROPERTY_HINT_RANGE, "1,179,0.1,degrees" },
			{ "editors/spatial/default_z_near", 0.05, BASIC, Variant::FLOAT, PROPERTY_HINT_RANGE, "0.01,10,0.01,or_greater,suffix:m" },
			{ "editors/spatial/default_z_far", 4000.0, BASIC, Variant::FLOAT, PROPERTY_HINT_RANGE, "0.1,4000,0.1,or_greater,suffix:m" },
			{ "editors/spatial/navigation/invert_x_axis", false, BASIC },
			{ "editors/spatial/navigation/invert_y_axis", false, BASIC },
			{ "editors/spatial/navigation/navigation_scheme", 0, BASIC, Variant::INT, PROPERTY_HINT_ENUM, "Orblit:0,Maya:1,Modo:2,Tablet/Trackpad:4,Custom:3" },
			{ "editors/spatial/navigation/orbit_mouse_button", 1, BASIC, Variant::INT, PROPERTY_HINT_ENUM, "Left Mouse,Middle Mouse,Right Mouse,Mouse Button 4,Mouse Button 5" },
			{ "editors/spatial/navigation/pan_mouse_button", 1, BASIC, Variant::INT, PROPERTY_HINT_ENUM, "Left Mouse,Middle Mouse,Right Mouse,Mouse Button 4,Mouse Button 5" },
			{ "editors/spatial/navigation/zoom_mouse_button", 1, BASIC, Variant::INT, PROPERTY_HINT_ENUM, "Left Mouse,Middle Mouse,Right Mouse,Mouse Button 4,Mouse Button 5" },
			{ "editors/spatial/navigation/zoom_style", 0, BASIC, Variant::INT, PROPERTY_HINT_ENUM, "Vertical,Horizontal" },
			{ "editors/spatial/navigation/emulate_numpad", true, BASIC },
			{ "editors/spatial/navigation/emulate_3_button_mouse", false, BASIC },
			{ "editors/spatial/navigation/warped_mouse_panning", true, BASIC },
			{ "editors/spatial/navigation_feel/orbit_sensitivity", 0.25, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0.01,20,0.001" },
			{ "editors/spatial/navigation_feel/translation_sensitivity", 1.0, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0.01,20,0.001" },
			{ "editors/spatial/navigation_feel/orbit_inertia", 0.0, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0,1,0.001" },
			{ "editors/spatial/navigation_feel/translation_inertia", 0.05, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0,1,0.001" },
			{ "editors/spatial/navigation_feel/zoom_inertia", 0.05, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0,1,0.001" },
			{ "editors/spatial/navigation_feel/angle_snap_threshold", 10.0, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "1,20,0.1,degrees" },
			{ "editors/spatial/navigation/show_viewport_rotation_gizmo", true },
			{ "editors/spatial/navigation/show_viewport_navigation_gizmo", show_navigation_gizmo },
			{ "editors/spatial/freelook/freelook_navigation_scheme", 0, BASIC, Variant::INT, PROPERTY_HINT_ENUM, "Default,Partially Axis-Locked (id Tech),Fully Axis-Locked (Minecraft)" },
			{ "editors/spatial/freelook/freelook_sensitivity", 0.25, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0.01,2,0.001" },
			{ "editors/spatial/freelook/freelook_inertia", 0.05, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0,1,0.001" },
			{ "editors/spatial/freelook/freelook_base_speed", 5.0, BASIC, Variant::FLOAT, PROPERTY_HINT_RANGE, "0,10,0.01,or_greater" },
			{ "editors/spatial/freelook/freelook_activation_modifier", 0, BASIC, Variant::INT, PROPERTY_HINT_ENUM, "None,Shift,Alt,Meta,Ctrl" },
			{ "editors/spatial/freelook/freelook_invert_y_axis", false },
			{ "editors/spatial/freelook/freelook_speed_zoom_link", false },
			{ "editors/spatial/manipulator_gizmo_size", 80, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "16,160,1" },
			{ "editors/spatial/manipulator_gizmo_opacity", 0.9, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0,1,0.01" },
			{ "editors/spatial/show_gizmo_during_rotation", 2, NO_FLAGS, Variant::INT, PROPERTY_HINT_FLAGS, "Global,Local" },
			{ "editors/spatial/view_plane_rotation_gizmo_scale", 1.14, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "1.0,2.0,0.01,or_greater" },
	});
}

void EditorSettingsDefaults::add_planar_settings() {
	add({
			{ "editors/planar/grid_color", Color(1.0, 1.0, 1.0, 0.07), BASIC },
			{ "editors/planar/guides_color", Color(0.6, 0.0, 0.8), BASIC },
			{ "editors/planar/smart_snapping_line_color", Color(0.9, 0.1, 0.1), BASIC },
			{ "editors/planar/selection_rectangle_color", Color(1, 0.6, 0.4, 0.7), BASIC },
			{ "editors/planar/locked_selection_rectangle_color", Color(0.7, 0.7, 0.7, 0.7), BASIC },
			{ "editors/planar/bone_width", 5.0, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0.01,20,0.01,or_greater" },
			{ "editors/planar/bone_color1", Color(1.0, 1.0, 1.0, 0.7) },
			{ "editors/planar/bone_color2", Color(0.6, 0.6, 0.6, 0.7) },
			{ "editors/planar/bone_selected_color", Color(0.9, 0.45, 0.45, 0.7) },
			{ "editors/planar/bone_ik_color", Color(0.9, 0.9, 0.45, 0.7) },
			{ "editors/planar/bone_outline_color", Color(0.35, 0.35, 0.35, 0.5) },
			{ "editors/planar/bone_outline_size", 2.0, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0.01,8,0.01,or_greater" },
			{ "editors/planar/viewport_border_color", Color(0.4, 0.4, 1.0, 0.4), BASIC },
			{ "editors/planar/use_integer_zoom_by_default", false, BASIC },
			{ "editors/planar/zoom_speed_factor", 1.1, BASIC, Variant::FLOAT, PROPERTY_HINT_RANGE, "1.01,2,0.01" },
			{ "editors/planar/ruler_width", 16.0, BASIC, Variant::FLOAT, PROPERTY_HINT_RANGE, "12.0,30.0,1.0" },
			{ "editors/planar/auto_resample_delay", 0.3, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0.1,2,0.1" },
			{ "editors/bone_mapper/handle_colors/unset", Color(0.3, 0.3, 0.3) },
			{ "editors/bone_mapper/handle_colors/set", Color(0.1, 0.6, 0.25) },
			{ "editors/bone_mapper/handle_colors/missing", Color(0.8, 0.2, 0.8) },
			{ "editors/bone_mapper/handle_colors/error", Color(0.8, 0.2, 0.2) },
			{ "editors/panning/planar_editor_panning_scheme", 0, BASIC, Variant::INT, PROPERTY_HINT_ENUM, "Scroll Zooms,Scroll Pans" },
			{ "editors/panning/sub_editors_panning_scheme", 0, BASIC, Variant::INT, PROPERTY_HINT_ENUM, "Scroll Zooms,Scroll Pans" },
			{ "editors/panning/animation_editors_panning_scheme", 1, BASIC, Variant::INT, PROPERTY_HINT_ENUM, "Scroll Zooms,Scroll Pans" },
			{ "editors/panning/simple_panning", false },
			{ "editors/panning/warped_mouse_panning", true },
			{ "editors/panning/planar_editor_pan_speed", 20, BASIC },
			{ "editors/panning/zoom_style", 0, BASIC, Variant::INT, PROPERTY_HINT_ENUM, "Vertical,Horizontal" },
			{ "editors/tiles_editor/display_grid", true },
			{ "editors/tiles_editor/highlight_selected_layer", true },
			{ "editors/tiles_editor/grid_color", Color(1.0, 0.5, 0.2, 0.5) },
			{ "editors/polygon_editor/point_grab_radius", has_touchscreen_ui ? 32 : 8 },
			{ "editors/polygon_editor/show_previous_outline", true },
			{ "editors/polygon_editor/auto_bake_delay", 1.5, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "-1.0,10.0,0.01" },
	});
}

void EditorSettingsDefaults::add_animation_audio_shader_settings() {
	add({
			{ "editors/animation/default_animation_step", Animation::DEFAULT_STEP, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0.0,10.0,0.00000001" },
			{ "editors/animation/default_fps_mode", 0, NO_FLAGS, Variant::INT, PROPERTY_HINT_ENUM, "Seconds,FPS" },
			{ "editors/animation/default_fps_compatibility", true },
			{ "editors/animation/autorename_animation_tracks", true },
			{ "editors/animation/confirm_insert_track", true, BASIC },
			{ "editors/animation/default_create_bezier_tracks", false, BASIC },
			{ "editors/animation/default_create_reset_tracks", true, BASIC },
			{ "editors/animation/insert_at_current_time", false, BASIC },
			{ "editors/animation/onion_layers_past_color", Color(1, 0, 0) },
			{ "editors/animation/onion_layers_future_color", Color(0, 1, 0) },
			{ "editors/audio_buses/active_max_db_color", Color(1.0, 0.0, 0.0), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "" },
			{ "editors/audio_buses/active_min_db_color", Color(0.0, 1.0, 0.1), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "" },
			{ "editors/audio_buses/active_normalized_db_color", Color(1.0, 1.0, 0.1), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "" },
			{ "editors/audio_buses/inactive_max_db_color", Color(0.0, 0.5, 1.0), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "" },
			{ "editors/audio_buses/inactive_min_db_color", Color(0.0, 1.0, 1.0), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "" },
			{ "editors/audio_buses/inactive_normalized_db_color", Color(1.0, 1.0, 1.0), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "" },
			{ "editors/audio_buses/tint_over_color", Color(0.15, 0.15, 0.15), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "" },
			{ "editors/audio_buses/tint_under_color", Color(0.15, 0.15, 0.15), NO_FLAGS, Variant::COLOR, PROPERTY_HINT_NONE, "" },
			{ "editors/shader_editor/behavior/files/restore_shaders_on_load", true, BASIC },
	});
}

void EditorSettingsDefaults::add_visual_and_export_settings() {
	add({
			{ "editors/visual_editors/color_theme", "Default", NO_FLAGS, Variant::STRING, PROPERTY_HINT_ENUM, "Default,Legacy,Custom" },
			{ "editors/visual_editors/connection_colors/scalar_color", Color(0.55, 0.55, 0.55) },
			{ "editors/visual_editors/connection_colors/vector2_color", Color(0.44, 0.43, 0.64) },
			{ "editors/visual_editors/connection_colors/vector3_color", Color(0.337, 0.314, 0.71) },
			{ "editors/visual_editors/connection_colors/vector4_color", Color(0.7, 0.65, 0.147) },
			{ "editors/visual_editors/connection_colors/boolean_color", Color(0.243, 0.612, 0.349) },
			{ "editors/visual_editors/connection_colors/transform_color", Color(0.71, 0.357, 0.64) },
			{ "editors/visual_editors/connection_colors/sampler_color", Color(0.659, 0.4, 0.137) },
			{ "editors/visual_editors/category_colors/output_color", Color(0.26, 0.10, 0.15) },
			{ "editors/visual_editors/category_colors/color_color", Color(0.5, 0.5, 0.1) },
			{ "editors/visual_editors/category_colors/conditional_color", Color(0.208, 0.522, 0.298) },
			{ "editors/visual_editors/category_colors/input_color", Color(0.502, 0.2, 0.204) },
			{ "editors/visual_editors/category_colors/scalar_color", Color(0.1, 0.5, 0.6) },
			{ "editors/visual_editors/category_colors/textures_color", Color(0.5, 0.3, 0.1) },
			{ "editors/visual_editors/category_colors/transform_color", Color(0.5, 0.3, 0.5) },
			{ "editors/visual_editors/category_colors/utility_color", Color(0.2, 0.2, 0.2) },
			{ "editors/visual_editors/category_colors/vector_color", Color(0.2, 0.2, 0.5) },
			{ "editors/visual_editors/category_colors/special_color", Color(0.098, 0.361, 0.294) },
			{ "editors/visual_editors/category_colors/particle_color", Color(0.12, 0.358, 0.8) },
			{ "editors/visual_editors/minimap_opacity", 0.85, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0.0,1.0,0.01" },
			{ "editors/visual_editors/lines_curvature", 0.5, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0.0,1.0,0.01" },
			{ "editors/visual_editors/grid_pattern", 1, NO_FLAGS, Variant::INT, PROPERTY_HINT_ENUM, "Lines,Dots" },
			{ "editors/visual_editors/visual_shader/port_preview_size", 160, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "100,400,0.01" },
			{ "export/ssh/ssh", "" },
			{ "export/ssh/scp", "" },
	});
}

void EditorSettingsDefaults::add_run_settings() {
	const String android_window_hints = "Auto (based on screen size):0,Same as Editor:1,Side-by-side with Editor:2";
	const int default_game_embed_mode = OS::get_singleton()->has_feature("xr_editor") ? -1 : 0;
	const String game_embed_mode_hints = game_embed_mode_choices();
#ifndef ANDROID_ENABLED
	// "Main Window Screen:-1" is left out because the main window cannot use it.
	const String screen_hints = with_screen_choices("Same as Editor:-5,Previous Screen:-4,Next Screen:-3,Primary Screen:-2");
	add({
			{ "run/window_placement/rect", 1, BASIC, Variant::INT, PROPERTY_HINT_ENUM, "Top Left,Centered,Custom Position,Force Maximized,Force Fullscreen" },
			{ "run/window_placement/rect_custom_position", Vector2() },
			{ "run/window_placement/screen", -5, BASIC, Variant::INT, PROPERTY_HINT_ENUM, screen_hints },
	});
#endif
	// The values match the ANDROID_WINDOW_* constants of the Android editor activity.
	add({
			{ "run/window_placement/android_window", 0, BASIC, Variant::INT, PROPERTY_HINT_ENUM, android_window_hints },
			{ "run/window_placement/game_embed_mode", default_game_embed_mode, BASIC, Variant::INT, PROPERTY_HINT_ENUM, game_embed_mode_hints },
			{ "run/auto_save/save_before_running", true, BASIC },
			{ "run/bottom_panel/action_on_play", EditorNode::ACTION_ON_PLAY_OPEN_OUTPUT, BASIC, Variant::INT, PROPERTY_HINT_ENUM, "Do Nothing,Open Output,Open Debugger" },
			{ "run/bottom_panel/action_on_stop", EditorNode::ACTION_ON_STOP_DO_NOTHING, BASIC, Variant::INT, PROPERTY_HINT_ENUM, "Do Nothing,Close Bottom Panel" },
			{ "run/output/font_size", 13, BASIC, Variant::INT, PROPERTY_HINT_RANGE, "8,48,1" },
			{ "run/output/always_clear_output_on_play", true, BASIC },
			{ "run/output/max_lines", 10000, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "100,100000,1" },
			{ "run/platforms/linuxbsd/prefer_wayland", false, BASIC | RESTART },
	});
}

void EditorSettingsDefaults::add_network_and_debugger_settings() {
#ifdef ANDROID_ENABLED
	const int network_mode = 1;
#else
	const int network_mode = 0;
#endif
	add({
			{ "network/connection/network_mode", network_mode, BASIC, Variant::INT, PROPERTY_HINT_ENUM, "Offline,Online" },
			{ "network/http_proxy/host", "" },
			{ "network/http_proxy/port", 8080, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "1,65535,1" },
			{ "network/tls/editor_tls_certificates", _SYSTEM_CERTS_PATH, NO_FLAGS, Variant::STRING, PROPERTY_HINT_GLOBAL_FILE, "*.crt,*.pem", USAGE_RESTART },
			{ "network/tls/enable_tls_v1.3", true, BASIC, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "network/debug/remote_host", "127.0.0.1" },
			{ "network/debug/remote_port", 6007, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "1,65535,1" },
			{ "debugger/auto_switch_to_remote_scene_tree", false, BASIC, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "debugger/auto_switch_to_stack_trace", true, BASIC, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "debugger/max_node_selection", 20, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "1,100,1" },
			{ "debugger/profiler_frame_history_size", 3600, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "60,10000,1" },
			{ "debugger/profiler_frame_max_functions", 64, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "16,512,1" },
			{ "debugger/profiler_target_fps", 60, NO_FLAGS, Variant::INT, PROPERTY_HINT_RANGE, "1,1000,1" },
			{ "debugger/remote_scene_tree_refresh_interval", 1.0, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0.1,10,0.01,or_greater" },
			{ "debugger/remote_inspect_refresh_interval", 0.2, NO_FLAGS, Variant::FLOAT, PROPERTY_HINT_RANGE, "0.02,10,0.01,or_greater" },
			{ "debugger/profile_native_calls", false, BASIC, Variant::BOOL, PROPERTY_HINT_NONE, "" },
			{ "version_control/username", "", BASIC },
			{ "version_control/ssh_public_key_path", "" },
			{ "version_control/ssh_private_key_path", "" },
	});
}

void EditorSettingsDefaults::add_project_manager_settings() {
#if defined(WEB_ENABLED)
	// The web build only runs the compatibility renderer.
	const String default_renderer = "gl_compatibility";
#elif defined(FORWARD_RD_ENABLED) && (!defined(ANDROID_ENABLED) || !defined(MOBILE_RD_ENABLED))
	const String default_renderer = "forward_plus";
#elif defined(MOBILE_RD_ENABLED)
	const String default_renderer = "mobile";
#else
	const String default_renderer = "gl_compatibility";
#endif
	add({
			{ "input/buffering/agile_event_flushing", false, NO_FLAGS, Variant::BOOL, PROPERTY_HINT_NONE, "", USAGE_BASIC_RESTART },
			{ "input/buffering/use_accumulated_input", true, NO_FLAGS, Variant::BOOL, PROPERTY_HINT_NONE, "", USAGE_BASIC_RESTART },
			{ "project_manager/sorting_order", 0, NO_FLAGS, Variant::INT, PROPERTY_HINT_ENUM, "Last Edited,Name,Path" },
			{ "project_manager/directory_naming_convention", 1, BASIC, Variant::INT, PROPERTY_HINT_ENUM, "No Convention,kebab-case,snake_case,camelCase,PascalCase,Title Case" },
			{ "project_manager/default_renderer", default_renderer, BASIC, Variant::STRING, PROPERTY_HINT_ENUM, "forward_plus,mobile,gl_compatibility" },
	});
}

void EditorSettingsDefaults::apply_extra_config(const Ref<ConfigFile> &in_extra_config) {
	if (in_extra_config.is_null()) {
		return;
	}
	if (in_extra_config->has_section("init_projects") && in_extra_config->has_section_key("init_projects", "list")) {
		const Vector<String> list = in_extra_config->get_value("init_projects", "list");
		for (const String &path : list) {
			settings.set("projects/" + path.replace("/", "::"), path);
		}
	}
	if (in_extra_config->has_section("presets")) {
		for (const String &key : in_extra_config->get_section_keys("presets")) {
			settings.set(key, in_extra_config->get_value("presets", key));
		}
	}
}

void EditorSettings::_load_defaults(Ref<ConfigFile> in_extra_config) {
	_THREAD_SAFE_METHOD_

	EditorSettingsDefaults defaults(*this);
	defaults.load();
	defaults.apply_extra_config(in_extra_config);
}

void EditorSettingsDefaults::load() {
	add_window_settings();
	add_font_settings();
	add_behavior_settings();
	add_inspector_settings();
	add_theme_settings();
	add_touch_and_tab_settings();
	add_filesystem_settings();
	add_dock_settings();
	add_text_editor_colors();
	add_text_editor_appearance();
	add_text_editor_behavior();
	add_gizmo_settings();
	add_spatial_view_settings();
	add_planar_settings();
	add_animation_audio_shader_settings();
	add_visual_and_export_settings();
	add_run_settings();
	add_network_and_debugger_settings();
	add_project_manager_settings();
}
