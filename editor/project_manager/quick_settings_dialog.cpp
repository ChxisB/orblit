/**************************************************************************/
/*  quick_settings_dialog.cpp                                             */

#include "quick_settings_dialog.h"

#include "core/object/callable_mp.h"
#include "editor/doc/editor_help.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_properties.h"
#include "editor/settings/editor_settings.h"
#include "editor/settings/editor_settings_dialog.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/option_button.h"
#include "scene/ui/panel_container.h"
#include "systems/display/display_system.h"

void QuickSettingsDialog::_fetch_setting_values() {
	editor_styles.clear();
	editor_themes.clear();
	editor_scales.clear();
	editor_network_modes.clear();
	editor_check_for_updates.clear();
	editor_directory_naming_conventions.clear();

	{
		List<PropertyInfo> editor_settings_properties;
		EditorSettings::get_singleton()->get_property_list(&editor_settings_properties);

		for (const PropertyInfo &pi : editor_settings_properties) {
			if (pi.name == "interface/theme/style") {
				editor_styles = pi.hint_string.split(",");
			} else if (pi.name == "interface/theme/color_preset") {
				editor_themes = pi.hint_string.split(",");
			} else if (pi.name == "interface/editor/appearance/display_scale") {
				editor_scales = pi.hint_string.split(",");
			} else if (pi.name == "network/connection/network_mode") {
				editor_network_modes = pi.hint_string.split(",");
			} else if (pi.name == "network/connection/check_for_updates") {
				editor_check_for_updates = pi.hint_string.split(",");
			} else if (pi.name == "project_manager/directory_naming_convention") {
				editor_directory_naming_conventions = pi.hint_string.split(",");
			}
		}
	}
}

void QuickSettingsDialog::_update_current_values() {
	// Style options.
	{
		const String current_style = GET_EDITOR_SETTING("interface/theme/style");

		for (int i = 0; i < editor_styles.size(); i++) {
			const String &style_value = editor_styles[i];
			if (current_style == style_value) {
				style_option_button->select(i);
			}
		}
	}

	// Theme options.
	{
		const String current_theme = GET_EDITOR_SETTING("interface/theme/color_preset");

		for (int i = 0; i < editor_themes.size(); i++) {
			const String &theme_value = editor_themes[i];
			if (current_theme == theme_value) {
				theme_option_button->set_text(current_theme);
				theme_option_button->select(i);
				theme_option_button->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);

				custom_theme_label->set_visible(current_theme == "Custom");
			}
		}
	}

	// Scale options.
	{
		const int current_scale = GET_EDITOR_SETTING("interface/editor/appearance/display_scale");

		for (int i = 0; i < editor_scales.size(); i++) {
			const String &scale_value = editor_scales[i];
			if (current_scale == i) {
				scale_option_button->set_text(scale_value);
				scale_option_button->select(i);
			}
		}
	}

	// Network mode options.
	{
		const int current_network_mode = GET_EDITOR_SETTING("network/connection/network_mode");

		for (int i = 0; i < editor_network_modes.size(); i++) {
			const String &network_mode_value = editor_network_modes[i];
			if (current_network_mode == i) {
				network_mode_option_button->set_text(network_mode_value);
				network_mode_option_button->select(i);
			}
		}
	}

	// Check for updates options.
	{
		const int current_update_mode = GET_EDITOR_SETTING("network/connection/check_for_updates");

		for (int i = 0; i < editor_check_for_updates.size(); i++) {
			const String &check_for_update_value = editor_check_for_updates[i];
			if (current_update_mode == i) {
				check_for_update_button->set_text(check_for_update_value);
				check_for_update_button->select(i);

				// Disables Check for Updates selection if Network mode is set to Offline.
				check_for_update_button->set_disabled(!GET_EDITOR_SETTING("network/connection/network_mode"));
			}
		}
	}

	// Project directory naming options.
	{
		const int current_directory_naming = GET_EDITOR_SETTING("project_manager/directory_naming_convention");

		for (int i = 0; i < editor_directory_naming_conventions.size(); i++) {
			const String &directory_naming_value = editor_directory_naming_conventions[i];
			if (current_directory_naming == i) {
				directory_naming_convention_button->set_text(directory_naming_value);
				directory_naming_convention_button->select(i);
			}
		}
	}
}

void QuickSettingsDialog::_add_setting_control(const String &in_text, const String &in_setting, Control *in_control) {
	HBoxContainer *container = heap_new(HBoxContainer);
	settings_list->add_child(container);

	Label *label = heap_new(SettingLabel(in_text, in_setting));
	label->set_text(in_text);
	label->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	label->set_mouse_filter(Control::MOUSE_FILTER_STOP);
	container->add_child(label);

	in_control->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	container->add_child(in_control);
}

void QuickSettingsDialog::_style_selected(int in_id_arg) {
	const String selected_style = style_option_button->get_item_text(in_id_arg);
	_set_setting_value("interface/theme/style", selected_style);
}

void QuickSettingsDialog::_theme_selected(int in_id_arg) {
	const String selected_theme = theme_option_button->get_item_text(in_id_arg);
	_set_setting_value("interface/theme/color_preset", selected_theme);

	custom_theme_label->set_visible(selected_theme == "Custom");
}

void QuickSettingsDialog::_scale_selected(int in_id_arg) {
	_set_setting_value("interface/editor/appearance/display_scale", in_id_arg, true);
}

void QuickSettingsDialog::_network_mode_selected(int in_id_arg) {
	_set_setting_value("network/connection/network_mode", in_id_arg);

	// Disables Check for Updates selection if Network mode is set to Offline.
	check_for_update_button->set_disabled(!in_id_arg);
}

void QuickSettingsDialog::_check_for_update_selected(int in_id_arg) {
	_set_setting_value("network/connection/check_for_updates", in_id_arg);
}

void QuickSettingsDialog::_directory_naming_convention_selected(int in_id_arg) {
	_set_setting_value("project_manager/directory_naming_convention", in_id_arg);
}

void QuickSettingsDialog::_set_setting_value(const String &in_setting, const Variant &in_value, bool in_restart_required) {
	EditorSettings::get_singleton()->set(in_setting, in_value);
	EditorSettings::get_singleton()->notify_changes();
	EditorSettings::get_singleton()->save();

	if (in_restart_required) {
		restart_required_label->show();

		if (!restart_required_button) {
			int ed_swap_cancel_ok = GET_EDITOR_SETTING("interface/editor/appearance/accept_dialog_cancel_ok_buttons");
			if (ed_swap_cancel_ok == 0) {
				ed_swap_cancel_ok = DisplaySystem::get_singleton()->get_swap_cancel_ok() ? 2 : 1;
			}
			restart_required_button = add_button(TTRC("Restart Now"), ed_swap_cancel_ok != 2);
			restart_required_button->connect(SCENE_NAME(pressed), member_callable(this, &QuickSettingsDialog::_request_restart));
		}
	}
}

void QuickSettingsDialog::_show_full_settings() {
	if (!editor_settings_dialog) {
		Ref<EditorInspectorDefaultPlugin> eidp;
		eidp.instantiate();
		EditorInspector::add_inspector_plugin(eidp);

		editor_settings_dialog = heap_new(EditorSettingsDialog);
		get_parent()->add_child(editor_settings_dialog);
		editor_settings_dialog->connect("restart_requested", member_callable(this, &QuickSettingsDialog::_request_restart));
	}
	hide();
	editor_settings_dialog->popup_edit_settings();
}

void QuickSettingsDialog::_request_restart() {
	emit_signal("restart_required");
}

void QuickSettingsDialog::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			settings_list_panel->add_theme_style_override(SCENE_NAME(panel), get_theme_stylebox(CACHED_NAME("quick_settings_panel"), CACHED_NAME("ProjectManager")));

			restart_required_label->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(CACHED_NAME("warning_color"), EditorStringName(Editor)));
			custom_theme_label->add_theme_color_override(SCENE_NAME(font_color), get_theme_color(CACHED_NAME("font_placeholder_color"), EditorStringName(Editor)));
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible()) {
				_update_current_values();
			}
		} break;
	}
}

void QuickSettingsDialog::register_members() {
	ADD_SIGNAL(MethodInfo("restart_required"));
}

QuickSettingsDialog::QuickSettingsDialog() {
	set_title(TTRC("Quick Settings"));
	set_ok_button_text(TTRC("Close"));
	get_ok_button()->set_theme_type_variation("DialogCloseButton");

	VBoxContainer *main_vbox = heap_new(VBoxContainer);
	add_child(main_vbox);
	main_vbox->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);

	// Settings grid.
	{
		_fetch_setting_values();

		settings_list_panel = heap_new(PanelContainer);
		main_vbox->add_child(settings_list_panel);

		settings_list = heap_new(VBoxContainer);
		settings_list_panel->add_child(settings_list);

		// Style options.
		{
			style_option_button = heap_new(OptionButton);
			style_option_button->set_fit_to_longest_item(false);
			style_option_button->connect(SCENE_NAME(item_selected), member_callable(this, &QuickSettingsDialog::_style_selected));

			for (int i = 0; i < editor_styles.size(); i++) {
				const String &style_value = editor_styles[i];
				style_option_button->add_item(style_value, i);
			}

			_add_setting_control(TTRC("Style"), "interface/theme/style", style_option_button);
		}

		// Theme options.
		{
			theme_option_button = heap_new(OptionButton);
			theme_option_button->set_fit_to_longest_item(false);
			theme_option_button->connect(SCENE_NAME(item_selected), member_callable(this, &QuickSettingsDialog::_theme_selected));

			for (int i = 0; i < editor_themes.size(); i++) {
				const String &theme_value = editor_themes[i];
				theme_option_button->add_item(theme_value, i);
			}

			_add_setting_control(TTRC("Color Preset"), "interface/theme/color_preset", theme_option_button);

			custom_theme_label = heap_new(Label(TTRC("Custom preset can be further configured in the full settings.")));
			custom_theme_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
			custom_theme_label->set_custom_minimum_size(Size2(220, 0) * EDSCALE);
			custom_theme_label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD);
			custom_theme_label->set_h_size_flags(Control::SIZE_EXPAND_FILL);
			custom_theme_label->set_stretch_ratio(2.0);
			custom_theme_label->hide();
			settings_list->add_child(custom_theme_label);
		}

		// Scale options.
		{
			scale_option_button = heap_new(OptionButton);
			scale_option_button->set_fit_to_longest_item(false);
			scale_option_button->connect(SCENE_NAME(item_selected), member_callable(this, &QuickSettingsDialog::_scale_selected));

			for (int i = 0; i < editor_scales.size(); i++) {
				const String &scale_value = editor_scales[i];
				scale_option_button->add_item(scale_value, i);
			}

			_add_setting_control(TTRC("Display Scale"), "interface/editor/appearance/display_scale", scale_option_button);
		}

		// Network mode options.
		{
			network_mode_option_button = heap_new(OptionButton);
			network_mode_option_button->set_fit_to_longest_item(false);
			network_mode_option_button->connect(SCENE_NAME(item_selected), member_callable(this, &QuickSettingsDialog::_network_mode_selected));

			for (int i = 0; i < editor_network_modes.size(); i++) {
				const String &network_mode_value = editor_network_modes[i];
				network_mode_option_button->add_item(network_mode_value, i);
			}

			_add_setting_control(TTRC("Network Mode"), "network/connection/network_mode", network_mode_option_button);
		}

		// Check for updates options.
		{
			check_for_update_button = heap_new(OptionButton);
			check_for_update_button->set_fit_to_longest_item(false);
			check_for_update_button->connect(SCENE_NAME(item_selected), member_callable(this, &QuickSettingsDialog::_check_for_update_selected));

			for (int i = 0; i < editor_check_for_updates.size(); i++) {
				const String &check_for_update_value = editor_check_for_updates[i];
				check_for_update_button->add_item(check_for_update_value, i);
			}

			_add_setting_control(TTRC("Check for Updates"), "network/connection/check_for_updates", check_for_update_button);
		}

		// Project directory naming options.
		{
			directory_naming_convention_button = heap_new(OptionButton);
			directory_naming_convention_button->set_fit_to_longest_item(false);
			directory_naming_convention_button->connect(SCENE_NAME(item_selected), member_callable(this, &QuickSettingsDialog::_directory_naming_convention_selected));

			for (int i = 0; i < editor_directory_naming_conventions.size(); i++) {
				const String &directory_naming_convention = editor_directory_naming_conventions[i];
				directory_naming_convention_button->add_item(directory_naming_convention, i);
			}

			_add_setting_control(TTRC("Directory Naming Convention"), "project_manager/directory_naming_convention", directory_naming_convention_button);
		}

		_update_current_values();
	}

	// Full settings button.
	{
		Button *open_full_settings = heap_new(Button);
		open_full_settings->set_text(TTRC("Edit All Settings"));
		open_full_settings->set_h_size_flags(Control::SIZE_SHRINK_END);
		settings_list->add_child(open_full_settings);
		open_full_settings->connect(SCENE_NAME(pressed), member_callable(this, &QuickSettingsDialog::_show_full_settings));
	}

	// Restart required panel.
	{
		restart_required_label = heap_new(Label(TTRC("Settings changed! The project manager must be restarted for changes to take effect.")));
		restart_required_label->set_custom_minimum_size(Size2(560, 0) * EDSCALE);
		restart_required_label->set_autowrap_mode(TextSystem::AUTOWRAP_WORD);
		restart_required_label->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		restart_required_label->hide();
		main_vbox->add_child(restart_required_label);
	}
}

Control *SettingLabel::make_custom_tooltip(const String &in_text) const {
	return EditorHelpBitTooltip::make_tooltip(const_cast<SettingLabel *>(this), vformat("property|EditorSettings|%s", setting_name), String());
}

SettingLabel::SettingLabel(const String &in_text, const String &in_setting) :
		Label(in_text) {
	setting_name = in_setting;
}
