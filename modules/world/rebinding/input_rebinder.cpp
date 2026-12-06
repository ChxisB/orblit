/**************************************************************************/
/*  input_rebinder.cpp                                                    */

#include "input_rebinder.h"

#include "binding_codec.h"

#include "core/input/input_map.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/object/class_registry.h"
#include "scene/stage/viewport.h"

namespace {

constexpr uint64_t MAX_FILE_BYTES = 1024 * 1024;

// A copy, because erasing from the map while walking its list would skip events.
LocalVector<Ref<InputEvent>> _events_of(const StringName &p_action) {
	LocalVector<Ref<InputEvent>> events;
	const List<Ref<InputEvent>> *list = InputMap::get_singleton()->action_get_events(p_action);
	if (list) {
		for (const Ref<InputEvent> &event : *list) {
			events.push_back(event);
		}
	}
	return events;
}

bool _is_escape_press(const Ref<InputEvent> &p_event) {
	const Ref<InputEventKey> key = p_event;
	return key.is_valid() && key->is_pressed() && !key->is_echo() &&
			(key->get_keycode() == Key::ESCAPE || key->get_physical_keycode() == Key::ESCAPE);
}

// A saved list is all or nothing, so one bad entry cannot leave an action half bound.
bool _decode_events(const Variant &p_saved, int p_max, LocalVector<Ref<InputEvent>> &r_events) {
	if (p_saved.get_type() != Variant::ARRAY) {
		return false;
	}
	const Array list = p_saved;
	if (list.size() > p_max) {
		return false;
	}
	for (int i = 0; i < list.size(); i++) {
		if (list[i].get_type() != Variant::DICTIONARY) {
			return false;
		}
		const Dictionary entry = list[i];
		const Ref<InputEvent> event = decode_binding(entry);
		if (event.is_null()) {
			return false;
		}
		r_events.push_back(event);
	}
	return true;
}

} // namespace

bool InputRebinder::_is_listed(const StringName &p_action) const {
	return actions.has(String(p_action)) && InputMap::get_singleton()->has_action(p_action);
}

InputRebinder::BindingGroup InputRebinder::_group_of(const Ref<InputEvent> &p_event) {
	const bool gamepad = Object::cast_to<InputEventJoypadButton>(p_event.ptr()) != nullptr ||
			Object::cast_to<InputEventJoypadMotion>(p_event.ptr()) != nullptr;
	return gamepad ? GROUP_GAMEPAD : GROUP_KEYBOARD;
}

String InputRebinder::_event_text(const Ref<InputEvent> &p_event) {
	const Ref<InputEventKey> key = p_event;
	if (key.is_null()) {
		return p_event->as_text();
	}
	// as_text() would add "(Physical)" to a key the menu already shows by its label.
	return key->get_physical_keycode() != Key::NONE ? key->as_text_physical_keycode() : key->as_text_keycode();
}

LocalVector<Ref<InputEvent>> InputRebinder::_bindable_events(const StringName &p_action) const {
	LocalVector<Ref<InputEvent>> events;
	for (const Ref<InputEvent> &event : _events_of(p_action)) {
		if (is_bindable(event)) {
			events.push_back(event);
		}
	}
	return events;
}

LocalVector<Ref<InputEvent>> InputRebinder::_matching_events(const StringName &p_action, const Ref<InputEvent> &p_binding) const {
	LocalVector<Ref<InputEvent>> events;
	for (const Ref<InputEvent> &event : _events_of(p_action)) {
		// Exact, so a stick pushed left does not match the same stick pushed right, and S does not match Ctrl+S.
		// shortcut: a stored key that sets keycode and not physical_keycode is not seen as the same key, compare both if a project stores such keys.
		if (event->is_match(p_binding, true)) {
			events.push_back(event);
		}
	}
	return events;
}

LocalVector<StringName> InputRebinder::_find_holders(const StringName &p_action, const Ref<InputEvent> &p_binding) const {
	LocalVector<StringName> holders;
	for (const String &other : actions) {
		const StringName name = other;
		if (name != p_action && InputMap::get_singleton()->has_action(name) && !_matching_events(name, p_binding).is_empty()) {
			holders.push_back(name);
		}
	}
	return holders;
}

void InputRebinder::_remember(const StringName &p_action) {
	if (!originals.has(p_action)) {
		originals.insert(p_action, _events_of(p_action));
	}
}

void InputRebinder::_erase_events(const StringName &p_action, BindingGroup p_group) {
	for (const Ref<InputEvent> &event : _bindable_events(p_action)) {
		if (_group_of(event) == p_group) {
			InputMap::get_singleton()->action_erase_event(p_action, event);
		}
	}
}

void InputRebinder::_assign(const StringName &p_action, const Ref<InputEvent> &p_binding) {
	InputMap *map = InputMap::get_singleton();
	const LocalVector<StringName> holders = _find_holders(p_action, p_binding);
	if (!holders.is_empty() && on_conflict == CONFLICT_REFUSE) {
		emit_signal(SNAME("binding_refused"), p_action, holders[0]);
		return;
	}
	if (on_conflict == CONFLICT_STEAL) {
		for (const StringName &holder : holders) {
			_remember(holder);
			for (const Ref<InputEvent> &event : _matching_events(holder, p_binding)) {
				map->action_erase_event(holder, event);
			}
			emit_signal(SNAME("binding_changed"), holder);
		}
	}
	_remember(p_action);
	_erase_events(p_action, _group_of(p_binding));
	map->action_add_event(p_action, p_binding);
	emit_signal(SNAME("binding_changed"), p_action);
}

void InputRebinder::begin_listening(const StringName &p_action) {
	ERR_FAIL_COND_MSG(!_is_listed(p_action), vformat("'%s' is not in the actions of this InputRebinder or not in the InputMap.", p_action));
	cancel_listening();
	listening = p_action;
	set_input_enabled(true);
	emit_signal(SNAME("listening_started"), p_action);
}

void InputRebinder::cancel_listening() {
	if (!is_listening()) {
		return;
	}
	const StringName action = listening;
	listening = StringName();
	set_input_enabled(false);
	emit_signal(SNAME("listening_stopped"), action);
}

void InputRebinder::input(const Ref<InputEvent> &p_event) {
	if (!is_listening() || !is_bindable(p_event)) {
		return;
	}
	// Releases, repeats and small stick moves are eaten too, so the game never sees half of a bind.
	get_viewport()->set_input_as_handled();
	if (_is_escape_press(p_event)) {
		cancel_listening();
		return;
	}
	const Ref<InputEvent> binding = make_binding(p_event, axis_threshold);
	if (binding.is_null()) {
		return;
	}
	// Listening ends first, so a handler of binding_changed can start the next bind.
	const StringName action = listening;
	cancel_listening();
	_assign(action, binding);
}

String InputRebinder::get_binding_text(const StringName &p_action, BindingGroup p_group) const {
	for (const Ref<InputEvent> &event : _bindable_events(p_action)) {
		if (_group_of(event) == p_group) {
			return _event_text(event);
		}
	}
	return String();
}

void InputRebinder::reset_action(const StringName &p_action) {
	const LocalVector<Ref<InputEvent>> *saved = originals.getptr(p_action);
	InputMap *map = InputMap::get_singleton();
	if (!saved || !map->has_action(p_action)) {
		return;
	}
	map->action_erase_events(p_action);
	for (const Ref<InputEvent> &event : *saved) {
		map->action_add_event(p_action, event);
	}
	originals.erase(p_action);
	emit_signal(SNAME("binding_changed"), p_action);
}

void InputRebinder::reset_all() {
	// A handler of binding_changed may touch originals, so walk a copy of the names.
	LocalVector<StringName> changed;
	for (const KeyValue<StringName, LocalVector<Ref<InputEvent>>> &kv : originals) {
		changed.push_back(kv.key);
	}
	for (const StringName &action : changed) {
		reset_action(action);
	}
}

Dictionary InputRebinder::get_bindings() const {
	Dictionary saved;
	for (const KeyValue<StringName, LocalVector<Ref<InputEvent>>> &kv : originals) {
		Array list;
		for (const Ref<InputEvent> &event : _bindable_events(kv.key)) {
			list.push_back(encode_binding(event));
		}
		saved[String(kv.key)] = list;
	}
	Dictionary document;
	document["version"] = FILE_VERSION;
	document["actions"] = saved;
	return document;
}

void InputRebinder::_load_action(const Variant &p_key, const Variant &p_saved) {
	const bool named = p_key.get_type() == Variant::STRING || p_key.get_type() == Variant::STRING_NAME;
	const StringName action = named ? StringName(String(p_key)) : StringName();
	LocalVector<Ref<InputEvent>> events;
	if (!_is_listed(action) || !_decode_events(p_saved, MAX_BINDINGS_PER_ACTION, events)) {
		WARN_PRINT(vformat("Skipped the saved bindings of '%s'. The action is unknown, not listed or the entry is bad.", String(p_key)));
		return;
	}
	_remember(action);
	_erase_events(action, GROUP_KEYBOARD);
	_erase_events(action, GROUP_GAMEPAD);
	for (const Ref<InputEvent> &event : events) {
		InputMap::get_singleton()->action_add_event(action, event);
	}
	emit_signal(SNAME("binding_changed"), action);
}

void InputRebinder::set_bindings(const Dictionary &p_data) {
	const int version = p_data.get("version", -1);
	ERR_FAIL_COND_MSG(version != FILE_VERSION, "These bindings were not written by get_bindings of this version.");
	const Variant section = p_data.get("actions", Variant());
	ERR_FAIL_COND_MSG(section.get_type() != Variant::DICTIONARY, "The bindings have no 'actions' dictionary.");
	const Dictionary saved = section;
	for (const Variant &key : saved.keys()) {
		_load_action(key, saved[key]);
	}
}

Error InputRebinder::save_file(const String &p_path) const {
	Error err = OK;
	const Ref<FileAccess> file = FileAccess::open(p_path, FileAccess::WRITE, &err);
	if (file.is_null()) {
		return err;
	}
	file->store_string(JSON::stringify(get_bindings(), "\t"));
	return file->get_error();
}

Error InputRebinder::load_file(const String &p_path) {
	Error err = OK;
	const Ref<FileAccess> file = FileAccess::open(p_path, FileAccess::READ, &err);
	if (file.is_null()) {
		return err;
	}
	if (file->get_length() > MAX_FILE_BYTES) {
		return ERR_FILE_CORRUPT;
	}
	Ref<JSON> json;
	json.instantiate();
	if (json->parse(file->get_as_text()) != OK || json->get_data().get_type() != Variant::DICTIONARY) {
		return ERR_PARSE_ERROR;
	}
	set_bindings(json->get_data());
	return OK;
}

void InputRebinder::_notification(int p_what) {
	if (p_what == NOTIFICATION_EXIT_STAGE) {
		cancel_listening();
	}
}

PackedStringArray InputRebinder::get_configuration_warnings() const {
	PackedStringArray warnings = Entity::get_configuration_warnings();
	if (actions.is_empty()) {
		warnings.push_back(RTR("Add the actions the player may rebind to actions."));
	}
	return warnings;
}

void InputRebinder::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_actions", "actions"), &InputRebinder::set_actions);
	ClassRegistry::bind_method(D_METHOD("get_actions"), &InputRebinder::get_actions);
	ClassRegistry::bind_method(D_METHOD("set_on_conflict", "rule"), &InputRebinder::set_on_conflict);
	ClassRegistry::bind_method(D_METHOD("get_on_conflict"), &InputRebinder::get_on_conflict);
	ClassRegistry::bind_method(D_METHOD("set_axis_threshold", "threshold"), &InputRebinder::set_axis_threshold);
	ClassRegistry::bind_method(D_METHOD("get_axis_threshold"), &InputRebinder::get_axis_threshold);
	ClassRegistry::bind_method(D_METHOD("begin_listening", "action"), &InputRebinder::begin_listening);
	ClassRegistry::bind_method(D_METHOD("cancel_listening"), &InputRebinder::cancel_listening);
	ClassRegistry::bind_method(D_METHOD("is_listening"), &InputRebinder::is_listening);
	ClassRegistry::bind_method(D_METHOD("get_listening_action"), &InputRebinder::get_listening_action);
	ClassRegistry::bind_method(D_METHOD("get_binding_text", "action", "group"), &InputRebinder::get_binding_text);
	ClassRegistry::bind_method(D_METHOD("reset_action", "action"), &InputRebinder::reset_action);
	ClassRegistry::bind_method(D_METHOD("reset_all"), &InputRebinder::reset_all);
	ClassRegistry::bind_method(D_METHOD("get_bindings"), &InputRebinder::get_bindings);
	ClassRegistry::bind_method(D_METHOD("set_bindings", "data"), &InputRebinder::set_bindings);
	ClassRegistry::bind_method(D_METHOD("save_file", "path"), &InputRebinder::save_file);
	ClassRegistry::bind_method(D_METHOD("load_file", "path"), &InputRebinder::load_file);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "actions"), "set_actions", "get_actions");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "on_conflict", PROPERTY_HINT_ENUM, "Allow,Steal,Refuse"), "set_on_conflict", "get_on_conflict");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "axis_threshold", PROPERTY_HINT_RANGE, "0.1,1,0.05"), "set_axis_threshold", "get_axis_threshold");

	ADD_SIGNAL(MethodInfo("listening_started", PropertyInfo(Variant::STRING_NAME, "action")));
	ADD_SIGNAL(MethodInfo("listening_stopped", PropertyInfo(Variant::STRING_NAME, "action")));
	ADD_SIGNAL(MethodInfo("binding_changed", PropertyInfo(Variant::STRING_NAME, "action")));
	ADD_SIGNAL(MethodInfo("binding_refused", PropertyInfo(Variant::STRING_NAME, "action"), PropertyInfo(Variant::STRING_NAME, "held_by")));

	BIND_ENUM_CONSTANT(CONFLICT_ALLOW);
	BIND_ENUM_CONSTANT(CONFLICT_STEAL);
	BIND_ENUM_CONSTANT(CONFLICT_REFUSE);
	BIND_ENUM_CONSTANT(GROUP_KEYBOARD);
	BIND_ENUM_CONSTANT(GROUP_GAMEPAD);
}
