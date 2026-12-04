/**************************************************************************/
/*  theme_owner.cpp                                                       */

#include "theme_owner.h"

#include "core/object/callable_mp.h"
#include "scene/stage/window.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/control.h"

// Theme owner node.

void ThemeOwner::set_owner_node(Entity *in_node_arg) {
	RETURN_IF(in_node_arg && !Object::cast_to<Control>(in_node_arg) && !Object::cast_to<Window>(in_node_arg));
	owner_node = in_node_arg;
}

void ThemeOwner::set_owner_context(ThemeContext *in_context_arg, bool in_propagate) {
	ThemeContext *default_context = ThemeDB::get_singleton()->get_default_theme_context();

	if (owner_context && owner_context->is_connected(CoreStringName(changed), member_callable(this, &ThemeOwner::_owner_context_changed))) {
		owner_context->disconnect(CoreStringName(changed), member_callable(this, &ThemeOwner::_owner_context_changed));
	} else if (default_context->is_connected(CoreStringName(changed), member_callable(this, &ThemeOwner::_owner_context_changed))) {
		default_context->disconnect(CoreStringName(changed), member_callable(this, &ThemeOwner::_owner_context_changed));
	}

	owner_context = in_context_arg;

	if (owner_context) {
		owner_context->connect(CoreStringName(changed), member_callable(this, &ThemeOwner::_owner_context_changed));
	} else {
		default_context->connect(CoreStringName(changed), member_callable(this, &ThemeOwner::_owner_context_changed));
	}

	if (in_propagate) {
		_owner_context_changed();
	}
}

void ThemeOwner::_owner_context_changed() {
	if (!holder->is_inside_stage()) {
		// We ignore theme changes outside of tree, because NOTIFICATION_ENTER_STAGE covers everything.
		return;
	}

	Control *c = Object::cast_to<Control>(holder);
	Window *w = c == nullptr ? Object::cast_to<Window>(holder) : nullptr;

	if (c) {
		c->notification(Control::NOTIFICATION_THEME_CHANGED);
	} else if (w) {
		w->notification(Window::NOTIFICATION_THEME_CHANGED);
	}
}

ThemeContext *ThemeOwner::_get_active_owner_context() const {
	if (owner_context) {
		return owner_context;
	}

	return ThemeDB::get_singleton()->get_default_theme_context();
}

// Theme propagation.

void ThemeOwner::assign_theme_on_parented(Entity *in_for_node) {
	// We check if there are any themes affecting the parent. If that's the case
	// its children also need to be affected.
	// We don't notify here because `NOTIFICATION_THEME_CHANGED` will be handled
	// a bit later by `NOTIFICATION_ENTER_STAGE`.

	Entity *parent = in_for_node->get_parent();

	Control *parent_c = Object::cast_to<Control>(parent);
	if (parent_c && parent_c->has_theme_owner_node()) {
		propagate_theme_changed(in_for_node, parent_c->get_theme_owner_node(), false, true);
	} else {
		Window *parent_w = Object::cast_to<Window>(parent);
		if (parent_w && parent_w->has_theme_owner_node()) {
			propagate_theme_changed(in_for_node, parent_w->get_theme_owner_node(), false, true);
		}
	}
}

void ThemeOwner::clear_theme_on_unparented(Entity *in_for_node) {
	// We check if there were any themes affecting the parent. If that's the case
	// its children need were also affected and need to be updated.
	// We don't notify because we're exiting the tree, and it's not important.

	Entity *parent = in_for_node->get_parent();

	Control *parent_c = Object::cast_to<Control>(parent);
	if (parent_c && parent_c->has_theme_owner_node()) {
		propagate_theme_changed(in_for_node, nullptr, false, true);
	} else {
		Window *parent_w = Object::cast_to<Window>(parent);
		if (parent_w && parent_w->has_theme_owner_node()) {
			propagate_theme_changed(in_for_node, nullptr, false, true);
		}
	}
}

void ThemeOwner::propagate_theme_changed(Entity *in_to_node, Entity *in_owner_node, bool in_notify, bool in_assign) {
	Control *c = Object::cast_to<Control>(in_to_node);
	Window *w = c == nullptr ? Object::cast_to<Window>(in_to_node) : nullptr;

	if (!c && !w) {
		// Theme inheritance chains are broken by nodes that aren't Control or Window.
		return;
	}

	bool assign = in_assign;
	if (c) {
		if (c != in_owner_node && c->get_theme().is_valid()) {
			// Has a theme, so we don't want to change the theme owner,
			// but we still want to propagate in case this child has theme items
			// it inherits from the theme this node uses.
			assign = false;
		}

		if (assign) {
			c->set_theme_owner_node(in_owner_node);
		}

		if (in_notify) {
			c->notification(Control::NOTIFICATION_THEME_CHANGED);
		}
	} else if (w) {
		if (w != in_owner_node && w->get_theme().is_valid()) {
			// Same as above.
			assign = false;
		}

		if (assign) {
			w->set_theme_owner_node(in_owner_node);
		}

		if (in_notify) {
			w->notification(Window::NOTIFICATION_THEME_CHANGED);
		}
	}

	for (int i = 0; i < in_to_node->get_child_count(); i++) {
		propagate_theme_changed(in_to_node->get_child(i), in_owner_node, in_notify, assign);
	}
}

// Theme lookup.

void ThemeOwner::get_theme_type_dependencies(const Entity *in_for_node, const StringName &in_theme_type, Vector<StringName> &out_result) const {
	const Control *for_c = Object::cast_to<Control>(in_for_node);
	const Window *for_w = Object::cast_to<Window>(in_for_node);
	RETURN_IF_MSG(!for_c && !for_w, "Only Control and Window nodes and derivatives can be polled for theming.");

	StringName type_name = in_for_node->get_class_name();
	StringName type_variation;
	if (for_c) {
		type_variation = for_c->get_theme_type_variation();
	} else if (for_w) {
		type_variation = for_w->get_theme_type_variation();
	}

	// If we are looking for dependencies of the current class (or a variation of it), check relevant themes.
	if (in_theme_type == StringName() || in_theme_type == type_name || in_theme_type == type_variation) {
		// We need one theme that can give us a valid dependency chain. It must be complete
		// (i.e. variations can depend on other variations, but only within the same theme,
		// and eventually the chain must lead to native types).

		// First, look through themes owned by nodes in the tree.
		Entity *current_owner = owner_node;

		while (current_owner) {
			Ref<Theme> owner_theme = _get_owner_node_theme(current_owner);
			if (owner_theme.is_valid() && owner_theme->get_type_variation_base(type_variation) != StringName()) {
				owner_theme->get_type_dependencies(type_name, type_variation, out_result);
				return;
			}

			current_owner = _get_next_owner_node(current_owner);
		}

		// Second, check global contexts.
		ThemeContext *global_context = _get_active_owner_context();
		for (const Ref<Theme> &theme : global_context->get_themes()) {
			if (theme.is_valid() && theme->get_type_variation_base(type_variation) != StringName()) {
				theme->get_type_dependencies(type_name, type_variation, out_result);
				return;
			}
		}

		// If nothing was found, get the native dependencies for the current class.
		ThemeDB::get_singleton()->get_native_type_dependencies(type_name, out_result);
		return;
	}

	// Otherwise, get the native dependencies for the provided theme type.
	ThemeDB::get_singleton()->get_native_type_dependencies(in_theme_type, out_result);
}

Variant ThemeOwner::get_theme_item_in_types(Theme::DataType in_data_type, const StringName &in_name_arg, const Vector<StringName> &in_theme_types) {
	RETURN_VALUE_IF_MSG(in_theme_types.is_empty(), Variant(), "At least one theme type must be specified.");

	// First, look through each control or window node in the branch, until no valid parent can be found.
	// Only nodes with a theme resource attached are considered.
	Entity *current_owner = owner_node;

	while (current_owner) {
		// For each theme resource check the theme types provided and see if in_name_arg exists with any of them.
		for (const StringName &E : in_theme_types) {
			Ref<Theme> owner_theme = _get_owner_node_theme(current_owner);

			if (owner_theme.is_valid() && owner_theme->has_theme_item(in_data_type, in_name_arg, E)) {
				return owner_theme->get_theme_item(in_data_type, in_name_arg, E);
			}
		}

		current_owner = _get_next_owner_node(current_owner);
	}

	// Second, check global themes from the appropriate context.
	ThemeContext *global_context = _get_active_owner_context();
	for (const Ref<Theme> &theme : global_context->get_themes()) {
		if (theme.is_valid()) {
			for (const StringName &E : in_theme_types) {
				if (theme->has_theme_item(in_data_type, in_name_arg, E)) {
					return theme->get_theme_item(in_data_type, in_name_arg, E);
				}
			}
		}
	}

	// Finally, if no match exists, use any type to return the default/empty value.
	return global_context->get_fallback_theme()->get_theme_item(in_data_type, in_name_arg, StringName());
}

bool ThemeOwner::has_theme_item_in_types(Theme::DataType in_data_type, const StringName &in_name_arg, const Vector<StringName> &in_theme_types) {
	RETURN_VALUE_IF_MSG(in_theme_types.is_empty(), false, "At least one theme type must be specified.");

	// First, look through each control or window node in the branch, until no valid parent can be found.
	// Only nodes with a theme resource attached are considered.
	Entity *current_owner = owner_node;

	while (current_owner) {
		// For each theme resource check the theme types provided and see if in_name_arg exists with any of them.
		for (const StringName &E : in_theme_types) {
			Ref<Theme> owner_theme = _get_owner_node_theme(current_owner);

			if (owner_theme.is_valid() && owner_theme->has_theme_item(in_data_type, in_name_arg, E)) {
				return true;
			}
		}

		current_owner = _get_next_owner_node(current_owner);
	}

	// Second, check global themes from the appropriate context.
	ThemeContext *global_context = _get_active_owner_context();
	for (const Ref<Theme> &theme : global_context->get_themes()) {
		if (theme.is_valid()) {
			for (const StringName &E : in_theme_types) {
				if (theme->has_theme_item(in_data_type, in_name_arg, E)) {
					return true;
				}
			}
		}
	}

	// Finally, if no match exists, return false.
	return false;
}

float ThemeOwner::get_theme_default_base_scale() {
	// First, look through each control or window node in the branch, until no valid parent can be found.
	// Only nodes with a theme resource attached are considered.
	// For each theme resource see if their assigned theme has the default value defined and valid.
	Entity *current_owner = owner_node;

	while (current_owner) {
		Ref<Theme> owner_theme = _get_owner_node_theme(current_owner);

		if (owner_theme.is_valid() && owner_theme->has_default_base_scale()) {
			return owner_theme->get_default_base_scale();
		}

		current_owner = _get_next_owner_node(current_owner);
	}

	// Second, check global themes from the appropriate context.
	ThemeContext *global_context = _get_active_owner_context();
	for (const Ref<Theme> &theme : global_context->get_themes()) {
		if (theme.is_valid()) {
			if (theme->has_default_base_scale()) {
				return theme->get_default_base_scale();
			}
		}
	}

	// Finally, if no match exists, return the universal default.
	return ThemeDB::get_singleton()->get_fallback_base_scale();
}

Ref<Font> ThemeOwner::get_theme_default_font() {
	// First, look through each control or window node in the branch, until no valid parent can be found.
	// Only nodes with a theme resource attached are considered.
	// For each theme resource see if their assigned theme has the default value defined and valid.
	Entity *current_owner = owner_node;

	while (current_owner) {
		Ref<Theme> owner_theme = _get_owner_node_theme(current_owner);

		if (owner_theme.is_valid() && owner_theme->has_default_font()) {
			return owner_theme->get_default_font();
		}

		current_owner = _get_next_owner_node(current_owner);
	}

	// Second, check global themes from the appropriate context.
	ThemeContext *global_context = _get_active_owner_context();
	for (const Ref<Theme> &theme : global_context->get_themes()) {
		if (theme.is_valid()) {
			if (theme->has_default_font()) {
				return theme->get_default_font();
			}
		}
	}

	// Finally, if no match exists, return the universal default.
	return ThemeDB::get_singleton()->get_fallback_font();
}

int ThemeOwner::get_theme_default_font_size() {
	// First, look through each control or window node in the branch, until no valid parent can be found.
	// Only nodes with a theme resource attached are considered.
	// For each theme resource see if their assigned theme has the default value defined and valid.
	Entity *current_owner = owner_node;

	while (current_owner) {
		Ref<Theme> owner_theme = _get_owner_node_theme(current_owner);

		if (owner_theme.is_valid() && owner_theme->has_default_font_size()) {
			return owner_theme->get_default_font_size();
		}

		current_owner = _get_next_owner_node(current_owner);
	}

	// Second, check global themes from the appropriate context.
	ThemeContext *global_context = _get_active_owner_context();
	for (const Ref<Theme> &theme : global_context->get_themes()) {
		if (theme.is_valid()) {
			if (theme->has_default_font_size()) {
				return theme->get_default_font_size();
			}
		}
	}

	// Finally, if no match exists, return the universal default.
	return ThemeDB::get_singleton()->get_fallback_font_size();
}

Ref<Theme> ThemeOwner::_get_owner_node_theme(Entity *in_owner_node) const {
	const Control *owner_c = Object::cast_to<Control>(in_owner_node);
	if (owner_c) {
		return owner_c->get_theme();
	}

	const Window *owner_w = Object::cast_to<Window>(in_owner_node);
	if (owner_w) {
		return owner_w->get_theme();
	}

	return Ref<Theme>();
}

Entity *ThemeOwner::_get_next_owner_node(Entity *in_from_node) const {
	Entity *parent = in_from_node->get_parent();

	Control *parent_c = Object::cast_to<Control>(parent);
	if (parent_c) {
		return parent_c->get_theme_owner_node();
	} else {
		Window *parent_w = Object::cast_to<Window>(parent);
		if (parent_w) {
			return parent_w->get_theme_owner_node();
		}
	}

	return nullptr;
}

static void add_type_variations(const Ref<Theme> &theme, const StringName &class_name, List<StringName> &out_names) {
	if (theme.is_valid()) {
		theme->get_type_variation_list(class_name, &out_names);
	}
}

String theme_type_variation_hint(const Entity &entity, const Ref<Theme> &own_theme) {
	const StringName class_name = entity.get_class_name();
	List<StringName> names;
	add_type_variations(ThemeDB::get_singleton()->get_default_theme(), class_name, names);
	// Themes are inherited through controls and windows. Anything else ends the chain.
	for (Entity *holder = entity.get_parent(); holder; holder = holder->get_parent()) {
		const Control *control = Object::cast_to<Control>(holder);
		const Window *window = Object::cast_to<Window>(holder);
		if (!control && !window) {
			break;
		}
		add_type_variations(control ? control->get_theme() : window->get_theme(), class_name, names);
	}
	add_type_variations(own_theme, class_name, names);
	add_type_variations(ThemeDB::get_singleton()->get_project_theme(), class_name, names);
	names.sort_custom<StringName::AlphCompare>();

	String hint;
	for (const StringName &name : names) {
		hint += String(name) + ",";
	}
	return hint;
}
