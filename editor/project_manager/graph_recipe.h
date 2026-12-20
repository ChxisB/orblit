/**************************************************************************/
/*  graph_recipe.h                                                        */

#pragma once

#include "core/math/vector2i.h"
#include "core/object/script_language.h"
#include "core/variant/dictionary.h"

// Writes a graph script for a project template, step by step. The script is
// called by name, so the editor does not link the graph script module. A step
// that is refused is printed and remembered, and get_error reports it.
class GraphRecipe {
	Ref<Script> script;
	String function;
	int next_id = 0;
	Error error = OK;

	void call(const StringName &in_method, const Array &in_args);

public:
	// Holds no script in a build without the graph script module.
	explicit GraphRecipe(const StringName &in_base_type);

	const Ref<Script> &get_script() const { return script; }
	Error get_error() const { return error; }

	void add_variable(const String &in_name_arg, Variant::Type in_type);
	// Later steps go into this function.
	void add_function(const String &in_name_arg);
	// Places a step at a column and row of the canvas and returns its id.
	int add_step(const String &in_kind, const Point2i &in_cell, const Dictionary &in_parameters = Dictionary());
	void wire(int in_from, int in_from_port, int in_to, int in_to_port);
	// Saves into the project folder and gives the script its `res://` path.
	Error save(const String &in_dir_arg, const String &in_file);
};
