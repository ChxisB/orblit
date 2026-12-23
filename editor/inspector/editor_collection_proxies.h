/**************************************************************************/
/*  editor_collection_proxies.h                                           */

#pragma once

#include "core/object/ref_counted.h"
#include "core/variant/dictionary.h"

// The element editors of a collection property need an object to edit. These two stand in for the
// array or dictionary, and give each element a property of its own.

// Elements are "indices/<n>".
class EditorPropertyArrayObject : public RefCounted {
	ORBLIT_CLASS(EditorPropertyArrayObject, RefCounted);

	Variant array;

protected:
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	bool _set(const StringName &in_name_arg, const Variant &in_value);

public:
	enum {
		NOT_CHANGING_TYPE = -1,
	};

	void set_array(const Variant &in_array) { array = in_array; }
	[[nodiscard]] Variant get_array() const { return array; }
};

// Values are "indices/<n>" and keys "keys/<n>". The pair being composed has two properties of its own.
class EditorPropertyDictionaryObject : public RefCounted {
	ORBLIT_CLASS(EditorPropertyDictionaryObject, RefCounted);

	Dictionary dict;
	Variant new_item_key;
	Variant new_item_value;

protected:
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	bool _set(const StringName &in_name_arg, const Variant &in_value);

public:
	// Negative indices name the pair being composed.
	enum {
		NOT_CHANGING_TYPE = -3,
		NEW_KEY_INDEX,
		NEW_VALUE_INDEX,
	};

	void set_dict(const Dictionary &in_dict_arg) { dict = in_dict_arg; }
	[[nodiscard]] Dictionary get_dict() const { return dict; }

	void set_new_item_key(const Variant &in_new_item) { new_item_key = in_new_item; }
	void set_new_item_value(const Variant &in_new_item) { new_item_value = in_new_item; }
	[[nodiscard]] Variant get_new_item_key() const { return new_item_key; }
	[[nodiscard]] Variant get_new_item_value() const { return new_item_value; }

	bool get_by_property_name(const String &in_name_arg, Variant &out_ret) const;
	[[nodiscard]] String get_property_name_for_index(int in_index) const;
	[[nodiscard]] String get_key_name_for_index(int in_index) const;
	[[nodiscard]] String get_label_for_index(int in_index) const;
};
