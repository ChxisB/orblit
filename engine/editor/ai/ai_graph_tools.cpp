/**************************************************************************/
/*  ai_graph_tools.cpp                                                    */

#include "ai_graph_tools.h"

#include "engine/editor/ai/ai_catalogue.h"
#include "engine/editor/ai/ai_graph_shapes.h"

#include "core/error/error_list.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/math/math_funcs.h"
#include "core/object/class_registry.h"

#include <iterator>

namespace {

constexpr int SEARCH_LIMIT = 40;
constexpr int STRING_TYPE = 4;
// A new step with no place goes this far right of the others, so a row of steps stays readable.
constexpr float COLUMN = 260.0f;

// What one edit works on: the script, the function it applies to and the arguments of the call.
struct GraphEdit {
	Ref<Resource> script;
	String function;
	const AiArgs &args;

	Error run(const StringName &p_method, const Array &p_arguments) const {
		return Error(int(script->callv(p_method, p_arguments)));
	}
};

struct GraphAction {
	const char *name;
	AiResult (*run)(const GraphEdit &);
};

Dictionary _read_document(const Ref<Resource> &p_script) {
	return JSON::parse_string(String(p_script->call("get_document")));
}

Dictionary _find_function(const Dictionary &p_document, const String &p_name) {
	for (const Variant &function : Array(p_document["functions"])) {
		if (String(Dictionary(function)["name"]) == p_name) {
			return function;
		}
	}
	return Dictionary();
}

Dictionary _read_function(const GraphEdit &p_edit) {
	return _find_function(_read_document(p_edit.script), p_edit.function);
}

String _join_names(const Array &p_items, const String &p_key) {
	Vector<String> names;
	for (const Variant &item : p_items) {
		names.push_back(Dictionary(item)[p_key]);
	}
	return String(", ").join(names);
}

// The engine gives codes, not text, so the words are here. One code can come from more than one edit.
AiResult _refuse(Error p_error) {
	String words;
	switch (p_error) {
		case ERR_UNAVAILABLE:
			words = "The step is of a kind the engine does not know, so it has no ports to wire.";
			break;
		case ERR_ALREADY_IN_USE:
			words = "That input already has a wire.";
			break;
		case ERR_INVALID_PARAMETER:
			words = "That does not fit. The ports do not match, or the engine does not take that value.";
			break;
		case ERR_ALREADY_EXISTS:
			words = "That is already there.";
			break;
		case ERR_DOES_NOT_EXIST:
			words = "The function, step or wire is not there.";
			break;
		case ERR_INVALID_DATA:
			words = "The text is not a copy of steps.";
			break;
		case ERR_PARSE_ERROR:
			words = "The value is not written as Variant text.";
			break;
		default:
			words = "The engine refused the change.";
			break;
	}
	return AiResult::fail("refused", vformat("%s (engine code %d)", words, int(p_error)));
}

AiResult _bad_argument(const String &p_message) {
	return AiResult::fail("bad_argument", p_message);
}

// Every argument an action reads is optional in the schema, because the actions of a tool read different ones.
AiResult _need(const GraphEdit &p_edit, std::initializer_list<const char *> p_names) {
	for (const char *name : p_names) {
		if (!p_edit.args.has(name)) {
			return _bad_argument(vformat("The action %s needs the argument %s.", p_edit.args.get_text("action"), name));
		}
	}
	return AiResult::ok();
}

AiResult _step_not_found(const GraphEdit &p_edit, int p_id) {
	const Array steps = _read_function(p_edit)["steps"];
	return AiResult::fail("not_found", vformat("There is no step %d in %s. It has steps %s.", p_id, p_edit.function, _join_names(steps, "id")));
}

// The step with the id the call names. The failure is set when there is none.
Dictionary _step_of(const GraphEdit &p_edit, int p_id, AiResult &r_failure) {
	const Dictionary step = AiGraphShapes::find_step(_read_function(p_edit), p_id);
	if (step.is_empty()) {
		r_failure = _step_not_found(p_edit, p_id);
	}
	return step;
}

AiResult _step_result(const GraphEdit &p_edit, int p_id) {
	Dictionary result;
	result["step"] = AiGraphShapes::shape_step(AiGraphShapes::find_step(_read_function(p_edit), p_id));
	return AiResult::ok(result);
}

// A step with no place given goes in a row to the right of the others.
float _next_column(const Dictionary &p_function) {
	const Array steps = p_function["steps"];
	if (steps.is_empty()) {
		return 0.0f;
	}
	float right = Dictionary(steps[0])["x"];
	for (const Variant &step : steps) {
		right = MAX(right, float(Dictionary(step)["x"]));
	}
	return right + COLUMN;
}

// The engine reads Variant text. A parameter that holds text is text, so a plain string given for it is quoted.
bool _value_text(const Variant &p_value, bool p_holds_text, String &r_text) {
	switch (p_value.get_type()) {
		case Variant::STRING:
			r_text = String(p_value);
			break;
		case Variant::BOOL:
			r_text = bool(p_value) ? "true" : "false";
			break;
		case Variant::INT:
			r_text = itos(int64_t(p_value));
			break;
		case Variant::FLOAT: {
			// JSON numbers arrive as floats. A whole number is sent as one, so an integer parameter takes it.
			const double number = p_value;
			r_text = Math::is_equal_approx(number, Math::round(number)) ? itos(int64_t(number)) : String::num(number);
			break;
		}
		default:
			return false;
	}
	if (p_holds_text && !r_text.begins_with("\"")) {
		r_text = r_text.c_escape().quote();
	}
	return true;
}

AiResult _bad_value(const String &p_name) {
	return _bad_argument(vformat("The value of %s must be text, a number, or true or false. Variant text such as Vector2(1, 2) is given as a string.", p_name));
}

// A new step has no parameters yet, so a text parameter is known by the type of the input it feeds as well as by its value.
bool _holds_text(const Dictionary &p_step, const String &p_parameter) {
	const Dictionary parameters = p_step["parameters"];
	if (String(parameters.get(p_parameter, String())).begins_with("\"")) {
		return true;
	}
	for (const Variant &input : Array(p_step["inputs"])) {
		const Dictionary port = input;
		if (String(port.get("parameter", String())) == p_parameter && int(port["type"]) == STRING_TYPE) {
			return true;
		}
	}
	return false;
}

AiResult _set_parameters(const GraphEdit &p_edit, int p_id) {
	AiResult failure = AiResult::ok();
	const Dictionary step = _step_of(p_edit, p_id, failure);
	if (failure.is_error()) {
		return failure;
	}
	const Dictionary parameters = p_edit.args.get_object("parameters");
	for (const Variant &key : parameters.keys()) {
		String text;
		if (!_value_text(parameters[key], _holds_text(step, key), text)) {
			return _bad_value(key);
		}
		const Error error = p_edit.run("set_step_parameter", Array{ p_edit.function, p_id, key, text });
		if (error != OK) {
			return _refuse(error);
		}
	}
	return _step_result(p_edit, p_id);
}

AiResult _add_step(const GraphEdit &p_edit) {
	const AiResult missing = _need(p_edit, { "kind" });
	if (missing.is_error()) {
		return missing;
	}
	const int id = p_edit.script->call("get_valid_step_id", p_edit.function);
	const float x = p_edit.args.has("x") ? float(p_edit.args.get_number("x")) : _next_column(_read_function(p_edit));
	Error error = p_edit.run("add_step", Array{ p_edit.function, id, p_edit.args.get_text("kind") });
	if (error == OK) {
		error = p_edit.run("move_step", Array{ p_edit.function, id, x, float(p_edit.args.get_number("y")) });
	}
	if (error != OK) {
		return _refuse(error);
	}
	return _set_parameters(p_edit, id);
}

AiResult _remove_step(const GraphEdit &p_edit) {
	AiResult failure = _need(p_edit, { "id" });
	const int id = p_edit.args.get_whole("id");
	if (!failure.is_error()) {
		_step_of(p_edit, id, failure);
	}
	if (failure.is_error()) {
		return failure;
	}
	const Error error = p_edit.run("remove_step", Array{ p_edit.function, id });
	if (error != OK) {
		return _refuse(error);
	}
	Dictionary result;
	result["removed"] = id;
	return AiResult::ok(result);
}

AiResult _move_step(const GraphEdit &p_edit) {
	AiResult failure = _need(p_edit, { "id", "x", "y" });
	const int id = p_edit.args.get_whole("id");
	if (!failure.is_error()) {
		_step_of(p_edit, id, failure);
	}
	if (failure.is_error()) {
		return failure;
	}
	const Error error = p_edit.run("move_step", Array{ p_edit.function, id, float(p_edit.args.get_number("x")), float(p_edit.args.get_number("y")) });
	return error == OK ? _step_result(p_edit, id) : _refuse(error);
}

AiResult _set_parameter(const GraphEdit &p_edit) {
	AiResult failure = _need(p_edit, { "id", "parameter", "value" });
	const int id = p_edit.args.get_whole("id");
	Dictionary step;
	if (!failure.is_error()) {
		step = _step_of(p_edit, id, failure);
	}
	if (failure.is_error()) {
		return failure;
	}
	const String parameter = p_edit.args.get_text("parameter");
	String text;
	if (!_value_text(p_edit.args.get_raw("value"), _holds_text(step, parameter), text)) {
		return _bad_value(parameter);
	}
	const Error error = p_edit.run("set_step_parameter", Array{ p_edit.function, id, parameter, text });
	return error == OK ? _step_result(p_edit, id) : _refuse(error);
}

AiResult _set_pins(const GraphEdit &p_edit) {
	AiResult failure = _need(p_edit, { "id", "count" });
	const int id = p_edit.args.get_whole("id");
	if (!failure.is_error()) {
		_step_of(p_edit, id, failure);
	}
	if (failure.is_error()) {
		return failure;
	}
	const Error error = p_edit.run("set_step_pins", Array{ p_edit.function, id, p_edit.args.get_whole("count") });
	return error == OK ? _step_result(p_edit, id) : _refuse(error);
}

// A port by its name or its index, as graph_read shows them. -1 when the step has no such port.
int _find_port(const Dictionary &p_step, const String &p_side, const Variant &p_given) {
	const Array ports = p_step[p_side];
	if (p_given.get_type() == Variant::INT || p_given.get_type() == Variant::FLOAT) {
		const int index = p_given;
		return index >= 0 && index < ports.size() ? index : -1;
	}
	const String given = p_given;
	for (int i = 0; i < ports.size(); i++) {
		if (String(Dictionary(ports[i])["name"]) == given) {
			return i;
		}
	}
	return given.is_valid_int() && given.to_int() >= 0 && given.to_int() < ports.size() ? given.to_int() : -1;
}

AiResult _no_port(const Dictionary &p_step, const String &p_side, const Variant &p_given) {
	return _bad_argument(vformat("Step %d (%s) has no %s port %s. Its ports are %s.", int(p_step["id"]), String(p_step["kind"]), p_side == "outputs" ? "output" : "input", String(p_given), _join_names(p_step[p_side], "name")));
}

AiResult _wire(const GraphEdit &p_edit, const StringName &p_method) {
	AiResult failure = _need(p_edit, { "from_step", "from_port", "to_step", "to_port" });
	if (failure.is_error()) {
		return failure;
	}
	const Dictionary from = _step_of(p_edit, p_edit.args.get_whole("from_step"), failure);
	const Dictionary to = failure.is_error() ? Dictionary() : _step_of(p_edit, p_edit.args.get_whole("to_step"), failure);
	if (failure.is_error()) {
		return failure;
	}
	const int from_port = _find_port(from, "outputs", p_edit.args.get_raw("from_port"));
	if (from_port < 0) {
		return _no_port(from, "outputs", p_edit.args.get_raw("from_port"));
	}
	const int to_port = _find_port(to, "inputs", p_edit.args.get_raw("to_port"));
	if (to_port < 0) {
		return _no_port(to, "inputs", p_edit.args.get_raw("to_port"));
	}
	const Error error = p_edit.run(p_method, Array{ p_edit.function, int(from["id"]), from_port, int(to["id"]), to_port });
	if (error != OK) {
		return _refuse(error);
	}
	Dictionary wire;
	wire["from_step"] = from["id"];
	wire["from_port"] = from_port;
	wire["to_step"] = to["id"];
	wire["to_port"] = to_port;
	Dictionary result;
	result["wire"] = AiGraphShapes::shape_wire(_read_function(p_edit), wire);
	return AiResult::ok(result);
}

// Adds, removes or renames a function or a signal. A rename names the new name as well.
AiResult _declare(const GraphEdit &p_edit, const StringName &p_method, bool p_rename) {
	const AiResult missing = p_rename ? _need(p_edit, { "name", "new_name" }) : _need(p_edit, { "name" });
	if (missing.is_error()) {
		return missing;
	}
	const String name = p_edit.args.get_text("name");
	const Error error = p_rename ? p_edit.run(p_method, Array{ name, p_edit.args.get_text("new_name") }) : p_edit.run(p_method, Array{ name });
	if (error != OK) {
		return _refuse(error);
	}
	Dictionary result;
	result["name"] = p_rename ? p_edit.args.get_text("new_name") : name;
	return AiResult::ok(result);
}

AiResult _bad_type(const String &p_text) {
	return _bad_argument(vformat("%s is not a type name. The names are %s.", p_text, String(", ").join(AiGraphShapes::list_type_names())));
}

Dictionary _find_variable(const GraphEdit &p_edit, const String &p_name) {
	for (const Variant &variable : Array(_read_document(p_edit.script)["variables"])) {
		if (String(Dictionary(variable)["name"]) == p_name) {
			return variable;
		}
	}
	return Dictionary();
}

// The variable as it is now, or that it was removed.
AiResult _variable_result(const GraphEdit &p_edit, Error p_error, const String &p_name) {
	if (p_error != OK) {
		return _refuse(p_error);
	}
	const Dictionary variable = _find_variable(p_edit, p_name);
	Dictionary result;
	if (variable.is_empty()) {
		result["removed"] = p_name;
	} else {
		result["variable"] = AiGraphShapes::shape_variable(variable);
	}
	return AiResult::ok(result);
}

AiResult _typed_variable(const GraphEdit &p_edit, const StringName &p_method) {
	AiResult failure = _need(p_edit, { "name", "type" });
	const int type = AiGraphShapes::find_type(p_edit.args.get_text("type"));
	if (!failure.is_error() && type < 0) {
		failure = _bad_type(p_edit.args.get_text("type"));
	}
	if (failure.is_error()) {
		return failure;
	}
	const String name = p_edit.args.get_text("name");
	return _variable_result(p_edit, p_edit.run(p_method, Array{ name, type }), name);
}

AiResult _named_variable(const GraphEdit &p_edit, const StringName &p_method, bool p_rename) {
	const AiResult missing = p_rename ? _need(p_edit, { "name", "new_name" }) : _need(p_edit, { "name" });
	if (missing.is_error()) {
		return missing;
	}
	const String name = p_edit.args.get_text("name");
	const String shown = p_rename ? p_edit.args.get_text("new_name") : name;
	return _variable_result(p_edit, p_rename ? p_edit.run(p_method, Array{ name, shown }) : p_edit.run(p_method, Array{ name }), shown);
}

AiResult _set_default(const GraphEdit &p_edit) {
	const AiResult missing = _need(p_edit, { "name", "value" });
	if (missing.is_error()) {
		return missing;
	}
	const String name = p_edit.args.get_text("name");
	const Dictionary variable = _find_variable(p_edit, name);
	String text;
	if (!_value_text(p_edit.args.get_raw("value"), String(variable.get("default", String())).begins_with("\""), text)) {
		return _bad_value("value");
	}
	return _variable_result(p_edit, p_edit.run("set_variable_default", Array{ name, text }), name);
}

AiResult _set_exported(const GraphEdit &p_edit) {
	const AiResult missing = _need(p_edit, { "name" });
	if (missing.is_error()) {
		return missing;
	}
	const String name = p_edit.args.get_text("name");
	return _variable_result(p_edit, p_edit.run("set_variable_exported", Array{ name, p_edit.args.get_flag("exported", true) }), name);
}

AiResult _set_info(const GraphEdit &p_edit) {
	const AiResult missing = _need(p_edit, { "name" });
	if (missing.is_error()) {
		return missing;
	}
	const String name = p_edit.args.get_text("name");
	const Dictionary variable = _find_variable(p_edit, name);
	const String category = p_edit.args.get_text("category", variable.get("category", String()));
	const String description = p_edit.args.get_text("description", variable.get("description", String()));
	return _variable_result(p_edit, p_edit.run("set_variable_info", Array{ name, category, description }), name);
}

// Each argument of a signal needs a name and a type name. The engine reads the list as Variant text.
AiResult _read_signal_arguments(const GraphEdit &p_edit, String &r_text) {
	Array list;
	for (const Variant &item : p_edit.args.get_array("arguments")) {
		const Dictionary given = item.get_type() == Variant::DICTIONARY ? Dictionary(item) : Dictionary();
		const int type = given.has("type") ? AiGraphShapes::find_type(given["type"]) : -1;
		if (!given.has("name") || type < 0) {
			return _bad_argument("Each argument needs a name and a type name, such as Float.");
		}
		Dictionary entry;
		entry["name"] = given["name"];
		entry["type"] = type;
		list.push_back(entry);
	}
	r_text = JSON::stringify(list);
	return AiResult::ok();
}

AiResult _set_signal_arguments(const GraphEdit &p_edit) {
	AiResult failure = _need(p_edit, { "name", "arguments" });
	String text;
	if (!failure.is_error()) {
		failure = _read_signal_arguments(p_edit, text);
	}
	if (failure.is_error()) {
		return failure;
	}
	const String name = p_edit.args.get_text("name");
	const Error error = p_edit.run("set_signal_arguments", Array{ name, text });
	if (error != OK) {
		return _refuse(error);
	}
	Dictionary result;
	result["name"] = name;
	return AiResult::ok(result);
}

const GraphAction STEP_ACTIONS[] = {
	{ "add", _add_step },
	{ "remove", _remove_step },
	{ "move", _move_step },
	{ "set", _set_parameter },
	{ "pins", _set_pins },
};

const GraphAction WIRE_ACTIONS[] = {
	{ "connect", [](const GraphEdit &e) { return _wire(e, "connect_steps"); } },
	{ "disconnect", [](const GraphEdit &e) { return _wire(e, "disconnect_steps"); } },
};

const GraphAction FUNCTION_ACTIONS[] = {
	{ "add", [](const GraphEdit &e) { return _declare(e, "add_function", false); } },
	{ "remove", [](const GraphEdit &e) { return _declare(e, "remove_function", false); } },
	{ "rename", [](const GraphEdit &e) { return _declare(e, "rename_function", true); } },
};

const GraphAction VARIABLE_ACTIONS[] = {
	{ "add", [](const GraphEdit &e) { return _typed_variable(e, "add_variable"); } },
	{ "remove", [](const GraphEdit &e) { return _named_variable(e, "remove_variable", false); } },
	{ "rename", [](const GraphEdit &e) { return _named_variable(e, "rename_variable", true); } },
	{ "type", [](const GraphEdit &e) { return _typed_variable(e, "set_variable_type"); } },
	{ "default", _set_default },
	{ "exported", _set_exported },
	{ "info", _set_info },
};

const GraphAction SIGNAL_ACTIONS[] = {
	{ "add", [](const GraphEdit &e) { return _declare(e, "add_signal", false); } },
	{ "remove", [](const GraphEdit &e) { return _declare(e, "remove_signal", false); } },
	{ "rename", [](const GraphEdit &e) { return _declare(e, "rename_signal", true); } },
	{ "arguments", _set_signal_arguments },
};

// An edit is told which function it applies to when the tool works inside one.
AiResult _resolve_function(const Ref<Resource> &p_script, const String &p_given, String &r_function) {
	const Array functions = _read_document(p_script)["functions"];
	if (functions.is_empty()) {
		return AiResult::fail("not_found", "The script has no function. Add one with graph_function.");
	}
	r_function = p_given.is_empty() ? String(Dictionary(functions[0])["name"]) : p_given;
	if (_find_function(_read_document(p_script), r_function).is_empty()) {
		return AiResult::fail("not_found", vformat("There is no function %s. The script has %s.", r_function, _join_names(functions, "name")));
	}
	return AiResult::ok();
}

String _get_path_problem(const String &p_path) {
	if (!p_path.begins_with("res://") || p_path.get_extension() != "ograph") {
		return "The path must be under res:// and end in .ograph.";
	}
	return String();
}

} //namespace

struct AiGraphTools::ActionList {
	const GraphAction *items;
	int count;
	bool needs_function;
};

namespace {

const GraphAction *_find_action(const AiGraphTools::ActionList &p_actions, const String &p_name) {
	for (int i = 0; i < p_actions.count; i++) {
		if (p_name == p_actions.items[i].name) {
			return &p_actions.items[i];
		}
	}
	return nullptr;
}

Vector<String> _list_action_names(const AiGraphTools::ActionList &p_actions) {
	Vector<String> names;
	for (int i = 0; i < p_actions.count; i++) {
		names.push_back(p_actions.items[i].name);
	}
	return names;
}

// A refused edit changed nothing, but a later one of the same call may fail after an earlier one went in.
AiResult _apply(const GraphAction &p_action, const GraphEdit &p_edit) {
	const String before = p_edit.script->call("get_snapshot");
	const AiResult result = p_action.run(p_edit);
	if (result.is_error() && String(p_edit.script->call("get_snapshot")) != before) {
		p_edit.script->call("restore_snapshot", before);
	}
	return result;
}

} //namespace

Ref<Resource> AiGraphTools::_open(const String &p_path, AiResult &r_failure) {
	const String problem = _get_path_problem(p_path);
	if (!problem.is_empty()) {
		r_failure = _bad_argument(problem);
		return Ref<Resource>();
	}
	if (open.has(p_path)) {
		return open[p_path];
	}
	if (!ResourceLoader::exists(p_path)) {
		r_failure = AiResult::fail("not_found", vformat("There is no graph script at %s. graph_list shows the ones the project has.", p_path));
		return Ref<Resource>();
	}
	Ref<Resource> script = ResourceLoader::load(p_path);
	if (script.is_null() || !script->is_class("GraphScript")) {
		r_failure = _bad_argument(vformat("%s is not a graph script.", p_path));
		return Ref<Resource>();
	}
	open.insert(p_path, script);
	return script;
}

// The file system and an editor tab on the file are told, so the tab does not ask about a change it already has.
Error AiGraphTools::_write(const Ref<Resource> &p_script, const String &p_path) {
	const Error error = ResourceSaver::save(p_script, p_path);
	if (error == OK && hooks.on_written) {
		hooks.on_written(p_path);
	}
	return error;
}

AiResult AiGraphTools::_list(const AiArgs &) const {
	Array graphs;
	for (const String &path : hooks.find_graphs()) {
		graphs.push_back(path);
	}
	Dictionary result;
	result["graphs"] = graphs;
	return AiResult::ok(result);
}

AiResult AiGraphTools::_create(const AiArgs &p_args) {
	const String path = p_args.get_text("path");
	const String base_type = p_args.get_text("base_type");
	const String problem = _get_path_problem(path);
	if (!problem.is_empty()) {
		return _bad_argument(problem);
	}
	if (!ClassRegistry::class_exists(base_type)) {
		return _bad_argument(vformat("%s is not a class. The classes tool lists them.", base_type));
	}
	if (FileAccess::exists(path)) {
		return AiResult::fail("refused", vformat("There is a file at %s already.", path));
	}
	if (!ClassRegistry::can_instantiate("GraphScript")) {
		return AiResult::fail("refused", "This build has no graph scripts.");
	}
	Ref<Resource> script = Ref<Resource>(Object::cast_to<Resource>(ClassRegistry::instantiate("GraphScript")));
	script->call("set_base_type", StringName(base_type));
	const Error error = ResourceSaver::save(script, path, ResourceSaver::FLAG_CHANGE_PATH);
	if (error != OK) {
		return AiResult::fail("io", vformat("The script could not be written to %s (engine code %d).", path, int(error)));
	}
	open.insert(path, script);
	if (hooks.on_written) {
		hooks.on_written(path);
	}
	Dictionary result;
	result["path"] = path;
	return AiResult::ok(result);
}

AiResult AiGraphTools::_read(const AiArgs &p_args) {
	AiResult failure = AiResult::ok();
	const Ref<Resource> script = _open(p_args.get_text("path"), failure);
	if (failure.is_error()) {
		return failure;
	}
	const Dictionary document = _read_document(script);
	Dictionary result = AiGraphShapes::shape_summary(document);
	if (p_args.has("function")) {
		const String name = p_args.get_text("function");
		const Dictionary function = _find_function(document, name);
		if (function.is_empty()) {
			return AiResult::fail("not_found", vformat("There is no function %s. The script has %s.", name, _join_names(document["functions"], "name")));
		}
		result["function"] = AiGraphShapes::shape_function(function);
	}
	return AiResult::ok(result);
}

AiResult AiGraphTools::_find(const AiArgs &p_args) {
	AiResult failure = AiResult::ok();
	const Ref<Resource> script = _open(p_args.get_text("path"), failure);
	if (failure.is_error()) {
		return failure;
	}
	const String side = p_args.get_text("side", "none");
	int type = 0;
	if (p_args.has("type")) {
		type = AiGraphShapes::find_type(p_args.get_text("type"));
		if (type < 0) {
			return _bad_type(p_args.get_text("type"));
		}
	}
	const Array found = JSON::parse_string(String(script->callv("find_steps", Array{ p_args.get_text("text"), side == "none" ? String() : side, type, p_args.get_text("sort", "flow") })));
	Array shown;
	for (int i = 0; i < found.size() && i < SEARCH_LIMIT; i++) {
		shown.push_back(AiGraphShapes::shape_entry(found[i]));
	}
	Dictionary result;
	result["total"] = found.size();
	result["steps"] = shown;
	return AiResult::ok(result);
}

AiResult AiGraphTools::_check(const AiArgs &p_args) {
	AiResult failure = AiResult::ok();
	const Ref<Resource> script = _open(p_args.get_text("path"), failure);
	if (failure.is_error()) {
		return failure;
	}
	const Dictionary document = _read_document(script);
	const Array problems = AiGraphShapes::list_problems(document);
	Dictionary result;
	result["ok"] = problems.is_empty();
	result["problems"] = problems;
	result["warnings"] = document["warnings"];
	return AiResult::ok(result);
}

AiResult AiGraphTools::_save(const AiArgs &p_args) {
	AiResult failure = AiResult::ok();
	const String path = p_args.get_text("path");
	const Ref<Resource> script = _open(path, failure);
	if (failure.is_error()) {
		return failure;
	}
	const Error error = _write(script, path);
	if (error != OK) {
		return AiResult::fail("io", vformat("The script could not be written to %s (engine code %d).", path, int(error)));
	}
	Dictionary result;
	result["saved"] = path;
	return AiResult::ok(result);
}

AiResult AiGraphTools::_edit(const AiArgs &p_args, const ActionList &p_actions) {
	const String name = p_args.get_text("action");
	const GraphAction *action = _find_action(p_actions, name);
	if (action == nullptr) {
		return _bad_argument(vformat("There is no action %s. The actions are %s.", name, String(", ").join(_list_action_names(p_actions))));
	}
	AiResult failure = AiResult::ok();
	const Ref<Resource> script = _open(p_args.get_text("path"), failure);
	String function;
	if (!failure.is_error() && p_actions.needs_function) {
		failure = _resolve_function(script, p_args.get_text("function"), function);
	}
	if (failure.is_error()) {
		return failure;
	}
	const AiResult result = _apply(*action, GraphEdit{ script, function, p_args });
	const String path = p_args.get_text("path");
	if (!result.is_error() && p_args.get_flag("save") && _write(script, path) != OK) {
		return AiResult::fail("io", vformat("The edit was made, but the script could not be written to %s.", path));
	}
	return result;
}

void AiGraphTools::_add_editing(AiCatalogue &p_catalogue, const AiTool &p_head, const ActionList &p_actions) {
	AiTool tool = p_head;
	tool.args = Vector<AiArg>();
	tool.args.push_back(AiArg::text("path", "The graph script's path under res://, ending in .ograph."));
	if (p_actions.needs_function) {
		tool.args.push_back(AiArg::text("function", "The function the edit applies to. The first one when left out.").optional());
	}
	tool.args.push_back(AiArg::text("action", "What to do.").with_choices(_list_action_names(p_actions)));
	for (const AiArg &arg : p_head.args) {
		tool.args.push_back(arg);
	}
	tool.args.push_back(AiArg::flag("save", "Write the script to its file after the edit. False when left out.").optional());
	tool.run = [this, p_actions](const AiArgs &p_args) { return _edit(p_args, p_actions); };
	p_catalogue.add(tool);
}

void AiGraphTools::add_tools(AiCatalogue &p_catalogue) {
	const auto path_arg = []() { return AiArg::text("path", "The graph script's path under res://, ending in .ograph."); };
	const auto name_arg = []() { return AiArg::text("name", "The name the action works on.").optional(); };
	const auto new_name_arg = []() { return AiArg::text("new_name", "The new name, for rename.").optional(); };

	p_catalogue.add({ "graph_list", "Lists the graph scripts of the project by path.", {}, AiKind::READ, [this](const AiArgs &a) { return _list(a); } });
	p_catalogue.add({ "graph_create", "Writes a new, empty graph script that extends a class, such as Entity3D. Add a function with graph_function before steps.", { path_arg(), AiArg::text("base_type", "The class the script extends. The classes tool lists them.") }, AiKind::WRITES_FILE, [this](const AiArgs &a) { return _create(a); } });
	p_catalogue.add({ "graph_read", "Reads a graph script: its base class, variables, signals and the name and step count of each function. Give a function to read its steps with their named ports, parameters and wires.", { path_arg(), AiArg::text("function", "The function whose steps and wires to read.").optional() }, AiKind::READ, [this](const AiArgs &a) { return _read(a); } });
	p_catalogue.add({ "graph_steps_find", "Searches the steps a function can have, by text. Say which side of a wire you hold to list only steps that fit it: output when you hold an output port and need a step to wire it into, input for a step that feeds an input port.", { path_arg(), AiArg::text("text", "Part of the step's label. Every step when left out.").optional(), AiArg::text("side", "The side of the wire you hold. none when left out.").with_choices({ "none", "input", "output" }).optional(), AiArg::text("type", "The type of the value on the wire you hold. Any when left out.").with_choices(AiGraphShapes::list_type_names()).optional(), AiArg::text("sort", "Whether the wire carries the order steps run in or a value. flow when left out.").with_choices({ "flow", "data" }).optional() }, AiKind::READ, [this](const AiArgs &a) { return _find(a); } });
	p_catalogue.add({ "graph_check", "Asks the engine whether the script compiles. Answers every problem with its function and step, and the warnings. Call it after a run of edits.", { path_arg() }, AiKind::READ, [this](const AiArgs &a) { return _check(a); } });
	p_catalogue.add({ "graph_save", "Writes the open script to its file. Edits stay in memory until this runs or an edit asks to save.", { path_arg() }, AiKind::WRITES_FILE, [this](const AiArgs &a) { return _save(a); } });

	static const ActionList step_actions = { STEP_ACTIONS, int(std::size(STEP_ACTIONS)), true };
	static const ActionList wire_actions = { WIRE_ACTIONS, int(std::size(WIRE_ACTIONS)), true };
	static const ActionList function_actions = { FUNCTION_ACTIONS, int(std::size(FUNCTION_ACTIONS)), false };
	static const ActionList variable_actions = { VARIABLE_ACTIONS, int(std::size(VARIABLE_ACTIONS)), false };
	static const ActionList signal_actions = { SIGNAL_ACTIONS, int(std::size(SIGNAL_ACTIONS)), false };

	_add_editing(p_catalogue, { "graph_step", "Adds, removes, moves or changes a step of a function. add takes a kind, optional x and y, and optional parameters, and answers the step with its ports. Parameters are Variant text such as 2.5 or Vector2(1, 2). Plain text for a parameter that holds text is quoted for you. set changes one parameter. pins sets how many pins a growing step has. A function's arguments, locals, returns and description are the parameters of its entry step.", { AiArg::text("kind", "The step kind, for add. graph_steps_find lists kinds.").optional(), AiArg::whole("id", "The step's id, for remove, move, set and pins.").optional(), AiArg::number("x", "The step's x, for add and move. New steps go right of the others when left out.").optional(), AiArg::number("y", "The step's y, for add and move.").optional(), AiArg::object("parameters", "Parameter names mapped to values, for add.").optional(), AiArg::text("parameter", "The parameter's name, for set.").optional(), AiArg::any("value", "The new value, for set. A number or true or false is also taken.").optional(), AiArg::whole("count", "The number of pins, for pins.").optional() }, AiKind::GRAPH, nullptr }, step_actions);
	_add_editing(p_catalogue, { "graph_wire", "Connects or disconnects two ports. A port is its name or its index, both as graph_read shows them. A flow wire sets the order steps run in. A data wire carries a value. An input takes one wire.", { AiArg::whole("from_step", "The id of the step the wire leaves.").optional(), AiArg::any("from_port", "The output port's name or index.").optional(), AiArg::whole("to_step", "The id of the step the wire enters.").optional(), AiArg::any("to_port", "The input port's name or index.").optional() }, AiKind::GRAPH, nullptr }, wire_actions);
	_add_editing(p_catalogue, { "graph_function", "Adds, removes or renames a function. A new function has no steps. Add a step of the kind entry so it can run and take arguments.", { name_arg(), new_name_arg() }, AiKind::GRAPH, nullptr }, function_actions);
	_add_editing(p_catalogue, { "graph_variable", "Adds, removes or changes a variable. default is Variant text, and plain text for a String variable is quoted for you. exported shows the variable in the Inspector.", { name_arg(), new_name_arg(), AiArg::text("type", "The type, for add and type.").with_choices(AiGraphShapes::list_type_names()).optional(), AiArg::any("value", "The default, for default.").optional(), AiArg::flag("exported", "Whether it shows in the Inspector, for exported. True when left out.").optional(), AiArg::text("category", "The Inspector group, for info.").optional(), AiArg::text("description", "The text shown on hover, for info.").optional() }, AiKind::GRAPH, nullptr }, variable_actions);

	Dictionary argument;
	argument["type"] = "object";
	_add_editing(p_catalogue, { "graph_signal", "Adds, removes or renames a signal, or sets the arguments it carries.", { name_arg(), new_name_arg(), AiArg::array("arguments", "The arguments, for arguments, each with a name and a type name such as Float.").with_items(argument).optional() }, AiKind::GRAPH, nullptr }, signal_actions);
}
