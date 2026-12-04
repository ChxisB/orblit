/**************************************************************************/
/*  variant_callable.h                                                    */

#pragma once

#include "core/variant/callable.h"
#include "core/variant/variant.h"

class VariantCallable : public CallableCustom {
	Variant variant;
	StringName method;
	uint32_t h = 0;

	static bool compare_equal(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg);
	static bool compare_less(const CallableCustom *in_a_arg, const CallableCustom *in_b_arg);

public:
	uint32_t hash() const override;
	String get_as_text() const override;
	CompareEqualFunc get_compare_equal_func() const override;
	CompareLessFunc get_compare_less_func() const override;
	bool is_valid() const override;
	StringName get_method() const override;
	ObjectID get_object() const override;
	int get_argument_count(bool &out_is_valid) const override;
	void call(const Variant **in_arguments, int in_argcount, Variant &out_return_value, Callable::CallError &out_call_error) const override;

	VariantCallable(const Variant &in_variant, const StringName &in_method);
};
