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

	void set_attribute_name(const StringName &p_name) { spec.name = p_name; }
	StringName get_attribute_name() const { return spec.name; }
	void set_base_value(float p_base) { spec.base = p_base; }
	float get_base_value() const { return spec.base; }
	void set_minimum(float p_minimum) { spec.minimum = p_minimum; }
	float get_minimum() const { return spec.minimum; }
	void set_maximum(float p_maximum) { spec.maximum = p_maximum; }
	float get_maximum() const { return spec.maximum; }
	void set_pool(bool p_pool) { spec.is_pool = p_pool; }
	bool is_pool() const { return spec.is_pool; }
	void set_regeneration(float p_rate) { spec.regeneration = p_rate; }
	float get_regeneration() const { return spec.regeneration; }
};
