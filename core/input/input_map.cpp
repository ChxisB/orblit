/**************************************************************************/
/*  input_map.cpp                                                         */

#include "input_map.h"

#include "core/config/project_settings.h"
#include "core/containers/hash_set.h"
#include "core/input/input.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "core/os/os.h"
#include "core/variant/typed_array.h"
#include "core/variant/variant_parser.h"

namespace {

using EventList = List<Ref<InputEvent>>;
using BuiltinMap = HashMap<String, EventList>;

// Project settings keep each action under "input/<action name>".
constexpr const char *INPUT_SETTING_PREFIX = "input/";

Vector<String> list_input_setting_names() {
	List<PropertyInfo> properties;
	ProjectSettings::get_singleton()->get_property_list(&properties);

	Vector<String> names;
	for (const PropertyInfo &info : properties) {
		if (info.name.begins_with(INPUT_SETTING_PREFIX)) {
			names.push_back(info.name);
		}
	}
	return names;
}

String action_name_of_setting(const String &in_setting_name) {
	return in_setting_name.substr(in_setting_name.find_char('/') + 1);
}

// Events saved before device ids existed carry device 0. Keyboard and mouse
// events get their own ids now, so a zero is upgraded on the way in.
int current_device_id_for(InputEventType in_type) {
	switch (in_type) {
		case InputEventType::KEY:
			return InputEvent::DEVICE_ID_KEYBOARD;
		case InputEventType::MOUSE_BUTTON:
		case InputEventType::MOUSE_MOTION:
			return InputEvent::DEVICE_ID_MOUSE;
		default:
			return 0;
	}
}

void release_action_if_pressed(const StringName &in_action) {
	Input *input = Input::get_singleton();
	if (input->is_action_pressed(in_action)) {
		input->action_release(in_action);
	}
}

#ifdef TOOLS_ENABLED
// Script functions whose first argument names an action, so the editor can offer the project's actions there.
bool takes_action_as_first_argument(const String &in_function) {
	static const char *const FUNCTIONS[] = {
		"has_action", "erase_action", "action_set_deadzone", "action_get_deadzone", "action_has_event",
		"action_add_event", "action_get_events", "action_erase_event", "action_erase_events"
	};
	for (const char *name : FUNCTIONS) {
		if (in_function == name) {
			return true;
		}
	}
	return false;
}
#endif

} // namespace

void InputMap::register_members() {
	ClassRegistry::bind_method(D_METHOD("has_action", "action"), &InputMap::has_action);
	ClassRegistry::bind_method(D_METHOD("get_actions"), &InputMap::get_actions);
	ClassRegistry::bind_method(D_METHOD("get_builtin_actions_text"), &InputMap::get_builtin_actions_text);
	ClassRegistry::bind_method(D_METHOD("add_action", "action", "deadzone"), &InputMap::add_action, DEFVAL(DEFAULT_DEADZONE));
	ClassRegistry::bind_method(D_METHOD("erase_action", "action"), &InputMap::erase_action);

	ClassRegistry::bind_method(D_METHOD("get_action_description", "action"), &InputMap::get_action_description);

	ClassRegistry::bind_method(D_METHOD("action_set_deadzone", "action", "deadzone"), &InputMap::action_set_deadzone);
	ClassRegistry::bind_method(D_METHOD("action_get_deadzone", "action"), &InputMap::action_get_deadzone);
	ClassRegistry::bind_method(D_METHOD("action_add_event", "action", "event"), &InputMap::action_add_event);
	ClassRegistry::bind_method(D_METHOD("action_has_event", "action", "event"), &InputMap::action_has_event);
	ClassRegistry::bind_method(D_METHOD("action_erase_event", "action", "event"), &InputMap::action_erase_event);
	ClassRegistry::bind_method(D_METHOD("action_erase_events", "action"), &InputMap::action_erase_events);
	ClassRegistry::bind_method(D_METHOD("action_get_events", "action"), &InputMap::get_action_events_as_array);
	ClassRegistry::bind_method(D_METHOD("event_is_action", "event", "action", "exact_match"), &InputMap::event_is_action, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("load_from_project_settings"), &InputMap::load_from_project_settings);

	ADD_SIGNAL(MethodInfo("project_settings_loaded"));
}

String InputMap::suggest_actions(const StringName &in_action_arg) const {
	// Below this score a suggestion is more likely noise than a typo fix.
	constexpr float MIN_SUGGESTION_SCORE = 0.4f;

	const StringName *best_match = nullptr;
	float best_score = 0.0f;
	for (const KeyValue<StringName, Action> &entry : input_map) {
		const float score = String(entry.key).similarity(in_action_arg);
		if (score > best_score) {
			best_match = &entry.key;
			best_score = score;
		}
	}

	String message = vformat("The InputMap action \"%s\" doesn't exist.", in_action_arg);
	if (best_match != nullptr && best_score >= MIN_SUGGESTION_SCORE) {
		message += vformat(" Did you mean \"%s\"?", *best_match);
	}
	return message;
}

#ifdef TOOLS_ENABLED
void InputMap::get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const {
	const String function_name = in_function;
	const bool names_an_action = (in_idx_arg == 0 && takes_action_as_first_argument(function_name)) ||
			(in_idx_arg == 1 && function_name == "event_is_action");

	if (names_an_action) {
		// The editor's own InputMap holds editor actions, so read the project's actions from its settings.
		for (const String &setting : list_input_setting_names()) {
			out_options->push_back(action_name_of_setting(setting).quote());
		}
	}

	Object::get_argument_options(in_function, in_idx_arg, out_options);
}
#endif

InputMap::Action *InputMap::find_action(const StringName &in_action) const {
	return input_map.getptr(in_action);
}

void InputMap::add_action(const StringName &in_action_arg, float in_deadzone) {
	RETURN_IF_MSG(input_map.has(in_action_arg), vformat("InputMap already has action \"%s\".", String(in_action_arg)));

	// Ids are handed out once per process and never reused.
	static int next_action_id = 1;
	input_map.insert(in_action_arg, Action{ next_action_id++, in_deadzone, {} });
}

void InputMap::erase_action(const StringName &in_action_arg) {
	RETURN_IF_MSG(!input_map.has(in_action_arg), suggest_actions(in_action_arg));

	input_map.erase(in_action_arg);
}

bool InputMap::has_action(const StringName &in_action_arg) const {
	return input_map.has(in_action_arg);
}

TypedArray<StringName> InputMap::get_actions() {
	TypedArray<StringName> names;
	names.resize(input_map.size());

	int slot = 0;
	for (const KeyValue<StringName, Action> &entry : input_map) {
		names[slot++] = entry.key;
	}
	return names;
}

String InputMap::get_action_description(const StringName &in_action_arg) const {
	const Action *action = find_action(in_action_arg);
	RETURN_VALUE_IF_MSG(action == nullptr, String(), suggest_actions(in_action_arg));

	String description;
	for (const Ref<InputEvent> &event : action->inputs) {
		const Ref<InputEventKey> as_key = event;
		if (as_key.is_null()) {
			continue;
		}
		if (!description.is_empty()) {
			description += RTR(" or ");
		}
		description += as_key->as_text();
	}
	return description.is_empty() ? RTR("Action has no bound inputs") : description;
}

float InputMap::action_get_deadzone(const StringName &in_action_arg) {
	const Action *action = find_action(in_action_arg);
	RETURN_VALUE_IF_MSG(action == nullptr, 0.0f, suggest_actions(in_action_arg));

	return action->deadzone;
}

void InputMap::action_set_deadzone(const StringName &in_action_arg, float in_deadzone) {
	Action *action = find_action(in_action_arg);
	RETURN_IF_MSG(action == nullptr, suggest_actions(in_action_arg));

	action->deadzone = in_deadzone;
}

List<Ref<InputEvent>>::Element *InputMap::find_matching_event(Action &in_action, const Ref<InputEvent> &in_event, bool in_exact_match, bool *out_pressed, float *out_strength, float *out_raw_strength, int *out_event_index) const {
	RETURN_VALUE_IF(in_event.is_null(), nullptr);

	int position = 0;
	for (EventList::Element *node = in_action.inputs.front(); node; node = node->next(), position++) {
		const Ref<InputEvent> &candidate = node->get();
		const int candidate_device = candidate->get_device();
		const bool device_fits = candidate_device == ALL_DEVICES || candidate_device == in_event->get_device();
		if (!device_fits || !candidate->action_match(in_event, in_exact_match, in_action.deadzone, out_pressed, out_strength, out_raw_strength)) {
			continue;
		}
		if (out_event_index) {
			*out_event_index = position;
		}
		return node;
	}
	return nullptr;
}

void InputMap::action_add_event(const StringName &in_action_arg, RequiredParam<InputEvent> in_event) {
	EXTRACT_PARAM_OR_FAIL_MSG(event, in_event, "It's not a reference to a valid InputEvent object.");
	Action *action = find_action(in_action_arg);
	RETURN_IF_MSG(action == nullptr, suggest_actions(in_action_arg));

	const bool already_bound = find_matching_event(*action, event, true) != nullptr;
	if (already_bound) {
		return;
	}

	if (event->get_device() == 0) {
		const int device = current_device_id_for(event->get_type());
		if (device != 0) {
			event->set_device(device);
		}
	}
	action->inputs.push_back(event);
}

bool InputMap::action_has_event(const StringName &in_action_arg, RequiredParam<InputEvent> in_event) {
	EXTRACT_PARAM_OR_FAIL_V(event, in_event, false);
	Action *action = find_action(in_action_arg);
	RETURN_VALUE_IF_MSG(action == nullptr, false, suggest_actions(in_action_arg));

	return find_matching_event(*action, event, true) != nullptr;
}

void InputMap::action_erase_event(const StringName &in_action_arg, RequiredParam<InputEvent> in_event) {
	EXTRACT_PARAM_OR_FAIL(event, in_event);
	Action *action = find_action(in_action_arg);
	RETURN_IF_MSG(action == nullptr, suggest_actions(in_action_arg));

	EventList::Element *match = find_matching_event(*action, event, true);
	if (match == nullptr) {
		return;
	}
	action->inputs.erase(match);
	release_action_if_pressed(in_action_arg);
}

void InputMap::action_erase_events(const StringName &in_action_arg) {
	Action *action = find_action(in_action_arg);
	RETURN_IF_MSG(action == nullptr, suggest_actions(in_action_arg));

	release_action_if_pressed(in_action_arg);
	action->inputs.clear();
}

const List<Ref<InputEvent>> *InputMap::action_get_events(const StringName &in_action_arg) {
	const Action *action = find_action(in_action_arg);
	return action != nullptr ? &action->inputs : nullptr;
}

TypedArray<InputEvent> InputMap::get_action_events_as_array(const StringName &in_action_arg) {
	TypedArray<InputEvent> events;
	const EventList *bound = action_get_events(in_action_arg);
	if (bound == nullptr) {
		return events;
	}
	for (const Ref<InputEvent> &event : *bound) {
		events.push_back(event);
	}
	return events;
}

bool InputMap::event_is_action(RequiredParam<InputEvent> in_event, const StringName &in_action_arg, bool in_exact_match) const {
	EXTRACT_PARAM_OR_FAIL_V(event, in_event, false);
	return event_get_action_status(event, in_action_arg, in_exact_match);
}

int InputMap::event_get_index(const Ref<InputEvent> &in_event, const StringName &in_action_arg, bool in_exact_match) const {
	int index = -1;
	const bool matched = event_get_action_status(in_event, in_action_arg, in_exact_match, nullptr, nullptr, nullptr, &index);
	return matched ? index : -1;
}

bool InputMap::event_get_action_status(const Ref<InputEvent> &in_event, const StringName &in_action_arg, bool in_exact_match, bool *out_pressed, float *out_strength, float *out_raw_strength, int *out_event_index) const {
	Action *action = find_action(in_action_arg);
	RETURN_VALUE_IF_MSG(action == nullptr, false, suggest_actions(in_action_arg));

	const Ref<InputEventAction> action_event = in_event;
	if (action_event.is_null()) {
		return find_matching_event(*action, in_event, in_exact_match, out_pressed, out_strength, out_raw_strength, out_event_index) != nullptr;
	}

	// An action event states its own state, so no bound event is consulted.
	const bool pressed = action_event->is_pressed();
	const float strength = pressed ? action_event->get_strength() : 0.0f;
	if (out_pressed != nullptr) {
		*out_pressed = pressed;
	}
	if (out_strength != nullptr) {
		*out_strength = strength;
	}
	if (out_raw_strength != nullptr) {
		*out_raw_strength = strength;
	}
	if (out_event_index != nullptr) {
		const int stated_index = action_event->get_event_index();
		*out_event_index = stated_index >= 0 ? stated_index : (int)action->inputs.size();
	}
	return action_event->get_action() == in_action_arg;
}

const HashMap<StringName, InputMap::Action> &InputMap::get_action_map() const {
	return input_map;
}

void InputMap::load_from_project_settings() {
	input_map.clear();

	for (const String &setting : list_input_setting_names()) {
		Dictionary definition = GET_PROJECT_SETTING(setting);
		if (!definition.has("events")) {
			continue;
		}

		const String name = action_name_of_setting(setting);
		const float deadzone = definition.has("deadzone") ? (float)definition["deadzone"] : DEFAULT_DEADZONE;
		Array events = definition["events"];

		add_action(name, deadzone);
		for (int i = 0; i < events.size(); i++) {
			const Ref<InputEvent> event = events[i];
			if (event.is_valid()) {
				action_add_event(name, event);
			}
		}
	}

	emit_signal("project_settings_loaded");
}

namespace {

struct BuiltinActionLabel {
	const char *action;
	const char *label;
};

// Rows share lines so the whole table stays on a few screens. The labels are
// marked for translation, and a name missing here is shown as it is written.
// clang-format off
const BuiltinActionLabel BUILTIN_ACTION_LABELS[] = {
	{ "ui_accept", TTRC("Accept") }, { "ui_select", TTRC("Select") }, { "ui_cancel", TTRC("Cancel") },
	{ "ui_close_dialog", TTRC("Close Dialog") }, { "ui_focus_next", TTRC("Focus Next") }, { "ui_focus_prev", TTRC("Focus Prev") },
	{ "ui_left", TTRC("Left") }, { "ui_right", TTRC("Right") }, { "ui_up", TTRC("Up") }, { "ui_down", TTRC("Down") },
	{ "ui_page_up", TTRC("Page Up") }, { "ui_page_down", TTRC("Page Down") }, { "ui_home", TTRC("Home") }, { "ui_end", TTRC("End") },
	{ "ui_cut", TTRC("Cut") }, { "ui_copy", TTRC("Copy") }, { "ui_paste", TTRC("Paste") },
	{ "ui_focus_mode", TTRC("Toggle Tab Focus Mode") }, { "ui_undo", TTRC("Undo") }, { "ui_redo", TTRC("Redo") },
	{ "ui_text_completion_query", TTRC("Completion Query") }, { "ui_text_newline", TTRC("New Line") },
	{ "ui_text_newline_blank", TTRC("New Blank Line") }, { "ui_text_newline_above", TTRC("New Line Above") },
	{ "ui_text_indent", TTRC("Indent") }, { "ui_text_dedent", TTRC("Dedent") }, { "ui_text_backspace", TTRC("Backspace") },
	{ "ui_text_backspace_word", TTRC("Backspace Word") }, { "ui_text_backspace_all_to_left", TTRC("Backspace all to Left") },
	{ "ui_text_delete", TTRC("Delete") }, { "ui_text_delete_word", TTRC("Delete Word") },
	{ "ui_text_delete_all_to_right", TTRC("Delete all to Right") },
	{ "ui_text_caret_left", TTRC("Caret Left") }, { "ui_text_caret_word_left", TTRC("Caret Word Left") },
	{ "ui_text_caret_right", TTRC("Caret Right") }, { "ui_text_caret_word_right", TTRC("Caret Word Right") },
	{ "ui_text_caret_up", TTRC("Caret Up") }, { "ui_text_caret_down", TTRC("Caret Down") },
	{ "ui_text_caret_line_start", TTRC("Caret Line Start") }, { "ui_text_caret_line_end", TTRC("Caret Line End") },
	{ "ui_text_caret_page_up", TTRC("Caret Page Up") }, { "ui_text_caret_page_down", TTRC("Caret Page Down") },
	{ "ui_text_caret_document_start", TTRC("Caret Document Start") }, { "ui_text_caret_document_end", TTRC("Caret Document End") },
	{ "ui_text_caret_add_below", TTRC("Caret Add Below") }, { "ui_text_caret_add_above", TTRC("Caret Add Above") },
	{ "ui_text_scroll_up", TTRC("Scroll Up") }, { "ui_text_scroll_down", TTRC("Scroll Down") },
	{ "ui_text_select_all", TTRC("Select All") }, { "ui_text_select_word_under_caret", TTRC("Select Word Under Caret") },
	{ "ui_text_add_selection_for_next_occurrence", TTRC("Add Selection for Next Occurrence") },
	{ "ui_text_skip_selection_for_next_occurrence", TTRC("Skip Selection for Next Occurrence") },
	{ "ui_text_clear_carets_and_selection", TTRC("Clear Carets and Selection") },
	{ "ui_text_toggle_insert_mode", TTRC("Toggle Insert Mode") }, { "ui_text_submit", TTRC("Submit Text") },
	{ "ui_graph_duplicate", TTRC("Duplicate Nodes") }, { "ui_graph_delete", TTRC("Delete Nodes") },
	{ "ui_graph_follow_left", TTRC("Follow Input Port Connection") }, { "ui_graph_follow_right", TTRC("Follow Output Port Connection") },
	{ "ui_filedialog_delete", TTRC("Delete") }, { "ui_filedialog_up_one_level", TTRC("Go Up One Level") },
	{ "ui_filedialog_refresh", TTRC("Refresh") }, { "ui_filedialog_show_hidden", TTRC("Show Hidden") },
	{ "ui_filedialog_find", TTRC("Find") }, { "ui_filedialog_focus_path", TTRC("Focus Path") },
	{ "ui_swap_input_direction", TTRC("Swap Input Direction") }, { "ui_unicode_start", TTRC("Start Unicode Character Input") },
	{ "ui_colorpicker_delete_preset", TTRC("ColorPicker: Delete Preset") },
	{ "ui_accessibility_drag_and_drop", TTRC("Accessibility: Keyboard Drag and Drop") },
	{ "ui_toggle_fullscreen", TTRC("Toggle Fullscreen") },
};
// clang-format on

} // namespace

String InputMap::get_builtin_display_name(const String &in_name_arg) const {
	// Platform variants such as "ui_cut.macos" share the label of the plain name.
	const String action = in_name_arg.get_slicec('.', 0);
	for (const BuiltinActionLabel &row : BUILTIN_ACTION_LABELS) {
		if (action == row.action) {
			return row.label;
		}
	}
	return in_name_arg;
}

namespace {

Ref<InputEvent> key_event(Key in_key) {
	return InputEventKey::create_reference(in_key);
}

Ref<InputEvent> pad_button_event(JoyButton in_button) {
	return InputEventJoypadButton::create_reference(in_button);
}

Ref<InputEvent> pad_axis_event(JoyAxis in_axis, float in_direction) {
	return InputEventJoypadMotion::create_reference(in_axis, in_direction);
}

Key with_cmd(Key in_key) {
	return in_key | KeyModifierMask::CMD_OR_CTRL;
}

Key with_ctrl(Key in_key) {
	return in_key | KeyModifierMask::CTRL;
}

Key with_shift(Key in_key) {
	return in_key | KeyModifierMask::SHIFT;
}

Key with_alt(Key in_key) {
	return in_key | KeyModifierMask::ALT;
}

Key with_meta(Key in_key) {
	return in_key | KeyModifierMask::META;
}

// A name with a dot suffix, such as "ui_cut.macos", replaces the plain name on that platform.
void add_builtin(BuiltinMap &out_builtins, const char *in_name, std::initializer_list<Ref<InputEvent>> in_events) {
	EventList events;
	for (const Ref<InputEvent> &event : in_events) {
		events.push_back(event);
	}
	out_builtins.insert(in_name, events);
}

void add_navigation_builtins(BuiltinMap &out_builtins) {
	add_builtin(out_builtins, "ui_accept", { key_event(Key::ENTER), key_event(Key::KP_ENTER), key_event(Key::SPACE) });
	add_builtin(out_builtins, "ui_select", { pad_button_event(JoyButton::Y), key_event(Key::SPACE) });
	add_builtin(out_builtins, "ui_cancel", { key_event(Key::ESCAPE) });
	add_builtin(out_builtins, "ui_close_dialog", { key_event(Key::ESCAPE) });
	add_builtin(out_builtins, "ui_close_dialog.macos", { key_event(with_meta(Key::W)), key_event(Key::ESCAPE) });
	add_builtin(out_builtins, "ui_focus_next", { key_event(Key::TAB) });
	add_builtin(out_builtins, "ui_focus_prev", { key_event(with_shift(Key::TAB)) });
	add_builtin(out_builtins, "ui_left", { key_event(Key::LEFT), pad_button_event(JoyButton::DPAD_LEFT), pad_axis_event(JoyAxis::LEFT_X, -1.0) });
	add_builtin(out_builtins, "ui_right", { key_event(Key::RIGHT), pad_button_event(JoyButton::DPAD_RIGHT), pad_axis_event(JoyAxis::LEFT_X, 1.0) });
	add_builtin(out_builtins, "ui_up", { key_event(Key::UP), pad_button_event(JoyButton::DPAD_UP), pad_axis_event(JoyAxis::LEFT_Y, -1.0) });
	add_builtin(out_builtins, "ui_down", { key_event(Key::DOWN), pad_button_event(JoyButton::DPAD_DOWN), pad_axis_event(JoyAxis::LEFT_Y, 1.0) });
	add_builtin(out_builtins, "ui_page_up", { key_event(Key::PAGEUP) });
	add_builtin(out_builtins, "ui_page_down", { key_event(Key::PAGEDOWN) });
	add_builtin(out_builtins, "ui_home", { key_event(Key::HOME) });
	add_builtin(out_builtins, "ui_end", { key_event(Key::END) });
	add_builtin(out_builtins, "ui_accessibility_drag_and_drop", {});
}

void add_clipboard_builtins(BuiltinMap &out_builtins) {
	add_builtin(out_builtins, "ui_cut", { key_event(with_cmd(Key::X)), key_event(with_shift(Key::KEY_DELETE)) });
	add_builtin(out_builtins, "ui_copy", { key_event(with_cmd(Key::C)), key_event(with_cmd(Key::INSERT)) });
	add_builtin(out_builtins, "ui_focus_mode", { key_event(with_ctrl(Key::M)) });
	add_builtin(out_builtins, "ui_paste", { key_event(with_cmd(Key::V)), key_event(with_shift(Key::INSERT)) });
	add_builtin(out_builtins, "ui_undo", { key_event(with_cmd(Key::Z)) });
	add_builtin(out_builtins, "ui_redo", { key_event(with_shift(with_cmd(Key::Z))), key_event(with_cmd(Key::Y)) });
}

void add_text_editing_builtins(BuiltinMap &out_builtins) {
	add_builtin(out_builtins, "ui_text_completion_query", { key_event(with_ctrl(Key::SPACE)) });
	add_builtin(out_builtins, "ui_text_completion_accept", { key_event(Key::TAB), key_event(Key::ENTER), key_event(Key::KP_ENTER) });
	add_builtin(out_builtins, "ui_text_completion_replace", { key_event(with_shift(Key::TAB)), key_event(with_shift(Key::ENTER)), key_event(with_shift(Key::KP_ENTER)) });

	add_builtin(out_builtins, "ui_text_newline", { key_event(Key::ENTER), key_event(Key::KP_ENTER), key_event(with_shift(Key::ENTER)), key_event(with_shift(Key::KP_ENTER)) });
	add_builtin(out_builtins, "ui_text_newline_blank", { key_event(with_cmd(Key::ENTER)), key_event(with_cmd(Key::KP_ENTER)) });
	add_builtin(out_builtins, "ui_text_newline_above", { key_event(with_cmd(with_shift(Key::ENTER))), key_event(with_cmd(with_shift(Key::KP_ENTER))) });

	add_builtin(out_builtins, "ui_text_indent", { key_event(Key::TAB) });
	add_builtin(out_builtins, "ui_text_dedent", { key_event(with_shift(Key::TAB)) });

	add_builtin(out_builtins, "ui_text_backspace", { key_event(Key::BACKSPACE), key_event(with_shift(Key::BACKSPACE)) });
	add_builtin(out_builtins, "ui_text_backspace_word", { key_event(with_cmd(Key::BACKSPACE)) });
	add_builtin(out_builtins, "ui_text_backspace_word.macos", { key_event(with_alt(Key::BACKSPACE)) });
	add_builtin(out_builtins, "ui_text_backspace_all_to_left", {});
	add_builtin(out_builtins, "ui_text_backspace_all_to_left.macos", { key_event(with_cmd(Key::BACKSPACE)) });
	add_builtin(out_builtins, "ui_text_delete", { key_event(Key::KEY_DELETE) });
	add_builtin(out_builtins, "ui_text_delete_word", { key_event(with_cmd(Key::KEY_DELETE)) });
	add_builtin(out_builtins, "ui_text_delete_word.macos", { key_event(with_alt(Key::KEY_DELETE)) });
	add_builtin(out_builtins, "ui_text_delete_all_to_right", {});
	add_builtin(out_builtins, "ui_text_delete_all_to_right.macos", { key_event(with_cmd(Key::KEY_DELETE)) });
}

void add_text_caret_builtins(BuiltinMap &out_builtins) {
	add_builtin(out_builtins, "ui_text_caret_left", { key_event(Key::LEFT) });
	add_builtin(out_builtins, "ui_text_caret_word_left", { key_event(with_cmd(Key::LEFT)) });
	add_builtin(out_builtins, "ui_text_caret_word_left.macos", { key_event(with_alt(Key::LEFT)) });
	add_builtin(out_builtins, "ui_text_caret_right", { key_event(Key::RIGHT) });
	add_builtin(out_builtins, "ui_text_caret_word_right", { key_event(with_cmd(Key::RIGHT)) });
	add_builtin(out_builtins, "ui_text_caret_word_right.macos", { key_event(with_alt(Key::RIGHT)) });
	add_builtin(out_builtins, "ui_text_caret_up", { key_event(Key::UP) });
	add_builtin(out_builtins, "ui_text_caret_down", { key_event(Key::DOWN) });

	add_builtin(out_builtins, "ui_text_caret_line_start", { key_event(Key::HOME) });
	add_builtin(out_builtins, "ui_text_caret_line_start.macos", { key_event(with_ctrl(Key::A)), key_event(with_cmd(Key::LEFT)), key_event(Key::HOME) });
	add_builtin(out_builtins, "ui_text_caret_line_end", { key_event(Key::END) });
	add_builtin(out_builtins, "ui_text_caret_line_end.macos", { key_event(with_ctrl(Key::E)), key_event(with_cmd(Key::RIGHT)), key_event(Key::END) });
	add_builtin(out_builtins, "ui_text_caret_page_up", { key_event(Key::PAGEUP) });
	add_builtin(out_builtins, "ui_text_caret_page_down", { key_event(Key::PAGEDOWN) });

	add_builtin(out_builtins, "ui_text_caret_document_start", { key_event(with_cmd(Key::HOME)) });
	add_builtin(out_builtins, "ui_text_caret_document_start.macos", { key_event(with_cmd(Key::UP)), key_event(with_cmd(Key::HOME)) });
	add_builtin(out_builtins, "ui_text_caret_document_end", { key_event(with_cmd(Key::END)) });
	add_builtin(out_builtins, "ui_text_caret_document_end.macos", { key_event(with_cmd(Key::DOWN)), key_event(with_cmd(Key::END)) });

	add_builtin(out_builtins, "ui_text_caret_add_below", { key_event(with_cmd(with_shift(Key::DOWN))) });
	add_builtin(out_builtins, "ui_text_caret_add_below.macos", { key_event(with_cmd(with_shift(Key::L))) });
	add_builtin(out_builtins, "ui_text_caret_add_above", { key_event(with_cmd(with_shift(Key::UP))) });
	add_builtin(out_builtins, "ui_text_caret_add_above.macos", { key_event(with_cmd(with_shift(Key::O))) });

	add_builtin(out_builtins, "ui_text_scroll_up", { key_event(with_cmd(Key::UP)) });
	add_builtin(out_builtins, "ui_text_scroll_up.macos", { key_event(with_alt(with_cmd(Key::UP))) });
	add_builtin(out_builtins, "ui_text_scroll_down", { key_event(with_cmd(Key::DOWN)) });
	add_builtin(out_builtins, "ui_text_scroll_down.macos", { key_event(with_alt(with_cmd(Key::DOWN))) });
}

void add_text_selection_builtins(BuiltinMap &out_builtins) {
	add_builtin(out_builtins, "ui_text_select_all", { key_event(with_cmd(Key::A)) });
	add_builtin(out_builtins, "ui_text_select_word_under_caret", { key_event(with_alt(Key::G)) });
	add_builtin(out_builtins, "ui_text_select_word_under_caret.macos", { key_event(with_meta(with_ctrl(Key::G))) });
	add_builtin(out_builtins, "ui_text_add_selection_for_next_occurrence", { key_event(with_cmd(Key::D)) });
	add_builtin(out_builtins, "ui_text_skip_selection_for_next_occurrence", { key_event(with_alt(with_cmd(Key::D))) });
	add_builtin(out_builtins, "ui_text_clear_carets_and_selection", { key_event(Key::ESCAPE) });
	add_builtin(out_builtins, "ui_text_toggle_insert_mode", { key_event(Key::INSERT) });
	add_builtin(out_builtins, "ui_menu", { key_event(Key::MENU) });
	add_builtin(out_builtins, "ui_text_submit", { key_event(Key::ENTER), key_event(Key::KP_ENTER) });
	add_builtin(out_builtins, "ui_unicode_start", { key_event(with_shift(with_ctrl(Key::U))) });
}

void add_tool_window_builtins(BuiltinMap &out_builtins) {
	add_builtin(out_builtins, "ui_graph_duplicate", { key_event(with_cmd(Key::D)) });
	add_builtin(out_builtins, "ui_graph_delete", { key_event(Key::KEY_DELETE) });
	add_builtin(out_builtins, "ui_graph_delete.macos", { key_event(Key::BACKSPACE), key_event(Key::KEY_DELETE) });
	add_builtin(out_builtins, "ui_graph_follow_left", { key_event(with_cmd(Key::LEFT)) });
	add_builtin(out_builtins, "ui_graph_follow_left.macos", { key_event(with_alt(Key::LEFT)) });
	add_builtin(out_builtins, "ui_graph_follow_right", { key_event(with_cmd(Key::RIGHT)) });
	add_builtin(out_builtins, "ui_graph_follow_right.macos", { key_event(with_alt(Key::RIGHT)) });

	add_builtin(out_builtins, "ui_filedialog_delete", { key_event(Key::KEY_DELETE) });
	add_builtin(out_builtins, "ui_filedialog_up_one_level", { key_event(Key::BACKSPACE) });
	add_builtin(out_builtins, "ui_filedialog_refresh", { key_event(Key::F5) });
	add_builtin(out_builtins, "ui_filedialog_show_hidden", { key_event(Key::H) });
	add_builtin(out_builtins, "ui_filedialog_find", { key_event(with_cmd(Key::F)) });
	// Cmd or Ctrl + L matches the "focus the path bar" shortcut of most file managers and of Safari's address bar.
	add_builtin(out_builtins, "ui_filedialog_focus_path", { key_event(with_cmd(Key::L)) });
	// Finder opens "Go To" with Cmd + Shift + G. Plain Cmd + G is what is bound here.
	add_builtin(out_builtins, "ui_filedialog_focus_path.macos", { key_event(with_cmd(Key::G)), key_event(with_cmd(Key::L)) });

	add_builtin(out_builtins, "ui_swap_input_direction", { key_event(with_cmd(Key::QUOTELEFT)) });
	add_builtin(out_builtins, "ui_colorpicker_delete_preset", { pad_button_event(JoyButton::X), key_event(Key::KEY_DELETE) });
	add_builtin(out_builtins, "ui_toggle_fullscreen", { key_event(with_alt(Key::ENTER)) });
	add_builtin(out_builtins, "ui_toggle_fullscreen.macos", { key_event(with_meta(with_ctrl(Key::F))), key_event(with_alt(Key::ENTER)) });
}

struct BuiltinName {
	String action;
	String feature; // Empty for the plain binding.
};

BuiltinName split_builtin_name(const String &in_full_name) {
	BuiltinName name;
	name.action = in_full_name.get_slicec('.', 0);
	if (in_full_name.get_slice_count(".") > 1) {
		name.feature = in_full_name.get_slicec('.', 1);
	}
	return name;
}
} // namespace

const HashMap<String, List<Ref<InputEvent>>> &InputMap::get_builtins() {
	if (default_builtin_cache.size() > 0) {
		return default_builtin_cache;
	}

	// The order below is the order the editor lists the actions in, so related shortcuts stay together.
	add_navigation_builtins(default_builtin_cache);
	add_clipboard_builtins(default_builtin_cache);
	add_text_editing_builtins(default_builtin_cache);
	add_text_caret_builtins(default_builtin_cache);
	add_text_selection_builtins(default_builtin_cache);
	add_tool_window_builtins(default_builtin_cache);
	return default_builtin_cache;
}

const HashMap<String, List<Ref<InputEvent>>> &InputMap::get_builtins_with_feature_overrides_applied() {
	if (default_builtin_with_overrides_cache.size() > 0) {
		return default_builtin_with_overrides_cache;
	}

	const HashMap<String, List<Ref<InputEvent>>> &builtins = get_builtins();
	OS *os = OS::get_singleton();

	// An action with a variant for this platform drops its plain binding.
	HashSet<String> overridden_actions;
	for (const KeyValue<String, EventList> &entry : builtins) {
		const BuiltinName name = split_builtin_name(entry.key);
		if (!name.feature.is_empty() && os->has_feature(name.feature)) {
			overridden_actions.insert(name.action);
		}
	}

	for (const KeyValue<String, EventList> &entry : builtins) {
		const BuiltinName name = split_builtin_name(entry.key);
		const bool applies = name.feature.is_empty() ? !overridden_actions.has(name.action) : os->has_feature(name.feature);
		if (applies) {
			default_builtin_with_overrides_cache.insert(name.action, entry.value);
		}
	}

	return default_builtin_with_overrides_cache;
}

// The text a project file holds for each action, so a tool can read the defaults with the parser it has for the file.
String InputMap::get_builtin_actions_text() {
	const HashMap<String, List<Ref<InputEvent>>> &builtins = get_builtins_with_feature_overrides_applied();

	Vector<String> names;
	for (const KeyValue<String, EventList> &entry : builtins) {
		names.push_back(entry.key);
	}
	names.sort();

	String text;
	for (const String &name : names) {
		Array events;
		for (const Ref<InputEvent> &event : builtins[name]) {
			events.push_back(event);
		}

		Dictionary definition;
		definition["deadzone"] = Variant(DEFAULT_TOGGLE_DEADZONE);
		definition["events"] = events;

		String written;
		VariantWriter::write_to_string(definition, written);
		text += name + "=" + written + "\n";
	}
	return text;
}

void InputMap::load_default() {
	for (const KeyValue<String, EventList> &entry : get_builtins_with_feature_overrides_applied()) {
		add_action(entry.key);

		for (const Ref<InputEvent> &event : entry.value) {
			// The editor only needs keyboard shortcuts.
			if (Ref<InputEventKey>(event).is_valid()) {
				action_add_event(entry.key, event);
			}
		}
	}
}

InputMap::InputMap() {
	RETURN_IF_MSG(singleton, "Singleton in InputMap already exists.");
	singleton = this;
}

InputMap::~InputMap() {
	singleton = nullptr;
}
