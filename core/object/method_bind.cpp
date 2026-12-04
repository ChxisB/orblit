/**************************************************************************/
/*  method_bind.cpp                                                       */

#include "method_bind.h"

#include "core/object/object.h"

uint32_t MethodBind::get_hash() const {
	MethodInfo mi;
	mi.return_val = get_return_info();
	mi.flags = get_hint_flags();
	for (int i = 0; i < get_argument_count(); i++) {
		mi.arguments.push_back(get_argument_info(i));
	}
	mi.default_arguments = default_arguments;

	return mi.get_method_hash();
}

PropertyInfo MethodBind::get_argument_info(int in_argument) const {
	RETURN_VALUE_IF_BAD_INDEX(in_argument, get_argument_count(), PropertyInfo());

	PropertyInfo info = _gen_argument_type_info(in_argument);
#ifdef DEBUG_ENABLED
	if (info.name.is_empty()) {
		info.name = in_argument < arg_names.size() ? String(arg_names[in_argument]) : String("_unnamed_arg" + itos(in_argument));
	}
#endif // DEBUG_ENABLED
	return info;
}

PropertyInfo MethodBind::get_return_info() const {
	return _gen_argument_type_info(-1);
}

void MethodBind::_set_const(bool in_const) {
	_const = in_const;
}

void MethodBind::_set_static(bool in_static) {
	_static = in_static;
}

void MethodBind::_set_returns(bool in_returns) {
	_returns = in_returns;
}

StringName MethodBind::get_name() const {
	return name;
}

void MethodBind::set_name(const StringName &in_name_arg) {
	name = in_name_arg;
}

#ifdef DEBUG_ENABLED
void MethodBind::set_argument_names(const Vector<StringName> &in_names) {
	arg_names = in_names;
}

Vector<StringName> MethodBind::get_argument_names() const {
	return arg_names;
}

#endif // DEBUG_ENABLED

void MethodBind::set_default_arguments(const Vector<Variant> &in_defargs) {
	default_arguments = in_defargs;
	default_argument_count = default_arguments.size();
}

void MethodBind::_generate_argument_types(int in_count) {
	set_argument_count(in_count);

	Variant::Type *argt = heap_new_array(Variant::Type, in_count + 1);
	argt[0] = _gen_argument_type(-1); // return type

	for (int i = 0; i < in_count; i++) {
		argt[i + 1] = _gen_argument_type(i);
	}

	argument_types = argt;
}

MethodBind::MethodBind() {
	static int last_id = 0;
	method_id = last_id++;
}

MethodBind::~MethodBind() {
	if (argument_types) {
		heap_delete_array(argument_types);
	}
}
