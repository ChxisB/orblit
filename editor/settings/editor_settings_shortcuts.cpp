/**************************************************************************/
/*  editor_settings_shortcuts.cpp                                         */

#include "core/input/input_map.h"
#include "core/os/keyboard.h"
#include "core/os/os.h"
#include "editor/settings/editor_settings.h"
#include "editor/settings/editor_settings_rules.h"

namespace {

Ref<Shortcut> make_builtin_shortcut(const String &in_path, const List<Ref<InputEvent>> &in_events) {
	Ref<Shortcut> shortcut;
	shortcut.instantiate();
	shortcut->set_events_list(&in_events);
	shortcut->set_name(InputMap::get_singleton()->get_builtin_display_name(in_path));
	return shortcut;
}

// The part of the path after the group, for example "Open" in "editor/Open".
String get_default_shortcut_name(const String &in_path) {
	const String name = in_path.get_slicec('/', 1);
	return name.is_empty() ? in_path : name;
}

} //namespace

void EditorSettings::_set_shortcut_definitions(const Variant &in_value) {
	const Array definitions = in_value;
	for (int i = 0; i < definitions.size(); i++) {
		const Dictionary definition = definitions[i];
		Ref<Shortcut> shortcut;
		shortcut.instantiate();
		shortcut->set_events(definition["shortcuts"]);
		_add_shortcut_default(definition["name"], shortcut);
	}
}

void EditorSettings::_set_action_overrides(const Variant &in_value) {
	const Array overrides = in_value;
	InputMap *input_map = InputMap::get_singleton();
	for (int i = 0; i < overrides.size(); i++) {
		const Dictionary entry = overrides[i];
		const String action = entry["name"];
		const Array events = entry["events"];

		input_map->action_erase_events(action);
		builtin_action_overrides[action].clear();
		for (int e = 0; e < events.size(); e++) {
			input_map->action_add_event(action, events[e]);
			builtin_action_overrides[action].push_back(events[e]);
		}
	}
}

Array EditorSettings::_get_shortcut_definitions() const {
	Array definitions;
	const HashMap<String, List<Ref<InputEvent>>> &builtins = InputMap::get_singleton()->get_builtins();
	for (const KeyValue<String, Ref<Shortcut>> &entry : shortcuts) {
		// Shortcuts made from built-in actions are stored through the action overrides.
		if (builtins.has(entry.key) || !EditorSettingsRules::should_save_shortcut(entry.value)) {
			continue;
		}
		Dictionary definition;
		definition["name"] = entry.key;
		definition["shortcuts"] = entry.value->get_events();
		definitions.push_back(definition);
	}
	return definitions;
}

Array EditorSettings::_get_action_overrides() const {
	Array overrides;
	for (const KeyValue<String, List<Ref<InputEvent>>> &entry : builtin_action_overrides) {
		const List<Ref<InputEvent>> *defaults = InputMap::get_singleton()->get_builtins().getptr(entry.key);
		Array key_events;
		if (!defaults || !EditorSettingsRules::get_override_key_events(entry.value, *defaults, key_events)) {
			continue;
		}
		Dictionary override_entry;
		override_entry["name"] = entry.key;
		override_entry["events"] = key_events;
		overrides.push_back(override_entry);
	}
	return overrides;
}

void EditorSettings::init_shortcuts() {
	ED_SHORTCUT("editor/open_search", TTRC("Focus Search/Filter Bar"), KeyModifierMask::CMD_OR_CTRL | Key::F);
}

void EditorSettings::_add_shortcut_default(const String &in_path, const Ref<Shortcut> &in_shortcut) {
	shortcuts[in_path] = in_shortcut;
}

void EditorSettings::add_shortcut(const String &in_path, const Ref<Shortcut> &in_shortcut) {
	RETURN_IF_MSG(in_shortcut.is_null(), "Cannot add a null shortcut for path: " + in_path);

	Array use_events = in_shortcut->get_events();
	if (shortcuts.has(in_path)) {
		const Ref<Shortcut> existing = shortcuts.get(in_path);
		if (!existing->has_meta("original")) {
			// The settings file had this shortcut before the plugin that owns it loaded.
			// Its events win, and the new shortcut object still replaces the old one.
			use_events = existing->get_events();
		} else if (!Shortcut::is_event_array_equal(existing->get_events(), existing->get_meta("original"))) {
			// The user customized it. A default must not overwrite that.
			return;
		}
	}

	in_shortcut->set_meta("original", in_shortcut->get_events());
	in_shortcut->set_events(use_events);
	if (in_shortcut->get_name().is_empty()) {
		in_shortcut->set_name(get_default_shortcut_name(in_path));
	}
	shortcuts[in_path] = in_shortcut;
}

void EditorSettings::remove_shortcut(const String &in_path) {
	shortcuts.erase(in_path);
}

bool EditorSettings::is_shortcut(const String &in_path, const Ref<InputEvent> &in_event) const {
	HashMap<String, Ref<Shortcut>>::ConstIterator E = shortcuts.find(in_path);
	RETURN_VALUE_IF_MSG(!E, false, "Unknown Shortcut: " + in_path + ".");

	return E->value->matches_event(in_event);
}

bool EditorSettings::has_shortcut(const String &in_path) const {
	return get_shortcut(in_path).is_valid();
}

Ref<Shortcut> EditorSettings::get_shortcut(const String &in_path) const {
	HashMap<String, Ref<Shortcut>>::ConstIterator found = shortcuts.find(in_path);
	if (found) {
		return found->value;
	}

	// No shortcut has this name, so look at the built-in actions. A shortcut holds one event,
	// and the first event of the action is the one it takes.
	Ref<Shortcut> shortcut;
	HashMap<String, List<Ref<InputEvent>>>::ConstIterator override_found = builtin_action_overrides.find(in_path);
	if (override_found) {
		shortcut = make_builtin_shortcut(in_path, override_found->value);
	} else {
		HashMap<String, List<Ref<InputEvent>>>::ConstIterator default_found = InputMap::get_singleton()->get_builtins_with_feature_overrides_applied().find(in_path);
		if (default_found) {
			shortcut = make_builtin_shortcut(in_path, default_found->value);
		}
	}

	if (shortcut.is_valid()) {
		shortcuts[in_path] = shortcut;
	}
	return shortcut;
}

Vector<String> EditorSettings::_get_shortcut_list() {
	List<String> shortcut_list;
	get_shortcut_list(&shortcut_list);
	Vector<String> paths;
	for (const String &path : shortcut_list) {
		paths.push_back(path);
	}
	return paths;
}

void EditorSettings::get_shortcut_list(List<String> *out_shortcuts) {
	for (const KeyValue<String, Ref<Shortcut>> &entry : shortcuts) {
		out_shortcuts->push_back(entry.key);
	}
}

void EditorSettings::set_builtin_action_override(const String &in_name_arg, const TypedArray<InputEvent> &in_events) {
	InputMap *input_map = InputMap::get_singleton();

	// The whole list is replaced because events may be reordered, added, removed or edited.
	List<Ref<InputEvent>> event_list;
	input_map->action_erase_events(in_name_arg);
	for (int i = 0; i < in_events.size(); i++) {
		event_list.push_back(in_events[i]);
		input_map->action_add_event(in_name_arg, in_events[i]);
	}

	// An override that equals the built-in list does not need to be remembered.
	HashMap<String, List<Ref<InputEvent>>>::ConstIterator builtin = input_map->get_builtins_with_feature_overrides_applied().find(in_name_arg);
	const bool same_as_builtin = EditorSettingsRules::is_same_as_builtin(in_events, builtin ? &builtin->value : nullptr);
	if (same_as_builtin && builtin_action_overrides.has(in_name_arg)) {
		builtin_action_overrides.erase(in_name_arg);
	} else {
		builtin_action_overrides[in_name_arg] = event_list;
	}

	// A shortcut that the editor already uses follows the first event of the new list.
	if (shortcuts.has(in_name_arg)) {
		shortcuts[in_name_arg]->set_events_list(&event_list);
	}
}

const Array EditorSettings::get_builtin_action_overrides(const String &in_name_arg) const {
	HashMap<String, List<Ref<InputEvent>>>::ConstIterator found = builtin_action_overrides.find(in_name_arg);
	Array events;
	if (found) {
		for (const Ref<InputEvent> &event : found->value) {
			events.push_back(event);
		}
	}
	return events;
}

Ref<Shortcut> ED_GET_SHORTCUT(const String &in_path) {
	RETURN_VALUE_IF_NULL_MSG(EditorSettings::get_singleton(), nullptr, "EditorSettings not instantiated yet.");

	Ref<Shortcut> sc = EditorSettings::get_singleton()->get_shortcut(in_path);

	RETURN_VALUE_IF_MSG(sc.is_null(), sc, "Used ED_GET_SHORTCUT with invalid shortcut: " + in_path);

	return sc;
}

void ED_SHORTCUT_OVERRIDE(const String &in_path, const String &in_feature, Key in_keycode, bool in_physical) {
	if (!EditorSettings::get_singleton()) {
		return;
	}

	Ref<Shortcut> sc = EditorSettings::get_singleton()->get_shortcut(in_path);
	RETURN_IF_MSG(sc.is_null(), "Used ED_SHORTCUT_OVERRIDE with invalid shortcut: " + in_path);

	PackedInt32Array keycodes;
	keycodes.push_back((int32_t)in_keycode);

	ED_SHORTCUT_OVERRIDE_ARRAY(in_path, in_feature, keycodes, in_physical);
}

void ED_SHORTCUT_OVERRIDE_ARRAY(const String &in_path, const String &in_feature, const PackedInt32Array &in_keycodes, bool in_physical) {
	if (!EditorSettings::get_singleton()) {
		return;
	}

	Ref<Shortcut> sc = EditorSettings::get_singleton()->get_shortcut(in_path);
	RETURN_IF_MSG(sc.is_null(), "Used ED_SHORTCUT_OVERRIDE_ARRAY with invalid shortcut: " + in_path);

	// The override only applies where the OS has the feature. A web build on a Mac counts as macOS.
	OS *os = OS::get_singleton();
	const bool web_on_mac = in_feature == "macos" && (os->has_feature("web_macos") || os->has_feature("web_ios"));
	if (!os->has_feature(in_feature) && !web_on_mac) {
		return;
	}

	const Array events = EditorSettingsRules::make_key_events(in_keycodes, in_physical);

	// A shortcut the user customized keeps its events. Only the default behind it changes.
	if (Shortcut::is_event_array_equal(sc->get_events(), sc->get_meta("original"))) {
		sc->set_events(events);
	}

	sc->set_meta("original", events.duplicate(true));
}

Ref<Shortcut> ED_SHORTCUT(const String &in_path, const String &in_name_arg, Key in_keycode, bool in_physical) {
	PackedInt32Array keycodes;
	keycodes.push_back((int32_t)in_keycode);
	return ED_SHORTCUT_ARRAY(in_path, in_name_arg, keycodes, in_physical);
}

Ref<Shortcut> ED_SHORTCUT_ARRAY(const String &in_path, const String &in_name_arg, const PackedInt32Array &in_keycodes, bool in_physical) {
	const Array events = EditorSettingsRules::make_key_events(in_keycodes, in_physical);

	EditorSettings *settings = EditorSettings::get_singleton();
	Ref<Shortcut> shortcut = settings ? settings->get_shortcut(in_path) : Ref<Shortcut>();
	if (shortcut.is_valid()) {
		// Shortcuts loaded from disk have no name, so the code supplies it.
		shortcut->set_name(in_name_arg);
		shortcut->set_meta("original", events.duplicate(true));
		return shortcut;
	}

	shortcut.instantiate();
	shortcut->set_name(in_name_arg);
	shortcut->set_events(events);
	shortcut->set_meta("original", events.duplicate(true));
	if (settings) {
		settings->_add_shortcut_default(in_path, shortcut);
	}
	return shortcut;
}
