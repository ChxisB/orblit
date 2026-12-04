/**************************************************************************/
/*  signal_watcher.cpp                                                    */

#include "signal_watcher.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"

void SignalWatcher::_add_signal_entry(const Array &in_args, const String &in_name_arg) {
	if (!_signals.has(in_name_arg)) {
		_signals[in_name_arg] = Array();
	}
	_signals[in_name_arg].push_back(in_args);
}

void SignalWatcher::_signal_callback_zero(const String &in_name_arg) {
	Array args;
	_add_signal_entry(args, in_name_arg);
}

void SignalWatcher::_signal_callback_one(Variant in_arg1, const String &in_name_arg) {
	Array args = { in_arg1 };
	_add_signal_entry(args, in_name_arg);
}

void SignalWatcher::_signal_callback_two(Variant in_arg1, Variant in_arg2, const String &in_name_arg) {
	Array args = { in_arg1, in_arg2 };
	_add_signal_entry(args, in_name_arg);
}

void SignalWatcher::_signal_callback_three(Variant in_arg1, Variant in_arg2, Variant in_arg3, const String &in_name_arg) {
	Array args = { in_arg1, in_arg2, in_arg3 };
	_add_signal_entry(args, in_name_arg);
}

void SignalWatcher::watch_signal(Object *in_object, const String &in_signal) {
	MethodInfo method_info;
	ClassRegistry::get_signal(in_object->get_class(), in_signal, &method_info);
	switch (method_info.arguments.size()) {
		case 0: {
			in_object->connect(in_signal, member_callable(this, &SignalWatcher::_signal_callback_zero).bind(in_signal));
		} break;
		case 1: {
			in_object->connect(in_signal, member_callable(this, &SignalWatcher::_signal_callback_one).bind(in_signal));
		} break;
		case 2: {
			in_object->connect(in_signal, member_callable(this, &SignalWatcher::_signal_callback_two).bind(in_signal));
		} break;
		case 3: {
			in_object->connect(in_signal, member_callable(this, &SignalWatcher::_signal_callback_three).bind(in_signal));
		} break;
		default: {
			MESSAGE("Signal ", in_signal, " arg count not supported.");
		} break;
	}
}

void SignalWatcher::unwatch_signal(Object *in_object, const String &in_signal) {
	MethodInfo method_info;
	ClassRegistry::get_signal(in_object->get_class(), in_signal, &method_info);
	switch (method_info.arguments.size()) {
		case 0: {
			in_object->disconnect(in_signal, member_callable(this, &SignalWatcher::_signal_callback_zero));
		} break;
		case 1: {
			in_object->disconnect(in_signal, member_callable(this, &SignalWatcher::_signal_callback_one));
		} break;
		case 2: {
			in_object->disconnect(in_signal, member_callable(this, &SignalWatcher::_signal_callback_two));
		} break;
		case 3: {
			in_object->disconnect(in_signal, member_callable(this, &SignalWatcher::_signal_callback_three));
		} break;
		default: {
			MESSAGE("Signal ", in_signal, " arg count not supported.");
		} break;
	}
}

bool SignalWatcher::check(const String &in_name_arg, const Array &in_args) {
	if (!_signals.has(in_name_arg)) {
		MESSAGE("Signal ", in_name_arg, " not emitted");
		return false;
	}

	if (in_args.size() != _signals[in_name_arg].size()) {
		MESSAGE("Signal has " << _signals[in_name_arg] << " expected " << in_args);
		discard_signal(in_name_arg);
		return false;
	}

	bool match = true;
	for (int i = 0; i < in_args.size(); i++) {
		if (((Array)in_args[i]).size() != ((Array)_signals[in_name_arg][i]).size()) {
			MESSAGE("Signal has " << _signals[in_name_arg][i] << " expected " << in_args[i]);
			match = false;
			continue;
		}

		for (int j = 0; j < ((Array)in_args[i]).size(); j++) {
			if (((Array)in_args[i])[j] != ((Array)_signals[in_name_arg][i])[j]) {
				MESSAGE("Signal has " << _signals[in_name_arg][i] << " expected " << in_args[i]);
				match = false;
				break;
			}
		}
	}

	discard_signal(in_name_arg);
	return match;
}

bool SignalWatcher::check_false(const String &in_name_arg) {
	bool has = _signals.has(in_name_arg);
	if (has) {
		MESSAGE("Signal has " << _signals[in_name_arg] << " expected none.");
	}
	discard_signal(in_name_arg);
	return !has;
}

void SignalWatcher::discard_signal(const String &in_name_arg) {
	if (_signals.has(in_name_arg)) {
		_signals.erase(in_name_arg);
	}
}

void SignalWatcher::_clear_signals() {
	_signals.clear();
}

SignalWatcher::SignalWatcher() {
	RETURN_IF_MSG(singleton, "Singleton in SignalWatcher already exists.");
	singleton = this;
}

SignalWatcher::~SignalWatcher() {
	if (this == singleton) {
		singleton = nullptr;
	}
}
