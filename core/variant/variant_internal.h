/**************************************************************************/
/*  variant_internal.h                                                    */

#pragma once

#include "core/variant/type_info.h"
#include "core/variant/variant.h"
#include "core/variant/variant_pools.h"

// For use when you want to access the internal pointer of a Variant directly.
// Use with caution. You need to be sure that the type is correct.

class RefCounted;

template <typename T>
struct NativeExtensionPtr;

class VariantInternal {
	friend class Variant;

public:
	// Set type.
	_FORCE_INLINE_ static void set_type(Variant &out_variant, Variant::Type in_type_arg) {
		out_variant.type = in_type_arg;
	}

	_FORCE_INLINE_ static void initialize(Variant *out_variant, Variant::Type in_type_arg) {
		out_variant->clear();
		out_variant->type = in_type_arg;

		switch (in_type_arg) {
			case Variant::STRING:
				init_string(out_variant);
				break;
			case Variant::TRANSFORM2D:
				init_transform2d(out_variant);
				break;
			case Variant::QUATERNION:
				init_quaternion(out_variant);
				break;
			case Variant::AABB:
				init_aabb(out_variant);
				break;
			case Variant::BASIS:
				init_basis(out_variant);
				break;
			case Variant::TRANSFORM3D:
				init_transform3d(out_variant);
				break;
			case Variant::PROJECTION:
				init_projection(out_variant);
				break;
			case Variant::COLOR:
				init_color(out_variant);
				break;
			case Variant::STRING_NAME:
				init_string_name(out_variant);
				break;
			case Variant::ENTITY_PATH:
				init_node_path(out_variant);
				break;
			case Variant::CALLABLE:
				init_callable(out_variant);
				break;
			case Variant::SIGNAL:
				init_signal(out_variant);
				break;
			case Variant::DICTIONARY:
				init_dictionary(out_variant);
				break;
			case Variant::ARRAY:
				init_array(out_variant);
				break;
			case Variant::PACKED_BYTE_ARRAY:
				init_byte_array(out_variant);
				break;
			case Variant::PACKED_INT32_ARRAY:
				init_int32_array(out_variant);
				break;
			case Variant::PACKED_INT64_ARRAY:
				init_int64_array(out_variant);
				break;
			case Variant::PACKED_FLOAT32_ARRAY:
				init_float32_array(out_variant);
				break;
			case Variant::PACKED_FLOAT64_ARRAY:
				init_float64_array(out_variant);
				break;
			case Variant::PACKED_STRING_ARRAY:
				init_string_array(out_variant);
				break;
			case Variant::PACKED_VECTOR2_ARRAY:
				init_vector2_array(out_variant);
				break;
			case Variant::PACKED_VECTOR3_ARRAY:
				init_vector3_array(out_variant);
				break;
			case Variant::PACKED_COLOR_ARRAY:
				init_color_array(out_variant);
				break;
			case Variant::PACKED_VECTOR4_ARRAY:
				init_vector4_array(out_variant);
				break;
			case Variant::OBJECT:
				init_object(out_variant);
				break;
			default:
				break;
		}
	}

	// Atomic types.
	_FORCE_INLINE_ static bool *get_bool(Variant *in_variant) { return &in_variant->_data._bool; }
	_FORCE_INLINE_ static const bool *get_bool(const Variant *in_variant) { return &in_variant->_data._bool; }
	_FORCE_INLINE_ static int64_t *get_int(Variant *in_variant) { return &in_variant->_data._int; }
	_FORCE_INLINE_ static const int64_t *get_int(const Variant *in_variant) { return &in_variant->_data._int; }
	_FORCE_INLINE_ static double *get_float(Variant *in_variant) { return &in_variant->_data._float; }
	_FORCE_INLINE_ static const double *get_float(const Variant *in_variant) { return &in_variant->_data._float; }
	_FORCE_INLINE_ static String *get_string(Variant *in_variant) { return reinterpret_cast<String *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static const String *get_string(const Variant *in_variant) { return reinterpret_cast<const String *>(in_variant->_data._mem); }

	// Math types.
	_FORCE_INLINE_ static Vector2 *get_vector2(Variant *in_variant) { return reinterpret_cast<Vector2 *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static const Vector2 *get_vector2(const Variant *in_variant) { return reinterpret_cast<const Vector2 *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static Vector2i *get_vector2i(Variant *in_variant) { return reinterpret_cast<Vector2i *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static const Vector2i *get_vector2i(const Variant *in_variant) { return reinterpret_cast<const Vector2i *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static Rect2 *get_rect2(Variant *in_variant) { return reinterpret_cast<Rect2 *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static const Rect2 *get_rect2(const Variant *in_variant) { return reinterpret_cast<const Rect2 *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static Rect2i *get_rect2i(Variant *in_variant) { return reinterpret_cast<Rect2i *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static const Rect2i *get_rect2i(const Variant *in_variant) { return reinterpret_cast<const Rect2i *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static Vector3 *get_vector3(Variant *in_variant) { return reinterpret_cast<Vector3 *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static const Vector3 *get_vector3(const Variant *in_variant) { return reinterpret_cast<const Vector3 *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static Vector3i *get_vector3i(Variant *in_variant) { return reinterpret_cast<Vector3i *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static const Vector3i *get_vector3i(const Variant *in_variant) { return reinterpret_cast<const Vector3i *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static Vector4 *get_vector4(Variant *in_variant) { return reinterpret_cast<Vector4 *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static const Vector4 *get_vector4(const Variant *in_variant) { return reinterpret_cast<const Vector4 *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static Vector4i *get_vector4i(Variant *in_variant) { return reinterpret_cast<Vector4i *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static const Vector4i *get_vector4i(const Variant *in_variant) { return reinterpret_cast<const Vector4i *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static Transform2D *get_transform2d(Variant *in_variant) { return in_variant->_data._transform2d; }
	_FORCE_INLINE_ static const Transform2D *get_transform2d(const Variant *in_variant) { return in_variant->_data._transform2d; }
	_FORCE_INLINE_ static Plane *get_plane(Variant *in_variant) { return reinterpret_cast<Plane *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static const Plane *get_plane(const Variant *in_variant) { return reinterpret_cast<const Plane *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static Quaternion *get_quaternion(Variant *in_variant) { return reinterpret_cast<Quaternion *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static const Quaternion *get_quaternion(const Variant *in_variant) { return reinterpret_cast<const Quaternion *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static ::AABB *get_aabb(Variant *in_variant) { return in_variant->_data._aabb; }
	_FORCE_INLINE_ static const ::AABB *get_aabb(const Variant *in_variant) { return in_variant->_data._aabb; }
	_FORCE_INLINE_ static Basis *get_basis(Variant *in_variant) { return in_variant->_data._basis; }
	_FORCE_INLINE_ static const Basis *get_basis(const Variant *in_variant) { return in_variant->_data._basis; }
	_FORCE_INLINE_ static Transform3D *get_transform(Variant *in_variant) { return in_variant->_data._transform3d; }
	_FORCE_INLINE_ static const Transform3D *get_transform(const Variant *in_variant) { return in_variant->_data._transform3d; }
	_FORCE_INLINE_ static Projection *get_projection(Variant *in_variant) { return in_variant->_data._projection; }
	_FORCE_INLINE_ static const Projection *get_projection(const Variant *in_variant) { return in_variant->_data._projection; }

	// Misc types.
	_FORCE_INLINE_ static Color *get_color(Variant *in_variant) { return reinterpret_cast<Color *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static const Color *get_color(const Variant *in_variant) { return reinterpret_cast<const Color *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static StringName *get_string_name(Variant *in_variant) { return reinterpret_cast<StringName *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static const StringName *get_string_name(const Variant *in_variant) { return reinterpret_cast<const StringName *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static EntityPath *get_node_path(Variant *in_variant) { return reinterpret_cast<EntityPath *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static const EntityPath *get_node_path(const Variant *in_variant) { return reinterpret_cast<const EntityPath *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static ::RID *get_rid(Variant *in_variant) { return reinterpret_cast<::RID *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static const ::RID *get_rid(const Variant *in_variant) { return reinterpret_cast<const ::RID *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static Callable *get_callable(Variant *in_variant) { return reinterpret_cast<Callable *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static const Callable *get_callable(const Variant *in_variant) { return reinterpret_cast<const Callable *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static Signal *get_signal(Variant *in_variant) { return reinterpret_cast<Signal *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static const Signal *get_signal(const Variant *in_variant) { return reinterpret_cast<const Signal *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static Dictionary *get_dictionary(Variant *in_variant) { return reinterpret_cast<Dictionary *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static const Dictionary *get_dictionary(const Variant *in_variant) { return reinterpret_cast<const Dictionary *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static Array *get_array(Variant *in_variant) { return reinterpret_cast<Array *>(in_variant->_data._mem); }
	_FORCE_INLINE_ static const Array *get_array(const Variant *in_variant) { return reinterpret_cast<const Array *>(in_variant->_data._mem); }

	// Typed arrays.
	_FORCE_INLINE_ static PackedByteArray *get_byte_array(Variant *in_variant) { return &static_cast<Variant::PackedArrayRef<uint8_t> *>(in_variant->_data.packed_array)->array; }
	_FORCE_INLINE_ static const PackedByteArray *get_byte_array(const Variant *in_variant) { return &static_cast<const Variant::PackedArrayRef<uint8_t> *>(in_variant->_data.packed_array)->array; }
	_FORCE_INLINE_ static PackedInt32Array *get_int32_array(Variant *in_variant) { return &static_cast<Variant::PackedArrayRef<int32_t> *>(in_variant->_data.packed_array)->array; }
	_FORCE_INLINE_ static const PackedInt32Array *get_int32_array(const Variant *in_variant) { return &static_cast<const Variant::PackedArrayRef<int32_t> *>(in_variant->_data.packed_array)->array; }
	_FORCE_INLINE_ static PackedInt64Array *get_int64_array(Variant *in_variant) { return &static_cast<Variant::PackedArrayRef<int64_t> *>(in_variant->_data.packed_array)->array; }
	_FORCE_INLINE_ static const PackedInt64Array *get_int64_array(const Variant *in_variant) { return &static_cast<const Variant::PackedArrayRef<int64_t> *>(in_variant->_data.packed_array)->array; }
	_FORCE_INLINE_ static PackedFloat32Array *get_float32_array(Variant *in_variant) { return &static_cast<Variant::PackedArrayRef<float> *>(in_variant->_data.packed_array)->array; }
	_FORCE_INLINE_ static const PackedFloat32Array *get_float32_array(const Variant *in_variant) { return &static_cast<const Variant::PackedArrayRef<float> *>(in_variant->_data.packed_array)->array; }
	_FORCE_INLINE_ static PackedFloat64Array *get_float64_array(Variant *in_variant) { return &static_cast<Variant::PackedArrayRef<double> *>(in_variant->_data.packed_array)->array; }
	_FORCE_INLINE_ static const PackedFloat64Array *get_float64_array(const Variant *in_variant) { return &static_cast<const Variant::PackedArrayRef<double> *>(in_variant->_data.packed_array)->array; }
	_FORCE_INLINE_ static PackedStringArray *get_string_array(Variant *in_variant) { return &static_cast<Variant::PackedArrayRef<String> *>(in_variant->_data.packed_array)->array; }
	_FORCE_INLINE_ static const PackedStringArray *get_string_array(const Variant *in_variant) { return &static_cast<const Variant::PackedArrayRef<String> *>(in_variant->_data.packed_array)->array; }
	_FORCE_INLINE_ static PackedVector2Array *get_vector2_array(Variant *in_variant) { return &static_cast<Variant::PackedArrayRef<Vector2> *>(in_variant->_data.packed_array)->array; }
	_FORCE_INLINE_ static const PackedVector2Array *get_vector2_array(const Variant *in_variant) { return &static_cast<const Variant::PackedArrayRef<Vector2> *>(in_variant->_data.packed_array)->array; }
	_FORCE_INLINE_ static PackedVector3Array *get_vector3_array(Variant *in_variant) { return &static_cast<Variant::PackedArrayRef<Vector3> *>(in_variant->_data.packed_array)->array; }
	_FORCE_INLINE_ static const PackedVector3Array *get_vector3_array(const Variant *in_variant) { return &static_cast<const Variant::PackedArrayRef<Vector3> *>(in_variant->_data.packed_array)->array; }
	_FORCE_INLINE_ static PackedColorArray *get_color_array(Variant *in_variant) { return &static_cast<Variant::PackedArrayRef<Color> *>(in_variant->_data.packed_array)->array; }
	_FORCE_INLINE_ static const PackedColorArray *get_color_array(const Variant *in_variant) { return &static_cast<const Variant::PackedArrayRef<Color> *>(in_variant->_data.packed_array)->array; }
	_FORCE_INLINE_ static PackedVector4Array *get_vector4_array(Variant *in_variant) { return &static_cast<Variant::PackedArrayRef<Vector4> *>(in_variant->_data.packed_array)->array; }
	_FORCE_INLINE_ static const PackedVector4Array *get_vector4_array(const Variant *in_variant) { return &static_cast<const Variant::PackedArrayRef<Vector4> *>(in_variant->_data.packed_array)->array; }

	_FORCE_INLINE_ static Object **get_object(Variant *in_variant) { return (Object **)&in_variant->_get_obj().obj; }
	_FORCE_INLINE_ static const Object **get_object(const Variant *in_variant) { return (const Object **)&in_variant->_get_obj().obj; }

	_FORCE_INLINE_ static const ObjectID get_object_id(const Variant *in_variant) { return in_variant->_get_obj().id; }

	template <typename T>
	_FORCE_INLINE_ static void init_generic(Variant *out_variant) {
		out_variant->type = GetTypeInfo<T>::VARIANT_TYPE;
	}

	// Should be in the same order as Variant::Type for consistency.
	// Those primitive and vector types don't need an `init_` method:
	// Nil, bool, float, Vector2/i, Rect2/i, Vector3/i, Plane, RID.
	// Object is a special case, handled via `object_reset_data`.
	_FORCE_INLINE_ static void init_string(Variant *out_variant) {
		heap_new_in_place(out_variant->_data._mem, String);
		out_variant->type = Variant::STRING;
	}
	_FORCE_INLINE_ static void init_transform2d(Variant *out_variant) {
		out_variant->_data._transform2d = VariantPools::alloc<Transform2D>();
		heap_new_in_place(out_variant->_data._transform2d, Transform2D);
		out_variant->type = Variant::TRANSFORM2D;
	}
	_FORCE_INLINE_ static void init_quaternion(Variant *out_variant) {
		heap_new_in_place(out_variant->_data._mem, Quaternion);
		out_variant->type = Variant::QUATERNION;
	}
	_FORCE_INLINE_ static void init_aabb(Variant *out_variant) {
		out_variant->_data._aabb = VariantPools::alloc<AABB>();
		heap_new_in_place(out_variant->_data._aabb, AABB);
		out_variant->type = Variant::AABB;
	}
	_FORCE_INLINE_ static void init_basis(Variant *out_variant) {
		out_variant->_data._basis = VariantPools::alloc<Basis>();
		heap_new_in_place(out_variant->_data._basis, Basis);
		out_variant->type = Variant::BASIS;
	}
	_FORCE_INLINE_ static void init_transform3d(Variant *out_variant) {
		out_variant->_data._transform3d = VariantPools::alloc<Transform3D>();
		heap_new_in_place(out_variant->_data._transform3d, Transform3D);
		out_variant->type = Variant::TRANSFORM3D;
	}
	_FORCE_INLINE_ static void init_projection(Variant *out_variant) {
		out_variant->_data._projection = VariantPools::alloc<Projection>();
		heap_new_in_place(out_variant->_data._projection, Projection);
		out_variant->type = Variant::PROJECTION;
	}
	_FORCE_INLINE_ static void init_color(Variant *out_variant) {
		heap_new_in_place(out_variant->_data._mem, Color);
		out_variant->type = Variant::COLOR;
	}
	_FORCE_INLINE_ static void init_string_name(Variant *out_variant) {
		heap_new_in_place(out_variant->_data._mem, StringName);
		out_variant->type = Variant::STRING_NAME;
	}
	_FORCE_INLINE_ static void init_node_path(Variant *out_variant) {
		heap_new_in_place(out_variant->_data._mem, EntityPath);
		out_variant->type = Variant::ENTITY_PATH;
	}
	_FORCE_INLINE_ static void init_callable(Variant *out_variant) {
		heap_new_in_place(out_variant->_data._mem, Callable);
		out_variant->type = Variant::CALLABLE;
	}
	_FORCE_INLINE_ static void init_signal(Variant *out_variant) {
		heap_new_in_place(out_variant->_data._mem, Signal);
		out_variant->type = Variant::SIGNAL;
	}
	_FORCE_INLINE_ static void init_dictionary(Variant *out_variant) {
		heap_new_in_place(out_variant->_data._mem, Dictionary);
		out_variant->type = Variant::DICTIONARY;
	}
	_FORCE_INLINE_ static void init_array(Variant *out_variant) {
		heap_new_in_place(out_variant->_data._mem, Array);
		out_variant->type = Variant::ARRAY;
	}
	_FORCE_INLINE_ static void init_byte_array(Variant *out_variant) {
		out_variant->_data.packed_array = Variant::PackedArrayRef<uint8_t>::create(Vector<uint8_t>());
		out_variant->type = Variant::PACKED_BYTE_ARRAY;
	}
	_FORCE_INLINE_ static void init_int32_array(Variant *out_variant) {
		out_variant->_data.packed_array = Variant::PackedArrayRef<int32_t>::create(Vector<int32_t>());
		out_variant->type = Variant::PACKED_INT32_ARRAY;
	}
	_FORCE_INLINE_ static void init_int64_array(Variant *out_variant) {
		out_variant->_data.packed_array = Variant::PackedArrayRef<int64_t>::create(Vector<int64_t>());
		out_variant->type = Variant::PACKED_INT64_ARRAY;
	}
	_FORCE_INLINE_ static void init_float32_array(Variant *out_variant) {
		out_variant->_data.packed_array = Variant::PackedArrayRef<float>::create(Vector<float>());
		out_variant->type = Variant::PACKED_FLOAT32_ARRAY;
	}
	_FORCE_INLINE_ static void init_float64_array(Variant *out_variant) {
		out_variant->_data.packed_array = Variant::PackedArrayRef<double>::create(Vector<double>());
		out_variant->type = Variant::PACKED_FLOAT64_ARRAY;
	}
	_FORCE_INLINE_ static void init_string_array(Variant *out_variant) {
		out_variant->_data.packed_array = Variant::PackedArrayRef<String>::create(Vector<String>());
		out_variant->type = Variant::PACKED_STRING_ARRAY;
	}
	_FORCE_INLINE_ static void init_vector2_array(Variant *out_variant) {
		out_variant->_data.packed_array = Variant::PackedArrayRef<Vector2>::create(Vector<Vector2>());
		out_variant->type = Variant::PACKED_VECTOR2_ARRAY;
	}
	_FORCE_INLINE_ static void init_vector3_array(Variant *out_variant) {
		out_variant->_data.packed_array = Variant::PackedArrayRef<Vector3>::create(Vector<Vector3>());
		out_variant->type = Variant::PACKED_VECTOR3_ARRAY;
	}
	_FORCE_INLINE_ static void init_color_array(Variant *out_variant) {
		out_variant->_data.packed_array = Variant::PackedArrayRef<Color>::create(Vector<Color>());
		out_variant->type = Variant::PACKED_COLOR_ARRAY;
	}
	_FORCE_INLINE_ static void init_vector4_array(Variant *out_variant) {
		out_variant->_data.packed_array = Variant::PackedArrayRef<Vector4>::create(Vector<Vector4>());
		out_variant->type = Variant::PACKED_VECTOR4_ARRAY;
	}
	_FORCE_INLINE_ static void init_object(Variant *out_variant) {
		object_reset_data(out_variant);
		out_variant->type = Variant::OBJECT;
	}

	_FORCE_INLINE_ static void clear(Variant *out_variant) {
		out_variant->clear();
	}

	_FORCE_INLINE_ static void object_assign(Variant *out_variant, const Variant *in_var_obj) {
		out_variant->_get_obj().ref(in_var_obj->_get_obj());
	}

	_FORCE_INLINE_ static void object_assign(Variant *out_variant, Object *in_object) {
		out_variant->_get_obj().ref_pointer(in_object);
	}

	_FORCE_INLINE_ static void object_assign(Variant *out_variant, const Object *in_object) {
		out_variant->_get_obj().ref_pointer(const_cast<Object *>(in_object));
	}

	template <typename T>
	_FORCE_INLINE_ static void object_assign(Variant *out_variant, const Ref<T> &in_ref) {
		out_variant->_get_obj().ref(in_ref);
	}

	// This should be used with extreme caution, as it does not increment the reference count in the
	// case where the object is `RefCounted`. You *must* ensure that the destructor of this
	// `Variant` is never called, and that the assigned object always outlives the `Variant`.
	_FORCE_INLINE_ static void object_assign_without_ref_unsafe(Variant *out_variant, Object *in_object) {
		out_variant->type = Variant::OBJECT;
		Variant::ObjData &obj_data = out_variant->_get_obj();
		obj_data.id = in_object->get_instance_id();
		obj_data.obj = in_object;
	}

	_FORCE_INLINE_ static void object_reset_data(Variant *out_variant) {
		out_variant->_get_obj() = Variant::ObjData();
	}

	_FORCE_INLINE_ static void update_object_id(Variant *out_variant) {
		const Object *o = out_variant->_get_obj().obj;
		if (o) {
			out_variant->_get_obj().id = o->get_instance_id();
		}
	}

	_FORCE_INLINE_ static void *get_opaque_pointer(Variant *in_variant) {
		switch (in_variant->type) {
			case Variant::NIL:
				return nullptr;
			case Variant::BOOL:
				return get_bool(in_variant);
			case Variant::INT:
				return get_int(in_variant);
			case Variant::FLOAT:
				return get_float(in_variant);
			case Variant::STRING:
				return get_string(in_variant);
			case Variant::VECTOR2:
				return get_vector2(in_variant);
			case Variant::VECTOR2I:
				return get_vector2i(in_variant);
			case Variant::VECTOR3:
				return get_vector3(in_variant);
			case Variant::VECTOR3I:
				return get_vector3i(in_variant);
			case Variant::VECTOR4:
				return get_vector4(in_variant);
			case Variant::VECTOR4I:
				return get_vector4i(in_variant);
			case Variant::RECT2:
				return get_rect2(in_variant);
			case Variant::RECT2I:
				return get_rect2i(in_variant);
			case Variant::TRANSFORM3D:
				return get_transform(in_variant);
			case Variant::PROJECTION:
				return get_projection(in_variant);
			case Variant::TRANSFORM2D:
				return get_transform2d(in_variant);
			case Variant::QUATERNION:
				return get_quaternion(in_variant);
			case Variant::PLANE:
				return get_plane(in_variant);
			case Variant::BASIS:
				return get_basis(in_variant);
			case Variant::AABB:
				return get_aabb(in_variant);
			case Variant::COLOR:
				return get_color(in_variant);
			case Variant::STRING_NAME:
				return get_string_name(in_variant);
			case Variant::ENTITY_PATH:
				return get_node_path(in_variant);
			case Variant::RID:
				return get_rid(in_variant);
			case Variant::CALLABLE:
				return get_callable(in_variant);
			case Variant::SIGNAL:
				return get_signal(in_variant);
			case Variant::DICTIONARY:
				return get_dictionary(in_variant);
			case Variant::ARRAY:
				return get_array(in_variant);
			case Variant::PACKED_BYTE_ARRAY:
				return get_byte_array(in_variant);
			case Variant::PACKED_INT32_ARRAY:
				return get_int32_array(in_variant);
			case Variant::PACKED_INT64_ARRAY:
				return get_int64_array(in_variant);
			case Variant::PACKED_FLOAT32_ARRAY:
				return get_float32_array(in_variant);
			case Variant::PACKED_FLOAT64_ARRAY:
				return get_float64_array(in_variant);
			case Variant::PACKED_STRING_ARRAY:
				return get_string_array(in_variant);
			case Variant::PACKED_VECTOR2_ARRAY:
				return get_vector2_array(in_variant);
			case Variant::PACKED_VECTOR3_ARRAY:
				return get_vector3_array(in_variant);
			case Variant::PACKED_COLOR_ARRAY:
				return get_color_array(in_variant);
			case Variant::PACKED_VECTOR4_ARRAY:
				return get_vector4_array(in_variant);
			case Variant::OBJECT:
				return get_object(in_variant);
			case Variant::VARIANT_MAX:
				RETURN_VALUE_AFTER_ERROR(nullptr);
		}
		RETURN_VALUE_AFTER_ERROR(nullptr);
	}

	_FORCE_INLINE_ static const void *get_opaque_pointer(const Variant *in_variant) {
		switch (in_variant->type) {
			case Variant::NIL:
				return nullptr;
			case Variant::BOOL:
				return get_bool(in_variant);
			case Variant::INT:
				return get_int(in_variant);
			case Variant::FLOAT:
				return get_float(in_variant);
			case Variant::STRING:
				return get_string(in_variant);
			case Variant::VECTOR2:
				return get_vector2(in_variant);
			case Variant::VECTOR2I:
				return get_vector2i(in_variant);
			case Variant::VECTOR3:
				return get_vector3(in_variant);
			case Variant::VECTOR3I:
				return get_vector3i(in_variant);
			case Variant::VECTOR4:
				return get_vector4(in_variant);
			case Variant::VECTOR4I:
				return get_vector4i(in_variant);
			case Variant::RECT2:
				return get_rect2(in_variant);
			case Variant::RECT2I:
				return get_rect2i(in_variant);
			case Variant::TRANSFORM3D:
				return get_transform(in_variant);
			case Variant::PROJECTION:
				return get_projection(in_variant);
			case Variant::TRANSFORM2D:
				return get_transform2d(in_variant);
			case Variant::QUATERNION:
				return get_quaternion(in_variant);
			case Variant::PLANE:
				return get_plane(in_variant);
			case Variant::BASIS:
				return get_basis(in_variant);
			case Variant::AABB:
				return get_aabb(in_variant);
			case Variant::COLOR:
				return get_color(in_variant);
			case Variant::STRING_NAME:
				return get_string_name(in_variant);
			case Variant::ENTITY_PATH:
				return get_node_path(in_variant);
			case Variant::RID:
				return get_rid(in_variant);
			case Variant::CALLABLE:
				return get_callable(in_variant);
			case Variant::SIGNAL:
				return get_signal(in_variant);
			case Variant::DICTIONARY:
				return get_dictionary(in_variant);
			case Variant::ARRAY:
				return get_array(in_variant);
			case Variant::PACKED_BYTE_ARRAY:
				return get_byte_array(in_variant);
			case Variant::PACKED_INT32_ARRAY:
				return get_int32_array(in_variant);
			case Variant::PACKED_INT64_ARRAY:
				return get_int64_array(in_variant);
			case Variant::PACKED_FLOAT32_ARRAY:
				return get_float32_array(in_variant);
			case Variant::PACKED_FLOAT64_ARRAY:
				return get_float64_array(in_variant);
			case Variant::PACKED_STRING_ARRAY:
				return get_string_array(in_variant);
			case Variant::PACKED_VECTOR2_ARRAY:
				return get_vector2_array(in_variant);
			case Variant::PACKED_VECTOR3_ARRAY:
				return get_vector3_array(in_variant);
			case Variant::PACKED_COLOR_ARRAY:
				return get_color_array(in_variant);
			case Variant::PACKED_VECTOR4_ARRAY:
				return get_vector4_array(in_variant);
			case Variant::OBJECT:
				return get_object(in_variant);
			case Variant::VARIANT_MAX:
				RETURN_VALUE_AFTER_ERROR(nullptr);
		}
		RETURN_VALUE_AFTER_ERROR(nullptr);
	}

	// Used internally in NativeExtension and Orblit's binding system when converting to Variant
	// from values that may include RequiredParam<T> or RequiredResult<T>.
	template <typename T>
	_FORCE_INLINE_ static Variant make(const T &in_variant) {
		return Variant(in_variant);
	}
	template <typename T>
	_FORCE_INLINE_ static Variant make(const NativeExtensionPtr<T> &in_variant) {
		return in_variant.operator Variant();
	}
	template <typename T>
	_FORCE_INLINE_ static Variant make(const RequiredParam<T> &in_variant) {
		return Variant(in_variant._internal_ptr_dont_use());
	}
	template <typename T>
	_FORCE_INLINE_ static Variant make(const RequiredResult<T> &in_variant) {
		return Variant(in_variant._internal_ptr_dont_use());
	}
};

template <typename T, typename = void>
struct VariantInternalAccessor;

template <typename T>
struct VariantInternalAccessor<T, std::enable_if_t<!std::is_same_v<T, std::decay_t<T>>>> : VariantInternalAccessor<std::decay_t<T>> {};

template <typename T>
struct _VariantInternalAccessorLocal {
	using declared_when_native_type = void;
	static constexpr bool is_local = true;
	static _FORCE_INLINE_ T &get(Variant *in_variant) { return *reinterpret_cast<T *>(in_variant->_data._mem); }
	static _FORCE_INLINE_ const T &get(const Variant *in_variant) { return *reinterpret_cast<const T *>(in_variant->_data._mem); }
	static _FORCE_INLINE_ void set(Variant *out_variant, T in_value) { *reinterpret_cast<T *>(out_variant->_data._mem) = std::move(in_value); }
};

template <typename T>
struct _VariantInternalAccessorElsewhere {
	using declared_when_native_type = void;
	static _FORCE_INLINE_ T &get(Variant *in_variant) { return *reinterpret_cast<T *>(in_variant->_data._ptr); }
	static _FORCE_INLINE_ const T &get(const Variant *in_variant) { return *reinterpret_cast<const T *>(in_variant->_data._ptr); }
	static _FORCE_INLINE_ void set(Variant *out_variant, T in_value) { *reinterpret_cast<T *>(out_variant->_data._ptr) = std::move(in_value); }
};

template <typename T>
struct _VariantInternalAccessorPackedArrayRef {
	using declared_when_native_type = void;
	static _FORCE_INLINE_ Vector<T> &get(Variant *in_variant) { return static_cast<Variant::PackedArrayRef<T> *>(in_variant->_data.packed_array)->array; }
	static _FORCE_INLINE_ const Vector<T> &get(const Variant *in_variant) { return static_cast<const Variant::PackedArrayRef<T> *>(in_variant->_data.packed_array)->array; }
	static _FORCE_INLINE_ void set(Variant *out_variant, Vector<T> in_value) { static_cast<Variant::PackedArrayRef<T> *>(out_variant->_data.packed_array)->array = std::move(in_value); }
};

template <typename T>
struct VariantInternalAccessor<T *> {
	static _FORCE_INLINE_ T *get(const Variant *in_variant) { return const_cast<T *>(static_cast<const T *>(*VariantInternal::get_object(in_variant))); }
	static _FORCE_INLINE_ void set(Variant *out_variant, const T *in_value) { VariantInternal::object_assign(out_variant, in_value); }
};

template <typename T>
struct VariantInternalAccessor<const T *> {
	static _FORCE_INLINE_ const T *get(const Variant *in_variant) { return static_cast<const T *>(*VariantInternal::get_object(in_variant)); }
	static _FORCE_INLINE_ void set(Variant *out_variant, const T *in_value) { VariantInternal::object_assign(out_variant, in_value); }
};

template <>
struct VariantInternalAccessor<IPAddress> {
	static _FORCE_INLINE_ IPAddress get(const Variant *in_variant) { return IPAddress(*VariantInternal::get_string(in_variant)); }
	static _FORCE_INLINE_ void set(Variant *out_variant, IPAddress in_value) { *VariantInternal::get_string(out_variant) = String(in_value); }
};

template <typename T>
struct VariantInternalAccessor<TypedArray<T>> {
	static _FORCE_INLINE_ TypedArray<T> get(const Variant *in_variant) { return TypedArray<T>(*VariantInternal::get_array(in_variant)); }
	static _FORCE_INLINE_ void set(Variant *out_variant, const TypedArray<T> &in_array) { *VariantInternal::get_array(out_variant) = Array(in_array); }
};

template <typename K, typename V>
struct VariantInternalAccessor<TypedDictionary<K, V>> {
	static _FORCE_INLINE_ TypedDictionary<K, V> get(const Variant *in_variant) { return TypedDictionary<K, V>(*VariantInternal::get_dictionary(in_variant)); }
	static _FORCE_INLINE_ void set(Variant *out_variant, const TypedDictionary<K, V> &in_dictionary) { *VariantInternal::get_dictionary(out_variant) = Dictionary(in_dictionary); }
};

template <>
struct VariantInternalAccessor<Object *> {
	static _FORCE_INLINE_ Object *get(const Variant *in_variant) { return const_cast<Object *>(*VariantInternal::get_object(in_variant)); }
	static _FORCE_INLINE_ void set(Variant *out_variant, const Object *in_value) { VariantInternal::object_assign(out_variant, in_value); }
};

template <typename T>
struct VariantInternalAccessor<Ref<T>> {
	static _FORCE_INLINE_ Ref<T> get(const Variant *in_variant) { return Ref<T>(static_cast<T *>(const_cast<Object *>(*VariantInternal::get_object(in_variant)))); }
	static _FORCE_INLINE_ void set(Variant *out_variant, const Ref<T> &in_ref) { VariantInternal::object_assign(out_variant, in_ref); }
};

template <class T>
struct VariantInternalAccessor<RequiredParam<T>> {
	static _FORCE_INLINE_ RequiredParam<T> get(const Variant *in_variant) { return RequiredParam<T>(Object::cast_to<T>(const_cast<Object *>(*VariantInternal::get_object(in_variant)))); }
	static _FORCE_INLINE_ void set(Variant *out_variant, const RequiredParam<T> &in_value) { VariantInternal::object_assign(out_variant, in_value.ptr()); }
};

template <class T>
struct VariantInternalAccessor<const RequiredParam<T> &> {
	static _FORCE_INLINE_ RequiredParam<T> get(const Variant *in_variant) { return RequiredParam<T>(Object::cast_to<T>(*VariantInternal::get_object(in_variant))); }
	static _FORCE_INLINE_ void set(Variant *out_variant, const RequiredParam<T> &in_value) { VariantInternal::object_assign(out_variant, in_value.ptr()); }
};

template <class T>
struct VariantInternalAccessor<RequiredResult<T>> {
	static _FORCE_INLINE_ RequiredResult<T> get(const Variant *in_variant) { return RequiredResult<T>(Object::cast_to<T>(const_cast<Object *>(*VariantInternal::get_object(in_variant)))); }
	static _FORCE_INLINE_ void set(Variant *out_variant, const RequiredResult<T> &in_value) { VariantInternal::object_assign(out_variant, in_value.ptr()); }
};

template <class T>
struct VariantInternalAccessor<const RequiredResult<T> &> {
	static _FORCE_INLINE_ RequiredResult<T> get(const Variant *in_variant) { return RequiredResult<T>(Object::cast_to<T>(*VariantInternal::get_object(in_variant))); }
	static _FORCE_INLINE_ void set(Variant *out_variant, const RequiredResult<T> &in_value) { VariantInternal::object_assign(out_variant, in_value.ptr()); }
};

template <>
struct VariantInternalAccessor<Variant> {
	static _FORCE_INLINE_ Variant &get(Variant *in_variant) { return *in_variant; }
	static _FORCE_INLINE_ const Variant &get(const Variant *in_variant) { return *in_variant; }
	static _FORCE_INLINE_ void set(Variant *out_variant, const Variant &in_value) { *out_variant = in_value; }
};

template <>
struct VariantInternalAccessor<Vector<Variant>> {
	static _FORCE_INLINE_ Vector<Variant> get(const Variant *in_variant) {
		Vector<Variant> ret;
		int s = VariantInternal::get_array(in_variant)->size();
		ret.resize(s);
		for (int i = 0; i < s; i++) {
			ret.write[i] = VariantInternal::get_array(in_variant)->get(i);
		}

		return ret;
	}
	static _FORCE_INLINE_ void set(Variant *out_variant, const Vector<Variant> &in_value) {
		int s = in_value.size();
		VariantInternal::get_array(out_variant)->resize(s);
		for (int i = 0; i < s; i++) {
			VariantInternal::get_array(out_variant)->set(i, in_value[i]);
		}
	}
};

template <>
struct VariantInternalAccessor<bool> : _VariantInternalAccessorLocal<bool> {};

template <>
struct VariantInternalAccessor<int64_t> : _VariantInternalAccessorLocal<int64_t> {};

template <>
struct VariantInternalAccessor<double> : _VariantInternalAccessorLocal<double> {};

template <>
struct VariantInternalAccessor<String> : _VariantInternalAccessorLocal<String> {};

template <>
struct VariantInternalAccessor<Vector2> : _VariantInternalAccessorLocal<Vector2> {};

template <>
struct VariantInternalAccessor<Vector2i> : _VariantInternalAccessorLocal<Vector2i> {};

template <>
struct VariantInternalAccessor<Rect2> : _VariantInternalAccessorLocal<Rect2> {};

template <>
struct VariantInternalAccessor<Rect2i> : _VariantInternalAccessorLocal<Rect2i> {};

template <>
struct VariantInternalAccessor<Vector3> : _VariantInternalAccessorLocal<Vector3> {};

template <>
struct VariantInternalAccessor<Vector3i> : _VariantInternalAccessorLocal<Vector3i> {};

template <>
struct VariantInternalAccessor<Vector4> : _VariantInternalAccessorLocal<Vector4> {};

template <>
struct VariantInternalAccessor<Vector4i> : _VariantInternalAccessorLocal<Vector4i> {};

template <>
struct VariantInternalAccessor<Transform2D> : _VariantInternalAccessorElsewhere<Transform2D> {};

template <>
struct VariantInternalAccessor<Transform3D> : _VariantInternalAccessorElsewhere<Transform3D> {};

template <>
struct VariantInternalAccessor<Projection> : _VariantInternalAccessorElsewhere<Projection> {};

template <>
struct VariantInternalAccessor<Plane> : _VariantInternalAccessorLocal<Plane> {};

template <>
struct VariantInternalAccessor<Quaternion> : _VariantInternalAccessorLocal<Quaternion> {};

template <>
struct VariantInternalAccessor<::AABB> : _VariantInternalAccessorElsewhere<::AABB> {};

template <>
struct VariantInternalAccessor<Basis> : _VariantInternalAccessorElsewhere<Basis> {};

template <>
struct VariantInternalAccessor<Color> : _VariantInternalAccessorLocal<Color> {};

template <>
struct VariantInternalAccessor<StringName> : _VariantInternalAccessorLocal<StringName> {};

template <>
struct VariantInternalAccessor<EntityPath> : _VariantInternalAccessorLocal<EntityPath> {};

template <>
struct VariantInternalAccessor<::RID> : _VariantInternalAccessorLocal<::RID> {};

// template <>
// struct VariantInternalAccessor<Variant::ObjData> : _VariantInternalAccessorLocal<Variant::ObjData> {};

template <>
struct VariantInternalAccessor<Callable> : _VariantInternalAccessorLocal<Callable> {};

template <>
struct VariantInternalAccessor<Signal> : _VariantInternalAccessorLocal<Signal> {};

template <>
struct VariantInternalAccessor<Dictionary> : _VariantInternalAccessorLocal<Dictionary> {};

template <>
struct VariantInternalAccessor<Array> : _VariantInternalAccessorLocal<Array> {};

template <>
struct VariantInternalAccessor<PackedByteArray> : _VariantInternalAccessorPackedArrayRef<uint8_t> {};

template <>
struct VariantInternalAccessor<PackedInt32Array> : _VariantInternalAccessorPackedArrayRef<int32_t> {};

template <>
struct VariantInternalAccessor<PackedInt64Array> : _VariantInternalAccessorPackedArrayRef<int64_t> {};

template <>
struct VariantInternalAccessor<PackedFloat32Array> : _VariantInternalAccessorPackedArrayRef<float> {};

template <>
struct VariantInternalAccessor<PackedFloat64Array> : _VariantInternalAccessorPackedArrayRef<double> {};

template <>
struct VariantInternalAccessor<PackedStringArray> : _VariantInternalAccessorPackedArrayRef<String> {};

template <>
struct VariantInternalAccessor<PackedVector2Array> : _VariantInternalAccessorPackedArrayRef<Vector2> {};

template <>
struct VariantInternalAccessor<PackedVector3Array> : _VariantInternalAccessorPackedArrayRef<Vector3> {};

template <>
struct VariantInternalAccessor<PackedColorArray> : _VariantInternalAccessorPackedArrayRef<Color> {};

template <>
struct VariantInternalAccessor<PackedVector4Array> : _VariantInternalAccessorPackedArrayRef<Vector4> {};

template <typename T, typename = std::void_t<>>
struct IsVariantType : std::false_type {};

template <typename T>
struct IsVariantType<T, std::void_t<typename VariantInternalAccessor<T>::declared_when_native_type>> : std::true_type {};

template <typename T>
constexpr bool IsVariantTypeT = IsVariantType<T>::value;

template <typename T, typename S>
struct _VariantInternalAccessorConvert {
	static _FORCE_INLINE_ T get(const Variant *in_variant) {
		return T(VariantInternalAccessor<S>::get(in_variant));
	}
	static _FORCE_INLINE_ void set(Variant *out_variant, const T in_value) {
		VariantInternalAccessor<S>::get(out_variant) = S(std::move(in_value));
	}
};

// Integer types.
template <typename T>
struct VariantInternalAccessor<T, std::enable_if_t<std::is_integral_v<T> && !std::is_same_v<T, bool> && !std::is_same_v<T, int64_t>>> : _VariantInternalAccessorConvert<T, int64_t> {};
template <typename T>
struct VariantInternalAccessor<T, std::enable_if_t<std::is_enum_v<T>>> : _VariantInternalAccessorConvert<T, int64_t> {};
template <typename T>
struct VariantInternalAccessor<BitField<T>, std::enable_if_t<std::is_enum_v<T>>> : _VariantInternalAccessorConvert<BitField<T>, int64_t> {};

template <>
struct VariantInternalAccessor<ObjectID> : _VariantInternalAccessorConvert<ObjectID, int64_t> {};

// Float types.
template <>
struct VariantInternalAccessor<float> : _VariantInternalAccessorConvert<float, double> {};

template <typename T, typename = void>
struct VariantInitializer {
	static _FORCE_INLINE_ void init(Variant *out_variant) { VariantInternal::init_generic<T>(out_variant); }
};

template <typename T>
struct VariantInitializer<T, std::enable_if_t<VariantInternalAccessor<T>::is_local>> {
	static _FORCE_INLINE_ void init(Variant *out_variant) {
		heap_new_in_place(&VariantInternalAccessor<T>::get(out_variant), T());
		VariantInternal::set_type(*out_variant, GetTypeInfo<T>::VARIANT_TYPE);
	}
};

template <>
struct VariantInitializer<Transform2D> {
	static _FORCE_INLINE_ void init(Variant *out_variant) { VariantInternal::init_transform2d(out_variant); }
};

template <>
struct VariantInitializer<AABB> {
	static _FORCE_INLINE_ void init(Variant *out_variant) { VariantInternal::init_aabb(out_variant); }
};

template <>
struct VariantInitializer<Basis> {
	static _FORCE_INLINE_ void init(Variant *out_variant) { VariantInternal::init_basis(out_variant); }
};

template <>
struct VariantInitializer<Transform3D> {
	static _FORCE_INLINE_ void init(Variant *out_variant) { VariantInternal::init_transform3d(out_variant); }
};

template <>
struct VariantInitializer<Projection> {
	static _FORCE_INLINE_ void init(Variant *out_variant) { VariantInternal::init_projection(out_variant); }
};

template <>
struct VariantInitializer<PackedByteArray> {
	static _FORCE_INLINE_ void init(Variant *out_variant) { VariantInternal::init_byte_array(out_variant); }
};

template <>
struct VariantInitializer<PackedInt32Array> {
	static _FORCE_INLINE_ void init(Variant *out_variant) { VariantInternal::init_int32_array(out_variant); }
};

template <>
struct VariantInitializer<PackedInt64Array> {
	static _FORCE_INLINE_ void init(Variant *out_variant) { VariantInternal::init_int64_array(out_variant); }
};

template <>
struct VariantInitializer<PackedFloat32Array> {
	static _FORCE_INLINE_ void init(Variant *out_variant) { VariantInternal::init_float32_array(out_variant); }
};

template <>
struct VariantInitializer<PackedFloat64Array> {
	static _FORCE_INLINE_ void init(Variant *out_variant) { VariantInternal::init_float64_array(out_variant); }
};

template <>
struct VariantInitializer<PackedStringArray> {
	static _FORCE_INLINE_ void init(Variant *out_variant) { VariantInternal::init_string_array(out_variant); }
};

template <>
struct VariantInitializer<PackedVector2Array> {
	static _FORCE_INLINE_ void init(Variant *out_variant) { VariantInternal::init_vector2_array(out_variant); }
};

template <>
struct VariantInitializer<PackedVector3Array> {
	static _FORCE_INLINE_ void init(Variant *out_variant) { VariantInternal::init_vector3_array(out_variant); }
};

template <>
struct VariantInitializer<PackedColorArray> {
	static _FORCE_INLINE_ void init(Variant *out_variant) { VariantInternal::init_color_array(out_variant); }
};

template <>
struct VariantInitializer<PackedVector4Array> {
	static _FORCE_INLINE_ void init(Variant *out_variant) { VariantInternal::init_vector4_array(out_variant); }
};

template <>
struct VariantInitializer<Object *> {
	static _FORCE_INLINE_ void init(Variant *out_variant) { VariantInternal::init_object(out_variant); }
};

/// Note: This struct assumes that the argument type is already of the correct type.
template <typename T, typename = void>
struct VariantDefaultInitializer;

template <typename T>
struct VariantDefaultInitializer<T, std::enable_if_t<IsVariantTypeT<T>>> {
	static _FORCE_INLINE_ void init(Variant *out_variant) {
		VariantInternalAccessor<T>::get(out_variant) = T();
	}
};

template <typename T>
struct VariantTypeChanger {
	static _FORCE_INLINE_ void change(Variant *out_variant) {
		if (out_variant->get_type() != GetTypeInfo<T>::VARIANT_TYPE || GetTypeInfo<T>::VARIANT_TYPE >= Variant::PACKED_BYTE_ARRAY) { //second condition removed by optimizer
			VariantInternal::clear(out_variant);
			VariantInitializer<T>::init(out_variant);
		}
	}
	static _FORCE_INLINE_ void change_and_reset(Variant *out_variant) {
		if (out_variant->get_type() != GetTypeInfo<T>::VARIANT_TYPE || GetTypeInfo<T>::VARIANT_TYPE >= Variant::PACKED_BYTE_ARRAY) { //second condition removed by optimizer
			VariantInternal::clear(out_variant);
			VariantInitializer<T>::init(out_variant);
		} else {
			VariantDefaultInitializer<T>::init(out_variant);
		}
	}
};

template <typename T>
struct VariantTypeAdjust {
	_FORCE_INLINE_ static void adjust(Variant *out_ret) {
		VariantTypeChanger<std::decay_t<T>>::change(out_ret);
	}
};

template <>
struct VariantTypeAdjust<Variant> {
	_FORCE_INLINE_ static void adjust(Variant *out_ret) {
		// Do nothing for variant.
	}
};

template <>
struct VariantTypeAdjust<Object *> {
	_FORCE_INLINE_ static void adjust(Variant *out_ret) {
		VariantInternal::clear(out_ret);
		*out_ret = (Object *)nullptr;
	}
};

// NativeExtension helpers.

template <typename T>
struct VariantTypeConstructor {
	_FORCE_INLINE_ static void variant_from_type(void *out_variant, void *in_value) {
		// out_variant is provided by caller as uninitialized memory
		heap_new_in_place(out_variant, Variant(*((T *)in_value)));
	}

	_FORCE_INLINE_ static void type_from_variant(void *out_value_arg, void *in_variant) {
		// out_value_arg is provided by caller as uninitialized memory
		heap_new_in_place(out_value_arg, T(*reinterpret_cast<Variant *>(in_variant)));
	}
};
