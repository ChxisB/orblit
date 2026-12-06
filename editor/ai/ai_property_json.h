/**************************************************************************/
/*  ai_property_json.h                                                    */

#pragma once

#include "core/variant/variant.h"

// Turns property values to JSON values and back. A vector is an array of its parts and a colour is an array of
// red, green, blue and alpha. Only the kinds that can be written as plain JSON can be set.
namespace AiPropertyJson {

// A value as the JSON a client reads. A kind with no plain form is its text.
Variant to_json(const Variant &p_value);

bool can_set(Variant::Type p_type);

// The value for a property of this type. Null when the JSON does not fit, and then r_problem says what the property takes.
Variant from_json(Variant::Type p_type, const Variant &p_json, String &r_problem);

} // namespace AiPropertyJson
