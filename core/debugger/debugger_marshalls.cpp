/**************************************************************************/
/*  debugger_marshalls.cpp                                                */

#include "debugger_marshalls.h"

#include "core/io/marshalls.h"

#define CHECK_SIZE(arr, expected, what) RETURN_VALUE_IF_MSG((uint32_t)arr.size() < (uint32_t)(expected), false, String("Malformed ") + what + " message from script debugger, message too short. Expected size: " + itos(expected) + ", actual size: " + itos(arr.size()))
#define CHECK_END(arr, expected, what) RETURN_VALUE_IF_MSG((uint32_t)arr.size() > (uint32_t)expected, false, String("Malformed ") + what + " message from script debugger, message too long. Expected size: " + itos(expected) + ", actual size: " + itos(arr.size()))

Array DebuggerMarshalls::ScriptStackDump::serialize() {
	Array arr = { frames.size() * 3 };
	for (const ScriptLanguage::StackInfo &frame : frames) {
		arr.push_back(frame.file);
		arr.push_back(frame.line);
		arr.push_back(frame.func);
	}
	return arr;
}

bool DebuggerMarshalls::ScriptStackDump::deserialize(const Array &in_arr) {
	CHECK_SIZE(in_arr, 1, "ScriptStackDump");
	uint32_t size = in_arr[0];
	CHECK_SIZE(in_arr, size, "ScriptStackDump");
	int idx = 1;
	for (uint32_t i = 0; i < size / 3; i++) {
		ScriptLanguage::StackInfo sf;
		sf.file = in_arr[idx];
		sf.line = in_arr[idx + 1];
		sf.func = in_arr[idx + 2];
		frames.push_back(sf);
		idx += 3;
	}
	CHECK_END(in_arr, idx, "ScriptStackDump");
	return true;
}

Array DebuggerMarshalls::ScriptStackVariable::serialize(int in_max_size) {
	Array arr = { name, type, value.get_type() };

	Variant var = value;
	if (value.get_type() == Variant::OBJECT && value.get_validated_object() == nullptr) {
		var = Variant();
	}

	int len = 0;
	Error err = encode_variant(var, nullptr, len, false);
	if (err != OK) {
		PRINT_ERROR("Failed to encode variant.");
	}

	if (len > in_max_size) {
		arr.push_back(Variant());
	} else {
		arr.push_back(var);
	}

	arr.push_back(type_hint);

	return arr;
}

bool DebuggerMarshalls::ScriptStackVariable::deserialize(const Array &in_arr) {
	CHECK_SIZE(in_arr, 5, "ScriptStackVariable");
	name = in_arr[0];
	type = in_arr[1];
	var_type = in_arr[2];
	value = in_arr[3];
	type_hint = in_arr[4];
	CHECK_END(in_arr, 5, "ScriptStackVariable");
	return true;
}

Array DebuggerMarshalls::OutputError::serialize() {
	unsigned int size = callstack.size();
	Array arr = {
		hr,
		min,
		sec, msec,
		source_file,
		source_func,
		source_line,
		error,
		error_descr,
		warning,
		size * 3
	};
	const ScriptLanguage::StackInfo *r = callstack.ptr();
	for (int i = 0; i < callstack.size(); i++) {
		arr.push_back(r[i].file);
		arr.push_back(r[i].func);
		arr.push_back(r[i].line);
	}
	return arr;
}

bool DebuggerMarshalls::OutputError::deserialize(const Array &in_arr) {
	CHECK_SIZE(in_arr, 11, "OutputError");
	hr = in_arr[0];
	min = in_arr[1];
	sec = in_arr[2];
	msec = in_arr[3];
	source_file = in_arr[4];
	source_func = in_arr[5];
	source_line = in_arr[6];
	error = in_arr[7];
	error_descr = in_arr[8];
	warning = in_arr[9];
	unsigned int stack_size = in_arr[10];
	CHECK_SIZE(in_arr, stack_size, "OutputError");
	int idx = 11;
	callstack.resize(stack_size / 3);
	ScriptLanguage::StackInfo *w = callstack.ptrw();
	for (unsigned int i = 0; i < stack_size / 3; i++) {
		w[i].file = in_arr[idx];
		w[i].func = in_arr[idx + 1];
		w[i].line = in_arr[idx + 2];
		idx += 3;
	}
	CHECK_END(in_arr, idx, "OutputError");
	return true;
}

Array DebuggerMarshalls::serialize_key_shortcut(const Ref<Shortcut> &in_shortcut) {
	RETURN_VALUE_IF(in_shortcut.is_null(), Array());
	Array keys;
	for (const Ref<InputEvent> ev : in_shortcut->get_events()) {
		const Ref<InputEventKey> kev = ev;
		CONTINUE_IF(kev.is_null());
		if (kev->get_physical_keycode() != Key::NONE) {
			keys.push_back(true);
			keys.push_back(kev->get_physical_keycode_with_modifiers());
		} else {
			keys.push_back(false);
			keys.push_back(kev->get_keycode_with_modifiers());
		}
	}
	return keys;
}

Ref<Shortcut> DebuggerMarshalls::deserialize_key_shortcut(const Array &in_keys) {
	Array key_events;
	RETURN_VALUE_IF(in_keys.size() % 2 != 0, Ref<Shortcut>());
	for (int i = 0; i < in_keys.size(); i += 2) {
		CONTINUE_IF(in_keys[i].get_type() != Variant::BOOL);
		CONTINUE_IF(in_keys[i + 1].get_type() != Variant::INT);
		key_events.push_back(InputEventKey::create_reference((Key)in_keys[i + 1].operator int(), in_keys[i].operator bool()));
	}
	if (key_events.is_empty()) {
		return Ref<Shortcut>();
	}
	Ref<Shortcut> shortcut;
	shortcut.instantiate();
	shortcut->set_events(key_events);
	return shortcut;
}

String DebuggerMarshalls::parse_type_from_variant(const Variant &in_variant) {
	String name;

	if (in_variant.get_type() == Variant::OBJECT) {
		const Object *obj = in_variant.get_validated_object();
		if (obj) {
			const ScriptInstance *script_instance = obj->get_script_instance();

			if (script_instance) {
				Ref<Script> script(script_instance->get_script());
				if (script.is_valid()) {
					name = script->get_global_name();
				}
			}

			if (name.is_empty()) {
				return obj->get_class();
			}
		}
	}

	return name;
}
