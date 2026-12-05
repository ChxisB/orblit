/**************************************************************************/
/*  attribute_set.cpp                                                     */

#include "attribute_set.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"

int AttributeSet::_find_or_report(const StringName &in_attribute) const {
	const int attribute = table.find(in_attribute);
	RETURN_VALUE_IF_MSG(attribute < 0, -1, vformat("The attribute set has no attribute named \"%s\".", in_attribute));
	return attribute;
}

void AttributeSet::_publish() {
	// A handler may change the set again, and that nested call publishes its own changes. So the queue is
	// cleared before the first signal goes out.
	const LocalVector<AttributeTable::Change> changes(table.get_changes());
	table.clear_changes();
	for (const AttributeTable::Change &change : changes) {
		const StringName name = table.get_name(change.attribute);
		switch (change.kind) {
			case AttributeTable::CHANGE_VALUE: {
				emit_signal(CACHED_NAME("value_changed"), name, change.previous, change.current);
			} break;
			case AttributeTable::CHANGE_CURRENT: {
				emit_signal(CACHED_NAME("current_changed"), name, change.previous, change.current);
			} break;
			case AttributeTable::CHANGE_DEPLETED: {
				emit_signal(CACHED_NAME("depleted"), name);
			} break;
		}
	}
	set_step_enabled(!Engine::get_singleton()->is_editor_hint() && table.needs_tick());
}

void AttributeSet::_rebuild() {
	table.clear();
	for (int i = 0; i < definitions.size(); i++) {
		const Ref<AttributeDefinition> definition = definitions[i];
		if (definition.is_valid() && table.add(definition->get_spec()) < 0) {
			PRINT_WARNING(vformat("The attribute \"%s\" is skipped. Its name is empty or taken, or its minimum is above its maximum.", definition->get_attribute_name()));
		}
	}
	_publish();
}

void AttributeSet::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			_publish();
		} break;

		case NOTIFICATION_STEP: {
			table.tick(get_step_delta());
			_publish();
		} break;
	}
}

void AttributeSet::set_definitions(const TypedArray<AttributeDefinition> &in_definitions) {
	definitions = in_definitions;
	_rebuild();
}

void AttributeSet::add_attribute(const Ref<AttributeDefinition> &in_definition) {
	RETURN_IF_MSG(in_definition.is_null(), "An attribute needs a definition.");
	const int added = table.add(in_definition->get_spec());
	RETURN_IF_MSG(added < 0, vformat("The attribute \"%s\" is not added. Its name is empty or taken, or its minimum is above its maximum.", in_definition->get_attribute_name()));
	definitions.push_back(in_definition);
	_publish();
}

float AttributeSet::get_value(const StringName &in_attribute) const {
	const int attribute = _find_or_report(in_attribute);
	return attribute < 0 ? 0.0f : table.get_value(attribute);
}

float AttributeSet::get_current(const StringName &in_attribute) const {
	const int attribute = _find_or_report(in_attribute);
	return attribute < 0 ? 0.0f : table.get_current(attribute);
}

float AttributeSet::get_base(const StringName &in_attribute) const {
	const int attribute = _find_or_report(in_attribute);
	return attribute < 0 ? 0.0f : table.get_base(attribute);
}

void AttributeSet::set_base(const StringName &in_attribute, float in_base) {
	const int attribute = _find_or_report(in_attribute);
	if (attribute >= 0) {
		table.set_base(attribute, in_base);
		_publish();
	}
}

void AttributeSet::set_current(const StringName &in_attribute, float in_current) {
	const int attribute = _find_or_report(in_attribute);
	if (attribute >= 0) {
		table.set_current(attribute, in_current);
		_publish();
	}
}

void AttributeSet::change_current(const StringName &in_attribute, float in_amount) {
	const int attribute = _find_or_report(in_attribute);
	if (attribute >= 0) {
		table.set_current(attribute, table.get_current(attribute) + in_amount);
		_publish();
	}
}

void AttributeSet::add_modifier(const StringName &in_attribute, const StringName &in_source, ModifierKind in_kind, float in_amount, float in_duration) {
	const int attribute = _find_or_report(in_attribute);
	if (attribute < 0) {
		return;
	}
	AttributeTable::Modifier modifier;
	modifier.source = in_source;
	modifier.kind = static_cast<AttributeTable::ModifierKind>(in_kind);
	modifier.amount = in_amount;
	modifier.timed = in_duration > 0.0f;
	modifier.remaining = in_duration;
	table.add_modifier(attribute, modifier);
	_publish();
}

bool AttributeSet::has_modifier(const StringName &in_attribute, const StringName &in_source, ModifierKind in_kind) const {
	const int attribute = _find_or_report(in_attribute);
	return attribute >= 0 && table.has_modifier(attribute, in_source, static_cast<AttributeTable::ModifierKind>(in_kind));
}

void AttributeSet::remove_modifiers(const StringName &in_source) {
	table.remove_source(in_source);
	_publish();
}

PackedStringArray AttributeSet::get_configuration_warnings() const {
	PackedStringArray warnings = Entity::get_configuration_warnings();
	if (definitions.is_empty()) {
		warnings.push_back(RTR("Add at least one definition to Definitions."));
	}
	if (int(table.get_count()) < definitions.size()) {
		warnings.push_back(RTR("A definition is skipped. Names must be filled in and unique, and a minimum must not be above its maximum."));
	}
	return warnings;
}

void AttributeSet::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_definitions", "definitions"), &AttributeSet::set_definitions);
	ClassRegistry::bind_method(D_METHOD("get_definitions"), &AttributeSet::get_definitions);
	ClassRegistry::bind_method(D_METHOD("add_attribute", "definition"), &AttributeSet::add_attribute);
	ClassRegistry::bind_method(D_METHOD("has_attribute", "attribute"), &AttributeSet::has_attribute);
	ClassRegistry::bind_method(D_METHOD("get_value", "attribute"), &AttributeSet::get_value);
	ClassRegistry::bind_method(D_METHOD("get_current", "attribute"), &AttributeSet::get_current);
	ClassRegistry::bind_method(D_METHOD("get_base", "attribute"), &AttributeSet::get_base);
	ClassRegistry::bind_method(D_METHOD("set_base", "attribute", "base"), &AttributeSet::set_base);
	ClassRegistry::bind_method(D_METHOD("set_current", "attribute", "current"), &AttributeSet::set_current);
	ClassRegistry::bind_method(D_METHOD("change_current", "attribute", "amount"), &AttributeSet::change_current);
	ClassRegistry::bind_method(D_METHOD("add_modifier", "attribute", "source", "kind", "amount", "duration"), &AttributeSet::add_modifier, DEFVAL(0.0f));
	ClassRegistry::bind_method(D_METHOD("has_modifier", "attribute", "source", "kind"), &AttributeSet::has_modifier);
	ClassRegistry::bind_method(D_METHOD("remove_modifiers", "source"), &AttributeSet::remove_modifiers);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "definitions", PROPERTY_HINT_ARRAY_TYPE, MAKE_RESOURCE_TYPE_HINT("AttributeDefinition")), "set_definitions", "get_definitions");

	ADD_SIGNAL(MethodInfo("value_changed", PropertyInfo(Variant::STRING_NAME, "attribute"), PropertyInfo(Variant::FLOAT, "previous"), PropertyInfo(Variant::FLOAT, "value")));
	ADD_SIGNAL(MethodInfo("current_changed", PropertyInfo(Variant::STRING_NAME, "attribute"), PropertyInfo(Variant::FLOAT, "previous"), PropertyInfo(Variant::FLOAT, "current")));
	ADD_SIGNAL(MethodInfo("depleted", PropertyInfo(Variant::STRING_NAME, "attribute")));

	BIND_ENUM_VALUE(MODIFIER_FLAT);
	BIND_ENUM_VALUE(MODIFIER_PERCENT);
	BIND_ENUM_VALUE(MODIFIER_SET);
}
