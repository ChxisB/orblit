/**************************************************************************/
/*  graph_recipe.h                                                        */

#pragma once

#include "core/math/vector2i.h"
#include "core/object/script_language.h"
#include "core/variant/dictionary.h"

#include <initializer_list>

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

	// The parameters of a step, for the kinds the templates use.
	static Dictionary with(const char *in_key, const Variant &in_value);
	static Dictionary method_of(const char *in_class, const char *in_method);
	static Dictionary property_of(const char *in_class, const char *in_property);
	static Dictionary pressed(const char *in_action);
	// The one argument of an entry, such as `delta`.
	static Dictionary taking(const char *in_name_arg, Variant::Type in_type);

	const Ref<Script> &get_script() const { return script; }
	Error get_error() const { return error; }

	void add_variable(const String &in_name_arg, Variant::Type in_type);
	// Later steps go into this function.
	void add_function(const String &in_name_arg);
	// Places a step at a column and row of the canvas and returns its id.
	int add_step(const String &in_kind, const Point2i &in_cell, const Dictionary &in_parameters = Dictionary());
	void wire(int in_from, int in_from_port, int in_to, int in_to_port);
	// A value step, its inputs fed in port order by the first output of each
	// source. A source of 0 leaves that input to its parameter.
	int add_value(const String &in_kind, const Point2i &in_cell, const Dictionary &in_parameters, std::initializer_list<int> in_sources = {});
	// A step that runs. Its data inputs follow the run port.
	int add_action(const String &in_kind, const Point2i &in_cell, const Dictionary &in_parameters, std::initializer_list<int> in_sources = {});
	// Saves into the project folder and gives the script its `res://` path.
	Error save(const String &in_dir_arg, const String &in_file);
};
