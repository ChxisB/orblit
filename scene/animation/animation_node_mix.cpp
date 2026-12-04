/**************************************************************************/
/*  animation_node_mix.cpp                                                */

#include "core/object/class_registry.h"
#include "scene/animation/animation_blend_tree.h"
#include "scene/animation/animation_node_defaults.h"

// The range is only where the slider stops. A typed value may pass either end.
static PropertyInfo animation_node_amount_property(const StringName &in_name, const char *in_range) {
	return PropertyInfo(Variant::FLOAT, in_name, PROPERTY_HINT_RANGE, in_range);
}

void AnimationNodeSync::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_use_sync", "enable"), &AnimationNodeSync::set_use_sync);
	ClassRegistry::bind_method(D_METHOD("is_using_sync"), &AnimationNodeSync::is_using_sync);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "sync"), "set_use_sync", "is_using_sync");
}

AnimationNode::NodeTimeInfo AnimationNodeSync::_blend_weighted(Pass &io_pass, int in_input, double in_weight, FilterAction in_filter) {
	io_pass.playback_info.weight = in_weight;
	return blend_input(io_pass.process_state, io_pass.instance, in_input, io_pass.playback_info, in_filter, sync, io_pass.test_only);
}

void AnimationNodeAdd2::get_parameter_list(LocalVector<PropertyInfo> *out_list) const {
	AnimationNode::get_parameter_list(out_list);
	out_list->push_back(animation_node_amount_property(add_amount, "0,1,0.01,or_less,or_greater"));
}

Variant AnimationNodeAdd2::get_parameter_default_value(const StringName &in_parameter) const {
	return animation_node_default_or(*this, in_parameter, 0.0);
}

AnimationNode::NodeTimeInfo AnimationNodeAdd2::_process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only) {
	const double amount = in_instance.get_parameter_add_amount();
	Pass pass{ in_process_state, in_instance, in_playback_info, in_test_only };
	const NodeTimeInfo base = _blend_weighted(pass, 0, 1.0, FILTER_IGNORE);
	_blend_weighted(pass, 1, amount, FILTER_PASS);
	return base;
}

AnimationNodeAdd2::AnimationNodeAdd2() {
	add_input("in");
	add_input("add");
}

void AnimationNodeAdd3::get_parameter_list(LocalVector<PropertyInfo> *out_list) const {
	AnimationNode::get_parameter_list(out_list);
	out_list->push_back(animation_node_amount_property(add_amount, "-1,1,0.01,or_less,or_greater"));
}

Variant AnimationNodeAdd3::get_parameter_default_value(const StringName &in_parameter) const {
	return animation_node_default_or(*this, in_parameter, 0.0);
}

// The sign of the amount picks which of the two additions plays.
AnimationNode::NodeTimeInfo AnimationNodeAdd3::_process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only) {
	const double amount = in_instance.get_parameter_add_amount();
	Pass pass{ in_process_state, in_instance, in_playback_info, in_test_only };
	_blend_weighted(pass, 0, MAX(0, -amount), FILTER_PASS);
	const NodeTimeInfo base = _blend_weighted(pass, 1, 1.0, FILTER_IGNORE);
	_blend_weighted(pass, 2, MAX(0, amount), FILTER_PASS);
	return base;
}

AnimationNodeAdd3::AnimationNodeAdd3() {
	add_input("-add");
	add_input("in");
	add_input("+add");
}

void AnimationNodeBlend2::get_parameter_list(LocalVector<PropertyInfo> *out_list) const {
	AnimationNode::get_parameter_list(out_list);
	out_list->push_back(animation_node_amount_property(blend_amount, "0,1,0.01,or_less,or_greater"));
}

Variant AnimationNodeBlend2::get_parameter_default_value(const StringName &in_parameter) const {
	return animation_node_default_or(*this, in_parameter, 0.0);
}

AnimationNode::NodeTimeInfo AnimationNodeBlend2::_process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only) {
	const double amount = in_instance.get_parameter_blend_amount();
	Pass pass{ in_process_state, in_instance, in_playback_info, in_test_only };
	const NodeTimeInfo from = _blend_weighted(pass, 0, 1.0 - amount, FILTER_BLEND);
	const NodeTimeInfo to = _blend_weighted(pass, 1, amount, FILTER_PASS);
	return amount > 0.5 ? to : from; // Only one side's time can be reported, so the heavier side wins.
}

AnimationNodeBlend2::AnimationNodeBlend2() {
	add_input("in");
	add_input("blend");
}

void AnimationNodeBlend3::get_parameter_list(LocalVector<PropertyInfo> *out_list) const {
	AnimationNode::get_parameter_list(out_list);
	out_list->push_back(animation_node_amount_property(blend_amount, "-1,1,0.01,or_less,or_greater"));
}

Variant AnimationNodeBlend3::get_parameter_default_value(const StringName &in_parameter) const {
	return animation_node_default_or(*this, in_parameter, 0.0);
}

AnimationNode::NodeTimeInfo AnimationNodeBlend3::_process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only) {
	const double amount = in_instance.get_parameter_blend_amount();
	Pass pass{ in_process_state, in_instance, in_playback_info, in_test_only };
	const NodeTimeInfo below = _blend_weighted(pass, 0, MAX(0, -amount), FILTER_IGNORE);
	const NodeTimeInfo middle = _blend_weighted(pass, 1, 1.0 - Math::abs(amount), FILTER_IGNORE);
	const NodeTimeInfo above = _blend_weighted(pass, 2, MAX(0, amount), FILTER_IGNORE);
	// Only one input's time can be reported, so the heaviest one's is.
	if (amount > 0.5) {
		return above;
	}
	return amount < -0.5 ? below : middle;
}

AnimationNodeBlend3::AnimationNodeBlend3() {
	add_input("-blend");
	add_input("in");
	add_input("+blend");
}

void AnimationNodeSub2::get_parameter_list(LocalVector<PropertyInfo> *out_list) const {
	AnimationNode::get_parameter_list(out_list);
	out_list->push_back(animation_node_amount_property(sub_amount, "0,1,0.01,or_less,or_greater"));
}

Variant AnimationNodeSub2::get_parameter_default_value(const StringName &in_parameter) const {
	return animation_node_default_or(*this, in_parameter, 0.0);
}

AnimationNode::NodeTimeInfo AnimationNodeSub2::_process(ProcessState &in_process_state, AnimationNodeInstance &in_instance, const AnimationMixer::PlaybackInfo &in_playback_info, bool in_test_only) {
	const double amount = in_instance.get_parameter_sub_amount();
	Pass pass{ in_process_state, in_instance, in_playback_info, in_test_only };
	// Out = Sub.Transform3D^(-1) * In.Transform3D, so the subtraction is blended first.
	_blend_weighted(pass, 1, -amount, FILTER_PASS);
	return _blend_weighted(pass, 0, 1.0, FILTER_IGNORE);
}

AnimationNodeSub2::AnimationNodeSub2() {
	add_input("in");
	add_input("sub");
}
