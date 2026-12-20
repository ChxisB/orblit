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

Error GraphRecipe::save(const String &in_dir_arg, const String &in_file) {
	RETURN_VALUE_IF(error != OK, error);
	script->set_path("res://" + in_file, true);
	return ResourceSaver::save(script, in_dir_arg.path_join(in_file));
}
