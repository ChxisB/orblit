/**************************************************************************/
/*  debug_adapter_variables.h                                             */

#pragma once

#include "core/containers/vector.h"
#include "core/variant/variant.h"

// How a value from the running project opens up in a client's variables view.
namespace DebugAdapterVariables {

struct Row {
	String name;
	String type;
	String text;
	// Opens into its own rows when it has any. Nil when there is nothing to open.
	Variant child;
};

// Objects are not listed here: their properties have to be asked for first.
[[nodiscard]] bool has_rows(Variant::Type p_type);

// The rows under a value for which has_rows() is true.
[[nodiscard]] Vector<Row> list_rows(const Variant &p_value);

} // namespace DebugAdapterVariables
