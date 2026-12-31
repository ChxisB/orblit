/**************************************************************************/
/*  ai_graph_tools.cpp                                                    */

#include "ai_graph_tools.h"

#include "core/error/error_list.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/math/math_funcs.h"
#include "core/object/class_registry.h"
#include "core/variant/variant_parser.h"
#include "editor/ai/ai_catalogue.h"
#include "editor/ai/ai_graph_shapes.h"
#include "editor/ai/ai_path.h"

#include <iterator>

namespace {

constexpr int SEARCH_LIMIT = 40;
// A new step with no place goes this far right of the others, so a row of steps stays readable.
constexpr float COLUMN = 260.0f;

// What one edit works on: the script, the function it applies to and the arguments of the call.
struct GraphEdit {
	Ref<Resource> script;
	String function;
	const AiArgs &args;

	Error run(const StringName &in_method, const Array &in_arguments) const {
		return Error(int(script->callv(in_method, in_arguments)));
	}
};

struct GraphAction {
	const char *name;
	AiResult (*run)(const GraphEdit &);
};

Dictionary _read_document(const Ref<Resource> &in_script) {
	return JSON::parse_string(String(in_script->call("get_document")));
}

Dictionary _find_function(const Dictionary &in_document, const String &in_name_arg) {
	for (const Variant &function : Array(in_document["functions"])) {
		if (String(Dictionary(function)["name"]) == in_name_arg) {
			return function;
		}
	}
	return Dictionary();
}

Dictionary _read_function(const GraphEdit &in_edit) {
	return _find_function(_read_document(in_edit.script), in_edit.function);
}

String _join_names(const Array &in_items, const String &in_key) {
	Vector<String> names;
	for (const Variant &item : in_items) {
		names.push_back(Dictionary(item)[in_key]);
	}
	return String(", ").join(names);
}

// The engine gives codes, not text, so the words are here. One code can come from more than one edit.
AiResult _refuse(Error in_error_arg) {
	String words;
	switch (in_error_arg) {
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
	return AiResult::fail("refused", vformat("%s (engine code %d)", words, int(in_error_arg)));
}

AiResult _bad_argument(const String &in_message) {
	return AiResult::fail("bad_argument", in_message);
}

// Every argument an action reads is optional in the schema, because the actions of a tool read different ones.
AiResult _need(const GraphEdit &in_edit, std::initializer_list<const char *> in_names) {
	for (const char *name : in_names) {
		if (!in_edit.args.has(name)) {
			return _bad_argument(vformat("The action %s needs the argument %s.", in_edit.args.get_text("action"), name));
		}
	}
	return AiResult::ok();
}

AiResult _step_not_found(const GraphEdit &in_edit, int in_id_arg) {
	const Array steps = _read_function(in_edit)["steps"];
	return AiResult::fail("not_found", vformat("There is no step %d in %s. It has steps %s.", in_id_arg, in_edit.function, _join_names(steps, "id")));
}

// The step with the id the call names. The failure is set when there is none.
Dictionary _step_of(const GraphEdit &in_edit, int in_id_arg, AiResult &out_failure) {
	const Dictionary step = AiGraphShapes::find_step(_read_function(in_edit), in_id_arg);
	if (step.is_empty()) {
		out_failure = _step_not_found(in_edit, in_id_arg);
	}
	return step;
}

AiResult _step_result(const GraphEdit &in_edit, int in_id_arg) {
	Dictionary result;
	result["step"] = AiGraphShapes::shape_step(AiGraphShapes::find_step(_read_function(in_edit), in_id_arg));
	return AiResult::ok(result);
}

// A step with no place given goes in a row to the right of the others.
float _next_column(const Dictionary &in_function) {
	const Array steps = in_function["steps"];
	if (steps.is_empty()) {
		return 0.0f;
	}
	float right = Dictionary(steps[0])["x"];
	for (const Variant &step : steps) {
		right = MAX(right, float(Dictionary(step)["x"]));
	}
	return right + COLUMN;
}

// What a parameter takes a string for. The engine reads only Variant text.
enum class TextUse {
	// Variant text, such as Vector2(1, 2).
	VALUE,
	// Text, so 5 is the text "5".
	TEXT,
	// Variant text when it is that, and else text.
	EITHER,
};

// The parser stops after the first value, so "5 lives" is no Variant text although it starts with one.
bool _is_variant_text(const String &in_text) {
	VariantParser::StreamString stream;
	stream.s = in_text;
	Variant value;
	String error;
	int line = 0;
	VariantParser::Token rest;
	return VariantParser::parse(&stream, value, error, line) == OK && VariantParser::get_token(&stream, rest, line, error) == OK && rest.type == VariantParser::TK_EOF;
}

// A name read from the engine comes as &"Input", and that is quoted too.
bool _is_quoted(const String &in_text) {
	return in_text.begins_with("\"") || in_text.begins_with("&\"");
}

bool _needs_quotes(const String &in_text, TextUse in_use) {
	if (in_use == TextUse::VALUE) {
		return false;
	}
	// A list or a map with a slip in it is refused and not kept as text.
	const bool is_collection = in_text.begins_with("[") || in_text.begins_with("{");
	const bool may_be_value = in_use == TextUse::EITHER || _is_quoted(in_text);
	return !(in_use == TextUse::EITHER && is_collection) && !(may_be_value && _is_variant_text(in_text));
}

TextUse _get_use(int in_type_arg) {
	switch (in_type_arg) {
		case Variant::STRING:
		case Variant::STRING_NAME:
			return TextUse::TEXT;
		case Variant::NIL:
		case Variant::ENTITY_PATH:
			return TextUse::EITHER;
		default:
			return TextUse::VALUE;
	}
}

bool _value_text(const Variant &in_value, TextUse in_use, String &out_text) {
	switch (in_value.get_type()) {
		case Variant::STRING:
			out_text = String(in_value);
			break;
		case Variant::BOOL:
			out_text = bool(in_value) ? "true" : "false";
			break;
		case Variant::INT:
			out_text = itos(int64_t(in_value));
			break;
		case Variant::FLOAT: {
			// JSON numbers arrive as floats. A whole number is sent as one, so an integer parameter takes it.
			const double number = in_value;
			out_text = Math::is_equal_approx(number, Math::round(number)) ? itos(int64_t(number)) : String::num(number);
			break;
		}
		default:
			return false;
	}
	const bool is_given_as_text = in_value.get_type() == Variant::STRING;
	if (is_given_as_text ? _needs_quotes(out_text, in_use) : in_use == TextUse::TEXT) {
		out_text = out_text.c_escape().quote();
	}
	return true;
}

AiResult _bad_value(const String &in_name_arg) {
	return _bad_argument(vformat("The value of %s must be text, a number, or true or false. Variant text such as Vector2(1, 2) is given as a string.", in_name_arg));
}

TextUse _find_use(const GraphEdit &in_edit, const Dictionary &in_step_arg, const String &in_parameter) {
	for (const Variant &input : Array(in_step_arg["inputs"])) {
		const Dictionary port = input;
		if (String(port.get("parameter", String())) == in_parameter) {
			return _get_use(port["type"]);
		}
	}
	// A name picked from a list, such as an input action, is text. So is what replaces a text.
	const bool is_name = !PackedStringArray(in_edit.script->call("get_parameter_names", in_edit.function, in_step_arg["id"], in_parameter)).is_empty();
	const Dictionary parameters = in_step_arg["parameters"];
	return is_name || _is_quoted(parameters.get(in_parameter, String())) ? TextUse::TEXT : TextUse::EITHER;
}

// These decide which inputs a step has, each with the help of the ones before it, so they are set first.
const char *const SHAPING_PARAMETERS[] = { "class", "type", "method", "property", "signal", "function" };

Vector<String> _order_parameters(const Dictionary &in_parameters) {
	Vector<String> names;
	for (const char *name : SHAPING_PARAMETERS) {
		if (in_parameters.has(name)) {
			names.push_back(name);
		}
	}
	for (const Variant &key : in_parameters.keys()) {
		if (!names.has(key)) {
			names.push_back(key);
		}
	}
	return names;
}

AiResult _set_parameters(const GraphEdit &in_edit, int in_id_arg) {
	const Dictionary parameters = in_edit.args.get_object("parameters");
	for (const String &key : _order_parameters(parameters)) {
		AiResult failure = AiResult::ok();
		// Read again each time, because the last parameter may have given the step new inputs.
		const Dictionary step = _step_of(in_edit, in_id_arg, failure);
		if (failure.is_error()) {
			return failure;
		}
		String text;
		if (!_value_text(parameters[key], _find_use(in_edit, step, key), text)) {
			return _bad_value(key);
		}
		const Error error = in_edit.run("set_step_parameter", Array{ in_edit.function, in_id_arg, key, text });
		if (error != OK) {
			return _refuse(error);
		}
	}
	return _step_result(in_edit, in_id_arg);
}

AiResult _add_step(const GraphEdit &in_edit) {
	const AiResult missing = _need(in_edit, { "kind" });
	if (missing.is_error()) {
		return missing;
	}
	const int id = in_edit.script->call("get_valid_step_id", in_edit.function);
	const float x = in_edit.args.has("x") ? float(in_edit.args.get_number("x")) : _next_column(_read_function(in_edit));
	Error error = in_edit.run("add_step", Array{ in_edit.function, id, in_edit.args.get_text("kind") });
	if (error == OK) {
		error = in_edit.run("move_step", Array{ in_edit.function, id, x, float(in_edit.args.get_number("y")) });
	}
	if (error != OK) {
		return _refuse(error);
	}
	return _set_parameters(in_edit, id);
}

AiResult _remove_step(const GraphEdit &in_edit) {
	AiResult failure = _need(in_edit, { "id" });
	const int id = in_edit.args.get_whole("id");
	if (!failure.is_error()) {
		_step_of(in_edit, id, failure);
	}
	if (failure.is_error()) {
		return failure;
	}
	const Error error = in_edit.run("remove_step", Array{ in_edit.function, id });
	if (error != OK) {
		return _refuse(error);
	}
	Dictionary result;
	result["removed"] = id;
	return AiResult::ok(result);
}

AiResult _move_step(const GraphEdit &in_edit) {
	AiResult failure = _need(in_edit, { "id", "x", "y" });
	const int id = in_edit.args.get_whole("id");
	if (!failure.is_error()) {
		_step_of(in_edit, id, failure);
	}
	if (failure.is_error()) {
		return failure;
	}
	const Error error = in_edit.run("move_step", Array{ in_edit.function, id, float(in_edit.args.get_number("x")), float(in_edit.args.get_number("y")) });
	return error == OK ? _step_result(in_edit, id) : _refuse(error);
}

AiResult _set_parameter(const GraphEdit &in_edit) {
	AiResult failure = _need(in_edit, { "id", "parameter", "value" });
	const int id = in_edit.args.get_whole("id");
	Dictionary step;
	if (!failure.is_error()) {
		step = _step_of(in_edit, id, failure);
	}
	if (failure.is_error()) {
		return failure;
	}
	const String parameter = in_edit.args.get_text("parameter");
	String text;
	if (!_value_text(in_edit.args.get_raw("value"), _find_use(in_edit, step, parameter), text)) {
		return _bad_value(parameter);
	}
	const Error error = in_edit.run("set_step_parameter", Array{ in_edit.function, id, parameter, text });
	return error == OK ? _step_result(in_edit, id) : _refuse(error);
}

AiResult _set_pins(const GraphEdit &in_edit) {
	AiResult failure = _need(in_edit, { "id", "count" });
	const int id = in_edit.args.get_whole("id");
	if (!failure.is_error()) {
		_step_of(in_edit, id, failure);
	}
	if (failure.is_error()) {
		return failure;
	}
	const Error error = in_edit.run("set_step_pins", Array{ in_edit.function, id, in_edit.args.get_whole("count") });
	return error == OK ? _step_result(in_edit, id) : _refuse(error);
}

// A port by its name or its index, as graph_read shows them. -1 when the step has no such port.
int _find_port(const Dictionary &in_step_arg, const String &in_side, const Variant &in_given) {
	const Array ports = in_step_arg[in_side];
	if (in_given.get_type() == Variant::INT || in_given.get_type() == Variant::FLOAT) {
		const int index = in_given;
		return index >= 0 && index < ports.size() ? index : -1;
	}
	const String given = in_given;
	for (int i = 0; i < ports.size(); i++) {
		if (String(Dictionary(ports[i])["name"]) == given) {
			return i;
		}
	}
	return given.is_valid_int() && given.to_int() >= 0 && given.to_int() < ports.size() ? given.to_int() : -1;
}

AiResult _no_port(const Dictionary &in_step_arg, const String &in_side, const Variant &in_given) {
	return _bad_argument(vformat("Step %d (%s) has no %s port %s. Its ports are %s.", int(in_step_arg["id"]), String(in_step_arg["kind"]), in_side == "outputs" ? "output" : "input", String(in_given), _join_names(in_step_arg[in_side], "name")));
}

AiResult _wire(const GraphEdit &in_edit, const StringName &in_method) {
	AiResult failure = _need(in_edit, { "from_step", "from_port", "to_step", "to_port" });
	if (failure.is_error()) {
		return failure;
	}
	const Dictionary from = _step_of(in_edit, in_edit.args.get_whole("from_step"), failure);
	const Dictionary to = failure.is_error() ? Dictionary() : _step_of(in_edit, in_edit.args.get_whole("to_step"), failure);
	if (failure.is_error()) {
		return failure;
	}
	const int from_port = _find_port(from, "outputs", in_edit.args.get_raw("from_port"));
	if (from_port < 0) {
		return _no_port(from, "outputs", in_edit.args.get_raw("from_port"));
	}
	const int to_port = _find_port(to, "inputs", in_edit.args.get_raw("to_port"));
	if (to_port < 0) {
		return _no_port(to, "inputs", in_edit.args.get_raw("to_port"));
	}
	const Error error = in_edit.run(in_method, Array{ in_edit.function, int(from["id"]), from_port, int(to["id"]), to_port });
	if (error != OK) {
		return _refuse(error);
	}
	Dictionary wire;
	wire["from_step"] = from["id"];
	wire["from_port"] = from_port;
	wire["to_step"] = to["id"];
	wire["to_port"] = to_port;
	Dictionary result;
	result["wire"] = AiGraphShapes::shape_wire(_read_function(in_edit), wire);
	return AiResult::ok(result);
}

// Adds, removes or renames a function or a signal. A rename names the new name as well.
AiResult _declare(const GraphEdit &in_edit, const StringName &in_method, bool in_rename) {
	const AiResult missing = in_rename ? _need(in_edit, { "name", "new_name" }) : _need(in_edit, { "name" });
	if (missing.is_error()) {
		return missing;
	}
	const String name = in_edit.args.get_text("name");
	const Error error = in_rename ? in_edit.run(in_method, Array{ name, in_edit.args.get_text("new_name") }) : in_edit.run(in_method, Array{ name });
	if (error != OK) {
		return _refuse(error);
	}
	Dictionary result;
	result["name"] = in_rename ? in_edit.args.get_text("new_name") : name;
	return AiResult::ok(result);
}

AiResult _add_entry(const GraphEdit &in_edit, const String &in_function, const Dictionary &in_parameters) {
	const int id = in_edit.script->call("get_valid_step_id", in_function);
	Error error = in_edit.run("add_step", Array{ in_function, id, "entry" });
	for (const Variant &key : in_parameters.keys()) {
		if (error == OK) {
			error = in_edit.run("set_step_parameter", Array{ in_function, id, key, in_parameters[key] });
		}
	}
	if (error != OK) {
		return _refuse(error);
	}
	Dictionary result;
	result["name"] = in_function;
	result["entry"] = id;
	return AiResult::ok(result);
}

// The engine calls a callback such as _frame with arguments. A function that does not declare them never runs.
AiResult _add_function(const GraphEdit &in_edit) {
	const AiResult added = _declare(in_edit, "add_function", false);
	if (added.is_error()) {
		return added;
	}
	const String name = in_edit.args.get_text("name");
	for (const Variant &item : Array(JSON::parse_string(String(in_edit.script->call("find_overrides"))))) {
		const Dictionary callback = item;
		if (String(callback["label"]) == name) {
			return _add_entry(in_edit, name, callback["parameters"]);
		}
	}
	return added;
}

AiResult _bad_type(const String &in_text) {
	return _bad_argument(vformat("%s is not a type name. The names are %s.", in_text, String(", ").join(AiGraphShapes::list_type_names())));
}

Dictionary _find_variable(const GraphEdit &in_edit, const String &in_name_arg) {
	for (const Variant &variable : Array(_read_document(in_edit.script)["variables"])) {
		if (String(Dictionary(variable)["name"]) == in_name_arg) {
			return variable;
		}
	}
	return Dictionary();
}

// The variable as it is now, or that it was removed.
AiResult _variable_result(const GraphEdit &in_edit, Error in_error_arg, const String &in_name_arg) {
	if (in_error_arg != OK) {
		return _refuse(in_error_arg);
	}
	const Dictionary variable = _find_variable(in_edit, in_name_arg);
	Dictionary result;
	if (variable.is_empty()) {
		result["removed"] = in_name_arg;
	} else {
		result["variable"] = AiGraphShapes::shape_variable(variable);
	}
	return AiResult::ok(result);
}

AiResult _typed_variable(const GraphEdit &in_edit, const StringName &in_method) {
	AiResult failure = _need(in_edit, { "name", "type" });
	const int type = AiGraphShapes::find_type(in_edit.args.get_text("type"));
	if (!failure.is_error() && type < 0) {
		failure = _bad_type(in_edit.args.get_text("type"));
	}
	if (failure.is_error()) {
		return failure;
	}
	const String name = in_edit.args.get_text("name");
	return _variable_result(in_edit, in_edit.run(in_method, Array{ name, type }), name);
}

AiResult _named_variable(const GraphEdit &in_edit, const StringName &in_method, bool in_rename) {
	const AiResult missing = in_rename ? _need(in_edit, { "name", "new_name" }) : _need(in_edit, { "name" });
	if (missing.is_error()) {
		return missing;
	}
	const String name = in_edit.args.get_text("name");
	const String shown = in_rename ? in_edit.args.get_text("new_name") : name;
	return _variable_result(in_edit, in_rename ? in_edit.run(in_method, Array{ name, shown }) : in_edit.run(in_method, Array{ name }), shown);
}

AiResult _set_default(const GraphEdit &in_edit) {
	const AiResult missing = _need(in_edit, { "name", "value" });
	if (missing.is_error()) {
		return missing;
	}
	const String name = in_edit.args.get_text("name");
	const Dictionary variable = _find_variable(in_edit, name);
	String text;
	if (!_value_text(in_edit.args.get_raw("value"), _get_use(variable.get("type", Variant::VARIANT_MAX)), text)) {
		return _bad_value("value");
	}
	return _variable_result(in_edit, in_edit.run("set_variable_default", Array{ name, text }), name);
}

AiResult _set_exported(const GraphEdit &in_edit) {
	const AiResult missing = _need(in_edit, { "name" });
	if (missing.is_error()) {
		return missing;
	}
	const String name = in_edit.args.get_text("name");
	return _variable_result(in_edit, in_edit.run("set_variable_exported", Array{ name, in_edit.args.get_flag("exported", true) }), name);
}

AiResult _set_info(const GraphEdit &in_edit) {
	const AiResult missing = _need(in_edit, { "name" });
	if (missing.is_error()) {
		return missing;
	}
	const String name = in_edit.args.get_text("name");
	const Dictionary variable = _find_variable(in_edit, name);
	const String category = in_edit.args.get_text("category", variable.get("category", String()));
	const String description = in_edit.args.get_text("description", variable.get("description", String()));
	return _variable_result(in_edit, in_edit.run("set_variable_info", Array{ name, category, description }), name);
}

// Each argument of a signal needs a name and a type name. The engine reads the list as Variant text.
AiResult _read_signal_arguments(const GraphEdit &in_edit, String &out_text) {
	Array list;
	for (const Variant &item : in_edit.args.get_array("arguments")) {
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
	out_text = JSON::stringify(list);
	return AiResult::ok();
}

AiResult _set_signal_arguments(const GraphEdit &in_edit) {
	AiResult failure = _need(in_edit, { "name", "arguments" });
	String text;
	if (!failure.is_error()) {
		failure = _read_signal_arguments(in_edit, text);
	}
	if (failure.is_error()) {
		return failure;
	}
	const String name = in_edit.args.get_text("name");
	const Error error = in_edit.run("set_signal_arguments", Array{ name, text });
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
	{ "add", _add_function },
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
AiResult _resolve_function(const Ref<Resource> &in_script, const String &in_given, String &out_function) {
	const Array functions = _read_document(in_script)["functions"];
	if (functions.is_empty()) {
		return AiResult::fail("not_found", "The script has no function. Add one with graph_function.");
	}
	out_function = in_given.is_empty() ? String(Dictionary(functions[0])["name"]) : in_given;
	if (_find_function(_read_document(in_script), out_function).is_empty()) {
		return AiResult::fail("not_found", vformat("There is no function %s. The script has %s.", out_function, _join_names(functions, "name")));
	}
	return AiResult::ok();
}

String _get_path_problem(const String &in_path) {
	if (!AiPath::get_problem(in_path).is_empty() || in_path.get_extension() != "ograph") {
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

const GraphAction *_find_action(const AiGraphTools::ActionList &in_actions, const String &in_name_arg) {
	for (int i = 0; i < in_actions.count; i++) {
		if (in_name_arg == in_actions.items[i].name) {
			return &in_actions.items[i];
		}
	}
	return nullptr;
}

Vector<String> _list_action_names(const AiGraphTools::ActionList &in_actions) {
	Vector<String> names;
	for (int i = 0; i < in_actions.count; i++) {
		names.push_back(in_actions.items[i].name);
	}
	return names;
}

// A refused edit changed nothing, but a later one of the same call may fail after an earlier one went in.
AiResult _apply(const GraphAction &in_action_arg, const GraphEdit &in_edit) {
	const String before = in_edit.script->call("get_snapshot");
	const AiResult result = in_action_arg.run(in_edit);
	if (result.is_error() && String(in_edit.script->call("get_snapshot")) != before) {
		in_edit.script->call("restore_snapshot", before);
	}
	return result;
}

} //namespace

Ref<Resource> AiGraphTools::_open(const String &in_path, AiResult &out_failure) {
	const String problem = _get_path_problem(in_path);
	if (!problem.is_empty()) {
		out_failure = _bad_argument(problem);
		return Ref<Resource>();
	}
	if (open.has(in_path)) {
		return open[in_path];
	}
	if (!ResourceLoader::exists(in_path)) {
		out_failure = AiResult::fail("not_found", vformat("There is no graph script at %s. graph_list shows the ones the project has.", in_path));
		return Ref<Resource>();
	}
	Ref<Resource> script = ResourceLoader::load(in_path);
	if (script.is_null() || !script->is_class("GraphScript")) {
		out_failure = _bad_argument(vformat("%s is not a graph script.", in_path));
		return Ref<Resource>();
	}
	open.insert(in_path, script);
	return script;
}

// The file system and an editor tab on the file are told, so the tab does not ask about a change it already has.
Error AiGraphTools::_write(const Ref<Resource> &in_script, const String &in_path) {
	const Error error = ResourceSaver::save(in_script, in_path);
	if (error == OK && hooks.on_written) {
		hooks.on_written(in_path);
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

AiResult AiGraphTools::_create(const AiArgs &in_args) {
	const String path = in_args.get_text("path");
	const String base_type = in_args.get_text("base_type");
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

AiResult AiGraphTools::_read(const AiArgs &in_args) {
	AiResult failure = AiResult::ok();
	const Ref<Resource> script = _open(in_args.get_text("path"), failure);
	if (failure.is_error()) {
		return failure;
	}
	const Dictionary document = _read_document(script);
	Dictionary result = AiGraphShapes::shape_summary(document);
	if (in_args.has("function")) {
		const String name = in_args.get_text("function");
		const Dictionary function = _find_function(document, name);
		if (function.is_empty()) {
			return AiResult::fail("not_found", vformat("There is no function %s. The script has %s.", name, _join_names(document["functions"], "name")));
		}
		result["function"] = AiGraphShapes::shape_function(function);
	}
	return AiResult::ok(result);
}

AiResult AiGraphTools::_find(const AiArgs &in_args) {
	AiResult failure = AiResult::ok();
	const Ref<Resource> script = _open(in_args.get_text("path"), failure);
	if (failure.is_error()) {
		return failure;
	}
	const String side = in_args.get_text("side", "none");
	int type = 0;
	if (in_args.has("type")) {
		type = AiGraphShapes::find_type(in_args.get_text("type"));
		if (type < 0) {
			return _bad_type(in_args.get_text("type"));
		}
	}
	const Array found = JSON::parse_string(String(script->callv("find_steps", Array{ in_args.get_text("text"), side == "none" ? String() : side, type, in_args.get_text("sort", "flow") })));
	Array shown;
	for (int i = 0; i < found.size() && i < SEARCH_LIMIT; i++) {
		shown.push_back(AiGraphShapes::shape_entry(found[i]));
	}
	Dictionary result;
	result["total"] = found.size();
	result["steps"] = shown;
	return AiResult::ok(result);
}

AiResult AiGraphTools::_check(const AiArgs &in_args) {
	AiResult failure = AiResult::ok();
	const Ref<Resource> script = _open(in_args.get_text("path"), failure);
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

AiResult AiGraphTools::_save(const AiArgs &in_args) {
	AiResult failure = AiResult::ok();
	const String path = in_args.get_text("path");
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

AiResult AiGraphTools::_edit(const AiArgs &in_args, const ActionList &in_actions) {
	const String name = in_args.get_text("action");
	const GraphAction *action = _find_action(in_actions, name);
	if (action == nullptr) {
		return _bad_argument(vformat("There is no action %s. The actions are %s.", name, String(", ").join(_list_action_names(in_actions))));
	}
	AiResult failure = AiResult::ok();
	const Ref<Resource> script = _open(in_args.get_text("path"), failure);
	String function;
	if (!failure.is_error() && in_actions.needs_function) {
		failure = _resolve_function(script, in_args.get_text("function"), function);
	}
	if (failure.is_error()) {
		return failure;
	}
	const AiResult result = _apply(*action, GraphEdit{ script, function, in_args });
	const String path = in_args.get_text("path");
	if (!result.is_error() && in_args.get_flag("save") && _write(script, path) != OK) {
		return AiResult::fail("io", vformat("The edit was made, but the script could not be written to %s.", path));
	}
	return result;
}

void AiGraphTools::_add_editing(AiCatalogue &in_catalogue, const AiTool &in_head, const ActionList &in_actions) {
	AiTool tool = in_head;
	tool.args = Vector<AiArg>();
	tool.args.push_back(AiArg::text("path", "The graph script's path under res://, ending in .ograph."));
	if (in_actions.needs_function) {
		tool.args.push_back(AiArg::text("function", "The function the edit applies to. The first one when left out.").optional());
	}
	tool.args.push_back(AiArg::text("action", "What to do.").with_choices(_list_action_names(in_actions)));
	for (const AiArg &arg : in_head.args) {
		tool.args.push_back(arg);
	}
	tool.args.push_back(AiArg::flag("save", "Write the script to its file after the edit. False when left out.").optional());
	tool.run = [this, in_actions](const AiArgs &in_args) { return _edit(in_args, in_actions); };
	in_catalogue.add(tool);
}

void AiGraphTools::add_tools(AiCatalogue &in_catalogue) {
	const auto path_arg = []() { return AiArg::text("path", "The graph script's path under res://, ending in .ograph."); };
	const auto name_arg = []() { return AiArg::text("name", "The name the action works on.").optional(); };
	const auto new_name_arg = []() { return AiArg::text("new_name", "The new name, for rename.").optional(); };

	in_catalogue.add({ "graph_list", "Lists the graph scripts of the project by path.", {}, AiKind::READ, [this](const AiArgs &a) { return _list(a); } });
	in_catalogue.add({ "graph_create", "Writes a new, empty graph script that extends a class, such as Entity3D. Add a function with graph_function before steps.", { path_arg(), AiArg::text("base_type", "The class the script extends. The classes tool lists them.") }, AiKind::WRITES_FILE, [this](const AiArgs &a) { return _create(a); } });
	in_catalogue.add({ "graph_read", "Reads a graph script: its base class, variables, signals and the name and step count of each function. Give a function to read its steps with their named ports, parameters and wires.", { path_arg(), AiArg::text("function", "The function whose steps and wires to read.").optional() }, AiKind::READ, [this](const AiArgs &a) { return _read(a); } });
	in_catalogue.add({ "graph_steps_find", "Searches the steps a function can have, by text. Say which side of a wire you hold to list only steps that fit it: output when you hold an output port and need a step to wire it into, input for a step that feeds an input port. A method, property or signal of a class acts on the script's own entity, or on the engine's one object of that class, such as Input. Wire its target to act on another object.", { path_arg(), AiArg::text("text", "Part of the step's label. Every step when left out.").optional(), AiArg::text("side", "The side of the wire you hold. none when left out.").with_choices({ "none", "input", "output" }).optional(), AiArg::text("type", "The type of the value on the wire you hold. Any when left out.").with_choices(AiGraphShapes::list_type_names()).optional(), AiArg::text("sort", "Whether the wire carries the order steps run in or a value. flow when left out.").with_choices({ "flow", "data" }).optional() }, AiKind::READ, [this](const AiArgs &a) { return _find(a); } });
	in_catalogue.add({ "graph_check", "Asks the engine whether the script compiles. Answers every problem with its function and step, and the warnings. Call it after a run of edits.", { path_arg() }, AiKind::READ, [this](const AiArgs &a) { return _check(a); } });
	in_catalogue.add({ "graph_save", "Writes the open script to its file. Edits stay in memory until this runs or an edit asks to save.", { path_arg() }, AiKind::WRITES_FILE, [this](const AiArgs &a) { return _save(a); } });

	static const ActionList step_actions = { STEP_ACTIONS, int(std::size(STEP_ACTIONS)), true };
	static const ActionList wire_actions = { WIRE_ACTIONS, int(std::size(WIRE_ACTIONS)), true };
	static const ActionList function_actions = { FUNCTION_ACTIONS, int(std::size(FUNCTION_ACTIONS)), false };
	static const ActionList variable_actions = { VARIABLE_ACTIONS, int(std::size(VARIABLE_ACTIONS)), false };
	static const ActionList signal_actions = { SIGNAL_ACTIONS, int(std::size(SIGNAL_ACTIONS)), false };

	_add_editing(in_catalogue, { "graph_step", "Adds, removes, moves or changes a step of a function. add takes a kind, optional x and y, and optional parameters, and answers the step with its ports. It takes the parameters of a step from graph_steps_find as they are. Parameters are Variant text such as 2.5 or Vector2(1, 2). Plain text for a parameter that can hold text, such as a name or what print shows, is quoted for you. set changes one parameter. pins sets how many pins a growing step has. A function's arguments, locals, returns and description are the parameters of its entry step.", { AiArg::text("kind", "The step kind, for add. graph_steps_find lists kinds.").optional(), AiArg::whole("id", "The step's id, for remove, move, set and pins.").optional(), AiArg::number("x", "The step's x, for add and move. New steps go right of the others when left out.").optional(), AiArg::number("y", "The step's y, for add and move.").optional(), AiArg::object("parameters", "Parameter names mapped to values, for add.").optional(), AiArg::text("parameter", "The parameter's name, for set.").optional(), AiArg::any("value", "The new value, for set. A number or true or false is also taken.").optional(), AiArg::whole("count", "The number of pins, for pins.").optional() }, AiKind::GRAPH, nullptr }, step_actions);
	_add_editing(in_catalogue, { "graph_wire", "Connects or disconnects two ports. A port is its name or its index, both as graph_read shows them. A flow wire sets the order steps run in. A data wire carries a value. An input takes one wire.", { AiArg::whole("from_step", "The id of the step the wire leaves.").optional(), AiArg::any("from_port", "The output port's name or index.").optional(), AiArg::whole("to_step", "The id of the step the wire enters.").optional(), AiArg::any("to_port", "The input port's name or index.").optional() }, AiKind::GRAPH, nullptr }, wire_actions);
	_add_editing(in_catalogue, { "graph_function", "Adds, removes or renames a function. A new function has no steps. Add a step of the kind entry so it can run and take arguments. A function added with an engine callback's name, such as _frame, already has its entry step.", { name_arg(), new_name_arg() }, AiKind::GRAPH, nullptr }, function_actions);
	_add_editing(in_catalogue, { "graph_variable", "Adds, removes or changes a variable. default is Variant text, and plain text for a String variable is quoted for you. exported shows the variable in the Inspector.", { name_arg(), new_name_arg(), AiArg::text("type", "The type, for add and type.").with_choices(AiGraphShapes::list_type_names()).optional(), AiArg::any("value", "The default, for default.").optional(), AiArg::flag("exported", "Whether it shows in the Inspector, for exported. True when left out.").optional(), AiArg::text("category", "The Inspector group, for info.").optional(), AiArg::text("description", "The text shown on hover, for info.").optional() }, AiKind::GRAPH, nullptr }, variable_actions);

	Dictionary argument;
	argument["type"] = "object";
	_add_editing(in_catalogue, { "graph_signal", "Adds, removes or renames a signal, or sets the arguments it carries.", { name_arg(), new_name_arg(), AiArg::array("arguments", "The arguments, for arguments, each with a name and a type name such as Float.").with_items(argument).optional() }, AiKind::GRAPH, nullptr }, signal_actions);
}
