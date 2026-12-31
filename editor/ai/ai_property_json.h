/**************************************************************************/
/*  ai_property_json.h                                                    */

#pragma once

#include "core/object/property_info.h"
#include "core/variant/array.h"
#include "core/variant/dictionary.h"
#include "core/variant/variant.h"

class Object;

// Turns property values to JSON values and back. A vector is an array of its parts and a colour is an array of
// red, green, blue and alpha. A resource is its path, or a class to make with its properties. Every other kind is a
// string in the engine's text form, such as "Rect2(0, 0, 4, 4)".
namespace AiPropertyJson {

// A value as the JSON a client reads, which from_json takes back. A resource made in a scene lists the properties that
// are not at their default. What the JSON cannot hold is named under left_out, and from_json refuses such a value, so
// giving it back never loses anything.
Variant to_json(const Variant &in_value);

bool can_set(const PropertyInfo &in_info);

// The properties the inspector would show, each with its name, type, value and hint.
Array describe_properties(Object *in_object);

// The value for a property. out_problem says what the property takes when the JSON does not fit. A null value with no
// problem clears a resource.
Variant from_json(const PropertyInfo &in_info, const Variant &in_json, String &out_problem);

// Sets every value on an object that no scene holds. An empty string, or the first problem, and then nothing was set.
String set_values(Object *in_target, const Dictionary &in_values);

} // namespace AiPropertyJson
