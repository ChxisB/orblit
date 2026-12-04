/**************************************************************************/
/*  theme_owner.h                                                         */

#pragma once

#include "core/object/object.h"
#include "scene/resources/theme.h"

class Control;
class Entity;
class ThemeContext;
class Window;

class ThemeOwner : public Object {
	ORBLIT_SOFTCLASS(ThemeOwner, Object);

	Entity *holder = nullptr;

	Entity *owner_node = nullptr;
	ThemeContext *owner_context = nullptr;

	void _owner_context_changed();
	ThemeContext *_get_active_owner_context() const;

	Entity *_get_next_owner_node(Entity *in_from_node) const;
	Ref<Theme> _get_owner_node_theme(Entity *in_owner_node) const;

public:
	// Theme owner node.

	void set_owner_node(Entity *in_node_arg);
	Entity *get_owner_node() const { return owner_node; }
	bool has_owner_node() const { return owner_node != nullptr; }

	void set_owner_context(ThemeContext *in_context_arg, bool in_propagate = true);

	// Theme propagation.

	void assign_theme_on_parented(Entity *in_for_node);
	void clear_theme_on_unparented(Entity *in_for_node);
	void propagate_theme_changed(Entity *in_to_node, Entity *in_owner_node, bool in_notify, bool in_assign);

	// Theme lookup.

	void get_theme_type_dependencies(const Entity *in_for_node, const StringName &in_theme_type, Vector<StringName> &out_result) const;

	Variant get_theme_item_in_types(Theme::DataType in_data_type, const StringName &in_name_arg, const Vector<StringName> &in_theme_types);
	bool has_theme_item_in_types(Theme::DataType in_data_type, const StringName &in_name_arg, const Vector<StringName> &in_theme_types);

	float get_theme_default_base_scale();
	Ref<Font> get_theme_default_font();
	int get_theme_default_font_size();

	ThemeOwner(Entity *in_holder) { holder = in_holder; }
};

// The type variations of the entity's class from every theme that can reach it, as an enum hint.
String theme_type_variation_hint(const Entity &entity, const Ref<Theme> &own_theme);
