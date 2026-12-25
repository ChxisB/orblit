/**************************************************************************/
/*  editor_dock.cpp                                                       */

#include "editor_dock.h"

#include "core/input/shortcut.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "editor/docks/dock_tab_container.h"
#include "editor/docks/editor_dock_manager.h"

void EditorDock::_set_default_slot_bind(DockSlot in_slot) {
	RETURN_IF(in_slot < DOCK_SLOT_NONE || in_slot >= DOCK_SLOT_MAX);
	default_slot = in_slot;
}

void EditorDock::_emit_changed() {
	emit_signal(CACHED_NAME("_tab_style_changed"));
}

void EditorDock::_validate_property(PropertyInfo &in_property) const {
	if (in_property.name == "accessibility_name") {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

void EditorDock::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_START: {
			set_accessibility_name(get_display_title());
		} break;

		case NOTIFICATION_PARENTED: {
			parent_dock_container = Object::cast_to<DockTabContainer>(get_parent());
		} break;

		case NOTIFICATION_UNPARENTED: {
			parent_dock_container = nullptr;
		} break;
	}
}

void EditorDock::register_members() {
	ClassRegistry::bind_method(D_METHOD("open"), &EditorDock::open);
	ClassRegistry::bind_method(D_METHOD("make_visible"), &EditorDock::make_visible);
	ClassRegistry::bind_method(D_METHOD("close"), &EditorDock::close);

	ClassRegistry::bind_method(D_METHOD("set_title", "title"), &EditorDock::set_title);
	ClassRegistry::bind_method(D_METHOD("get_title"), &EditorDock::get_title);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "title"), "set_title", "get_title");

	ClassRegistry::bind_method(D_METHOD("set_layout_key", "layout_key"), &EditorDock::set_layout_key);
	ClassRegistry::bind_method(D_METHOD("get_layout_key"), &EditorDock::get_layout_key);
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "layout_key"), "set_layout_key", "get_layout_key");

	ClassRegistry::bind_method(D_METHOD("set_global", "global"), &EditorDock::set_global);
	ClassRegistry::bind_method(D_METHOD("is_global"), &EditorDock::is_global);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "global"), "set_global", "is_global");

	ClassRegistry::bind_method(D_METHOD("set_transient", "transient"), &EditorDock::set_transient);
	ClassRegistry::bind_method(D_METHOD("is_transient"), &EditorDock::is_transient);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "transient"), "set_transient", "is_transient");

	ClassRegistry::bind_method(D_METHOD("set_closable", "closable"), &EditorDock::set_closable);
	ClassRegistry::bind_method(D_METHOD("is_closable"), &EditorDock::is_closable);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "closable"), "set_closable", "is_closable");

	ClassRegistry::bind_method(D_METHOD("set_allow_switch_screen", "allow"), &EditorDock::set_allow_switch_screen);
	ClassRegistry::bind_method(D_METHOD("is_allow_switch_screen"), &EditorDock::is_allow_switch_screen);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "allow_switch_screen"), "set_allow_switch_screen", "is_allow_switch_screen");

	ClassRegistry::bind_method(D_METHOD("set_icon_name", "icon_name"), &EditorDock::set_icon_name);
	ClassRegistry::bind_method(D_METHOD("get_icon_name"), &EditorDock::get_icon_name);
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "icon_name"), "set_icon_name", "get_icon_name");

	ClassRegistry::bind_method(D_METHOD("set_dock_icon", "icon"), &EditorDock::set_dock_icon);
	ClassRegistry::bind_method(D_METHOD("get_dock_icon"), &EditorDock::get_dock_icon);
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "dock_icon", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), "set_dock_icon", "get_dock_icon");

	ClassRegistry::bind_method(D_METHOD("set_force_show_icon", "force"), &EditorDock::set_force_show_icon);
	ClassRegistry::bind_method(D_METHOD("get_force_show_icon"), &EditorDock::get_force_show_icon);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "force_show_icon"), "set_force_show_icon", "get_force_show_icon");

	ClassRegistry::bind_method(D_METHOD("set_title_color", "color"), &EditorDock::set_title_color);
	ClassRegistry::bind_method(D_METHOD("get_title_color"), &EditorDock::get_title_color);
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "title_color"), "set_title_color", "get_title_color");

	ClassRegistry::bind_method(D_METHOD("set_dock_shortcut", "shortcut"), &EditorDock::set_dock_shortcut);
	ClassRegistry::bind_method(D_METHOD("get_dock_shortcut"), &EditorDock::get_dock_shortcut);
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "dock_shortcut", PROPERTY_HINT_RESOURCE_TYPE, Shortcut::get_static_class_name()), "set_dock_shortcut", "get_dock_shortcut");

	ClassRegistry::bind_method(D_METHOD("set_default_slot", "slot"), &EditorDock::_set_default_slot_bind);
	ClassRegistry::bind_method(D_METHOD("get_default_slot"), &EditorDock::_get_default_slot_bind);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "default_slot", PROPERTY_HINT_ENUM, "None:-1,Left Side Upper-Left,Left Side Bottom-Left,Left Side Upper-Right,Left Side Bottom-Right,Right Side Upper-Left,Right Side Bottom-Left,Right Side Upper-Right,Right Side Bottom-Right,Bottom,Bottom Left,Bottom Right,Main Screen"), "set_default_slot", "get_default_slot");

	ClassRegistry::bind_method(D_METHOD("set_available_layouts", "layouts"), &EditorDock::set_available_layouts);
	ClassRegistry::bind_method(D_METHOD("get_available_layouts"), &EditorDock::get_available_layouts);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "available_layouts", PROPERTY_HINT_FLAGS, "Vertical:1,Horizontal:2,Floating:4,Main Screen:8"), "set_available_layouts", "get_available_layouts");

	ADD_SIGNAL(MethodInfo("opened"));
	ADD_SIGNAL(MethodInfo("closed"));
	ADD_SIGNAL(MethodInfo("_tab_style_changed"));
	ADD_SIGNAL(MethodInfo("_focused"));

	BIND_FLAG_VALUE(DOCK_LAYOUT_VERTICAL);
	BIND_FLAG_VALUE(DOCK_LAYOUT_HORIZONTAL);
	BIND_FLAG_VALUE(DOCK_LAYOUT_FLOATING);
	BIND_FLAG_VALUE(DOCK_LAYOUT_MAIN_SCREEN);
	BIND_FLAG_VALUE(DOCK_LAYOUT_ALL);

	BIND_ENUM_VALUE(DOCK_SLOT_NONE);
	BIND_ENUM_VALUE(DOCK_SLOT_LEFT_UL);
	BIND_ENUM_VALUE(DOCK_SLOT_LEFT_BL);
	BIND_ENUM_VALUE(DOCK_SLOT_LEFT_UR);
	BIND_ENUM_VALUE(DOCK_SLOT_LEFT_BR);
	BIND_ENUM_VALUE(DOCK_SLOT_RIGHT_UL);
	BIND_ENUM_VALUE(DOCK_SLOT_RIGHT_BL);
	BIND_ENUM_VALUE(DOCK_SLOT_RIGHT_UR);
	BIND_ENUM_VALUE(DOCK_SLOT_RIGHT_BR);
	BIND_ENUM_VALUE(DOCK_SLOT_BOTTOM);
	BIND_ENUM_VALUE(DOCK_SLOT_BOTTOM_L);
	BIND_ENUM_VALUE(DOCK_SLOT_BOTTOM_R);
	BIND_ENUM_VALUE(DOCK_SLOT_MAIN_SCREEN);
	BIND_ENUM_VALUE(DOCK_SLOT_MAX);

	ORBLIT_VIRTUAL_BIND(_update_layout_and_slot, "layout", "slot");
	ORBLIT_VIRTUAL_BIND(_save_layout_to_config, "config", "section");
	ORBLIT_VIRTUAL_BIND(_load_layout_from_config, "config", "section");
}

void EditorDock::open() {
	if (!is_open) {
		EditorDockManager::get_singleton()->open_dock(this, false);
	}
}

void EditorDock::make_visible() {
	EditorDockManager::get_singleton()->open_dock(this, true);
}

void EditorDock::make_floating(int in_screen) {
	if (is_pinned()) {
		return;
	}
	EditorDockManager::get_singleton()->make_dock_floating(this);

	if (in_screen < 0) {
		return;
	}
	Window *current_window = get_window();
	if (current_window) {
		current_window->set_current_screen(in_screen);
	}
}

void EditorDock::close() {
	if (is_open) {
		EditorDockManager::get_singleton()->close_dock(this);
	}
}

void EditorDock::set_title(const String &in_title) {
	if (title == in_title) {
		return;
	}
	title = in_title;
	set_accessibility_name(get_display_title());
	_emit_changed();
}

void EditorDock::set_global(bool in_global) {
	if (global == in_global) {
		return;
	}
	global = in_global;
	if (is_inside_stage()) {
		EditorDockManager::get_singleton()->update_docks_menu();
	}
}

void EditorDock::set_icon_name(const StringName &in_name_arg) {
	if (icon_name == in_name_arg) {
		return;
	}
	icon_name = in_name_arg;
	_emit_changed();
}

void EditorDock::set_dock_icon(const Ref<Texture2D> &in_icon) {
	if (dock_icon == in_icon) {
		return;
	}
	dock_icon = in_icon;
	_emit_changed();
}

void EditorDock::set_force_show_icon(bool in_force) {
	if (force_show_icon == in_force) {
		return;
	}
	force_show_icon = in_force;
	_emit_changed();
}

void EditorDock::set_title_color(const Color &in_color) {
	if (title_color == in_color) {
		return;
	}
	title_color = in_color;
	_emit_changed();
}

void EditorDock::set_dock_shortcut(const Ref<Shortcut> &in_shortcut) {
	if (shortcut == in_shortcut) {
		return;
	}

	const Callable changed_callback = member_callable(this, &EditorDock::_emit_changed);
	if (shortcut.is_valid()) {
		shortcut->disconnect_changed(changed_callback);
	}
	shortcut = in_shortcut;
	if (shortcut.is_valid()) {
		shortcut->connect_changed(changed_callback);
	}
	_emit_changed();
}

Ref<Shortcut> EditorDock::get_dock_shortcut() const {
	return shortcut;
}

void EditorDock::set_default_slot(DockSlot in_slot) {
	RETURN_IF_BAD_INDEX(in_slot, DOCK_SLOT_MAX);
	default_slot = in_slot;
}

bool EditorDock::can_sit_in(int in_slot) const {
	const bool in_bottom_row = in_slot >= DOCK_SLOT_BOTTOM && in_slot <= DOCK_SLOT_BOTTOM_R;
	return in_slot == default_slot || (!is_pinned() && !in_bottom_row);
}

// A saved layout can name a slot that the dock cannot sit in. A dock with no default slot then goes to the
// right, so that it stays open.
int EditorDock::get_load_slot(int in_saved_slot) const {
	if (can_sit_in(in_saved_slot)) {
		return in_saved_slot;
	}
	return default_slot == DOCK_SLOT_NONE ? DOCK_SLOT_RIGHT_UL : default_slot;
}

bool EditorDock::can_move_to(const DockTabContainer *in_container) const {
	return can_sit_in(in_container->dock_slot) && (available_layouts & in_container->layout);
}

String EditorDock::get_display_title() const {
	if (!title.is_empty()) {
		return title;
	}

	const String sname = get_name();
	if (sname.contains_char('@')) {
		// Auto-generated name, try to use something better.
		const Entity *child = get_child_count() > 0 ? get_child(0) : nullptr;
		if (child) {
			// In user plugins, the child will usually be dock's content and have a proper name.
			return child->get_name();
		}
	}
	return sname;
}

String EditorDock::get_effective_layout_key() const {
	return layout_key.is_empty() ? get_display_title() : layout_key;
}

void EditorDock::set_tab_index(int in_index, bool in_set_current) {
	parent_dock_container->move_dock_index(this, in_index, in_set_current);
	previous_tab_index = parent_dock_container->get_tab_idx_from_control(this);
}

void EditorDock::update_tab_style() {
	if (!enabled || !is_open) {
		return; // Disabled by feature profile or manually closed by user.
	}
	if (dock_window) {
		return; // Floating.
	}

	RETURN_IF_NULL(parent_dock_container);

	int index = parent_dock_container->get_tab_idx_from_control(this);
	RETURN_IF(index == -1);

	parent_dock_container->get_tab_bar()->set_font_color_override_all(index, title_color);

	const Ref<Texture2D> icon = get_effective_icon(member_callable((Control *)this, &Control::get_editor_theme_icon));
	bool assign_icon = force_show_icon;
	String tooltip;
	switch (parent_dock_container->get_tab_style()) {
		case DockTabContainer::TabStyle::TEXT_ONLY: {
			parent_dock_container->set_tab_title(index, get_display_title());
		} break;
		case DockTabContainer::TabStyle::ICON_ONLY: {
			parent_dock_container->set_tab_title(index, icon.is_valid() ? String() : get_display_title());
			tooltip = TTR(get_display_title());
			assign_icon = true;
		} break;
		case DockTabContainer::TabStyle::TEXT_AND_ICON: {
			parent_dock_container->set_tab_title(index, get_display_title());
			parent_dock_container->set_tab_tooltip(index, String());
			assign_icon = true;
		} break;
	}

	if (shortcut.is_valid()) {
		tooltip += (tooltip.is_empty() ? "" : "\n") + TTR(shortcut->get_name());

		if (shortcut->has_valid_event()) {
			tooltip += " (" + shortcut->get_as_text() + ")";
		}
	}
	parent_dock_container->set_tab_tooltip(index, tooltip);

	if (assign_icon) {
		parent_dock_container->set_tab_icon(index, icon);
	} else {
		parent_dock_container->set_tab_icon(index, Ref<Texture2D>());
	}
}

Ref<Texture2D> EditorDock::get_effective_icon(const Callable &in_icon_fetch) {
	Ref<Texture2D> icon = dock_icon;
	if (icon.is_null() && !icon_name.is_empty()) {
		icon = in_icon_fetch.call(icon_name);
	}
	return icon;
}

void EditorDock::update_layout(DockLayout in_layout, int in_slot) {
	if (ORBLIT_VIRTUAL_CALL(_update_layout_and_slot, in_layout, in_slot)) {
		return;
	}
}

EditorDock::EditorDock() {
	set_accessibility_region(true);
}
