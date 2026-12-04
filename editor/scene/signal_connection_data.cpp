/**************************************************************************/
/*  signal_connection_data.cpp                                            */

#include "signal_connection_data.h"

#include "core/variant/callable_bind.h"

SignalConnectionData::SignalConnectionData(const Object::Connection &in_connection) :
		source(in_connection.signal.get_object()),
		target(in_connection.callable.get_object()),
		signal(in_connection.signal.get_name()),
		flags(in_connection.flags) {
	const Callable &wired = in_connection.callable;
	method = (wired.is_custom() ? _unwrap(wired.get_custom()) : wired).get_method();
}

Callable SignalConnectionData::_unwrap(CallableCustom *in_wrapper) {
	if (CallableCustomBind *bound = dynamic_cast<CallableCustomBind *>(in_wrapper)) {
		binds = bound->get_binds();
		unbinds = bound->get_unbound_arguments_count();
		return bound->get_callable();
	}
	if (CallableCustomUnbind *unbound = dynamic_cast<CallableCustomUnbind *>(in_wrapper)) {
		unbound->get_bound_arguments(binds);
		unbinds = unbound->get_unbinds();
		return unbound->get_callable();
	}
	// Other custom callables have no method name to show.
	return Callable();
}

Callable SignalConnectionData::get_callable() const {
	Callable callable(target, method);

	if (!binds.is_empty()) {
		LocalVector<const Variant *> arguments;
		arguments.resize(binds.size());
		for (int i = 0; i < binds.size(); i++) {
			arguments[i] = &binds[i];
		}
		callable = callable.bindp(arguments.ptr(), binds.size());
	}

	return unbinds > 0 ? callable.unbind(unbinds) : callable;
}
