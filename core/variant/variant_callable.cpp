/**************************************************************************/
/*  variant_callable.cpp                                                  */

#include "variant_callable.h"

#include "core/containers/hashfuncs.h"

bool VariantCallable::compare_equal(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg) {
	const VariantCallable *a = static_cast<const VariantCallable *>(in_a_arg);
	const VariantCallable *b = static_cast<const VariantCallable *>(in_b_arg);
	// The hash covers an array or dictionary by its items, so two separate ones with the same items
	// share a hash. A callable belongs to one container, so identity decides. This stays out of
	// compare_less, which has no order that tells two such containers apart.
	return a->hash() == b->hash() && a->method == b->method && a->variant.identity_compare(b->variant);
}

bool VariantCallable::compare_less(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg) {
	return in_a_arg->hash() < in_b_arg->hash();
}

uint32_t VariantCallable::hash() const {
	return h;
}

String VariantCallable::get_as_text() const {
	return vformat("%s::%s", Variant::get_type_name(variant.get_type()), method);
}

CallableCustom::CompareEqualFunc VariantCallable::get_compare_equal_func() const {
	return compare_equal;
}

CallableCustom::CompareLessFunc VariantCallable::get_compare_less_func() const {
	return compare_less;
}

bool VariantCallable::is_valid() const {
	return Variant::has_builtin_method(variant.get_type(), method);
}

StringName VariantCallable::get_method() const {
	return method;
}

ObjectID VariantCallable::get_object() const {
	return ObjectID();
}

int VariantCallable::get_argument_count(bool &out_is_valid) const {
	if (!Variant::has_builtin_method(variant.get_type(), method)) {
		out_is_valid = false;
		return 0;
	}
	out_is_valid = true;
	return Variant::get_builtin_method_argument_count(variant.get_type(), method);
}

void VariantCallable::call(const Variant **in_arguments, int in_argcount, Variant &out_return_value, Callable::CallError &out_call_error) const {
	Variant v = variant;
	v.callp(method, in_arguments, in_argcount, out_return_value, out_call_error);
}

VariantCallable::VariantCallable(const Variant &in_variant, const StringName &in_method) {
	variant = in_variant;
	method = in_method;
	h = variant.hash();
	h = hash_murmur3_one_64(Variant::get_builtin_method_hash(variant.get_type(), method), h);
}
