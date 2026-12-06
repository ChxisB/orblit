/**************************************************************************/
/*  ai_property_json.cpp                                                  */

#include "ai_property_json.h"

#include "core/math/color.h"
#include "core/math/vector2.h"
#include "core/math/vector2i.h"
#include "core/math/vector3.h"
#include "core/math/vector3i.h"
#include "core/math/vector4.h"
#include "core/variant/array.h"

namespace AiPropertyJson {

namespace {

bool _is_number(const Variant &in_value) {
	return in_value.get_type() == Variant::INT || in_value.get_type() == Variant::FLOAT;
}

// The parts as numbers, or an empty array when the JSON is not an array of that many numbers.
Vector<double> _get_parts(const Variant &in_json, int in_count) {
	Vector<double> parts;
	if (in_json.get_type() != Variant::ARRAY) {
		return parts;
	}
	const Array array = in_json;
	if (array.size() != in_count) {
		return parts;
	}
	for (const Variant &part : array) {
		if (!_is_number(part)) {
			return Vector<double>();
		}
		parts.push_back(part);
	}
	return parts;
}

const char *_get_takes(Variant::Type in_type_arg) {
	switch (in_type_arg) {
		case Variant::BOOL:
			return "true or false";
		case Variant::INT:
			return "a whole number";
		case Variant::FLOAT:
			return "a number";
		case Variant::VECTOR2:
		case Variant::VECTOR2I:
			return "an array [x, y]";
		case Variant::VECTOR3:
		case Variant::VECTOR3I:
			return "an array [x, y, z]";
		case Variant::VECTOR4:
			return "an array [x, y, z, w]";
		case Variant::COLOR:
			return "an array [r, g, b, a] of four numbers";
		default:
			return "a string";
	}
}

bool _is_vector_type(Variant::Type in_type_arg) {
	return in_type_arg == Variant::VECTOR2 || in_type_arg == Variant::VECTOR2I || in_type_arg == Variant::VECTOR3 || in_type_arg == Variant::VECTOR3I || in_type_arg == Variant::VECTOR4 || in_type_arg == Variant::COLOR;
}

int _get_part_count(Variant::Type in_type_arg) {
	if (in_type_arg == Variant::COLOR || in_type_arg == Variant::VECTOR4) {
		return 4;
	}
	return in_type_arg == Variant::VECTOR3 || in_type_arg == Variant::VECTOR3I ? 3 : 2;
}

// Null when the JSON does not fit the type.
Variant _parse_scalar(Variant::Type in_type_arg, const Variant &in_json) {
	const Variant::Type given = in_json.get_type();
	if (in_type_arg == Variant::BOOL && given == Variant::BOOL) {
		return in_json;
	}
	if (in_type_arg == Variant::INT && _is_number(in_json) && Math::floor(double(in_json)) == double(in_json)) {
		return int64_t(in_json);
	}
	if (in_type_arg == Variant::FLOAT && _is_number(in_json)) {
		return double(in_json);
	}
	if (in_type_arg == Variant::STRING && given == Variant::STRING) {
		return in_json;
	}
	if (in_type_arg == Variant::STRING_NAME && given == Variant::STRING) {
		return StringName(String(in_json));
	}
	return Variant();
}

Variant _parse_vector(Variant::Type in_type_arg, const Variant &in_json) {
	const Vector<double> parts = _get_parts(in_json, _get_part_count(in_type_arg));
	if (parts.is_empty()) {
		return Variant();
	}
	switch (in_type_arg) {
		case Variant::VECTOR2:
			return Vector2(parts[0], parts[1]);
		case Variant::VECTOR2I:
			return Vector2i(int(parts[0]), int(parts[1]));
		case Variant::VECTOR3:
			return Vector3(parts[0], parts[1], parts[2]);
		case Variant::VECTOR3I:
			return Vector3i(int(parts[0]), int(parts[1]), int(parts[2]));
		case Variant::VECTOR4:
			return Vector4(parts[0], parts[1], parts[2], parts[3]);
		default:
			return Color(parts[0], parts[1], parts[2], parts[3]);
	}
}

Array _make_array(std::initializer_list<double> in_parts) {
	Array array;
	for (const double part : in_parts) {
		array.push_back(part);
	}
	return array;
}

} // namespace

Variant to_json(const Variant &in_value) {
	switch (in_value.get_type()) {
		case Variant::NIL:
		case Variant::BOOL:
		case Variant::INT:
		case Variant::FLOAT:
		case Variant::STRING:
			return in_value;
		case Variant::STRING_NAME:
			return String(in_value);
		case Variant::VECTOR2: {
			const Vector2 v = in_value;
			return _make_array({ v.x, v.y });
		}
		case Variant::VECTOR2I: {
			const Vector2i v = in_value;
			return _make_array({ double(v.x), double(v.y) });
		}
		case Variant::VECTOR3: {
			const Vector3 v = in_value;
			return _make_array({ v.x, v.y, v.z });
		}
		case Variant::VECTOR3I: {
			const Vector3i v = in_value;
			return _make_array({ double(v.x), double(v.y), double(v.z) });
		}
		case Variant::VECTOR4: {
			const Vector4 v = in_value;
			return _make_array({ v.x, v.y, v.z, v.w });
		}
		case Variant::COLOR: {
			const Color c = in_value;
			return _make_array({ c.r, c.g, c.b, c.a });
		}
		default:
			return String(in_value);
	}
}

bool can_set(Variant::Type in_type_arg) {
	switch (in_type_arg) {
		case Variant::BOOL:
		case Variant::INT:
		case Variant::FLOAT:
		case Variant::STRING:
		case Variant::STRING_NAME:
		case Variant::VECTOR2:
		case Variant::VECTOR2I:
		case Variant::VECTOR3:
		case Variant::VECTOR3I:
		case Variant::VECTOR4:
		case Variant::COLOR:
			return true;
		default:
			return false;
	}
}

Variant from_json(Variant::Type in_type_arg, const Variant &in_json, String &out_problem) {
	out_problem = String();
	const Variant value = _is_vector_type(in_type_arg) ? _parse_vector(in_type_arg, in_json) : _parse_scalar(in_type_arg, in_json);
	if (value.get_type() == Variant::NIL) {
		out_problem = can_set(in_type_arg) ? vformat("It takes %s.", _get_takes(in_type_arg)) : String("It cannot be set with this tool.");
	}
	return value;
}

} // namespace AiPropertyJson
