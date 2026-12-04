/**************************************************************************/
/*  variant_type_rules.cpp                                                */

#include "core/variant/variant.h"

// A set of variant types is a mask with one bit for each type.
namespace variant_type_rules {

static_assert(Variant::VARIANT_MAX <= 64, "The type masks have 64 bits.");

template <typename... Types>
constexpr uint64_t types(Types... in_types) {
	return (0ULL | ... | (1ULL << in_types));
}

constexpr uint64_t PACKED_ARRAYS = types(Variant::PACKED_BYTE_ARRAY, Variant::PACKED_INT32_ARRAY, Variant::PACKED_INT64_ARRAY,
		Variant::PACKED_FLOAT32_ARRAY, Variant::PACKED_FLOAT64_ARRAY, Variant::PACKED_STRING_ARRAY, Variant::PACKED_VECTOR2_ARRAY,
		Variant::PACKED_VECTOR3_ARRAY, Variant::PACKED_COLOR_ARRAY, Variant::PACKED_VECTOR4_ARRAY);

// The types that convert to a type, besides itself and nil.
constexpr uint64_t sources_of(Variant::Type in_to) {
	switch (in_to) {
		case Variant::BOOL:
			return types(Variant::INT, Variant::FLOAT, Variant::STRING);
		case Variant::INT:
			return types(Variant::BOOL, Variant::FLOAT, Variant::STRING);
		case Variant::FLOAT:
			return types(Variant::BOOL, Variant::INT, Variant::STRING);
		case Variant::VECTOR2:
			return types(Variant::VECTOR2I);
		case Variant::VECTOR2I:
			return types(Variant::VECTOR2);
		case Variant::RECT2:
			return types(Variant::RECT2I);
		case Variant::RECT2I:
			return types(Variant::RECT2);
		case Variant::VECTOR3:
			return types(Variant::VECTOR3I);
		case Variant::VECTOR3I:
			return types(Variant::VECTOR3);
		case Variant::VECTOR4:
			return types(Variant::VECTOR4I);
		case Variant::VECTOR4I:
			return types(Variant::VECTOR4);
		case Variant::TRANSFORM2D:
			return types(Variant::TRANSFORM3D);
		case Variant::QUATERNION:
			return types(Variant::BASIS);
		case Variant::BASIS:
			return types(Variant::QUATERNION);
		case Variant::TRANSFORM3D:
			return types(Variant::TRANSFORM2D, Variant::QUATERNION, Variant::BASIS, Variant::PROJECTION);
		case Variant::PROJECTION:
			return types(Variant::TRANSFORM3D);
		case Variant::COLOR:
			return types(Variant::STRING, Variant::INT);
		case Variant::RID:
			return types(Variant::OBJECT);
		case Variant::STRING_NAME:
		case Variant::ENTITY_PATH:
			return types(Variant::STRING);
		case Variant::ARRAY:
			return PACKED_ARRAYS;
		default:
			return (types(in_to) & PACKED_ARRAYS) ? types(Variant::ARRAY) : 0;
	}
}

// Strict conversion never reads numbers out of text, and only names become text.
constexpr uint64_t strict_sources_of(Variant::Type in_to) {
	switch (in_to) {
		case Variant::BOOL:
		case Variant::INT:
		case Variant::FLOAT:
			return sources_of(in_to) & ~types(Variant::STRING);
		case Variant::STRING:
			return types(Variant::ENTITY_PATH, Variant::STRING_NAME);
		default:
			return sources_of(in_to);
	}
}

bool contains(uint64_t in_set, Variant::Type in_type) {
	return uint32_t(in_type) < Variant::VARIANT_MAX && ((in_set >> in_type) & 1);
}

} // namespace variant_type_rules

bool Variant::can_convert(Variant::Type in_type_from, Variant::Type in_type_to) {
	// Everything converts to itself and to nil. Nil converts only to an object.
	if (in_type_from == in_type_to || in_type_to == NIL) {
		return true;
	}
	if (in_type_from == NIL) {
		return in_type_to == OBJECT;
	}
	// Every value has a text form, but an object is not turned into text by itself.
	if (in_type_to == STRING) {
		return in_type_from != OBJECT;
	}
	const bool is_known = uint32_t(in_type_to) < VARIANT_MAX;
	return is_known && variant_type_rules::contains(variant_type_rules::sources_of(in_type_to), in_type_from);
}

bool Variant::can_convert_strict(Variant::Type in_type_from, Variant::Type in_type_to) {
	if (in_type_from == in_type_to || in_type_to == NIL) {
		return true;
	}
	if (in_type_from == NIL) {
		return in_type_to == OBJECT;
	}
	const bool is_known = uint32_t(in_type_to) < VARIANT_MAX;
	return is_known && variant_type_rules::contains(variant_type_rules::strict_sources_of(in_type_to), in_type_from);
}

String Variant::get_type_name(Variant::Type in_type_arg) {
	// In the order of Variant::Type.
	static const char *const TYPE_NAMES[] = {
		"Nil", "bool", "int", "float", "String",
		"Vector2", "Vector2i", "Rect2", "Rect2i", "Vector3", "Vector3i", "Transform2D", "Vector4", "Vector4i",
		"Plane", "Quaternion", "AABB", "Basis", "Transform3D", "Projection",
		"Color", "StringName", "EntityPath", "RID", "Object", "Callable", "Signal", "Dictionary", "Array",
		"PackedByteArray", "PackedInt32Array", "PackedInt64Array", "PackedFloat32Array", "PackedFloat64Array",
		"PackedStringArray", "PackedVector2Array", "PackedVector3Array", "PackedColorArray", "PackedVector4Array"
	};
	static_assert(sizeof(TYPE_NAMES) / sizeof(TYPE_NAMES[0]) == VARIANT_MAX, "Every type needs a name.");
	return uint32_t(in_type_arg) < VARIANT_MAX ? TYPE_NAMES[in_type_arg] : "";
}
