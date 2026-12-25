/**************************************************************************/
/*  ai_project_tools.cpp                                                  */

#include "ai_project_tools.h"

#include "core/config/project_settings.h"
#include "core/input/input_event.h"
#include "core/input/input_map.h"
#include "core/io/json.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "editor/ai/ai_catalogue.h"
#include "editor/ai/ai_property_json.h"

namespace {

constexpr int LIST_LIMIT = 200;
constexpr int MOUSE_BUTTONS = int(MouseButton::MB_XBUTTON2) + 1;
const char *INPUT_PREFIX = "input/";
// The engine's own actions, which the editor and the built-in controls use.
const char *ENGINE_ACTION_PREFIX = "ui_";
const char *EVENT_HELP = "An event is {\"key\": \"Space\"}, {\"mouse_button\": 1}, {\"joy_button\": 0} or {\"joy_axis\": 0, \"value\": -1}.";

// A key is kept in the per-user settings and never in project.orblit. A setting with the name of one is left out of
// every answer, so a key that someone wrote into the project by hand cannot leave through a reply.
const char *SECRET_PREFIX = "ai/key_";

struct Setting {
	PropertyInfo info;
	bool basic = false;
	bool needs_restart = false;
};

bool _is_visible(const PropertyInfo &in_info) {
	return (in_info.usage & PROPERTY_USAGE_EDITOR) && in_info.type != Variant::NIL && !in_info.name.begins_with(SECRET_PREFIX);
}

Vector<Setting> _get_settings() {
	List<PropertyInfo> list;
	ProjectSettings::get_singleton()->get_property_list(&list);
	Vector<Setting> settings;
	for (const PropertyInfo &info : list) {
		if (_is_visible(info)) {
			Setting setting;
			setting.info = info;
			setting.basic = info.usage & PROPERTY_USAGE_EDITOR_BASIC_SETTING;
			setting.needs_restart = info.usage & PROPERTY_USAGE_RESTART_IF_CHANGED;
			settings.push_back(setting);
		}
	}
	return settings;
}

bool _find_setting(const String &in_name_arg, Setting &out_setting) {
	for (const Setting &setting : _get_settings()) {
		if (setting.info.name == in_name_arg) {
			out_setting = setting;
			return true;
		}
	}
	return false;
}

AiResult _get_missing(const String &in_name_arg) {
	return AiResult::fail("not_found", vformat("There is no setting %s. project_settings with the action list and a filter finds names.", in_name_arg));
}

Dictionary _describe(const Setting &in_setting) {
	ProjectSettings *settings = ProjectSettings::get_singleton();
	const String name = in_setting.info.name;
	Dictionary shape;
	shape["name"] = name;
	shape["type"] = Variant::get_type_name(in_setting.info.type);
	shape["value"] = AiPropertyJson::to_json(settings->get(name));
	if (settings->property_can_revert(name)) {
		shape["default"] = AiPropertyJson::to_json(settings->property_get_revert(name));
	}
	shape["basic"] = in_setting.basic;
	shape["needs_restart"] = in_setting.needs_restart;
	return shape;
}

// A model told a value is text sends 1280 as "1280". A number or a flag is read back out of the text.
Variant _read_typed(Variant::Type in_type_arg, const Variant &in_given) {
	const bool plain = in_type_arg == Variant::BOOL || in_type_arg == Variant::INT || in_type_arg == Variant::FLOAT;
	if (plain && in_given.get_type() == Variant::STRING) {
		const Variant parsed = JSON::parse_string(in_given);
		if (parsed.get_type() == Variant::BOOL || parsed.get_type() == Variant::INT || parsed.get_type() == Variant::FLOAT) {
			return parsed;
		}
	}
	return in_given;
}

// A whole number from 0 up to the limit, else -1.
int _get_index(const Variant &in_value, int in_limit) {
	if (in_value.get_type() != Variant::INT && in_value.get_type() != Variant::FLOAT) {
		return -1;
	}
	const double number = in_value;
	return number >= 0 && number < in_limit && number == Math::floor(number) ? int(number) : -1;
}

Ref<InputEvent> _make_key(const Variant &in_name) {
	const Key code = in_name.get_type() == Variant::STRING ? find_keycode(in_name) : Key::NONE;
	// A physical key stays in its place on every keyboard layout.
	return code == Key::NONE ? Ref<InputEventKey>() : InputEventKey::create_reference(code, true);
}

Ref<InputEvent> _make_mouse_button(const Variant &in_index) {
	const int index = _get_index(in_index, MOUSE_BUTTONS);
	if (index < 1) {
		return Ref<InputEvent>();
	}
	Ref<InputEventMouseButton> event;
	event.instantiate();
	event->set_button_index(MouseButton(index));
	return event;
}

Ref<InputEvent> _make_joy_button(const Variant &in_index) {
	const int index = _get_index(in_index, int(JoyButton::MAX));
	return index < 0 ? Ref<InputEventJoypadButton>() : InputEventJoypadButton::create_reference(JoyButton(index));
}

Ref<InputEvent> _make_joy_axis(const Variant &in_axis, const Variant &in_value) {
	const int axis = _get_index(in_axis, int(JoyAxis::MAX));
	const bool direction = (in_value.get_type() == Variant::INT || in_value.get_type() == Variant::FLOAT) && Math::abs(double(in_value)) == 1.0;
	return axis < 0 || !direction ? Ref<InputEventJoypadMotion>() : InputEventJoypadMotion::create_reference(JoyAxis(axis), in_value);
}

// Null when the JSON is not one of the four kinds of event.
Ref<InputEvent> _make_event(const Variant &in_json) {
	const Dictionary spec = in_json.get_type() == Variant::DICTIONARY ? Dictionary(in_json) : Dictionary();
	Ref<InputEvent> event;
	if (spec.has("key")) {
		event = _make_key(spec["key"]);
	} else if (spec.has("mouse_button")) {
		event = _make_mouse_button(spec["mouse_button"]);
	} else if (spec.has("joy_button")) {
		event = _make_joy_button(spec["joy_button"]);
	} else if (spec.has("joy_axis")) {
		event = _make_joy_axis(spec["joy_axis"], spec.get("value", Variant()));
	}
	if (event.is_valid()) {
		event->set_device(InputMap::ALL_DEVICES);
	}
	return event;
}

Dictionary _describe_event(const Ref<InputEvent> &in_event) {
	Dictionary shape;
	if (const InputEventKey *key = Object::cast_to<InputEventKey>(*in_event)) {
		const Key code = key->get_physical_keycode() != Key::NONE ? key->get_physical_keycode_with_modifiers() : key->get_keycode_with_modifiers();
		shape["key"] = keycode_get_string(code);
	} else if (const InputEventMouseButton *mouse = Object::cast_to<InputEventMouseButton>(*in_event)) {
		shape["mouse_button"] = int(mouse->get_button_index());
	} else if (const InputEventJoypadButton *button = Object::cast_to<InputEventJoypadButton>(*in_event)) {
		shape["joy_button"] = int(button->get_button_index());
	} else if (const InputEventJoypadMotion *motion = Object::cast_to<InputEventJoypadMotion>(*in_event)) {
		shape["joy_axis"] = int(motion->get_axis());
		shape["value"] = motion->get_axis_value();
	} else if (in_event.is_valid()) {
		shape["class"] = in_event->get_class();
	}
	return shape;
}

Array _list_actions(bool in_all) {
	List<PropertyInfo> list;
	ProjectSettings::get_singleton()->get_property_list(&list);
	Array actions;
	for (const PropertyInfo &info : list) {
		const String name = info.name.trim_prefix(INPUT_PREFIX);
		if (!info.name.begins_with(INPUT_PREFIX) || (!in_all && name.begins_with(ENGINE_ACTION_PREFIX))) {
			continue;
		}
		const Dictionary stored = ProjectSettings::get_singleton()->get_setting(info.name);
		Array events;
		for (const Variant &event : Array(stored.get("events", Array()))) {
			events.push_back(_describe_event(event));
		}
		Dictionary action;
		action["name"] = name;
		action["deadzone"] = stored.get("deadzone", InputMap::DEFAULT_DEADZONE);
		action["events"] = events;
		actions.push_back(action);
	}
	return actions;
}

bool _is_action_name(const String &in_name) {
	return !in_name.is_empty() && in_name == in_name.validate_node_name() && !in_name.contains("=") && !in_name.contains("\\");
}

Array _to_array(const Vector<String> &in_items) {
	Array array;
	for (const String &item : in_items) {
		array.push_back(item);
	}
	return array;
}

} // namespace

AiResult AiProjectTools::_info(const AiArgs &) const {
	ProjectSettings *settings = ProjectSettings::get_singleton();
	Dictionary info;
	info["name"] = String(settings->get_setting("application/config/name", ""));
	const String open_scene = hooks.get_open_scene();
	if (!open_scene.is_empty()) {
		info["open_scene"] = open_scene;
	}
	const String main_scene = settings->get_setting("application/run/main_scene", "");
	if (!main_scene.is_empty()) {
		info["main_scene"] = main_scene;
	}
	info["scenes"] = _to_array(hooks.find_files("oscn"));
	info["graph_scripts"] = _to_array(hooks.find_files("ograph"));
	Array autoloads;
	for (const KeyValue<StringName, ProjectSettings::AutoloadInfo> &autoload : settings->get_autoload_list()) {
		Dictionary entry;
		entry["name"] = String(autoload.key);
		entry["path"] = autoload.value.path;
		autoloads.push_back(entry);
	}
	info["autoloads"] = autoloads;
	info["engine_version"] = hooks.get_engine_version();
	return AiResult::ok(info);
}

AiResult AiProjectTools::_list(const AiArgs &in_args) const {
	const bool has_filter = in_args.has("filter");
	const String filter = in_args.get_text("filter");
	const bool all = in_args.get_flag("all", false);
	Array found;
	int total = 0;
	for (const Setting &setting : _get_settings()) {
		const bool listed = has_filter ? setting.info.name.findn(filter) != -1 : (all || setting.basic);
		if (!listed) {
			continue;
		}
		total++;
		if (found.size() < LIST_LIMIT) {
			found.push_back(_describe(setting));
		}
	}
	Dictionary answer;
	answer["total"] = total;
	answer["settings"] = found;
	return AiResult::ok(answer);
}

AiResult AiProjectTools::_set(const AiArgs &in_args) const {
	const String name = in_args.get_text("name");
	Setting setting;
	if (!_find_setting(name, setting)) {
		return _get_missing(name);
	}
	const Variant::Type type = setting.info.type;
	if (!AiPropertyJson::can_set(setting.info)) {
		return AiResult::fail("bad_argument", vformat("%s is a %s and cannot be set with this tool.", name, Variant::get_type_name(type)));
	}
	String problem;
	const Variant value = AiPropertyJson::from_json(setting.info, _read_typed(type, in_args.get_raw("value")), problem);
	if (!problem.is_empty()) {
		return AiResult::fail("bad_argument", vformat("The value of %s does not fit. %s", name, problem));
	}
	ProjectSettings::get_singleton()->set_setting(name, value);
	Dictionary answer;
	answer["name"] = name;
	answer["value"] = AiPropertyJson::to_json(value);
	answer["needs_restart"] = setting.needs_restart;
	return _save(answer);
}

AiResult AiProjectTools::_reset(const AiArgs &in_args) const {
	const String name = in_args.get_text("name");
	Setting setting;
	if (!_find_setting(name, setting)) {
		return _get_missing(name);
	}
	ProjectSettings *settings = ProjectSettings::get_singleton();
	if (settings->property_can_revert(name)) {
		settings->set_setting(name, settings->property_get_revert(name));
	}
	Dictionary answer;
	answer["name"] = name;
	answer["reset"] = true;
	answer["needs_restart"] = setting.needs_restart;
	return _save(answer);
}

AiResult AiProjectTools::_save(const Dictionary &in_answer) const {
	const Error saved = hooks.save_settings();
	if (saved != OK) {
		return AiResult::fail("io", vformat("project.orblit could not be written. %s", error_names[saved]));
	}
	return AiResult::ok(in_answer);
}

AiResult AiProjectTools::_set_action(const String &in_name, const AiArgs &in_args) const {
	if (!in_args.has("events")) {
		return AiResult::fail("bad_argument", vformat("The action set needs events. %s", EVENT_HELP));
	}
	Array events;
	for (const Variant &spec : in_args.get_array("events")) {
		const Ref<InputEvent> event = _make_event(spec);
		if (event.is_null()) {
			return AiResult::fail("bad_argument", vformat("%s is not an event. %s", JSON::stringify(spec), EVENT_HELP));
		}
		events.push_back(event);
	}
	const double deadzone = in_args.get_number("deadzone", InputMap::DEFAULT_DEADZONE);
	if (deadzone < 0.0 || deadzone > 1.0) {
		return AiResult::fail("bad_argument", "The deadzone is from 0 to 1.");
	}
	Dictionary action;
	action["deadzone"] = deadzone;
	action["events"] = events;
	ProjectSettings::get_singleton()->set_setting(INPUT_PREFIX + in_name, action);
	Dictionary answer;
	answer["name"] = in_name;
	answer["events"] = events.size();
	return _save(answer);
}

AiResult AiProjectTools::_remove_action(const String &in_name) const {
	if (in_name.begins_with(ENGINE_ACTION_PREFIX)) {
		return AiResult::fail("refused", "The engine's own actions cannot be removed.");
	}
	if (!ProjectSettings::get_singleton()->has_setting(INPUT_PREFIX + in_name)) {
		return AiResult::fail("not_found", vformat("There is no action %s.", in_name));
	}
	ProjectSettings::get_singleton()->clear(INPUT_PREFIX + in_name);
	Dictionary answer;
	answer["removed"] = in_name;
	return _save(answer);
}

AiResult AiProjectTools::_input_map(const AiArgs &in_args) const {
	const String action = in_args.get_text("action");
	if (action == "list") {
		Dictionary answer;
		answer["actions"] = _list_actions(in_args.get_flag("all", false));
		return AiResult::ok(answer);
	}
	const String name = in_args.get_text("name");
	if (!_is_action_name(name)) {
		return AiResult::fail("bad_argument", vformat("\"%s\" is not an action name. set and remove need one.", name));
	}
	return action == "set" ? _set_action(name, in_args) : _remove_action(name);
}

AiResult AiProjectTools::_autoload(const AiArgs &in_args) const {
	const String name = in_args.get_text("name");
	const String setting = "globals/" + name;
	ProjectSettings *settings = ProjectSettings::get_singleton();
	Dictionary answer;
	answer["name"] = name;
	if (in_args.get_text("action") == "remove") {
		if (!settings->has_setting(setting)) {
			return AiResult::fail("not_found", vformat("There is no autoload %s.", name));
		}
		settings->clear(setting);
		return _save(answer);
	}
	if (!name.is_valid_ascii_identifier() || ClassRegistry::class_exists(name)) {
		return AiResult::fail("bad_argument", vformat("\"%s\" cannot name an autoload. It takes letters, digits and underscores, and no class name.", name));
	}
	const String path = in_args.get_text("path");
	const String kind = path.get_extension();
	if ((kind != "oscn" && kind != "ograph") || !hooks.find_files(kind).has(path)) {
		return AiResult::fail("not_found", "An autoload takes the path of a scene or a graph script of the project.");
	}
	// The star makes the engine add it to the running game under this name.
	settings->set_setting(setting, "*" + path);
	answer["path"] = path;
	return _save(answer);
}

AiResult AiProjectTools::_settings(const AiArgs &in_args) const {
	const String action = in_args.get_text("action");
	if (action == "list") {
		return _list(in_args);
	}
	if (action == "get" || action == "set" || action == "reset") {
		if (!in_args.has("name")) {
			return AiResult::fail("bad_argument", vformat("The action %s needs a name.", action));
		}
	}
	if (action == "get") {
		Setting setting;
		const String name = in_args.get_text("name");
		return _find_setting(name, setting) ? AiResult::ok(_describe(setting)) : _get_missing(name);
	}
	if (action == "set") {
		return _set(in_args);
	}
	if (action == "reset") {
		return _reset(in_args);
	}
	return AiResult::fail("bad_argument", vformat("There is no action %s. The actions are list, get, set and reset.", action));
}

void AiProjectTools::add_tools(AiCatalogue &in_catalogue) {
	Vector<String> actions;
	actions.push_back("list");
	actions.push_back("get");
	actions.push_back("set");
	actions.push_back("reset");
	Vector<AiArg> settings_args;
	settings_args.push_back(AiArg::text("action", "What to do.").with_choices(actions));
	settings_args.push_back(AiArg::text("name", "The setting's name, such as application/config/name, for get, set and reset.").optional());
	settings_args.push_back(AiArg::any("value", "The new value, for set. A number or true or false is given as itself or as text.").optional());
	settings_args.push_back(AiArg::text("filter", "Part of a setting's name, for list.").optional());
	settings_args.push_back(AiArg::flag("all", "List every setting and not only the basic ones, for list.").optional());

	in_catalogue.add({ "project_info", "Describes the project: its name, open scene, main scene, scene files, graph scripts, autoloads and the engine version. Start here with a project you have not seen.", {}, AiKind::READ, [this](const AiArgs &a) { return _info(a); } });
	in_catalogue.add({ "project_settings", "Reads or changes project settings. list shows the basic ones, or every one with all, or those whose name holds filter. get shows one with its type, value and default. set writes a value of the kind the setting has. reset takes it back to its default. A change reaches project.orblit at once and is not an undo step.", settings_args, AiKind::WRITES_FILE, [this](const AiArgs &a) { return _settings(a); } });

	Vector<String> input_actions;
	input_actions.push_back("list");
	input_actions.push_back("set");
	input_actions.push_back("remove");
	Vector<AiArg> input_args;
	input_args.push_back(AiArg::text("action", "What to do.").with_choices(input_actions));
	input_args.push_back(AiArg::text("name", "The action's name, such as jump, for set and remove.").optional());
	input_args.push_back(AiArg::array("events", EVENT_HELP).optional());
	input_args.push_back(AiArg::number("deadzone", "How far an axis moves before the action counts, from 0 to 1, for set.").optional());
	input_args.push_back(AiArg::flag("all", "List the engine's own ui_ actions too.").optional());
	in_catalogue.add({ "input_map", "Lists, sets or removes the project's input actions. set replaces the action's events. A change reaches project.orblit at once and is not an undo step.", input_args, AiKind::WRITES_FILE, [this](const AiArgs &a) { return _input_map(a); } });

	Vector<String> autoload_actions;
	autoload_actions.push_back("set");
	autoload_actions.push_back("remove");
	Vector<AiArg> autoload_args;
	autoload_args.push_back(AiArg::text("action", "What to do.").with_choices(autoload_actions));
	autoload_args.push_back(AiArg::text("name", "The name the game finds it by."));
	autoload_args.push_back(AiArg::text("path", "A scene or graph script under res://, for set.").optional());
	in_catalogue.add({ "autoload", "Sets or removes a scene or graph script that the game loads at start and keeps across scenes.", autoload_args, AiKind::WRITES_FILE, [this](const AiArgs &a) { return _autoload(a); } });
}
