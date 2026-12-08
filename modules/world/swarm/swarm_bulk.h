/**************************************************************************/
/*  swarm_bulk.h                                                          */

#pragma once

#include "swarm_query.h"

#include "core/variant/dictionary.h"

// Moves values between the store and the types a script holds. A script gets whole columns in one call,
// so it pays for a table and not for each mote.
namespace SwarmBulk {

// The Variant type a script passes for a field of this type.
[[nodiscard]] Variant::Type get_held_type(SwarmFieldType in_type_arg);

// The value of one field as a Variant. `in_value` points at the field inside a column.
[[nodiscard]] Variant read_field(SwarmFieldType in_type_arg, const uint8_t *in_value);

// Writes a Variant into one field. Returns false, and prints why, when the Variant is not the type the field holds.
bool write_field(SwarmFieldType in_type_arg, const Variant &in_from, uint8_t *in_value);

// A span as a Dictionary:
//   "count":   the number of motes.
//   "motes":   a PackedInt64Array of their ids.
//   "columns": for each component that has values, its name mapped to a Dictionary of field name to array.
// A tag, and an optional component the table lacks, have no entry. Each array holds one element for each
// mote, except a Transform3D, which takes four Vector3 (the rows of the basis, then the origin).
[[nodiscard]] Dictionary pack(const SwarmSpan &in_span);

// Copies the arrays in `in_columns` back into the span. A field that is missing is left alone. An array of the
// wrong type or length prints why and is skipped, so a script cannot write past a column.
void unpack(const SwarmSpan &in_span, const Dictionary &in_columns);

} // namespace SwarmBulk
