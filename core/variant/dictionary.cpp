/**************************************************************************/
/*  dictionary.cpp                                                        */

#include "dictionary.h"

STATIC_ASSERT_INCOMPLETE_TYPE(class, Array);
STATIC_ASSERT_INCOMPLETE_TYPE(class, Object);
STATIC_ASSERT_INCOMPLETE_TYPE(class, String);

#include "core/containers/hash_map.h"
#include "core/containers/safe_refcount.h"
#include "core/variant/container_type_validate.h"
#include "core/variant/variant.h"
#include "core/variant/variant_internal.h"

struct DictionaryPrivate {
	SafeRefCount refcount;
	Variant *read_only = nullptr; // If enabled, a pointer is used to a temporary value that is used to return read-only values.
	HashMap<Variant, Variant, HashMapHasherDefault, StringLikeVariantComparator> variant_map;
	ContainerTypeValidate typed_key;
	ContainerTypeValidate typed_value;
	Variant *typed_fallback = nullptr; // Allows a typed dictionary to return dummy values when attempting an invalid access.
};

Dictionary::ConstIterator Dictionary::begin() const {
	return _p->variant_map.begin();
}

Dictionary::ConstIterator Dictionary::end() const {
	return _p->variant_map.end();
}

LocalVector<Variant> Dictionary::get_key_list() const {
	LocalVector<Variant> keys;

	keys.reserve(_p->variant_map.size());
	for (const KeyValue<Variant, Variant> &E : _p->variant_map) {
		keys.push_back(E.key);
	}
	return keys;
}

Variant Dictionary::get_key_at_index(int in_index) const {
	int index = 0;
	for (const KeyValue<Variant, Variant> &E : _p->variant_map) {
		if (index == in_index) {
			return E.key;
		}
		index++;
	}

	return Variant();
}

Variant Dictionary::get_value_at_index(int in_index) const {
	int index = 0;
	for (const KeyValue<Variant, Variant> &E : _p->variant_map) {
		if (index == in_index) {
			return E.value;
		}
		index++;
	}

	return Variant();
}

// WARNING: This operator does not validate the value type. For scripting/extensions this is
// done in `variant_setget.cpp`. Consider using `set()` if the data might be invalid.
Variant &Dictionary::operator[](const Variant &in_key) {
	Variant tmpk;
	const Variant *key = _p->typed_key.validate(in_key, tmpk, "use `operator[]`");

	if (unlikely(!key)) {
		if (unlikely(!_p->typed_fallback)) {
			_p->typed_fallback = heap_new(Variant);
		}
		VariantInternal::initialize(_p->typed_fallback, _p->typed_value.variant_type);
		return *_p->typed_fallback;
	} else if (unlikely(_p->read_only)) {
		if (likely(_p->variant_map.has(*key))) {
			*_p->read_only = _p->variant_map[*key];
		} else {
			VariantInternal::initialize(_p->read_only, _p->typed_value.variant_type);
		}
		return *_p->read_only;
	} else {
		const uint32_t old_size = _p->variant_map.size();
		Variant &value = _p->variant_map[*key];
		if (_p->variant_map.size() > old_size) {
			VariantInternal::initialize(&value, _p->typed_value.variant_type);
		}
		return value;
	}
}

const Variant &Dictionary::operator[](const Variant &in_key) const {
	Variant tmpk;
	const Variant *key = _p->typed_key.validate(in_key, tmpk, "use `operator[]`");

	if (unlikely(!key)) {
		if (unlikely(!_p->typed_fallback)) {
			_p->typed_fallback = heap_new(Variant);
		}
		VariantInternal::initialize(_p->typed_fallback, _p->typed_value.variant_type);
		return *_p->typed_fallback;
	} else {
		static Variant empty;
		const Variant *value = _p->variant_map.getptr(*key);
		RETURN_VALUE_IF_NULL_MSG(value, empty, vformat(R"(Bug: Dictionary::operator[] used when there was no value for the given key "%s". Please report.)", *key));
		return *value;
	}
}

const Variant *Dictionary::getptr(const Variant &in_key) const {
	Variant tmpk;
	const Variant *key = _p->typed_key.validate(in_key, tmpk, "getptr");
	RETURN_VALUE_IF_NULL(key, nullptr);

	return _p->variant_map.getptr(*key);
}

// WARNING: This method does not validate the value type.
Variant *Dictionary::getptr(const Variant &in_key) {
	Variant tmpk;
	const Variant *key = _p->typed_key.validate(in_key, tmpk, "getptr");
	RETURN_VALUE_IF_NULL(key, nullptr);

	Variant *value = _p->variant_map.getptr(*key);
	if (value != nullptr && unlikely(_p->read_only != nullptr)) {
		*_p->read_only = *value;
		return _p->read_only;
	} else {
		return value;
	}
}

Variant Dictionary::get_valid(const Variant &in_key) const {
	Variant tmpk;
	const Variant *key = _p->typed_key.validate(in_key, tmpk, "get_valid");
	RETURN_VALUE_IF_NULL(key, Variant());

	HashMap<Variant, Variant, HashMapHasherDefault, StringLikeVariantComparator>::ConstIterator E(_p->variant_map.find(*key));

	if (!E) {
		return Variant();
	}
	return E->value;
}

Variant Dictionary::get(const Variant &in_key, const Variant &in_default) const {
	Variant tmpk;
	const Variant *key = _p->typed_key.validate(in_key, tmpk, "get");
	RETURN_VALUE_IF_NULL(key, in_default);

	const Variant *result = _p->variant_map.getptr(*key);
	if (!result) {
		return in_default;
	}

	return *result;
}

Variant Dictionary::get_or_add(const Variant &in_key, const Variant &in_default) {
	Variant tmpk;
	const Variant *key = _p->typed_key.validate(in_key, tmpk, "get_or_add");
	RETURN_VALUE_IF_NULL(key, in_default);

	const Variant *result = _p->variant_map.getptr(*key);
	if (!result) {
		Variant tmpv;
		const Variant *value = _p->typed_value.validate(in_default, tmpv, "add");
		RETURN_VALUE_IF_NULL(value, in_default);

		operator[](*key) = *value;
		return *value;
	}
	return *result;
}

bool Dictionary::set(const Variant &in_key, const Variant &in_value) {
	RETURN_VALUE_IF_MSG(_p->read_only, false, "Dictionary is in read-only state.");
	Variant tmpk;
	const Variant *key = _p->typed_key.validate(in_key, tmpk, "set");
	RETURN_VALUE_IF_NULL(key, false);
	Variant tmpv;
	const Variant *value = _p->typed_value.validate(in_value, tmpv, "set");
	RETURN_VALUE_IF_NULL(value, false);

	_p->variant_map[*key] = *value;
	return true;
}

int Dictionary::size() const {
	return _p->variant_map.size();
}

bool Dictionary::is_empty() const {
	return !_p->variant_map.size();
}

bool Dictionary::has(const Variant &in_key) const {
	Variant tmpk;
	const Variant *key = _p->typed_key.validate(in_key, tmpk, "use 'has'");
	RETURN_VALUE_IF_NULL(key, false);
	return _p->variant_map.has(*key);
}

bool Dictionary::has_all(const Array &in_keys) const {
	for (int i = 0; i < in_keys.size(); i++) {
		Variant tmpk;
		const Variant *key = _p->typed_key.validate(in_keys[i], tmpk, "use 'has_all'");
		RETURN_VALUE_IF_NULL(key, false);

		if (!_p->variant_map.has(*key)) {
			return false;
		}
	}
	return true;
}

Variant Dictionary::find_key(const Variant &in_value) const {
	Variant tmpv;
	const Variant *value = _p->typed_value.validate(in_value, tmpv, "find_key");
	RETURN_VALUE_IF_NULL(value, Variant());

	for (const KeyValue<Variant, Variant> &E : _p->variant_map) {
		if (E.value == *value) {
			return E.key;
		}
	}
	return Variant();
}

bool Dictionary::erase(const Variant &in_key) {
	Variant tmpk;
	const Variant *key = _p->typed_key.validate(in_key, tmpk, "erase");
	RETURN_VALUE_IF_NULL(key, false);

	RETURN_VALUE_IF_MSG(_p->read_only, false, "Dictionary is in read-only state.");
	return _p->variant_map.erase(*key);
}

bool Dictionary::operator==(const Dictionary &in_dictionary) const {
	return recursive_equal(in_dictionary, 0);
}

bool Dictionary::operator!=(const Dictionary &in_dictionary) const {
	return !recursive_equal(in_dictionary, 0);
}

bool Dictionary::recursive_equal(const Dictionary &in_dictionary, int in_recursion_count) const {
	// Cheap checks
	if (_p == in_dictionary._p) {
		return true;
	}
	if (_p->variant_map.size() != in_dictionary._p->variant_map.size()) {
		return false;
	}

	// Heavy O(n) check
	if (in_recursion_count > MAX_RECURSION) {
		PRINT_ERROR("Max recursion reached");
		return true;
	}
	in_recursion_count++;
	for (const KeyValue<Variant, Variant> &this_E : _p->variant_map) {
		HashMap<Variant, Variant, HashMapHasherDefault, StringLikeVariantComparator>::ConstIterator other_E(in_dictionary._p->variant_map.find(this_E.key));
		if (!other_E || !this_E.value.hash_compare(other_E->value, in_recursion_count, false)) {
			return false;
		}
	}
	return true;
}

void Dictionary::_ref(const Dictionary &in_from) const {
	//make a copy first (thread safe)
	if (!in_from._p->refcount.ref()) {
		return; // couldn't copy
	}

	//if this is the same, unreference the other one
	if (in_from._p == _p) {
		_p->refcount.unref();
		return;
	}
	if (_p) {
		_unref();
	}
	_p = in_from._p;
}

void Dictionary::reserve(int in_new_capacity) {
	RETURN_IF_MSG(_p->read_only, "Dictionary is in read-only state.");
	RETURN_IF_MSG(in_new_capacity < 0, "New capacity must be non-negative.");
	_p->variant_map.reserve(in_new_capacity);
}

void Dictionary::clear() {
	RETURN_IF_MSG(_p->read_only, "Dictionary is in read-only state.");
	_p->variant_map.clear();
}

struct _DictionaryVariantSort {
	_FORCE_INLINE_ bool operator()(const KeyValue<Variant, Variant> &in_l_arg, const KeyValue<Variant, Variant> &in_r_arg) const {
		bool valid = false;
		Variant res;
		Variant::evaluate(Variant::OP_LESS, in_l_arg.key, in_r_arg.key, res, valid);
		if (!valid) {
			res = false;
		}
		return res;
	}
};

void Dictionary::sort() {
	RETURN_IF_MSG(_p->read_only, "Dictionary is in read-only state.");
	_p->variant_map.sort_custom<_DictionaryVariantSort>();
}

void Dictionary::merge(const Dictionary &in_dictionary, bool in_overwrite) {
	RETURN_IF_MSG(_p->read_only, "Dictionary is in read-only state.");
	for (const KeyValue<Variant, Variant> &E : in_dictionary._p->variant_map) {
		Variant tmpk;
		const Variant *key = _p->typed_key.validate(E.key, tmpk, "merge");
		RETURN_IF_NULL(key);

		Variant tmpv;
		const Variant *value = _p->typed_value.validate(E.value, tmpv, "merge");
		RETURN_IF_NULL(value);

		if (in_overwrite || !has(*key)) {
			operator[](*key) = *value;
		}
	}
}

Dictionary Dictionary::merged(const Dictionary &in_dictionary, bool in_overwrite) const {
	Dictionary ret = duplicate();
	ret.merge(in_dictionary, in_overwrite);
	return ret;
}

void Dictionary::_unref() const {
	RETURN_IF_NULL(_p);
	if (_p->refcount.unref()) {
		heap_delete(_p->read_only);
		heap_delete(_p->typed_fallback);
		heap_delete(_p);
	}
	_p = nullptr;
}

uint32_t Dictionary::hash() const {
	return recursive_hash(0);
}

uint32_t Dictionary::recursive_hash(int in_recursion_count) const {
	if (in_recursion_count > MAX_RECURSION) {
		PRINT_ERROR("Max recursion reached");
		return 0;
	}

	uint32_t h = hash_murmur3_one_32(Variant::DICTIONARY);

	in_recursion_count++;
	for (const KeyValue<Variant, Variant> &E : _p->variant_map) {
		h = hash_murmur3_one_32(E.key.recursive_hash(in_recursion_count), h);
		h = hash_murmur3_one_32(E.value.recursive_hash(in_recursion_count), h);
	}

	return hash_fmix32(h);
}

Array Dictionary::keys() const {
	Array varr;
	if (is_typed_key()) {
		varr.set_typed(get_typed_key_builtin(), get_typed_key_class_name(), get_typed_key_script());
	}
	if (_p->variant_map.is_empty()) {
		return varr;
	}

	varr.resize(size());

	int i = 0;
	for (const KeyValue<Variant, Variant> &E : _p->variant_map) {
		varr[i] = E.key;
		i++;
	}

	return varr;
}

Array Dictionary::values() const {
	Array varr;
	if (is_typed_value()) {
		varr.set_typed(get_typed_value_builtin(), get_typed_value_class_name(), get_typed_value_script());
	}
	if (_p->variant_map.is_empty()) {
		return varr;
	}

	varr.resize(size());

	int i = 0;
	for (const KeyValue<Variant, Variant> &E : _p->variant_map) {
		varr[i] = E.value;
		i++;
	}

	return varr;
}

void Dictionary::assign(const Dictionary &in_dictionary) {
	const ContainerTypeValidate &typed_key = _p->typed_key;
	const ContainerTypeValidate &typed_key_source = in_dictionary._p->typed_key;

	const ContainerTypeValidate &typed_value = _p->typed_value;
	const ContainerTypeValidate &typed_value_source = in_dictionary._p->typed_value;

	if ((typed_key == typed_key_source || typed_key.variant_type == Variant::NIL || (typed_key_source.variant_type == Variant::OBJECT && typed_key.can_reference(typed_key_source))) &&
			(typed_value == typed_value_source || typed_value.variant_type == Variant::NIL || (typed_value_source.variant_type == Variant::OBJECT && typed_value.can_reference(typed_value_source)))) {
		// From same to same or,
		// from anything to variants or,
		// from subclasses to base classes.
		_p->variant_map = in_dictionary._p->variant_map;
		return;
	}

	int size = in_dictionary._p->variant_map.size();
	HashMap<Variant, Variant, HashMapHasherDefault, StringLikeVariantComparator> variant_map = HashMap<Variant, Variant, HashMapHasherDefault, StringLikeVariantComparator>(size);

	Vector<Variant> key_array;
	key_array.resize(size);
	Variant *key_data = key_array.ptrw();

	Vector<Variant> value_array;
	value_array.resize(size);
	Variant *value_data = value_array.ptrw();

	if (typed_key == typed_key_source || typed_key.variant_type == Variant::NIL || (typed_key_source.variant_type == Variant::OBJECT && typed_key.can_reference(typed_key_source))) {
		// From same to same or,
		// from anything to variants or,
		// from subclasses to base classes.
		int i = 0;
		for (const KeyValue<Variant, Variant> &E : in_dictionary._p->variant_map) {
			const Variant *key = &E.key;
			key_data[i++] = *key;
		}
	} else if ((typed_key_source.variant_type == Variant::NIL && typed_key.variant_type == Variant::OBJECT) || (typed_key_source.variant_type == Variant::OBJECT && typed_key_source.can_reference(typed_key))) {
		// From variants to objects or,
		// from base classes to subclasses.
		int i = 0;
		for (const KeyValue<Variant, Variant> &E : in_dictionary._p->variant_map) {
			const Variant *key = &E.key;
			if (key->get_type() != Variant::NIL && (key->get_type() != Variant::OBJECT || !typed_key.validate_object(*key, "assign"))) {
				RETURN_AFTER_ERROR_MSG(vformat(R"(Unable to convert key from "%s" to "%s".)", Variant::get_type_name(key->get_type()), Variant::get_type_name(typed_key.variant_type)));
			}
			key_data[i++] = *key;
		}
	} else if (typed_key.variant_type == Variant::OBJECT || typed_key_source.variant_type == Variant::OBJECT) {
		RETURN_AFTER_ERROR_MSG(vformat(R"(Cannot assign contents of "Dictionary[%s, %s]" to "Dictionary[%s, %s]".)", Variant::get_type_name(typed_key_source.variant_type), Variant::get_type_name(typed_value_source.variant_type),
				Variant::get_type_name(typed_key.variant_type), Variant::get_type_name(typed_value.variant_type)));
	} else if (typed_key_source.variant_type == Variant::NIL && typed_key.variant_type != Variant::OBJECT) {
		// From variants to primitives.
		int i = 0;
		for (const KeyValue<Variant, Variant> &E : in_dictionary._p->variant_map) {
			const Variant *key = &E.key;
			if (key->get_type() == typed_key.variant_type) {
				key_data[i++] = *key;
				continue;
			}
			if (!Variant::can_convert_strict(key->get_type(), typed_key.variant_type)) {
				RETURN_AFTER_ERROR_MSG(vformat(R"(Unable to convert key from "%s" to "%s".)", Variant::get_type_name(key->get_type()), Variant::get_type_name(typed_key.variant_type)));
			}
			Callable::CallError ce;
			Variant::construct(typed_key.variant_type, key_data[i++], &key, 1, ce);
			RETURN_IF_MSG(ce.error, vformat(R"(Unable to convert key from "%s" to "%s".)", Variant::get_type_name(key->get_type()), Variant::get_type_name(typed_key.variant_type)));
		}
	} else if (Variant::can_convert_strict(typed_key_source.variant_type, typed_key.variant_type)) {
		// From primitives to different convertible primitives.
		int i = 0;
		for (const KeyValue<Variant, Variant> &E : in_dictionary._p->variant_map) {
			const Variant *key = &E.key;
			Callable::CallError ce;
			Variant::construct(typed_key.variant_type, key_data[i++], &key, 1, ce);
			RETURN_IF_MSG(ce.error, vformat(R"(Unable to convert key from "%s" to "%s".)", Variant::get_type_name(key->get_type()), Variant::get_type_name(typed_key.variant_type)));
		}
	} else {
		RETURN_AFTER_ERROR_MSG(vformat(R"(Cannot assign contents of "Dictionary[%s, %s]" to "Dictionary[%s, %s].)", Variant::get_type_name(typed_key_source.variant_type), Variant::get_type_name(typed_value_source.variant_type),
				Variant::get_type_name(typed_key.variant_type), Variant::get_type_name(typed_value.variant_type)));
	}

	if (typed_value == typed_value_source || typed_value.variant_type == Variant::NIL || (typed_value_source.variant_type == Variant::OBJECT && typed_value.can_reference(typed_value_source))) {
		// From same to same or,
		// from anything to variants or,
		// from subclasses to base classes.
		int i = 0;
		for (const KeyValue<Variant, Variant> &E : in_dictionary._p->variant_map) {
			const Variant *value = &E.value;
			value_data[i++] = *value;
		}
	} else if (((typed_value_source.variant_type == Variant::NIL && typed_value.variant_type == Variant::OBJECT) || (typed_value_source.variant_type == Variant::OBJECT && typed_value_source.can_reference(typed_value)))) {
		// From variants to objects or,
		// from base classes to subclasses.
		int i = 0;
		for (const KeyValue<Variant, Variant> &E : in_dictionary._p->variant_map) {
			const Variant *value = &E.value;
			if (value->get_type() != Variant::NIL && (value->get_type() != Variant::OBJECT || !typed_value.validate_object(*value, "assign"))) {
				RETURN_AFTER_ERROR_MSG(vformat(R"(Unable to convert value at key "%s" from "%s" to "%s".)", key_data[i], Variant::get_type_name(value->get_type()), Variant::get_type_name(typed_value.variant_type)));
			}
			value_data[i++] = *value;
		}
	} else if (typed_value.variant_type == Variant::OBJECT || typed_value_source.variant_type == Variant::OBJECT) {
		RETURN_AFTER_ERROR_MSG(vformat(R"(Cannot assign contents of "Dictionary[%s, %s]" to "Dictionary[%s, %s]".)", Variant::get_type_name(typed_key_source.variant_type), Variant::get_type_name(typed_value_source.variant_type),
				Variant::get_type_name(typed_key.variant_type), Variant::get_type_name(typed_value.variant_type)));
	} else if (typed_value_source.variant_type == Variant::NIL && typed_value.variant_type != Variant::OBJECT) {
		// From variants to primitives.
		int i = 0;
		for (const KeyValue<Variant, Variant> &E : in_dictionary._p->variant_map) {
			const Variant *value = &E.value;
			if (value->get_type() == typed_value.variant_type) {
				value_data[i++] = *value;
				continue;
			}
			if (!Variant::can_convert_strict(value->get_type(), typed_value.variant_type)) {
				RETURN_AFTER_ERROR_MSG(vformat(R"(Unable to convert value at key "%s" from "%s" to "%s".)", key_data[i], Variant::get_type_name(value->get_type()), Variant::get_type_name(typed_value.variant_type)));
			}
			Callable::CallError ce;
			Variant::construct(typed_value.variant_type, value_data[i++], &value, 1, ce);
			RETURN_IF_MSG(ce.error, vformat(R"(Unable to convert value at key "%s" from "%s" to "%s".)", key_data[i - 1], Variant::get_type_name(value->get_type()), Variant::get_type_name(typed_value.variant_type)));
		}
	} else if (Variant::can_convert_strict(typed_value_source.variant_type, typed_value.variant_type)) {
		// From primitives to different convertible primitives.
		int i = 0;
		for (const KeyValue<Variant, Variant> &E : in_dictionary._p->variant_map) {
			const Variant *value = &E.value;
			Callable::CallError ce;
			Variant::construct(typed_value.variant_type, value_data[i++], &value, 1, ce);
			RETURN_IF_MSG(ce.error, vformat(R"(Unable to convert value at key "%s" from "%s" to "%s".)", key_data[i - 1], Variant::get_type_name(value->get_type()), Variant::get_type_name(typed_value.variant_type)));
		}
	} else {
		RETURN_AFTER_ERROR_MSG(vformat(R"(Cannot assign contents of "Dictionary[%s, %s]" to "Dictionary[%s, %s].)", Variant::get_type_name(typed_key_source.variant_type), Variant::get_type_name(typed_value_source.variant_type),
				Variant::get_type_name(typed_key.variant_type), Variant::get_type_name(typed_value.variant_type)));
	}

	for (int i = 0; i < size; i++) {
		variant_map.insert(key_data[i], value_data[i]);
	}

	_p->variant_map = std::move(variant_map);
}

const Variant *Dictionary::next(const Variant *in_key) const {
	if (in_key == nullptr) {
		// caller wants to get the first element
		if (_p->variant_map.begin()) {
			return &_p->variant_map.begin()->key;
		}
		return nullptr;
	}
	Variant tmpk;
	const Variant *key = _p->typed_key.validate(*in_key, tmpk, "next");
	RETURN_VALUE_IF_NULL(key, nullptr);

	HashMap<Variant, Variant, HashMapHasherDefault, StringLikeVariantComparator>::Iterator E = _p->variant_map.find(*key);

	if (!E) {
		return nullptr;
	}

	++E;

	if (E) {
		return &E->key;
	}

	return nullptr;
}

Dictionary Dictionary::duplicate(bool in_deep) const {
	return recursive_duplicate(in_deep, RESOURCE_DEEP_DUPLICATE_NONE, 0);
}

Dictionary Dictionary::duplicate_deep(ResourceDeepDuplicateMode in_deep_subresources_mode) const {
	return recursive_duplicate(true, in_deep_subresources_mode, 0);
}

void Dictionary::make_read_only() {
	if (_p->read_only == nullptr) {
		_p->read_only = heap_new(Variant);
	}
}
bool Dictionary::is_read_only() const {
	return _p->read_only != nullptr;
}

Dictionary Dictionary::recursive_duplicate(bool in_deep, ResourceDeepDuplicateMode in_deep_subresources_mode, int in_recursion_count) const {
	Dictionary n;
	n._p->typed_key = _p->typed_key;
	n._p->typed_value = _p->typed_value;

	if (in_recursion_count > MAX_RECURSION) {
		PRINT_ERROR("Max recursion reached");
		return n;
	}

	n.reserve(_p->variant_map.size());
	if (in_deep) {
		bool is_call_chain_end = in_recursion_count == 0;

		in_recursion_count++;
		for (const KeyValue<Variant, Variant> &E : _p->variant_map) {
			n[E.key.recursive_duplicate(true, in_deep_subresources_mode, in_recursion_count)] = E.value.recursive_duplicate(true, in_deep_subresources_mode, in_recursion_count);
		}

		// Variant::recursive_duplicate() may have created a remap cache by now.
		if (is_call_chain_end) {
			Resource::_teardown_duplicate_from_variant();
		}
	} else {
		for (const KeyValue<Variant, Variant> &E : _p->variant_map) {
			n[E.key] = E.value;
		}
	}

	return n;
}

void Dictionary::set_typed(const ContainerType &in_key_type, const ContainerType &in_value_type) {
	set_typed(in_key_type.variant_type, in_key_type.class_name, in_key_type.script, in_value_type.variant_type, in_value_type.class_name, in_value_type.script);
}

void Dictionary::set_typed(uint32_t in_key_type, const StringName &in_key_class_name, const Variant &in_key_script, uint32_t in_value_type, const StringName &in_value_class_name, const Variant &in_value_script) {
	RETURN_IF_MSG(_p->read_only, "Dictionary is in read-only state.");
	RETURN_IF_MSG(_p->variant_map.size() > 0, "Type can only be set when dictionary is empty.");
	RETURN_IF_MSG(_p->refcount.get() > 1, "Type can only be set when dictionary has no more than one user.");
	RETURN_IF_MSG(_p->typed_key.variant_type != Variant::NIL || _p->typed_value.variant_type != Variant::NIL, "Type can only be set once.");
	RETURN_IF_MSG((in_key_class_name != StringName() && in_key_type != Variant::OBJECT) || (in_value_class_name != StringName() && in_value_type != Variant::OBJECT), "Class names can only be set for type OBJECT.");
	Ref<Script> key_script = in_key_script;
	RETURN_IF_MSG(key_script.is_valid() && in_key_class_name == StringName(), "Script class can only be set together with base class name.");
	Ref<Script> value_script = in_value_script;
	RETURN_IF_MSG(value_script.is_valid() && in_value_class_name == StringName(), "Script class can only be set together with base class name.");

	_p->typed_key.variant_type = Variant::Type(in_key_type);
	_p->typed_key.class_name = in_key_class_name;
	_p->typed_key.script = key_script;
	_p->typed_key.where = "TypedDictionary.Key";

	_p->typed_value.variant_type = Variant::Type(in_value_type);
	_p->typed_value.class_name = in_value_class_name;
	_p->typed_value.script = value_script;
	_p->typed_value.where = "TypedDictionary.Value";
}

bool Dictionary::is_typed() const {
	return is_typed_key() || is_typed_value();
}

bool Dictionary::is_typed_key() const {
	return _p->typed_key.variant_type != Variant::NIL;
}

bool Dictionary::is_typed_value() const {
	return _p->typed_value.variant_type != Variant::NIL;
}

bool Dictionary::is_same_instance(const Dictionary &in_other) const {
	return _p == in_other._p;
}

bool Dictionary::is_same_typed(const Dictionary &in_other) const {
	return is_same_typed_key(in_other) && is_same_typed_value(in_other);
}

bool Dictionary::is_same_typed_key(const Dictionary &in_other) const {
	return _p->typed_key == in_other._p->typed_key;
}

bool Dictionary::is_same_typed_value(const Dictionary &in_other) const {
	return _p->typed_value == in_other._p->typed_value;
}

const ContainerType &Dictionary::get_key_type() const {
	return _p->typed_key;
}

const ContainerType &Dictionary::get_value_type() const {
	return _p->typed_value;
}

uint32_t Dictionary::get_typed_key_builtin() const {
	return _p->typed_key.variant_type;
}

uint32_t Dictionary::get_typed_value_builtin() const {
	return _p->typed_value.variant_type;
}

StringName Dictionary::get_typed_key_class_name() const {
	return _p->typed_key.class_name;
}

StringName Dictionary::get_typed_value_class_name() const {
	return _p->typed_value.class_name;
}

Variant Dictionary::get_typed_key_script() const {
	return _p->typed_key.script;
}

Variant Dictionary::get_typed_value_script() const {
	return _p->typed_value.script;
}

const ContainerTypeValidate &Dictionary::get_key_validator() const {
	return _p->typed_key;
}

const ContainerTypeValidate &Dictionary::get_value_validator() const {
	return _p->typed_value;
}

void Dictionary::operator=(const Dictionary &in_dictionary) {
	if (this == &in_dictionary) {
		return;
	}
	_ref(in_dictionary);
}

const void *Dictionary::id() const {
	return _p;
}

Dictionary::Dictionary(const Dictionary &in_base, const ContainerType &in_key_type, const ContainerType &in_value_type) {
	_p = heap_new(DictionaryPrivate);
	_p->refcount.init();
	set_typed(in_key_type, in_value_type);
	assign(in_base);
}

Dictionary::Dictionary(const Dictionary &in_base, uint32_t in_key_type, const StringName &in_key_class_name, const Variant &in_key_script, uint32_t in_value_type, const StringName &in_value_class_name, const Variant &in_value_script) {
	_p = heap_new(DictionaryPrivate);
	_p->refcount.init();
	set_typed(in_key_type, in_key_class_name, in_key_script, in_value_type, in_value_class_name, in_value_script);
	assign(in_base);
}

Dictionary::Dictionary(const Dictionary &in_from) {
	_p = nullptr;
	_ref(in_from);
}

Dictionary::Dictionary() {
	_p = heap_new(DictionaryPrivate);
	_p->refcount.init();
}

Dictionary::Dictionary(std::initializer_list<KeyValue<Variant, Variant>> in_init) {
	_p = heap_new(DictionaryPrivate);
	_p->refcount.init();

	for (const KeyValue<Variant, Variant> &E : in_init) {
		operator[](E.key) = E.value;
	}
}

Dictionary::~Dictionary() {
	_unref();
}
