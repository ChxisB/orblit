/**************************************************************************/
/*  animation_node_time.cpp                                               */

#include "core/object/class_registry.h"
#include "scene/animation/animation_blend_tree.h"
#include "scene/animation/animation_node_defaults.h"
#include "scene/resources/animation.h"

void AnimationNodeTimeScale::get_parameter_list(LocalVector<PropertyInfo> *out_list) const {
	AnimationNode::get_parameter_list(out_list);
	out_list->push_back(PropertyInfo(Variant::FLOAT, scale, PROPERTY_HINT_RANGE, "-32,32,0.01,or_less,or_greater"));
}

Variant AnimationNodeTimeScale::get_parameter_default_value(const StringName &in_parameter) const {
	return animation_node_default_or(*this, in_parameter, 1.0);
}

AnimationNode::NodeTimeInfo AnimationNodeTimeScale::_process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only) {
	const double factor = in_instance.get_parameter_scale();
	AnimationMixer::PlaybackInfo pi = in_playback_info;
	pi.weight = 1.0;
	if (!pi.seeked) { // A seek names a position, so only played time is scaled.
		pi.delta *= factor;
	}
	return blend_input(in_process_state, in_instance, 0, pi, FILTER_IGNORE, true, in_test_only);
}

AnimationNodeTimeScale::AnimationNodeTimeScale() {
	add_input("in");
}

void AnimationNodeTimeSeek::get_parameter_list(LocalVector<PropertyInfo> *out_list) const {
	AnimationNode::get_parameter_list(out_list);
	// Goes back to -1 as soon as the seek is served.
	out_list->push_back(PropertyInfo(Variant::FLOAT, seek_request, PROPERTY_HINT_RANGE, "-1,3600,0.01,or_greater"));
}

Variant AnimationNodeTimeSeek::get_parameter_default_value(const StringName &in_parameter) const {
	return animation_node_default_or(*this, in_parameter, -1.0);
}

AnimationNode::NodeTimeInfo AnimationNodeTimeSeek::_process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only) {
	const double target = in_instance.get_parameter_seek_request();
	AnimationMixer::PlaybackInfo pi = in_playback_info;
	pi.weight = 1.0;
	if (Animation::is_greater_or_equal_approx(target, 0)) {
		pi.time = target;
		pi.seeked = true;
		pi.is_external_seeking = explicit_elapse;
		in_instance.set_parameter_seek_request(-1.0, in_process_state.is_testing);
	}
	return blend_input(in_process_state, in_instance, 0, pi, FILTER_IGNORE, true, in_test_only);
}

void AnimationNodeTimeSeek::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_explicit_elapse", "enable"), &AnimationNodeTimeSeek::set_explicit_elapse);
	ClassRegistry::bind_method(D_METHOD("is_explicit_elapse"), &AnimationNodeTimeSeek::is_explicit_elapse);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "explicit_elapse"), "set_explicit_elapse", "is_explicit_elapse");
}

AnimationNodeTimeSeek::AnimationNodeTimeSeek() {
	add_input("in");
}
