/**************************************************************************/
/*  dictionary.h                                                          */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/local_vector.h"
#include "core/containers/pair.h"
#include "core/variant/variant_deep_duplicate.h"

class Array;
class StringName;
class Variant;
struct ContainerType;
struct ContainerTypeValidate;
struct DictionaryPrivate;
struct StringLikeVariantComparator;

/**
 * Key-value Variant container (aka hash table or dictionary) using robin-hood hashing.
 *
 * Uses `HashMap` internally, thus remembers insertion order and is pointer-stable.
 */
class _WARN_UNUSED_ Dictionary {
	mutable DictionaryPrivate *_p;

	void _ref(const Dictionary &in_from) const;
	void _unref() const;

public:
	using ConstIterator = HashMap<Variant, Variant, HashMapHasherDefault, StringLikeVariantComparator>::ConstIterator;

	ConstIterator begin() const;
	ConstIterator end() const;

	LocalVector<Variant> get_key_list() const;
	Variant get_key_at_index(int in_index) const;
	Variant get_value_at_index(int in_index) const;

	Variant &operator[](const Variant &in_key);
	const Variant &operator[](const Variant &in_key) const;

	const Variant *getptr(const Variant &in_key) const;
	Variant *getptr(const Variant &in_key);

	Variant get_valid(const Variant &in_key) const;
	Variant get(const Variant &in_key, const Variant &in_default) const;
	Variant get_or_add(const Variant &in_key, const Variant &in_default);
	bool set(const Variant &in_key, const Variant &in_value);

	int size() const;
	bool is_empty() const;
	void reserve(int in_new_capacity);
	void clear();
	void sort();
	void merge(const Dictionary &in_dictionary, bool in_overwrite = false);
	Dictionary merged(const Dictionary &in_dictionary, bool in_overwrite = false) const;

	bool has(const Variant &in_key) const;
	bool has_all(const Array &in_keys) const;
	Variant find_key(const Variant &in_value) const;

	bool erase(const Variant &in_key);

	bool operator==(const Dictionary &in_dictionary) const;
	bool operator!=(const Dictionary &in_dictionary) const;
	bool recursive_equal(const Dictionary &in_dictionary, int in_recursion_count) const;

	uint32_t hash() const;
	uint32_t recursive_hash(int in_recursion_count) const;
	void operator=(const Dictionary &in_dictionary);

	void assign(const Dictionary &in_dictionary);
	const Variant *next(const Variant *in_key = nullptr) const;

	Array keys() const;
	Array values() const;

	Dictionary duplicate(bool in_deep = false) const;
	Dictionary duplicate_deep(ResourceDeepDuplicateMode in_deep_subresources_mode = RESOURCE_DEEP_DUPLICATE_INTERNAL) const;
	Dictionary recursive_duplicate(bool in_deep, ResourceDeepDuplicateMode in_deep_subresources_mode, int in_recursion_count) const;

	void set_typed(const ContainerType &in_key_type, const ContainerType &in_value_type);
	void set_typed(uint32_t in_key_type, const StringName &in_key_class_name, const Variant &in_key_script, uint32_t in_value_type, const StringName &in_value_class_name, const Variant &in_value_script);

	bool is_typed() const;
	bool is_typed_key() const;
	bool is_typed_value() const;
	bool is_same_instance(const Dictionary &in_other) const;
	bool is_same_typed(const Dictionary &in_other) const;
	bool is_same_typed_key(const Dictionary &in_other) const;
	bool is_same_typed_value(const Dictionary &in_other) const;

	const ContainerType &get_key_type() const _LIFETIME_BOUND_;
	const ContainerType &get_value_type() const _LIFETIME_BOUND_;
	uint32_t get_typed_key_builtin() const;
	uint32_t get_typed_value_builtin() const;
	StringName get_typed_key_class_name() const;
	StringName get_typed_value_class_name() const;
	Variant get_typed_key_script() const;
	Variant get_typed_value_script() const;
	const ContainerTypeValidate &get_key_validator() const;
	const ContainerTypeValidate &get_value_validator() const;

	void make_read_only();
	bool is_read_only() const;

	const void *id() const;

	Dictionary(const Dictionary &in_base, const ContainerType &in_key_type, const ContainerType &in_value_type);
	Dictionary(const Dictionary &in_base, uint32_t in_key_type, const StringName &in_key_class_name, const Variant &in_key_script, uint32_t in_value_type, const StringName &in_value_class_name, const Variant &in_value_script);
	Dictionary(const Dictionary &in_from);
	Dictionary(std::initializer_list<KeyValue<Variant, Variant>> in_init);
	Dictionary();
	~Dictionary();
};
