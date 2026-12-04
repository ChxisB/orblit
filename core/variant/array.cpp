/**************************************************************************/
/*  array.cpp                                                             */

#include "array.h"

STATIC_ASSERT_INCOMPLETE_TYPE(class, Dictionary);
STATIC_ASSERT_INCOMPLETE_TYPE(class, Object);
STATIC_ASSERT_INCOMPLETE_TYPE(class, String);

#include "core/containers/hashfuncs.h"
#include "core/containers/vector.h"
#include "core/math/math_funcs.h"
#include "core/object/script_language.h"
#include "core/variant/callable.h"
#include "core/variant/container_type_validate.h"
#include "core/variant/dictionary.h"

struct ArrayPrivate {
	SafeRefCount refcount;
	Vector<Variant> array;
	Variant *read_only = nullptr; // If enabled, a pointer is used to a temporary value that is used to return read-only values.
	ContainerTypeValidate typed;

	ArrayPrivate() {}
	ArrayPrivate(std::initializer_list<Variant> in_init) :
			array(in_init) {}
};

void Array::_ref(const Array &in_from) const {
	ArrayPrivate *_fp = in_from._p;

	RETURN_IF_NULL(_fp); // Should NOT happen.

	if (_fp == _p) {
		return; // whatever it is, nothing to do here move along
	}

	bool success = _fp->refcount.ref();

	RETURN_IF(!success); // should really not happen either

	_unref();

	_p = _fp;
}

void Array::_unref() const {
	if (!_p) {
		return;
	}

	if (_p->refcount.unref()) {
		heap_delete(_p->read_only);
		heap_delete(_p);
	}
	_p = nullptr;
}

Array::Iterator Array::begin() {
	return Iterator(_p->array.ptrw(), _p->read_only);
}

Array::Iterator Array::end() {
	return Iterator(_p->array.ptrw() + _p->array.size(), _p->read_only);
}

Array::ConstIterator Array::begin() const {
	return ConstIterator(_p->array.ptr());
}

Array::ConstIterator Array::end() const {
	return ConstIterator(_p->array.ptr() + _p->array.size());
}

Variant &Array::operator[](int in_idx_arg) {
	if (unlikely(_p->read_only)) {
		*_p->read_only = _p->array[in_idx_arg];
		return *_p->read_only;
	}
	return _p->array.write[in_idx_arg];
}

const Variant &Array::operator[](int in_idx_arg) const {
	return _p->array[in_idx_arg];
}

int Array::size() const {
	return _p->array.size();
}

bool Array::is_empty() const {
	return _p->array.is_empty();
}

void Array::clear() {
	RETURN_IF_MSG(_p->read_only, "Array is in read-only state.");
	_p->array.clear();
}

bool Array::operator==(const Array &in_array) const {
	return recursive_equal(in_array, 0);
}

bool Array::operator!=(const Array &in_array) const {
	return !recursive_equal(in_array, 0);
}

bool Array::recursive_equal(const Array &in_array, int in_recursion_count) const {
	// Cheap checks
	if (_p == in_array._p) {
		return true;
	}
	const Vector<Variant> &a1 = _p->array;
	const Vector<Variant> &a2 = in_array._p->array;
	const int size = a1.size();
	if (size != a2.size()) {
		return false;
	}

	// Heavy O(n) check
	if (in_recursion_count > MAX_RECURSION) {
		PRINT_ERROR("Max recursion reached");
		return true;
	}
	in_recursion_count++;
	for (int i = 0; i < size; i++) {
		if (!a1[i].hash_compare(a2[i], in_recursion_count, false)) {
			return false;
		}
	}

	return true;
}

bool Array::operator<(const Array &in_array) const {
	int a_len = size();
	int b_len = in_array.size();

	int min_cmp = MIN(a_len, b_len);

	for (int i = 0; i < min_cmp; i++) {
		if (operator[](i) < in_array[i]) {
			return true;
		} else if (in_array[i] < operator[](i)) {
			return false;
		}
	}

	return a_len < b_len;
}

bool Array::operator<=(const Array &in_array) const {
	return !operator>(in_array);
}
bool Array::operator>(const Array &in_array) const {
	return in_array < *this;
}
bool Array::operator>=(const Array &in_array) const {
	return !operator<(in_array);
}

uint32_t Array::hash() const {
	return recursive_hash(0);
}

uint32_t Array::recursive_hash(int in_recursion_count) const {
	if (in_recursion_count > MAX_RECURSION) {
		PRINT_ERROR("Max recursion reached");
		return 0;
	}

	uint32_t h = hash_murmur3_one_32(Variant::ARRAY);

	in_recursion_count++;
	for (int i = 0; i < _p->array.size(); i++) {
		h = hash_murmur3_one_32(_p->array[i].recursive_hash(in_recursion_count), h);
	}
	return hash_fmix32(h);
}

void Array::operator=(const Array &in_array) {
	if (this == &in_array) {
		return;
	}
	_ref(in_array);
}

void Array::assign(const Array &in_array) {
	const ContainerTypeValidate &typed = _p->typed;
	const ContainerTypeValidate &source_typed = in_array._p->typed;

	if (typed == source_typed || typed.variant_type == Variant::NIL || (source_typed.variant_type == Variant::OBJECT && typed.can_reference(source_typed))) {
		// from same to same or
		// from anything to variants or
		// from subclasses to base classes
		_p->array = in_array._p->array;
		return;
	}

	const Variant *source = in_array._p->array.ptr();
	int size = in_array._p->array.size();

	if ((source_typed.variant_type == Variant::NIL && typed.variant_type == Variant::OBJECT) || (source_typed.variant_type == Variant::OBJECT && source_typed.can_reference(typed))) {
		// from variants to objects or
		// from base classes to subclasses
		for (int i = 0; i < size; i++) {
			const Variant &element = source[i];
			if (element.get_type() != Variant::NIL && (element.get_type() != Variant::OBJECT || !typed.validate_object(element, "assign"))) {
				RETURN_AFTER_ERROR_MSG(vformat("Unable to convert array index %d from '%s' to '%s'.", i, Variant::get_type_name(element.get_type()), Variant::get_type_name(typed.variant_type)));
			}
		}
		_p->array = in_array._p->array;
		return;
	}
	if (typed.variant_type == Variant::OBJECT || source_typed.variant_type == Variant::OBJECT) {
		RETURN_AFTER_ERROR_MSG(vformat(R"(Cannot assign contents of "Array[%s]" to "Array[%s]".)", Variant::get_type_name(source_typed.variant_type), Variant::get_type_name(typed.variant_type)));
	}

	Vector<Variant> array;
	array.resize(size);
	Variant *data = array.ptrw();

	if (source_typed.variant_type == Variant::NIL && typed.variant_type != Variant::OBJECT) {
		// from variants to primitives
		for (int i = 0; i < size; i++) {
			const Variant *value = source + i;
			if (value->get_type() == typed.variant_type) {
				data[i] = *value;
				continue;
			}
			if (!Variant::can_convert_strict(value->get_type(), typed.variant_type)) {
				RETURN_AFTER_ERROR_MSG(vformat("Unable to convert array index %d from '%s' to '%s'.", i, Variant::get_type_name(value->get_type()), Variant::get_type_name(typed.variant_type)));
			}
			Callable::CallError ce;
			Variant::construct(typed.variant_type, data[i], &value, 1, ce);
			RETURN_IF_MSG(ce.error, vformat("Unable to convert array index %d from '%s' to '%s'.", i, Variant::get_type_name(value->get_type()), Variant::get_type_name(typed.variant_type)));
		}
	} else if (Variant::can_convert_strict(source_typed.variant_type, typed.variant_type)) {
		// from primitives to different convertible primitives
		for (int i = 0; i < size; i++) {
			const Variant *value = source + i;
			Callable::CallError ce;
			Variant::construct(typed.variant_type, data[i], &value, 1, ce);
			RETURN_IF_MSG(ce.error, vformat("Unable to convert array index %d from '%s' to '%s'.", i, Variant::get_type_name(value->get_type()), Variant::get_type_name(typed.variant_type)));
		}
	} else {
		RETURN_AFTER_ERROR_MSG(vformat("Cannot assign contents of 'Array[%s]' to 'Array[%s]'.", Variant::get_type_name(source_typed.variant_type), Variant::get_type_name(typed.variant_type)));
	}

	_p->array = array;
}

void Array::push_back(const Variant &in_value) {
	RETURN_IF_MSG(_p->read_only, "Array is in read-only state.");
	Variant tmp;
	const Variant *value = _p->typed.validate(in_value, tmp, "push_back");
	RETURN_IF_NULL(value);
	_p->array.push_back(*value);
}

void Array::append_array(const Array &in_array) {
	RETURN_IF_MSG(_p->read_only, "Array is in read-only state.");

	if (!is_typed() || _p->typed.can_reference(in_array._p->typed)) {
		_p->array.append_array(in_array._p->array);
		return;
	}

	// Pin the source against reentrant mutation during conversion
	const Vector<Variant> source = in_array._p->array;
	const Variant *read = source.ptr();

	Vector<Variant> validated_array;
	validated_array.resize(source.size());
	Variant *write = validated_array.ptrw();

	for (int i = 0; i < validated_array.size(); ++i) {
		const Variant *value = _p->typed.validate(read[i], write[i], "append_array");
		RETURN_IF_NULL(value);
		if (value != &write[i]) {
			write[i] = *value;
		}
	}

	_p->array.append_array(validated_array);
}

Error Array::resize(int in_new_size) {
	RETURN_VALUE_IF_MSG(_p->read_only, ERR_LOCKED, "Array is in read-only state.");
	Variant::Type &variant_type = _p->typed.variant_type;
	int old_size = _p->array.size();
	Error err = _p->array.resize_initialized(in_new_size);
	if (!err && variant_type != Variant::NIL && variant_type != Variant::OBJECT) {
		Variant *write = _p->array.ptrw();
		for (int i = old_size; i < in_new_size; i++) {
			VariantInternal::initialize(&write[i], variant_type);
		}
	}
	return err;
}

Error Array::reserve(int in_new_size) {
	RETURN_VALUE_IF_MSG(_p->read_only, ERR_LOCKED, "Array is in read-only state.");
	return _p->array.reserve(in_new_size);
}

Error Array::insert(int in_pos_arg, const Variant &in_value) {
	RETURN_VALUE_IF_MSG(_p->read_only, ERR_LOCKED, "Array is in read-only state.");
	Variant tmp;
	const Variant *value = _p->typed.validate(in_value, tmp, "insert");
	RETURN_VALUE_IF_NULL(value, ERR_INVALID_PARAMETER);

	if (in_pos_arg < 0) {
		// Relative offset from the end.
		in_pos_arg = _p->array.size() + in_pos_arg;
	}

	RETURN_VALUE_IF_BAD_INDEX_MSG(in_pos_arg, _p->array.size() + 1, ERR_INVALID_PARAMETER, vformat("The calculated index %d is out of bounds (the array has %d elements). Leaving the array untouched.", in_pos_arg, _p->array.size()));

	return _p->array.insert(in_pos_arg, *value);
}

void Array::fill(const Variant &in_value) {
	RETURN_IF_MSG(_p->read_only, "Array is in read-only state.");
	Variant tmp;
	const Variant *value = _p->typed.validate(in_value, tmp, "fill");
	RETURN_IF_NULL(value);
	_p->array.fill(*value);
}

void Array::erase(const Variant &in_value) {
	RETURN_IF_MSG(_p->read_only, "Array is in read-only state.");
	Variant tmp;
	const Variant *value = _p->typed.validate(in_value, tmp, "erase");
	RETURN_IF_NULL(value);
	_p->array.erase(*value);
}

Variant Array::front() const {
	RETURN_VALUE_IF_MSG(_p->array.is_empty(), Variant(), "Can't take value from empty array.");
	return operator[](0);
}

Variant Array::back() const {
	RETURN_VALUE_IF_MSG(_p->array.is_empty(), Variant(), "Can't take value from empty array.");
	return operator[](_p->array.size() - 1);
}

Variant Array::pick_random() const {
	RETURN_VALUE_IF_MSG(_p->array.is_empty(), Variant(), "Can't take value from empty array.");
	return operator[](Math::rand() % _p->array.size());
}

int Array::find(const Variant &in_value, int in_from) const {
	if (_p->array.is_empty()) {
		return -1;
	}
	Variant tmp;
	const Variant *value = _p->typed.validate(in_value, tmp, "find");
	RETURN_VALUE_IF_NULL(value, -1);

	int ret = -1;

	if (in_from < 0 || size() == 0) {
		return ret;
	}

	for (int i = in_from; i < size(); i++) {
		if (StringLikeVariantComparator::compare(_p->array[i], *value)) {
			ret = i;
			break;
		}
	}

	return ret;
}

int Array::find_custom(const Callable &in_callable, int in_from) const {
	int ret = -1;

	if (in_from < 0 || size() == 0) {
		return ret;
	}

	const Variant *argptrs[1];

	for (int i = in_from; i < size(); i++) {
		const Variant &val = _p->array[i];
		argptrs[0] = &val;
		Variant res;
		Callable::CallError ce;
		in_callable.callp(argptrs, 1, res, ce);
		if (unlikely(ce.error != Callable::CallError::CALL_OK)) {
			RETURN_VALUE_AFTER_ERROR_MSG(ret, vformat("Error calling method from 'find_custom': %s.", Variant::get_callable_error_text(in_callable, argptrs, 1, ce)));
		}

		RETURN_VALUE_IF_MSG(res.get_type() != Variant::Type::BOOL, ret, "Error calling method from 'find_custom': Return type of callable must be boolean.");
		if (res.operator bool()) {
			return i;
		}
	}

	return ret;
}

int Array::rfind(const Variant &in_value, int in_from) const {
	if (_p->array.is_empty()) {
		return -1;
	}
	Variant tmp;
	const Variant *value = _p->typed.validate(in_value, tmp, "rfind");
	RETURN_VALUE_IF_NULL(value, -1);

	if (in_from < 0) {
		// Relative offset from the end
		in_from = _p->array.size() + in_from;
	}
	if (in_from < 0 || in_from >= _p->array.size()) {
		// Limit to array boundaries
		in_from = _p->array.size() - 1;
	}

	for (int i = in_from; i >= 0; i--) {
		if (StringLikeVariantComparator::compare(_p->array[i], *value)) {
			return i;
		}
	}

	return -1;
}

int Array::rfind_custom(const Callable &in_callable, int in_from) const {
	if (_p->array.is_empty()) {
		return -1;
	}

	if (in_from < 0) {
		// Relative offset from the end.
		in_from = _p->array.size() + in_from;
	}
	if (in_from < 0 || in_from >= _p->array.size()) {
		// Limit to array boundaries.
		in_from = _p->array.size() - 1;
	}

	const Variant *argptrs[1];

	for (int i = in_from; i >= 0; i--) {
		const Variant &val = _p->array[i];
		argptrs[0] = &val;
		Variant res;
		Callable::CallError ce;
		in_callable.callp(argptrs, 1, res, ce);
		if (unlikely(ce.error != Callable::CallError::CALL_OK)) {
			RETURN_VALUE_AFTER_ERROR_MSG(-1, vformat("Error calling method from 'rfind_custom': %s.", Variant::get_callable_error_text(in_callable, argptrs, 1, ce)));
		}

		RETURN_VALUE_IF_MSG(res.get_type() != Variant::Type::BOOL, -1, "Error calling method from 'rfind_custom': Return type of callable must be boolean.");
		if (res.operator bool()) {
			return i;
		}
	}

	return -1;
}

int Array::count(const Variant &in_value) const {
	if (_p->array.is_empty()) {
		return 0;
	}
	Variant tmp;
	const Variant *value = _p->typed.validate(in_value, tmp, "count");
	RETURN_VALUE_IF_NULL(value, 0);

	int amount = 0;
	for (int i = 0; i < _p->array.size(); i++) {
		if (StringLikeVariantComparator::compare(_p->array[i], *value)) {
			amount++;
		}
	}

	return amount;
}

bool Array::has(const Variant &in_value) const {
	Variant tmp;
	const Variant *value = _p->typed.validate(in_value, tmp, "use 'has' with");
	RETURN_VALUE_IF_NULL(value, false);

	return find(*value) != -1;
}

void Array::remove_at(int in_pos_arg) {
	RETURN_IF_MSG(_p->read_only, "Array is in read-only state.");

	if (in_pos_arg < 0) {
		// Relative offset from the end.
		in_pos_arg = _p->array.size() + in_pos_arg;
	}

	RETURN_IF_BAD_INDEX_MSG(in_pos_arg, _p->array.size(), vformat("The calculated index %d is out of bounds (the array has %d elements). Leaving the array untouched.", in_pos_arg, _p->array.size()));

	_p->array.remove_at(in_pos_arg);
}

void Array::set(int in_idx_arg, const Variant &in_value) {
	RETURN_IF_MSG(_p->read_only, "Array is in read-only state.");
	Variant tmp;
	const Variant *value = _p->typed.validate(in_value, tmp, "set");
	RETURN_IF_NULL(value);

	_p->array.write[in_idx_arg] = *value;
}

const Variant &Array::get(int in_idx_arg) const {
	return operator[](in_idx_arg);
}

Array Array::duplicate(bool in_deep) const {
	return recursive_duplicate(in_deep, RESOURCE_DEEP_DUPLICATE_NONE, 0);
}

Array Array::duplicate_deep(ResourceDeepDuplicateMode in_deep_subresources_mode) const {
	return recursive_duplicate(true, in_deep_subresources_mode, 0);
}

Array Array::recursive_duplicate(bool in_deep, ResourceDeepDuplicateMode in_deep_subresources_mode, int in_recursion_count) const {
	Array new_arr;
	new_arr._p->typed = _p->typed;

	if (in_recursion_count > MAX_RECURSION) {
		PRINT_ERROR("Max recursion reached");
		return new_arr;
	}

	if (in_deep) {
		bool is_call_chain_end = in_recursion_count == 0;

		in_recursion_count++;
		int element_count = size();
		new_arr.resize(element_count);
		Variant *write = new_arr._p->array.ptrw();
		for (int i = 0; i < element_count; i++) {
			write[i] = get(i).recursive_duplicate(true, in_deep_subresources_mode, in_recursion_count);
		}

		// Variant::recursive_duplicate() may have created a remap cache by now.
		if (is_call_chain_end) {
			Resource::_teardown_duplicate_from_variant();
		}
	} else {
		new_arr._p->array = _p->array;
	}

	return new_arr;
}

Array Array::slice(int in_begin, int in_end_arg, int in_step_arg, bool in_deep) const {
	Array result;
	result._p->typed = _p->typed;

	RETURN_VALUE_IF_MSG(in_step_arg == 0, result, "Slice step cannot be zero.");

	const int s = size();

	if (s == 0 || (in_begin < -s && in_step_arg < 0) || (in_begin >= s && in_step_arg > 0)) {
		return result;
	}

	int begin = CLAMP(in_begin, -s, s - 1);
	if (begin < 0) {
		begin += s;
	}
	int end = CLAMP(in_end_arg, -s - 1, s);
	if (end < 0) {
		end += s;
	}

	RETURN_VALUE_IF_MSG(in_step_arg > 0 && begin > end, result, "Slice step is positive, but bounds are decreasing.");
	RETURN_VALUE_IF_MSG(in_step_arg < 0 && begin < end, result, "Slice step is negative, but bounds are increasing.");

	int result_size = (end - begin) / in_step_arg + (((end - begin) % in_step_arg != 0) ? 1 : 0);
	result.resize(result_size);

	Variant *write = result._p->array.ptrw();
	for (int src_idx = begin, dest_idx = 0; dest_idx < result_size; ++dest_idx) {
		write[dest_idx] = in_deep ? get(src_idx).duplicate(true) : get(src_idx);
		src_idx += in_step_arg;
	}

	return result;
}

Array Array::filter(const Callable &in_callable) const {
	Array new_arr;
	new_arr.resize(size());
	new_arr._p->typed = _p->typed;
	int accepted_count = 0;

	const Variant *argptrs[1];
	Variant *write = new_arr._p->array.ptrw();
	for (int i = 0; i < size(); i++) {
		argptrs[0] = &get(i);

		Variant result;
		Callable::CallError ce;
		in_callable.callp(argptrs, 1, result, ce);
		if (ce.error != Callable::CallError::CALL_OK) {
			RETURN_VALUE_AFTER_ERROR_MSG(Array(), vformat("Error calling method from 'filter': %s.", Variant::get_callable_error_text(in_callable, argptrs, 1, ce)));
		}

		if (result.operator bool()) {
			write[accepted_count] = get(i);
			accepted_count++;
		}
	}

	new_arr.resize(accepted_count);

	return new_arr;
}

Array Array::map(const Callable &in_callable) const {
	Array new_arr;
	new_arr.resize(size());

	const Variant *argptrs[1];
	Variant *write = new_arr._p->array.ptrw();
	for (int i = 0; i < size(); i++) {
		argptrs[0] = &get(i);

		Callable::CallError ce;
		in_callable.callp(argptrs, 1, write[i], ce);
		if (ce.error != Callable::CallError::CALL_OK) {
			RETURN_VALUE_AFTER_ERROR_MSG(Array(), vformat("Error calling method from 'map': %s.", Variant::get_callable_error_text(in_callable, argptrs, 1, ce)));
		}
	}

	return new_arr;
}

Variant Array::reduce(const Callable &in_callable, const Variant &in_accum) const {
	int start = 0;
	Variant ret = in_accum;
	if (ret == Variant() && size() > 0) {
		ret = front();
		start = 1;
	}

	const Variant *argptrs[2];
	for (int i = start; i < size(); i++) {
		argptrs[0] = &ret;
		argptrs[1] = &get(i);

		Variant result;
		Callable::CallError ce;
		in_callable.callp(argptrs, 2, result, ce);
		if (ce.error != Callable::CallError::CALL_OK) {
			RETURN_VALUE_AFTER_ERROR_MSG(Variant(), vformat("Error calling method from 'reduce': %s.", Variant::get_callable_error_text(in_callable, argptrs, 2, ce)));
		}
		ret = result;
	}

	return ret;
}

bool Array::any(const Callable &in_callable) const {
	const Variant *argptrs[1];
	for (int i = 0; i < size(); i++) {
		argptrs[0] = &get(i);

		Variant result;
		Callable::CallError ce;
		in_callable.callp(argptrs, 1, result, ce);
		if (ce.error != Callable::CallError::CALL_OK) {
			RETURN_VALUE_AFTER_ERROR_MSG(false, vformat("Error calling method from 'any': %s.", Variant::get_callable_error_text(in_callable, argptrs, 1, ce)));
		}

		if (result.operator bool()) {
			// Return as early as possible when one of the conditions is `true`.
			// This improves performance compared to relying on `filter(...).size() >= 1`.
			return true;
		}
	}

	return false;
}

bool Array::all(const Callable &in_callable) const {
	const Variant *argptrs[1];
	for (int i = 0; i < size(); i++) {
		argptrs[0] = &get(i);

		Variant result;
		Callable::CallError ce;
		in_callable.callp(argptrs, 1, result, ce);
		if (ce.error != Callable::CallError::CALL_OK) {
			RETURN_VALUE_AFTER_ERROR_MSG(false, vformat("Error calling method from 'all': %s.", Variant::get_callable_error_text(in_callable, argptrs, 1, ce)));
		}

		if (!(result.operator bool())) {
			// Return as early as possible when one of the inverted conditions is `false`.
			// This improves performance compared to relying on `filter(...).size() >= array_size().`.
			return false;
		}
	}

	return true;
}

struct _ArrayVariantSort {
	_FORCE_INLINE_ bool operator()(const Variant &in_l_arg, const Variant &in_r_arg) const {
		bool valid = false;
		Variant res;
		Variant::evaluate(Variant::OP_LESS, in_l_arg, in_r_arg, res, valid);
		if (!valid) {
			res = false;
		}
		return res;
	}
};

void Array::sort() {
	RETURN_IF_MSG(_p->read_only, "Array is in read-only state.");
	_p->array.sort_custom<_ArrayVariantSort>();
}

void Array::sort_custom(const Callable &in_callable) {
	RETURN_IF_MSG(_p->read_only, "Array is in read-only state.");
	_p->array.sort_custom<CallableComparator, true>(in_callable);
}

void Array::shuffle() {
	RETURN_IF_MSG(_p->read_only, "Array is in read-only state.");
	const int n = _p->array.size();
	if (n < 2) {
		return;
	}
	Variant *data = _p->array.ptrw();
	for (int i = n - 1; i >= 1; i--) {
		const int j = Math::rand() % (i + 1);
		SWAP(data[i], data[j]);
	}
}

int Array::bsearch(const Variant &in_value, bool in_before) const {
	Variant tmp;
	const Variant *value = _p->typed.validate(in_value, tmp, "binary search using");
	RETURN_VALUE_IF_NULL(value, -1);
	return _p->array.span().bisect<_ArrayVariantSort>(*value, in_before);
}

int Array::bsearch_custom(const Variant &in_value, const Callable &in_callable, bool in_before) const {
	Variant tmp;
	const Variant *value = _p->typed.validate(in_value, tmp, "binary search with a custom comparator using");
	RETURN_VALUE_IF_NULL(value, -1);
	return _p->array.bsearch_custom<CallableComparator>(*value, in_before, in_callable);
}

void Array::reverse() {
	RETURN_IF_MSG(_p->read_only, "Array is in read-only state.");
	_p->array.reverse();
}

void Array::push_front(const Variant &in_value) {
	RETURN_IF_MSG(_p->read_only, "Array is in read-only state.");
	Variant tmp;
	const Variant *value = _p->typed.validate(in_value, tmp, "push_front");
	RETURN_IF_NULL(value);
	_p->array.insert(0, *value);
}

Variant Array::pop_back() {
	RETURN_VALUE_IF_MSG(_p->read_only, Variant(), "Array is in read-only state.");
	if (!_p->array.is_empty()) {
		const int n = _p->array.size() - 1;
		const Variant ret = _p->array.get(n);
		_p->array.resize(n);
		return ret;
	}
	return Variant();
}

Variant Array::pop_front() {
	RETURN_VALUE_IF_MSG(_p->read_only, Variant(), "Array is in read-only state.");
	if (!_p->array.is_empty()) {
		const Variant ret = _p->array.get(0);
		_p->array.remove_at(0);
		return ret;
	}
	return Variant();
}

Variant Array::pop_at(int in_pos_arg) {
	RETURN_VALUE_IF_MSG(_p->read_only, Variant(), "Array is in read-only state.");
	if (_p->array.is_empty()) {
		// Return `null` without printing an error to mimic `pop_back()` and `pop_front()` behavior.
		return Variant();
	}

	if (in_pos_arg < 0) {
		// Relative offset from the end
		in_pos_arg = _p->array.size() + in_pos_arg;
	}

	RETURN_VALUE_IF_BAD_INDEX_MSG(
			in_pos_arg,
			_p->array.size(),
			Variant(),
			vformat(
					"The calculated index %s is out of bounds (the array has %s elements). Leaving the array untouched and returning `null`.",
					in_pos_arg,
					_p->array.size()));

	const Variant ret = _p->array.get(in_pos_arg);
	_p->array.remove_at(in_pos_arg);
	return ret;
}

Variant Array::min() const {
	int array_size = size();
	if (array_size == 0) {
		return Variant();
	}

	int min_index = 0;
	Variant is_less;
	for (int i = 1; i < array_size; i++) {
		bool valid;
		Variant::evaluate(Variant::OP_LESS, _p->array[i], _p->array[min_index], is_less, valid);
		if (!valid) {
			return Variant(); //not a valid comparison
		}
		if (bool(is_less)) {
			min_index = i;
		}
	}
	return _p->array[min_index];
}

Variant Array::max() const {
	int array_size = size();
	if (array_size == 0) {
		return Variant();
	}

	int max_index = 0;
	Variant is_greater;
	for (int i = 1; i < array_size; i++) {
		bool valid;
		Variant::evaluate(Variant::OP_GREATER, _p->array[i], _p->array[max_index], is_greater, valid);
		if (!valid) {
			return Variant(); //not a valid comparison
		}
		if (bool(is_greater)) {
			max_index = i;
		}
	}
	return _p->array[max_index];
}

const void *Array::id() const {
	return _p;
}

Array::Array(const Array &in_from, const ContainerType &in_element_type) {
	_p = heap_new(ArrayPrivate);
	_p->refcount.init();
	set_typed(in_element_type);
	assign(in_from);
}

Array::Array(const Array &in_from, uint32_t in_type_arg, const StringName &in_class_name, const Variant &in_script) {
	_p = heap_new(ArrayPrivate);
	_p->refcount.init();
	set_typed(in_type_arg, in_class_name, in_script);
	assign(in_from);
}

void Array::set_typed(const ContainerType &in_element_type) {
	set_typed(in_element_type.variant_type, in_element_type.class_name, in_element_type.script);
}

void Array::set_typed(uint32_t in_type_arg, const StringName &in_class_name, const Variant &in_script) {
	RETURN_IF_MSG(_p->read_only, "Array is in read-only state.");
	RETURN_IF_MSG(_p->array.size() > 0, "Type can only be set when array is empty.");
	RETURN_IF_MSG(_p->refcount.get() > 1, "Type can only be set when array has no more than one user.");
	RETURN_IF_MSG(_p->typed.variant_type != Variant::NIL, "Type can only be set once.");
	RETURN_IF_MSG(in_class_name != StringName() && in_type_arg != Variant::OBJECT, "Class names can only be set for type OBJECT");
	Ref<Script> script = in_script;
	RETURN_IF_MSG(script.is_valid() && in_class_name == StringName(), "Script class can only be set together with base class name");

	_p->typed.variant_type = Variant::Type(in_type_arg);
	_p->typed.class_name = in_class_name;
	_p->typed.script = script;
	_p->typed.where = "TypedArray";
}

bool Array::is_typed() const {
	return _p->typed.variant_type != Variant::NIL;
}

bool Array::is_same_typed(const Array &in_other) const {
	return _p->typed == in_other._p->typed;
}

bool Array::is_same_instance(const Array &in_other) const {
	return _p == in_other._p;
}

const ContainerType &Array::get_element_type() const {
	return _p->typed;
}

uint32_t Array::get_typed_builtin() const {
	return _p->typed.variant_type;
}

StringName Array::get_typed_class_name() const {
	return _p->typed.class_name;
}

Variant Array::get_typed_script() const {
	return _p->typed.script;
}

Array Array::create_read_only() {
	Array array;
	array.make_read_only();
	return array;
}

void Array::make_read_only() {
	if (_p->read_only == nullptr) {
		_p->read_only = heap_new(Variant);
	}
}

bool Array::is_read_only() const {
	return _p->read_only != nullptr;
}

Span<Variant> Array::span() const {
	return _p->array.span();
}

Array::Array(const Array &in_from) {
	_p = nullptr;
	_ref(in_from);
}

Array::Array(std::initializer_list<Variant> in_init) {
	_p = heap_new(ArrayPrivate);
	_p->refcount.init();
	_p->array = Vector<Variant>(in_init);
}

Array::Array() {
	_p = heap_new(ArrayPrivate);
	_p->refcount.init();
}

Array::~Array() {
	_unref();
}
