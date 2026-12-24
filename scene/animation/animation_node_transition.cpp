/**************************************************************************/
/*  animation_node_transition.cpp                                         */

#include "core/object/class_registry.h"
#include "scene/animation/animation_blend_tree.h"
#include "scene/animation/animation_node_defaults.h"
#include "scene/resources/animation.h"

// The instance's state as the frame began, moved forward as the frame runs.
struct AnimationNodeTransition::Step {
	ProcessState &process_state;
	AnimationNodeInstance &instance;
	const AnimationMixer::PlaybackInfo &playback_info;
	bool test_only = false;

	int current = -1;
	int previous = -1;
	double fading = 0.0; // Time left of the cross fade.
	bool switched = false;
	bool restart = false;
	bool clear_fade = false;
};

// Per input properties are named "input_<index>/<field>".
static bool animation_transition_split_path(const String &in_path, int &out_which, String &out_field) {
	if (!in_path.begins_with("input_")) {
		return false;
	}
	out_which = static_cast<int>(in_path.get_slicec('/', 0).get_slicec('_', 1).to_int());
	out_field = in_path.get_slicec('/', 1);
	return true;
}

bool AnimationNodeTransition::_set(const StringName &in_path, const Variant &in_value) {
	int which = 0;
	String field;
	if (!animation_transition_split_path(in_path, which, field)) {
		return false;
	}
	// Loading names the inputs in order, so the one past the end is new.
	if (which == get_input_count() && field == "name") {
		return add_input(in_value);
	}
	RETURN_VALUE_IF_BAD_INDEX(which, get_input_count(), false);

	if (field == "name") {
		set_input_name(which, in_value);
	} else if (field == "auto_advance") {
		set_input_as_auto_advance(which, in_value);
	} else if (field == "break_loop_at_end") {
		set_input_break_loop_at_end(which, in_value);
	} else if (field == "reset") {
		set_input_reset(which, in_value);
	} else {
		return false;
	}
	return true;
}

bool AnimationNodeTransition::_get(const StringName &in_path, Variant &out_ret) const {
	int which = 0;
	String field;
	if (!animation_transition_split_path(in_path, which, field)) {
		return false;
	}
	RETURN_VALUE_IF_BAD_INDEX(which, get_input_count(), false);

	if (field == "name") {
		out_ret = get_input_name(which);
	} else if (field == "auto_advance") {
		out_ret = is_input_set_as_auto_advance(which);
	} else if (field == "break_loop_at_end") {
		out_ret = is_input_loop_broken_at_end(which);
	} else if (field == "reset") {
		out_ret = is_input_reset(which);
	} else {
		return false;
	}
	return true;
}

void AnimationNodeTransition::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	static const struct {
		Variant::Type type;
		const char *name;
	} fields[] = {
		{ Variant::STRING, "name" },
		{ Variant::BOOL, "auto_advance" },
		{ Variant::BOOL, "break_loop_at_end" },
		{ Variant::BOOL, "reset" },
	};
	for (int i = 0; i < get_input_count(); i++) {
		const String prefix = "input_" + itos(i) + "/";
		for (const auto &field : fields) {
			in_list_arg->push_back(PropertyInfo(field.type, prefix + field.name, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_INTERNAL));
		}
	}
}

void AnimationNodeTransition::get_parameter_list(LocalVector<PropertyInfo> *out_list) const {
	AnimationNode::get_parameter_list(out_list);
	Vector<String> names;
	for (int i = 0; i < get_input_count(); i++) {
		names.push_back(get_input_name(i));
	}
	const String choices = String(",").join(names);

	// The state by name, for people to read.
	out_list->push_back(PropertyInfo(Variant::STRING, current_state, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_READ_ONLY));
	// Cleared as soon as the request is served.
	out_list->push_back(PropertyInfo(Variant::STRING, transition_request, PROPERTY_HINT_ENUM, choices));
	// Saved, so no frame has to look the state up by name.
	out_list->push_back(PropertyInfo(Variant::INT, current_index, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_READ_ONLY));
	// The cross fade in progress lasts only while running.
	out_list->push_back(PropertyInfo(Variant::INT, prev_index, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE));
	out_list->push_back(PropertyInfo(Variant::FLOAT, prev_xfading, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE));
	out_list->push_back(PropertyInfo(Variant::OBJECT, observer, PROPERTY_HINT_RESOURCE_TYPE, AnimationNodeObserverTransition::get_static_class_name(), PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_ALWAYS_DUPLICATE));
}

Variant AnimationNodeTransition::get_parameter_default_value(const StringName &in_parameter) const {
	Variant fallback = String();
	if (in_parameter == prev_xfading) {
		fallback = 0.0;
	} else if (in_parameter == prev_index || in_parameter == current_index) {
		fallback = -1;
	}
	return animation_node_default_or(*this, in_parameter, fallback);
}

bool AnimationNodeTransition::is_parameter_read_only(const StringName &in_parameter) const {
	return AnimationNode::is_parameter_read_only(in_parameter) || in_parameter == current_state || in_parameter == current_index;
}

void AnimationNodeTransition::set_input_count(int in_inputs) {
	for (int i = get_input_count(); i < in_inputs; i++) {
		add_input("state_" + itos(i));
	}
	while (get_input_count() > in_inputs) {
		remove_input(get_input_count() - 1);
	}
	pending_update = true;

	emit_signal(CACHED_NAME("tree_changed")); // The editor's activity map follows the inputs.
	notify_property_list_changed();
}

bool AnimationNodeTransition::add_input(const String &in_name_arg) {
	if (!AnimationNode::add_input(in_name_arg)) {
		return false;
	}
	input_data.push_back(InputData());
	return true;
}

void AnimationNodeTransition::remove_input(int in_index) {
	input_data.remove_at(in_index);
	AnimationNode::remove_input(in_index);
}

bool AnimationNodeTransition::set_input_name(int in_input, const String &in_name_arg) {
	pending_update = true;
	if (!AnimationNode::set_input_name(in_input, in_name_arg)) {
		return false;
	}
	emit_signal(CACHED_NAME("tree_changed")); // The request's choices follow the names.
	return true;
}

void AnimationNodeTransition::set_input_as_auto_advance(int in_input, bool in_enable) {
	RETURN_IF_BAD_INDEX(in_input, get_input_count());
	input_data[in_input].auto_advance = in_enable;
}

bool AnimationNodeTransition::is_input_set_as_auto_advance(int in_input) const {
	RETURN_VALUE_IF_BAD_INDEX(in_input, get_input_count(), false);
	return input_data[in_input].auto_advance;
}

void AnimationNodeTransition::set_input_break_loop_at_end(int in_input, bool in_enable) {
	RETURN_IF_BAD_INDEX(in_input, get_input_count());
	input_data[in_input].break_loop_at_end = in_enable;
}

bool AnimationNodeTransition::is_input_loop_broken_at_end(int in_input) const {
	RETURN_VALUE_IF_BAD_INDEX(in_input, get_input_count(), false);
	return input_data[in_input].break_loop_at_end;
}

void AnimationNodeTransition::set_input_reset(int in_input, bool in_enable) {
	RETURN_IF_BAD_INDEX(in_input, get_input_count());
	input_data[in_input].reset = in_enable;
}

bool AnimationNodeTransition::is_input_reset(int in_input) const {
	RETURN_VALUE_IF_BAD_INDEX(in_input, get_input_count(), true);
	return input_data[in_input].reset;
}

void AnimationNodeTransition::_signal_state_change(const AnimationNodeInstance &in_instance, bool in_starting, int in_state_arg, bool in_test_only) {
	if (in_test_only) {
		return;
	}
	const Ref<AnimationNodeObserverTransition> watcher = in_instance.get_parameter_observer();
	if (watcher.is_valid()) {
		const StringName &event = in_starting ? SCENE_NAME(state_started) : SCENE_NAME(state_finished);
		watcher->emit_signal(event, get_input_name(in_state_arg));
	}
}

// Edited inputs make the stored state stale. The frame carries on with what it had already read.
void AnimationNodeTransition::_adopt_input_changes(const Step &in_step) const {
	const bool testing = in_step.process_state.is_testing;
	if (in_step.current >= 0 && in_step.current < get_input_count()) {
		in_step.instance.set_parameter_current_state(get_input_name(in_step.current), testing);
		return;
	}
	const bool any = get_input_count() > 0;
	in_step.instance.set_parameter_prev_index(-1, testing);
	in_step.instance.set_parameter_current_index(any ? 0 : -1, testing);
	in_step.instance.set_parameter_current_state(any ? get_input_name(0) : String(), testing);
}

void AnimationNodeTransition::_switch_input(int in_next, const String &in_request, Step &io_step) {
	const bool testing = io_step.process_state.is_testing;
	io_step.switched = true;
	if (cross_fade.time == 0) { // With no fade, the old state ends at once.
		_signal_state_change(io_step.instance, false, io_step.current, io_step.test_only);
	}
	_signal_state_change(io_step.instance, true, in_next, io_step.test_only);
	io_step.previous = io_step.current;
	io_step.instance.set_parameter_prev_index(io_step.previous, testing);
	io_step.current = in_next;
	io_step.instance.set_parameter_current_index(in_next, testing);
	io_step.instance.set_parameter_current_state(in_request, testing);
}

void AnimationNodeTransition::_apply_request(const String &in_request, Step &io_step) {
	const int next = find_input(in_request);
	if (next < 0) {
		PRINT_ERROR("No such input: '" + in_request + "'");
	} else if (next != io_step.current) {
		_switch_input(next, in_request, io_step);
	} else if (allow_transition_to_self) {
		io_step.restart = input_data[next].reset;
		io_step.clear_fade = true;
	}
	// Cleared after the signals, so a request made from one of them is dropped.
	io_step.instance.set_parameter_transition_request(String(), io_step.process_state.is_testing);
}

void AnimationNodeTransition::_drop_cross_fade(Step &io_step) {
	if (cross_fade.time > 0 && Animation::is_greater_approx(io_step.fading, 0.0)) {
		_signal_state_change(io_step.instance, false, io_step.previous, io_step.test_only);
	}
	io_step.fading = 0;
	io_step.instance.set_parameter_prev_xfading(0, io_step.process_state.is_testing);
	io_step.previous = -1;
	io_step.instance.set_parameter_prev_index(-1, io_step.process_state.is_testing);
}

AnimationNode::NodeTimeInfo AnimationNodeTransition::_restart_current(Step &io_step) {
	AnimationMixer::PlaybackInfo pi = io_step.playback_info;
	pi.time = 0;
	pi.seeked = true;
	pi.weight = 1.0;
	return blend_input(io_step.process_state, io_step.instance, io_step.current, pi, FILTER_IGNORE, true, io_step.test_only);
}

// Synced inputs keep running while silent, so they stay in step.
void AnimationNodeTransition::_advance_idle_inputs(Step &io_step) {
	AnimationMixer::PlaybackInfo pi = io_step.playback_info;
	pi.weight = 0;
	for (int i = 0; i < get_input_count(); i++) {
		if (i != io_step.current && i != io_step.previous) {
			blend_input(io_step.process_state, io_step.instance, i, pi, FILTER_IGNORE, true, io_step.test_only);
		}
	}
}

AnimationNode::NodeTimeInfo AnimationNodeTransition::_play_current(Step &io_step) {
	AnimationMixer::PlaybackInfo pi = io_step.playback_info;
	pi.weight = 1.0;
	NodeTimeInfo time = blend_input(io_step.process_state, io_step.instance, io_step.current, pi, FILTER_IGNORE, true, io_step.test_only);

	// Auto advance requests the next input early enough for the fade to fit.
	const InputData &playing = input_data[io_step.current];
	if (playing.auto_advance && Animation::is_less_or_equal_approx(time.get_remain(playing.break_loop_at_end), cross_fade.time)) {
		const int next = (io_step.current + 1) % get_input_count();
		io_step.instance.set_parameter_transition_request(get_input_name(next), io_step.process_state.is_testing);
	}
	return time;
}

AnimationNode::NodeTimeInfo AnimationNodeTransition::_play_cross_fade(Step &io_step) {
	real_t outgoing = 0.0;
	real_t incoming = 1.0;
	bool use_blend = sync;
	if (cross_fade.time > 0) {
		use_blend = true;
		outgoing = io_step.fading / cross_fade.time;
		if (cross_fade.curve.is_valid()) {
			outgoing = cross_fade.curve->sample(outgoing);
		}
		incoming = 1.0 - outgoing;
		// Neither side reaches zero, or the discrete keys at the fade's edge are skipped.
		outgoing = Math::is_zero_approx(outgoing) ? CMP_EPSILON : outgoing;
		incoming = Math::is_zero_approx(incoming) ? CMP_EPSILON : incoming;
	}

	AnimationMixer::PlaybackInfo pi = io_step.playback_info;
	pi.weight = incoming;
	// The frame that switches starts the new side from its beginning.
	if (input_data[io_step.current].reset && !pi.seeked && io_step.switched) {
		pi.time = 0;
		pi.seeked = true;
	}
	const NodeTimeInfo time = blend_input(io_step.process_state, io_step.instance, io_step.current, pi, FILTER_IGNORE, true, io_step.test_only);

	pi = io_step.playback_info;
	pi.seeked &= use_blend;
	pi.weight = outgoing;
	blend_input(io_step.process_state, io_step.instance, io_step.previous, pi, FILTER_IGNORE, true, io_step.test_only);

	if (io_step.playback_info.seeked) {
		return time;
	}
	if (Animation::is_less_or_equal_approx(io_step.fading, 0)) {
		if (cross_fade.time > 0) {
			_signal_state_change(io_step.instance, false, io_step.previous, io_step.test_only);
		}
		io_step.instance.set_parameter_prev_index(-1, io_step.process_state.is_testing);
	}
	io_step.fading -= Math::abs(io_step.playback_info.delta);
	return time;
}

AnimationNode::NodeTimeInfo AnimationNodeTransition::_process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only) {
	const String request = in_instance.get_parameter_transition_request();
	Step step{ in_process_state, in_instance, in_playback_info, in_test_only };
	step.current = in_instance.get_parameter_current_index();
	step.previous = in_instance.get_parameter_prev_index();
	step.fading = in_instance.get_parameter_prev_xfading();

	if (pending_update) {
		_adopt_input_changes(step);
		pending_update = false;
	}
	// A reset of the tree ends any cross fade.
	step.clear_fade = Math::is_zero_approx(in_playback_info.time) && in_playback_info.seeked && !in_playback_info.is_external_seeking;
	if (!request.is_empty()) {
		_apply_request(request, step);
	}
	if (step.clear_fade) {
		_drop_cross_fade(step);
	}
	if (step.restart) {
		return _restart_current(step);
	}
	if (step.switched) {
		step.fading = cross_fade.time;
	}
	if (step.current < 0 || step.current >= get_input_count() || step.previous >= get_input_count()) {
		return NodeTimeInfo();
	}
	if (sync) {
		_advance_idle_inputs(step);
	}

	const NodeTimeInfo time = step.previous < 0 ? _play_current(step) : _play_cross_fade(step);
	in_instance.set_parameter_prev_xfading(step.fading, in_process_state.is_testing);
	return time;
}

void AnimationNodeTransition::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_input_count", "input_count"), &AnimationNodeTransition::set_input_count);

	ClassRegistry::bind_method(D_METHOD("set_input_as_auto_advance", "input", "enable"), &AnimationNodeTransition::set_input_as_auto_advance);
	ClassRegistry::bind_method(D_METHOD("is_input_set_as_auto_advance", "input"), &AnimationNodeTransition::is_input_set_as_auto_advance);

	ClassRegistry::bind_method(D_METHOD("set_input_break_loop_at_end", "input", "enable"), &AnimationNodeTransition::set_input_break_loop_at_end);
	ClassRegistry::bind_method(D_METHOD("is_input_loop_broken_at_end", "input"), &AnimationNodeTransition::is_input_loop_broken_at_end);

	ClassRegistry::bind_method(D_METHOD("set_input_reset", "input", "enable"), &AnimationNodeTransition::set_input_reset);
	ClassRegistry::bind_method(D_METHOD("is_input_reset", "input"), &AnimationNodeTransition::is_input_reset);

	ClassRegistry::bind_method(D_METHOD("set_xfade_time", "time"), &AnimationNodeTransition::set_xfade_time);
	ClassRegistry::bind_method(D_METHOD("get_xfade_time"), &AnimationNodeTransition::get_xfade_time);

	ClassRegistry::bind_method(D_METHOD("set_xfade_curve", "curve"), &AnimationNodeTransition::set_xfade_curve);
	ClassRegistry::bind_method(D_METHOD("get_xfade_curve"), &AnimationNodeTransition::get_xfade_curve);

	ClassRegistry::bind_method(D_METHOD("set_allow_transition_to_self", "enable"), &AnimationNodeTransition::set_allow_transition_to_self);
	ClassRegistry::bind_method(D_METHOD("is_allow_transition_to_self"), &AnimationNodeTransition::is_allow_transition_to_self);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "xfade_time", PROPERTY_HINT_RANGE, "0,120,0.01,suffix:s"), "set_xfade_time", "get_xfade_time");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "xfade_curve", PROPERTY_HINT_RESOURCE_TYPE, Curve::get_static_class_name()), "set_xfade_curve", "get_xfade_curve");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "allow_transition_to_self"), "set_allow_transition_to_self", "is_allow_transition_to_self");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "input_count", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_ARRAY | PROPERTY_USAGE_UPDATE_ALL_IF_MODIFIED, "Inputs,input_"), "set_input_count", "get_input_count");
}
