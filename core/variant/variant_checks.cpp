/**************************************************************************/
/*  variant_checks.cpp                                                    */

#include "core/object/class_descriptor.h"
#include "core/variant/variant.h"

template <typename T>
void Variant::_reset_stored() {
	*reinterpret_cast<T *>(_data._mem) = T();
}

bool Variant::is_zero() const {
	switch (type) {
		case NIL:
			return true;
		case BOOL:
			return !_data._bool;
		case INT:
			return _data._int == 0;
		case FLOAT:
			return _data._float == 0;
		case STRING:
			return _stored<String>() == String();
		case VECTOR2:
			return _stored<Vector2>() == Vector2();
		case VECTOR2I:
			return _stored<Vector2i>() == Vector2i();
		case RECT2:
			return _stored<Rect2>() == Rect2();
		case RECT2I:
			return _stored<Rect2i>() == Rect2i();
		case VECTOR3:
			return _stored<Vector3>() == Vector3();
		case VECTOR3I:
			return _stored<Vector3i>() == Vector3i();
		case VECTOR4:
			return _stored<Vector4>() == Vector4();
		case VECTOR4I:
			return _stored<Vector4i>() == Vector4i();
		case PLANE:
			return _stored<Plane>() == Plane();
		case QUATERNION:
			return _stored<Quaternion>() == Quaternion();
		case COLOR:
			return _stored<Color>() == Color();
		case TRANSFORM2D:
			return *_data._transform2d == Transform2D();
		case AABB:
			return *_data._aabb == ::AABB();
		case BASIS:
			return *_data._basis == Basis();
		case TRANSFORM3D:
			return *_data._transform3d == Transform3D();
		case PROJECTION:
			return *_data._projection == Projection();
		case RID:
			return _stored<::RID>() == ::RID();
		case OBJECT:
			return get_validated_object() == nullptr;
		case STRING_NAME:
			return _stored<StringName>() == StringName();
		case ENTITY_PATH:
			return _stored<EntityPath>().is_empty();
		case CALLABLE:
			return _stored<Callable>().is_null();
		case SIGNAL:
			return _stored<Signal>().is_null();
		case DICTIONARY:
			return _stored<Dictionary>().is_empty();
		case ARRAY:
			return _stored<Array>().is_empty();
		case PACKED_BYTE_ARRAY:
			return _packed<uint8_t>().is_empty();
		case PACKED_INT32_ARRAY:
			return _packed<int32_t>().is_empty();
		case PACKED_INT64_ARRAY:
			return _packed<int64_t>().is_empty();
		case PACKED_FLOAT32_ARRAY:
			return _packed<float>().is_empty();
		case PACKED_FLOAT64_ARRAY:
			return _packed<double>().is_empty();
		case PACKED_STRING_ARRAY:
			return _packed<String>().is_empty();
		case PACKED_VECTOR2_ARRAY:
			return _packed<Vector2>().is_empty();
		case PACKED_VECTOR3_ARRAY:
			return _packed<Vector3>().is_empty();
		case PACKED_VECTOR4_ARRAY:
			return _packed<Vector4>().is_empty();
		case PACKED_COLOR_ARRAY:
			return _packed<Color>().is_empty();
		default:
			return false;
	}
}

bool Variant::is_one() const {
	switch (type) {
		case NIL:
			return true;
		case BOOL:
			return _data._bool;
		case INT:
			return _data._int == 1;
		case FLOAT:
			return _data._float == 1;
		case VECTOR2:
			return _stored<Vector2>() == Vector2(1, 1);
		case VECTOR2I:
			return _stored<Vector2i>() == Vector2i(1, 1);
		case RECT2:
			return _stored<Rect2>() == Rect2(1, 1, 1, 1);
		case RECT2I:
			return _stored<Rect2i>() == Rect2i(1, 1, 1, 1);
		case VECTOR3:
			return _stored<Vector3>() == Vector3(1, 1, 1);
		case VECTOR3I:
			return _stored<Vector3i>() == Vector3i(1, 1, 1);
		case VECTOR4:
			return _stored<Vector4>() == Vector4(1, 1, 1, 1);
		case VECTOR4I:
			return _stored<Vector4i>() == Vector4i(1, 1, 1, 1);
		case PLANE:
			return _stored<Plane>() == Plane(1, 1, 1, 1);
		case COLOR:
			return _stored<Color>() == Color(1, 1, 1, 1);
		default:
			// Other types have no "one", so anything with a value counts.
			return !is_zero();
	}
}

void Variant::zero() {
	switch (type) {
		case NIL:
			break;
		case BOOL:
			_data._bool = false;
			break;
		case INT:
			_data._int = 0;
			break;
		case FLOAT:
			_data._float = 0;
			break;
		case VECTOR2:
			_reset_stored<Vector2>();
			break;
		case VECTOR2I:
			_reset_stored<Vector2i>();
			break;
		case RECT2:
			_reset_stored<Rect2>();
			break;
		case RECT2I:
			_reset_stored<Rect2i>();
			break;
		case VECTOR3:
			_reset_stored<Vector3>();
			break;
		case VECTOR3I:
			_reset_stored<Vector3i>();
			break;
		case VECTOR4:
			_reset_stored<Vector4>();
			break;
		case VECTOR4I:
			_reset_stored<Vector4i>();
			break;
		case PLANE:
			_reset_stored<Plane>();
			break;
		case QUATERNION:
			_reset_stored<Quaternion>();
			break;
		case COLOR:
			_reset_stored<Color>();
			break;
		default: {
			// Clearing also drops the type, so it is built again.
			const Type kept = type;
			clear();
			if (type != kept) {
				Callable::CallError error;
				Variant::construct(kept, *this, nullptr, 0, error);
			}
		} break;
	}
}
