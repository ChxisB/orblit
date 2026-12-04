/**************************************************************************/
/*  array.h                                                               */

#pragma once

#include "core/containers/span.h"
#include "core/typedefs.h"
#include "core/variant/variant_deep_duplicate.h"

#include <climits>
#include <initializer_list>

class Callable;
class StringName;
class Variant;

struct ArrayPrivate;
struct ContainerType;

/**
 * Array-like Variant container with ref semantics on top of copy-on-write semantics.
 */
class _WARN_UNUSED_ Array {
	mutable ArrayPrivate *_p;
	void _ref(const Array &in_from) const;
	void _unref() const;

public:
	struct ConstIterator {
		_FORCE_INLINE_ const Variant &operator*() const { return *element_ptr; }
		_FORCE_INLINE_ const Variant *operator->() const { return element_ptr; }

		_FORCE_INLINE_ ConstIterator &operator++();
		_FORCE_INLINE_ ConstIterator &operator--();

		_FORCE_INLINE_ bool operator==(const ConstIterator &in_other) const { return element_ptr == in_other.element_ptr; }
		_FORCE_INLINE_ bool operator!=(const ConstIterator &in_other) const { return element_ptr != in_other.element_ptr; }

		ConstIterator() = default;

		_FORCE_INLINE_ ConstIterator(const Variant *in_element_ptr) :
				element_ptr(in_element_ptr) {}

	private:
		const Variant *element_ptr = nullptr;
	};
	static_assert(std::is_trivially_copyable_v<ConstIterator>, "ConstIterator must be trivially copyable");

	struct Iterator {
		_FORCE_INLINE_ Variant &operator*() const;
		_FORCE_INLINE_ Variant *operator->() const;

		_FORCE_INLINE_ Iterator &operator++();
		_FORCE_INLINE_ Iterator &operator--();

		_FORCE_INLINE_ bool operator==(const Iterator &in_other) const { return element_ptr == in_other.element_ptr; }
		_FORCE_INLINE_ bool operator!=(const Iterator &in_other) const { return element_ptr != in_other.element_ptr; }

		_FORCE_INLINE_ operator ConstIterator() const { return ConstIterator(element_ptr); }

		Iterator() = default;

		_FORCE_INLINE_ Iterator(Variant *in_element_ptr, Variant *in_read_only = nullptr) :
				element_ptr(in_element_ptr), read_only(in_read_only) {}

	private:
		Variant *element_ptr = nullptr;
		Variant *read_only = nullptr;
	};
	static_assert(std::is_trivially_copyable_v<Iterator>, "Iterator must be trivially copyable");

	Iterator begin();
	Iterator end();

	ConstIterator begin() const;
	ConstIterator end() const;

	Variant &operator[](int in_idx_arg);
	const Variant &operator[](int in_idx_arg) const;

	void set(int in_idx_arg, const Variant &in_value);
	const Variant &get(int in_idx_arg) const;

	int size() const;
	bool is_empty() const;
	void clear();

	bool operator==(const Array &in_array) const;
	bool operator!=(const Array &in_array) const;
	bool recursive_equal(const Array &in_array, int in_recursion_count) const;

	uint32_t hash() const;
	uint32_t recursive_hash(int in_recursion_count) const;
	void operator=(const Array &in_array);

	void assign(const Array &in_array);
	void push_back(const Variant &in_value);
	_FORCE_INLINE_ void append(const Variant &in_value) { push_back(in_value); } //for python compatibility
	void append_array(const Array &in_array);
	Error resize(int in_new_size);
	Error reserve(int in_new_size);

	Error insert(int in_pos_arg, const Variant &in_value);
	void remove_at(int in_pos_arg);
	void fill(const Variant &in_value);

	Variant front() const;
	Variant back() const;
	Variant pick_random() const;

	void sort();
	void sort_custom(const Callable &in_callable);
	void shuffle();
	int bsearch(const Variant &in_value, bool in_before = true) const;
	int bsearch_custom(const Variant &in_value, const Callable &in_callable, bool in_before = true) const;
	void reverse();

	int find(const Variant &in_value, int in_from = 0) const;
	int find_custom(const Callable &in_callable, int in_from = 0) const;
	int rfind(const Variant &in_value, int in_from = -1) const;
	int rfind_custom(const Callable &in_callable, int in_from = -1) const;
	int count(const Variant &in_value) const;
	bool has(const Variant &in_value) const;

	void erase(const Variant &in_value);

	void push_front(const Variant &in_value);
	Variant pop_back();
	Variant pop_front();
	Variant pop_at(int in_pos_arg);

	Array duplicate(bool in_deep = false) const;
	Array duplicate_deep(ResourceDeepDuplicateMode in_deep_subresources_mode = RESOURCE_DEEP_DUPLICATE_INTERNAL) const;
	Array recursive_duplicate(bool in_deep, ResourceDeepDuplicateMode in_deep_subresources_mode, int in_recursion_count) const;

	Array slice(int in_begin, int in_end_arg = INT_MAX, int in_step_arg = 1, bool in_deep = false) const;
	Array filter(const Callable &in_callable) const;
	Array map(const Callable &in_callable) const;
	Variant reduce(const Callable &in_callable, const Variant &in_accum) const;
	bool any(const Callable &in_callable) const;
	bool all(const Callable &in_callable) const;

	bool operator<(const Array &in_array) const;
	bool operator<=(const Array &in_array) const;
	bool operator>(const Array &in_array) const;
	bool operator>=(const Array &in_array) const;

	Variant min() const;
	Variant max() const;

	const void *id() const;

	void set_typed(const ContainerType &in_element_type);
	void set_typed(uint32_t in_type_arg, const StringName &in_class_name, const Variant &in_script);

	bool is_typed() const;
	bool is_same_typed(const Array &in_other) const;
	bool is_same_instance(const Array &in_other) const;

	const ContainerType &get_element_type() const _LIFETIME_BOUND_;
	uint32_t get_typed_builtin() const;
	StringName get_typed_class_name() const;
	Variant get_typed_script() const;

	void make_read_only();
	bool is_read_only() const;
	static Array create_read_only();

	Span<Variant> span() const _LIFETIME_BOUND_;
	operator Span<Variant>() const _LIFETIME_BOUND_ {
		return this->span();
	}

	Array(const Array &in_base, const ContainerType &in_element_type);
	Array(const Array &in_base, uint32_t in_type_arg, const StringName &in_class_name, const Variant &in_script);
	Array(const Array &in_from);
	Array(std::initializer_list<Variant> in_init);
	Array();
	~Array();
};
