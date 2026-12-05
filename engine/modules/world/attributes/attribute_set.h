/**************************************************************************/
/*  attribute_set.h                                                       */

#pragma once

#include "attribute_definition.h"
#include "attribute_table.h"

#include "core/variant/typed_array.h"
#include "scene/stage/entity.h"

// The stats of one actor, such as a player's health, stamina and speed. It wraps an AttributeTable and turns
// the table's queued changes into signals. It steps only while a timed modifier or a regenerating pool needs it.
class AttributeSet final : public Entity {
	ORBLIT_CLASS(AttributeSet, Entity);

public:
	// The values match AttributeTable::ModifierKind, so a cast converts one to the other.
	enum ModifierKind {
		MODIFIER_FLAT = AttributeTable::MODIFIER_FLAT,
		MODIFIER_PERCENT = AttributeTable::MODIFIER_PERCENT,
		MODIFIER_SET = AttributeTable::MODIFIER_SET,
	};

private:
	TypedArray<AttributeDefinition> definitions;
	AttributeTable table;

	void _rebuild();
	void _publish();
	[[nodiscard]] int _find_or_report(const StringName &p_attribute) const;

protected:
	void _notification(int p_what);
	static void register_members();

public:
	void set_definitions(const TypedArray<AttributeDefinition> &p_definitions);
	TypedArray<AttributeDefinition> get_definitions() const { return definitions; }

	void add_attribute(const Ref<AttributeDefinition> &p_definition);
	bool has_attribute(const StringName &p_attribute) const { return table.find(p_attribute) >= 0; }

	float get_value(const StringName &p_attribute) const;
	float get_current(const StringName &p_attribute) const;
	float get_base(const StringName &p_attribute) const;
	void set_base(const StringName &p_attribute, float p_base);
	void set_current(const StringName &p_attribute, float p_current);
	void change_current(const StringName &p_attribute, float p_amount);

	// A duration of zero or less lasts until the source is removed.
	void add_modifier(const StringName &p_attribute, const StringName &p_source, ModifierKind p_kind, float p_amount, float p_duration = 0.0f);
	bool has_modifier(const StringName &p_attribute, const StringName &p_source, ModifierKind p_kind) const;
	void remove_modifiers(const StringName &p_source);

	PackedStringArray get_configuration_warnings() const override;
};

VARIANT_ENUM_CAST(AttributeSet::ModifierKind)
