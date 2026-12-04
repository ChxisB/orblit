/**************************************************************************/
/*  input_event_configuration_dialog.h                                    */

#pragma once

#include "scene/ui/dialogs.h"

class OptionButton;
class Tree;
class EventListenerLineEdit;
class CheckBox;

// Confirmation Dialog used when configuring an input event.
// Separate from ActionMapEditor for code cleanliness and separation of responsibilities.
class InputEventConfigurationDialog : public ConfirmationDialog {
	ORBLIT_CLASS(InputEventConfigurationDialog, ConfirmationDialog)
private:
	struct IconCache {
		Ref<Texture2D> keyboard;
		Ref<Texture2D> mouse;
		Ref<Texture2D> mouse_left_button;
		Ref<Texture2D> mouse_right_button;
		Ref<Texture2D> mouse_middle_button;
		Ref<Texture2D> mouse_wheel_up;
		Ref<Texture2D> mouse_wheel_down;
		Ref<Texture2D> mouse_wheel_left;
		Ref<Texture2D> mouse_wheel_right;
		Ref<Texture2D> joypad_button;
		Ref<Texture2D> joypad_axis;
		Ref<Texture2D> mouse_xbutton1;
		Ref<Texture2D> mouse_xbutton2;
	} icon_cache;

	Ref<InputEvent> event;
	Ref<InputEvent> original_event;
	Array action_events;

	bool in_tree_update = false;

	// Listening for input
	EventListenerLineEdit *event_listener = nullptr;
	Label *event_as_text = nullptr;

	// List of All Key/Mouse/Joypad input options.
	int allowed_input_types;
	Tree *input_list_tree = nullptr;
	LineEdit *input_list_search = nullptr;

	// Additional Options, shown depending on event selected
	VBoxContainer *additional_options_container = nullptr;

	HBoxContainer *device_container = nullptr;
	OptionButton *device_id_option = nullptr;

	HBoxContainer *mod_container = nullptr; // Contains the subcontainer and the store command checkbox.

	enum ModCheckbox {
		MOD_ALT,
		MOD_SHIFT,
		MOD_CTRL,
		MOD_META,
		MOD_MAX
	};
#if defined(MACOS_ENABLED)
	String mods[MOD_MAX] = { "Option", "Shift", "Ctrl", "Command" };
#elif defined(WINDOWS_ENABLED)
	String mods[MOD_MAX] = { "Alt", "Shift", "Ctrl", "Windows" };
#else
	String mods[MOD_MAX] = { "Alt", "Shift", "Ctrl", "Meta" };
#endif
	String mods_tip[MOD_MAX] = {
		TTRC("Alt or Option key"),
		TTRC("Shift key"),
		TTRC("Control key"),
		TTRC("Meta/Windows or Command key"),
	};

	CheckBox *mod_checkboxes[MOD_MAX];
	CheckBox *autoremap_command_or_control_checkbox = nullptr;

	enum KeyMode {
		KEYMODE_KEYCODE,
		KEYMODE_PHY_KEYCODE,
		KEYMODE_UNICODE,
	};

	OptionButton *key_mode = nullptr;

	HBoxContainer *location_container = nullptr;
	OptionButton *key_location = nullptr;

	Label *event_exists = nullptr;

	void _set_event(const Ref<InputEvent> &in_event, const Ref<InputEvent> &in_original_event, bool in_update_input_list_selection = true);
	void _on_listen_input_changed(const Ref<InputEvent> &in_event);

	void _search_term_updated(const String &in_term);
	void _update_input_list();
	void _input_list_item_activated();
	void _input_list_item_selected();

	void _mod_toggled(bool in_checked, int in_index);
	void _autoremap_command_or_control_toggled(bool in_checked);
	void _key_mode_selected(int in_mode);
	void _key_location_selected(int in_location);

	void _device_selection_changed(int in_option_button_index);
	void _set_current_device(int in_device_arg);
	int _get_current_device() const;

protected:
	void _notification(int in_what);

public:
	// Pass an existing event to configure it. Alternatively, pass no event to start with a blank configuration.
	// An action name can be passed for descriptive purposes.
	void popup_and_configure(const Ref<InputEvent> &in_event = Ref<InputEvent>(), const String &in_current_action_name = "", const Dictionary &in_current_action = Dictionary());
	Ref<InputEvent> get_event() const;

	void set_allowed_input_types(int in_type_masks);

	InputEventConfigurationDialog();
};
