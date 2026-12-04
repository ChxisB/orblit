/**************************************************************************/
/*  method_ptrcall.h                                                      */

#pragma once

#include "core/object/object.h"
#include "core/object/object_id.h"
#include "core/typedefs.h"
#include "core/variant/variant.h"

namespace Internal {

template <typename T>
struct PtrToArgDirect {
	_FORCE_INLINE_ static const T &convert(const void *in_ptr_arg) {
		return *reinterpret_cast<const T *>(in_ptr_arg);
	}
	typedef T EncodeT;
	_FORCE_INLINE_ static void encode(T in_val, void *in_ptr_arg) {
		*((T *)in_ptr_arg) = in_val;
	}
};

template <typename T, typename S>
struct PtrToArgConvert {
	_FORCE_INLINE_ static T convert(const void *in_ptr_arg) {
		return static_cast<T>(*reinterpret_cast<const S *>(in_ptr_arg));
	}
	typedef S EncodeT;
	_FORCE_INLINE_ static void encode(T in_val, void *in_ptr_arg) {
		*((S *)in_ptr_arg) = static_cast<S>(in_val);
	}
};

template <typename T>
struct PtrToArgByReference {
	_FORCE_INLINE_ static const T &convert(const void *in_ptr_arg) {
		return *reinterpret_cast<const T *>(in_ptr_arg);
	}
	typedef T EncodeT;
	_FORCE_INLINE_ static void encode(const T &in_val, void *in_ptr_arg) {
		*((T *)in_ptr_arg) = in_val;
	}
};

template <typename T, typename TAlt>
struct PtrToArgVectorConvert {
	_FORCE_INLINE_ static Vector<TAlt> convert(const void *in_ptr_arg) {
		const Vector<T> *dvs = reinterpret_cast<const Vector<T> *>(in_ptr_arg);
		Vector<TAlt> ret;
		int len = dvs->size();
		ret.resize(len);
		{
			const T *r = dvs->ptr();
			for (int i = 0; i < len; i++) {
				ret.write[i] = r[i];
			}
		}
		return ret;
	}
	// No EncodeT because direct pointer conversion not possible.
	_FORCE_INLINE_ static void encode(const Vector<TAlt> &in_vec_arg, void *in_ptr_arg) {
		Vector<T> *dv = reinterpret_cast<Vector<T> *>(in_ptr_arg);
		int len = in_vec_arg.size();
		dv->resize(len);
		{
			T *w = dv->ptrw();
			for (int i = 0; i < len; i++) {
				w[i] = in_vec_arg[i];
			}
		}
	}
};

template <typename T>
struct PtrToArgVectorFromArray {
	_FORCE_INLINE_ static Vector<T> convert(const void *in_ptr_arg) {
		const Array *arr = reinterpret_cast<const Array *>(in_ptr_arg);
		Vector<T> ret;
		int len = arr->size();
		ret.resize(len);
		for (int i = 0; i < len; i++) {
			ret.write[i] = (*arr)[i];
		}
		return ret;
	}
	// No EncodeT because direct pointer conversion not possible.
	_FORCE_INLINE_ static void encode(const Vector<T> &in_vec_arg, void *in_ptr_arg) {
		Array *arr = reinterpret_cast<Array *>(in_ptr_arg);
		int len = in_vec_arg.size();
		arr->resize(len);
		for (int i = 0; i < len; i++) {
			(*arr)[i] = in_vec_arg[i];
		}
	}
};

template <typename T>
struct PtrToArgStringConvertByReference {
	_FORCE_INLINE_ static T convert(const void *in_ptr_arg) {
		T s = *reinterpret_cast<const String *>(in_ptr_arg);
		return s;
	}
	// No EncodeT because direct pointer conversion not possible.
	_FORCE_INLINE_ static void encode(const T &in_vec_arg, void *in_ptr_arg) {
		String *arr = reinterpret_cast<String *>(in_ptr_arg);
		*arr = String(in_vec_arg);
	}
};

} //namespace Internal

template <typename T, typename = void>
struct PtrToArg;

template <typename T>
struct PtrToArg<T, std::enable_if_t<!std::is_same_v<T, std::decay_t<T>>>> : PtrToArg<std::decay_t<T>> {};

template <>
struct PtrToArg<bool> : Internal::PtrToArgConvert<bool, uint8_t> {};
// Integer types.
template <>
struct PtrToArg<uint8_t> : Internal::PtrToArgConvert<uint8_t, int64_t> {};
template <>
struct PtrToArg<int8_t> : Internal::PtrToArgConvert<int8_t, int64_t> {};
template <>
struct PtrToArg<uint16_t> : Internal::PtrToArgConvert<uint16_t, int64_t> {};
template <>
struct PtrToArg<int16_t> : Internal::PtrToArgConvert<int16_t, int64_t> {};
template <>
struct PtrToArg<uint32_t> : Internal::PtrToArgConvert<uint32_t, int64_t> {};
template <>
struct PtrToArg<int32_t> : Internal::PtrToArgConvert<int32_t, int64_t> {};
template <>
struct PtrToArg<int64_t> : Internal::PtrToArgDirect<int64_t> {};
template <>
struct PtrToArg<uint64_t> : Internal::PtrToArgDirect<uint64_t> {};
// Float types
template <>
struct PtrToArg<float> : Internal::PtrToArgConvert<float, double> {};
template <>
struct PtrToArg<double> : Internal::PtrToArgDirect<double> {};

template <>
struct PtrToArg<String> : Internal::PtrToArgDirect<String> {};
template <>
struct PtrToArg<Vector2> : Internal::PtrToArgDirect<Vector2> {};
template <>
struct PtrToArg<Vector2i> : Internal::PtrToArgDirect<Vector2i> {};
template <>
struct PtrToArg<Rect2> : Internal::PtrToArgDirect<Rect2> {};
template <>
struct PtrToArg<Rect2i> : Internal::PtrToArgDirect<Rect2i> {};
template <>
struct PtrToArg<Vector3> : Internal::PtrToArgByReference<Vector3> {};
template <>
struct PtrToArg<Vector3i> : Internal::PtrToArgByReference<Vector3i> {};
template <>
struct PtrToArg<Vector4> : Internal::PtrToArgByReference<Vector4> {};
template <>
struct PtrToArg<Vector4i> : Internal::PtrToArgByReference<Vector4i> {};
template <>
struct PtrToArg<Transform2D> : Internal::PtrToArgDirect<Transform2D> {};
template <>
struct PtrToArg<Projection> : Internal::PtrToArgDirect<Projection> {};
template <>
struct PtrToArg<Plane> : Internal::PtrToArgByReference<Plane> {};
template <>
struct PtrToArg<Quaternion> : Internal::PtrToArgDirect<Quaternion> {};
template <>
struct PtrToArg<AABB> : Internal::PtrToArgByReference<AABB> {};
template <>
struct PtrToArg<Basis> : Internal::PtrToArgByReference<Basis> {};
template <>
struct PtrToArg<Transform3D> : Internal::PtrToArgByReference<Transform3D> {};
template <>
struct PtrToArg<Color> : Internal::PtrToArgByReference<Color> {};
template <>
struct PtrToArg<StringName> : Internal::PtrToArgDirect<StringName> {};
template <>
struct PtrToArg<EntityPath> : Internal::PtrToArgDirect<EntityPath> {};
template <>
struct PtrToArg<RID> : Internal::PtrToArgDirect<RID> {};
// Object doesn't need this.
template <>
struct PtrToArg<Callable> : Internal::PtrToArgDirect<Callable> {};
template <>
struct PtrToArg<Signal> : Internal::PtrToArgDirect<Signal> {};
template <>
struct PtrToArg<Dictionary> : Internal::PtrToArgDirect<Dictionary> {};
template <>
struct PtrToArg<Array> : Internal::PtrToArgDirect<Array> {};
template <>
struct PtrToArg<PackedByteArray> : Internal::PtrToArgDirect<PackedByteArray> {};
template <>
struct PtrToArg<PackedInt32Array> : Internal::PtrToArgDirect<PackedInt32Array> {};
template <>
struct PtrToArg<PackedInt64Array> : Internal::PtrToArgDirect<PackedInt64Array> {};
template <>
struct PtrToArg<PackedFloat32Array> : Internal::PtrToArgDirect<PackedFloat32Array> {};
template <>
struct PtrToArg<PackedFloat64Array> : Internal::PtrToArgDirect<PackedFloat64Array> {};
template <>
struct PtrToArg<PackedStringArray> : Internal::PtrToArgDirect<PackedStringArray> {};
template <>
struct PtrToArg<PackedVector2Array> : Internal::PtrToArgDirect<PackedVector2Array> {};
template <>
struct PtrToArg<PackedVector3Array> : Internal::PtrToArgDirect<PackedVector3Array> {};
template <>
struct PtrToArg<PackedColorArray> : Internal::PtrToArgDirect<PackedColorArray> {};
template <>
struct PtrToArg<PackedVector4Array> : Internal::PtrToArgDirect<PackedVector4Array> {};
template <>
struct PtrToArg<Variant> : Internal::PtrToArgByReference<Variant> {};

template <typename T>
struct PtrToArg<T, std::enable_if_t<std::is_enum_v<T>>> : Internal::PtrToArgConvert<T, int64_t> {};
template <typename T>
struct PtrToArg<BitField<T>, std::enable_if_t<std::is_enum_v<T>>> : Internal::PtrToArgConvert<BitField<T>, int64_t> {};

// This is for Object.

template <typename T>
struct PtrToArg<T *> {
	_FORCE_INLINE_ static T *convert(const void *in_ptr_arg) {
		return likely(in_ptr_arg) ? *reinterpret_cast<T *const *>(in_ptr_arg) : nullptr;
	}
	typedef Object *EncodeT;
	_FORCE_INLINE_ static void encode(const T *in_var_arg, void *in_ptr_arg) {
		*((T **)in_ptr_arg) = const_cast<T *>(in_var_arg);
	}
};

template <typename T>
struct PtrToArg<const T *> {
	_FORCE_INLINE_ static const T *convert(const void *in_ptr_arg) {
		return likely(in_ptr_arg) ? *reinterpret_cast<T *const *>(in_ptr_arg) : nullptr;
	}
	typedef const Object *EncodeT;
	_FORCE_INLINE_ static void encode(const T *in_var_arg, void *in_ptr_arg) {
		*((T **)in_ptr_arg) = const_cast<T *>(in_var_arg);
	}
};

// This is for Ref.

template <typename T>
struct PtrToArg<Ref<T>> {
	_FORCE_INLINE_ static Ref<T> convert(const void *in_ptr_arg) {
		if (in_ptr_arg == nullptr) {
			return Ref<T>();
		}
		// in_ptr_arg points to a RefCounted object
		return Ref<T>(*reinterpret_cast<T *const *>(in_ptr_arg));
	}

	typedef Ref<T> EncodeT;

	_FORCE_INLINE_ static void encode(Ref<T> in_val, const void *in_ptr_arg) {
		// in_ptr_arg points to an EncodeT object which is a Ref<T> object.
		*(const_cast<Ref<T> *>(reinterpret_cast<const Ref<T> *>(in_ptr_arg))) = in_val;
	}
};

// This is for RequiredParam.

template <typename T>
class RequiredParam;

template <typename T>
struct PtrToArg<RequiredParam<T>> {
	typedef typename RequiredParam<T>::persistent_type EncodeT;

	_FORCE_INLINE_ static RequiredParam<T> convert(const void *in_ptr_arg) {
		if (in_ptr_arg == nullptr) {
			return RequiredParam<T>::_err_return_dont_use();
		}
		return RequiredParam<T>(*reinterpret_cast<T *const *>(in_ptr_arg));
	}

	_FORCE_INLINE_ static void encode(const RequiredParam<T> &in_var_arg, void *in_ptr_arg) {
		*((typename RequiredParam<T>::persistent_type *)in_ptr_arg) = in_var_arg._internal_ptr_dont_use();
	}
};

// This is for RequiredResult.

template <typename T>
class RequiredResult;

template <typename T>
struct PtrToArg<RequiredResult<T>> {
	typedef typename RequiredResult<T>::ptr_type EncodeT;

	_FORCE_INLINE_ static RequiredResult<T> convert(const void *in_ptr_arg) {
		if (in_ptr_arg == nullptr) {
			return RequiredResult<T>::_err_return_dont_use();
		}
		return RequiredResult<T>(*reinterpret_cast<T *const *>(in_ptr_arg));
	}

	_FORCE_INLINE_ static void encode(const RequiredResult<T> &in_var_arg, void *in_ptr_arg) {
		*((typename RequiredResult<T>::ptr_type *)in_ptr_arg) = in_var_arg._internal_ptr_dont_use();
	}
};

// This is for ObjectID.

template <>
struct PtrToArg<ObjectID> {
	_FORCE_INLINE_ static const ObjectID convert(const void *in_ptr_arg) {
		return ObjectID(*reinterpret_cast<const uint64_t *>(in_ptr_arg));
	}
	typedef uint64_t EncodeT;
	_FORCE_INLINE_ static void encode(const ObjectID &in_val, void *in_ptr_arg) {
		*((uint64_t *)in_ptr_arg) = in_val;
	}
};

// This is for the special cases used by Variant.

template <>
struct PtrToArg<Vector<StringName>> : Internal::PtrToArgVectorConvert<String, StringName> {};

// For stuff that gets converted to Array vectors.

template <>
struct PtrToArg<Vector<Variant>> : Internal::PtrToArgVectorFromArray<Variant> {};
template <>
struct PtrToArg<Vector<RID>> : Internal::PtrToArgVectorFromArray<RID> {};
template <>
struct PtrToArg<Vector<Plane>> : Internal::PtrToArgVectorFromArray<Plane> {};

// Special case for IPAddress.

template <>
struct PtrToArg<IPAddress> : Internal::PtrToArgStringConvertByReference<IPAddress> {};

template <>
struct PtrToArg<Vector<Face3>> {
	_FORCE_INLINE_ static Vector<Face3> convert(const void *in_ptr_arg) {
		const Vector<Vector3> *dvs = reinterpret_cast<const Vector<Vector3> *>(in_ptr_arg);
		Vector<Face3> ret;
		int len = dvs->size() / 3;
		ret.resize(len);
		{
			const Vector3 *r = dvs->ptr();
			Face3 *w = ret.ptrw();
			for (int i = 0; i < len; i++) {
				w[i].vertex[0] = r[i * 3 + 0];
				w[i].vertex[1] = r[i * 3 + 1];
				w[i].vertex[2] = r[i * 3 + 2];
			}
		}
		return ret;
	}
	// No EncodeT because direct pointer conversion not possible.
	_FORCE_INLINE_ static void encode(const Vector<Face3> &in_vec_arg, void *in_ptr_arg) {
		Vector<Vector3> *arr = reinterpret_cast<Vector<Vector3> *>(in_ptr_arg);
		int len = in_vec_arg.size();
		arr->resize(len * 3);
		{
			const Face3 *r = in_vec_arg.ptr();
			Vector3 *w = arr->ptrw();
			for (int i = 0; i < len; i++) {
				w[i * 3 + 0] = r[i].vertex[0];
				w[i * 3 + 1] = r[i].vertex[1];
				w[i * 3 + 2] = r[i].vertex[2];
			}
		}
	}
};

template <typename T>
struct PtrToArg<TypedArray<T>> {
	_FORCE_INLINE_ static TypedArray<T> convert(const void *in_ptr_arg) {
		return TypedArray<T>(*reinterpret_cast<const Array *>(in_ptr_arg));
	}
	typedef Array EncodeT;
	_FORCE_INLINE_ static void encode(TypedArray<T> in_val, void *in_ptr_arg) {
		*(Array *)in_ptr_arg = in_val;
	}
};

template <typename K, typename V>
struct PtrToArg<TypedDictionary<K, V>> {
	_FORCE_INLINE_ static TypedDictionary<K, V> convert(const void *in_ptr_arg) {
		return TypedDictionary<K, V>(*reinterpret_cast<const Dictionary *>(in_ptr_arg));
	}
	typedef Dictionary EncodeT;
	_FORCE_INLINE_ static void encode(TypedDictionary<K, V> in_val, void *in_ptr_arg) {
		*(Dictionary *)in_ptr_arg = in_val;
	}
};
