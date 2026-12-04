/**************************************************************************/
/*  variant_caster.h                                                      */

#pragma once

#include "core/object/object.h"
#include "core/variant/type_info.h"

enum class HatDir;
enum class HatMask;
enum class JoyAxis;
enum class JoyButton;

enum class MIDIMessage;
enum class MouseButton;
enum class MouseButtonMask;

enum class Key;
enum class KeyModifierMask;
enum class KeyLocation;

// Variant cannot define an implicit cast operator for every Object subclass, so the
// casting is done here, to allow binding methods with parameters more specific than Object *

// The Variant of a freed object keeps a stale pointer. Debug builds look the object up by its id,
// so a freed object reads as null and is never dereferenced.
_FORCE_INLINE_ Object *variant_object_pointer(const Variant &in_variant) {
#ifdef DEBUG_ENABLED
	return in_variant.get_validated_object();
#else
	return in_variant;
#endif
}

template <typename T>
struct VariantCaster {
	static _FORCE_INLINE_ T cast(const Variant &in_variant) {
		using TStripped = std::remove_pointer_t<T>;
		if constexpr (std::is_base_of_v<Object, TStripped>) {
			return Object::cast_to<TStripped>(variant_object_pointer(in_variant));
		} else {
			return in_variant.to<T>();
		}
	}
};

template <typename T>
struct VariantCaster<T &> {
	static _FORCE_INLINE_ T cast(const Variant &in_variant) {
		using TStripped = std::remove_pointer_t<T>;
		if constexpr (std::is_base_of_v<Object, TStripped>) {
			return Object::cast_to<TStripped>(variant_object_pointer(in_variant));
		} else {
			return in_variant.to<T>();
		}
	}
};

template <typename T>
struct VariantCaster<const T &> {
	static _FORCE_INLINE_ T cast(const Variant &in_variant) {
		using TStripped = std::remove_pointer_t<T>;
		if constexpr (std::is_base_of_v<Object, TStripped>) {
			return Object::cast_to<TStripped>(variant_object_pointer(in_variant));
		} else {
			return in_variant.to<T>();
		}
	}
};

// Object enum casts must go here
DECLARE_VARIANT_BITFIELD(Object::ConnectFlags);

DECLARE_VARIANT_ENUM(Vector2::Axis);
DECLARE_VARIANT_ENUM(Vector2i::Axis);
DECLARE_VARIANT_ENUM(Vector3::Axis);
DECLARE_VARIANT_ENUM(Vector3i::Axis);
DECLARE_VARIANT_ENUM(Vector4::Axis);
DECLARE_VARIANT_ENUM(Vector4i::Axis);
DECLARE_VARIANT_ENUM(EulerOrder);
DECLARE_VARIANT_ENUM(Projection::Planes);

DECLARE_VARIANT_ENUM(Error);
DECLARE_VARIANT_ENUM(Side);
DECLARE_VARIANT_ENUM(ClockDirection);
DECLARE_VARIANT_ENUM(Corner);
DECLARE_VARIANT_ENUM(HatDir);
DECLARE_VARIANT_BITFIELD(HatMask);
DECLARE_VARIANT_ENUM(JoyAxis);
DECLARE_VARIANT_ENUM(JoyButton);

DECLARE_VARIANT_ENUM(MIDIMessage);
DECLARE_VARIANT_ENUM(MouseButton);
DECLARE_VARIANT_BITFIELD(MouseButtonMask);
DECLARE_VARIANT_ENUM(Orientation);
DECLARE_VARIANT_ENUM(HorizontalAlignment);
DECLARE_VARIANT_ENUM(VerticalAlignment);
DECLARE_VARIANT_ENUM(InlineAlignment);
DECLARE_VARIANT_ENUM(PropertyHint);
DECLARE_VARIANT_BITFIELD(PropertyUsageFlags);
DECLARE_VARIANT_ENUM(Variant::Type);
DECLARE_VARIANT_ENUM(Variant::Operator);

// Key

DECLARE_VARIANT_ENUM(Key);
DECLARE_VARIANT_BITFIELD(KeyModifierMask);
DECLARE_VARIANT_ENUM(KeyLocation);

template <>
struct VariantCaster<char32_t> {
	static _FORCE_INLINE_ char32_t cast(const Variant &in_variant) {
		return (char32_t)in_variant.operator int();
	}
};

template <typename T>
struct VariantObjectClassChecker {
	static _FORCE_INLINE_ bool check(const Variant &in_variant) {
		using TStripped = std::remove_pointer_t<T>;
		if constexpr (std::is_base_of_v<Object, TStripped>) {
			bool previously_freed = false;
			Object *obj = in_variant.get_validated_object_with_check(previously_freed);
			return !previously_freed && (Object::cast_to<TStripped>(obj) || !obj);
		} else {
			return true;
		}
	}
};

template <typename T>
class Ref;

template <typename T>
struct VariantObjectClassChecker<const Ref<T> &> {
	static _FORCE_INLINE_ bool check(const Variant &in_variant) {
		Object *obj = in_variant;
		const Ref<T> node = in_variant;
		return node.ptr() || !obj;
	}
};

#ifdef DEBUG_ENABLED

template <typename T>
struct VariantCasterAndValidate {
	static _FORCE_INLINE_ T cast(const Variant **in_args, uint32_t in_arg_idx, Callable::CallError &out_error_arg) {
		Variant::Type argtype = GetTypeInfo<T>::VARIANT_TYPE;
		if (!Variant::can_convert_strict(in_args[in_arg_idx]->get_type(), argtype) ||
				!VariantObjectClassChecker<T>::check(*in_args[in_arg_idx])) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = in_arg_idx;
			out_error_arg.expected = argtype;
		}

		return VariantCaster<T>::cast(*in_args[in_arg_idx]);
	}
};

template <typename T>
struct VariantCasterAndValidate<T &> {
	static _FORCE_INLINE_ T cast(const Variant **in_args, uint32_t in_arg_idx, Callable::CallError &out_error_arg) {
		Variant::Type argtype = GetTypeInfo<T>::VARIANT_TYPE;
		if (!Variant::can_convert_strict(in_args[in_arg_idx]->get_type(), argtype) ||
				!VariantObjectClassChecker<T>::check(*in_args[in_arg_idx])) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = in_arg_idx;
			out_error_arg.expected = argtype;
		}

		return VariantCaster<T>::cast(*in_args[in_arg_idx]);
	}
};

template <typename T>
struct VariantCasterAndValidate<const T &> {
	static _FORCE_INLINE_ T cast(const Variant **in_args, uint32_t in_arg_idx, Callable::CallError &out_error_arg) {
		Variant::Type argtype = GetTypeInfo<T>::VARIANT_TYPE;
		if (!Variant::can_convert_strict(in_args[in_arg_idx]->get_type(), argtype) ||
				!VariantObjectClassChecker<T>::check(*in_args[in_arg_idx])) {
			out_error_arg.error = Callable::CallError::CALL_ERROR_INVALID_ARGUMENT;
			out_error_arg.argument = in_arg_idx;
			out_error_arg.expected = argtype;
		}

		return VariantCaster<T>::cast(*in_args[in_arg_idx]);
	}
};

#endif // DEBUG_ENABLED
