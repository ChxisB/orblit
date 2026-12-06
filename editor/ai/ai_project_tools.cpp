/**************************************************************************/
/*  ai_project_tools.cpp                                                  */

#include "ai_project_tools.h"

#include "core/config/project_settings.h"
#include "core/io/json.h"
#include "editor/ai/ai_catalogue.h"
#include "editor/ai/ai_property_json.h"

namespace {

constexpr int LIST_LIMIT = 200;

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
	info["scripts"] = _to_array(hooks.find_files("cs"));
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
	if (!AiPropertyJson::can_set(type)) {
		return AiResult::fail("bad_argument", vformat("%s is a %s and cannot be set with this tool.", name, Variant::get_type_name(type)));
	}
	String problem;
	const Variant value = AiPropertyJson::from_json(type, _read_typed(type, in_args.get_raw("value")), problem);
	if (!problem.is_empty()) {
		return AiResult::fail("bad_argument", vformat("The value of %s does not fit. %s", name, problem));
	}
	ProjectSettings::get_singleton()->set_setting(name, value);
	const Error saved = hooks.save_settings();
	if (saved != OK) {
		return AiResult::fail("io", vformat("project.orblit could not be written. %s", error_names[saved]));
	}
	Dictionary answer;
	answer["name"] = name;
	answer["value"] = AiPropertyJson::to_json(value);
	answer["needs_restart"] = setting.needs_restart;
	return AiResult::ok(answer);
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
	const Error saved = hooks.save_settings();
	if (saved != OK) {
		return AiResult::fail("io", vformat("project.orblit could not be written. %s", error_names[saved]));
	}
	Dictionary answer;
	answer["name"] = name;
	answer["reset"] = true;
	answer["needs_restart"] = setting.needs_restart;
	return AiResult::ok(answer);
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

	in_catalogue.add({ "project_info", "Describes the project: its name, open scene, main scene, scene files, scripts, graph scripts, autoloads and the engine version. Start here with a project you have not seen.", {}, AiKind::READ, [this](const AiArgs &a) { return _info(a); } });
	in_catalogue.add({ "project_settings", "Reads or changes project settings. list shows the basic ones, or every one with all, or those whose name holds filter. get shows one with its type, value and default. set writes a value of the kind the setting has. reset takes it back to its default. A change reaches project.orblit at once and is not an undo step.", settings_args, AiKind::WRITES_FILE, [this](const AiArgs &a) { return _settings(a); } });
}
