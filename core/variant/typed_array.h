/**************************************************************************/
/*  typed_array.h                                                         */

#pragma once

#include "core/variant/type_info.h"

template <typename T>
class _WARN_UNUSED_ TypedArray : public Array {
public:
	_FORCE_INLINE_ void operator=(const Array &in_array) {
		RETURN_IF_MSG(!is_same_typed(in_array), "Cannot assign an array with a different element type.");
		Array::operator=(in_array);
	}

	_FORCE_INLINE_ TypedArray(const Array &in_array) {
		set_typed(OrblitTypeInfo::Internal::get_variant_type<T>(), OrblitTypeInfo::Internal::get_object_class_name_or_empty<T>(), Variant());
		if (is_same_typed(in_array)) {
			Array::operator=(in_array);
		} else {
			assign(in_array);
		}
	}

	_FORCE_INLINE_ TypedArray(std::initializer_list<Variant> in_init) :
			TypedArray(Array(in_init)) {}

	_FORCE_INLINE_ TypedArray() {
		set_typed(OrblitTypeInfo::Internal::get_variant_type<T>(), OrblitTypeInfo::Internal::get_object_class_name_or_empty<T>(), Variant());
	}
};
