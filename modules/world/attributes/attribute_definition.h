/**************************************************************************/
/*  attribute_definition.h                                                */

#pragma once

#include "attribute_table.h"

#include "core/io/resource.h"

// One row of an attribute set, written in the inspector. The set copies it into a table when it starts.
class AttributeDefinition : public Resource {
	ORBLIT_CLASS(AttributeDefinition, Resource);

	AttributeTable::Spec spec;

protected:
	static void register_members();

public:
	[[nodiscard]] AttributeTable::Spec get_spec() const { return spec; }

	void set_attribute_name(const StringName &in_name_arg) { spec.name = in_name_arg; }
	StringName get_attribute_name() const { return spec.name; }
	void set_base_value(float in_base) { spec.base = in_base; }
	float get_base_value() const { return spec.base; }
	void set_minimum(float in_minimum) { spec.minimum = in_minimum; }
	float get_minimum() const { return spec.minimum; }
	void set_maximum(float in_maximum) { spec.maximum = in_maximum; }
	float get_maximum() const { return spec.maximum; }
	void set_pool(bool in_pool) { spec.is_pool = in_pool; }
	bool is_pool() const { return spec.is_pool; }
	void set_regeneration(float in_rate) { spec.regeneration = in_rate; }
	float get_regeneration() const { return spec.regeneration; }
};
