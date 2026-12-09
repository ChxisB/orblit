/**************************************************************************/
/*  entity_translation.cpp                                                */

#include "scene/stage/entity.h"

void Entity::set_auto_translate_mode(AutoTranslateMode in_mode) {
	RETURN_IF_WRONG_THREAD
	if (data.auto_translate_mode == in_mode) {
		return;
	}
	// The root has no parent to inherit from.
	if (in_mode == AUTO_TRANSLATE_MODE_INHERIT && data.tree && !data.parent) {
		RETURN_AFTER_ERROR_MSG("The root node can't be set to Inherit auto translate mode.");
	}

	data.auto_translate_mode = in_mode;
	data.is_auto_translating = in_mode != AUTO_TRANSLATE_MODE_DISABLED;
	data.is_auto_translate_dirty = true;

	propagate_notification(NOTIFICATION_TRANSLATION_CHANGED);
}

Entity::AutoTranslateMode Entity::get_auto_translate_mode() const {
	return data.auto_translate_mode;
}

bool Entity::can_auto_translate() const {
	ERR_READ_THREAD_GUARD_V(false);
	if (!data.is_auto_translate_dirty || data.auto_translate_mode != AUTO_TRANSLATE_MODE_INHERIT) {
		return data.is_auto_translating;
	}
	data.is_auto_translate_dirty = false;

	// The nearest ancestor with a mode of its own decides. Without one the cached answer stands.
	const Entity *source = data.parent;
	while (source && source->data.auto_translate_mode == AUTO_TRANSLATE_MODE_INHERIT) {
		source = source->data.parent;
	}
	if (source) {
		data.is_auto_translating = source->data.auto_translate_mode == AUTO_TRANSLATE_MODE_ALWAYS;
	}
	return data.is_auto_translating;
}

StringName Entity::get_translation_domain() const {
	ERR_READ_THREAD_GUARD_V(StringName());
	// An inherited domain is looked up on first use after a change, then kept.
	if (data.is_translation_domain_inherited && data.is_translation_domain_dirty) {
		const_cast<Entity *>(this)->_translation_domain = data.parent ? data.parent->get_translation_domain() : StringName();
		data.is_translation_domain_dirty = false;
	}
	return _translation_domain;
}

void Entity::set_translation_domain(const StringName &in_domain) {
	RETURN_IF_WRONG_THREAD
	const bool already_set = !data.is_translation_domain_inherited && _translation_domain == in_domain;
	if (already_set) {
		return;
	}
	_translation_domain = in_domain;
	data.is_translation_domain_inherited = false;
	data.is_translation_domain_dirty = false;
	_propagate_translation_domain_dirty();
}

void Entity::set_translation_domain_inherited() {
	RETURN_IF_WRONG_THREAD
	if (data.is_translation_domain_inherited) {
		return;
	}
	data.is_translation_domain_inherited = true;
	data.is_translation_domain_dirty = true;
	_propagate_translation_domain_dirty();
}

// Only descendants that inherit are affected. Each one hears about it after its own branch.
void Entity::_propagate_translation_domain_dirty() {
	for (const KeyValue<StringName, Entity *> &entry : data.children) {
		Entity *child = entry.value;
		if (child->data.is_translation_domain_inherited) {
			child->data.is_translation_domain_dirty = true;
			child->_propagate_translation_domain_dirty();
		}
	}
	if (is_inside_stage() && data.auto_translate_mode != AUTO_TRANSLATE_MODE_DISABLED) {
		notification(NOTIFICATION_TRANSLATION_CHANGED);
	}
}
