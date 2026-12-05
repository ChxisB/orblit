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

	void set_item_id(const StringName &in_item_id) { item_id = in_item_id; }
	StringName get_item_id() const { return item_id; }
	void set_display_name(const String &in_display_name) { display_name = in_display_name; }
	String get_display_name() const { return display_name; }
	void set_description(const String &in_description) { description = in_description; }
	String get_description() const { return description; }
	void set_icon(const Ref<Texture2D> &in_icon) { icon = in_icon; }
	Ref<Texture2D> get_icon() const { return icon; }
	void set_max_stack(int in_max_stack) { max_stack = MAX(in_max_stack, 1); }
	int get_max_stack() const { return max_stack; }
	void set_weight(float in_weight) { weight = MAX(in_weight, 0.0f); }
	float get_weight() const { return weight; }
};
