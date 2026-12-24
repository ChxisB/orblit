/**************************************************************************/
/*  animation_node_one_shot.cpp                                           */

#include "core/object/class_registry.h"
#include "scene/animation/animation_blend_tree.h"
#include "scene/animation/animation_node_defaults.h"
#include "scene/resources/animation.h"

// The shot's parameters as the frame began, moved forward as the frame runs.
struct AnimationNodeOneShot::Shot {
	OneShotRequest request = ONE_SHOT_REQUEST_NONE;
	// These two never change, so change notices can compare against them.
	bool was_active = false;
	double fade_in_before = 0.0;
	// Only a start sets this, so a shot that ends this frame still reports its own time.
	bool internal_active = false;

	bool seeked = false;
	double position = 0.0;
	double time_to_restart = 0.0;
	double fade_in_remaining = 0.0;
	double fade_out_remaining = 0.0;
	double abs_delta = 0.0;

	bool fading_out = false;
	bool firing = false;
	bool aborting = false;
	bool shooting = true;
};

void AnimationNodeOneShot::get_parameter_list(LocalVector<PropertyInfo> *out_list) const {
	AnimationNode::get_parameter_list(out_list);
	out_list->push_back(PropertyInfo(Variant::BOOL, active, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_READ_ONLY));
	out_list->push_back(PropertyInfo(Variant::BOOL, internal_active, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_STORAGE | PROPERTY_USAGE_READ_ONLY));
	out_list->push_back(PropertyInfo(Variant::INT, request, PROPERTY_HINT_ENUM, ",Fire,Abort,Fade Out"));
	out_list->push_back(PropertyInfo(Variant::OBJECT, observer, PROPERTY_HINT_RESOURCE_TYPE, AnimationNodeObserverOneShot::get_static_class_name(), PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_ALWAYS_DUPLICATE));
	for (const StringName &timer : { fade_in_remaining, fade_out_remaining, time_to_restart }) {
		out_list->push_back(PropertyInfo(Variant::FLOAT, timer, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE));
	}
}

Variant AnimationNodeOneShot::get_parameter_default_value(const StringName &in_parameter) const {
	Variant fallback = 0.0;
	if (in_parameter == request) {
		fallback = ONE_SHOT_REQUEST_NONE;
	} else if (in_parameter == active || in_parameter == internal_active) {
		fallback = false;
	} else if (in_parameter == time_to_restart) {
		fallback = -1.0;
	}
	return animation_node_default_or(*this, in_parameter, fallback);
}

bool AnimationNodeOneShot::is_parameter_read_only(const StringName &in_parameter) const {
	return AnimationNode::is_parameter_read_only(in_parameter) || in_parameter == active || in_parameter == internal_active;
}

void AnimationNodeOneShot::_check_and_notify_state_changes(const AnimationNodeInstance &in_instance, const Shot &in_shot) const {
	const Ref<AnimationNodeObserverOneShot> watcher = in_instance.get_parameter_observer();
	if (watcher.is_null()) {
		return;
	}

	// At most one notice a frame, in this order of precedence.
	const bool is_active = in_instance.get_parameter_active();
	if (!in_shot.was_active && is_active) {
		watcher->emit_signal("started");
	} else if (in_shot.was_active && !is_active) {
		watcher->emit_signal(SCENE_NAME(finished));
	} else if (Animation::is_greater_approx(in_shot.fade_in_before, 0) && Math::is_zero_approx(in_instance.get_parameter_fade_in_remaining())) {
		watcher->emit_signal("fade_in_finished");
	} else if (get_fade_out_time() > 0 && in_shot.internal_active && !in_instance.get_parameter_internal_active()) {
		watcher->emit_signal("fade_out_started");
	}
}

void AnimationNodeOneShot::_read_shot(const AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, Shot &out_shot) const {
	out_shot.request = static_cast<OneShotRequest>(in_instance.get_parameter_request());
	out_shot.was_active = in_instance.get_parameter_active();
	out_shot.internal_active = in_instance.get_parameter_internal_active();
	out_shot.position = in_instance.get_parameter_current_position();
	out_shot.time_to_restart = in_instance.get_parameter_time_to_restart();
	out_shot.fade_in_remaining = in_instance.get_parameter_fade_in_remaining();
	out_shot.fade_out_remaining = in_instance.get_parameter_fade_out_remaining();
	out_shot.fade_in_before = out_shot.fade_in_remaining;
	out_shot.seeked = in_playback_info.seeked;
	out_shot.abs_delta = Math::abs(in_playback_info.delta);
	out_shot.fading_out = out_shot.was_active && !out_shot.internal_active;
	out_shot.firing = out_shot.request == ONE_SHOT_REQUEST_FIRE;
	out_shot.aborting = out_shot.request == ONE_SHOT_REQUEST_ABORT;
}

// A reset of the tree drops a fading shot and starts a running one over.
void AnimationNodeOneShot::_apply_reset(const AnimationMixer::PlaybackInfo &in_playback_info, Shot &io_shot) const {
	const bool reset = Math::is_zero_approx(in_playback_info.time) && in_playback_info.seeked && !in_playback_info.is_external_seeking;
	if (!reset) {
		return;
	}
	if (!io_shot.firing && (io_shot.fading_out || (abort_on_reset && io_shot.was_active))) {
		io_shot.aborting = true;
	}
	if (io_shot.internal_active) {
		io_shot.firing = true;
	}
}

void AnimationNodeOneShot::_abort_shot(AnimationNodeInstance &in_instance, bool in_testing, Shot &io_shot) const {
	in_instance.set_parameter_internal_active(false, in_testing);
	in_instance.set_parameter_active(false, in_testing);
	in_instance.set_parameter_time_to_restart(-1, in_testing);
	in_instance.set_parameter_fade_out_remaining(0, in_testing);
	io_shot.shooting = false;
}

void AnimationNodeOneShot::_request_fade_out(AnimationNodeInstance &in_instance, bool in_testing, Shot &io_shot) const {
	if (io_shot.was_active) {
		io_shot.fading_out = true;
		io_shot.fade_out_remaining = fade_out.time;
		io_shot.fade_in_remaining = 0;
	} else {
		io_shot.shooting = false; // The shot has already ended.
	}
	in_instance.set_parameter_internal_active(false, in_testing);
	in_instance.set_parameter_time_to_restart(-1, in_testing);
}

// An idle shot starts again only when its restart timer runs out.
void AnimationNodeOneShot::_count_down_to_restart(AnimationNodeInstance &in_instance, bool in_testing, Shot &io_shot) const {
	if (Animation::is_greater_or_equal_approx(io_shot.time_to_restart, 0) && !io_shot.seeked) {
		io_shot.time_to_restart -= io_shot.abs_delta;
		io_shot.firing = Animation::is_less_approx(io_shot.time_to_restart, 0);
		in_instance.set_parameter_time_to_restart(io_shot.time_to_restart, in_testing);
	}
	io_shot.shooting = io_shot.firing;
}

void AnimationNodeOneShot::_start_shot(AnimationNodeInstance &in_instance, bool in_testing, Shot &io_shot) const {
	if (!io_shot.internal_active) {
		io_shot.fade_in_remaining = fade_in.time; // A shot already running does not fade in again.
	}
	io_shot.internal_active = true;
	io_shot.fading_out = false;
	io_shot.fade_out_remaining = 0;
	in_instance.set_parameter_internal_active(true, in_testing);
	in_instance.set_parameter_active(true, in_testing);
}

// How much of the output the shot takes. A fade out overrides a fade in.
real_t AnimationNodeOneShot::_shot_weight(const Shot &in_shot) const {
	real_t weight = 1.0;
	if (Animation::is_greater_approx(in_shot.fade_in_remaining, 0)) {
		if (Animation::is_greater_approx(fade_in.time, 0)) {
			weight = (fade_in.time - in_shot.fade_in_remaining) / fade_in.time;
			if (fade_in.curve.is_valid()) {
				weight = fade_in.curve->sample(weight);
			}
		} else {
			weight = 0; // The fade was shortened to nothing while it ran.
		}
	}
	if (!in_shot.fading_out) {
		return weight;
	}
	if (!Animation::is_greater_approx(fade_out.time, 0)) {
		return 0;
	}
	weight = in_shot.fade_out_remaining / fade_out.time;
	if (fade_out.curve.is_valid()) {
		weight = 1.0 - fade_out.curve->sample(1.0 - weight);
	}
	return weight;
}

// Starts the fade out early enough to finish with the shot's input.
void AnimationNodeOneShot::_predict_fade_out(AnimationNodeInstance &in_instance, bool in_testing, NodeTimeInfo in_shot_time, Shot &io_shot) const {
	// NodeTimeInfo carries no time scale, so the two deltas estimate the input's.
	const double shot_delta = Math::abs(in_shot_time.delta);
	const bool unscaled = Math::is_zero_approx(io_shot.abs_delta) || Math::is_zero_approx(shot_delta) || Math::is_equal_approx(io_shot.abs_delta, shot_delta);
	const double scale = unscaled ? 1.0 : (io_shot.abs_delta / shot_delta);
	const double remaining = in_shot_time.get_remain(break_loop_at_end) * scale;
	if (Animation::is_less_or_equal_approx(remaining, fade_out.time)) {
		io_shot.fading_out = true;
		io_shot.fade_out_remaining = remaining + io_shot.abs_delta;
		io_shot.fade_in_remaining = 0;
		in_instance.set_parameter_internal_active(false, in_testing);
	}
}

// Ends a finished shot, then counts both fades down.
void AnimationNodeOneShot::_advance_shot(AnimationNodeInstance &in_instance, bool in_testing, NodeTimeInfo in_shot_time, Shot &io_shot) const {
	const bool faded_away = io_shot.fading_out && Animation::is_less_or_equal_approx(io_shot.fade_out_remaining, 0);
	if (Animation::is_less_or_equal_approx(in_shot_time.get_remain(break_loop_at_end), 0) || faded_away) {
		in_instance.set_parameter_internal_active(false, in_testing);
		in_instance.set_parameter_active(false, in_testing);
		if (auto_restart.enabled) {
			const double wait = auto_restart.delay + Math::randd() * auto_restart.random_delay;
			in_instance.set_parameter_time_to_restart(wait, in_testing);
		}
	}
	// The frame that fires has not spent any of its fade in yet.
	if (!io_shot.firing) {
		io_shot.fade_in_remaining = MAX(0, io_shot.fade_in_remaining - io_shot.abs_delta);
	}
	io_shot.fade_out_remaining = MAX(0, io_shot.fade_out_remaining - io_shot.abs_delta);
}

AnimationNode::NodeTimeInfo AnimationNodeOneShot::_process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only) {
	const bool testing = in_process_state.is_testing;
	Shot shot;
	_read_shot(in_instance, in_playback_info, shot);
	in_instance.set_parameter_request(ONE_SHOT_REQUEST_NONE, testing); // A request is served once.
	_apply_reset(in_playback_info, shot);

	if (shot.aborting) {
		_abort_shot(in_instance, testing, shot);
	} else if (shot.request == ONE_SHOT_REQUEST_FADE_OUT && !shot.fading_out) { // A fade already running carries on.
		_request_fade_out(in_instance, testing, shot);
	} else if (!shot.firing && !shot.was_active) {
		_count_down_to_restart(in_instance, testing, shot);
	}

	AnimationMixer::PlaybackInfo pi = in_playback_info;
	if (!shot.shooting) {
		if (!in_test_only) {
			_check_and_notify_state_changes(in_instance, shot);
		}
		pi.weight = 1.0;
		return blend_input(in_process_state, in_instance, 0, pi, FILTER_IGNORE, sync, in_test_only);
	}
	if (shot.firing) {
		_start_shot(in_instance, testing, shot);
	}

	const real_t weight = _shot_weight(shot);
	const bool fading_in = Animation::is_greater_approx(shot.fade_in_remaining, 0) && Animation::is_greater_approx(fade_in.time, 0);
	const bool blends = sync || fading_in || shot.fading_out;

	// The main input keeps what the shot leaves over, unless the shot is added on top.
	FilterAction filter = FILTER_IGNORE;
	pi.weight = 1.0;
	if (mix != MIX_MODE_ADD) {
		pi.seeked &= blends;
		pi.weight = 1.0 - weight;
		filter = FILTER_BLEND;
	}
	const NodeTimeInfo main_time = blend_input(in_process_state, in_instance, 0, pi, filter, sync, in_test_only);

	pi = in_playback_info;
	if (shot.firing) {
		pi.time = 0;
	} else if (shot.seeked) {
		pi.time = shot.position;
	}
	pi.seeked = shot.seeked || shot.firing;
	// Never quite zero, or the discrete keys at the fade's edge are skipped.
	pi.weight = Math::is_zero_approx(weight) ? CMP_EPSILON : weight;
	const NodeTimeInfo shot_time = blend_input(in_process_state, in_instance, 1, pi, FILTER_PASS, true, in_test_only);

	if (Animation::is_less_or_equal_approx(shot.fade_in_remaining, 0) && !shot.firing && !shot.fading_out) {
		_predict_fade_out(in_instance, testing, shot_time, shot);
	}
	if (!shot.seeked) { // A seek is not play time.
		_advance_shot(in_instance, testing, shot_time, shot);
	}
	in_instance.set_parameter_fade_in_remaining(shot.fade_in_remaining, testing);
	in_instance.set_parameter_fade_out_remaining(shot.fade_out_remaining, testing);

	if (!in_test_only) {
		_check_and_notify_state_changes(in_instance, shot);
	}
	return shot.internal_active ? shot_time : main_time;
}

void AnimationNodeOneShot::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_fadein_time", "time"), &AnimationNodeOneShot::set_fade_in_time);
	ClassRegistry::bind_method(D_METHOD("get_fadein_time"), &AnimationNodeOneShot::get_fade_in_time);

	ClassRegistry::bind_method(D_METHOD("set_fadein_curve", "curve"), &AnimationNodeOneShot::set_fade_in_curve);
	ClassRegistry::bind_method(D_METHOD("get_fadein_curve"), &AnimationNodeOneShot::get_fade_in_curve);

	ClassRegistry::bind_method(D_METHOD("set_fadeout_time", "time"), &AnimationNodeOneShot::set_fade_out_time);
	ClassRegistry::bind_method(D_METHOD("get_fadeout_time"), &AnimationNodeOneShot::get_fade_out_time);

	ClassRegistry::bind_method(D_METHOD("set_fadeout_curve", "curve"), &AnimationNodeOneShot::set_fade_out_curve);
	ClassRegistry::bind_method(D_METHOD("get_fadeout_curve"), &AnimationNodeOneShot::get_fade_out_curve);

	ClassRegistry::bind_method(D_METHOD("set_break_loop_at_end", "enable"), &AnimationNodeOneShot::set_break_loop_at_end);
	ClassRegistry::bind_method(D_METHOD("is_loop_broken_at_end"), &AnimationNodeOneShot::is_loop_broken_at_end);

	ClassRegistry::bind_method(D_METHOD("set_abort_on_reset", "enable"), &AnimationNodeOneShot::set_abort_on_reset);
	ClassRegistry::bind_method(D_METHOD("is_aborted_on_reset"), &AnimationNodeOneShot::is_aborted_on_reset);

	ClassRegistry::bind_method(D_METHOD("set_autorestart", "active"), &AnimationNodeOneShot::set_auto_restart_enabled);
	ClassRegistry::bind_method(D_METHOD("has_autorestart"), &AnimationNodeOneShot::is_auto_restart_enabled);

	ClassRegistry::bind_method(D_METHOD("set_autorestart_delay", "time"), &AnimationNodeOneShot::set_auto_restart_delay);
	ClassRegistry::bind_method(D_METHOD("get_autorestart_delay"), &AnimationNodeOneShot::get_auto_restart_delay);

	ClassRegistry::bind_method(D_METHOD("set_autorestart_random_delay", "time"), &AnimationNodeOneShot::set_auto_restart_random_delay);
	ClassRegistry::bind_method(D_METHOD("get_autorestart_random_delay"), &AnimationNodeOneShot::get_auto_restart_random_delay);

	ClassRegistry::bind_method(D_METHOD("set_mix_mode", "mode"), &AnimationNodeOneShot::set_mix_mode);
	ClassRegistry::bind_method(D_METHOD("get_mix_mode"), &AnimationNodeOneShot::get_mix_mode);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "mix_mode", PROPERTY_HINT_ENUM, "Blend,Add"), "set_mix_mode", "get_mix_mode");

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fadein_time", PROPERTY_HINT_RANGE, "0,60,0.01,or_greater,suffix:s"), "set_fadein_time", "get_fadein_time");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "fadein_curve", PROPERTY_HINT_RESOURCE_TYPE, Curve::get_static_class_name()), "set_fadein_curve", "get_fadein_curve");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fadeout_time", PROPERTY_HINT_RANGE, "0,60,0.01,or_greater,suffix:s"), "set_fadeout_time", "get_fadeout_time");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "fadeout_curve", PROPERTY_HINT_RESOURCE_TYPE, Curve::get_static_class_name()), "set_fadeout_curve", "get_fadeout_curve");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "break_loop_at_end"), "set_break_loop_at_end", "is_loop_broken_at_end");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "abort_on_reset"), "set_abort_on_reset", "is_aborted_on_reset");

	ADD_GROUP("Auto Restart", "autorestart_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "autorestart"), "set_autorestart", "has_autorestart");

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "autorestart_delay", PROPERTY_HINT_RANGE, "0,60,0.01,or_greater,suffix:s"), "set_autorestart_delay", "get_autorestart_delay");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "autorestart_random_delay", PROPERTY_HINT_RANGE, "0,60,0.01,or_greater,suffix:s"), "set_autorestart_random_delay", "get_autorestart_random_delay");

	BIND_ENUM_VALUE(ONE_SHOT_REQUEST_NONE);
	BIND_ENUM_VALUE(ONE_SHOT_REQUEST_FIRE);
	BIND_ENUM_VALUE(ONE_SHOT_REQUEST_ABORT);
	BIND_ENUM_VALUE(ONE_SHOT_REQUEST_FADE_OUT);

	BIND_ENUM_VALUE(MIX_MODE_BLEND);
	BIND_ENUM_VALUE(MIX_MODE_ADD);
}

AnimationNodeOneShot::AnimationNodeOneShot() {
	add_input("in");
	add_input("shot");
}
