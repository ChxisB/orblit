/**************************************************************************/
/*  typed_dictionary.h                                                    */

#pragma once

#include "core/variant/type_info.h"

template <typename K, typename V>
class _WARN_UNUSED_ TypedDictionary : public Dictionary {
public:
	_FORCE_INLINE_ void operator=(const Dictionary &in_dictionary) {
		RETURN_IF_MSG(!is_same_typed(in_dictionary), "Cannot assign a dictionary with different element types.");
		Dictionary::operator=(in_dictionary);
	}

	_FORCE_INLINE_ TypedDictionary(const Dictionary &in_dictionary) {
		set_typed(OrblitTypeInfo::Internal::get_variant_type<K>(), OrblitTypeInfo::Internal::get_object_class_name_or_empty<K>(), Variant(),
				OrblitTypeInfo::Internal::get_variant_type<V>(), OrblitTypeInfo::Internal::get_object_class_name_or_empty<V>(), Variant());
		if (is_same_typed(in_dictionary)) {
			Dictionary::operator=(in_dictionary);
		} else {
			assign(in_dictionary);
		}
	}

	_FORCE_INLINE_ TypedDictionary(std::initializer_list<KeyValue<Variant, Variant>> in_init) :
			TypedDictionary(Dictionary(in_init)) {}

	_FORCE_INLINE_ TypedDictionary() {
		set_typed(OrblitTypeInfo::Internal::get_variant_type<K>(), OrblitTypeInfo::Internal::get_object_class_name_or_empty<K>(), Variant(),
				OrblitTypeInfo::Internal::get_variant_type<V>(), OrblitTypeInfo::Internal::get_object_class_name_or_empty<V>(), Variant());
	}
};
