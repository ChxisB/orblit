/**************************************************************************/
/*  ai_graph_shapes.h                                                     */

#pragma once

#include "core/containers/vector.h"
#include "core/string/ustring.h"
#include "core/variant/array.h"
#include "core/variant/dictionary.h"
#include "core/variant/variant.h"

// Writes the parts of a graph script document as the JSON an assistant reads. A type is its name and a wire names
// its ports, so what a read shows can be given back to a wire tool as it is.
namespace AiGraphShapes {

// The names of the Variant types, in type order. Type 0 is a value of any kind.
Vector<String> list_type_names();
// "Type N" for a number that is no type.
String get_type_name(int p_type);
// The number of a type name with the case ignored, or -1.
int find_type(const String &p_name);

// The base class, variables, signals, and the name and step count of each function.
Dictionary shape_summary(const Dictionary &p_document);
// One function with its steps, wires and frames.
Dictionary shape_function(const Dictionary &p_function);
Dictionary shape_step(const Dictionary &p_step);
// A step a function could have, as the step search lists it.
Dictionary shape_entry(const Dictionary &p_entry);
Dictionary shape_variable(const Dictionary &p_variable);
Dictionary shape_wire(const Dictionary &p_function, const Dictionary &p_wire);

// Every reason the script does not compile: its own error, each function's and each step's.
Array list_problems(const Dictionary &p_document);

// The step of a function with this id, or an empty dictionary.
Dictionary find_step(const Dictionary &p_function, int p_id);

} //namespace AiGraphShapes
