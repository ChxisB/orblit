/**************************************************************************/
/*  input_event_configuration_dialog.h                                    */

#pragma once

#include "editor/settings/event_listener_line_edit.h"
#include "editor/settings/input_event_list.h"
#include "scene/ui/dialogs.h"

class CheckBox;
class OptionButton;

// Picks the input event an action or shortcut is bound to. The event comes
// from pressing it, or from a list of every known input.
class InputEventConfigurationDialog : public ConfirmationDialog {
	ORBLIT_CLASS(InputEventConfigurationDialog, ConfirmationDialog)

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

	// The event being configured, and a copy that keeps every key code.
	Ref<InputEvent> event;
	Ref<InputEvent> original_event;
	// The other events of the action, for the duplicate warning.
	Array action_events;
	int allowed_input_types = INPUT_KEY | INPUT_MOUSE_BUTTON | INPUT_JOY_BUTTON | INPUT_JOY_MOTION;
	// Set while the dialog selects list entries itself.
	bool in_tree_update = false;
	InputEventList::Icons icons;

	Label *event_as_text = nullptr;
	EventListenerLineEdit *event_listener = nullptr;
	LineEdit *input_list_search = nullptr;
	Tree *input_list_tree = nullptr;

	// Which of these show depends on the kind of event.
	VBoxContainer *additional_options_container = nullptr;
	HBoxContainer *device_container = nullptr;
	OptionButton *device_id_option = nullptr;
	HBoxContainer *mod_container = nullptr;
	CheckBox *mod_checkboxes[MOD_MAX] = {};
	CheckBox *autoremap_command_or_control_checkbox = nullptr;
	OptionButton *key_mode = nullptr;
	HBoxContainer *location_container = nullptr;
	OptionButton *key_location = nullptr;

	Label *event_exists = nullptr;

	void _build_event_display(VBoxContainer *p_parent);
	void _build_input_list(VBoxContainer *p_parent);
	void _build_options(VBoxContainer *p_parent);
	void _build_device_row();
	void _build_modifier_row();
	void _build_key_rows();
	void _apply_theme();

	void _set_event(const Ref<InputEvent> &p_event, const Ref<InputEvent> &p_original, bool p_update_list_selection = true);
	void _forget_event();
	// Returns true when the key answered the dialog instead of being bound.
	[[nodiscard]] bool _try_answer_with_key(const Ref<InputEvent> &p_event);
	void _show_event(const Ref<InputEvent> &p_event, const Ref<InputEvent> &p_original);
	// Returns false for a key event that names no key.
	[[nodiscard]] bool _show_options(const Ref<InputEvent> &p_event);
	void _show_key_modes(const Ref<InputEventKey> &p_original);
	void _start_blank();

	void _on_listen_input_changed(const Ref<InputEvent> &p_event);
	void _search_term_updated(const String &p_term);
	void _update_input_list();
	void _input_list_item_activated();
	void _input_list_item_selected();
	void _apply_checked_modifiers(const Ref<InputEventWithModifiers> &p_event) const;
	void _choose_listed_key(const Ref<InputEventKey> &p_key);

	void _mod_toggled(bool p_checked, int p_index);
	void _autoremap_command_or_control_toggled(bool p_checked);
	void _key_mode_selected(int p_index);
	void _key_location_selected(int p_location);
	void _device_selection_changed(int p_index);
	void _set_current_device(int p_device);
	[[nodiscard]] int _get_current_device() const;

protected:
	void _notification(int p_what);

public:
	// Without an event the dialog starts blank. The action name only titles it.
	void popup_and_configure(const Ref<InputEvent> &p_event = Ref<InputEvent>(), const String &p_action_name = "", const Dictionary &p_action = Dictionary());
	[[nodiscard]] Ref<InputEvent> get_event() const;

	void set_allowed_input_types(int p_type_mask);

	InputEventConfigurationDialog();
};
