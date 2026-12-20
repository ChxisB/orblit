/**************************************************************************/
/*  graph_recipe.cpp                                                      */

#include "graph_recipe.h"

#include "core/io/resource_saver.h"
#include "core/object/class_registry.h"
#include "core/variant/variant_parser.h"

namespace {

constexpr int COLUMN_WIDTH = 300;
constexpr int ROW_HEIGHT = 170;

} // namespace

Dictionary GraphRecipe::with(const char *in_key, const Variant &in_value) {
	Dictionary parameters;
	parameters[in_key] = in_value;
	return parameters;
}

Dictionary GraphRecipe::method_of(const char *in_class, const char *in_method) {
	Dictionary parameters;
	parameters["class"] = in_class;
	parameters["method"] = in_method;
	return parameters;
}

Dictionary GraphRecipe::property_of(const char *in_class, const char *in_property) {
	Dictionary parameters;
	parameters["class"] = in_class;
	parameters["property"] = in_property;
	return parameters;
}

Dictionary GraphRecipe::pressed(const char *in_action) {
	Dictionary parameters;
	parameters["action"] = in_action;
	parameters["state"] = "just_pressed";
	return parameters;
}

Dictionary GraphRecipe::taking(const char *in_name_arg, Variant::Type in_type) {
	Dictionary argument;
	argument["name"] = in_name_arg;
	argument["type"] = int(in_type);
	return with("arguments", Array{ argument });
}

GraphRecipe::GraphRecipe(const StringName &in_base_type) {
	if (ClassRegistry::can_instantiate("GraphScript")) {
		script = Ref<Script>(Object::cast_to<Script>(ClassRegistry::instantiate("GraphScript")));
		script->call("set_base_type", String(in_base_type));
	} else {
		error = ERR_UNAVAILABLE;
	}
}

void GraphRecipe::call(const StringName &in_method, const Array &in_args) {
	if (script.is_null()) {
		return;
	}
	const Error result = Error(int(script->callv(in_method, in_args)));
	if (result != OK) {
		PRINT_ERROR(vformat("The template's graph refused %s in '%s', step %d: %s.", in_method, function, next_id, error_names[result]));
		error = result;
	}
}

void GraphRecipe::add_variable(const String &in_name_arg, Variant::Type in_type) {
	call("add_variable", Array{ in_name_arg, int(in_type) });
}

void GraphRecipe::add_function(const String &in_name_arg) {
	function = in_name_arg;
	next_id = 0;
	call("add_function", Array{ in_name_arg });
}

int GraphRecipe::add_step(const String &in_kind, const Point2i &in_cell, const Dictionary &in_parameters) {
	const int id = ++next_id;
	call("add_step", Array{ function, id, in_kind });
	for (const Variant &name : in_parameters.keys()) {
		// The count of extra sockets has its own call, because it changes the shape of the step.
		if (name == Variant("pins")) {
			call("set_step_pins", Array{ function, id, in_parameters[name] });
			continue;
		}
		String text;
		VariantWriter::write_to_string(in_parameters[name], text);
		call("set_step_parameter", Array{ function, id, name, text });
	}
	call("move_step", Array{ function, id, in_cell.x * COLUMN_WIDTH, in_cell.y * ROW_HEIGHT });
	return id;
}

void GraphRecipe::wire(int in_from, int in_from_port, int in_to, int in_to_port) {
	call("connect_steps", Array{ function, in_from, in_from_port, in_to, in_to_port });
}

int GraphRecipe::add_value(const String &in_kind, const Point2i &in_cell, const Dictionary &in_parameters, std::initializer_list<int> in_sources) {
	const int id = add_step(in_kind, in_cell, in_parameters);
	int port = 0;
	for (const int source : in_sources) {
		if (source != 0) {
			wire(source, 0, id, port);
		}
		port++;
	}
	return id;
}

int GraphRecipe::add_action(const String &in_kind, const Point2i &in_cell, const Dictionary &in_parameters, std::initializer_list<int> in_sources) {
	const int id = add_step(in_kind, in_cell, in_parameters);
	int port = 1;
	for (const int source : in_sources) {
		if (source != 0) {
			wire(source, 0, id, port);
		}
		port++;
	}
	return id;
}

Error GraphRecipe::save(const String &in_dir_arg, const String &in_file) {
	RETURN_VALUE_IF(error != OK, error);
	script->set_path("res://" + in_file, true);
	return ResourceSaver::save(script, in_dir_arg.path_join(in_file));
}
