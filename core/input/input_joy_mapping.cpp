/**************************************************************************/
/*  input_joy_mapping.cpp                                                 */

// Controller mappings: text in the SDL game controller format that says which
// raw button, axis or hat of a joypad stands for which one the game sees.
#include "core/input/input.h"

// The names mappings use, in JoyButton and JoyAxis order.
static const char *_joy_buttons[(size_t)JoyButton::SDL_MAX] = {
	"a",
	"b",
	"x",
	"y",
	"back",
	"guide",
	"start",
	"leftstick",
	"rightstick",
	"leftshoulder",
	"rightshoulder",
	"dpup",
	"dpdown",
	"dpleft",
	"dpright",
	"misc1",
	"paddle1",
	"paddle2",
	"paddle3",
	"paddle4",
	"touchpad",
	"misc2",
	"misc3",
	"misc4",
	"misc5",
	"misc6",
};

static const char *_joy_axes[(size_t)JoyAxis::SDL_MAX] = {
	"leftx",
	"lefty",
	"rightx",
	"righty",
	"lefttrigger",
	"righttrigger",
};

// Returns -1 when the name is not listed, which is the INVALID button and axis.
template <size_t N>
static int _index_of(const char *const (&in_names)[N], const String &in_name) {
	for (int i = 0; i < (int)N; i++) {
		if (in_name == in_names[i]) {
			return i;
		}
	}
	return -1;
}

// Takes a leading + or - off, which picks one half of an axis. Returns 1 or -1
// for the half, or 0 for the whole axis.
static int _take_half(String &io_text) {
	const int half = io_text[0] == '+' ? 1 : (io_text[0] == '-' ? -1 : 0);
	if (half != 0) {
		io_text = io_text.substr(1);
	}
	return half;
}

// Reads the side the game sees, such as "leftx", "-lefty" or "dpup".
bool Input::_try_parse_target(const String &in_target, const String &in_entry, const String &in_mapping, JoyBinding &r_binding) {
	String name = in_target;
	const bool is_signed = name[0] == '+' || name[0] == '-';
	RETURN_VALUE_IF_MSG(is_signed && name.length() < 2, false, vformat("Invalid output entry \"%s\" in mapping:\n%s", in_entry, in_mapping));
	const JoyAxisRange range = JoyAxisRange(_take_half(name));

	const int button = _index_of(_joy_buttons, name);
	const int axis = _index_of(_joy_axes, name);
	if (button == -1 && axis == -1) {
		print_verbose(vformat("Unrecognized output string \"%s\" in mapping:\n%s", name, in_mapping));
		return false;
	}
	RETURN_VALUE_IF_MSG(button != -1 && axis != -1, false, vformat("Output string \"%s\" matched both button and axis in mapping:\n%s", name, in_mapping));

	if (button != -1) {
		r_binding.outputType = TYPE_BUTTON;
		r_binding.output.button = JoyButton(button);
	} else {
		r_binding.outputType = TYPE_AXIS;
		r_binding.output.axis.axis = JoyAxis(axis);
		r_binding.output.axis.range = range;
	}
	return true;
}

// Reads the side the joypad reports, such as "b3", "+a1~" or "h0.4".
bool Input::_try_parse_source(const String &in_source, const String &in_mapping, JoyBinding &r_binding) {
	String text = in_source;
	const JoyAxisRange range = JoyAxisRange(_take_half(text));
	const bool invert = text.ends_with("~");
	if (invert) {
		text = text.left(text.length() - 1);
	}

	switch (text[0]) {
		case 'b':
			r_binding.inputType = TYPE_BUTTON;
			r_binding.input.button = (JoyButton)text.substr(1).to_int();
			return true;
		case 'a':
			r_binding.inputType = TYPE_AXIS;
			r_binding.input.axis.axis = (JoyAxis)text.substr(1).to_int();
			r_binding.input.axis.range = range;
			r_binding.input.axis.invert = invert;
			return true;
		case 'h':
			RETURN_VALUE_IF_MSG(text.length() != 4 || text[2] != '.', false, vformat("Invalid hat input \"%s\" in mapping:\n%s", text, in_mapping));
			r_binding.inputType = TYPE_HAT;
			r_binding.input.hat.hat = (HatDir)text.substr(1, 1).to_int();
			r_binding.input.hat.hat_mask = static_cast<HatMask>(text.substr(3).to_int());
			return true;
		default:
			RETURN_VALUE_AFTER_ERROR_MSG(false, vformat("Unrecognized input string \"%s\" in mapping:\n%s", text, in_mapping));
	}
}

// One "target:source" entry of a mapping.
bool Input::_try_parse_binding(const String &in_entry, const String &in_mapping, JoyBinding &r_binding) {
	const String target = in_entry.get_slicec(':', 0).remove_char(' ');
	const String source = in_entry.get_slicec(':', 1).remove_char(' ');
	// Empty entries and the "platform" and "hint" fields bind nothing.
	if (target.is_empty() || source.length() < 2 || target == "platform" || target == "hint") {
		return false;
	}
	return _try_parse_target(target, in_entry, in_mapping, r_binding) && _try_parse_source(source, in_mapping, r_binding);
}

// A mapping is "guid,name,entry,entry,...".
void Input::parse_mapping(const String &in_mapping) {
	_THREAD_SAFE_METHOD_
	const Vector<String> entries = in_mapping.split(",");
	if (entries.size() < 2) {
		return;
	}
	JoyDeviceMapping mapping;
	mapping.uid = entries[0];
	mapping.name = entries[1];
	for (int i = 2; i < entries.size(); i++) {
		JoyBinding binding;
		if (_try_parse_binding(entries[i], in_mapping, binding)) {
			mapping.bindings.push_back(binding);
		}
	}
	map_db.push_back(mapping);
}

void Input::add_joy_mapping(const String &in_mapping, bool in_update_existing) {
	parse_mapping(in_mapping);
	if (!in_update_existing) {
		return;
	}
	const String uid = in_mapping.get_slicec(',', 0);
	for (KeyValue<int, Joypad> &joypad : joy_names) {
		if (joypad.value.uid == uid) {
			_set_joypad_mapping(joypad.value, map_db.size() - 1);
		}
	}
}

// Where an index points once the listed ones are gone, or -1 if it was one.
static int _index_after_removal(int in_index, const LocalVector<int> &in_removed) {
	int below = 0;
	for (int removed : in_removed) {
		if (removed == in_index) {
			return -1;
		}
		below += removed < in_index;
	}
	return in_index - below;
}

void Input::remove_joy_mapping(const String &in_guid) {
	// One GUID can be listed more than once. Positions, lowest first.
	LocalVector<int> removed;
	for (int i = 0; i < map_db.size(); i++) {
		if (map_db[i].uid == in_guid) {
			removed.push_back(i);
		}
	}
	if (removed.is_empty()) {
		return;
	}
	for (int i = removed.size() - 1; i >= 0; i--) {
		map_db.remove_at(removed[i]);
	}

	const bool lost_fallback = removed.has(fallback_mapping);
	fallback_mapping = _index_after_removal(fallback_mapping, removed);
	if (lost_fallback) {
		PRINT_WARNING_ONCE(vformat("Removed fallback joypad input mapping \"%s\". This could lead to joypads not working as intended.", in_guid));
	}

	for (KeyValue<int, Joypad> &joypad : joy_names) {
		if (joypad.value.mapping < removed[0]) {
			continue;
		}
		// A joypad that lost its mapping takes the fallback, if there is one.
		const int index = _index_after_removal(joypad.value.mapping, removed);
		_set_joypad_mapping(joypad.value, index == -1 ? fallback_mapping : index);
	}
}

// The first mapping for a GUID, or -1.
int Input::_find_mapping(const String &in_uid) const {
	for (int i = 0; i < map_db.size(); i++) {
		if (map_db[i].uid == in_uid) {
			return i;
		}
	}
	return -1;
}

void Input::set_fallback_mapping(const String &in_guid) {
	const int listed = _find_mapping(in_guid);
	if (listed != -1) {
		fallback_mapping = listed;
	}
}

void Input::_set_joypad_mapping(Joypad &in_js, int in_map_index) {
	// The mapping's name is the better one. A fallback mapping does not name the
	// joypad, and on Windows it would give XInput devices a collective name.
	if (in_map_index != fallback_mapping && in_map_index >= 0 && in_map_index < map_db.size() && in_js.uid != "__XINPUT_DEVICE__") {
		in_js.name = map_db[in_map_index].name;
	}
	in_js.mapping = in_map_index;
}

Input::JoyEvent Input::_get_mapped_button_event(const JoyDeviceMapping &in_mapping, JoyButton in_button) {
	for (const JoyBinding &binding : in_mapping.bindings) {
		if (binding.inputType != TYPE_BUTTON || binding.input.button != in_button) {
			continue;
		}
		if (binding.outputType == TYPE_BUTTON) {
			return { TYPE_BUTTON, (int)binding.output.button, 0 };
		}
		return { TYPE_AXIS, (int)binding.output.axis.axis, binding.pushed_value() };
	}
	return JoyEvent();
}

// Ranges are 1 and -1 for one half of an axis, and 0 for the whole of it.
static bool _is_in_range(int in_range, float in_value) {
	if (in_range == 0) {
		return true;
	}
	return in_range > 0 ? in_value >= 0 : in_value < 0;
}

// Where the value sits within its range, from 0 to 1.
static float _position_in_range(int in_range, float in_value) {
	if (in_range > 0) {
		return in_value;
	}
	return in_range < 0 ? in_value + 1 : (in_value + 1) / 2;
}

// The axis value at that position of another range.
static float _value_in_range(int in_range, float in_position) {
	if (in_range > 0) {
		return in_position;
	}
	return in_range < 0 ? in_position - 1 : in_position * 2 - 1;
}

// How far an axis pushes the button it is mapped to. A whole axis counts from
// its middle.
static float _button_push(int in_range, float in_position) {
	if (in_range > 0) {
		return in_position;
	}
	return in_range < 0 ? 1 - in_position : in_position * 2 - 1;
}

Input::JoyEvent Input::_get_mapped_axis_event(const JoyDeviceMapping &in_mapping, JoyAxis in_axis, float in_value, JoyAxisRange &out_range_arg) {
	for (const JoyBinding &binding : in_mapping.bindings) {
		if (binding.inputType != TYPE_AXIS || binding.input.axis.axis != in_axis) {
			continue;
		}
		const JoyAxisRange range = binding.input.axis.range;
		const float value = binding.input.axis.invert ? -in_value : in_value;
		if (!_is_in_range(range, value)) {
			continue;
		}
		const float position = _position_in_range(range, value);
		if (binding.outputType == TYPE_BUTTON) {
			return { TYPE_BUTTON, (int)binding.output.button, _button_push(range, position) };
		}
		out_range_arg = binding.output.axis.range;
		const float mapped = out_range_arg == range ? value : _value_in_range(out_range_arg, position);
		return { TYPE_AXIS, (int)binding.output.axis.axis, mapped };
	}
	return JoyEvent();
}

static int _hat_direction(HatMask in_mask) {
	switch (in_mask) {
		case HatMask::UP:
			return (int)HatDir::UP;
		case HatMask::RIGHT:
			return (int)HatDir::RIGHT;
		case HatMask::DOWN:
			return (int)HatDir::DOWN;
		case HatMask::LEFT:
			return (int)HatDir::LEFT;
		default:
			return -1;
	}
}

void Input::_get_mapped_hat_events(const JoyDeviceMapping &in_mapping, HatDir in_hat, JoyEvent out_events[(size_t)HatDir::MAX]) {
	for (const JoyBinding &binding : in_mapping.bindings) {
		if (binding.inputType != TYPE_HAT || binding.input.hat.hat != in_hat) {
			continue;
		}
		const int direction = _hat_direction(binding.input.hat.hat_mask);
		if (direction == -1) {
			PRINT_ERROR_ONCE("Joypad button mapping error.");
			continue;
		}
		JoyEvent &event = out_events[direction];
		event.type = binding.outputType;
		if (binding.outputType == TYPE_BUTTON) {
			event.index = (int)binding.output.button;
		} else {
			event.index = (int)binding.output.axis.axis;
			event.value = binding.pushed_value();
		}
	}
}
