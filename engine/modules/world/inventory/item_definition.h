/**************************************************************************/
/*  item_definition.h                                                     */

#pragma once

#include "inventory_table.h"

#include "core/io/resource.h"
#include "scene/resources/texture.h"

// One kind of item, written in the inspector: a potion, a key, a stack of arrows. An inventory finds it by item_id.
class ItemDefinition final : public Resource {
	ORBLIT_CLASS(ItemDefinition, Resource);

	StringName item_id;
	String display_name;
	String description;
	Ref<Texture2D> icon;
	int max_stack = 1;
	float weight = 0.0f;

protected:
	static void register_members();

public:
	[[nodiscard]] ItemRules get_rules() const { return { max_stack, weight }; }

	void set_item_id(const StringName &p_item_id) { item_id = p_item_id; }
	StringName get_item_id() const { return item_id; }
	void set_display_name(const String &p_display_name) { display_name = p_display_name; }
	String get_display_name() const { return display_name; }
	void set_description(const String &p_description) { description = p_description; }
	String get_description() const { return description; }
	void set_icon(const Ref<Texture2D> &p_icon) { icon = p_icon; }
	Ref<Texture2D> get_icon() const { return icon; }
	void set_max_stack(int p_max_stack) { max_stack = MAX(p_max_stack, 1); }
	int get_max_stack() const { return max_stack; }
	void set_weight(float p_weight) { weight = MAX(p_weight, 0.0f); }
	float get_weight() const { return weight; }
};
