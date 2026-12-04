/**************************************************************************/
/*  variant_compare.cpp                                                   */

#include "core/containers/hashfuncs.h"
#include "core/math/math_funcs.h"
#include "core/object/class_descriptor.h"
#include "core/variant/variant.h"

namespace variant_compare {

// Folds the components of a vector like value into a running hash, in order.
template <typename T>
uint32_t fold(uint32_t in_hash, const T &in_value, int in_size) {
	for (int i = 0; i < in_size; i++) {
		in_hash = hash_murmur3_one_real(in_value[i], in_hash);
	}
	return in_hash;
}

// Colors stay single precision even when the engine math does not.
uint32_t fold_color(uint32_t in_hash, const Color &in_color) {
	for (int i = 0; i < 4; i++) {
		in_hash = hash_murmur3_one_float(in_color[i], in_hash);
	}
	return in_hash;
}

// The hash of the elements in order. An empty array keeps the seed, unmixed.
template <typename T, typename Fold>
uint32_t hash_each(const Vector<T> &in_array, Fold in_fold) {
	if (in_array.is_empty()) {
		return HASH_MURMUR3_SEED;
	}
	uint32_t hash = HASH_MURMUR3_SEED;
	for (const T &element : in_array) {
		hash = in_fold(hash, element);
	}
	return hash_fmix32(hash);
}

// The hash of the memory of an array. An empty one hashes as the number zero.
template <typename T>
uint32_t hash_bytes(const Vector<T> &in_array) {
	if (in_array.is_empty()) {
		return hash_murmur3_one_64(0);
	}
	return hash_murmur3_buffer(in_array.ptr(), in_array.size() * sizeof(T));
}

// Semantic comparison also takes two "not a number" values as equal.
bool same_number(double in_left, double in_right, bool in_is_semantic) {
	return in_left == in_right || (in_is_semantic && Math::is_nan(in_left) && Math::is_nan(in_right));
}

template <typename T>
bool same(const T &in_left, const T &in_right) {
	return in_left.is_same(in_right);
}

template <typename T, typename Same>
bool same_elements(const Vector<T> &in_left, const Vector<T> &in_right, Same in_same) {
	if (in_left.size() != in_right.size()) {
		return false;
	}
	for (int i = 0; i < in_left.size(); i++) {
		if (!in_same(in_left[i], in_right[i])) {
			return false;
		}
	}
	return true;
}

} // namespace variant_compare

uint32_t Variant::recursive_hash(int in_recursion_count) const {
	using namespace variant_compare;
	switch (type) {
		case NIL:
			return 0;
		case BOOL:
			return _data._bool ? 1 : 0;
		case INT:
			return hash_one_uint64((uint64_t)_data._int);
		case FLOAT:
			return hash_murmur3_one_double(_data._float);
		case STRING:
			return _stored<String>().hash();
		case VECTOR2:
			return HashMapHasherDefault::hash(_stored<Vector2>());
		case VECTOR2I:
			return HashMapHasherDefault::hash(_stored<Vector2i>());
		case RECT2:
			return HashMapHasherDefault::hash(_stored<Rect2>());
		case RECT2I:
			return HashMapHasherDefault::hash(_stored<Rect2i>());
		case VECTOR3:
			return HashMapHasherDefault::hash(_stored<Vector3>());
		case VECTOR3I:
			return HashMapHasherDefault::hash(_stored<Vector3i>());
		case VECTOR4:
			return HashMapHasherDefault::hash(_stored<Vector4>());
		case VECTOR4I:
			return HashMapHasherDefault::hash(_stored<Vector4i>());
		case AABB:
			return HashMapHasherDefault::hash(*_data._aabb);
		case TRANSFORM2D: {
			const Transform2D &t = *_data._transform2d;
			return hash_fmix32(fold(fold(fold(HASH_MURMUR3_SEED, t[0], 2), t[1], 2), t[2], 2));
		}
		case PLANE: {
			const Plane &plane = _stored<Plane>();
			return hash_fmix32(hash_murmur3_one_real(plane.d, fold(HASH_MURMUR3_SEED, plane.normal, 3)));
		}
		case QUATERNION:
			return hash_fmix32(fold(HASH_MURMUR3_SEED, _stored<Quaternion>(), 4));
		case BASIS: {
			const Basis &basis = *_data._basis;
			return hash_fmix32(fold(fold(fold(HASH_MURMUR3_SEED, basis[0], 3), basis[1], 3), basis[2], 3));
		}
		case TRANSFORM3D: {
			const Transform3D &t = *_data._transform3d;
			const uint32_t rows = fold(fold(fold(HASH_MURMUR3_SEED, t.basis[0], 3), t.basis[1], 3), t.basis[2], 3);
			return hash_fmix32(fold(rows, t.origin, 3));
		}
		case PROJECTION: {
			uint32_t hash = HASH_MURMUR3_SEED;
			for (const Vector4 &column : _data._projection->columns) {
				hash = fold(hash, column, 4);
			}
			return hash_fmix32(hash);
		}
		case COLOR:
			return hash_fmix32(fold_color(HASH_MURMUR3_SEED, _stored<Color>()));
		case RID:
			return hash_one_uint64(_stored<::RID>().get_id());
		case OBJECT:
			return hash_one_uint64(reinterpret_cast<uint64_t>(_get_obj().obj));
		case STRING_NAME:
			return _stored<StringName>().hash();
		case ENTITY_PATH:
			return _stored<EntityPath>().hash();
		case CALLABLE:
			return _stored<Callable>().hash();
		case SIGNAL: {
			const Signal &signal = _stored<Signal>();
			return hash_murmur3_one_64(signal.get_object_id(), signal.get_name().hash());
		}
		case DICTIONARY:
			return _stored<Dictionary>().recursive_hash(in_recursion_count);
		case ARRAY:
			return _stored<Array>().recursive_hash(in_recursion_count);
		case PACKED_BYTE_ARRAY:
			return hash_bytes(_packed<uint8_t>());
		case PACKED_INT32_ARRAY:
			return hash_bytes(_packed<int32_t>());
		case PACKED_INT64_ARRAY:
			return hash_bytes(_packed<int64_t>());
		case PACKED_FLOAT32_ARRAY:
			return _packed<float>().is_empty() ? hash_murmur3_one_float(0.0) : hash_each(_packed<float>(), [](uint32_t h, float value) { return hash_murmur3_one_float(value, h); });
		case PACKED_FLOAT64_ARRAY:
			return _packed<double>().is_empty() ? hash_murmur3_one_double(0.0) : hash_each(_packed<double>(), [](uint32_t h, double value) { return hash_murmur3_one_double(value, h); });
		case PACKED_STRING_ARRAY:
			return hash_each(_packed<String>(), [](uint32_t h, const String &value) { return hash_murmur3_one_32(value.hash(), h); });
		case PACKED_VECTOR2_ARRAY:
			return hash_each(_packed<Vector2>(), [](uint32_t h, const Vector2 &value) { return fold(h, value, 2); });
		case PACKED_VECTOR3_ARRAY:
			return hash_each(_packed<Vector3>(), [](uint32_t h, const Vector3 &value) { return fold(h, value, 3); });
		case PACKED_VECTOR4_ARRAY:
			return hash_each(_packed<Vector4>(), [](uint32_t h, const Vector4 &value) { return fold(h, value, 4); });
		case PACKED_COLOR_ARRAY:
			return hash_each(_packed<Color>(), fold_color);
		default:
			return 0;
	}
}

bool Variant::hash_compare(const Variant &in_variant, int in_recursion_count, bool in_semantic_comparison) const {
	using namespace variant_compare;
	if (type != in_variant.type) {
		return false;
	}

	switch (type) {
		case INT:
			return _data._int == in_variant._data._int;
		case FLOAT:
			return same_number(_data._float, in_variant._data._float, in_semantic_comparison);
		case STRING:
			return _stored<String>() == in_variant._stored<String>();
		case STRING_NAME:
			return _stored<StringName>() == in_variant._stored<StringName>();
		case VECTOR2I:
			return _stored<Vector2i>() == in_variant._stored<Vector2i>();
		case RECT2I:
			return _stored<Rect2i>() == in_variant._stored<Rect2i>();
		case VECTOR3I:
			return _stored<Vector3i>() == in_variant._stored<Vector3i>();
		case VECTOR4I:
			return _stored<Vector4i>() == in_variant._stored<Vector4i>();
		case VECTOR2:
			return same(_stored<Vector2>(), in_variant._stored<Vector2>());
		case RECT2: {
			const Rect2 &left = _stored<Rect2>();
			const Rect2 &right = in_variant._stored<Rect2>();
			return same(left.position, right.position) && same(left.size, right.size);
		}
		case VECTOR3:
			return same(_stored<Vector3>(), in_variant._stored<Vector3>());
		case VECTOR4:
			return same(_stored<Vector4>(), in_variant._stored<Vector4>());
		case PLANE:
			return same(_stored<Plane>(), in_variant._stored<Plane>());
		case QUATERNION:
			return same(_stored<Quaternion>(), in_variant._stored<Quaternion>());
		case COLOR:
			return same(_stored<Color>(), in_variant._stored<Color>());
		case TRANSFORM2D:
			return same(*_data._transform2d, *in_variant._data._transform2d);
		case AABB:
			return same(*_data._aabb, *in_variant._data._aabb);
		case BASIS:
			return same(*_data._basis, *in_variant._data._basis);
		case TRANSFORM3D:
			return same(*_data._transform3d, *in_variant._data._transform3d);
		case PROJECTION:
			return same(*_data._projection, *in_variant._data._projection);
		case ARRAY:
			return _stored<Array>().recursive_equal(in_variant._stored<Array>(), in_recursion_count + 1);
		case DICTIONARY:
			return _stored<Dictionary>().recursive_equal(in_variant._stored<Dictionary>(), in_recursion_count + 1);
		// Floating point arrays compare by element, so that "not a number" matches itself.
		case PACKED_FLOAT32_ARRAY:
			return same_elements(_packed<float>(), in_variant._packed<float>(), [](float a, float b) { return same_number(a, b, true); });
		case PACKED_FLOAT64_ARRAY:
			return same_elements(_packed<double>(), in_variant._packed<double>(), [](double a, double b) { return same_number(a, b, true); });
		case PACKED_VECTOR2_ARRAY:
			return same_elements(_packed<Vector2>(), in_variant._packed<Vector2>(), same<Vector2>);
		case PACKED_VECTOR3_ARRAY:
			return same_elements(_packed<Vector3>(), in_variant._packed<Vector3>(), same<Vector3>);
		case PACKED_VECTOR4_ARRAY:
			return same_elements(_packed<Vector4>(), in_variant._packed<Vector4>(), same<Vector4>);
		case PACKED_COLOR_ARRAY:
			return same_elements(_packed<Color>(), in_variant._packed<Color>(), same<Color>);
		default: {
			bool is_valid;
			Variant result;
			evaluate(OP_EQUAL, *this, in_variant, result, is_valid);
			return result;
		}
	}
}
