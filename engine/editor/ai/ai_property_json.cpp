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

bool _is_number(const Variant &p_value) {
	return p_value.get_type() == Variant::INT || p_value.get_type() == Variant::FLOAT;
}

// The parts as numbers, or an empty array when the JSON is not an array of that many numbers.
Vector<double> _get_parts(const Variant &p_json, int p_count) {
	Vector<double> parts;
	if (p_json.get_type() != Variant::ARRAY) {
		return parts;
	}
	const Array array = p_json;
	if (array.size() != p_count) {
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

const char *_get_takes(Variant::Type p_type) {
	switch (p_type) {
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

bool _is_vector_type(Variant::Type p_type) {
	return p_type == Variant::VECTOR2 || p_type == Variant::VECTOR2I || p_type == Variant::VECTOR3 || p_type == Variant::VECTOR3I || p_type == Variant::VECTOR4 || p_type == Variant::COLOR;
}

int _get_part_count(Variant::Type p_type) {
	if (p_type == Variant::COLOR || p_type == Variant::VECTOR4) {
		return 4;
	}
	return p_type == Variant::VECTOR3 || p_type == Variant::VECTOR3I ? 3 : 2;
}

// Null when the JSON does not fit the type.
Variant _parse_scalar(Variant::Type p_type, const Variant &p_json) {
	const Variant::Type given = p_json.get_type();
	if (p_type == Variant::BOOL && given == Variant::BOOL) {
		return p_json;
	}
	if (p_type == Variant::INT && _is_number(p_json) && Math::floor(double(p_json)) == double(p_json)) {
		return int64_t(p_json);
	}
	if (p_type == Variant::FLOAT && _is_number(p_json)) {
		return double(p_json);
	}
	if (p_type == Variant::STRING && given == Variant::STRING) {
		return p_json;
	}
	if (p_type == Variant::STRING_NAME && given == Variant::STRING) {
		return StringName(String(p_json));
	}
	return Variant();
}

Variant _parse_vector(Variant::Type p_type, const Variant &p_json) {
	const Vector<double> parts = _get_parts(p_json, _get_part_count(p_type));
	if (parts.is_empty()) {
		return Variant();
	}
	switch (p_type) {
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

Array _make_array(std::initializer_list<double> p_parts) {
	Array array;
	for (const double part : p_parts) {
		array.push_back(part);
	}
	return array;
}

} // namespace

Variant to_json(const Variant &p_value) {
	switch (p_value.get_type()) {
		case Variant::NIL:
		case Variant::BOOL:
		case Variant::INT:
		case Variant::FLOAT:
		case Variant::STRING:
			return p_value;
		case Variant::STRING_NAME:
			return String(p_value);
		case Variant::VECTOR2: {
			const Vector2 v = p_value;
			return _make_array({ v.x, v.y });
		}
		case Variant::VECTOR2I: {
			const Vector2i v = p_value;
			return _make_array({ double(v.x), double(v.y) });
		}
		case Variant::VECTOR3: {
			const Vector3 v = p_value;
			return _make_array({ v.x, v.y, v.z });
		}
		case Variant::VECTOR3I: {
			const Vector3i v = p_value;
			return _make_array({ double(v.x), double(v.y), double(v.z) });
		}
		case Variant::VECTOR4: {
			const Vector4 v = p_value;
			return _make_array({ v.x, v.y, v.z, v.w });
		}
		case Variant::COLOR: {
			const Color c = p_value;
			return _make_array({ c.r, c.g, c.b, c.a });
		}
		default:
			return String(p_value);
	}
}

bool can_set(Variant::Type p_type) {
	switch (p_type) {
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

Variant from_json(Variant::Type p_type, const Variant &p_json, String &r_problem) {
	r_problem = String();
	const Variant value = _is_vector_type(p_type) ? _parse_vector(p_type, p_json) : _parse_scalar(p_type, p_json);
	if (value.get_type() == Variant::NIL) {
		r_problem = can_set(p_type) ? vformat("It takes %s.", _get_takes(p_type)) : String("It cannot be set with this tool.");
	}
	return value;
}

} // namespace AiPropertyJson
