/**************************************************************************/
/*  variant.h                                                             */

#pragma once

#include "core/containers/bit_field.h"
#include "core/containers/hashfuncs.h"
#include "core/containers/list.h"
#include "core/containers/rid.h"
#include "core/core_string_names.h" // IWYU pragma: export. Make available everywhere.
#include "core/error/error_macros.h"
#include "core/io/ip_address.h"
#include "core/math/aabb.h"
#include "core/math/basis.h"
#include "core/math/color.h"
#include "core/math/face3.h"
#include "core/math/plane.h"
#include "core/math/projection.h"
#include "core/math/quaternion.h"
#include "core/math/rect2.h"
#include "core/math/rect2i.h"
#include "core/math/transform_planar.h"
#include "core/math/transform_spatial.h"
#include "core/math/vector2.h"
#include "core/math/vector2i.h"
#include "core/math/vector3.h"
#include "core/math/vector3i.h"
#include "core/math/vector4.h"
#include "core/math/vector4i.h"
#include "core/object/object_id.h"
#include "core/string/entity_path.h"
#include "core/string/ustring.h"
#include "core/typedefs.h"
#include "core/variant/array.h"
#include "core/variant/callable.h"
#include "core/variant/dictionary.h"
#include "core/variant/variant_deep_duplicate.h"

class ClassDescriptor;
class Object;
class RefCounted;

template <typename T>
class Ref;
template <typename T>
class BitField;
template <typename T>
class TypedArray;
template <typename K, typename V>
class TypedDictionary;

struct PropertyInfo;
struct MethodInfo;

typedef Vector<uint8_t> PackedByteArray;
typedef Vector<int32_t> PackedInt32Array;
typedef Vector<int64_t> PackedInt64Array;
typedef Vector<float> PackedFloat32Array;
typedef Vector<double> PackedFloat64Array;
typedef Vector<real_t> PackedRealArray;
typedef Vector<String> PackedStringArray;
typedef Vector<Vector2> PackedVector2Array;
typedef Vector<Vector3> PackedVector3Array;
typedef Vector<Color> PackedColorArray;
typedef Vector<Vector4> PackedVector4Array;

class _WARN_UNUSED_ Variant {
public:
	// If this changes the table in variant_op must be updated
	enum Type {
		NIL,

		// atomic types
		BOOL,
		INT,
		FLOAT,
		STRING,

		// math types
		VECTOR2,
		VECTOR2I,
		RECT2,
		RECT2I,
		VECTOR3,
		VECTOR3I,
		TRANSFORM2D,
		VECTOR4,
		VECTOR4I,
		PLANE,
		QUATERNION,
		AABB,
		BASIS,
		TRANSFORM3D,
		PROJECTION,

		// misc types
		COLOR,
		STRING_NAME,
		ENTITY_PATH,
		RID,
		OBJECT,
		CALLABLE,
		SIGNAL,
		DICTIONARY,
		ARRAY,

		// typed arrays
		PACKED_BYTE_ARRAY,
		PACKED_INT32_ARRAY,
		PACKED_INT64_ARRAY,
		PACKED_FLOAT32_ARRAY,
		PACKED_FLOAT64_ARRAY,
		PACKED_STRING_ARRAY,
		PACKED_VECTOR2_ARRAY,
		PACKED_VECTOR3_ARRAY,
		PACKED_COLOR_ARRAY,
		PACKED_VECTOR4_ARRAY,

		VARIANT_MAX
	};

	enum {
		// Maximum recursion depth allowed when serializing variants.
		MAX_RECURSION_DEPTH = 1024,
	};

private:
	friend struct _VariantCall;
	friend class VariantInternal;
	template <typename>
	friend struct _VariantInternalAccessorLocal;
	template <typename>
	friend struct _VariantInternalAccessorElsewhere;
	template <typename>
	friend struct _VariantInternalAccessorPackedArrayRef;
	// Variant takes 24 bytes when real_t is float, and 40 bytes if double.
	// It only allocates extra memory for AABB/Transform2D (24, 48 if double),
	// Basis/Transform3D (48, 96 if double), Projection (64, 128 if double),
	// and PackedArray/Array/Dictionary (platform-dependent).

	Type type = NIL;

	static ClassDescriptor &_get_class_descriptor_for_type(Variant::Type in_type_arg);
	static void _register_variant_class_descriptors();
	static void _unregister_variant_class_descriptors();

	struct ObjData {
		ObjectID id;
		Object *obj = nullptr;

		void ref(const ObjData &in_from);
		void ref_pointer(Object *in_object);
		void ref_pointer(RefCounted *in_object);
		void unref();

		template <typename T>
		_ALWAYS_INLINE_ void ref(const Ref<T> &in_from) {
			if (in_from.is_valid()) {
				ref(ObjData{ in_from->get_instance_id(), in_from.ptr() });
			} else {
				unref();
			}
		}
	};

	/* array helpers */
	struct PackedArrayRefBase {
		SafeRefCount refcount;
		_FORCE_INLINE_ PackedArrayRefBase *reference() {
			if (refcount.ref()) {
				return this;
			} else {
				return nullptr;
			}
		}
		static _FORCE_INLINE_ PackedArrayRefBase *reference_from(PackedArrayRefBase *in_base, PackedArrayRefBase *in_from) {
			if (in_base == in_from) {
				return in_base; //same thing, do nothing
			}

			if (in_from->reference()) {
				if (in_base->refcount.unref()) {
					heap_delete(in_base);
				}
				return in_from;
			} else {
				return in_base; //keep, could not reference new
			}
		}
		static _FORCE_INLINE_ void destroy(PackedArrayRefBase *in_array) {
			if (in_array->refcount.unref()) {
				heap_delete(in_array);
			}
		}
		_FORCE_INLINE_ virtual ~PackedArrayRefBase() {} //needs virtual destructor, but make inline
	};

	template <typename T>
	struct PackedArrayRef : public PackedArrayRefBase {
		Vector<T> array;
		static _FORCE_INLINE_ PackedArrayRef<T> *create() {
			return heap_new(PackedArrayRef<T>);
		}
		static _FORCE_INLINE_ PackedArrayRef<T> *create(const Vector<T> &in_from) {
			return heap_new(PackedArrayRef<T>(in_from));
		}

		static _FORCE_INLINE_ const Vector<T> &get_array(PackedArrayRefBase *in_base) {
			return static_cast<PackedArrayRef<T> *>(in_base)->array;
		}
		static _FORCE_INLINE_ Vector<T> *get_array_ptr(const PackedArrayRefBase *in_base) {
			return &const_cast<PackedArrayRef<T> *>(static_cast<const PackedArrayRef<T> *>(in_base))->array;
		}

		_FORCE_INLINE_ PackedArrayRef(const Vector<T> &in_from) {
			array = in_from;
			refcount.init();
		}
		_FORCE_INLINE_ PackedArrayRef() {
			refcount.init();
		}
	};

	/* end of array helpers */
	_ALWAYS_INLINE_ ObjData &_get_obj();
	_ALWAYS_INLINE_ const ObjData &_get_obj() const;

	union {
		bool _bool;
		int64_t _int;
		double _float;
		Transform2D *_transform2d;
		::AABB *_aabb;
		Basis *_basis;
		Transform3D *_transform3d;
		Projection *_projection;
		PackedArrayRefBase *packed_array;
		void *_ptr; //generic pointer
		uint8_t _mem[sizeof(ObjData) > (sizeof(real_t) * 4) ? sizeof(ObjData) : (sizeof(real_t) * 4)]{ 0 };
	} _data alignas(8);

	// The value of a type that lives inside the variant.
	template <typename T>
	_FORCE_INLINE_ const T &_stored() const { return *reinterpret_cast<const T *>(_data._mem); }
	template <typename T>
	_FORCE_INLINE_ const Vector<T> &_packed() const { return PackedArrayRef<T>::get_array(_data.packed_array); }
	template <typename T>
	void _copy_stored(const Variant &in_variant);
	template <typename T>
	void _copy_pooled(T *&out_value, const T *in_value);
	template <typename T>
	void _share_packed(const Variant &in_variant);
	template <typename T>
	void _reset_stored();
	template <typename T>
	void _destroy_stored();
	template <typename T>
	void _free_pooled(T *&io_value);

	void reference(const Variant &in_variant);

	void _clear_internal();

	static constexpr bool needs_deinit[Variant::VARIANT_MAX] = {
		false, //NIL,
		false, //BOOL,
		false, //INT,
		false, //FLOAT,
		true, //STRING,
		false, //VECTOR2,
		false, //VECTOR2I,
		false, //RECT2,
		false, //RECT2I,
		false, //VECTOR3,
		false, //VECTOR3I,
		true, //TRANSFORM2D,
		false, //VECTOR4,
		false, //VECTOR4I,
		false, //PLANE,
		false, //QUATERNION,
		true, //AABB,
		true, //BASIS,
		true, //TRANSFORM,
		true, //PROJECTION,

		// misc types
		false, //COLOR,
		true, //STRING_NAME,
		true, //ENTITY_PATH,
		false, //RID,
		true, //OBJECT,
		true, //CALLABLE,
		true, //SIGNAL,
		true, //DICTIONARY,
		true, //ARRAY,

		// typed arrays
		true, //PACKED_BYTE_ARRAY,
		true, //PACKED_INT32_ARRAY,
		true, //PACKED_INT64_ARRAY,
		true, //PACKED_FLOAT32_ARRAY,
		true, //PACKED_FLOAT64_ARRAY,
		true, //PACKED_STRING_ARRAY,
		true, //PACKED_VECTOR2_ARRAY,
		true, //PACKED_VECTOR3_ARRAY,
		true, //PACKED_COLOR_ARRAY,
		true, //PACKED_VECTOR4_ARRAY,
	};

	_FORCE_INLINE_ void clear() {
		if (unlikely(needs_deinit[type])) { // Make it fast for types that don't need deinit.
			_clear_internal();
		}
		type = NIL;
	}

	static void _register_variant_operators();
	static void _unregister_variant_operators();
	static void _register_variant_methods();
	static void _unregister_variant_methods();
	static void _register_variant_setters_getters();
	static void _unregister_variant_setters_getters();
	static void _register_variant_constructors();
	static void _unregister_variant_destructors();
	static void _register_variant_destructors();
	static void _unregister_variant_constructors();
	static void _register_variant_utility_functions();
	static void _unregister_variant_utility_functions();

	void _variant_call_error(const String &in_method, Callable::CallError &out_error_arg);

	template <typename T>
	_ALWAYS_INLINE_ T _to_int() const {
		switch (get_type()) {
			case NIL:
				return 0;
			case BOOL:
				return _data._bool ? 1 : 0;
			case INT:
				return T(_data._int);
			case FLOAT:
				return T(_data._float);
			case STRING:
				return reinterpret_cast<const String *>(_data._mem)->to_int();
			default: {
				return 0;
			}
		}
	}

	template <typename T>
	_ALWAYS_INLINE_ T _to_float() const {
		switch (type) {
			case NIL:
				return 0;
			case BOOL:
				return _data._bool ? 1 : 0;
			case INT:
				return T(_data._int);
			case FLOAT:
				return T(_data._float);
			case STRING:
				return reinterpret_cast<const String *>(_data._mem)->to_float();
			default: {
				return 0;
			}
		}
	}

	// Avoid accidental conversion. If you reached this point, it's because you most likely forgot to dereference
	// a Variant pointer (so add * like this: *variant_pointer).

	Variant(const Variant *) {}
	Variant(const Variant **) {}

public:
	_FORCE_INLINE_ Type get_type() const {
		return type;
	}
	static String get_type_name(Variant::Type in_type_arg);
	static Variant::Type get_type_by_name(const String &in_type_name);
	static bool can_convert(Type in_type_from, Type in_type_to);
	static bool can_convert_strict(Type in_type_from, Type in_type_to);
	static bool is_type_shared(Variant::Type in_type_arg);

	bool is_ref_counted() const;
	_FORCE_INLINE_ bool is_num() const {
		return type == INT || type == FLOAT;
	}
	_FORCE_INLINE_ bool is_string() const {
		return type == STRING || type == STRING_NAME;
	}
	_FORCE_INLINE_ bool is_array() const {
		return type >= ARRAY;
	}
	bool is_shared() const;
	bool is_zero() const;
	bool is_one() const;
	bool is_null() const;
	bool is_read_only() const;

	// Make sure Variant is not implicitly cast when accessing it with bracket notation (GH-49469).
	Variant &operator[](const Variant &in_key) = delete;
	const Variant &operator[](const Variant &in_key) const = delete;

	// Canonical conversion operator.
	template <typename T>
	_FORCE_INLINE_ T to() const { return *this; }

	// Legacy conversion operators. Use `variant.to<Type>()` instead. These operators will be phased out over time.
	operator bool() const;
	operator int64_t() const;
	operator int32_t() const;
	operator int16_t() const;
	operator int8_t() const;
	operator Math::int_alt_t() const;
	operator uint64_t() const;
	operator uint32_t() const;
	operator uint16_t() const;
	operator uint8_t() const;
	operator Math::uint_alt_t() const;

	operator ObjectID() const;

	operator char32_t() const;
	operator float() const;
	operator double() const;
	operator String() const;
	operator StringName() const;
	operator Vector2() const;
	operator Vector2i() const;
	operator Rect2() const;
	operator Rect2i() const;
	operator Vector3() const;
	operator Vector3i() const;
	operator Vector4() const;
	operator Vector4i() const;
	operator Plane() const;
	operator ::AABB() const;
	operator Quaternion() const;
	operator Basis() const;
	operator Transform2D() const;
	operator Transform3D() const;
	operator Projection() const;

	operator Color() const;
	operator EntityPath() const;
	operator ::RID() const;

	operator Object *() const;

	operator Callable() const;
	operator Signal() const;

	operator Dictionary() const;
	operator Array() const;

	operator PackedByteArray() const;
	operator PackedInt32Array() const;
	operator PackedInt64Array() const;
	operator PackedFloat32Array() const;
	operator PackedFloat64Array() const;
	operator PackedStringArray() const;
	operator PackedVector3Array() const;
	operator PackedVector2Array() const;
	operator PackedColorArray() const;
	operator PackedVector4Array() const;

	operator Vector<::RID>() const;
	operator Vector<Plane>() const;
	operator Vector<Face3>() const;
	operator Vector<Variant>() const;
	operator Vector<StringName>() const;

	template <typename T, std::enable_if_t<std::is_enum_v<T>, int> = 0>
	_FORCE_INLINE_ operator T() const { return static_cast<T>(operator int64_t()); }
	template <typename T>
	_FORCE_INLINE_ operator BitField<T>() const { return static_cast<T>(operator uint64_t()); }
	template <typename T>
	_FORCE_INLINE_ operator TypedArray<T>() const { return operator Array(); }
	template <typename K, typename V>
	_FORCE_INLINE_ operator TypedDictionary<K, V>() const { return operator Dictionary(); }

	Object *get_validated_object() const;
	Object *get_validated_object_with_check(bool &out_previously_freed) const;

	Variant(bool in_bool);
	Variant(int64_t in_int64);
	Variant(int32_t in_int32);
	Variant(int16_t in_int16);
	Variant(int8_t in_int8);
	Variant(Math::int_alt_t in_int_alt);
	Variant(uint64_t in_uint64);
	Variant(uint32_t in_uint32);
	Variant(uint16_t in_uint16);
	Variant(uint8_t in_uint8);
	Variant(Math::uint_alt_t in_uint_alt);
	Variant(float in_float);
	Variant(double in_double);
	Variant(const ObjectID &in_id_arg);
	Variant(const String &in_string_arg);
	Variant(const StringName &in_string_arg);
	Variant(const char *const in_cstring);
	Variant(const char32_t *in_wstring);
	Variant(const Vector2 &in_vector2);
	Variant(const Vector2i &in_vector2i);
	Variant(const Rect2 &in_rect2);
	Variant(const Rect2i &in_rect2i);
	Variant(const Vector3 &in_vector3);
	Variant(const Vector3i &in_vector3i);
	Variant(const Vector4 &in_vector4);
	Variant(const Vector4i &in_vector4i);
	Variant(const Plane &in_plane);
	Variant(const ::AABB &in_aabb_arg);
	Variant(const Quaternion &in_quat);
	Variant(const Basis &in_matrix);
	Variant(const Transform2D &in_transform);
	Variant(const Transform3D &in_transform);
	Variant(const Projection &in_projection);
	Variant(const Color &in_color);
	Variant(const EntityPath &in_node_path);
	Variant(const ::RID &in_rid);
	Variant(const Object *in_object);
	Variant(const Callable &in_callable);
	Variant(const Signal &in_signal);
	Variant(const Dictionary &in_dictionary);

	Variant(std::initializer_list<Variant> in_init);
	Variant(const Array &in_array);
	Variant(const PackedByteArray &in_byte_array);
	Variant(const PackedInt32Array &in_int32_array);
	Variant(const PackedInt64Array &in_int64_array);
	Variant(const PackedFloat32Array &in_float32_array);
	Variant(const PackedFloat64Array &in_float64_array);
	Variant(const PackedStringArray &in_string_array);
	Variant(const PackedVector2Array &in_vector2_array);
	Variant(const PackedVector3Array &in_vector3_array);
	Variant(const PackedColorArray &in_color_array);
	Variant(const PackedVector4Array &in_vector4_array);

	Variant(const Vector<::RID> &in_array); // helper
	Variant(const Vector<Plane> &in_array); // helper
	Variant(const Vector<Face3> &in_face_array);
	Variant(const Vector<Variant> &in_array);
	Variant(const Vector<StringName> &in_array);

	Variant(const IPAddress &in_address);

	template <typename T, std::enable_if_t<std::is_enum_v<T>, int> = 0>
	_FORCE_INLINE_ Variant(T in_enum) :
			Variant(static_cast<int64_t>(in_enum)) {}
	template <typename T>
	_FORCE_INLINE_ Variant(BitField<T> in_bitfield) :
			Variant(static_cast<uint64_t>(in_bitfield)) {}
	template <typename T>
	_FORCE_INLINE_ Variant(const TypedArray<T> &in_typed_array) :
			Variant(static_cast<const Array &>(in_typed_array)) {}
	template <typename K, typename V>
	_FORCE_INLINE_ Variant(const TypedDictionary<K, V> &in_typed_dictionary) :
			Variant(static_cast<const Dictionary &>(in_typed_dictionary)) {}

	// If this changes the table in variant_op must be updated
	enum Operator {
		//comparison
		OP_EQUAL,
		OP_NOT_EQUAL,
		OP_LESS,
		OP_LESS_EQUAL,
		OP_GREATER,
		OP_GREATER_EQUAL,
		//mathematic
		OP_ADD,
		OP_SUBTRACT,
		OP_MULTIPLY,
		OP_DIVIDE,
		OP_NEGATE,
		OP_POSITIVE,
		OP_MODULE,
		OP_POWER,
		//bitwise
		OP_SHIFT_LEFT,
		OP_SHIFT_RIGHT,
		OP_BIT_AND,
		OP_BIT_OR,
		OP_BIT_XOR,
		OP_BIT_NEGATE,
		//logic
		OP_AND,
		OP_OR,
		OP_XOR,
		OP_NOT,
		//containment
		OP_IN,
		OP_MAX

	};

	static String get_operator_name(Operator in_op);
	static void evaluate(const Operator &in_op, const Variant &in_a_arg, const Variant &in_b_arg, Variant &out_ret, bool &out_valid);
	static _FORCE_INLINE_ Variant evaluate(const Operator &in_op, const Variant &in_a_arg, const Variant &in_b_arg) {
		bool valid = true;
		Variant res;
		evaluate(in_op, in_a_arg, in_b_arg, res, valid);
		return res;
	}

	static Variant::Type get_operator_return_type(Operator in_operator, Type in_type_a, Type in_type_b);
	typedef void (*ValidatedOperatorEvaluator)(const Variant *in_left_arg, const Variant *in_right_arg, Variant *out_ret);
	static ValidatedOperatorEvaluator get_validated_operator_evaluator(Operator in_operator, Type in_type_a, Type in_type_b);
	typedef void (*PTROperatorEvaluator)(const void *in_left_arg, const void *in_right_arg, void *out_ret);
	static PTROperatorEvaluator get_ptr_operator_evaluator(Operator in_operator, Type in_type_a, Type in_type_b);

	void zero();
	Variant duplicate(bool in_deep = false) const;
	Variant duplicate_deep(ResourceDeepDuplicateMode in_deep_subresources_mode = RESOURCE_DEEP_DUPLICATE_INTERNAL) const;
	Variant recursive_duplicate(bool in_deep, ResourceDeepDuplicateMode in_deep_subresources_mode, int in_recursion_count) const;

	/* Built-In Methods */

	typedef void (*ValidatedBuiltInMethod)(Variant *in_base, const Variant **in_args, int in_argcount, Variant *out_ret);
	typedef void (*PTRBuiltInMethod)(void *in_base, const void **in_args, void *out_ret, int in_argcount);

	static bool has_builtin_method(Variant::Type in_type_arg, const StringName &in_method);

	static ValidatedBuiltInMethod get_validated_builtin_method(Variant::Type in_type_arg, const StringName &in_method);
	static PTRBuiltInMethod get_ptr_builtin_method(Variant::Type in_type_arg, const StringName &in_method);
	static PTRBuiltInMethod get_ptr_builtin_method_by_hash(Variant::Type in_type_arg, const StringName &in_method, uint32_t in_hash);

	static MethodInfo get_builtin_method_info(Variant::Type in_type_arg, const StringName &in_method);
	static int get_builtin_method_argument_count(Variant::Type in_type_arg, const StringName &in_method);
	static Variant::Type get_builtin_method_argument_type(Variant::Type in_type_arg, const StringName &in_method, int in_argument);
	static String get_builtin_method_argument_name(Variant::Type in_type_arg, const StringName &in_method, int in_argument);
	static Vector<Variant> get_builtin_method_default_arguments(Variant::Type in_type_arg, const StringName &in_method);
	static bool has_builtin_method_return_value(Variant::Type in_type_arg, const StringName &in_method);
	static Variant::Type get_builtin_method_return_type(Variant::Type in_type_arg, const StringName &in_method);
	static bool is_builtin_method_const(Variant::Type in_type_arg, const StringName &in_method);
	static bool is_builtin_method_static(Variant::Type in_type_arg, const StringName &in_method);
	static bool is_builtin_method_vararg(Variant::Type in_type_arg, const StringName &in_method);
	static void get_builtin_method_list(Variant::Type in_type_arg, List<StringName> *in_list_arg);
	static int get_builtin_method_count(Variant::Type in_type_arg);
	static uint32_t get_builtin_method_hash(Variant::Type in_type_arg, const StringName &in_method);

	void callp(const StringName &in_method, const Variant **in_args, int in_argcount, Variant &out_ret, Callable::CallError &out_error_arg);

	template <typename... VarArgs>
	Variant call(const StringName &in_method, VarArgs... in_args) {
		Variant args[sizeof...(in_args) + 1] = { in_args..., Variant() }; // +1 makes sure zero sized arrays are also supported.
		const Variant *argptrs[sizeof...(in_args) + 1];
		for (uint32_t i = 0; i < sizeof...(in_args); i++) {
			argptrs[i] = &args[i];
		}
		Callable::CallError cerr;
		Variant ret;
		callp(in_method, sizeof...(in_args) == 0 ? nullptr : (const Variant **)argptrs, sizeof...(in_args), ret, cerr);
		if (cerr.error != Callable::CallError::CALL_OK) {
			_variant_call_error(in_method, cerr);
		}
		return ret;
	}

	void call_const(const StringName &in_method, const Variant **in_args, int in_argcount, Variant &out_ret, Callable::CallError &out_error_arg);
	static void call_static(Variant::Type in_type_arg, const StringName &in_method, const Variant **in_args, int in_argcount, Variant &out_ret, Callable::CallError &out_error_arg);

	static String get_call_error_text(const StringName &in_method, const Variant **in_argptrs, int in_argcount, const Callable::CallError &in_ce);
	static String get_call_error_text(Object *in_base, const StringName &in_method, const Variant **in_argptrs, int in_argcount, const Callable::CallError &in_ce);
	static String get_callable_error_text(const Callable &in_callable, const Variant **in_argptrs, int in_argcount, const Callable::CallError &in_ce);

	//dynamic (includes Object)
	void get_method_list(List<MethodInfo> *in_list_arg) const;
	bool has_method(const StringName &in_method) const;

	/* Constructors */

	typedef void (*ValidatedConstructor)(Variant *out_base_arg, const Variant **in_args);
	typedef void (*PTRConstructor)(void *out_base_arg, const void **in_args);

	static int get_constructor_count(Variant::Type in_type_arg);
	static ValidatedConstructor get_validated_constructor(Variant::Type in_type_arg, int in_constructor);
	static PTRConstructor get_ptr_constructor(Variant::Type in_type_arg, int in_constructor);
	static int get_constructor_argument_count(Variant::Type in_type_arg, int in_constructor);
	static Variant::Type get_constructor_argument_type(Variant::Type in_type_arg, int in_constructor, int in_argument);
	static String get_constructor_argument_name(Variant::Type in_type_arg, int in_constructor, int in_argument);
	static void construct(Variant::Type in_type_arg, Variant &out_base_arg, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg);

	static void get_constructor_list(Type in_type_arg, List<MethodInfo> *out_list); //convenience

	/* Destructors */

	// Only ptrcall is available.
	typedef void (*PTRDestructor)(void *out_base_arg);

	static PTRDestructor get_ptr_destructor(Variant::Type in_type_arg);
	static bool has_destructor(Variant::Type in_type_arg);

	/* Properties */

	void set_named(const StringName &in_member, const Variant &in_value, bool &out_valid);
	Variant get_named(const StringName &in_member, bool &out_valid) const;

	typedef void (*ValidatedSetter)(Variant *out_base_arg, const Variant *in_value);
	typedef void (*ValidatedGetter)(const Variant *in_base, Variant *out_value_arg);

	static bool has_member(Variant::Type in_type_arg, const StringName &in_member);
	static Variant::Type get_member_type(Variant::Type in_type_arg, const StringName &in_member);
	static void get_member_list(Type in_type_arg, List<StringName> *out_members);
	static int get_member_count(Type in_type_arg);

	static ValidatedSetter get_member_validated_setter(Variant::Type in_type_arg, const StringName &in_member);
	static ValidatedGetter get_member_validated_getter(Variant::Type in_type_arg, const StringName &in_member);

	typedef void (*PTRSetter)(void *out_base_arg, const void *in_value);
	typedef void (*PTRGetter)(const void *in_base, void *out_value_arg);

	static PTRSetter get_member_ptr_setter(Variant::Type in_type_arg, const StringName &in_member);
	static PTRGetter get_member_ptr_getter(Variant::Type in_type_arg, const StringName &in_member);

	/* Indexing */

	static bool has_indexing(Variant::Type in_type_arg);
	static Variant::Type get_indexed_element_type(Variant::Type in_type_arg);
	static uint32_t get_indexed_element_usage(Variant::Type in_type_arg);

	typedef void (*ValidatedIndexedSetter)(Variant *out_base_arg, int64_t in_index, const Variant *in_value, bool *out_oob);
	typedef void (*ValidatedIndexedGetter)(const Variant *in_base, int64_t in_index, Variant *out_value_arg, bool *out_oob);

	static ValidatedIndexedSetter get_member_validated_indexed_setter(Variant::Type in_type_arg);
	static ValidatedIndexedGetter get_member_validated_indexed_getter(Variant::Type in_type_arg);

	typedef void (*PTRIndexedSetter)(void *out_base_arg, int64_t in_index, const void *in_value);
	typedef void (*PTRIndexedGetter)(const void *in_base, int64_t in_index, void *out_value_arg);

	static PTRIndexedSetter get_member_ptr_indexed_setter(Variant::Type in_type_arg);
	static PTRIndexedGetter get_member_ptr_indexed_getter(Variant::Type in_type_arg);

	void set_indexed(int64_t in_index, const Variant &in_value, bool &out_valid, bool &out_oob);
	Variant get_indexed(int64_t in_index, bool &out_valid, bool &out_oob) const;

	uint64_t get_indexed_size() const;

	/* Keying */

	static bool is_keyed(Variant::Type in_type_arg);

	typedef void (*ValidatedKeyedSetter)(Variant *in_base, const Variant *in_key, const Variant *in_value, bool *out_valid);
	typedef void (*ValidatedKeyedGetter)(const Variant *in_base, const Variant *in_key, Variant *in_value, bool *out_valid);
	typedef bool (*ValidatedKeyedChecker)(const Variant *in_base, const Variant *in_key, bool *out_valid);

	static ValidatedKeyedSetter get_member_validated_keyed_setter(Variant::Type in_type_arg);
	static ValidatedKeyedGetter get_member_validated_keyed_getter(Variant::Type in_type_arg);
	static ValidatedKeyedChecker get_member_validated_keyed_checker(Variant::Type in_type_arg);

	typedef void (*PTRKeyedSetter)(void *in_base, const void *in_key, const void *in_value);
	typedef void (*PTRKeyedGetter)(const void *in_base, const void *in_key, void *out_value_arg);
	typedef uint32_t (*PTRKeyedChecker)(const void *in_base, const void *in_key);

	static PTRKeyedSetter get_member_ptr_keyed_setter(Variant::Type in_type_arg);
	static PTRKeyedGetter get_member_ptr_keyed_getter(Variant::Type in_type_arg);
	static PTRKeyedChecker get_member_ptr_keyed_checker(Variant::Type in_type_arg);

	void set_keyed(const Variant &in_key, const Variant &in_value, bool &out_valid);
	Variant get_keyed(const Variant &in_key, bool &out_valid) const;
	bool has_key(const Variant &in_key, bool &out_valid) const;

	/* Generic */
	enum VariantSetError {
		SET_OK,
		SET_KEYED_ERR,
		SET_NAMED_ERR,
		SET_INDEXED_ERR
	};
	enum VariantGetError {
		GET_OK,
		GET_KEYED_ERR,
		GET_NAMED_ERR,
		GET_INDEXED_ERR
	};
	void set(const Variant &in_index, const Variant &in_value, bool *out_valid = nullptr, VariantSetError *out_err_code = nullptr);
	Variant get(const Variant &in_index, bool *out_valid = nullptr, VariantGetError *out_err_code = nullptr) const;
	bool in(const Variant &in_index, bool *out_valid = nullptr) const;

	bool iter_init(Variant &out_iter, bool &out_valid) const;
	bool iter_next(Variant &out_iter, bool &out_valid) const;
	Variant iter_get(const Variant &out_iter, bool &out_valid) const;

	void get_property_list(List<PropertyInfo> *in_list_arg) const;

	static void call_utility_function(const StringName &in_name_arg, Variant *out_ret, const Variant **in_args, int in_argcount, Callable::CallError &out_error_arg);
	static bool has_utility_function(const StringName &in_name_arg);

	typedef void (*ValidatedUtilityFunction)(Variant *out_ret, const Variant **in_args, int in_argcount);
	typedef void (*PTRUtilityFunction)(void *out_ret, const void **in_args, int in_argcount);

	static ValidatedUtilityFunction get_validated_utility_function(const StringName &in_name_arg);
	static PTRUtilityFunction get_ptr_utility_function(const StringName &in_name_arg);

	enum UtilityFunctionType {
		UTILITY_FUNC_TYPE_MATH,
		UTILITY_FUNC_TYPE_RANDOM,
		UTILITY_FUNC_TYPE_GENERAL,
	};

	static UtilityFunctionType get_utility_function_type(const StringName &in_name_arg);

	static MethodInfo get_utility_function_info(const StringName &in_name_arg);
	static int get_utility_function_argument_count(const StringName &in_name_arg);
	static Variant::Type get_utility_function_argument_type(const StringName &in_name_arg, int in_arg);
	static String get_utility_function_argument_name(const StringName &in_name_arg, int in_arg);
	static bool has_utility_function_return_value(const StringName &in_name_arg);
	static Variant::Type get_utility_function_return_type(const StringName &in_name_arg);
	static bool is_utility_function_vararg(const StringName &in_name_arg);
	static uint32_t get_utility_function_hash(const StringName &in_name_arg);

	static void get_utility_function_list(List<StringName> *out_functions);
	static int get_utility_function_count();

	[[nodiscard]] bool operator==(const Variant &in_variant) const;
	[[nodiscard]] bool operator<(const Variant &in_variant) const;
	[[nodiscard]] _ALWAYS_INLINE_ bool operator!=(const Variant &in_variant) const { return !(*this == in_variant); }
	[[nodiscard]] _ALWAYS_INLINE_ bool operator<=(const Variant &in_variant) const { return !(in_variant < *this); }
	[[nodiscard]] _ALWAYS_INLINE_ bool operator>(const Variant &in_variant) const { return in_variant < *this; }
	[[nodiscard]] _ALWAYS_INLINE_ bool operator>=(const Variant &in_variant) const { return !(*this < in_variant); }

	uint32_t hash() const;
	uint32_t recursive_hash(int in_recursion_count) const;

	// Performs a semantic comparison (where NaN == NaN). Falls back to normal equality comparison (OP_EQUAL) when no special handling is needed.
	bool hash_compare(const Variant &in_variant, int in_recursion_count = 0, bool in_semantic_comparison = true) const;
	bool identity_compare(const Variant &in_variant) const;
	bool booleanize() const;
	String stringify(int in_recursion_count = 0) const;
	String to_json_string() const;

	static void get_constants_for_type(Variant::Type in_type_arg, List<StringName> *in_constants);
	static int get_constants_count_for_type(Variant::Type in_type_arg);
	static bool has_constant(Variant::Type in_type_arg, const StringName &in_value);
	static Variant get_constant_value(Variant::Type in_type_arg, const StringName &in_value, bool *out_valid = nullptr);

	static void get_enums_for_type(Variant::Type in_type_arg, List<StringName> *in_enums);
	static void get_enumerations_for_enum(Variant::Type in_type_arg, const StringName &in_enum_name, List<StringName> *in_enumerations);
	static int get_enum_value(Variant::Type in_type_arg, const StringName &in_enum_name, const StringName &in_enumeration, bool *out_valid = nullptr);
	static bool has_enum(Variant::Type in_type_arg, const StringName &in_enum_name);
	static StringName get_enum_for_enumeration(Variant::Type in_type_arg, const StringName &in_enumeration);

	typedef String (*ObjectDeConstruct)(const Variant &in_object, void *in_ud);
	typedef void (*ObjectConstruct)(const String &in_text, void *in_ud, Variant &out_value_arg);

	String get_construct_string() const;
	static void construct_from_string(const String &in_string_arg, Variant &out_value_arg, ObjectConstruct in_obj_construct = nullptr, void *in_construct_ud = nullptr);

	void operator=(const Variant &in_variant); // only this is enough for all the other types
	void operator=(Variant &&in_variant) {
		if (unlikely(this == &in_variant)) {
			return;
		}
		clear();
		type = in_variant.type;
		_data = in_variant._data;
		in_variant.type = NIL;
	}

	static void register_types();
	static void unregister_types();

	Variant(const Variant &in_variant);
	Variant(Variant &&in_variant) {
		type = in_variant.type;
		_data = in_variant._data;
		in_variant.type = NIL;
	}
	_FORCE_INLINE_ Variant() {}
	_FORCE_INLINE_ ~Variant() {
		if (unlikely(needs_deinit[type])) { // Make it fast for types that don't need deinit.
			_clear_internal();
		}
	}
};

template <>
IPAddress Variant::to<IPAddress>() const;

template <typename... VarArgs>
Vector<Variant> varray(VarArgs... in_args) {
	return Vector<Variant>{ in_args... };
}

template <>
struct HashMapComparatorDefault<Variant> {
	static bool compare(const Variant &in_lhs, const Variant &in_rhs) { return in_lhs.hash_compare(in_rhs); }
};

struct StringLikeVariantComparator {
	static bool compare(const Variant &in_lhs, const Variant &in_rhs);
};

struct StringLikeVariantOrder {
	static bool compare(const Variant &in_lhs, const Variant &in_rhs);

	_ALWAYS_INLINE_ bool operator()(const Variant &in_lhs, const Variant &in_rhs) const {
		return compare(in_lhs, in_rhs);
	}
};

Variant::ObjData &Variant::_get_obj() {
	return *reinterpret_cast<ObjData *>(&_data._mem[0]);
}

const Variant::ObjData &Variant::_get_obj() const {
	return *reinterpret_cast<const ObjData *>(&_data._mem[0]);
}

template <typename... VarArgs>
String vformat(const String &in_text, const VarArgs... in_args) {
	Variant args[sizeof...(in_args) + 1] = { in_args..., Variant() }; // +1 makes sure zero sized arrays are also supported.

	bool error = false;
	String fmt = in_text.sprintf(Span(args, sizeof...(in_args)), &error);

	RETURN_VALUE_IF_MSG(error, String(), String("Formatting error in string \"") + in_text + "\": " + fmt + ".");

	return fmt;
}

template <typename... VarArgs>
Variant Callable::call(VarArgs... in_args) const {
	Variant args[sizeof...(in_args) + 1] = { in_args..., 0 }; // +1 makes sure zero sized arrays are also supported.
	const Variant *argptrs[sizeof...(in_args) + 1];
	for (uint32_t i = 0; i < sizeof...(in_args); i++) {
		argptrs[i] = &args[i];
	}

	Variant ret;
	CallError ce;
	callp(sizeof...(in_args) == 0 ? nullptr : (const Variant **)argptrs, sizeof...(in_args), ret, ce);
	return ret;
}

template <typename... VarArgs>
Callable Callable::bind(VarArgs... in_args) const {
	Variant args[sizeof...(in_args) + 1] = { in_args..., Variant() }; // +1 makes sure zero sized arrays are also supported.
	const Variant *argptrs[sizeof...(in_args) + 1];
	for (uint32_t i = 0; i < sizeof...(in_args); i++) {
		argptrs[i] = &args[i];
	}
	return bindp(sizeof...(in_args) == 0 ? nullptr : (const Variant **)argptrs, sizeof...(in_args));
}

Variant &Array::Iterator::operator*() const {
	if (unlikely(read_only)) {
		*read_only = *element_ptr;
		return *read_only;
	}
	return *element_ptr;
}

Variant *Array::Iterator::operator->() const {
	if (unlikely(read_only)) {
		*read_only = *element_ptr;
		return read_only;
	}
	return element_ptr;
}

Array::Iterator &Array::Iterator::operator++() {
	element_ptr++;
	return *this;
}

Array::Iterator &Array::Iterator::operator--() {
	element_ptr--;
	return *this;
}

Array::ConstIterator &Array::ConstIterator::operator++() {
	element_ptr++;
	return *this;
}

Array::ConstIterator &Array::ConstIterator::operator--() {
	element_ptr--;
	return *this;
}

// Zero-constructing Variant results in NULL.
template <>
struct is_zero_constructible<Variant> : std::true_type {};
