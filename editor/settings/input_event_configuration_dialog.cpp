/**************************************************************************/
/*  input_event_configuration_dialog.cpp                                  */

#include "input_event_configuration_dialog.h"

#include "core/input/input_map.h"
#include "core/object/callable_mp.h"
#include "editor/editor_string_names.h"
#include "editor/settings/input_event_rules.h"
#include "editor/themes/editor_scale.h"
#include "scene/ui/box_container.h"
#include "scene/ui/check_box.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/option_button.h"
#include "scene/ui/separator.h"
#include "scene/ui/tree.h"

InputEventConfigurationDialog::InputEventConfigurationDialog() {
	set_min_size(Size2i(800, 0) * EDSCALE);

	VBoxContainer *content = heap_new(VBoxContainer);
	add_child(content);
	_build_event_display(content);
	_build_input_list(content);
	_build_options(content);

	event_exists = heap_new(Label(TTRC("Error: This action already contains this input event.")));
	event_exists->set_theme_type_variation("HeaderSmall");
	event_exists->set_visible(false);
	content->add_child(event_exists);
}

void InputEventConfigurationDialog::_build_event_display(VBoxContainer *p_parent) {
	event_as_text = heap_new(Label);
	event_as_text->set_custom_minimum_size(Size2(500, 0) * EDSCALE);
	event_as_text->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	event_as_text->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	event_as_text->add_theme_font_size_override(SCENE_NAME(font_size), 18 * EDSCALE);
	event_as_text->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	p_parent->add_child(event_as_text);

	event_listener = heap_new(EventListenerLineEdit);
	event_listener->set_stretch_ratio(0.75);
	event_listener->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	event_listener->connect("event_changed", member_callable(this, &InputEventConfigurationDialog::_on_listen_input_changed));
	p_parent->add_child(event_listener);

	p_parent->add_child(heap_new(HSeparator));
}

void InputEventConfigurationDialog::_build_input_list(VBoxContainer *p_parent) {
	VBoxContainer *manual = heap_new(VBoxContainer);
	manual->set_name("Manual Selection");
	manual->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	p_parent->add_child(manual);

	input_list_search = heap_new(LineEdit);
	input_list_search->set_placeholder(TTRC("Filter Inputs"));
	input_list_search->set_accessibility_name(TTRC("Filter Inputs"));
	input_list_search->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	input_list_search->set_clear_button_enabled(true);
	input_list_search->connect(SCENE_NAME(text_changed), member_callable(this, &InputEventConfigurationDialog::_search_term_updated));
	manual->add_child(input_list_search);

	MarginContainer *frame = heap_new(MarginContainer);
	frame->set_theme_type_variation("NoBorderHorizontalWindow");
	frame->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	manual->add_child(frame);

	input_list_tree = heap_new(Tree);
	input_list_tree->set_columns(1);
	input_list_tree->set_hide_root(true);
	input_list_tree->set_scroll_hint_mode(Tree::SCROLL_HINT_MODE_BOTH);
	input_list_tree->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	input_list_tree->connect("item_activated", member_callable(this, &InputEventConfigurationDialog::_input_list_item_activated));
	input_list_tree->connect(SCENE_NAME(item_selected), member_callable(this, &InputEventConfigurationDialog::_input_list_item_selected));
	frame->add_child(input_list_tree);
	_update_input_list();
}

void InputEventConfigurationDialog::_build_options(VBoxContainer *p_parent) {
	additional_options_container = heap_new(VBoxContainer);
	additional_options_container->hide();

	Label *heading = heap_new(Label(TTRC("Additional Options")));
	heading->set_theme_type_variation("HeaderSmall");
	additional_options_container->add_child(heading);

	_build_device_row();
	_build_modifier_row();
	_build_key_rows();

	p_parent->add_child(additional_options_container);
}

void InputEventConfigurationDialog::_build_device_row() {
	device_container = heap_new(HBoxContainer);
	device_container->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	device_container->hide();
	additional_options_container->add_child(device_container);

	Label *caption = heap_new(Label(TTRC("Device:")));
	caption->set_theme_type_variation("HeaderSmall");
	device_container->add_child(caption);

	device_id_option = heap_new(OptionButton);
	device_id_option->set_accessibility_name(TTRC("Device:"));
	device_id_option->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	// Item 0 is "All Devices", so a device sits one place after its number.
	for (int device = InputMap::ALL_DEVICES; device < 8; device++) {
		device_id_option->add_item(EventListenerLineEdit::get_device_string(device));
	}
	device_id_option->connect(SCENE_NAME(item_selected), member_callable(this, &InputEventConfigurationDialog::_device_selection_changed));
	_set_current_device(InputMap::ALL_DEVICES);
	device_container->add_child(device_id_option);
}

void InputEventConfigurationDialog::_build_modifier_row() {
	const char *const tooltips[MOD_MAX] = {
		TTRC("Alt or Option key"),
		TTRC("Shift key"),
		TTRC("Control key"),
		TTRC("Meta/Windows or Command key"),
	};

	mod_container = heap_new(HBoxContainer);
	mod_container->hide();
	additional_options_container->add_child(mod_container);

	for (int i = 0; i < MOD_MAX; i++) {
		CheckBox *box = heap_new(CheckBox(mods[i]));
		// The key names stay as they are. Their tooltips are translated.
		box->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
		box->set_tooltip_auto_translate_mode(AUTO_TRANSLATE_MODE_ALWAYS);
		box->set_tooltip_text(tooltips[i]);
		box->connect(SCENE_NAME(toggled), member_callable(this, &InputEventConfigurationDialog::_mod_toggled).bind(i));
		mod_container->add_child(box);
		mod_checkboxes[i] = box;
	}
	mod_container->add_child(heap_new(VSeparator));

	autoremap_command_or_control_checkbox = heap_new(CheckBox(TTRC("Command / Control (auto)")));
	autoremap_command_or_control_checkbox->set_tooltip_text(TTRC("Automatically remaps between 'Meta' ('Command') and 'Control' depending on current platform."));
	autoremap_command_or_control_checkbox->set_pressed(false);
	autoremap_command_or_control_checkbox->connect(SCENE_NAME(toggled), member_callable(this, &InputEventConfigurationDialog::_autoremap_command_or_control_toggled));
	mod_container->add_child(autoremap_command_or_control_checkbox);
}

void InputEventConfigurationDialog::_build_key_rows() {
	// Items are added in KeyMode order, so an index is also a mode.
	key_mode = heap_new(OptionButton);
	key_mode->add_item(TTRC("Keycode (Latin Equivalent)"), InputEventRules::KEYMODE_KEYCODE);
	key_mode->add_item(TTRC("Physical Keycode (Position on US QWERTY Keyboard)"), InputEventRules::KEYMODE_PHY_KEYCODE);
	key_mode->add_item(TTRC("Key Label (Unicode, Case-Insensitive)"), InputEventRules::KEYMODE_UNICODE);
	key_mode->connect(SCENE_NAME(item_selected), member_callable(this, &InputEventConfigurationDialog::_key_mode_selected));
	key_mode->hide();
	additional_options_container->add_child(key_mode);

	location_container = heap_new(HBoxContainer);
	location_container->hide();
	location_container->add_child(heap_new(Label(TTRC("Physical Location"))));
	additional_options_container->add_child(location_container);

	key_location = heap_new(OptionButton);
	key_location->set_accessibility_name(TTRC("Physical Location"));
	key_location->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	key_location->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	// The texts arrive with NOTIFICATION_TRANSLATION_CHANGED.
	for (const KeyLocation location : { KeyLocation::UNSPECIFIED, KeyLocation::LEFT, KeyLocation::RIGHT }) {
		key_location->add_item(String(), (int)location);
	}
	key_location->connect(SCENE_NAME(item_selected), member_callable(this, &InputEventConfigurationDialog::_key_location_selected));
	location_container->add_child(key_location);
}

void InputEventConfigurationDialog::_apply_theme() {
	icons.load(this);
	input_list_search->set_right_icon(get_editor_theme_icon(CACHED_NAME("Search")));
	key_mode->set_item_icon(InputEventRules::KEYMODE_KEYCODE, icons.keyboard);
	key_mode->set_item_icon(InputEventRules::KEYMODE_PHY_KEYCODE, get_editor_theme_icon(CACHED_NAME("KeyboardPhysical")));
	key_mode->set_item_icon(InputEventRules::KEYMODE_UNICODE, get_editor_theme_icon(CACHED_NAME("KeyboardLabel")));

	const Color error_color = get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor));
	event_exists->add_theme_color_override(SCENE_NAME(font_color), error_color);
	const Ref<Font> bold = get_theme_font(CACHED_NAME("bold"), EditorStringName(EditorFonts));
	event_as_text->add_theme_font_override(SCENE_NAME(font), bold);

	_update_input_list();
}

void InputEventConfigurationDialog::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_THEME_CHANGED: {
			_apply_theme();
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED: {
			key_location->set_item_text(key_location->get_item_index((int)KeyLocation::UNSPECIFIED), TTR("Unspecified", "Key Location"));
			key_location->set_item_text(key_location->get_item_index((int)KeyLocation::LEFT), TTR("Left", "Key Location"));
			key_location->set_item_text(key_location->get_item_index((int)KeyLocation::RIGHT), TTR("Right", "Key Location"));
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			event_listener->grab_focus();
		} break;
	}
}

void InputEventConfigurationDialog::_set_event(const Ref<InputEvent> &p_event, const Ref<InputEvent> &p_original, bool p_update_list_selection) {
	if (p_event.is_null()) {
		_forget_event();
		event_exists->set_visible(false);
		get_ok_button()->set_disabled(false);
		return;
	}
	if (_try_answer_with_key(p_event)) {
		return;
	}
	_show_event(p_event, p_original);
	if (!_show_options(p_event)) {
		_forget_event();
		return;
	}
	_show_key_modes(p_original);

	if (p_update_list_selection && InputEventRules::type_of(p_event) != 0) {
		in_tree_update = true;
		InputEventList::reveal(input_list_tree, p_event);
		in_tree_update = false;
	}
}

void InputEventConfigurationDialog::_forget_event() {
	event = Ref<InputEvent>();
	original_event = Ref<InputEvent>();
	event_listener->clear_event();
	event_as_text->set_text(TTRC("No Event Configured"));
	additional_options_container->hide();
	input_list_tree->deselect_all();
	_update_input_list();
}

bool InputEventConfigurationDialog::_try_answer_with_key(const Ref<InputEvent> &p_event) {
	// With a binding already set, Enter and Escape answer the dialog. A closed
	// dialog is being filled in, and its binding may well be Escape.
	const Ref<InputEventKey> key = p_event;
	if (event.is_null() || key.is_null()) {
		return false;
	}
	if (!is_visible() || !event_listener->has_focus() || key->get_modifiers_mask()) {
		return false;
	}
	if (key->get_physical_keycode() == Key::ENTER) {
		_ok_pressed();
		return true;
	}
	if (key->get_physical_keycode() == Key::ESCAPE) {
		_cancel_pressed();
		return true;
	}
	return false;
}

void InputEventConfigurationDialog::_show_event(const Ref<InputEvent> &p_event, const Ref<InputEvent> &p_original) {
	// A different event left in the listener box would contradict this one.
	const Ref<InputEvent> listened = event_listener->get_event();
	if (listened.is_valid() && !listened->is_match(p_event)) {
		event_listener->clear_event();
	}
	event = p_event;
	original_event = p_original;
	event_as_text->set_text(EventListenerLineEdit::get_event_text(event, true));

	const bool taken = InputEventRules::find_match(action_events, p_event) >= 0;
	event_exists->set_visible(taken);
	get_ok_button()->set_disabled(taken);
}

bool InputEventConfigurationDialog::_show_options(const Ref<InputEvent> &p_event) {
	const Ref<InputEventWithModifiers> modified = p_event;
	if (modified.is_valid()) {
		mod_checkboxes[MOD_ALT]->set_pressed(modified->is_alt_pressed());
		mod_checkboxes[MOD_SHIFT]->set_pressed(modified->is_shift_pressed());
		mod_checkboxes[MOD_CTRL]->set_pressed(modified->is_ctrl_pressed());
		mod_checkboxes[MOD_META]->set_pressed(modified->is_meta_pressed());
		autoremap_command_or_control_checkbox->set_pressed(modified->is_command_or_control_autoremap());
	}

	const Ref<InputEventKey> key = p_event;
	bool sided = false;
	if (key.is_valid()) {
		const InputEventRules::KeyMode event_mode = InputEventRules::mode_of(key);
		if (event_mode == InputEventRules::KEYMODE_NONE) {
			return false;
		}
		key_mode->select(event_mode);
		sided = event_mode == InputEventRules::KEYMODE_PHY_KEYCODE && InputEventRules::has_two_locations(key->get_physical_keycode());
		if (sided) {
			key_location->select((int)key->get_location());
		}
	}

	const int type = InputEventRules::type_of(p_event);
	const bool from_device = type != 0 && type != INPUT_KEY;
	if (from_device) {
		_set_current_device(event->get_device());
	}

	mod_container->set_visible(modified.is_valid());
	device_container->set_visible(from_device);
	key_mode->set_visible(key.is_valid());
	location_container->set_visible(sided);
	additional_options_container->show();
	return true;
}

void InputEventConfigurationDialog::_show_key_modes(const Ref<InputEventKey> &p_original) {
	if (p_original.is_null()) {
		return;
	}
	InputEventRules::complete_key_codes(p_original);
	key_mode->set_item_disabled(InputEventRules::KEYMODE_KEYCODE, p_original->get_keycode() == Key::NONE);
	key_mode->set_item_disabled(InputEventRules::KEYMODE_PHY_KEYCODE, p_original->get_physical_keycode() == Key::NONE);
	key_mode->set_item_disabled(InputEventRules::KEYMODE_UNICODE, p_original->get_key_label() == Key::NONE);
}

void InputEventConfigurationDialog::_on_listen_input_changed(const Ref<InputEvent> &p_event) {
	if (p_event.is_null() || p_event->is_echo() || !p_event->is_pressed()) {
		return;
	}
	if (!(allowed_input_types & InputEventRules::type_of(p_event))) {
		return;
	}

	const Ref<InputEvent> original = p_event->duplicate();
	InputEventRules::normalize_captured(p_event, key_mode->get_selected_id(), key_location->get_selected_id());
	// The device picked in the dialog outranks the one that was pressed.
	p_event->set_device(_get_current_device());
	_set_event(p_event, original);
}

void InputEventConfigurationDialog::_search_term_updated(const String &) {
	_update_input_list();
}

void InputEventConfigurationDialog::_update_input_list() {
	InputEventList::fill(input_list_tree, { allowed_input_types, input_list_search->get_text() }, icons);
}

void InputEventConfigurationDialog::_input_list_item_activated() {
	TreeItem *item = input_list_tree->get_selected();
	item->set_collapsed(!item->is_collapsed());
}

void InputEventConfigurationDialog::_input_list_item_selected() {
	TreeItem *item = input_list_tree->get_selected();
	// Categories carry a type and are not a choice.
	if (in_tree_update || item->has_meta("__type")) {
		return;
	}

	const Ref<InputEvent> chosen = InputEventList::event_of(item);
	if (chosen.is_null()) {
		return;
	}
	const Ref<InputEventWithModifiers> modified = chosen;
	if (modified.is_valid()) {
		_apply_checked_modifiers(modified);
	}
	const Ref<InputEventKey> key = chosen;
	if (key.is_valid()) {
		_choose_listed_key(key);
		return;
	}
	chosen->set_device(_get_current_device());
	_set_event(chosen, chosen, false);
}

void InputEventConfigurationDialog::_apply_checked_modifiers(const Ref<InputEventWithModifiers> &p_event) const {
	p_event->set_alt_pressed(mod_checkboxes[MOD_ALT]->is_pressed());
	p_event->set_shift_pressed(mod_checkboxes[MOD_SHIFT]->is_pressed());
	// Autoremapping owns Ctrl and Meta.
	if (autoremap_command_or_control_checkbox->is_pressed()) {
		p_event->set_command_or_control_autoremap(true);
		return;
	}
	p_event->set_ctrl_pressed(mod_checkboxes[MOD_CTRL]->is_pressed());
	p_event->set_meta_pressed(mod_checkboxes[MOD_META]->is_pressed());
}

void InputEventConfigurationDialog::_choose_listed_key(const Ref<InputEventKey> &p_key) {
	const Ref<InputEventKey> original = p_key->duplicate();
	// A listed key has no label of its own, so it binds by position instead.
	if (key_mode->get_selected_id() == InputEventRules::KEYMODE_UNICODE) {
		key_mode->select(InputEventRules::KEYMODE_PHY_KEYCODE);
	}
	InputEventRules::keep_mode_code(p_key, key_mode->get_selected_id());
	_set_event(p_key, original, false);
}

void InputEventConfigurationDialog::_mod_toggled(bool p_checked, int p_index) {
	const Ref<InputEventWithModifiers> modified = event;
	if (modified.is_null()) {
		return;
	}

	const bool remapped = autoremap_command_or_control_checkbox->is_pressed();
	if (p_index == MOD_ALT) {
		modified->set_alt_pressed(p_checked);
	} else if (p_index == MOD_SHIFT) {
		modified->set_shift_pressed(p_checked);
	} else if (p_index == MOD_CTRL && !remapped) {
		modified->set_ctrl_pressed(p_checked);
	} else if (p_index == MOD_META && !remapped) {
		modified->set_meta_pressed(p_checked);
	}
	_set_event(modified, original_event);
}

void InputEventConfigurationDialog::_autoremap_command_or_control_toggled(bool p_checked) {
	const Ref<InputEventWithModifiers> modified = event;
	if (modified.is_valid()) {
		modified->set_command_or_control_autoremap(p_checked);
		_set_event(modified, original_event);
	}
	mod_checkboxes[MOD_CTRL]->set_visible(!p_checked);
	mod_checkboxes[MOD_META]->set_visible(!p_checked);
}

void InputEventConfigurationDialog::_key_mode_selected(int p_index) {
	const Ref<InputEventKey> key = event;
	const Ref<InputEventKey> original = original_event;
	if (key.is_null() || original.is_null()) {
		return;
	}
	InputEventRules::take_mode_code(key, original, key_mode->get_selected_id());
	_set_event(key, original_event);
}

void InputEventConfigurationDialog::_key_location_selected(int p_location) {
	const Ref<InputEventKey> key = event;
	if (key.is_null()) {
		return;
	}
	key->set_location((KeyLocation)p_location);
	_set_event(key, original_event);
}

void InputEventConfigurationDialog::_device_selection_changed(int p_index) {
	event->set_device(p_index + InputMap::ALL_DEVICES);
	event_as_text->set_text(EventListenerLineEdit::get_event_text(event, true));
}

void InputEventConfigurationDialog::_set_current_device(int p_device) {
	device_id_option->select(p_device - InputMap::ALL_DEVICES);
}

int InputEventConfigurationDialog::_get_current_device() const {
	return device_id_option->get_selected() + InputMap::ALL_DEVICES;
}

void InputEventConfigurationDialog::popup_and_configure(const Ref<InputEvent> &p_event, const String &p_action_name, const Dictionary &p_action) {
	action_events = p_action.get("events", Array()).duplicate();

	if (p_event.is_valid()) {
		// The event being edited must not count as its own duplicate.
		const int own = InputEventRules::find_match(action_events, p_event);
		if (own >= 0) {
			action_events.remove_at(own);
		}
		_set_event(p_event->duplicate(), p_event->duplicate());
	} else {
		_start_blank();
	}

	set_title(p_action_name.is_empty() ? TTR("Event Configuration") : vformat(TTR("Event Configuration for \"%s\""), p_action_name));
	popup_centered(Size2(0, 400) * EDSCALE);
}

void InputEventConfigurationDialog::_start_blank() {
	_set_event(Ref<InputEvent>(), Ref<InputEvent>());
	for (CheckBox *box : mod_checkboxes) {
		box->set_pressed(false);
	}
	autoremap_command_or_control_checkbox->set_pressed(false);
	// Physical keycodes keep their place on any keyboard layout, which suits
	// game controls such as WASD.
	key_mode->select(InputEventRules::KEYMODE_PHY_KEYCODE);
	// All devices, either side of the keyboard.
	device_id_option->select(0);
	key_location->select(0);
}

Ref<InputEvent> InputEventConfigurationDialog::get_event() const {
	return event;
}

void InputEventConfigurationDialog::set_allowed_input_types(int p_type_mask) {
	allowed_input_types = p_type_mask;
	event_listener->set_allowed_input_types(p_type_mask);
}
