/**************************************************************************/
/*  variant_setget.cpp                                                    */

#include "variant_setget.h"

#include "core/debugger/engine_debugger.h"
#include "core/io/resource.h"
#include "core/variant/variant_callable.h"

struct VariantSetterGetterInfo {
	void (*setter)(Variant *out_base_arg, const Variant *in_value, bool &out_valid);
	void (*getter)(const Variant *in_base, Variant *out_value_arg);
	Variant::ValidatedSetter validated_setter;
	Variant::ValidatedGetter validated_getter;
	Variant::PTRSetter ptr_setter;
	Variant::PTRGetter ptr_getter;
	Variant::Type member_type;
};

static LocalVector<VariantSetterGetterInfo> variant_setters_getters[Variant::VARIANT_MAX];
static LocalVector<StringName> variant_setters_getters_names[Variant::VARIANT_MAX]; //one next to another to make it cache friendly

template <typename T>
static void register_member(Variant::Type in_type_arg, const StringName &in_member) {
	VariantSetterGetterInfo sgi;
	sgi.setter = T::set;
	sgi.validated_setter = T::validated_set;
	sgi.ptr_setter = T::ptr_set;

	sgi.getter = T::get;
	sgi.validated_getter = T::validated_get;
	sgi.ptr_getter = T::ptr_get;

	sgi.member_type = T::get_type();

	variant_setters_getters[in_type_arg].push_back(sgi);
	variant_setters_getters_names[in_type_arg].push_back(in_member);
}

void register_named_setters_getters() {
#define REGISTER_MEMBER(m_base_type, m_member) register_member<VariantSetGet_##m_base_type##_##m_member>(GetTypeInfo<m_base_type>::VARIANT_TYPE, #m_member)

	REGISTER_MEMBER(Vector2, x);
	REGISTER_MEMBER(Vector2, y);

	REGISTER_MEMBER(Vector2i, x);
	REGISTER_MEMBER(Vector2i, y);

	REGISTER_MEMBER(Vector3, x);
	REGISTER_MEMBER(Vector3, y);
	REGISTER_MEMBER(Vector3, z);

	REGISTER_MEMBER(Vector3i, x);
	REGISTER_MEMBER(Vector3i, y);
	REGISTER_MEMBER(Vector3i, z);

	REGISTER_MEMBER(Vector4, x);
	REGISTER_MEMBER(Vector4, y);
	REGISTER_MEMBER(Vector4, z);
	REGISTER_MEMBER(Vector4, w);

	REGISTER_MEMBER(Vector4i, x);
	REGISTER_MEMBER(Vector4i, y);
	REGISTER_MEMBER(Vector4i, z);
	REGISTER_MEMBER(Vector4i, w);

	REGISTER_MEMBER(Rect2, position);
	REGISTER_MEMBER(Rect2, size);
	REGISTER_MEMBER(Rect2, end);

	REGISTER_MEMBER(Rect2i, position);
	REGISTER_MEMBER(Rect2i, size);
	REGISTER_MEMBER(Rect2i, end);

	REGISTER_MEMBER(AABB, position);
	REGISTER_MEMBER(AABB, size);
	REGISTER_MEMBER(AABB, end);

	REGISTER_MEMBER(Transform2D, x);
	REGISTER_MEMBER(Transform2D, y);
	REGISTER_MEMBER(Transform2D, origin);

	REGISTER_MEMBER(Plane, x);
	REGISTER_MEMBER(Plane, y);
	REGISTER_MEMBER(Plane, z);
	REGISTER_MEMBER(Plane, d);
	REGISTER_MEMBER(Plane, normal);

	REGISTER_MEMBER(Quaternion, x);
	REGISTER_MEMBER(Quaternion, y);
	REGISTER_MEMBER(Quaternion, z);
	REGISTER_MEMBER(Quaternion, w);

	REGISTER_MEMBER(Basis, x);
	REGISTER_MEMBER(Basis, y);
	REGISTER_MEMBER(Basis, z);

	REGISTER_MEMBER(Transform3D, basis);
	REGISTER_MEMBER(Transform3D, origin);

	REGISTER_MEMBER(Projection, x);
	REGISTER_MEMBER(Projection, y);
	REGISTER_MEMBER(Projection, z);
	REGISTER_MEMBER(Projection, w);

	REGISTER_MEMBER(Color, r);
	REGISTER_MEMBER(Color, g);
	REGISTER_MEMBER(Color, b);
	REGISTER_MEMBER(Color, a);

	REGISTER_MEMBER(Color, r8);
	REGISTER_MEMBER(Color, g8);
	REGISTER_MEMBER(Color, b8);
	REGISTER_MEMBER(Color, a8);

	REGISTER_MEMBER(Color, h);
	REGISTER_MEMBER(Color, s);
	REGISTER_MEMBER(Color, v);

	REGISTER_MEMBER(Color, ok_hsl_h);
	REGISTER_MEMBER(Color, ok_hsl_s);
	REGISTER_MEMBER(Color, ok_hsl_l);
}

void unregister_named_setters_getters() {
	for (int i = 0; i < Variant::VARIANT_MAX; i++) {
		variant_setters_getters[i].clear();
		variant_setters_getters_names[i].clear();
	}
}

bool Variant::has_member(Variant::Type in_type_arg, const StringName &in_member) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX, false);

	for (const StringName &member : variant_setters_getters_names[in_type_arg]) {
		if (member == in_member) {
			return true;
		}
	}
	return false;
}

Variant::Type Variant::get_member_type(Variant::Type in_type_arg, const StringName &in_member) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX, Variant::VARIANT_MAX);

	for (uint32_t i = 0; i < variant_setters_getters_names[in_type_arg].size(); i++) {
		if (variant_setters_getters_names[in_type_arg][i] == in_member) {
			return variant_setters_getters[in_type_arg][i].member_type;
		}
	}

	return Variant::NIL;
}

void Variant::get_member_list(Variant::Type in_type_arg, List<StringName> *out_members) {
	for (const StringName &member : variant_setters_getters_names[in_type_arg]) {
		out_members->push_back(member);
	}
}

int Variant::get_member_count(Type in_type_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX, -1);
	return variant_setters_getters_names[in_type_arg].size();
}

Variant::ValidatedSetter Variant::get_member_validated_setter(Variant::Type in_type_arg, const StringName &in_member) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX, nullptr);

	for (uint32_t i = 0; i < variant_setters_getters_names[in_type_arg].size(); i++) {
		if (variant_setters_getters_names[in_type_arg][i] == in_member) {
			return variant_setters_getters[in_type_arg][i].validated_setter;
		}
	}

	return nullptr;
}
Variant::ValidatedGetter Variant::get_member_validated_getter(Variant::Type in_type_arg, const StringName &in_member) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX, nullptr);

	for (uint32_t i = 0; i < variant_setters_getters_names[in_type_arg].size(); i++) {
		if (variant_setters_getters_names[in_type_arg][i] == in_member) {
			return variant_setters_getters[in_type_arg][i].validated_getter;
		}
	}

	return nullptr;
}

Variant::PTRSetter Variant::get_member_ptr_setter(Variant::Type in_type_arg, const StringName &in_member) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX, nullptr);

	for (uint32_t i = 0; i < variant_setters_getters_names[in_type_arg].size(); i++) {
		if (variant_setters_getters_names[in_type_arg][i] == in_member) {
			return variant_setters_getters[in_type_arg][i].ptr_setter;
		}
	}

	return nullptr;
}

Variant::PTRGetter Variant::get_member_ptr_getter(Variant::Type in_type_arg, const StringName &in_member) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX, nullptr);

	for (uint32_t i = 0; i < variant_setters_getters_names[in_type_arg].size(); i++) {
		if (variant_setters_getters_names[in_type_arg][i] == in_member) {
			return variant_setters_getters[in_type_arg][i].ptr_getter;
		}
	}

	return nullptr;
}

void Variant::set_named(const StringName &in_member, const Variant &in_value, bool &out_valid) {
	uint32_t s = variant_setters_getters[type].size();
	if (s) {
		for (uint32_t i = 0; i < s; i++) {
			if (variant_setters_getters_names[type][i] == in_member) {
				variant_setters_getters[type][i].setter(this, &in_value, out_valid);
				return;
			}
		}
		out_valid = false;

	} else if (type == Variant::OBJECT) {
		Object *obj = get_validated_object();
		if (!obj) {
			out_valid = false;
		} else {
			obj->set(in_member, in_value, &out_valid);
			return;
		}
	} else if (type == Variant::DICTIONARY) {
		Dictionary &dict = VariantInternalAccessor<Dictionary>::get(this);
		out_valid = dict.set(in_member, in_value);
	} else {
		out_valid = false;
	}
}

Variant Variant::get_named(const StringName &in_member, bool &out_valid) const {
	uint32_t s = variant_setters_getters[type].size();
	if (s) {
		for (uint32_t i = 0; i < s; i++) {
			if (variant_setters_getters_names[type][i] == in_member) {
				Variant ret;
				variant_setters_getters[type][i].getter(this, &ret);
				out_valid = true;
				return ret;
			}
		}
	}

	switch (type) {
		case Variant::OBJECT: {
			Object *obj = get_validated_object();
			if (!obj) {
				out_valid = false;
				return "Instance base is null.";
			} else {
				return obj->get(in_member, &out_valid);
			}
		} break;
		case Variant::DICTIONARY: {
			const Variant *v = VariantInternalAccessor<Dictionary>::get(this).getptr(in_member);
			if (v) {
				out_valid = true;
				return *v;
			}
		} break;
		default: {
			if (Variant::has_builtin_method(type, in_member)) {
				out_valid = true;
				return Callable(heap_new(VariantCallable(*this, in_member)));
			}
		} break;
	}

	out_valid = false;
	return Variant();
}

/**** INDEXED SETTERS AND GETTERS ****/

#ifdef DEBUG_ENABLED

#define OOB_TEST(m_idx, m_v) \
	RETURN_IF_BAD_INDEX(m_idx, m_v)

#else

#define OOB_TEST(m_idx, m_v)

#endif

#ifdef DEBUG_ENABLED

#define NULL_TEST(m_key) \
	RETURN_IF_NULL(m_key)

#else

#define NULL_TEST(m_key)

#endif

#define INDEXED_SETGET_STRUCT_TYPED(m_base_type, m_elem_type) \
	struct VariantIndexedSetGet_##m_base_type { \
		static void get(const Variant *in_base, int64_t in_index, Variant *out_value_arg, bool *out_oob) { \
			int64_t size = VariantInternalAccessor<m_base_type>::get(in_base).size(); \
			if (in_index < 0) { \
				in_index += size; \
			} \
			if (in_index < 0 || in_index >= size) { \
				*out_oob = true; \
				return; \
			} \
			VariantTypeAdjust<m_elem_type>::adjust(out_value_arg); \
			VariantInternalAccessor<m_elem_type>::get(out_value_arg) = (VariantInternalAccessor<m_base_type>::get(in_base))[in_index]; \
			*out_oob = false; \
		} \
		static void ptr_get(const void *in_base, int64_t in_index, void *member) { \
			/* avoid ptrconvert for performance*/ \
			const m_base_type &v = *reinterpret_cast<const m_base_type *>(in_base); \
			if (in_index < 0) \
				in_index += v.size(); \
			OOB_TEST(in_index, v.size()); \
			PtrToArg<m_elem_type>::encode(v[in_index], member); \
		} \
		static void set(Variant *out_base_arg, int64_t in_index, const Variant *in_value, bool *out_valid, bool *out_oob) { \
			if (in_value->get_type() != GetTypeInfo<m_elem_type>::VARIANT_TYPE) { \
				*out_oob = false; \
				*out_valid = false; \
				return; \
			} \
			int64_t size = VariantInternalAccessor<m_base_type>::get(out_base_arg).size(); \
			if (in_index < 0) { \
				in_index += size; \
			} \
			if (in_index < 0 || in_index >= size) { \
				*out_oob = true; \
				*out_valid = false; \
				return; \
			} \
			(VariantInternalAccessor<m_base_type>::get(out_base_arg)).write[in_index] = VariantInternalAccessor<m_elem_type>::get(in_value); \
			*out_oob = false; \
			*out_valid = true; \
		} \
		static void validated_set(Variant *out_base_arg, int64_t in_index, const Variant *in_value, bool *out_oob) { \
			int64_t size = VariantInternalAccessor<m_base_type>::get(out_base_arg).size(); \
			if (in_index < 0) { \
				in_index += size; \
			} \
			if (in_index < 0 || in_index >= size) { \
				*out_oob = true; \
				return; \
			} \
			(VariantInternalAccessor<m_base_type>::get(out_base_arg)).write[in_index] = VariantInternalAccessor<m_elem_type>::get(in_value); \
			*out_oob = false; \
		} \
		static void ptr_set(void *out_base_arg, int64_t in_index, const void *member) { \
			/* avoid ptrconvert for performance*/ \
			m_base_type &v = *reinterpret_cast<m_base_type *>(out_base_arg); \
			if (in_index < 0) \
				in_index += v.size(); \
			OOB_TEST(in_index, v.size()); \
			v.write[in_index] = PtrToArg<m_elem_type>::convert(member); \
		} \
		static Variant::Type get_index_type() { \
			return GetTypeInfo<m_elem_type>::VARIANT_TYPE; \
		} \
		static uint32_t get_index_usage() { \
			return GetTypeInfo<m_elem_type>::get_class_info().usage; \
		} \
		static uint64_t get_indexed_size(const Variant *in_base) { \
			return VariantInternalAccessor<m_base_type>::get(in_base).size(); \
		} \
	};

#define INDEXED_SETGET_STRUCT_TYPED_NUMERIC(m_base_type, m_elem_type, m_assign_type) \
	struct VariantIndexedSetGet_##m_base_type { \
		static void get(const Variant *in_base, int64_t in_index, Variant *out_value_arg, bool *out_oob) { \
			int64_t size = VariantInternalAccessor<m_base_type>::get(in_base).size(); \
			if (in_index < 0) { \
				in_index += size; \
			} \
			if (in_index < 0 || in_index >= size) { \
				*out_oob = true; \
				return; \
			} \
			VariantTypeAdjust<m_elem_type>::adjust(out_value_arg); \
			VariantInternalAccessor<m_elem_type>::get(out_value_arg) = (VariantInternalAccessor<m_base_type>::get(in_base))[in_index]; \
			*out_oob = false; \
		} \
		static void ptr_get(const void *in_base, int64_t in_index, void *member) { \
			/* avoid ptrconvert for performance*/ \
			const m_base_type &v = *reinterpret_cast<const m_base_type *>(in_base); \
			if (in_index < 0) \
				in_index += v.size(); \
			OOB_TEST(in_index, v.size()); \
			PtrToArg<m_elem_type>::encode(v[in_index], member); \
		} \
		static void set(Variant *out_base_arg, int64_t in_index, const Variant *in_value, bool *out_valid, bool *out_oob) { \
			int64_t size = VariantInternalAccessor<m_base_type>::get(out_base_arg).size(); \
			if (in_index < 0) { \
				in_index += size; \
			} \
			if (in_index < 0 || in_index >= size) { \
				*out_oob = true; \
				*out_valid = false; \
				return; \
			} \
			m_assign_type num; \
			if (in_value->get_type() == Variant::INT) { \
				num = (m_assign_type) * &VariantInternalAccessor<int64_t>::get(in_value); \
			} else if (in_value->get_type() == Variant::FLOAT) { \
				num = (m_assign_type) * &VariantInternalAccessor<double>::get(in_value); \
			} else { \
				*out_oob = false; \
				*out_valid = false; \
				return; \
			} \
			(VariantInternalAccessor<m_base_type>::get(out_base_arg)).write[in_index] = num; \
			*out_oob = false; \
			*out_valid = true; \
		} \
		static void validated_set(Variant *out_base_arg, int64_t in_index, const Variant *in_value, bool *out_oob) { \
			int64_t size = VariantInternalAccessor<m_base_type>::get(out_base_arg).size(); \
			if (in_index < 0) { \
				in_index += size; \
			} \
			if (in_index < 0 || in_index >= size) { \
				*out_oob = true; \
				return; \
			} \
			(VariantInternalAccessor<m_base_type>::get(out_base_arg)).write[in_index] = VariantInternalAccessor<m_elem_type>::get(in_value); \
			*out_oob = false; \
		} \
		static void ptr_set(void *out_base_arg, int64_t in_index, const void *member) { \
			/* avoid ptrconvert for performance*/ \
			m_base_type &v = *reinterpret_cast<m_base_type *>(out_base_arg); \
			if (in_index < 0) \
				in_index += v.size(); \
			OOB_TEST(in_index, v.size()); \
			v.write[in_index] = PtrToArg<m_elem_type>::convert(member); \
		} \
		static Variant::Type get_index_type() { \
			return GetTypeInfo<m_elem_type>::VARIANT_TYPE; \
		} \
		static uint32_t get_index_usage() { \
			return GetTypeInfo<m_elem_type>::get_class_info().usage; \
		} \
		static uint64_t get_indexed_size(const Variant *in_base) { \
			return VariantInternalAccessor<m_base_type>::get(in_base).size(); \
		} \
	};

#define INDEXED_SETGET_STRUCT_BUILTIN_NUMERIC(m_base_type, m_elem_type, m_assign_type, m_max) \
	struct VariantIndexedSetGet_##m_base_type { \
		static void get(const Variant *in_base, int64_t in_index, Variant *out_value_arg, bool *out_oob) { \
			if (in_index < 0 || in_index >= m_max) { \
				*out_oob = true; \
				return; \
			} \
			VariantTypeAdjust<m_elem_type>::adjust(out_value_arg); \
			VariantInternalAccessor<m_elem_type>::get(out_value_arg) = (VariantInternalAccessor<m_base_type>::get(in_base))[in_index]; \
			*out_oob = false; \
		} \
		static void ptr_get(const void *in_base, int64_t in_index, void *member) { \
			/* avoid ptrconvert for performance*/ \
			const m_base_type &v = *reinterpret_cast<const m_base_type *>(in_base); \
			OOB_TEST(in_index, m_max); \
			PtrToArg<m_elem_type>::encode(v[in_index], member); \
		} \
		static void set(Variant *out_base_arg, int64_t in_index, const Variant *in_value, bool *out_valid, bool *out_oob) { \
			if (in_index < 0 || in_index >= m_max) { \
				*out_oob = true; \
				*out_valid = false; \
				return; \
			} \
			m_assign_type num; \
			if (in_value->get_type() == Variant::INT) { \
				num = (m_assign_type) * &VariantInternalAccessor<int64_t>::get(in_value); \
			} else if (in_value->get_type() == Variant::FLOAT) { \
				num = (m_assign_type) * &VariantInternalAccessor<double>::get(in_value); \
			} else { \
				*out_oob = false; \
				*out_valid = false; \
				return; \
			} \
			(VariantInternalAccessor<m_base_type>::get(out_base_arg))[in_index] = num; \
			*out_oob = false; \
			*out_valid = true; \
		} \
		static void validated_set(Variant *out_base_arg, int64_t in_index, const Variant *in_value, bool *out_oob) { \
			if (in_index < 0 || in_index >= m_max) { \
				*out_oob = true; \
				return; \
			} \
			(VariantInternalAccessor<m_base_type>::get(out_base_arg))[in_index] = VariantInternalAccessor<m_elem_type>::get(in_value); \
			*out_oob = false; \
		} \
		static void ptr_set(void *out_base_arg, int64_t in_index, const void *member) { \
			/* avoid ptrconvert for performance*/ \
			m_base_type &v = *reinterpret_cast<m_base_type *>(out_base_arg); \
			OOB_TEST(in_index, m_max); \
			v[in_index] = PtrToArg<m_elem_type>::convert(member); \
		} \
		static Variant::Type get_index_type() { \
			return GetTypeInfo<m_elem_type>::VARIANT_TYPE; \
		} \
		static uint32_t get_index_usage() { \
			return GetTypeInfo<m_elem_type>::get_class_info().usage; \
		} \
		static uint64_t get_indexed_size(const Variant *in_base) { \
			return m_max; \
		} \
	};

#define INDEXED_SETGET_STRUCT_BUILTIN_ACCESSOR(m_base_type, m_elem_type, m_accessor, m_max) \
	struct VariantIndexedSetGet_##m_base_type { \
		static void get(const Variant *in_base, int64_t in_index, Variant *out_value_arg, bool *out_oob) { \
			if (in_index < 0 || in_index >= m_max) { \
				*out_oob = true; \
				return; \
			} \
			VariantTypeAdjust<m_elem_type>::adjust(out_value_arg); \
			VariantInternalAccessor<m_elem_type>::get(out_value_arg) = (VariantInternalAccessor<m_base_type>::get(in_base))m_accessor[in_index]; \
			*out_oob = false; \
		} \
		static void ptr_get(const void *in_base, int64_t in_index, void *member) { \
			/* avoid ptrconvert for performance*/ \
			const m_base_type &v = *reinterpret_cast<const m_base_type *>(in_base); \
			OOB_TEST(in_index, m_max); \
			PtrToArg<m_elem_type>::encode(v m_accessor[in_index], member); \
		} \
		static void set(Variant *out_base_arg, int64_t in_index, const Variant *in_value, bool *out_valid, bool *out_oob) { \
			if (in_value->get_type() != GetTypeInfo<m_elem_type>::VARIANT_TYPE) { \
				*out_oob = false; \
				*out_valid = false; \
			} \
			if (in_index < 0 || in_index >= m_max) { \
				*out_oob = true; \
				*out_valid = false; \
				return; \
			} \
			(VariantInternalAccessor<m_base_type>::get(out_base_arg)) m_accessor[in_index] = VariantInternalAccessor<m_elem_type>::get(in_value); \
			*out_oob = false; \
			*out_valid = true; \
		} \
		static void validated_set(Variant *out_base_arg, int64_t in_index, const Variant *in_value, bool *out_oob) { \
			if (in_index < 0 || in_index >= m_max) { \
				*out_oob = true; \
				return; \
			} \
			(VariantInternalAccessor<m_base_type>::get(out_base_arg)) m_accessor[in_index] = VariantInternalAccessor<m_elem_type>::get(in_value); \
			*out_oob = false; \
		} \
		static void ptr_set(void *out_base_arg, int64_t in_index, const void *member) { \
			/* avoid ptrconvert for performance*/ \
			m_base_type &v = *reinterpret_cast<m_base_type *>(out_base_arg); \
			OOB_TEST(in_index, m_max); \
			v m_accessor[in_index] = PtrToArg<m_elem_type>::convert(member); \
		} \
		static Variant::Type get_index_type() { \
			return GetTypeInfo<m_elem_type>::VARIANT_TYPE; \
		} \
		static uint32_t get_index_usage() { \
			return GetTypeInfo<m_elem_type>::get_class_info().usage; \
		} \
		static uint64_t get_indexed_size(const Variant *in_base) { \
			return m_max; \
		} \
	};

#define INDEXED_SETGET_STRUCT_BUILTIN_FUNC(m_base_type, m_elem_type, m_set, m_get, m_max) \
	struct VariantIndexedSetGet_##m_base_type { \
		static void get(const Variant *in_base, int64_t in_index, Variant *out_value_arg, bool *out_oob) { \
			if (in_index < 0 || in_index >= m_max) { \
				*out_oob = true; \
				return; \
			} \
			VariantTypeAdjust<m_elem_type>::adjust(out_value_arg); \
			VariantInternalAccessor<m_elem_type>::get(out_value_arg) = VariantInternalAccessor<m_base_type>::get(in_base).m_get(in_index); \
			*out_oob = false; \
		} \
		static void ptr_get(const void *in_base, int64_t in_index, void *member) { \
			/* avoid ptrconvert for performance*/ \
			const m_base_type &v = *reinterpret_cast<const m_base_type *>(in_base); \
			OOB_TEST(in_index, m_max); \
			PtrToArg<m_elem_type>::encode(v.m_get(in_index), member); \
		} \
		static void set(Variant *out_base_arg, int64_t in_index, const Variant *in_value, bool *out_valid, bool *out_oob) { \
			if (in_value->get_type() != GetTypeInfo<m_elem_type>::VARIANT_TYPE) { \
				*out_oob = false; \
				*out_valid = false; \
			} \
			if (in_index < 0 || in_index >= m_max) { \
				*out_oob = true; \
				*out_valid = false; \
				return; \
			} \
			VariantInternalAccessor<m_base_type>::get(out_base_arg).m_set(in_index, VariantInternalAccessor<m_elem_type>::get(in_value)); \
			*out_oob = false; \
			*out_valid = true; \
		} \
		static void validated_set(Variant *out_base_arg, int64_t in_index, const Variant *in_value, bool *out_oob) { \
			if (in_index < 0 || in_index >= m_max) { \
				*out_oob = true; \
				return; \
			} \
			VariantInternalAccessor<m_base_type>::get(out_base_arg).m_set(in_index, VariantInternalAccessor<m_elem_type>::get(in_value)); \
			*out_oob = false; \
		} \
		static void ptr_set(void *out_base_arg, int64_t in_index, const void *member) { \
			/* avoid ptrconvert for performance*/ \
			m_base_type &v = *reinterpret_cast<m_base_type *>(out_base_arg); \
			OOB_TEST(in_index, m_max); \
			v.m_set(in_index, PtrToArg<m_elem_type>::convert(member)); \
		} \
		static Variant::Type get_index_type() { \
			return GetTypeInfo<m_elem_type>::VARIANT_TYPE; \
		} \
		static uint32_t get_index_usage() { \
			return GetTypeInfo<m_elem_type>::get_class_info().usage; \
		} \
		static uint64_t get_indexed_size(const Variant *in_base) { \
			return m_max; \
		} \
	};

struct VariantIndexedSetGet_Array {
	static void get(const Variant *in_base, int64_t in_index, Variant *out_value_arg, bool *out_oob) {
		int64_t size = VariantInternalAccessor<Array>::get(in_base).size();
		if (in_index < 0) {
			in_index += size;
		}
		if (in_index < 0 || in_index >= size) {
			*out_oob = true;
			return;
		}
		*out_value_arg = (VariantInternalAccessor<Array>::get(in_base))[in_index];
		*out_oob = false;
	}
	static void ptr_get(const void *in_base, int64_t in_index, void *in_member) {
		/* avoid ptrconvert for performance*/
		const Array &v = *reinterpret_cast<const Array *>(in_base);
		if (in_index < 0) {
			in_index += v.size();
		}
		OOB_TEST(in_index, v.size());
		PtrToArg<Variant>::encode(v[in_index], in_member);
	}
	static void set(Variant *out_base_arg, int64_t in_index, const Variant *in_value, bool *out_valid, bool *out_oob) {
		if (VariantInternalAccessor<Array>::get(out_base_arg).is_read_only()) {
			*out_valid = false;
			*out_oob = true;
			return;
		}
		int64_t size = VariantInternalAccessor<Array>::get(out_base_arg).size();
		if (in_index < 0) {
			in_index += size;
		}
		if (in_index < 0 || in_index >= size) {
			*out_oob = true;
			*out_valid = false;
			return;
		}
		VariantInternalAccessor<Array>::get(out_base_arg).set(in_index, *in_value);
		*out_oob = false;
		*out_valid = true;
	}
	static void validated_set(Variant *out_base_arg, int64_t in_index, const Variant *in_value, bool *out_oob) {
		if (VariantInternalAccessor<Array>::get(out_base_arg).is_read_only()) {
			*out_oob = true;
			return;
		}
		int64_t size = VariantInternalAccessor<Array>::get(out_base_arg).size();
		if (in_index < 0) {
			in_index += size;
		}
		if (in_index < 0 || in_index >= size) {
			*out_oob = true;
			return;
		}
		VariantInternalAccessor<Array>::get(out_base_arg).set(in_index, *in_value);
		*out_oob = false;
	}
	static void ptr_set(void *out_base_arg, int64_t in_index, const void *in_member) {
		/* avoid ptrconvert for performance*/
		Array &v = *reinterpret_cast<Array *>(out_base_arg);
		if (in_index < 0) {
			in_index += v.size();
		}
		OOB_TEST(in_index, v.size());
		v.set(in_index, PtrToArg<Variant>::convert(in_member));
	}
	static Variant::Type get_index_type() { return Variant::NIL; }
	static uint32_t get_index_usage() { return PROPERTY_USAGE_NIL_IS_VARIANT; }
	static uint64_t get_indexed_size(const Variant *in_base) { return 0; }
};

struct VariantIndexedSetGet_Dictionary {
	static void get(const Variant *in_base, int64_t in_index, Variant *out_value_arg, bool *out_oob) {
		const Variant *ptr = VariantInternalAccessor<Dictionary>::get(in_base).getptr(in_index);
		if (!ptr) {
			*out_oob = true;
			return;
		}
		*out_value_arg = *ptr;
		*out_oob = false;
	}
	static void ptr_get(const void *in_base, int64_t in_index, void *in_member) {
		// Avoid ptrconvert for performance.
		const Dictionary &v = *reinterpret_cast<const Dictionary *>(in_base);
		const Variant *ptr = v.getptr(in_index);
		NULL_TEST(ptr);
		PtrToArg<Variant>::encode(*ptr, in_member);
	}
	static void set(Variant *out_base_arg, int64_t in_index, const Variant *in_value, bool *out_valid, bool *out_oob) {
		*out_valid = VariantInternalAccessor<Dictionary>::get(out_base_arg).set(in_index, *in_value);
		*out_oob = VariantInternalAccessor<Dictionary>::get(out_base_arg).is_read_only();
	}
	static void validated_set(Variant *out_base_arg, int64_t in_index, const Variant *in_value, bool *out_oob) {
		VariantInternalAccessor<Dictionary>::get(out_base_arg).set(in_index, *in_value);
		*out_oob = VariantInternalAccessor<Dictionary>::get(out_base_arg).is_read_only();
	}
	static void ptr_set(void *out_base_arg, int64_t in_index, const void *in_member) {
		Dictionary &v = *reinterpret_cast<Dictionary *>(out_base_arg);
		v.set(in_index, PtrToArg<Variant>::convert(in_member));
	}
	static Variant::Type get_index_type() { return Variant::NIL; }
	static uint32_t get_index_usage() { return PROPERTY_USAGE_DEFAULT; }
	static uint64_t get_indexed_size(const Variant *out_base_arg) { return VariantInternalAccessor<Dictionary>::get(out_base_arg).size(); }
};

struct VariantIndexedSetGet_String {
	static void get(const Variant *in_base, int64_t in_index, Variant *out_value_arg, bool *out_oob) {
		int64_t length = VariantInternalAccessor<String>::get(in_base).length();
		if (in_index < 0) {
			in_index += length;
		}
		if (in_index < 0 || in_index >= length) {
			*out_oob = true;
			return;
		}
		*out_value_arg = String::chr((VariantInternalAccessor<String>::get(in_base))[in_index]);
		*out_oob = false;
	}
	static void ptr_get(const void *in_base, int64_t in_index, void *in_member) {
		/* avoid ptrconvert for performance*/
		const String &v = *reinterpret_cast<const String *>(in_base);
		if (in_index < 0) {
			in_index += v.length();
		}
		OOB_TEST(in_index, v.length());
		PtrToArg<String>::encode(String::chr(v[in_index]), in_member);
	}
	static void set(Variant *out_base_arg, int64_t in_index, const Variant *in_value, bool *out_valid, bool *out_oob) {
		if (in_value->get_type() != Variant::STRING) {
			*out_oob = false;
			*out_valid = false;
			return;
		}
		int64_t length = VariantInternalAccessor<String>::get(out_base_arg).length();
		if (in_index < 0) {
			in_index += length;
		}
		if (in_index < 0 || in_index >= length) {
			*out_oob = true;
			*out_valid = false;
			return;
		}
		String *b = &VariantInternalAccessor<String>::get(out_base_arg);
		const String *v = VariantInternal::get_string(in_value);
		if (v->length() == 0) {
			b->remove_at(in_index);
		} else {
			b->set(in_index, v->get(0));
		}
		*out_oob = false;
		*out_valid = true;
	}
	static void validated_set(Variant *out_base_arg, int64_t in_index, const Variant *in_value, bool *out_oob) {
		int64_t length = VariantInternalAccessor<String>::get(out_base_arg).length();
		if (in_index < 0) {
			in_index += length;
		}
		if (in_index < 0 || in_index >= length) {
			*out_oob = true;
			return;
		}
		String *b = &VariantInternalAccessor<String>::get(out_base_arg);
		const String *v = VariantInternal::get_string(in_value);
		if (v->length() == 0) {
			b->remove_at(in_index);
		} else {
			b->set(in_index, v->get(0));
		}
		*out_oob = false;
	}
	static void ptr_set(void *out_base_arg, int64_t in_index, const void *in_member) {
		/* avoid ptrconvert for performance*/
		String &v = *reinterpret_cast<String *>(out_base_arg);
		if (in_index < 0) {
			in_index += v.length();
		}
		OOB_TEST(in_index, v.length());
		const String &m = *reinterpret_cast<const String *>(in_member);
		if (unlikely(m.length() == 0)) {
			v.remove_at(in_index);
		} else {
			v.set(in_index, m.unicode_at(0));
		}
	}
	static Variant::Type get_index_type() { return Variant::STRING; }
	static uint32_t get_index_usage() { return PROPERTY_USAGE_DEFAULT; }
	static uint64_t get_indexed_size(const Variant *in_base) { return VariantInternal::get_string(in_base)->length(); }
};

INDEXED_SETGET_STRUCT_BUILTIN_NUMERIC(Vector2, double, real_t, 2)
INDEXED_SETGET_STRUCT_BUILTIN_NUMERIC(Vector2i, int64_t, int32_t, 2)
INDEXED_SETGET_STRUCT_BUILTIN_NUMERIC(Vector3, double, real_t, 3)
INDEXED_SETGET_STRUCT_BUILTIN_NUMERIC(Vector3i, int64_t, int32_t, 3)
INDEXED_SETGET_STRUCT_BUILTIN_NUMERIC(Vector4, double, real_t, 4)
INDEXED_SETGET_STRUCT_BUILTIN_NUMERIC(Vector4i, int64_t, int32_t, 4)
INDEXED_SETGET_STRUCT_BUILTIN_NUMERIC(Quaternion, double, real_t, 4)
INDEXED_SETGET_STRUCT_BUILTIN_NUMERIC(Color, double, float, 4)

INDEXED_SETGET_STRUCT_BUILTIN_ACCESSOR(Transform2D, Vector2, .columns, 3)
INDEXED_SETGET_STRUCT_BUILTIN_FUNC(Basis, Vector3, set_column, get_column, 3)
INDEXED_SETGET_STRUCT_BUILTIN_ACCESSOR(Projection, Vector4, .columns, 4)

INDEXED_SETGET_STRUCT_TYPED_NUMERIC(PackedByteArray, int64_t, uint8_t)
INDEXED_SETGET_STRUCT_TYPED_NUMERIC(PackedInt32Array, int64_t, int32_t)
INDEXED_SETGET_STRUCT_TYPED_NUMERIC(PackedInt64Array, int64_t, int64_t)
INDEXED_SETGET_STRUCT_TYPED_NUMERIC(PackedFloat32Array, double, float)
INDEXED_SETGET_STRUCT_TYPED_NUMERIC(PackedFloat64Array, double, double)
INDEXED_SETGET_STRUCT_TYPED(PackedVector2Array, Vector2)
INDEXED_SETGET_STRUCT_TYPED(PackedVector3Array, Vector3)
INDEXED_SETGET_STRUCT_TYPED(PackedStringArray, String)
INDEXED_SETGET_STRUCT_TYPED(PackedColorArray, Color)
INDEXED_SETGET_STRUCT_TYPED(PackedVector4Array, Vector4)

struct VariantIndexedSetterGetterInfo {
	void (*setter)(Variant *out_base_arg, int64_t in_index, const Variant *in_value, bool *out_valid, bool *out_oob) = nullptr;
	void (*getter)(const Variant *in_base, int64_t in_index, Variant *out_value_arg, bool *out_oob) = nullptr;

	Variant::ValidatedIndexedSetter validated_setter = nullptr;
	Variant::ValidatedIndexedGetter validated_getter = nullptr;

	Variant::PTRIndexedSetter ptr_setter = nullptr;
	Variant::PTRIndexedGetter ptr_getter = nullptr;

	uint64_t (*get_indexed_size)(const Variant *in_base) = nullptr;

	Variant::Type index_type = Variant::NIL;
	uint32_t index_usage = PROPERTY_USAGE_DEFAULT;

	bool valid = false;
};

static VariantIndexedSetterGetterInfo variant_indexed_setters_getters[Variant::VARIANT_MAX];

template <typename T>
static void register_indexed_member(Variant::Type in_type_arg) {
	VariantIndexedSetterGetterInfo &sgi = variant_indexed_setters_getters[in_type_arg];

	sgi.setter = T::set;
	sgi.validated_setter = T::validated_set;
	sgi.ptr_setter = T::ptr_set;

	sgi.getter = T::get;
	sgi.validated_getter = T::get;
	sgi.ptr_getter = T::ptr_get;

	sgi.index_type = T::get_index_type();
	sgi.index_usage = T::get_index_usage();
	sgi.get_indexed_size = T::get_indexed_size;

	sgi.valid = true;
}

void register_indexed_setters_getters() {
#define REGISTER_INDEXED_MEMBER(m_base_type) register_indexed_member<VariantIndexedSetGet_##m_base_type>(GetTypeInfo<m_base_type>::VARIANT_TYPE)

	REGISTER_INDEXED_MEMBER(String);
	REGISTER_INDEXED_MEMBER(Vector2);
	REGISTER_INDEXED_MEMBER(Vector2i);
	REGISTER_INDEXED_MEMBER(Vector3);
	REGISTER_INDEXED_MEMBER(Vector3i);
	REGISTER_INDEXED_MEMBER(Vector4);
	REGISTER_INDEXED_MEMBER(Vector4i);
	REGISTER_INDEXED_MEMBER(Quaternion);
	REGISTER_INDEXED_MEMBER(Color);
	REGISTER_INDEXED_MEMBER(Transform2D);
	REGISTER_INDEXED_MEMBER(Basis);
	REGISTER_INDEXED_MEMBER(Projection);

	REGISTER_INDEXED_MEMBER(PackedByteArray);
	REGISTER_INDEXED_MEMBER(PackedInt32Array);
	REGISTER_INDEXED_MEMBER(PackedInt64Array);
	REGISTER_INDEXED_MEMBER(PackedFloat32Array);
	REGISTER_INDEXED_MEMBER(PackedFloat64Array);
	REGISTER_INDEXED_MEMBER(PackedVector2Array);
	REGISTER_INDEXED_MEMBER(PackedVector3Array);
	REGISTER_INDEXED_MEMBER(PackedStringArray);
	REGISTER_INDEXED_MEMBER(PackedColorArray);
	REGISTER_INDEXED_MEMBER(PackedVector4Array);

	REGISTER_INDEXED_MEMBER(Array);
	REGISTER_INDEXED_MEMBER(Dictionary);
}

static void unregister_indexed_setters_getters() {
}

bool Variant::has_indexing(Variant::Type in_type_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX, false);
	return variant_indexed_setters_getters[in_type_arg].valid;
}

Variant::Type Variant::get_indexed_element_type(Variant::Type in_type_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX, Variant::VARIANT_MAX);
	return variant_indexed_setters_getters[in_type_arg].index_type;
}

uint32_t Variant::get_indexed_element_usage(Variant::Type in_type_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX, PROPERTY_USAGE_DEFAULT);
	return variant_indexed_setters_getters[in_type_arg].index_usage;
}

Variant::ValidatedIndexedSetter Variant::get_member_validated_indexed_setter(Variant::Type in_type_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX, nullptr);
	return variant_indexed_setters_getters[in_type_arg].validated_setter;
}
Variant::ValidatedIndexedGetter Variant::get_member_validated_indexed_getter(Variant::Type in_type_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX, nullptr);
	return variant_indexed_setters_getters[in_type_arg].validated_getter;
}

Variant::PTRIndexedSetter Variant::get_member_ptr_indexed_setter(Variant::Type in_type_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX, nullptr);
	return variant_indexed_setters_getters[in_type_arg].ptr_setter;
}
Variant::PTRIndexedGetter Variant::get_member_ptr_indexed_getter(Variant::Type in_type_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, Variant::VARIANT_MAX, nullptr);
	return variant_indexed_setters_getters[in_type_arg].ptr_getter;
}

void Variant::set_indexed(int64_t in_index, const Variant &in_value, bool &out_valid, bool &out_oob) {
	if (likely(variant_indexed_setters_getters[type].valid)) {
		variant_indexed_setters_getters[type].setter(this, in_index, &in_value, &out_valid, &out_oob);
	} else {
		out_valid = false;
		out_oob = false;
	}
}
Variant Variant::get_indexed(int64_t in_index, bool &out_valid, bool &out_oob) const {
	if (likely(variant_indexed_setters_getters[type].valid)) {
		Variant ret;
		variant_indexed_setters_getters[type].getter(this, in_index, &ret, &out_oob);
		out_valid = !out_oob;
		return ret;
	} else {
		out_valid = false;
		out_oob = false;
		return Variant();
	}
}

uint64_t Variant::get_indexed_size() const {
	if (likely(variant_indexed_setters_getters[type].valid && variant_indexed_setters_getters[type].get_indexed_size)) {
		return variant_indexed_setters_getters[type].get_indexed_size(this);
	} else {
		return 0;
	}
}

struct VariantKeyedSetGetDictionary {
	static void get(const Variant *in_base, const Variant *in_key, Variant *out_value_arg, bool *out_valid) {
		const Variant *ptr = VariantInternalAccessor<Dictionary>::get(in_base).getptr(*in_key);
		if (!ptr) {
			*out_valid = false;
			return;
		}
		*out_value_arg = *ptr;
		*out_valid = true;
	}
	static void ptr_get(const void *in_base, const void *in_key, void *out_value_arg) {
		/* avoid ptrconvert for performance*/
		const Dictionary &v = *reinterpret_cast<const Dictionary *>(in_base);
		const Variant *ptr = v.getptr(PtrToArg<Variant>::convert(in_key));
		NULL_TEST(ptr);
		PtrToArg<Variant>::encode(*ptr, out_value_arg);
	}
	static void set(Variant *out_base_arg, const Variant *in_key, const Variant *in_value, bool *out_valid) {
		*out_valid = VariantInternalAccessor<Dictionary>::get(out_base_arg).set(*in_key, *in_value);
	}
	static void ptr_set(void *out_base_arg, const void *in_key, const void *in_value) {
		Dictionary &v = *reinterpret_cast<Dictionary *>(out_base_arg);
		v.set(PtrToArg<Variant>::convert(in_key), PtrToArg<Variant>::convert(in_value));
	}

	static bool has(const Variant *in_base, const Variant *in_key, bool *out_valid) {
		*out_valid = true;
		return VariantInternalAccessor<Dictionary>::get(in_base).has(*in_key);
	}
	static uint32_t ptr_has(const void *in_base, const void *in_key) {
		/* avoid ptrconvert for performance*/
		const Dictionary &v = *reinterpret_cast<const Dictionary *>(in_base);
		return v.has(PtrToArg<Variant>::convert(in_key));
	}
};

struct VariantKeyedSetGetObject {
	static void get(const Variant *in_base, const Variant *in_key, Variant *out_value_arg, bool *out_valid) {
		Object *obj = in_base->get_validated_object();

		if (!obj) {
			*out_valid = false;
			*out_value_arg = Variant();
			return;
		}
		*out_value_arg = obj->getvar(*in_key, out_valid);
	}
	static void ptr_get(const void *in_base, const void *in_key, void *out_value_arg) {
		const Object *obj = PtrToArg<Object *>::convert(in_base);
		NULL_TEST(obj);
		Variant v = obj->getvar(PtrToArg<Variant>::convert(in_key));
		PtrToArg<Variant>::encode(v, out_value_arg);
	}
	static void set(Variant *out_base_arg, const Variant *in_key, const Variant *in_value, bool *out_valid) {
		Object *obj = out_base_arg->get_validated_object();

		if (!obj) {
			*out_valid = false;
			return;
		}
		obj->setvar(*in_key, *in_value, out_valid);
	}
	static void ptr_set(void *out_base_arg, const void *in_key, const void *in_value) {
		Object *obj = PtrToArg<Object *>::convert(out_base_arg);
		NULL_TEST(obj);
		obj->setvar(PtrToArg<Variant>::convert(in_key), PtrToArg<Variant>::convert(in_value));
	}

	static bool has(const Variant *in_base, const Variant *in_key, bool *out_valid) {
		Object *obj = in_base->get_validated_object();
		if (!obj) {
			*out_valid = false;
			return false;
		}
		*out_valid = true;
		bool exists;
		obj->getvar(*in_key, &exists);
		return exists;
	}
	static uint32_t ptr_has(const void *in_base, const void *in_key) {
		const Object *obj = PtrToArg<Object *>::convert(in_base);
		RETURN_VALUE_IF_NULL(obj, false);
		bool valid;
		obj->getvar(PtrToArg<Variant>::convert(in_key), &valid);
		return valid;
	}
};

struct VariantKeyedSetterGetterInfo {
	Variant::ValidatedKeyedSetter validated_setter = nullptr;
	Variant::ValidatedKeyedGetter validated_getter = nullptr;
	Variant::ValidatedKeyedChecker validated_checker = nullptr;

	Variant::PTRKeyedSetter ptr_setter = nullptr;
	Variant::PTRKeyedGetter ptr_getter = nullptr;
	Variant::PTRKeyedChecker ptr_checker = nullptr;

	bool valid = false;
};

static VariantKeyedSetterGetterInfo variant_keyed_setters_getters[Variant::VARIANT_MAX];

template <typename T>
static void register_keyed_member(Variant::Type in_type_arg) {
	VariantKeyedSetterGetterInfo &sgi = variant_keyed_setters_getters[in_type_arg];

	sgi.validated_setter = T::set;
	sgi.ptr_setter = T::ptr_set;

	sgi.validated_getter = T::get;
	sgi.ptr_getter = T::ptr_get;

	sgi.validated_checker = T::has;
	sgi.ptr_checker = T::ptr_has;

	sgi.valid = true;
}

static void register_keyed_setters_getters() {
	register_keyed_member<VariantKeyedSetGetDictionary>(Variant::DICTIONARY);
	register_keyed_member<VariantKeyedSetGetObject>(Variant::OBJECT);
}
bool Variant::is_keyed(Variant::Type in_type_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, VARIANT_MAX, false);
	return variant_keyed_setters_getters[in_type_arg].valid;
}

Variant::ValidatedKeyedSetter Variant::get_member_validated_keyed_setter(Variant::Type in_type_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, VARIANT_MAX, nullptr);
	return variant_keyed_setters_getters[in_type_arg].validated_setter;
}
Variant::ValidatedKeyedGetter Variant::get_member_validated_keyed_getter(Variant::Type in_type_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, VARIANT_MAX, nullptr);
	return variant_keyed_setters_getters[in_type_arg].validated_getter;
}
Variant::ValidatedKeyedChecker Variant::get_member_validated_keyed_checker(Variant::Type in_type_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, VARIANT_MAX, nullptr);
	return variant_keyed_setters_getters[in_type_arg].validated_checker;
}

Variant::PTRKeyedSetter Variant::get_member_ptr_keyed_setter(Variant::Type in_type_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, VARIANT_MAX, nullptr);
	return variant_keyed_setters_getters[in_type_arg].ptr_setter;
}
Variant::PTRKeyedGetter Variant::get_member_ptr_keyed_getter(Variant::Type in_type_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, VARIANT_MAX, nullptr);
	return variant_keyed_setters_getters[in_type_arg].ptr_getter;
}
Variant::PTRKeyedChecker Variant::get_member_ptr_keyed_checker(Variant::Type in_type_arg) {
	RETURN_VALUE_IF_BAD_INDEX(in_type_arg, VARIANT_MAX, nullptr);
	return variant_keyed_setters_getters[in_type_arg].ptr_checker;
}

void Variant::set_keyed(const Variant &in_key, const Variant &in_value, bool &out_valid) {
	if (likely(variant_keyed_setters_getters[type].valid)) {
		variant_keyed_setters_getters[type].validated_setter(this, &in_key, &in_value, &out_valid);
	} else {
		out_valid = false;
	}
}
Variant Variant::get_keyed(const Variant &in_key, bool &out_valid) const {
	if (likely(variant_keyed_setters_getters[type].valid)) {
		Variant ret;
		variant_keyed_setters_getters[type].validated_getter(this, &in_key, &ret, &out_valid);
		return ret;
	} else {
		out_valid = false;
		return Variant();
	}
}
bool Variant::has_key(const Variant &in_key, bool &out_valid) const {
	if (likely(variant_keyed_setters_getters[type].valid)) {
		return variant_keyed_setters_getters[type].validated_checker(this, &in_key, &out_valid);
	} else {
		out_valid = false;
		return false;
	}
}

void Variant::set(const Variant &in_index, const Variant &in_value, bool *out_valid, VariantSetError *out_err_code) {
	if (out_err_code) {
		*out_err_code = VariantSetError::SET_OK;
	}
	if (type == DICTIONARY || type == OBJECT) {
		bool valid;
		set_keyed(in_index, in_value, valid);
		if (out_valid) {
			*out_valid = valid;
			if (!valid && out_err_code) {
				*out_err_code = VariantSetError::SET_KEYED_ERR;
			}
		}
	} else {
		bool valid = false;
		if (in_index.get_type() == STRING_NAME) {
			set_named(VariantInternalAccessor<StringName>::get(&in_index), in_value, valid);
			if (!valid && out_err_code) {
				*out_err_code = VariantSetError::SET_NAMED_ERR;
			}
		} else if (in_index.get_type() == INT) {
			bool obb;
			set_indexed(VariantInternalAccessor<int64_t>::get(&in_index), in_value, valid, obb);
			if (obb) {
				valid = false;
				if (out_err_code) {
					*out_err_code = VariantSetError::SET_INDEXED_ERR;
				}
			}
		} else if (in_index.get_type() == STRING) { // less efficient version of named
			set_named(VariantInternalAccessor<String>::get(&in_index), in_value, valid);
			if (!valid && out_err_code) {
				*out_err_code = VariantSetError::SET_NAMED_ERR;
			}
		} else if (in_index.get_type() == FLOAT) { // less efficient version of indexed
			bool obb;
			set_indexed(VariantInternalAccessor<double>::get(&in_index), in_value, valid, obb);
			if (obb) {
				valid = false;
				if (out_err_code) {
					*out_err_code = VariantSetError::SET_INDEXED_ERR;
				}
			}
		}
		if (out_valid) {
			*out_valid = valid;
		}
	}
}

Variant Variant::get(const Variant &in_index, bool *out_valid, VariantGetError *out_err_code) const {
	if (out_err_code) {
		*out_err_code = VariantGetError::GET_OK;
	}
	Variant ret;
	if (type == DICTIONARY || type == OBJECT) {
		bool valid;
		ret = get_keyed(in_index, valid);
		if (out_valid) {
			*out_valid = valid;
			if (!valid && out_err_code) {
				*out_err_code = VariantGetError::GET_KEYED_ERR;
			}
		}
	} else {
		bool valid = false;
		if (in_index.get_type() == STRING_NAME) {
			ret = get_named(VariantInternalAccessor<StringName>::get(&in_index), valid);
			if (!valid && out_err_code) {
				*out_err_code = VariantGetError::GET_NAMED_ERR;
			}
		} else if (in_index.get_type() == INT) {
			bool obb;
			ret = get_indexed(VariantInternalAccessor<int64_t>::get(&in_index), valid, obb);
			if (obb) {
				valid = false;
				if (out_err_code) {
					*out_err_code = VariantGetError::GET_INDEXED_ERR;
				}
			}
		} else if (in_index.get_type() == STRING) { // less efficient version of named
			ret = get_named(VariantInternalAccessor<String>::get(&in_index), valid);
			if (!valid && out_err_code) {
				*out_err_code = VariantGetError::GET_NAMED_ERR;
			}
		} else if (in_index.get_type() == FLOAT) { // less efficient version of indexed
			bool obb;
			ret = get_indexed(VariantInternalAccessor<double>::get(&in_index), valid, obb);
			if (obb) {
				valid = false;
				if (out_err_code) {
					*out_err_code = VariantGetError::GET_INDEXED_ERR;
				}
			}
		}
		if (out_valid) {
			*out_valid = valid;
		}
	}

	return ret;
}

void Variant::get_property_list(List<PropertyInfo> *in_list_arg) const {
	if (type == DICTIONARY) {
		const Dictionary *dic = reinterpret_cast<const Dictionary *>(_data._mem);
		for (const KeyValue<Variant, Variant> &kv : *dic) {
			if (kv.key.is_string()) {
				in_list_arg->push_back(PropertyInfo(dic->get_valid(kv.key).get_type(), kv.key));
			}
		}
	} else if (type == OBJECT) {
		Object *obj = get_validated_object();
		RETURN_IF_NULL(obj);
		obj->get_property_list(in_list_arg);

	} else {
		List<StringName> members;
		get_member_list(type, &members);
		for (const StringName &E : members) {
			PropertyInfo pi;
			pi.name = E;
			pi.type = get_member_type(type, E);
			in_list_arg->push_back(pi);
		}
	}
}

bool Variant::iter_init(Variant &out_iter, bool &out_valid) const {
	out_valid = true;
	switch (type) {
		case INT: {
			out_iter = 0;
			return _data._int > 0;
		} break;
		case FLOAT: {
			out_iter = 0.0;
			return _data._float > 0.0;
		} break;
		case VECTOR2: {
			double from = reinterpret_cast<const Vector2 *>(_data._mem)->x;
			double to = reinterpret_cast<const Vector2 *>(_data._mem)->y;

			out_iter = from;

			return from < to;
		} break;
		case VECTOR2I: {
			int64_t from = reinterpret_cast<const Vector2i *>(_data._mem)->x;
			int64_t to = reinterpret_cast<const Vector2i *>(_data._mem)->y;

			out_iter = from;

			return from < to;
		} break;
		case VECTOR3: {
			double from = reinterpret_cast<const Vector3 *>(_data._mem)->x;
			double to = reinterpret_cast<const Vector3 *>(_data._mem)->y;
			double step = reinterpret_cast<const Vector3 *>(_data._mem)->z;

			out_iter = from;

			if (from == to) {
				return false;
			} else if (from < to) {
				return step > 0;
			}
			return step < 0;
		} break;
		case VECTOR3I: {
			int64_t from = reinterpret_cast<const Vector3i *>(_data._mem)->x;
			int64_t to = reinterpret_cast<const Vector3i *>(_data._mem)->y;
			int64_t step = reinterpret_cast<const Vector3i *>(_data._mem)->z;

			out_iter = from;

			if (from == to) {
				return false;
			} else if (from < to) {
				return step > 0;
			}
			return step < 0;
		} break;
		case OBJECT: {
			if (!_get_obj().obj) {
				out_valid = false;
				return false;
			}

#ifdef DEBUG_ENABLED

			if (EngineDebugger::is_active() && !_get_obj().id.is_ref_counted() && ObjectRegistry::get_instance(_get_obj().id) == nullptr) {
				out_valid = false;
				return false;
			}

#endif
			Callable::CallError ce;
			ce.error = Callable::CallError::CALL_OK;
			Array ref = { out_iter };
			Variant vref = ref;
			const Variant *refp[] = { &vref };
			Variant ret = _get_obj().obj->callp(CoreStringName(_iter_init), refp, 1, ce);

			if (ref.size() != 1 || ce.error != Callable::CallError::CALL_OK) {
				out_valid = false;
				return false;
			}

			out_iter = ref[0];
			return ret;
		} break;

		case STRING: {
			const String *str = reinterpret_cast<const String *>(_data._mem);
			if (str->is_empty()) {
				return false;
			}
			out_iter = 0;
			return true;
		} break;
		case DICTIONARY: {
			const Dictionary *dic = reinterpret_cast<const Dictionary *>(_data._mem);
			if (dic->is_empty()) {
				return false;
			}

			const Variant *next = dic->next(nullptr);
			out_iter = *next;
			return true;

		} break;
		case ARRAY: {
			const Array *arr = reinterpret_cast<const Array *>(_data._mem);
			if (arr->is_empty()) {
				return false;
			}
			out_iter = 0;
			return true;
		} break;
		case PACKED_BYTE_ARRAY: {
			const Vector<uint8_t> *arr = &PackedArrayRef<uint8_t>::get_array(_data.packed_array);
			if (arr->size() == 0) {
				return false;
			}
			out_iter = 0;
			return true;

		} break;
		case PACKED_INT32_ARRAY: {
			const Vector<int32_t> *arr = &PackedArrayRef<int32_t>::get_array(_data.packed_array);
			if (arr->size() == 0) {
				return false;
			}
			out_iter = 0;
			return true;

		} break;
		case PACKED_INT64_ARRAY: {
			const Vector<int64_t> *arr = &PackedArrayRef<int64_t>::get_array(_data.packed_array);
			if (arr->size() == 0) {
				return false;
			}
			out_iter = 0;
			return true;

		} break;
		case PACKED_FLOAT32_ARRAY: {
			const Vector<float> *arr = &PackedArrayRef<float>::get_array(_data.packed_array);
			if (arr->size() == 0) {
				return false;
			}
			out_iter = 0;
			return true;

		} break;
		case PACKED_FLOAT64_ARRAY: {
			const Vector<double> *arr = &PackedArrayRef<double>::get_array(_data.packed_array);
			if (arr->size() == 0) {
				return false;
			}
			out_iter = 0;
			return true;

		} break;
		case PACKED_STRING_ARRAY: {
			const Vector<String> *arr = &PackedArrayRef<String>::get_array(_data.packed_array);
			if (arr->size() == 0) {
				return false;
			}
			out_iter = 0;
			return true;
		} break;
		case PACKED_VECTOR2_ARRAY: {
			const Vector<Vector2> *arr = &PackedArrayRef<Vector2>::get_array(_data.packed_array);
			if (arr->size() == 0) {
				return false;
			}
			out_iter = 0;
			return true;
		} break;
		case PACKED_VECTOR3_ARRAY: {
			const Vector<Vector3> *arr = &PackedArrayRef<Vector3>::get_array(_data.packed_array);
			if (arr->size() == 0) {
				return false;
			}
			out_iter = 0;
			return true;
		} break;
		case PACKED_COLOR_ARRAY: {
			const Vector<Color> *arr = &PackedArrayRef<Color>::get_array(_data.packed_array);
			if (arr->size() == 0) {
				return false;
			}
			out_iter = 0;
			return true;

		} break;
		case PACKED_VECTOR4_ARRAY: {
			const Vector<Vector4> *arr = &PackedArrayRef<Vector4>::get_array(_data.packed_array);
			if (arr->size() == 0) {
				return false;
			}
			out_iter = 0;
			return true;
		} break;
		default: {
		}
	}

	out_valid = false;
	return false;
}

bool Variant::iter_next(Variant &out_iter, bool &out_valid) const {
	out_valid = true;
	switch (type) {
		case INT: {
			int64_t idx = out_iter;
			idx++;
			if (idx >= _data._int) {
				return false;
			}
			out_iter = idx;
			return true;
		} break;
		case FLOAT: {
			double idx = out_iter;
			idx++;
			if (idx >= _data._float) {
				return false;
			}
			out_iter = idx;
			return true;
		} break;
		case VECTOR2: {
			double to = reinterpret_cast<const Vector2 *>(_data._mem)->y;

			double idx = out_iter;
			idx++;

			if (idx >= to) {
				return false;
			}

			out_iter = idx;
			return true;
		} break;
		case VECTOR2I: {
			int64_t to = reinterpret_cast<const Vector2i *>(_data._mem)->y;

			int64_t idx = out_iter;
			idx++;

			if (idx >= to) {
				return false;
			}

			out_iter = idx;
			return true;
		} break;
		case VECTOR3: {
			double to = reinterpret_cast<const Vector3 *>(_data._mem)->y;
			double step = reinterpret_cast<const Vector3 *>(_data._mem)->z;

			double idx = out_iter;
			idx += step;

			if (step < 0 && idx <= to) {
				return false;
			}

			if (step > 0 && idx >= to) {
				return false;
			}

			out_iter = idx;
			return true;
		} break;
		case VECTOR3I: {
			int64_t to = reinterpret_cast<const Vector3i *>(_data._mem)->y;
			int64_t step = reinterpret_cast<const Vector3i *>(_data._mem)->z;

			int64_t idx = out_iter;
			idx += step;

			if (step < 0 && idx <= to) {
				return false;
			}

			if (step > 0 && idx >= to) {
				return false;
			}

			out_iter = idx;
			return true;
		} break;
		case OBJECT: {
			if (!_get_obj().obj) {
				out_valid = false;
				return false;
			}

#ifdef DEBUG_ENABLED

			if (EngineDebugger::is_active() && !_get_obj().id.is_ref_counted() && ObjectRegistry::get_instance(_get_obj().id) == nullptr) {
				out_valid = false;
				return false;
			}

#endif
			Callable::CallError ce;
			ce.error = Callable::CallError::CALL_OK;
			Array ref = { out_iter };
			Variant vref = ref;
			const Variant *refp[] = { &vref };
			Variant ret = _get_obj().obj->callp(CoreStringName(_iter_next), refp, 1, ce);

			if (ref.size() != 1 || ce.error != Callable::CallError::CALL_OK) {
				out_valid = false;
				return false;
			}

			out_iter = ref[0];

			return ret;
		} break;

		case STRING: {
			const String *str = reinterpret_cast<const String *>(_data._mem);
			int idx = out_iter;
			idx++;
			if (idx >= str->length()) {
				return false;
			}
			out_iter = idx;
			return true;
		} break;
		case DICTIONARY: {
			const Dictionary *dic = reinterpret_cast<const Dictionary *>(_data._mem);
			const Variant *next = dic->next(&out_iter);
			if (!next) {
				return false;
			}

			out_iter = *next;
			return true;

		} break;
		case ARRAY: {
			const Array *arr = reinterpret_cast<const Array *>(_data._mem);
			int idx = out_iter;
			idx++;
			if (idx >= arr->size()) {
				return false;
			}
			out_iter = idx;
			return true;
		} break;
		case PACKED_BYTE_ARRAY: {
			const Vector<uint8_t> *arr = &PackedArrayRef<uint8_t>::get_array(_data.packed_array);
			int idx = out_iter;
			idx++;
			if (idx >= arr->size()) {
				return false;
			}
			out_iter = idx;
			return true;

		} break;
		case PACKED_INT32_ARRAY: {
			const Vector<int32_t> *arr = &PackedArrayRef<int32_t>::get_array(_data.packed_array);
			int32_t idx = out_iter;
			idx++;
			if (idx >= arr->size()) {
				return false;
			}
			out_iter = idx;
			return true;

		} break;
		case PACKED_INT64_ARRAY: {
			const Vector<int64_t> *arr = &PackedArrayRef<int64_t>::get_array(_data.packed_array);
			int64_t idx = out_iter;
			idx++;
			if (idx >= arr->size()) {
				return false;
			}
			out_iter = idx;
			return true;

		} break;
		case PACKED_FLOAT32_ARRAY: {
			const Vector<float> *arr = &PackedArrayRef<float>::get_array(_data.packed_array);
			int idx = out_iter;
			idx++;
			if (idx >= arr->size()) {
				return false;
			}
			out_iter = idx;
			return true;

		} break;
		case PACKED_FLOAT64_ARRAY: {
			const Vector<double> *arr = &PackedArrayRef<double>::get_array(_data.packed_array);
			int idx = out_iter;
			idx++;
			if (idx >= arr->size()) {
				return false;
			}
			out_iter = idx;
			return true;

		} break;
		case PACKED_STRING_ARRAY: {
			const Vector<String> *arr = &PackedArrayRef<String>::get_array(_data.packed_array);
			int idx = out_iter;
			idx++;
			if (idx >= arr->size()) {
				return false;
			}
			out_iter = idx;
			return true;
		} break;
		case PACKED_VECTOR2_ARRAY: {
			const Vector<Vector2> *arr = &PackedArrayRef<Vector2>::get_array(_data.packed_array);
			int idx = out_iter;
			idx++;
			if (idx >= arr->size()) {
				return false;
			}
			out_iter = idx;
			return true;
		} break;
		case PACKED_VECTOR3_ARRAY: {
			const Vector<Vector3> *arr = &PackedArrayRef<Vector3>::get_array(_data.packed_array);
			int idx = out_iter;
			idx++;
			if (idx >= arr->size()) {
				return false;
			}
			out_iter = idx;
			return true;
		} break;
		case PACKED_COLOR_ARRAY: {
			const Vector<Color> *arr = &PackedArrayRef<Color>::get_array(_data.packed_array);
			int idx = out_iter;
			idx++;
			if (idx >= arr->size()) {
				return false;
			}
			out_iter = idx;
			return true;
		} break;
		case PACKED_VECTOR4_ARRAY: {
			const Vector<Vector4> *arr = &PackedArrayRef<Vector4>::get_array(_data.packed_array);
			int idx = out_iter;
			idx++;
			if (idx >= arr->size()) {
				return false;
			}
			out_iter = idx;
			return true;
		} break;
		default: {
		}
	}

	out_valid = false;
	return false;
}

Variant Variant::iter_get(const Variant &out_iter, bool &out_valid) const {
	out_valid = true;
	switch (type) {
		case INT: {
			return out_iter;
		} break;
		case FLOAT: {
			return out_iter;
		} break;
		case VECTOR2: {
			return out_iter;
		} break;
		case VECTOR2I: {
			return out_iter;
		} break;
		case VECTOR3: {
			return out_iter;
		} break;
		case VECTOR3I: {
			return out_iter;
		} break;
		case OBJECT: {
			if (!_get_obj().obj) {
				out_valid = false;
				return Variant();
			}
#ifdef DEBUG_ENABLED
			if (EngineDebugger::is_active() && !_get_obj().id.is_ref_counted() && ObjectRegistry::get_instance(_get_obj().id) == nullptr) {
				out_valid = false;
				return Variant();
			}

#endif
			Callable::CallError ce;
			ce.error = Callable::CallError::CALL_OK;
			const Variant *refp[] = { &out_iter };
			Variant ret = _get_obj().obj->callp(CoreStringName(_iter_get), refp, 1, ce);

			if (ce.error != Callable::CallError::CALL_OK) {
				out_valid = false;
				return Variant();
			}

			//out_iter=ref[0];

			return ret;
		} break;

		case STRING: {
			const String *str = reinterpret_cast<const String *>(_data._mem);
			return str->substr(out_iter, 1);
		} break;
		case DICTIONARY: {
			return out_iter; //iterator is the same as the key

		} break;
		case ARRAY: {
			const Array *arr = reinterpret_cast<const Array *>(_data._mem);
			int idx = out_iter;
#ifdef DEBUG_ENABLED
			if (idx < 0 || idx >= arr->size()) {
				PRINT_ERROR(vformat("iter_get: Index %d is out of bounds for Array of size %d.", idx, arr->size()));
				out_valid = false;
				return Variant();
			}
#endif
			return arr->get(idx);
		} break;
		case PACKED_BYTE_ARRAY: {
			const Vector<uint8_t> *arr = &PackedArrayRef<uint8_t>::get_array(_data.packed_array);
			int idx = out_iter;
#ifdef DEBUG_ENABLED
			if (idx < 0 || idx >= arr->size()) {
				PRINT_ERROR(vformat("iter_get: Index %d is out of bounds for PackedByteArray of size %d.", idx, arr->size()));
				out_valid = false;
				return Variant();
			}
#endif
			return arr->get(idx);
		} break;
		case PACKED_INT32_ARRAY: {
			const Vector<int32_t> *arr = &PackedArrayRef<int32_t>::get_array(_data.packed_array);
			int32_t idx = out_iter;
#ifdef DEBUG_ENABLED
			if (idx < 0 || idx >= arr->size()) {
				PRINT_ERROR(vformat("iter_get: Index %d is out of bounds for PackedInt32Array of size %d.", idx, arr->size()));
				out_valid = false;
				return Variant();
			}
#endif
			return arr->get(idx);
		} break;
		case PACKED_INT64_ARRAY: {
			const Vector<int64_t> *arr = &PackedArrayRef<int64_t>::get_array(_data.packed_array);
			int64_t idx = out_iter;
#ifdef DEBUG_ENABLED
			if (idx < 0 || idx >= arr->size()) {
				PRINT_ERROR(vformat("iter_get: Index %d is out of bounds for PackedInt64Array of size %d.", idx, arr->size()));
				out_valid = false;
				return Variant();
			}
#endif
			return arr->get(idx);
		} break;
		case PACKED_FLOAT32_ARRAY: {
			const Vector<float> *arr = &PackedArrayRef<float>::get_array(_data.packed_array);
			int idx = out_iter;
#ifdef DEBUG_ENABLED
			if (idx < 0 || idx >= arr->size()) {
				PRINT_ERROR(vformat("iter_get: Index %d is out of bounds for PackedFloat32Array of size %d.", idx, arr->size()));
				out_valid = false;
				return Variant();
			}
#endif
			return arr->get(idx);
		} break;
		case PACKED_FLOAT64_ARRAY: {
			const Vector<double> *arr = &PackedArrayRef<double>::get_array(_data.packed_array);
			int idx = out_iter;
#ifdef DEBUG_ENABLED
			if (idx < 0 || idx >= arr->size()) {
				PRINT_ERROR(vformat("iter_get: Index %d is out of bounds for PackedFloat64Array of size %d.", idx, arr->size()));
				out_valid = false;
				return Variant();
			}
#endif
			return arr->get(idx);
		} break;
		case PACKED_STRING_ARRAY: {
			const Vector<String> *arr = &PackedArrayRef<String>::get_array(_data.packed_array);
			int idx = out_iter;
#ifdef DEBUG_ENABLED
			if (idx < 0 || idx >= arr->size()) {
				PRINT_ERROR(vformat("iter_get: Index %d is out of bounds for PackedStringArray of size %d.", idx, arr->size()));
				out_valid = false;
				return Variant();
			}
#endif
			return arr->get(idx);
		} break;
		case PACKED_VECTOR2_ARRAY: {
			const Vector<Vector2> *arr = &PackedArrayRef<Vector2>::get_array(_data.packed_array);
			int idx = out_iter;
#ifdef DEBUG_ENABLED
			if (idx < 0 || idx >= arr->size()) {
				PRINT_ERROR(vformat("iter_get: Index %d is out of bounds for PackedVector2Array of size %d.", idx, arr->size()));
				out_valid = false;
				return Variant();
			}
#endif
			return arr->get(idx);
		} break;
		case PACKED_VECTOR3_ARRAY: {
			const Vector<Vector3> *arr = &PackedArrayRef<Vector3>::get_array(_data.packed_array);
			int idx = out_iter;
#ifdef DEBUG_ENABLED
			if (idx < 0 || idx >= arr->size()) {
				PRINT_ERROR(vformat("iter_get: Index %d is out of bounds for PackedVector3Array of size %d.", idx, arr->size()));
				out_valid = false;
				return Variant();
			}
#endif
			return arr->get(idx);
		} break;
		case PACKED_COLOR_ARRAY: {
			const Vector<Color> *arr = &PackedArrayRef<Color>::get_array(_data.packed_array);
			int idx = out_iter;
#ifdef DEBUG_ENABLED
			if (idx < 0 || idx >= arr->size()) {
				PRINT_ERROR(vformat("iter_get: Index %d is out of bounds for PackedColorArray of size %d.", idx, arr->size()));
				out_valid = false;
				return Variant();
			}
#endif
			return arr->get(idx);
		} break;
		case PACKED_VECTOR4_ARRAY: {
			const Vector<Vector4> *arr = &PackedArrayRef<Vector4>::get_array(_data.packed_array);
			int idx = out_iter;
#ifdef DEBUG_ENABLED
			if (idx < 0 || idx >= arr->size()) {
				PRINT_ERROR(vformat("iter_get: Index %d is out of bounds for PackedVector4Array of size %d.", idx, arr->size()));
				out_valid = false;
				return Variant();
			}
#endif
			return arr->get(idx);
		} break;
		default: {
		}
	}

	out_valid = false;
	return Variant();
}

Variant Variant::duplicate(bool in_deep) const {
	return recursive_duplicate(in_deep, RESOURCE_DEEP_DUPLICATE_NONE, 0);
}

Variant Variant::duplicate_deep(ResourceDeepDuplicateMode in_deep_subresources_mode) const {
	RETURN_VALUE_IF_BAD_INDEX(in_deep_subresources_mode, RESOURCE_DEEP_DUPLICATE_MAX, Variant());
	return recursive_duplicate(true, in_deep_subresources_mode, 0);
}

Variant Variant::recursive_duplicate(bool in_deep, ResourceDeepDuplicateMode in_deep_subresources_mode, int in_recursion_count) const {
	switch (type) {
		case OBJECT: {
			// If the root target of duplicate() is a Resource, we can't early-reject because that
			// resource itself must be duplicated, much as if Resource::duplicate() had been called.
			if (in_deep_subresources_mode == RESOURCE_DEEP_DUPLICATE_NONE && in_recursion_count > 0) {
				return *this;
			}
			Resource *res = Object::cast_to<Resource>(_get_obj().obj);
			if (res) {
				return res->_duplicate_from_variant(in_deep, in_deep_subresources_mode, in_recursion_count);
			} else {
				return *this;
			}
		} break;
		case DICTIONARY:
			return operator Dictionary().recursive_duplicate(in_deep, in_deep_subresources_mode, in_recursion_count);
		case ARRAY:
			return operator Array().recursive_duplicate(in_deep, in_deep_subresources_mode, in_recursion_count);
		case PACKED_BYTE_ARRAY:
			return operator Vector<uint8_t>().duplicate();
		case PACKED_INT32_ARRAY:
			return operator Vector<int32_t>().duplicate();
		case PACKED_INT64_ARRAY:
			return operator Vector<int64_t>().duplicate();
		case PACKED_FLOAT32_ARRAY:
			return operator Vector<float>().duplicate();
		case PACKED_FLOAT64_ARRAY:
			return operator Vector<double>().duplicate();
		case PACKED_STRING_ARRAY:
			return operator Vector<String>().duplicate();
		case PACKED_VECTOR2_ARRAY:
			return operator Vector<Vector2>().duplicate();
		case PACKED_VECTOR3_ARRAY:
			return operator Vector<Vector3>().duplicate();
		case PACKED_COLOR_ARRAY:
			return operator Vector<Color>().duplicate();
		case PACKED_VECTOR4_ARRAY:
			return operator Vector<Vector4>().duplicate();
		default:
			return *this;
	}
}

void Variant::_register_variant_setters_getters() {
	register_named_setters_getters();
	register_indexed_setters_getters();
	register_keyed_setters_getters();
}
void Variant::_unregister_variant_setters_getters() {
	unregister_named_setters_getters();
	unregister_indexed_setters_getters();
}
