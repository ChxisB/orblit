/**************************************************************************/
/*  variant.cpp                                                           */

#include "variant.h"

#include "core/debugger/engine_debugger.h"
#include "core/io/json.h"
#include "core/io/resource.h"
#include "core/math/math_funcs.h"
#include "core/object/class_descriptor.h"
#include "core/variant/variant_parser.h"
#include "core/variant/variant_pools.h"

// Caution: These ClassDescriptors are work-in-progress and may not be feature complete.
// Do not use them without consulting the core team.
static ClassDescriptor *variant_class_descriptors[Variant::VARIANT_MAX] = {};

ClassDescriptor &Variant::_get_class_descriptor_for_type(Variant::Type in_type_arg) {
	RETURN_VALUE_IF_BAD_INDEX_MSG(in_type_arg, VARIANT_MAX, *variant_class_descriptors[Variant::NIL], "Invalid Variant type");

	return *variant_class_descriptors[in_type_arg];
}

void Variant::_register_variant_class_descriptors() {
	for (int i = 0; i < Variant::VARIANT_MAX; i++) {
		Variant::Type type = static_cast<Variant::Type>(i);
		variant_class_descriptors[i] = heap_new(ClassDescriptor(nullptr, Variant::get_type_name(type)));
		variant_class_descriptors[i]->initialize();
	}
}

void Variant::_unregister_variant_class_descriptors() {
	for (int i = 0; i < Variant::VARIANT_MAX; i++) {
		if (variant_class_descriptors[i]) {
			heap_delete(variant_class_descriptors[i]);
			variant_class_descriptors[i] = nullptr;
		}
	}
}

static HashMap<String, Variant::Type> _init_type_name_map() {
	HashMap<String, Variant::Type> type_names;
	for (int i = 0; i < Variant::VARIANT_MAX; i++) {
		type_names[Variant::get_type_name((Variant::Type)i)] = (Variant::Type)i;
	}
	return type_names;
}

Variant::Type Variant::get_type_by_name(const String &in_type_name) {
	static HashMap<String, Type> type_names = _init_type_name_map();

	const Type *ptr = type_names.getptr(in_type_name);
	return (ptr == nullptr) ? VARIANT_MAX : *ptr;
}

bool Variant::operator==(const Variant &in_variant) const {
	return hash_compare(in_variant);
}

bool Variant::operator<(const Variant &in_variant) const {
	if (type != in_variant.type) { //if types differ, then order by type first
		return type < in_variant.type;
	}
	bool v;
	Variant r;
	evaluate(OP_LESS, *this, in_variant, r, v);
	return r;
}

bool Variant::is_null() const {
	if (type == OBJECT && _get_obj().obj) {
		return false;
	} else {
		return true;
	}
}

void Variant::ObjData::ref(const ObjData &in_from) {
	// Mirrors Ref::ref in refcounted.h
	if (in_from.id == id) {
		return;
	}

	ObjData cleanup_ref = *this;

	*this = in_from;
	if (id.is_ref_counted()) {
		RefCounted *reference = static_cast<RefCounted *>(obj);
		// Assuming reference is not null because id.is_ref_counted() was true.
		if (!reference->reference()) {
			*this = ObjData();
		}
	}

	cleanup_ref.unref();
}

void Variant::ObjData::ref_pointer(Object *in_object) {
	// Mirrors Ref::ref_pointer in refcounted.h
	if (in_object == obj) {
		return;
	}

	ObjData cleanup_ref = *this;

	if (in_object) {
		*this = ObjData{ in_object->get_instance_id(), in_object };
		if (in_object->is_ref_counted()) {
			RefCounted *reference = static_cast<RefCounted *>(in_object);
			if (!reference->init_ref()) {
				*this = ObjData();
			}
		}
	} else {
		*this = ObjData();
	}

	cleanup_ref.unref();
}

void Variant::ObjData::unref() {
	// Mirrors Ref::unref in refcounted.h
	if (id.is_ref_counted()) {
		RefCounted *reference = static_cast<RefCounted *>(obj);
		// Assuming reference is not null because id.is_ref_counted() was true.
		if (reference->unreference()) {
			heap_delete(reference);
		}
	}
	*this = ObjData();
}

template <typename T>
void Variant::_copy_stored(const Variant &in_variant) {
	heap_new_in_place(_data._mem, T(in_variant._stored<T>()));
}

template <typename T>
void Variant::_copy_pooled(T *&out_value, const T *in_value) {
	out_value = VariantPools::alloc<T>();
	heap_new_in_place(out_value, T(*in_value));
}

// Packed arrays are shared by count. A source that is being freed gives an empty array.
template <typename T>
void Variant::_share_packed(const Variant &in_variant) {
	_data.packed_array = static_cast<PackedArrayRef<T> *>(in_variant._data.packed_array)->reference();
	if (!_data.packed_array) {
		_data.packed_array = PackedArrayRef<T>::create();
	}
}

void Variant::reference(const Variant &in_variant) {
	if (type == OBJECT && in_variant.type == OBJECT) {
		_get_obj().ref(in_variant._get_obj());
		return;
	}

	clear();
	type = in_variant.type;
	switch (type) {
		case BOOL:
			_data._bool = in_variant._data._bool;
			break;
		case INT:
			_data._int = in_variant._data._int;
			break;
		case FLOAT:
			_data._float = in_variant._data._float;
			break;
		case OBJECT:
			heap_new_in_place(_data._mem, ObjData);
			_get_obj().ref(in_variant._get_obj());
			break;
		case STRING:
			_copy_stored<String>(in_variant);
			break;
		case VECTOR2:
			_copy_stored<Vector2>(in_variant);
			break;
		case VECTOR2I:
			_copy_stored<Vector2i>(in_variant);
			break;
		case RECT2:
			_copy_stored<Rect2>(in_variant);
			break;
		case RECT2I:
			_copy_stored<Rect2i>(in_variant);
			break;
		case VECTOR3:
			_copy_stored<Vector3>(in_variant);
			break;
		case VECTOR3I:
			_copy_stored<Vector3i>(in_variant);
			break;
		case VECTOR4:
			_copy_stored<Vector4>(in_variant);
			break;
		case VECTOR4I:
			_copy_stored<Vector4i>(in_variant);
			break;
		case PLANE:
			_copy_stored<Plane>(in_variant);
			break;
		case QUATERNION:
			_copy_stored<Quaternion>(in_variant);
			break;
		case COLOR:
			_copy_stored<Color>(in_variant);
			break;
		case RID:
			_copy_stored<::RID>(in_variant);
			break;
		case CALLABLE:
			_copy_stored<Callable>(in_variant);
			break;
		case SIGNAL:
			_copy_stored<Signal>(in_variant);
			break;
		case STRING_NAME:
			_copy_stored<StringName>(in_variant);
			break;
		case ENTITY_PATH:
			_copy_stored<EntityPath>(in_variant);
			break;
		case DICTIONARY:
			_copy_stored<Dictionary>(in_variant);
			break;
		case ARRAY:
			_copy_stored<Array>(in_variant);
			break;
		case TRANSFORM2D:
			_copy_pooled(_data._transform2d, in_variant._data._transform2d);
			break;
		case AABB:
			_copy_pooled(_data._aabb, in_variant._data._aabb);
			break;
		case BASIS:
			_copy_pooled(_data._basis, in_variant._data._basis);
			break;
		case TRANSFORM3D:
			_copy_pooled(_data._transform3d, in_variant._data._transform3d);
			break;
		case PROJECTION:
			_copy_pooled(_data._projection, in_variant._data._projection);
			break;
		case PACKED_BYTE_ARRAY:
			_share_packed<uint8_t>(in_variant);
			break;
		case PACKED_INT32_ARRAY:
			_share_packed<int32_t>(in_variant);
			break;
		case PACKED_INT64_ARRAY:
			_share_packed<int64_t>(in_variant);
			break;
		case PACKED_FLOAT32_ARRAY:
			_share_packed<float>(in_variant);
			break;
		case PACKED_FLOAT64_ARRAY:
			_share_packed<double>(in_variant);
			break;
		case PACKED_STRING_ARRAY:
			_share_packed<String>(in_variant);
			break;
		case PACKED_VECTOR2_ARRAY:
			_share_packed<Vector2>(in_variant);
			break;
		case PACKED_VECTOR3_ARRAY:
			_share_packed<Vector3>(in_variant);
			break;
		case PACKED_COLOR_ARRAY:
			_share_packed<Color>(in_variant);
			break;
		case PACKED_VECTOR4_ARRAY:
			_share_packed<Vector4>(in_variant);
			break;
		default:
			break;
	}
}

template <typename T>
void Variant::_destroy_stored() {
	reinterpret_cast<T *>(_data._mem)->~T();
}

template <typename T>
void Variant::_free_pooled(T *&io_value) {
	if (io_value) {
		io_value->~T();
		VariantPools::free(io_value);
		io_value = nullptr;
	}
}

void Variant::_clear_internal() {
	switch (type) {
		case OBJECT: {
			// Mirrors ObjData::unref
			const ObjData &object = _get_obj();
			if (object.id.is_ref_counted() && static_cast<RefCounted *>(object.obj)->unreference()) {
				heap_delete(object.obj);
			}
		} break;
		case STRING:
			_destroy_stored<String>();
			break;
		case STRING_NAME:
			_destroy_stored<StringName>();
			break;
		case ENTITY_PATH:
			_destroy_stored<EntityPath>();
			break;
		case RID:
			_destroy_stored<::RID>();
			break;
		case CALLABLE:
			_destroy_stored<Callable>();
			break;
		case SIGNAL:
			_destroy_stored<Signal>();
			break;
		case DICTIONARY:
			_destroy_stored<Dictionary>();
			break;
		case ARRAY:
			_destroy_stored<Array>();
			break;
		case TRANSFORM2D:
			_free_pooled(_data._transform2d);
			break;
		case AABB:
			_free_pooled(_data._aabb);
			break;
		case BASIS:
			_free_pooled(_data._basis);
			break;
		case TRANSFORM3D:
			_free_pooled(_data._transform3d);
			break;
		case PROJECTION:
			_free_pooled(_data._projection);
			break;
		default:
			// The packed arrays are the last types. The rest own no memory.
			if (type >= PACKED_BYTE_ARRAY) {
				PackedArrayRefBase::destroy(_data.packed_array);
			}
			break;
	}
}

Variant::operator int64_t() const {
	return _to_int<int64_t>();
}

Variant::operator int32_t() const {
	return _to_int<int32_t>();
}

Variant::operator int16_t() const {
	return _to_int<int16_t>();
}

Variant::operator int8_t() const {
	return _to_int<int8_t>();
}

Variant::operator Math::int_alt_t() const {
	return _to_int<Math::int_alt_t>();
}

Variant::operator uint64_t() const {
	return _to_int<uint64_t>();
}

Variant::operator uint32_t() const {
	return _to_int<uint32_t>();
}

Variant::operator uint16_t() const {
	return _to_int<uint16_t>();
}

Variant::operator uint8_t() const {
	return _to_int<uint8_t>();
}

Variant::operator Math::uint_alt_t() const {
	return _to_int<Math::uint_alt_t>();
}

Variant::operator ObjectID() const {
	if (type == INT) {
		return ObjectID(_data._int);
	} else if (type == OBJECT) {
		return _get_obj().id;
	} else {
		return ObjectID();
	}
}

Variant::operator char32_t() const {
	return operator uint32_t();
}

Variant::operator float() const {
	return _to_float<float>();
}

Variant::operator double() const {
	return _to_float<double>();
}

Variant::operator StringName() const {
	if (type == STRING_NAME) {
		return *reinterpret_cast<const StringName *>(_data._mem);
	} else if (type == STRING) {
		return *reinterpret_cast<const String *>(_data._mem);
	}

	return StringName();
}

struct _VariantStrPair {
	String key;
	String value;

	bool operator<(const _VariantStrPair &in_pair) const {
		return key < in_pair.key;
	}
};

Variant::operator String() const {
	return stringify(0);
}

String stringify_variant_clean(const Variant &in_variant, int in_recursion_count) {
	String s = in_variant.stringify(in_recursion_count);

	// Wrap strings in quotes to avoid ambiguity.
	switch (in_variant.get_type()) {
		case Variant::STRING: {
			s = s.c_escape().quote();
		} break;
		case Variant::STRING_NAME: {
			s = "&" + s.c_escape().quote();
		} break;
		case Variant::ENTITY_PATH: {
			s = "^" + s.c_escape().quote();
		} break;
		default: {
		} break;
	}

	return s;
}

template <typename T>
String stringify_vector(const T &in_vec_arg, int in_recursion_count) {
	String str("[");
	for (int i = 0; i < in_vec_arg.size(); i++) {
		if (i > 0) {
			str += ", ";
		}

		str += stringify_variant_clean(in_vec_arg[i], in_recursion_count);
	}
	str += "]";
	return str;
}

String Variant::stringify(int in_recursion_count) const {
	switch (type) {
		case NIL:
			return "<null>";
		case BOOL:
			return _data._bool ? "true" : "false";
		case INT:
			return itos(_data._int);
		case FLOAT:
			return String::num_real(_data._float, true);
		case STRING:
			return *reinterpret_cast<const String *>(_data._mem);
		case VECTOR2:
			return String(_stored<Vector2>());
		case VECTOR2I:
			return String(_stored<Vector2i>());
		case RECT2:
			return String(_stored<Rect2>());
		case RECT2I:
			return String(_stored<Rect2i>());
		case TRANSFORM2D:
			return String(*_data._transform2d);
		case VECTOR3:
			return String(_stored<Vector3>());
		case VECTOR3I:
			return String(_stored<Vector3i>());
		case VECTOR4:
			return String(_stored<Vector4>());
		case VECTOR4I:
			return String(_stored<Vector4i>());
		case PLANE:
			return String(_stored<Plane>());
		case AABB:
			return String(*_data._aabb);
		case QUATERNION:
			return String(_stored<Quaternion>());
		case BASIS:
			return String(*_data._basis);
		case TRANSFORM3D:
			return String(*_data._transform3d);
		case PROJECTION:
			return String(*_data._projection);
		case STRING_NAME:
			return _stored<StringName>();
		case ENTITY_PATH:
			return String(_stored<EntityPath>());
		case COLOR:
			return String(_stored<Color>());
		case DICTIONARY: {
			RETURN_VALUE_IF_MSG(in_recursion_count > MAX_RECURSION, "{ ... }", "Maximum dictionary recursion reached!");
			in_recursion_count++;

			const Dictionary &d = *reinterpret_cast<const Dictionary *>(_data._mem);

			// Add leading and trailing space to Dictionary printing. This distinguishes it
			// from array printing on fonts that have similar-looking {} and [] characters.
			String str("{ ");

			Vector<_VariantStrPair> pairs;

			for (const KeyValue<Variant, Variant> &kv : d) {
				_VariantStrPair sp;
				sp.key = stringify_variant_clean(kv.key, in_recursion_count);
				sp.value = stringify_variant_clean(kv.value, in_recursion_count);

				pairs.push_back(sp);
			}

			for (int i = 0; i < pairs.size(); i++) {
				if (i > 0) {
					str += ", ";
				}
				str += pairs[i].key + ": " + pairs[i].value;
			}
			str += " }";

			return str;
		}
		// Packed arrays cannot contain recursive structures, the recursion_count increment is not needed.
		case PACKED_VECTOR2_ARRAY: {
			return stringify_vector(_packed<Vector2>(), in_recursion_count);
		}
		case PACKED_VECTOR3_ARRAY: {
			return stringify_vector(_packed<Vector3>(), in_recursion_count);
		}
		case PACKED_COLOR_ARRAY: {
			return stringify_vector(_packed<Color>(), in_recursion_count);
		}
		case PACKED_VECTOR4_ARRAY: {
			return stringify_vector(_packed<Vector4>(), in_recursion_count);
		}
		case PACKED_STRING_ARRAY: {
			return stringify_vector(_packed<String>(), in_recursion_count);
		}
		case PACKED_BYTE_ARRAY: {
			return stringify_vector(_packed<uint8_t>(), in_recursion_count);
		}
		case PACKED_INT32_ARRAY: {
			return stringify_vector(_packed<int32_t>(), in_recursion_count);
		}
		case PACKED_INT64_ARRAY: {
			return stringify_vector(_packed<int64_t>(), in_recursion_count);
		}
		case PACKED_FLOAT32_ARRAY: {
			return stringify_vector(_packed<float>(), in_recursion_count);
		}
		case PACKED_FLOAT64_ARRAY: {
			return stringify_vector(_packed<double>(), in_recursion_count);
		}
		case ARRAY: {
			RETURN_VALUE_IF_MSG(in_recursion_count > MAX_RECURSION, "[...]", "Maximum array recursion reached!");
			in_recursion_count++;

			return stringify_vector(_stored<Array>(), in_recursion_count);
		}
		case OBJECT: {
			if (_get_obj().obj) {
				if (!_get_obj().id.is_ref_counted() && ObjectRegistry::get_instance(_get_obj().id) == nullptr) {
					return "<Freed Object>";
				}

				return _get_obj().obj->to_string();
			} else {
				return "<Object#null>";
			}
		}
		case CALLABLE: {
			const Callable &c = *reinterpret_cast<const Callable *>(_data._mem);
			return String(c);
		}
		case SIGNAL: {
			const Signal &s = *reinterpret_cast<const Signal *>(_data._mem);
			return String(s);
		}
		case RID: {
			const ::RID &s = *reinterpret_cast<const ::RID *>(_data._mem);
			return "RID(" + itos(s.get_id()) + ")";
		}
		default: {
			return "<" + get_type_name(type) + ">";
		}
	}
}

String Variant::to_json_string() const {
	return JSON::stringify(*this);
}

Variant::operator Vector2() const {
	if (type == VECTOR2) {
		return *reinterpret_cast<const Vector2 *>(_data._mem);
	} else if (type == VECTOR2I) {
		return *reinterpret_cast<const Vector2i *>(_data._mem);
	} else if (type == VECTOR3) {
		return Vector2(reinterpret_cast<const Vector3 *>(_data._mem)->x, reinterpret_cast<const Vector3 *>(_data._mem)->y);
	} else if (type == VECTOR3I) {
		return Vector2(reinterpret_cast<const Vector3i *>(_data._mem)->x, reinterpret_cast<const Vector3i *>(_data._mem)->y);
	} else if (type == VECTOR4) {
		return Vector2(reinterpret_cast<const Vector4 *>(_data._mem)->x, reinterpret_cast<const Vector4 *>(_data._mem)->y);
	} else if (type == VECTOR4I) {
		return Vector2(reinterpret_cast<const Vector4i *>(_data._mem)->x, reinterpret_cast<const Vector4i *>(_data._mem)->y);
	} else {
		return Vector2();
	}
}

Variant::operator Vector2i() const {
	if (type == VECTOR2I) {
		return *reinterpret_cast<const Vector2i *>(_data._mem);
	} else if (type == VECTOR2) {
		return *reinterpret_cast<const Vector2 *>(_data._mem);
	} else if (type == VECTOR3) {
		return Vector2(reinterpret_cast<const Vector3 *>(_data._mem)->x, reinterpret_cast<const Vector3 *>(_data._mem)->y);
	} else if (type == VECTOR3I) {
		return Vector2(reinterpret_cast<const Vector3i *>(_data._mem)->x, reinterpret_cast<const Vector3i *>(_data._mem)->y);
	} else if (type == VECTOR4) {
		return Vector2(reinterpret_cast<const Vector4 *>(_data._mem)->x, reinterpret_cast<const Vector4 *>(_data._mem)->y);
	} else if (type == VECTOR4I) {
		return Vector2(reinterpret_cast<const Vector4i *>(_data._mem)->x, reinterpret_cast<const Vector4i *>(_data._mem)->y);
	} else {
		return Vector2i();
	}
}

Variant::operator Rect2() const {
	if (type == RECT2) {
		return *reinterpret_cast<const Rect2 *>(_data._mem);
	} else if (type == RECT2I) {
		return *reinterpret_cast<const Rect2i *>(_data._mem);
	} else {
		return Rect2();
	}
}

Variant::operator Rect2i() const {
	if (type == RECT2I) {
		return *reinterpret_cast<const Rect2i *>(_data._mem);
	} else if (type == RECT2) {
		return *reinterpret_cast<const Rect2 *>(_data._mem);
	} else {
		return Rect2i();
	}
}

Variant::operator Vector3() const {
	if (type == VECTOR3) {
		return *reinterpret_cast<const Vector3 *>(_data._mem);
	} else if (type == VECTOR3I) {
		return *reinterpret_cast<const Vector3i *>(_data._mem);
	} else if (type == VECTOR2) {
		return Vector3(reinterpret_cast<const Vector2 *>(_data._mem)->x, reinterpret_cast<const Vector2 *>(_data._mem)->y, 0.0);
	} else if (type == VECTOR2I) {
		return Vector3(reinterpret_cast<const Vector2i *>(_data._mem)->x, reinterpret_cast<const Vector2i *>(_data._mem)->y, 0.0);
	} else if (type == VECTOR4) {
		return Vector3(reinterpret_cast<const Vector4 *>(_data._mem)->x, reinterpret_cast<const Vector4 *>(_data._mem)->y, reinterpret_cast<const Vector4 *>(_data._mem)->z);
	} else if (type == VECTOR4I) {
		return Vector3(reinterpret_cast<const Vector4i *>(_data._mem)->x, reinterpret_cast<const Vector4i *>(_data._mem)->y, reinterpret_cast<const Vector4i *>(_data._mem)->z);
	} else {
		return Vector3();
	}
}

Variant::operator Vector3i() const {
	if (type == VECTOR3I) {
		return *reinterpret_cast<const Vector3i *>(_data._mem);
	} else if (type == VECTOR3) {
		return *reinterpret_cast<const Vector3 *>(_data._mem);
	} else if (type == VECTOR2) {
		return Vector3i(reinterpret_cast<const Vector2 *>(_data._mem)->x, reinterpret_cast<const Vector2 *>(_data._mem)->y, 0.0);
	} else if (type == VECTOR2I) {
		return Vector3i(reinterpret_cast<const Vector2i *>(_data._mem)->x, reinterpret_cast<const Vector2i *>(_data._mem)->y, 0.0);
	} else if (type == VECTOR4) {
		return Vector3i(reinterpret_cast<const Vector4 *>(_data._mem)->x, reinterpret_cast<const Vector4 *>(_data._mem)->y, reinterpret_cast<const Vector4 *>(_data._mem)->z);
	} else if (type == VECTOR4I) {
		return Vector3i(reinterpret_cast<const Vector4i *>(_data._mem)->x, reinterpret_cast<const Vector4i *>(_data._mem)->y, reinterpret_cast<const Vector4i *>(_data._mem)->z);
	} else {
		return Vector3i();
	}
}

Variant::operator Vector4() const {
	if (type == VECTOR4) {
		return *reinterpret_cast<const Vector4 *>(_data._mem);
	} else if (type == VECTOR4I) {
		return *reinterpret_cast<const Vector4i *>(_data._mem);
	} else if (type == VECTOR2) {
		return Vector4(reinterpret_cast<const Vector2 *>(_data._mem)->x, reinterpret_cast<const Vector2 *>(_data._mem)->y, 0.0, 0.0);
	} else if (type == VECTOR2I) {
		return Vector4(reinterpret_cast<const Vector2i *>(_data._mem)->x, reinterpret_cast<const Vector2i *>(_data._mem)->y, 0.0, 0.0);
	} else if (type == VECTOR3) {
		return Vector4(reinterpret_cast<const Vector3 *>(_data._mem)->x, reinterpret_cast<const Vector3 *>(_data._mem)->y, reinterpret_cast<const Vector3 *>(_data._mem)->z, 0.0);
	} else if (type == VECTOR3I) {
		return Vector4(reinterpret_cast<const Vector3i *>(_data._mem)->x, reinterpret_cast<const Vector3i *>(_data._mem)->y, reinterpret_cast<const Vector3i *>(_data._mem)->z, 0.0);
	} else {
		return Vector4();
	}
}

Variant::operator Vector4i() const {
	if (type == VECTOR4I) {
		return *reinterpret_cast<const Vector4i *>(_data._mem);
	} else if (type == VECTOR4) {
		const Vector4 &v4 = *reinterpret_cast<const Vector4 *>(_data._mem);
		return Vector4i(v4.x, v4.y, v4.z, v4.w);
	} else if (type == VECTOR2) {
		return Vector4i(reinterpret_cast<const Vector2 *>(_data._mem)->x, reinterpret_cast<const Vector2 *>(_data._mem)->y, 0.0, 0.0);
	} else if (type == VECTOR2I) {
		return Vector4i(reinterpret_cast<const Vector2i *>(_data._mem)->x, reinterpret_cast<const Vector2i *>(_data._mem)->y, 0.0, 0.0);
	} else if (type == VECTOR3) {
		return Vector4i(reinterpret_cast<const Vector3 *>(_data._mem)->x, reinterpret_cast<const Vector3 *>(_data._mem)->y, reinterpret_cast<const Vector3 *>(_data._mem)->z, 0.0);
	} else if (type == VECTOR3I) {
		return Vector4i(reinterpret_cast<const Vector3i *>(_data._mem)->x, reinterpret_cast<const Vector3i *>(_data._mem)->y, reinterpret_cast<const Vector3i *>(_data._mem)->z, 0.0);
	} else {
		return Vector4i();
	}
}

Variant::operator Plane() const {
	if (type == PLANE) {
		return *reinterpret_cast<const Plane *>(_data._mem);
	} else {
		return Plane();
	}
}

Variant::operator ::AABB() const {
	if (type == AABB) {
		return *_data._aabb;
	} else {
		return ::AABB();
	}
}

Variant::operator Basis() const {
	if (type == BASIS) {
		return *_data._basis;
	} else if (type == QUATERNION) {
		return *reinterpret_cast<const Quaternion *>(_data._mem);
	} else if (type == TRANSFORM3D) { // unexposed in Variant::can_convert?
		return _data._transform3d->basis;
	} else {
		return Basis();
	}
}

Variant::operator Quaternion() const {
	if (type == QUATERNION) {
		return *reinterpret_cast<const Quaternion *>(_data._mem);
	} else if (type == BASIS) {
		return *_data._basis;
	} else if (type == TRANSFORM3D) {
		return _data._transform3d->basis;
	} else {
		return Quaternion();
	}
}

Variant::operator Transform3D() const {
	if (type == TRANSFORM3D) {
		return *_data._transform3d;
	} else if (type == BASIS) {
		return Transform3D(*_data._basis, Vector3());
	} else if (type == QUATERNION) {
		return Transform3D(Basis(*reinterpret_cast<const Quaternion *>(_data._mem)), Vector3());
	} else if (type == TRANSFORM2D) {
		const Transform2D &t = *_data._transform2d;
		Transform3D m;
		m.basis.rows[0][0] = t.columns[0][0];
		m.basis.rows[1][0] = t.columns[0][1];
		m.basis.rows[0][1] = t.columns[1][0];
		m.basis.rows[1][1] = t.columns[1][1];
		m.origin[0] = t.columns[2][0];
		m.origin[1] = t.columns[2][1];
		return m;
	} else if (type == PROJECTION) {
		return *_data._projection;
	} else {
		return Transform3D();
	}
}

Variant::operator Projection() const {
	if (type == TRANSFORM3D) {
		return *_data._transform3d;
	} else if (type == BASIS) {
		return Transform3D(*_data._basis, Vector3());
	} else if (type == QUATERNION) {
		return Transform3D(Basis(*reinterpret_cast<const Quaternion *>(_data._mem)), Vector3());
	} else if (type == TRANSFORM2D) {
		const Transform2D &t = *_data._transform2d;
		Transform3D m;
		m.basis.rows[0][0] = t.columns[0][0];
		m.basis.rows[1][0] = t.columns[0][1];
		m.basis.rows[0][1] = t.columns[1][0];
		m.basis.rows[1][1] = t.columns[1][1];
		m.origin[0] = t.columns[2][0];
		m.origin[1] = t.columns[2][1];
		return m;
	} else if (type == PROJECTION) {
		return *_data._projection;
	} else {
		return Projection();
	}
}

Variant::operator Transform2D() const {
	if (type == TRANSFORM2D) {
		return *_data._transform2d;
	} else if (type == TRANSFORM3D) {
		const Transform3D &t = *_data._transform3d;
		Transform2D m;
		m.columns[0][0] = t.basis.rows[0][0];
		m.columns[0][1] = t.basis.rows[1][0];
		m.columns[1][0] = t.basis.rows[0][1];
		m.columns[1][1] = t.basis.rows[1][1];
		m.columns[2][0] = t.origin[0];
		m.columns[2][1] = t.origin[1];
		return m;
	} else {
		return Transform2D();
	}
}

Variant::operator Color() const {
	if (type == COLOR) {
		return *reinterpret_cast<const Color *>(_data._mem);
	} else if (type == STRING) {
		return Color(operator String());
	} else if (type == INT) {
		return Color::hex(operator int());
	} else {
		return Color();
	}
}

Variant::operator EntityPath() const {
	if (type == ENTITY_PATH) {
		return *reinterpret_cast<const EntityPath *>(_data._mem);
	} else if (type == STRING) {
		return EntityPath(operator String());
	} else {
		return EntityPath();
	}
}

Variant::operator ::RID() const {
	if (type == RID) {
		return *reinterpret_cast<const ::RID *>(_data._mem);
	} else if (type == OBJECT && _get_obj().obj == nullptr) {
		return ::RID();
	} else if (type == OBJECT && _get_obj().obj) {
#ifdef DEBUG_ENABLED
		if (EngineDebugger::is_active()) {
			RETURN_VALUE_IF_NULL_MSG(ObjectRegistry::get_instance(_get_obj().id), ::RID(), "Invalid pointer (object was freed).");
		}
#endif
		Callable::CallError ce;
		const Variant ret = _get_obj().obj->callp(CoreStringName(get_rid), nullptr, 0, ce);
		if (ce.error == Callable::CallError::CALL_OK && ret.get_type() == Variant::RID) {
			return ret;
		}
		return ::RID();
	} else {
		return ::RID();
	}
}

Variant::operator Object *() const {
	if (type == OBJECT) {
		return _get_obj().obj;
	} else {
		return nullptr;
	}
}

Object *Variant::get_validated_object_with_check(bool &out_previously_freed) const {
	if (type == OBJECT) {
		Object *instance = ObjectRegistry::get_instance(_get_obj().id);
		out_previously_freed = !instance && _get_obj().id != ObjectID();
		return instance;
	} else {
		out_previously_freed = false;
		return nullptr;
	}
}

Object *Variant::get_validated_object() const {
	if (type == OBJECT) {
		return ObjectRegistry::get_instance(_get_obj().id);
	} else {
		return nullptr;
	}
}

Variant::operator Dictionary() const {
	if (type == DICTIONARY) {
		return *reinterpret_cast<const Dictionary *>(_data._mem);
	} else {
		return Dictionary();
	}
}

Variant::operator Callable() const {
	if (type == CALLABLE) {
		return *reinterpret_cast<const Callable *>(_data._mem);
	} else {
		return Callable();
	}
}

Variant::operator Signal() const {
	if (type == SIGNAL) {
		return *reinterpret_cast<const Signal *>(_data._mem);
	} else {
		return Signal();
	}
}

template <typename DA, typename SA>
inline DA _convert_array(const SA &in_array) {
	DA da;
	da.resize(in_array.size());

	for (int i = 0; i < in_array.size(); i++) {
		da.set(i, Variant(in_array.get(i)));
	}

	return da;
}

template <typename DA>
inline DA _convert_array_from_variant(const Variant &in_variant) {
	switch (in_variant.get_type()) {
		case Variant::ARRAY: {
			return _convert_array<DA, Array>(in_variant.operator Array());
		}
		case Variant::PACKED_BYTE_ARRAY: {
			return _convert_array<DA, PackedByteArray>(in_variant.operator PackedByteArray());
		}
		case Variant::PACKED_INT32_ARRAY: {
			return _convert_array<DA, PackedInt32Array>(in_variant.operator PackedInt32Array());
		}
		case Variant::PACKED_INT64_ARRAY: {
			return _convert_array<DA, PackedInt64Array>(in_variant.operator PackedInt64Array());
		}
		case Variant::PACKED_FLOAT32_ARRAY: {
			return _convert_array<DA, PackedFloat32Array>(in_variant.operator PackedFloat32Array());
		}
		case Variant::PACKED_FLOAT64_ARRAY: {
			return _convert_array<DA, PackedFloat64Array>(in_variant.operator PackedFloat64Array());
		}
		case Variant::PACKED_STRING_ARRAY: {
			return _convert_array<DA, PackedStringArray>(in_variant.operator PackedStringArray());
		}
		case Variant::PACKED_VECTOR2_ARRAY: {
			return _convert_array<DA, PackedVector2Array>(in_variant.operator PackedVector2Array());
		}
		case Variant::PACKED_VECTOR3_ARRAY: {
			return _convert_array<DA, PackedVector3Array>(in_variant.operator PackedVector3Array());
		}
		case Variant::PACKED_COLOR_ARRAY: {
			return _convert_array<DA, PackedColorArray>(in_variant.operator PackedColorArray());
		}
		case Variant::PACKED_VECTOR4_ARRAY: {
			return _convert_array<DA, PackedVector4Array>(in_variant.operator PackedVector4Array());
		}
		default: {
			return DA();
		}
	}
}

Variant::operator Array() const {
	if (type == ARRAY) {
		return *reinterpret_cast<const Array *>(_data._mem);
	} else {
		return _convert_array_from_variant<Array>(*this);
	}
}

Variant::operator PackedByteArray() const {
	if (type == PACKED_BYTE_ARRAY) {
		return static_cast<PackedArrayRef<uint8_t> *>(_data.packed_array)->array;
	} else {
		return _convert_array_from_variant<PackedByteArray>(*this);
	}
}

Variant::operator PackedInt32Array() const {
	if (type == PACKED_INT32_ARRAY) {
		return static_cast<PackedArrayRef<int32_t> *>(_data.packed_array)->array;
	} else {
		return _convert_array_from_variant<PackedInt32Array>(*this);
	}
}

Variant::operator PackedInt64Array() const {
	if (type == PACKED_INT64_ARRAY) {
		return static_cast<PackedArrayRef<int64_t> *>(_data.packed_array)->array;
	} else {
		return _convert_array_from_variant<PackedInt64Array>(*this);
	}
}

Variant::operator PackedFloat32Array() const {
	if (type == PACKED_FLOAT32_ARRAY) {
		return static_cast<PackedArrayRef<float> *>(_data.packed_array)->array;
	} else {
		return _convert_array_from_variant<PackedFloat32Array>(*this);
	}
}

Variant::operator PackedFloat64Array() const {
	if (type == PACKED_FLOAT64_ARRAY) {
		return static_cast<PackedArrayRef<double> *>(_data.packed_array)->array;
	} else {
		return _convert_array_from_variant<PackedFloat64Array>(*this);
	}
}

Variant::operator PackedStringArray() const {
	if (type == PACKED_STRING_ARRAY) {
		return static_cast<PackedArrayRef<String> *>(_data.packed_array)->array;
	} else {
		return _convert_array_from_variant<PackedStringArray>(*this);
	}
}

Variant::operator PackedVector2Array() const {
	if (type == PACKED_VECTOR2_ARRAY) {
		return static_cast<PackedArrayRef<Vector2> *>(_data.packed_array)->array;
	} else {
		return _convert_array_from_variant<PackedVector2Array>(*this);
	}
}

Variant::operator PackedVector3Array() const {
	if (type == PACKED_VECTOR3_ARRAY) {
		return static_cast<PackedArrayRef<Vector3> *>(_data.packed_array)->array;
	} else {
		return _convert_array_from_variant<PackedVector3Array>(*this);
	}
}

Variant::operator PackedColorArray() const {
	if (type == PACKED_COLOR_ARRAY) {
		return static_cast<PackedArrayRef<Color> *>(_data.packed_array)->array;
	} else {
		return _convert_array_from_variant<PackedColorArray>(*this);
	}
}

Variant::operator PackedVector4Array() const {
	if (type == PACKED_VECTOR4_ARRAY) {
		return static_cast<PackedArrayRef<Vector4> *>(_data.packed_array)->array;
	} else {
		return _convert_array_from_variant<PackedVector4Array>(*this);
	}
}

/* helpers */

Variant::operator Vector<::RID>() const {
	Array va = operator Array();
	Vector<::RID> rids;
	rids.resize(va.size());
	for (int i = 0; i < rids.size(); i++) {
		rids.write[i] = va[i];
	}
	return rids;
}

Variant::operator Vector<Plane>() const {
	Array va = operator Array();
	Vector<Plane> planes;
	int va_size = va.size();
	if (va_size == 0) {
		return planes;
	}

	planes.resize(va_size);
	Plane *w = planes.ptrw();

	for (int i = 0; i < va_size; i++) {
		w[i] = va[i];
	}

	return planes;
}

Variant::operator Vector<Face3>() const {
	PackedVector3Array va = operator PackedVector3Array();
	Vector<Face3> faces;
	int va_size = va.size();
	if (va_size == 0) {
		return faces;
	}

	faces.resize(va_size / 3);
	Face3 *w = faces.ptrw();
	const Vector3 *r = va.ptr();

	for (int i = 0; i < va_size; i++) {
		w[i / 3].vertex[i % 3] = r[i];
	}

	return faces;
}

Variant::operator Vector<Variant>() const {
	Array va = operator Array();
	Vector<Variant> variants;
	int va_size = va.size();
	if (va_size == 0) {
		return variants;
	}

	variants.resize(va_size);
	Variant *w = variants.ptrw();
	for (int i = 0; i < va_size; i++) {
		w[i] = va[i];
	}

	return variants;
}

Variant::operator Vector<StringName>() const {
	PackedStringArray from = operator PackedStringArray();
	Vector<StringName> to;
	int len = from.size();
	to.resize(len);
	for (int i = 0; i < len; i++) {
		to.write[i] = from[i];
	}
	return to;
}

template <>
IPAddress Variant::to<IPAddress>() const {
	if (type == PACKED_FLOAT32_ARRAY || type == PACKED_INT32_ARRAY || type == PACKED_FLOAT64_ARRAY || type == PACKED_INT64_ARRAY || type == PACKED_BYTE_ARRAY) {
		Vector<int> addr = operator Vector<int>();
		if (addr.size() == 4) {
			return IPAddress(addr.get(0), addr.get(1), addr.get(2), addr.get(3));
		}
	}

	return IPAddress(operator String());
}

Variant::Variant(bool in_bool) :
		type(BOOL) {
	_data._bool = in_bool;
}

Variant::Variant(int64_t in_int64) :
		type(INT) {
	_data._int = in_int64;
}

Variant::Variant(int32_t in_int32) :
		type(INT) {
	_data._int = in_int32;
}

Variant::Variant(int16_t in_int16) :
		type(INT) {
	_data._int = in_int16;
}

Variant::Variant(int8_t in_int8) :
		type(INT) {
	_data._int = in_int8;
}

Variant::Variant(Math::int_alt_t in_int_alt) :
		type(INT) {
	_data._int = in_int_alt;
}

Variant::Variant(uint64_t in_uint64) :
		type(INT) {
	_data._int = int64_t(in_uint64);
}

Variant::Variant(uint32_t in_uint32) :
		type(INT) {
	_data._int = int64_t(in_uint32);
}

Variant::Variant(uint16_t in_uint16) :
		type(INT) {
	_data._int = int64_t(in_uint16);
}

Variant::Variant(uint8_t in_uint8) :
		type(INT) {
	_data._int = int64_t(in_uint8);
}

Variant::Variant(Math::uint_alt_t in_uint_alt) :
		type(INT) {
	_data._int = in_uint_alt;
}

Variant::Variant(float in_float) :
		type(FLOAT) {
	_data._float = in_float;
}

Variant::Variant(double in_double) :
		type(FLOAT) {
	_data._float = in_double;
}

Variant::Variant(const ObjectID &in_id_arg) :
		type(INT) {
	_data._int = int64_t(in_id_arg);
}

Variant::Variant(const StringName &in_string_arg) :
		type(STRING_NAME) {
	heap_new_in_place(_data._mem, StringName(in_string_arg));
	static_assert(sizeof(StringName) <= sizeof(_data._mem));
}

Variant::Variant(const String &in_string_arg) :
		type(STRING) {
	heap_new_in_place(_data._mem, String(in_string_arg));
	static_assert(sizeof(String) <= sizeof(_data._mem));
}

Variant::Variant(const char *const in_cstring) :
		type(STRING) {
	heap_new_in_place(_data._mem, String((const char *)in_cstring));
	static_assert(sizeof(String) <= sizeof(_data._mem));
}

Variant::Variant(const char32_t *in_wstring) :
		type(STRING) {
	heap_new_in_place(_data._mem, String(in_wstring));
	static_assert(sizeof(String) <= sizeof(_data._mem));
}

Variant::Variant(const Vector3 &in_vector3) :
		type(VECTOR3) {
	heap_new_in_place(_data._mem, Vector3(in_vector3));
	static_assert(sizeof(Vector3) <= sizeof(_data._mem));
}

Variant::Variant(const Vector3i &in_vector3i) :
		type(VECTOR3I) {
	heap_new_in_place(_data._mem, Vector3i(in_vector3i));
	static_assert(sizeof(Vector3i) <= sizeof(_data._mem));
}

Variant::Variant(const Vector4 &in_vector4) :
		type(VECTOR4) {
	heap_new_in_place(_data._mem, Vector4(in_vector4));
	static_assert(sizeof(Vector4) <= sizeof(_data._mem));
}

Variant::Variant(const Vector4i &in_vector4i) :
		type(VECTOR4I) {
	heap_new_in_place(_data._mem, Vector4i(in_vector4i));
	static_assert(sizeof(Vector4i) <= sizeof(_data._mem));
}

Variant::Variant(const Vector2 &in_vector2) :
		type(VECTOR2) {
	heap_new_in_place(_data._mem, Vector2(in_vector2));
	static_assert(sizeof(Vector2) <= sizeof(_data._mem));
}

Variant::Variant(const Vector2i &in_vector2i) :
		type(VECTOR2I) {
	heap_new_in_place(_data._mem, Vector2i(in_vector2i));
	static_assert(sizeof(Vector2i) <= sizeof(_data._mem));
}

Variant::Variant(const Rect2 &in_rect2) :
		type(RECT2) {
	heap_new_in_place(_data._mem, Rect2(in_rect2));
	static_assert(sizeof(Rect2) <= sizeof(_data._mem));
}

Variant::Variant(const Rect2i &in_rect2i) :
		type(RECT2I) {
	heap_new_in_place(_data._mem, Rect2i(in_rect2i));
	static_assert(sizeof(Rect2i) <= sizeof(_data._mem));
}

Variant::Variant(const Plane &in_plane) :
		type(PLANE) {
	heap_new_in_place(_data._mem, Plane(in_plane));
	static_assert(sizeof(Plane) <= sizeof(_data._mem));
}

Variant::Variant(const ::AABB &in_aabb_arg) :
		type(AABB) {
	_data._aabb = VariantPools::alloc<::AABB>();
	heap_new_in_place(_data._aabb, ::AABB(in_aabb_arg));
}

Variant::Variant(const Basis &in_matrix) :
		type(BASIS) {
	_data._basis = VariantPools::alloc<Basis>();
	heap_new_in_place(_data._basis, Basis(in_matrix));
}

Variant::Variant(const Quaternion &in_quaternion) :
		type(QUATERNION) {
	heap_new_in_place(_data._mem, Quaternion(in_quaternion));
	static_assert(sizeof(Quaternion) <= sizeof(_data._mem));
}

Variant::Variant(const Transform3D &in_transform) :
		type(TRANSFORM3D) {
	_data._transform3d = VariantPools::alloc<Transform3D>();
	heap_new_in_place(_data._transform3d, Transform3D(in_transform));
}

Variant::Variant(const Projection &in_projection) :
		type(PROJECTION) {
	_data._projection = VariantPools::alloc<Projection>();
	heap_new_in_place(_data._projection, Projection(in_projection));
}

Variant::Variant(const Transform2D &in_transform) :
		type(TRANSFORM2D) {
	_data._transform2d = VariantPools::alloc<Transform2D>();
	heap_new_in_place(_data._transform2d, Transform2D(in_transform));
}

Variant::Variant(const Color &in_color) :
		type(COLOR) {
	heap_new_in_place(_data._mem, Color(in_color));
	static_assert(sizeof(Color) <= sizeof(_data._mem));
}

Variant::Variant(const EntityPath &in_node_path) :
		type(ENTITY_PATH) {
	heap_new_in_place(_data._mem, EntityPath(in_node_path));
	static_assert(sizeof(EntityPath) <= sizeof(_data._mem));
}

Variant::Variant(const ::RID &in_rid) :
		type(RID) {
	heap_new_in_place(_data._mem, ::RID(in_rid));
	static_assert(sizeof(::RID) <= sizeof(_data._mem));
}

Variant::Variant(const Object *in_object) :
		type(OBJECT) {
	// Mirrors ObjData::ref_pointer(Object *) but without the cleanup
	if (in_object && (!in_object->is_ref_counted() || static_cast<RefCounted *>(const_cast<Object *>(in_object))->init_ref())) {
		heap_new_in_place(_data._mem, ObjData({ in_object->get_instance_id(), const_cast<Object *>(in_object) }));
	} else {
		heap_new_in_place(_data._mem, ObjData());
	}
}

Variant::Variant(const Callable &in_callable) :
		type(CALLABLE) {
	heap_new_in_place(_data._mem, Callable(in_callable));
	static_assert(sizeof(Callable) <= sizeof(_data._mem));
}

Variant::Variant(const Signal &in_callable) :
		type(SIGNAL) {
	heap_new_in_place(_data._mem, Signal(in_callable));
	static_assert(sizeof(Signal) <= sizeof(_data._mem));
}

Variant::Variant(const Dictionary &in_dictionary) :
		type(DICTIONARY) {
	heap_new_in_place(_data._mem, Dictionary(in_dictionary));
	static_assert(sizeof(Dictionary) <= sizeof(_data._mem));
}

Variant::Variant(std::initializer_list<Variant> in_init) :
		type(ARRAY) {
	heap_new_in_place(_data._mem, Array(in_init));
}

Variant::Variant(const Array &in_array) :
		type(ARRAY) {
	heap_new_in_place(_data._mem, Array(in_array));
	static_assert(sizeof(Array) <= sizeof(_data._mem));
}

Variant::Variant(const PackedByteArray &in_byte_array) :
		type(PACKED_BYTE_ARRAY) {
	_data.packed_array = PackedArrayRef<uint8_t>::create(in_byte_array);
}

Variant::Variant(const PackedInt32Array &in_int32_array) :
		type(PACKED_INT32_ARRAY) {
	_data.packed_array = PackedArrayRef<int32_t>::create(in_int32_array);
}

Variant::Variant(const PackedInt64Array &in_int64_array) :
		type(PACKED_INT64_ARRAY) {
	_data.packed_array = PackedArrayRef<int64_t>::create(in_int64_array);
}

Variant::Variant(const PackedFloat32Array &in_float32_array) :
		type(PACKED_FLOAT32_ARRAY) {
	_data.packed_array = PackedArrayRef<float>::create(in_float32_array);
}

Variant::Variant(const PackedFloat64Array &in_float64_array) :
		type(PACKED_FLOAT64_ARRAY) {
	_data.packed_array = PackedArrayRef<double>::create(in_float64_array);
}

Variant::Variant(const PackedStringArray &in_string_array) :
		type(PACKED_STRING_ARRAY) {
	_data.packed_array = PackedArrayRef<String>::create(in_string_array);
}

Variant::Variant(const PackedVector2Array &in_vector2_array) :
		type(PACKED_VECTOR2_ARRAY) {
	_data.packed_array = PackedArrayRef<Vector2>::create(in_vector2_array);
}

Variant::Variant(const PackedVector3Array &in_vector3_array) :
		type(PACKED_VECTOR3_ARRAY) {
	_data.packed_array = PackedArrayRef<Vector3>::create(in_vector3_array);
}

Variant::Variant(const PackedColorArray &in_color_array) :
		type(PACKED_COLOR_ARRAY) {
	_data.packed_array = PackedArrayRef<Color>::create(in_color_array);
}

Variant::Variant(const PackedVector4Array &in_vector4_array) :
		type(PACKED_VECTOR4_ARRAY) {
	_data.packed_array = PackedArrayRef<Vector4>::create(in_vector4_array);
}

/* helpers */
Variant::Variant(const Vector<::RID> &in_array) :
		type(ARRAY) {
	Array *rid_array = heap_new_in_place(_data._mem, Array);

	rid_array->resize(in_array.size());

	for (int i = 0; i < in_array.size(); i++) {
		rid_array->set(i, Variant(in_array[i]));
	}
}

Variant::Variant(const Vector<Plane> &in_array) :
		type(ARRAY) {
	Array *plane_array = heap_new_in_place(_data._mem, Array);

	plane_array->resize(in_array.size());

	for (int i = 0; i < in_array.size(); i++) {
		plane_array->operator[](i) = Variant(in_array[i]);
	}
}

Variant::Variant(const Vector<Face3> &in_face_array) {
	PackedVector3Array vertices;
	int face_count = in_face_array.size();
	vertices.resize(face_count * 3);

	if (face_count) {
		const Face3 *r = in_face_array.ptr();
		Vector3 *w = vertices.ptrw();

		for (int i = 0; i < face_count; i++) {
			for (int j = 0; j < 3; j++) {
				w[i * 3 + j] = r[i].vertex[j];
			}
		}
	}

	*this = vertices;
}

Variant::Variant(const Vector<Variant> &in_array) {
	Array arr;
	arr.resize(in_array.size());
	for (int i = 0; i < in_array.size(); i++) {
		arr[i] = in_array[i];
	}
	*this = arr;
}

Variant::Variant(const Vector<StringName> &in_array) {
	PackedStringArray v;
	int len = in_array.size();
	v.resize(len);
	for (int i = 0; i < len; i++) {
		v.set(i, in_array[i]);
	}
	*this = v;
}

void Variant::operator=(const Variant &in_variant) {
	if (unlikely(this == &in_variant)) {
		return;
	}

	if (unlikely(type != in_variant.type)) {
		reference(in_variant);
		return;
	}

	switch (in_variant.type) {
		case NIL: {
			// none
		} break;

		// atomic types
		case BOOL: {
			_data._bool = in_variant._data._bool;
		} break;
		case INT: {
			_data._int = in_variant._data._int;
		} break;
		case FLOAT: {
			_data._float = in_variant._data._float;
		} break;
		case STRING: {
			*reinterpret_cast<String *>(_data._mem) = *reinterpret_cast<const String *>(in_variant._data._mem);
		} break;

		// math types
		case VECTOR2: {
			*reinterpret_cast<Vector2 *>(_data._mem) = *reinterpret_cast<const Vector2 *>(in_variant._data._mem);
		} break;
		case VECTOR2I: {
			*reinterpret_cast<Vector2i *>(_data._mem) = *reinterpret_cast<const Vector2i *>(in_variant._data._mem);
		} break;
		case RECT2: {
			*reinterpret_cast<Rect2 *>(_data._mem) = *reinterpret_cast<const Rect2 *>(in_variant._data._mem);
		} break;
		case RECT2I: {
			*reinterpret_cast<Rect2i *>(_data._mem) = *reinterpret_cast<const Rect2i *>(in_variant._data._mem);
		} break;
		case TRANSFORM2D: {
			*_data._transform2d = *(in_variant._data._transform2d);
		} break;
		case VECTOR3: {
			*reinterpret_cast<Vector3 *>(_data._mem) = *reinterpret_cast<const Vector3 *>(in_variant._data._mem);
		} break;
		case VECTOR3I: {
			*reinterpret_cast<Vector3i *>(_data._mem) = *reinterpret_cast<const Vector3i *>(in_variant._data._mem);
		} break;
		case VECTOR4: {
			*reinterpret_cast<Vector4 *>(_data._mem) = *reinterpret_cast<const Vector4 *>(in_variant._data._mem);
		} break;
		case VECTOR4I: {
			*reinterpret_cast<Vector4i *>(_data._mem) = *reinterpret_cast<const Vector4i *>(in_variant._data._mem);
		} break;
		case PLANE: {
			*reinterpret_cast<Plane *>(_data._mem) = *reinterpret_cast<const Plane *>(in_variant._data._mem);
		} break;

		case AABB: {
			*_data._aabb = *(in_variant._data._aabb);
		} break;
		case QUATERNION: {
			*reinterpret_cast<Quaternion *>(_data._mem) = *reinterpret_cast<const Quaternion *>(in_variant._data._mem);
		} break;
		case BASIS: {
			*_data._basis = *(in_variant._data._basis);
		} break;
		case TRANSFORM3D: {
			*_data._transform3d = *(in_variant._data._transform3d);
		} break;
		case PROJECTION: {
			*_data._projection = *(in_variant._data._projection);
		} break;

		// misc types
		case COLOR: {
			*reinterpret_cast<Color *>(_data._mem) = *reinterpret_cast<const Color *>(in_variant._data._mem);
		} break;
		case RID: {
			*reinterpret_cast<::RID *>(_data._mem) = *reinterpret_cast<const ::RID *>(in_variant._data._mem);
		} break;
		case OBJECT: {
			_get_obj().ref(in_variant._get_obj());
		} break;
		case CALLABLE: {
			*reinterpret_cast<Callable *>(_data._mem) = *reinterpret_cast<const Callable *>(in_variant._data._mem);
		} break;
		case SIGNAL: {
			*reinterpret_cast<Signal *>(_data._mem) = *reinterpret_cast<const Signal *>(in_variant._data._mem);
		} break;

		case STRING_NAME: {
			*reinterpret_cast<StringName *>(_data._mem) = *reinterpret_cast<const StringName *>(in_variant._data._mem);
		} break;
		case ENTITY_PATH: {
			*reinterpret_cast<EntityPath *>(_data._mem) = *reinterpret_cast<const EntityPath *>(in_variant._data._mem);
		} break;
		case DICTIONARY: {
			*reinterpret_cast<Dictionary *>(_data._mem) = *reinterpret_cast<const Dictionary *>(in_variant._data._mem);
		} break;
		case ARRAY: {
			*reinterpret_cast<Array *>(_data._mem) = *reinterpret_cast<const Array *>(in_variant._data._mem);
		} break;

		// arrays
		case PACKED_BYTE_ARRAY: {
			_data.packed_array = PackedArrayRef<uint8_t>::reference_from(_data.packed_array, in_variant._data.packed_array);
		} break;
		case PACKED_INT32_ARRAY: {
			_data.packed_array = PackedArrayRef<int32_t>::reference_from(_data.packed_array, in_variant._data.packed_array);
		} break;
		case PACKED_INT64_ARRAY: {
			_data.packed_array = PackedArrayRef<int64_t>::reference_from(_data.packed_array, in_variant._data.packed_array);
		} break;
		case PACKED_FLOAT32_ARRAY: {
			_data.packed_array = PackedArrayRef<float>::reference_from(_data.packed_array, in_variant._data.packed_array);
		} break;
		case PACKED_FLOAT64_ARRAY: {
			_data.packed_array = PackedArrayRef<double>::reference_from(_data.packed_array, in_variant._data.packed_array);
		} break;
		case PACKED_STRING_ARRAY: {
			_data.packed_array = PackedArrayRef<String>::reference_from(_data.packed_array, in_variant._data.packed_array);
		} break;
		case PACKED_VECTOR2_ARRAY: {
			_data.packed_array = PackedArrayRef<Vector2>::reference_from(_data.packed_array, in_variant._data.packed_array);
		} break;
		case PACKED_VECTOR3_ARRAY: {
			_data.packed_array = PackedArrayRef<Vector3>::reference_from(_data.packed_array, in_variant._data.packed_array);
		} break;
		case PACKED_COLOR_ARRAY: {
			_data.packed_array = PackedArrayRef<Color>::reference_from(_data.packed_array, in_variant._data.packed_array);
		} break;
		case PACKED_VECTOR4_ARRAY: {
			_data.packed_array = PackedArrayRef<Vector4>::reference_from(_data.packed_array, in_variant._data.packed_array);
		} break;
		default: {
		}
	}
}

Variant::Variant(const IPAddress &in_address) :
		type(STRING) {
	heap_new_in_place(_data._mem, String(in_address));
}

Variant::Variant(const Variant &in_variant) {
	reference(in_variant);
}

uint32_t Variant::hash() const {
	return recursive_hash(0);
}

bool Variant::identity_compare(const Variant &in_variant) const {
	if (type != in_variant.type) {
		return false;
	}

	switch (type) {
		case OBJECT: {
			return _get_obj().id == in_variant._get_obj().id;
		} break;

		case DICTIONARY: {
			const Dictionary &l = *(reinterpret_cast<const Dictionary *>(_data._mem));
			const Dictionary &r = *(reinterpret_cast<const Dictionary *>(in_variant._data._mem));
			return l.id() == r.id();
		} break;

		case ARRAY: {
			const Array &l = *(reinterpret_cast<const Array *>(_data._mem));
			const Array &r = *(reinterpret_cast<const Array *>(in_variant._data._mem));
			return l.id() == r.id();
		} break;

		case PACKED_BYTE_ARRAY:
		case PACKED_INT32_ARRAY:
		case PACKED_INT64_ARRAY:
		case PACKED_FLOAT32_ARRAY:
		case PACKED_FLOAT64_ARRAY:
		case PACKED_STRING_ARRAY:
		case PACKED_VECTOR2_ARRAY:
		case PACKED_VECTOR3_ARRAY:
		case PACKED_COLOR_ARRAY:
		case PACKED_VECTOR4_ARRAY: {
			return _data.packed_array == in_variant._data.packed_array;
		} break;

		default: {
			return hash_compare(in_variant);
		}
	}
}

bool StringLikeVariantComparator::compare(const Variant &in_lhs, const Variant &in_rhs) {
	if (in_lhs.hash_compare(in_rhs)) {
		return true;
	}
	if (in_lhs.get_type() == Variant::STRING && in_rhs.get_type() == Variant::STRING_NAME) {
		return *VariantInternal::get_string(&in_lhs) == *VariantInternal::get_string_name(&in_rhs);
	}
	if (in_lhs.get_type() == Variant::STRING_NAME && in_rhs.get_type() == Variant::STRING) {
		return *VariantInternal::get_string_name(&in_lhs) == *VariantInternal::get_string(&in_rhs);
	}
	return false;
}

bool StringLikeVariantOrder::compare(const Variant &in_lhs, const Variant &in_rhs) {
	if (in_lhs.get_type() == Variant::STRING) {
		const String &lhs = *VariantInternal::get_string(&in_lhs);
		if (in_rhs.get_type() == Variant::STRING) {
			return StringName::AlphCompare::compare(lhs, *VariantInternal::get_string(&in_rhs));
		} else if (in_rhs.get_type() == Variant::STRING_NAME) {
			return StringName::AlphCompare::compare(lhs, *VariantInternal::get_string_name(&in_rhs));
		}
	} else if (in_lhs.get_type() == Variant::STRING_NAME) {
		const StringName &lhs = *VariantInternal::get_string_name(&in_lhs);
		if (in_rhs.get_type() == Variant::STRING) {
			return StringName::AlphCompare::compare(lhs, *VariantInternal::get_string(&in_rhs));
		} else if (in_rhs.get_type() == Variant::STRING_NAME) {
			return StringName::AlphCompare::compare(lhs, *VariantInternal::get_string_name(&in_rhs));
		}
	}

	return in_lhs < in_rhs;
}

bool Variant::is_ref_counted() const {
	return type == OBJECT && _get_obj().id.is_ref_counted();
}

bool Variant::is_type_shared(Variant::Type in_type_arg) {
	switch (in_type_arg) {
		case OBJECT:
		case DICTIONARY:
		case ARRAY:
		// NOTE: Packed array constructors **do** copies (unlike `Array()` and `Dictionary()`),
		// whereas they pass by reference when inside a `Variant`.
		case PACKED_BYTE_ARRAY:
		case PACKED_INT32_ARRAY:
		case PACKED_INT64_ARRAY:
		case PACKED_FLOAT32_ARRAY:
		case PACKED_FLOAT64_ARRAY:
		case PACKED_STRING_ARRAY:
		case PACKED_VECTOR2_ARRAY:
		case PACKED_VECTOR3_ARRAY:
		case PACKED_COLOR_ARRAY:
		case PACKED_VECTOR4_ARRAY:
			return true;
		default:
			return false;
	}
}

bool Variant::is_shared() const {
	return is_type_shared(type);
}

bool Variant::is_read_only() const {
	switch (type) {
		case ARRAY:
			return reinterpret_cast<const Array *>(_data._mem)->is_read_only();
		case DICTIONARY:
			return reinterpret_cast<const Dictionary *>(_data._mem)->is_read_only();
		default:
			return false;
	}
}

void Variant::_variant_call_error(const String &in_method, Callable::CallError &out_error_arg) {
	switch (out_error_arg.error) {
		case Callable::CallError::CALL_ERROR_INVALID_ARGUMENT: {
			String err = "Invalid type for argument #" + itos(out_error_arg.argument) + ", expected '" + Variant::get_type_name(Variant::Type(out_error_arg.expected)) + "'.";
			PRINT_ERROR(err.utf8().get_data());

		} break;
		case Callable::CallError::CALL_ERROR_INVALID_METHOD: {
			String err = "Invalid method '" + in_method + "' for type '" + Variant::get_type_name(type) + "'.";
			PRINT_ERROR(err.utf8().get_data());
		} break;
		case Callable::CallError::CALL_ERROR_TOO_MANY_ARGUMENTS: {
			String err = "Too many arguments for method '" + in_method + "'";
			PRINT_ERROR(err.utf8().get_data());
		} break;
		default: {
		}
	}
}

void Variant::construct_from_string(const String &in_string_arg, Variant &out_value_arg, ObjectConstruct in_obj_construct, void *in_construct_ud) {
	out_value_arg = Variant();
}

String Variant::get_construct_string() const {
	String vars;
	VariantWriter::write_to_string(*this, vars, false);

	return vars;
}

String Variant::get_call_error_text(const StringName &in_method, const Variant **in_argptrs, int in_argcount, const Callable::CallError &in_ce) {
	return get_call_error_text(nullptr, in_method, in_argptrs, in_argcount, in_ce);
}

String Variant::get_call_error_text(Object *in_base, const StringName &in_method, const Variant **in_argptrs, int in_argcount, const Callable::CallError &in_ce) {
	String err_text;

	if (in_ce.error == Callable::CallError::CALL_ERROR_INVALID_ARGUMENT) {
		int errorarg = in_ce.argument;
		if (in_argptrs) {
			err_text = "Cannot convert argument " + itos(errorarg + 1) + " from " + Variant::get_type_name(in_argptrs[errorarg]->get_type()) + " to " + Variant::get_type_name(Variant::Type(in_ce.expected));
		} else {
			err_text = "Cannot convert argument " + itos(errorarg + 1) + " from [missing argptr, type unknown] to " + Variant::get_type_name(Variant::Type(in_ce.expected));
		}
	} else if (in_ce.error == Callable::CallError::CALL_ERROR_TOO_MANY_ARGUMENTS) {
		err_text = "Method expected " + itos(in_ce.expected) + " argument(s), but called with " + itos(in_argcount);
	} else if (in_ce.error == Callable::CallError::CALL_ERROR_TOO_FEW_ARGUMENTS) {
		err_text = "Method expected " + itos(in_ce.expected) + " argument(s), but called with " + itos(in_argcount);
	} else if (in_ce.error == Callable::CallError::CALL_ERROR_INVALID_METHOD) {
		err_text = "Method not found";
	} else if (in_ce.error == Callable::CallError::CALL_ERROR_INSTANCE_IS_NULL) {
		err_text = "Instance is null";
	} else if (in_ce.error == Callable::CallError::CALL_ERROR_METHOD_NOT_CONST) {
		err_text = "Method not const in const instance";
	} else if (in_ce.error == Callable::CallError::CALL_OK) {
		return "Call OK";
	}

	String base_text;
	if (in_base) {
		base_text = in_base->get_class();
		Ref<Resource> script = in_base->get_script();
		if (script.is_valid() && script->get_path().is_resource_file()) {
			base_text += "(" + script->get_path().get_file() + ")";
		}
		base_text += "::";
	}
	return "'" + base_text + String(in_method) + "': " + err_text;
}

String Variant::get_callable_error_text(const Callable &in_callable, const Variant **in_argptrs, int in_argcount, const Callable::CallError &in_ce) {
	Vector<Variant> binds;
	in_callable.get_bound_arguments_ref(binds);

	int args_unbound = in_callable.get_unbound_arguments_count();

	if (in_argcount - args_unbound < 0) {
		return "Callable unbinds " + itos(args_unbound) + " arguments, but called with " + itos(in_argcount);
	} else {
		Vector<const Variant *> argptrs;
		argptrs.resize(in_argcount - args_unbound + binds.size());
		for (int i = 0; i < in_argcount - args_unbound; i++) {
			argptrs.write[i] = in_argptrs[i];
		}
		for (int i = 0; i < binds.size(); i++) {
			argptrs.write[i + in_argcount - args_unbound] = &binds[i];
		}
		return get_call_error_text(in_callable.get_object(), in_callable.get_method(), (const Variant **)argptrs.ptr(), argptrs.size(), in_ce);
	}
}

void Variant::register_types() {
	_register_variant_class_descriptors();
	_register_variant_operators();
	_register_variant_methods();
	_register_variant_setters_getters();
	_register_variant_constructors();
	_register_variant_destructors();
	_register_variant_utility_functions();
}
void Variant::unregister_types() {
	_unregister_variant_operators();
	_unregister_variant_methods();
	_unregister_variant_setters_getters();
	_unregister_variant_destructors();
	_unregister_variant_utility_functions();
	_unregister_variant_class_descriptors();
}
