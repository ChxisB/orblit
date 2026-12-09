/**************************************************************************/
/*  entity_input.cpp                                                      */

#include "core/object/class_registry.h"
#include "scene/stage/entity.h"
#include "scene/stage/viewport.h"

// A viewport hands input to the members of one group per kind, so listening means being in that group.
void Entity::_set_input_group(bool in_listening, const char *in_prefix) {
	if (!is_inside_stage()) {
		return;
	}
	const String group = in_prefix + itos(get_viewport()->get_instance_id());
	if (in_listening) {
		add_to_group(group);
	} else {
		remove_from_group(group);
	}
}

void Entity::set_input_enabled(bool in_enable) {
	RETURN_IF_WRONG_THREAD
	if (in_enable != data.input) {
		data.input = in_enable;
		_set_input_group(in_enable, "_vp_input");
	}
}

bool Entity::is_input_enabled() const {
	return data.input;
}

void Entity::set_shortcut_input_enabled(bool in_enable) {
	RETURN_IF_WRONG_THREAD
	if (in_enable != data.shortcut_input) {
		data.shortcut_input = in_enable;
		_set_input_group(in_enable, "_vp_shortcut_input");
	}
}

bool Entity::is_shortcut_input_enabled() const {
	return data.shortcut_input;
}

void Entity::set_unhandled_input_enabled(bool in_enable) {
	RETURN_IF_WRONG_THREAD
	if (in_enable != data.unhandled_input) {
		data.unhandled_input = in_enable;
		_set_input_group(in_enable, "_vp_unhandled_input");
	}
}

bool Entity::is_unhandled_input_enabled() const {
	return data.unhandled_input;
}

void Entity::set_unhandled_key_input_enabled(bool in_enable) {
	RETURN_IF_WRONG_THREAD
	if (in_enable != data.unhandled_key_input) {
		data.unhandled_key_input = in_enable;
		_set_input_group(in_enable, "_vp_unhandled_key_input");
	}
}

bool Entity::is_unhandled_key_input_enabled() const {
	return data.unhandled_key_input;
}

// Events the engine makes for itself are not shown to scripts.
static bool entity_script_sees(const Ref<InputEvent> &in_event) {
	return in_event->get_device() != InputEvent::DEVICE_ID_INTERNAL;
}

// The native handler runs only while the event is still unclaimed. A script may claim it or remove the entity.
bool Entity::_can_take_input() const {
	return is_inside_stage() && get_viewport() && !get_viewport()->is_input_handled();
}

void Entity::_call_input(const Ref<InputEvent> &in_event) {
	if (entity_script_sees(in_event)) {
		ORBLIT_VIRTUAL_CALL(_input, in_event);
	}
	if (_can_take_input()) {
		input(in_event);
	}
}

void Entity::_call_shortcut_input(const Ref<InputEvent> &in_event) {
	if (entity_script_sees(in_event)) {
		ORBLIT_VIRTUAL_CALL(_shortcut_input, in_event);
	}
	if (_can_take_input()) {
		shortcut_input(in_event);
	}
}

void Entity::_call_unhandled_input(const Ref<InputEvent> &in_event) {
	if (entity_script_sees(in_event)) {
		ORBLIT_VIRTUAL_CALL(_unhandled_input, in_event);
	}
	if (_can_take_input()) {
		unhandled_input(in_event);
	}
}

void Entity::_call_unhandled_key_input(const Ref<InputEvent> &in_event) {
	if (entity_script_sees(in_event)) {
		ORBLIT_VIRTUAL_CALL(_unhandled_key_input, in_event);
	}
	if (_can_take_input()) {
		unhandled_key_input(in_event);
	}
}

// The native handlers do nothing until a derived class takes them over.
void Entity::input(const Ref<InputEvent> &in_event) {}
void Entity::shortcut_input(const Ref<InputEvent> &in_key_event) {}
void Entity::unhandled_input(const Ref<InputEvent> &in_event) {}
void Entity::unhandled_key_input(const Ref<InputEvent> &in_key_event) {}
