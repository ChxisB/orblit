/**************************************************************************/
/*  animation_node_animation.cpp                                          */

#include "scene/resources/animation.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"
#include "scene/animation/animation_blend_tree.h"
#include "scene/animation/animation_node_defaults.h"

LocalVector<StringName> (*AnimationNodeAnimation::get_editable_animation_list)() = nullptr;

// Node time runs along the node's own length. Clip time is where that lands in the clip.
struct AnimationNodeAnimation::Frame {
	double clip_length = 0.0;
	double length = 0.0; // As the rest of the tree sees it.
	double section_start = 0.0; // The section trims which discrete, method and audio keys the mixer reads.
	double section_end = 0.0;
	Animation::LoopMode loop_mode = Animation::LOOP_NONE;

	double time = 0.0;
	double delta = 0.0;
	double previous = 0.0;
	double clip_time = 0.0;
	double clip_previous = 0.0;
	Animation::LoopedFlag looped_flag = Animation::LOOPED_FLAG_NONE;

	bool ping_backward = false;
	bool just_reset = false; // The tree seeks to zero itself to play the first key, which is how a start is seen.
	bool force_first_key = false;
};

// Which end of the clip a wrap crossed, seen from the way the node plays.
static Animation::LoopedFlag animation_node_wrapped_end(double in_previous, double in_current, double in_length, bool in_node_backward) {
	Animation::LoopedFlag flag = Animation::LOOPED_FLAG_NONE;
	if (Animation::is_greater_or_equal_approx(in_previous, 0) && Animation::is_less_approx(in_current, 0)) {
		flag = in_node_backward ? Animation::LOOPED_FLAG_END : Animation::LOOPED_FLAG_START;
	}
	if (Animation::is_less_or_equal_approx(in_previous, in_length) && Animation::is_greater_approx(in_current, in_length)) {
		flag = in_node_backward ? Animation::LOOPED_FLAG_START : Animation::LOOPED_FLAG_END;
	}
	return flag;
}

static void animation_node_offer_clips(const LocalVector<StringName> &in_clips, PropertyInfo &io_property) {
	Vector<String> names;
	for (const StringName &clip : in_clips) {
		names.push_back(clip);
	}
	const String hint = String(",").join(names);
	if (!hint.is_empty()) {
		io_property.hint = PROPERTY_HINT_ENUM;
		io_property.hint_string = hint;
	}
}

void AnimationNodeAnimation::set_animation(const StringName &in_name_arg) {
	if (animation == in_name_arg) {
		return;
	}
	animation = in_name_arg;
	if (unlikely(++animation_version == 0)) {
		animation_version = 1;
	}
	_node_updated(get_instance_id());
}

void AnimationNodeAnimation::set_use_custom_timeline(bool in_use_custom_timeline) {
	timeline.enabled = in_use_custom_timeline;
	notify_property_list_changed();
}

void AnimationNodeAnimation::set_stretch_time_scale(bool in_stretch_time_scale) {
	timeline.stretch = in_stretch_time_scale;
	notify_property_list_changed();
}

void AnimationNodeAnimation::set_backward(AnimationNodeInstance &in_instance, ProcessState &in_process_state, bool in_backward) {
	in_instance.set_parameter_backward(in_backward, in_process_state.is_testing);
}

bool AnimationNodeAnimation::is_backward(AnimationNodeInstance &in_instance, ProcessState &in_process_state) const {
	return in_instance.get_parameter_backward();
}

void AnimationNodeAnimation::validate_node(const AnimationTree *in_tree_arg, const StringName &in_path) const {
	AnimationRootNode::validate_node(in_tree_arg, in_path);

	if (in_tree_arg->get_animation_or_null(animation).is_null()) {
		add_validation_error(in_tree_arg, in_path, vformat(RTR("Animation '%s' not found."), animation));
	}
}

void AnimationNodeAnimation::get_parameter_list(LocalVector<PropertyInfo> *out_list) const {
	AnimationNode::get_parameter_list(out_list);
	out_list->push_back(PropertyInfo(Variant::BOOL, backward, PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE));
}

Variant AnimationNodeAnimation::get_parameter_default_value(const StringName &in_parameter) const {
	Variant fallback = 0.0;
	if (in_parameter == backward) {
		fallback = false;
	}
	return animation_node_default_or(*this, in_parameter, fallback);
}

void AnimationNodeAnimation::_validate_property(PropertyInfo &in_property) const {
	if (Engine::get_singleton()->is_editor_hint() && in_property.name == "animation" && get_editable_animation_list) {
		animation_node_offer_clips(get_editable_animation_list(), in_property);
		return;
	}
	const bool timeline_only = in_property.name == "timeline_length" || in_property.name == "start_offset" || in_property.name == "loop_mode" || in_property.name == "stretch_time_scale";
	if (!timeline.enabled && timeline_only) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

void AnimationNodeAnimation::_update_animation_cache(AnimationTree *in_tree_arg, AnimationNodeInstance &in_instance) const {
	if (in_instance.cached_animation_version == animation_version) {
		return;
	}

	// A missing clip leaves the old cache alone, so the next frame looks again.
	const Ref<Animation> &clip = in_tree_arg->get_animation_or_null(animation);
	if (clip.is_valid()) {
		in_instance.cached_animation = clip;
		in_instance.cached_animation_version = animation_version;
	}
}

void AnimationNodeAnimation::_read_section(const Animation &in_clip, Frame &io_frame) const {
	io_frame.clip_length = in_clip.get_length();
	io_frame.length = io_frame.clip_length;
	io_frame.section_end = io_frame.clip_length;
	io_frame.loop_mode = in_clip.get_loop_mode();
	if (!timeline.enabled) {
		return;
	}

	io_frame.length = timeline.length;
	io_frame.loop_mode = timeline.loop_mode;
	// A stretched or looped timeline plays the whole clip. Only a plain window trims it.
	if (timeline.stretch || timeline.loop_mode != Animation::LOOP_NONE) {
		return;
	}
	if (play_mode == PLAY_MODE_FORWARD) {
		io_frame.section_start = timeline.start_offset;
		io_frame.section_end = timeline.start_offset + timeline.length;
	} else {
		io_frame.section_end = io_frame.clip_length - timeline.start_offset;
		io_frame.section_start = io_frame.section_end - timeline.length;
	}
}

void AnimationNodeAnimation::_read_playhead(const AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, Frame &io_frame) const {
	io_frame.time = in_playback_info.time;
	io_frame.delta = in_playback_info.delta;
	io_frame.previous = in_instance.get_parameter_current_position();
	io_frame.ping_backward = in_instance.get_parameter_backward();
	io_frame.just_reset = in_playback_info.seeked && !in_playback_info.is_external_seeking && Math::is_zero_approx(io_frame.time);
	io_frame.force_first_key = io_frame.just_reset && advance_on_start;
}

void AnimationNodeAnimation::_stop_playhead_at_ends(Frame &io_frame) const {
	// The delta is cut by the distance past the edge, so it stays the time really moved.
	if (Animation::is_less_approx(io_frame.time, 0)) {
		io_frame.delta -= io_frame.time;
		io_frame.time = 0;
	} else if (Animation::is_greater_approx(io_frame.time, io_frame.length)) {
		io_frame.delta -= io_frame.time - io_frame.length;
		io_frame.time = io_frame.length;
	}
	io_frame.ping_backward = false;
	// A playhead already resting on the far end does not move again.
	const bool finished = play_mode == PLAY_MODE_FORWARD ? Animation::is_greater_or_equal_approx(io_frame.previous, io_frame.length) : Animation::is_less_or_equal_approx(io_frame.previous, 0);
	if (finished && !Math::is_zero_approx(io_frame.delta)) {
		io_frame.delta = 0;
	}
}

void AnimationNodeAnimation::_advance_playhead(Frame &io_frame) const {
	if (io_frame.force_first_key) {
		io_frame.time = io_frame.delta;
	}
	if (io_frame.loop_mode == Animation::LOOP_NONE) {
		_stop_playhead_at_ends(io_frame);
		return;
	}

	const bool empty = Math::is_zero_approx(io_frame.length);
	if (io_frame.loop_mode == Animation::LOOP_LINEAR) {
		if (!empty) {
			io_frame.time = Math::fposmod(io_frame.time, io_frame.length);
		}
		io_frame.ping_backward = false;
		return;
	}
	if (empty) {
		return;
	}

	const bool bounced_off_start = Animation::is_greater_or_equal_approx(io_frame.previous, 0) && Animation::is_less_approx(io_frame.time, 0);
	const bool bounced_off_end = Animation::is_less_or_equal_approx(io_frame.previous, io_frame.length) && Animation::is_greater_approx(io_frame.time, io_frame.length);
	if (bounced_off_start || bounced_off_end) {
		io_frame.ping_backward = !io_frame.ping_backward;
	}
	io_frame.time = Math::pingpong(io_frame.time, io_frame.length);
}

void AnimationNodeAnimation::_map_to_clip(Frame &io_frame) const {
	io_frame.clip_previous = io_frame.previous;
	io_frame.clip_time = io_frame.time;
	if (!timeline.enabled) {
		return;
	}

	io_frame.clip_previous += timeline.start_offset;
	io_frame.clip_time += timeline.start_offset;
	if (timeline.stretch) {
		const double ratio = io_frame.clip_length / timeline.length;
		io_frame.clip_previous *= ratio;
		io_frame.clip_time *= ratio;
		io_frame.delta *= ratio;
	}
}

void AnimationNodeAnimation::_loop_clip_time(Frame &io_frame) const {
	const double size = io_frame.clip_length;
	if (Math::is_zero_approx(size)) {
		return;
	}

	if (io_frame.loop_mode == Animation::LOOP_LINEAR) {
		io_frame.clip_previous = Math::fposmod(io_frame.clip_previous, size);
		io_frame.clip_time = Math::fposmod(io_frame.clip_time, size);
	} else {
		if (Animation::is_greater_or_equal_approx(Math::fposmod(io_frame.clip_time, size * 2.0), size)) {
			io_frame.delta = -io_frame.delta; // The mixer needs the sign of the return leg to find discrete keys.
		}
		io_frame.clip_previous = Math::pingpong(io_frame.clip_previous, size);
		io_frame.clip_time = Math::pingpong(io_frame.clip_time, size);
	}
	io_frame.looped_flag = animation_node_wrapped_end(io_frame.clip_previous, io_frame.clip_time, size, play_mode == PLAY_MODE_BACKWARD);
}

void AnimationNodeAnimation::_end_clip_time(const ProcessState &in_process_state, bool in_test_only, Frame &io_frame) const {
	if (Animation::is_less_approx(io_frame.clip_time, 0)) {
		io_frame.clip_time = 0;
	} else if (Animation::is_greater_approx(io_frame.clip_time, io_frame.clip_length)) {
		io_frame.clip_time = io_frame.clip_length;
	}

	AnimationTree *tree = in_process_state.tree;
	if (!tree || in_test_only) {
		return;
	}
	// Signals are deferred because the track keys are still being processed. Backward playback detects the same way.
	if (io_frame.just_reset) {
		tree->call_deferred(CACHED_NAME("emit_signal"), SCENE_NAME(animation_started), animation);
	}
	if (Animation::is_less_approx(io_frame.clip_previous, io_frame.clip_length) && Animation::is_greater_or_equal_approx(io_frame.clip_time, io_frame.clip_length)) {
		io_frame.clip_time = io_frame.clip_length;
		tree->call_deferred(CACHED_NAME("emit_signal"), SCENE_NAME(animation_finished), animation);
	}
}

void AnimationNodeAnimation::_blend_clip(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, const Frame &in_frame) {
	const bool forward = play_mode == PLAY_MODE_FORWARD;
	AnimationMixer::PlaybackInfo pi = in_playback_info;
	pi.start = in_frame.section_start;
	pi.end = in_frame.section_end;

	// Discrete, method, audio and playback tracks need their first key processed on the spot.
	if (in_frame.force_first_key) {
		AnimationMixer::PlaybackInfo first = pi;
		first.time = forward ? in_frame.section_start : in_frame.section_end;
		first.delta = 0;
		first.weight = CMP_EPSILON;
		blend_animation(in_process_state, in_instance, animation, first);
	}

	pi.time = forward ? in_frame.clip_time : in_frame.clip_length - in_frame.clip_time;
	// A backward node on a backward bounce moves the clip forward again.
	const bool delta_as_is = (play_mode == PLAY_MODE_BACKWARD) == in_frame.ping_backward;
	pi.delta = delta_as_is ? in_frame.delta : -in_frame.delta;
	pi.weight = 1.0;
	pi.looped_flag = in_frame.looped_flag;
	blend_animation(in_process_state, in_instance, animation, pi);
}

AnimationNode::NodeTimeInfo AnimationNodeAnimation::_process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only) {
	_update_animation_cache(in_process_state.tree, in_instance);
	const Ref<Animation> &clip = in_instance.cached_animation;
	if (unlikely(clip.is_null())) {
		if (!in_test_only && in_instance.is_blended()) {
			make_invalid(in_process_state, in_instance, vformat(RTR("Animation '%s' not found."), animation));
		}
		return NodeTimeInfo();
	}

	Frame frame;
	_read_section(*clip.ptr(), frame);
	_read_playhead(in_instance, in_playback_info, frame);
	// Judged on the requested step, before the playhead is wrapped or stopped.
	const bool will_end = Animation::is_greater_or_equal_approx(frame.time + frame.delta, frame.length);
	_advance_playhead(frame);

	// The tree is told node time. The clip time below is only for the mixer.
	NodeTimeInfo nti;
	nti.length = frame.length;
	nti.position = frame.time;
	nti.delta = frame.delta;
	nti.loop_mode = frame.loop_mode;
	nti.will_end = will_end;

	_map_to_clip(frame);
	if (frame.loop_mode == Animation::LOOP_LINEAR || frame.loop_mode == Animation::LOOP_PINGPONG) {
		_loop_clip_time(frame);
	} else {
		_end_clip_time(in_process_state, in_test_only, frame);
	}

	if (!in_test_only) {
		_blend_clip(in_process_state, in_instance, in_playback_info, frame);
		in_instance.set_parameter_backward(frame.ping_backward, in_process_state.is_testing);
	}
	return nti;
}

void AnimationNodeAnimation::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_animation", "name"), &AnimationNodeAnimation::set_animation);
	ClassRegistry::bind_method(D_METHOD("get_animation"), &AnimationNodeAnimation::get_animation);

	ClassRegistry::bind_method(D_METHOD("set_play_mode", "mode"), &AnimationNodeAnimation::set_play_mode);
	ClassRegistry::bind_method(D_METHOD("get_play_mode"), &AnimationNodeAnimation::get_play_mode);

	ClassRegistry::bind_method(D_METHOD("set_advance_on_start", "advance_on_start"), &AnimationNodeAnimation::set_advance_on_start);
	ClassRegistry::bind_method(D_METHOD("is_advance_on_start"), &AnimationNodeAnimation::is_advance_on_start);

	ClassRegistry::bind_method(D_METHOD("set_use_custom_timeline", "use_custom_timeline"), &AnimationNodeAnimation::set_use_custom_timeline);
	ClassRegistry::bind_method(D_METHOD("is_using_custom_timeline"), &AnimationNodeAnimation::is_using_custom_timeline);

	ClassRegistry::bind_method(D_METHOD("set_timeline_length", "timeline_length"), &AnimationNodeAnimation::set_timeline_length);
	ClassRegistry::bind_method(D_METHOD("get_timeline_length"), &AnimationNodeAnimation::get_timeline_length);

	ClassRegistry::bind_method(D_METHOD("set_stretch_time_scale", "stretch_time_scale"), &AnimationNodeAnimation::set_stretch_time_scale);
	ClassRegistry::bind_method(D_METHOD("is_stretching_time_scale"), &AnimationNodeAnimation::is_stretching_time_scale);

	ClassRegistry::bind_method(D_METHOD("set_start_offset", "start_offset"), &AnimationNodeAnimation::set_start_offset);
	ClassRegistry::bind_method(D_METHOD("get_start_offset"), &AnimationNodeAnimation::get_start_offset);

	ClassRegistry::bind_method(D_METHOD("set_loop_mode", "loop_mode"), &AnimationNodeAnimation::set_loop_mode);
	ClassRegistry::bind_method(D_METHOD("get_loop_mode"), &AnimationNodeAnimation::get_loop_mode);

	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "animation"), "set_animation", "get_animation");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "play_mode", PROPERTY_HINT_ENUM, "Forward,Backward"), "set_play_mode", "get_play_mode");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "advance_on_start"), "set_advance_on_start", "is_advance_on_start");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_custom_timeline"), "set_use_custom_timeline", "is_using_custom_timeline");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "timeline_length", PROPERTY_HINT_RANGE, "0.001,60,0.001,or_greater,or_less,hide_control,suffix:s"), "set_timeline_length", "get_timeline_length");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "stretch_time_scale"), "set_stretch_time_scale", "is_stretching_time_scale");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "start_offset", PROPERTY_HINT_RANGE, "-60,60,0.001,or_greater,or_less,hide_control,suffix:s"), "set_start_offset", "get_start_offset");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "loop_mode", PROPERTY_HINT_ENUM, "None,Linear,Ping-Pong"), "set_loop_mode", "get_loop_mode");

	BIND_ENUM_VALUE(PLAY_MODE_FORWARD);
	BIND_ENUM_VALUE(PLAY_MODE_BACKWARD);
}
