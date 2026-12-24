/**************************************************************************/
/*  animation_node_state_machine_transition.cpp                           */

#include "core/object/class_registry.h"
#include "scene/animation/animation_node_state_machine.h"

void AnimationNodeStateMachineTransition::set_switch_mode(SwitchMode in_mode) {
	crossfade.switch_mode = in_mode;
}

AnimationNodeStateMachineTransition::SwitchMode AnimationNodeStateMachineTransition::get_switch_mode() const {
	return crossfade.switch_mode;
}

void AnimationNodeStateMachineTransition::set_advance_mode(AdvanceMode in_mode) {
	advance.mode = in_mode;
}

AnimationNodeStateMachineTransition::AdvanceMode AnimationNodeStateMachineTransition::get_advance_mode() const {
	return advance.mode;
}

void AnimationNodeStateMachineTransition::set_advance_condition(const StringName &in_condition) {
	String cs = in_condition;
	// The name becomes part of a parameter path.
	RETURN_IF(cs.contains_char('/') || cs.contains_char(':'));
	advance.condition = in_condition;
	advance.condition_parameter = cs.is_empty() ? StringName() : StringName("conditions/" + cs);
	emit_signal(CACHED_NAME("advance_condition_changed"));
}

StringName AnimationNodeStateMachineTransition::get_advance_condition() const {
	return advance.condition;
}

StringName AnimationNodeStateMachineTransition::get_advance_condition_name() const {
	return advance.condition_parameter;
}

void AnimationNodeStateMachineTransition::set_advance_expression(const String &in_expression) {
	advance.expression_text = in_expression;

	const String source = in_expression.strip_edges();
	if (source.is_empty()) {
		advance.expression.unref();
		return;
	}
	if (advance.expression.is_null()) {
		advance.expression.instantiate();
	}
	advance.expression->parse(source);
}

String AnimationNodeStateMachineTransition::get_advance_expression() const {
	return advance.expression_text;
}

void AnimationNodeStateMachineTransition::set_xfade_time(float in_xfade) {
	RETURN_IF(in_xfade < 0);
	crossfade.time = in_xfade;
	emit_changed();
}

float AnimationNodeStateMachineTransition::get_xfade_time() const {
	return crossfade.time;
}

void AnimationNodeStateMachineTransition::set_xfade_curve(const Ref<Curve> &in_curve) {
	crossfade.curve = in_curve;
	emit_changed();
}

Ref<Curve> AnimationNodeStateMachineTransition::get_xfade_curve() const {
	return crossfade.curve;
}

void AnimationNodeStateMachineTransition::set_break_loop_at_end(bool in_enable) {
	crossfade.break_loop_at_end = in_enable;
	emit_changed();
}

bool AnimationNodeStateMachineTransition::is_loop_broken_at_end() const {
	return crossfade.break_loop_at_end;
}

void AnimationNodeStateMachineTransition::set_reset(bool in_reset) {
	crossfade.reset = in_reset;
	emit_changed();
}

bool AnimationNodeStateMachineTransition::is_reset() const {
	return crossfade.reset;
}

void AnimationNodeStateMachineTransition::set_priority(int in_priority) {
	priority = in_priority;
	emit_changed();
}

int AnimationNodeStateMachineTransition::get_priority() const {
	return priority;
}

void AnimationNodeStateMachineTransition::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_switch_mode", "mode"), &AnimationNodeStateMachineTransition::set_switch_mode);
	ClassRegistry::bind_method(D_METHOD("get_switch_mode"), &AnimationNodeStateMachineTransition::get_switch_mode);

	ClassRegistry::bind_method(D_METHOD("set_advance_mode", "mode"), &AnimationNodeStateMachineTransition::set_advance_mode);
	ClassRegistry::bind_method(D_METHOD("get_advance_mode"), &AnimationNodeStateMachineTransition::get_advance_mode);

	ClassRegistry::bind_method(D_METHOD("set_advance_condition", "name"), &AnimationNodeStateMachineTransition::set_advance_condition);
	ClassRegistry::bind_method(D_METHOD("get_advance_condition"), &AnimationNodeStateMachineTransition::get_advance_condition);

	ClassRegistry::bind_method(D_METHOD("set_xfade_time", "secs"), &AnimationNodeStateMachineTransition::set_xfade_time);
	ClassRegistry::bind_method(D_METHOD("get_xfade_time"), &AnimationNodeStateMachineTransition::get_xfade_time);

	ClassRegistry::bind_method(D_METHOD("set_xfade_curve", "curve"), &AnimationNodeStateMachineTransition::set_xfade_curve);
	ClassRegistry::bind_method(D_METHOD("get_xfade_curve"), &AnimationNodeStateMachineTransition::get_xfade_curve);

	ClassRegistry::bind_method(D_METHOD("set_break_loop_at_end", "enable"), &AnimationNodeStateMachineTransition::set_break_loop_at_end);
	ClassRegistry::bind_method(D_METHOD("is_loop_broken_at_end"), &AnimationNodeStateMachineTransition::is_loop_broken_at_end);

	ClassRegistry::bind_method(D_METHOD("set_reset", "reset"), &AnimationNodeStateMachineTransition::set_reset);
	ClassRegistry::bind_method(D_METHOD("is_reset"), &AnimationNodeStateMachineTransition::is_reset);

	ClassRegistry::bind_method(D_METHOD("set_priority", "priority"), &AnimationNodeStateMachineTransition::set_priority);
	ClassRegistry::bind_method(D_METHOD("get_priority"), &AnimationNodeStateMachineTransition::get_priority);

	ClassRegistry::bind_method(D_METHOD("set_advance_expression", "text"), &AnimationNodeStateMachineTransition::set_advance_expression);
	ClassRegistry::bind_method(D_METHOD("get_advance_expression"), &AnimationNodeStateMachineTransition::get_advance_expression);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "xfade_time", PROPERTY_HINT_RANGE, "0,240,0.01,suffix:s"), "set_xfade_time", "get_xfade_time");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "xfade_curve", PROPERTY_HINT_RESOURCE_TYPE, Curve::get_static_class_name()), "set_xfade_curve", "get_xfade_curve");

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "break_loop_at_end"), "set_break_loop_at_end", "is_loop_broken_at_end");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "reset"), "set_reset", "is_reset");

	ADD_PROPERTY(PropertyInfo(Variant::INT, "priority", PROPERTY_HINT_RANGE, "0,32,1"), "set_priority", "get_priority");
	ADD_GROUP("Switch", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "switch_mode", PROPERTY_HINT_ENUM, "Immediate,Sync,At End"), "set_switch_mode", "get_switch_mode");
	ADD_GROUP("Advance", "advance_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "advance_mode", PROPERTY_HINT_ENUM, "Disabled,Enabled,Auto"), "set_advance_mode", "get_advance_mode");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "advance_condition"), "set_advance_condition", "get_advance_condition");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "advance_expression", PROPERTY_HINT_EXPRESSION, ""), "set_advance_expression", "get_advance_expression");

	BIND_ENUM_VALUE(SWITCH_MODE_IMMEDIATE);
	BIND_ENUM_VALUE(SWITCH_MODE_SYNC);
	BIND_ENUM_VALUE(SWITCH_MODE_AT_END);

	BIND_ENUM_VALUE(ADVANCE_MODE_DISABLED);
	BIND_ENUM_VALUE(ADVANCE_MODE_ENABLED);
	BIND_ENUM_VALUE(ADVANCE_MODE_AUTO);

	ADD_SIGNAL(MethodInfo("advance_condition_changed"));
}

AnimationNodeStateMachineTransition::AnimationNodeStateMachineTransition() {
}
