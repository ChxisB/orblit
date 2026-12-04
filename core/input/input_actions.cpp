/**************************************************************************/
/*  input_actions.cpp                                                     */

// Actions: the names from the input map that the game asks about.
#include "core/config/engine.h"
#include "core/input/input.h"
#include "core/input/input_map.h"

// Prints why and returns false when the input map has no such action.
static bool _is_known_action(const StringName &in_action) {
	const InputMap *map = InputMap::get_singleton();
	RETURN_VALUE_IF_MSG(!map->has_action(in_action), false, map->suggest_actions(in_action));
	return true;
}

// Input can arrive part way through a physics tick, so physics code first sees
// the change on the next tick.
void Input::ActionEdge::record(ObjectID in_event_id) {
	event_id = in_event_id;
	physics_frame = Engine::get_singleton()->get_physics_frames() + 1;
	process_frame = Engine::get_singleton()->get_process_frames();
}

bool Input::ActionEdge::is_this_frame() const {
	const Engine *engine = Engine::get_singleton();
	if (engine->is_in_physics_frame()) {
		return physics_frame == engine->get_physics_frames();
	}
	return process_frame == engine->get_process_frames();
}

// The state a query may report. There is none while input is off, or when the
// query wants an exact match and the last event was not one.
const Input::ActionState *Input::_reportable_action(const StringName &in_action, bool in_exact) const {
	if (disable_input) {
		return nullptr;
	}
	const ActionState *state = action_states.getptr(in_action);
	return state && (!in_exact || state->exact) ? state : nullptr;
}

// The legacy setting also asks for the action to still be held, or released.
bool Input::_is_just_pressed(const ActionState &in_state) const {
	return (!legacy_just_pressed_behavior || in_state.cache.pressed) && in_state.pressed_edge.is_this_frame();
}

bool Input::_is_just_released(const ActionState &in_state) const {
	return (!legacy_just_pressed_behavior || !in_state.cache.pressed) && in_state.released_edge.is_this_frame();
}

bool Input::is_action_pressed(const StringName &in_action_arg, bool in_exact) const {
	if (!_is_known_action(in_action_arg)) {
		return false;
	}
	const ActionState *state = _reportable_action(in_action_arg, in_exact);
	return state && state->cache.pressed;
}

bool Input::is_action_just_pressed(const StringName &in_action_arg, bool in_exact) const {
	if (!_is_known_action(in_action_arg)) {
		return false;
	}
	const ActionState *state = _reportable_action(in_action_arg, in_exact);
	return state && _is_just_pressed(*state);
}

bool Input::is_action_just_released(const StringName &in_action_arg, bool in_exact) const {
	if (!_is_known_action(in_action_arg)) {
		return false;
	}
	const ActionState *state = _reportable_action(in_action_arg, in_exact);
	return state && _is_just_released(*state);
}

bool Input::is_action_just_pressed_by_event(const StringName &in_action_arg, RequiredParam<InputEvent> in_event, bool in_exact) const {
	if (!_is_known_action(in_action_arg)) {
		return false;
	}
	EXTRACT_PARAM_OR_FAIL_V(event, in_event, false);
	const ActionState *state = _reportable_action(in_action_arg, in_exact);
	return state && state->pressed_edge.event_id == event->get_origin_id() && _is_just_pressed(*state);
}

bool Input::is_action_just_released_by_event(const StringName &in_action_arg, RequiredParam<InputEvent> in_event, bool in_exact) const {
	if (!_is_known_action(in_action_arg)) {
		return false;
	}
	EXTRACT_PARAM_OR_FAIL_V(event, in_event, false);
	const ActionState *state = _reportable_action(in_action_arg, in_exact);
	return state && state->released_edge.event_id == event->get_origin_id() && _is_just_released(*state);
}

float Input::get_action_strength(const StringName &in_action_arg, bool in_exact) const {
	if (!_is_known_action(in_action_arg)) {
		return 0.0f;
	}
	const ActionState *state = _reportable_action(in_action_arg, in_exact);
	return state ? state->cache.strength : 0.0f;
}

float Input::get_action_raw_strength(const StringName &in_action_arg, bool in_exact) const {
	if (!_is_known_action(in_action_arg)) {
		return 0.0f;
	}
	const ActionState *state = _reportable_action(in_action_arg, in_exact);
	return state ? state->cache.raw_strength : 0.0f;
}

float Input::get_axis(const StringName &in_negative_action, const StringName &in_positive_action) const {
	return get_action_strength(in_positive_action) - get_action_strength(in_negative_action);
}

Vector2 Input::get_vector(const StringName &in_negative_x, const StringName &in_positive_x, const StringName &in_negative_y, const StringName &in_positive_y, float in_deadzone) const {
	const Vector2 vector(
			get_action_raw_strength(in_positive_x) - get_action_raw_strength(in_negative_x),
			get_action_raw_strength(in_positive_y) - get_action_raw_strength(in_negative_y));

	// A negative deadzone asks for the average of the four actions.
	if (in_deadzone < 0.0f) {
		InputMap *map = InputMap::get_singleton();
		in_deadzone = 0.25 * (map->action_get_deadzone(in_positive_x) + map->action_get_deadzone(in_negative_x) + map->action_get_deadzone(in_positive_y) + map->action_get_deadzone(in_negative_y));
	}

	// The deadzone and the limit are circles, and the length between them is
	// stretched to run from 0 to 1.
	const float length = vector.length();
	if (length <= in_deadzone) {
		return Vector2();
	}
	if (length > 1.0f) {
		return vector / length;
	}
	return vector * (Math::inverse_lerp(in_deadzone, 1.0f, length) / length);
}

void Input::action_press(const StringName &in_action_arg, float in_strength) {
	if (!_is_known_action(in_action_arg)) {
		return;
	}
	ActionState &state = action_states[in_action_arg];
	if (!state.cache.pressed) {
		state.pressed_edge.record(ObjectID());
	}
	state.exact = true;
	state.api_pressed = true;
	state.api_strength = CLAMP(in_strength, 0.0f, 1.0f);
	_update_action_cache(in_action_arg, state);
}

void Input::action_release(const StringName &in_action_arg) {
	if (!_is_known_action(in_action_arg)) {
		return;
	}
	ActionState &state = action_states[in_action_arg];
	state.cache = ActionState::ActionStateCache();
	state.released_edge.record(ObjectID());
	state.device_states.clear();
	state.exact = true;
	state.api_pressed = false;
	state.api_strength = 0.0;
}

// The events mapped to the action, plus one slot for InputEventAction.
int Input::_action_slot_count(const StringName &in_action) {
	return MIN(InputMap::get_singleton()->action_get_events(in_action)->size() + 1, int(MAX_EVENT));
}

// Sums up every device and event, so queries read one value.
void Input::_update_action_cache(const StringName &in_action_name, ActionState &out_action_state) {
	ActionState::ActionStateCache cache;
	const int slots = _action_slot_count(in_action_name);
	for (const KeyValue<int, ActionState::DeviceState> &device : out_action_state.device_states) {
		for (int i = 0; i < slots; i++) {
			cache.pressed = cache.pressed || device.value.pressed[i];
			cache.strength = MAX(cache.strength, device.value.strength[i]);
			cache.raw_strength = MAX(cache.raw_strength, device.value.raw_strength[i]);
		}
	}
	if (out_action_state.api_pressed) {
		cache.pressed = true;
		cache.strength = MAX(cache.strength, out_action_state.api_strength);
		cache.raw_strength = MAX(cache.raw_strength, out_action_state.api_strength);
	}
	out_action_state.cache = cache;
}
