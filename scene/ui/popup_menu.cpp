/**************************************************************************/
/*  popup_menu.cpp                                                        */

#include "popup_menu.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "core/os/os.h"
#include "core/string/fuzzy_search.h"
#include "scene/resources/style_box_flat.h"
#include "scene/stage/timer.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/box_container.h"
#include "scene/ui/graph_edit.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/menu_bar.h"
#include "scene/ui/panel_container.h"
#include "systems/display/accessibility_system.h"
#include "systems/display/display_system.h"

HashMap<NativeMenu::SystemMenus, PopupMenu *> PopupMenu::system_menus;

bool PopupMenu::_set_item_accelerator(int in_index, const Ref<InputEventKey> &in_ie) {
	NativeMenu *nmenu = NativeMenu::get_singleton();
	if (in_ie->get_physical_keycode() == Key::NONE && in_ie->get_keycode() == Key::NONE && in_ie->get_key_label() != Key::NONE) {
		nmenu->set_item_accelerator(global_menu, in_index, in_ie->get_key_label_with_modifiers());
		return true;
	} else if (in_ie->get_keycode() != Key::NONE) {
		nmenu->set_item_accelerator(global_menu, in_index, in_ie->get_keycode_with_modifiers());
		return true;
	} else if (in_ie->get_physical_keycode() != Key::NONE) {
		nmenu->set_item_accelerator(global_menu, in_index, DisplaySystem::get_singleton()->keyboard_get_keycode_from_physical(in_ie->get_physical_keycode_with_modifiers()));
		return true;
	}
	return false;
}

void PopupMenu::_set_item_checkable_type(int in_index, int in_checkable_type) {
	switch (in_checkable_type) {
		case Item::CHECKABLE_TYPE_NONE: {
			set_item_as_checkable(in_index, false);
		} break;
		case Item::CHECKABLE_TYPE_CHECK_BOX: {
			set_item_as_checkable(in_index, true);
		} break;
		case Item::CHECKABLE_TYPE_RADIO_BUTTON: {
			set_item_as_radio_checkable(in_index, true);
		} break;
	}
}

int PopupMenu::_get_item_checkable_type(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, items.size(), Item::CHECKABLE_TYPE_NONE);
	return items[in_index].checkable_type;
}

RID PopupMenu::_create_global_menu() {
	NativeMenu *native = NativeMenu::get_singleton();
	if (system_menu_id == NativeMenu::INVALID_MENU_ID || !native->has_system_menu(system_menu_id)) {
		return native->create_menu();
	}
	if (system_menus.has(system_menu_id)) {
		PRINT_WARNING(vformat("Attempting to bind PopupMenu to the system menu %s, but another menu is already bound to it. This menu: %s, current menu: %s", native->get_system_menu_name(system_menu_id), get_description(), system_menus[system_menu_id]->get_description()));
		return native->create_menu();
	}
	system_menus[system_menu_id] = this;
	system_menu = native->get_system_menu(system_menu_id);
	return system_menu;
}

RID PopupMenu::bind_global_menu() {
#ifdef TOOLS_ENABLED
	if (is_part_of_edited_scene()) {
		return RID();
	}
#endif
	NativeMenu *native = NativeMenu::get_singleton();
	if (!native->has_feature(NativeMenu::FEATURE_POPUP_MENU)) {
		return RID();
	}
	if (global_menu.is_valid()) {
		return global_menu;
	}

	global_menu = _create_global_menu();
	native->set_interface_direction(global_menu, control->is_layout_rtl());
	native->set_popup_open_callback(global_menu, member_callable(this, &PopupMenu::_about_to_popup));
	native->set_popup_close_callback(global_menu, member_callable(this, &PopupMenu::_about_to_close));
	for (int i = 0; i < items.size(); i++) {
		if (items[i].separator) {
			native->add_separator(global_menu);
		} else {
			_mirror_bound_item(i);
		}
	}
	return global_menu;
}

void PopupMenu::unbind_global_menu() {
	if (global_menu.is_null()) {
		return;
	}

	if (global_menu == system_menu && system_menus[system_menu_id] == this) {
		system_menus.erase(system_menu_id);
	}

	for (int i = 0; i < items.size(); i++) {
		Item &item = items.write[i];
		if (item.submenu) {
			item.submenu->unbind_global_menu();
			item.submenu_bound = false;
		}
	}
	if (system_menu != global_menu) {
		NativeMenu::get_singleton()->free_menu(global_menu);
	} else {
		NativeMenu::get_singleton()->clear(global_menu);
	}

	system_menu = RID();
	global_menu = RID();
}

bool PopupMenu::is_system_menu() const {
	return (global_menu == system_menu) && (system_menu_id != NativeMenu::INVALID_MENU_ID);
}

void PopupMenu::set_system_menu(NativeMenu::SystemMenus in_system_menu_id) {
	if (is_inside_stage() && system_menu_id != NativeMenu::INVALID_MENU_ID) {
		unbind_global_menu();
	}
	system_menu_id = in_system_menu_id;
	if (is_inside_stage() && system_menu_id != NativeMenu::INVALID_MENU_ID) {
		bind_global_menu();
	}
}

NativeMenu::SystemMenus PopupMenu::get_system_menu() const {
	return system_menu_id;
}

String PopupMenu::_get_accel_text(const Item &in_item) const {
	String text;
	if (in_item.shortcut.is_valid()) {
		text = in_item.shortcut->get_as_text();
	} else if (in_item.accel != Key::NONE) {
		text = keycode_get_string(in_item.accel);
	}
	// Key glyphs are the editor's look. A game keeps the spelled out names, because its font may lack the glyphs.
	return Engine::get_singleton()->is_editor_hint() ? keycode_compact_text(text) : text;
}

Size2 PopupMenu::_get_item_icon_size(int in_idx_arg) const {
	const PopupMenu::Item &item = items[in_idx_arg];
	Size2 icon_size = item.get_icon_size();

	int max_width = 0;
	if (theme_cache.icon_max_width > 0) {
		max_width = theme_cache.icon_max_width;
	}
	if (item.icon_max_width > 0 && (max_width == 0 || item.icon_max_width < max_width)) {
		max_width = item.icon_max_width;
	}

	if (max_width > 0 && icon_size.width > max_width) {
		icon_size.height = icon_size.height * max_width / icon_size.width;
		icon_size.width = max_width;
	}

	return icon_size;
}

bool PopupMenu::_has_accelerator(const Item &in_item) const {
	return in_item.accel != Key::NONE || (in_item.shortcut.is_valid() && in_item.shortcut->has_valid_event());
}

// The width the widest items need with their columns, and the height of all of them.
Size2 PopupMenu::_get_items_minimum_size() const {
	real_t body_width = 0.0; // Indentation, text and submenu arrow.
	real_t icon_width = 0.0;
	real_t accel_width = 0.0;
	real_t height = 0.0;
	bool has_check_gutter = false;
	bool gutter_compact = theme_cache.gutter_compact;

	for (int i = 0; i < items.size(); i++) {
		_shape_item(i);
		const Item &item = items[i];
		icon_width = MAX(_get_item_icon_size(i).width, icon_width);
		if (item.checkable_type && !item.separator) {
			has_check_gutter = true;
			gutter_compact = gutter_compact && item.icon.is_null();
		}
		if (_has_accelerator(item)) {
			accel_width = MAX(real_t(theme_cache.h_separation * 2 + item.accel_text_buf->get_size().x), accel_width);
		}
		const real_t arrow_width = item.submenu ? theme_cache.submenu->get_width() : 0;
		body_width = MAX(body_width, real_t(item.indent * theme_cache.indent + item.text_buf->get_size().x + arrow_width));
		height += _get_item_height(i) + theme_cache.v_separation;
	}

	real_t width = theme_cache.item_start_padding + body_width + accel_width + theme_cache.item_end_padding;
	const int check_width = MAX(theme_cache.checked->get_width(), theme_cache.radio_checked->get_width());
	if (gutter_compact) {
		width += MAX(icon_width, check_width) + theme_cache.h_separation;
	} else {
		if (icon_width > 0) {
			width += icon_width + theme_cache.h_separation;
		}
		if (has_check_gutter) {
			width += check_width + theme_cache.h_separation;
		}
	}
	return Size2(width, height);
}

Size2 PopupMenu::_get_contents_minimum_size() const {
	Size2 minimum = theme_cache.panel_style->get_minimum_size();
	minimum.width += scroll_container->get_v_scroll_bar()->get_size().width;
	// The panel offsets leave room for the shadow.
	minimum.width += panel->get_offset(SIDE_LEFT) - panel->get_offset(SIDE_RIGHT);
	minimum.height += panel->get_offset(SIDE_TOP) - panel->get_offset(SIDE_BOTTOM);

	const Size2 content = _get_items_minimum_size();
	minimum.height += content.height;
	if (search_bar->is_visible()) {
		const Size2 search_size = search_bar->get_minimum_size();
		minimum.width += MAX(content.width, search_size.width);
		minimum.height += search_size.height + theme_cache.search_bar_separation;
	} else {
		minimum.width += content.width;
	}

	if (is_inside_stage()) {
		const int height_limit = get_usable_parent_rect().size.height;
		minimum.height = MIN(minimum.height, real_t(height_limit));
	}
	// A fraction of a pixel short would show the scroll bar at some content scales.
	minimum.height = Math::ceil(minimum.height);
	return minimum;
}

int PopupMenu::_get_item_height(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), 0);

	Size2 icon_size = _get_item_icon_size(in_idx_arg);
	int icon_height = icon_size.height;
	if (items[in_idx_arg].checkable_type && !items[in_idx_arg].separator) {
		icon_height = MAX(icon_height, MAX(theme_cache.checked->get_height(), theme_cache.radio_checked->get_height()));
	}

	int text_height = items[in_idx_arg].text_buf->get_size().height;
	if (text_height == 0 && !items[in_idx_arg].separator) {
		text_height = theme_cache.font->get_height(theme_cache.font_size);
	}

	int separator_height = 0;
	if (items[in_idx_arg].separator) {
		separator_height = MAX(theme_cache.separator_style->get_minimum_size().height, MAX(theme_cache.labeled_separator_left->get_minimum_size().height, theme_cache.labeled_separator_right->get_minimum_size().height));
	}

	return MAX(separator_height, MAX(text_height, icon_height));
}

int PopupMenu::_get_items_total_height() const {
	// Get total height of all items by taking max of icon height and font height
	int items_total_height = 0;
	for (int i = 0; i < items.size(); i++) {
		if (!items[i].visible) {
			continue;
		}
		items_total_height += _get_item_height(i) + theme_cache.v_separation;
	}

	return items_total_height;
}

int PopupMenu::_get_mouse_over(const Point2 &in_over) const {
	// Transform to scroll_container local coordinates.
	const Point2 scaled_pos = in_over / get_content_scale_factor();
	const Point2 over_scroll_container =
			scroll_container->get_global_transform_with_canvas().xform_inv(scaled_pos);

	// Check if point is inside the item control as clipped by scroll_container.
	const Rect2 scroll_container_rect = Rect2(Point2(), scroll_container->get_size());
	const Rect2 bounding_rect = scroll_container_rect.intersection(control->get_rect());
	if (!bounding_rect.has_point(over_scroll_container)) {
		return -1;
	}

	// Perform item hit check in control node local space,
	// so we don't need to worry about any of the container theming.
	const float over_control_y = control->get_transform().xform_inv(over_scroll_container).y;
	float bottom_edge = 0;
	for (int i = 0; i < items.size(); i++) {
		if (!items[i].visible) {
			continue;
		}
		bottom_edge += theme_cache.v_separation;
		bottom_edge += _get_item_height(i);
		if (bottom_edge > over_control_y) {
			return i;
		}
	}

	return -1;
}

PopupMenu::SubmenuAnchor PopupMenu::_measure_submenu_anchor(int in_over) const {
	const float scale = get_content_scale_factor();
	const float scroll_offset = control->get_position().y * scale;
	const float container_top = scroll_container->get_global_position().y * scale;
	const float item_offset = items[in_over]._ofs_cache * scale;

	SubmenuAnchor anchor;
	anchor.menu_position = get_position();
	anchor.panel_size = panel->get_size();
	anchor.separation = theme_cache.v_separation * scale;
	anchor.item_height = items[in_over]._height_cache * scale;
	anchor.item_top = item_offset + scroll_offset + container_top - int(anchor.separation * 0.5);
	return anchor;
}

// The submenu goes on the reading side of this menu, or on the other side when the screen ends there.
PopupMenu::SubmenuPlacement PopupMenu::_get_submenu_placement(const SubmenuAnchor &in_anchor, const PopupMenu *in_submenu) const {
	const float scale = get_content_scale_factor();
	const Point2 offset_end = Point2(-panel->get_offset(SIDE_RIGHT), -panel->get_offset(SIDE_BOTTOM)) * scale;
	const Size2 submenu_size = in_submenu->get_size();
	const Rect2i screen = is_embedded() ? Rect2i(get_embedder()->get_visible_rect()) : get_parent_rect();
	const float left_x = in_anchor.menu_position.x - submenu_size.width + offset_end.x;

	SubmenuPlacement placement;
	placement.on_left = is_layout_rtl();
	if (placement.on_left) {
		placement.position.x = left_x;
		if (placement.position.x < screen.position.x) {
			placement.position.x = in_anchor.menu_position.x + in_anchor.panel_size.width * scale - panel_offset_start.x;
			placement.on_left = false;
		}
	} else {
		const Vector2 scaled_size = in_anchor.panel_size * scale;
		placement.position.x = in_anchor.menu_position.x + scaled_size.x + panel_offset_start.x;
		if (placement.position.x + submenu_size.width > screen.position.x + screen.size.width) {
			placement.position.x = left_x;
			placement.on_left = true;
		}
	}

	// Line the first submenu item up with the item that opened it.
	placement.position.y = in_anchor.menu_position.y + in_anchor.item_top - in_submenu->theme_cache.panel_style->get_margin(SIDE_TOP) * scale;
	if (in_submenu->search_bar->is_visible()) {
		placement.position.y -= (in_submenu->search_bar->get_minimum_size().y + in_submenu->theme_cache.search_bar_separation) * scale;
	}
	return placement;
}

void PopupMenu::_focus_first_enabled_item() {
	for (int i = 0; i < get_item_count(); i++) {
		if (!is_item_disabled(i)) {
			set_focused_item(i);
			return;
		}
	}
}

// Clicks over this menu must not close the submenu that belongs to it.
void PopupMenu::_register_safe_rect(PopupMenu *in_submenu) const {
	const Rect2 safe_area(get_position(), get_size());
	Viewport *host_embedder = in_submenu->get_embedder();
	if (host_embedder) {
		host_embedder->subwindow_set_popup_safe_rect(in_submenu, safe_area);
	} else {
		DisplaySystem::get_singleton()->window_set_popup_safe_rect(in_submenu->get_window_id(), safe_area);
	}
}

// The side of the submenu that faces this menu. A pointer moving toward it keeps the submenu open.
void PopupMenu::_set_submenu_target_line(const PopupMenu *in_submenu) {
	const Point2 top_left = in_submenu->get_position();
	const real_t x = is_active_submenu_left ? real_t(in_submenu->get_position().x + in_submenu->get_size().x) : top_left.x;
	active_submenu_target_line.push_back(Point2(x, top_left.y));
	active_submenu_target_line.push_back(Point2(x, top_left.y + in_submenu->get_size().y));
}

// The areas over this menu, above and below the opening item, where the pointer closes the submenu.
void PopupMenu::_add_submenu_autohide_areas(PopupMenu *in_submenu, const SubmenuAnchor &in_anchor) const {
	// The areas belong to the submenu, so they are relative to its corner.
	const Point2 origin = -(in_submenu->get_position() - in_anchor.menu_position);
	const Vector2 extent = in_anchor.panel_size * get_content_scale_factor();
	const int above = in_anchor.item_top - panel_offset_start.y;

	in_submenu->clear_autohide_areas();
	// No area above the top item. A thin strip there reopens the submenu as the pointer comes back.
	if (active_submenu_index != 0) {
		in_submenu->add_autohide_area(Rect2(origin.x, origin.y, extent.width, above));
	}
	if (active_submenu_index != items.size() - 1) {
		const int below = above + in_anchor.item_height + in_anchor.separation;
		in_submenu->add_autohide_area(Rect2(origin.x, origin.y + below, extent.x, extent.y - below));
	}
}

void PopupMenu::_activate_submenu(int in_over, bool in_by_keyboard) {
	RETURN_IF_BAD_INDEX_MSG(in_over, items.size(), vformat("Invalid submenu index %d in _activate_submenu.", in_over));
	PopupMenu *submenu = items[in_over].submenu;
	// The items can change while the open delay runs.
	if (submenu == nullptr) {
		return;
	}
	if (submenu->is_visible()) {
		PRINT_WARNING_VERBOSE(vformat("_activate_submenu should not be called on an open submenu - index: %d.", in_over));
		return;
	}
	submenu->this_submenu_index = in_over;
	active_submenu_index = in_over;
	// An exclusive submenu would block the pointer from this menu.
	submenu->get_window()->set_exclusive(false);

	const SubmenuAnchor anchor = _measure_submenu_anchor(in_over);
	submenu->reset_size();
	active_submenu_target_line.clear();
	panel_offset_start = Point2(panel->get_offset(SIDE_LEFT), panel->get_offset(SIDE_TOP)) * get_content_scale_factor();

	const SubmenuPlacement placement = _get_submenu_placement(anchor, submenu);
	is_active_submenu_left = placement.on_left;
	submenu->set_position(placement.position);
	submenu->activated_by_keyboard = in_by_keyboard;
	if (in_by_keyboard) {
		submenu->_focus_first_enabled_item();
	}
	submenu->popup();

	_register_safe_rect(submenu);
	_set_submenu_target_line(submenu);
	_add_submenu_autohide_areas(submenu, anchor);
	queue_accessibility_update();
	control->queue_redraw();
}

void PopupMenu::_parent_focused() {
	if (is_embedded()) {
		Point2 mouse_pos_adjusted;
		Window *window_parent = Object::cast_to<Window>(get_parent()->get_viewport());
		while (window_parent) {
			if (!window_parent->is_embedded()) {
				mouse_pos_adjusted += window_parent->get_position();
				break;
			}

			window_parent = Object::cast_to<Window>(window_parent->get_parent()->get_viewport());
		}

		Rect2 safe_area = get_embedder()->subwindow_get_popup_safe_rect(this);
		Point2 pos = DisplaySystem::get_singleton()->mouse_get_position() - mouse_pos_adjusted;
		if (safe_area == Rect2i() || !safe_area.has_point(pos)) {
			Popup::_parent_focused();
		} else {
			grab_focus();
		}
	}
}

void PopupMenu::_submenu_timeout() {
	if (mouse_over == submenu_over) {
		_activate_submenu(mouse_over);
	}
}

void PopupMenu::_input_from_window(const Ref<InputEvent> &in_event) {
	if (in_event.is_valid()) {
		_input_from_window_internal(in_event);
	} else {
		PRINT_WARNING_ONCE("PopupMenu has received an invalid InputEvent. Consider filtering out invalid events.");
	}
	Popup::_input_from_window(in_event);
}

void PopupMenu::_play_activation_sound(int in_index) {
	play_theme_sound(items[in_index].disabled ? theme_cache.item_activated_disabled_sound : theme_cache.item_activated_sound);
}

bool PopupMenu::_try_start_gamepad_repeat(const Ref<InputEvent> &in_event, const StringName &in_action) {
	if (!Input::get_singleton()->is_action_just_pressed_by_event(in_action, in_event, true)) {
		return false;
	}
	joypad_event_process = true;
	set_internal_frame_enabled(true);
	return true;
}

void PopupMenu::_focus_next_item() {
	const int from = mouse_over + 1 >= items.size() ? 0 : mouse_over + 1;
	// Nothing selectable below means the search starts again from the top.
	if (_highlight_first_available_item(from) || _highlight_first_available_item(0, from)) {
		control->grab_focus();
		set_input_as_handled();
	}
}

void PopupMenu::_focus_previous_item() {
	const int from = mouse_over - 1 < 0 ? items.size() - 1 : mouse_over - 1;
	if (_highlight_first_available_item(from, 0, true) || _highlight_first_available_item(items.size() - 1, from, true)) {
		control->grab_focus();
		set_input_as_handled();
	}
}

bool PopupMenu::_try_forward_to_menu_bar(const Ref<InputEvent> &in_event) {
	MenuBar *menu_bar = Object::cast_to<MenuBar>(get_parent());
	if (menu_bar == nullptr) {
		return false;
	}
	menu_bar->gui_input(in_event);
	set_input_as_handled();
	return true;
}

// Returns true when a menu bar took the event.
bool PopupMenu::_try_step_out(const Ref<InputEvent> &in_event) {
	PopupMenu *parent_menu = Object::cast_to<PopupMenu>(get_parent());
	if (parent_menu == nullptr) {
		return _try_forward_to_menu_bar(in_event);
	}
	parent_menu->activated_by_keyboard = true;
	hide();
	set_input_as_handled();
	return false;
}

// Returns true when a menu bar took the event.
bool PopupMenu::_try_step_into_submenu(const Ref<InputEvent> &in_event) {
	const bool on_submenu = mouse_over >= 0 && mouse_over < items.size() && !items[mouse_over].separator && items[mouse_over].submenu;
	if (!on_submenu || submenu_over == mouse_over) {
		return _try_forward_to_menu_bar(in_event);
	}
	_play_activation_sound(mouse_over);
	_activate_submenu(mouse_over, true);
	set_input_as_handled();
	return false;
}

void PopupMenu::_accept_focused_item() {
	if (mouse_over < 0 || mouse_over >= items.size() || items[mouse_over].separator) {
		return;
	}
	_play_activation_sound(mouse_over);
	if (items[mouse_over].submenu && submenu_over != mouse_over) {
		_activate_submenu(mouse_over, true);
	} else {
		activate_item(mouse_over);
	}
	set_input_as_handled();
}

// Handles a pressed menu action. Returns true when the event needs no further handling.
bool PopupMenu::_handle_action_press(const Ref<InputEvent> &in_event, bool in_is_joypad) {
	if (search_bar_enabled && (in_event->is_action("ui_focus_next", true) || in_event->is_action("ui_focus_prev", true))) {
		// Tabbing away from the search bar lands on the first item.
		if (mouse_over == -1 && search_bar->has_focus()) {
			_highlight_first_available_item();
		}
		return true;
	}
	if (in_event->is_action("ui_down", true)) {
		if (in_is_joypad && !_try_start_gamepad_repeat(in_event, "ui_down")) {
			return true;
		}
		_focus_next_item();
	} else if (in_event->is_action("ui_up", true)) {
		if (in_is_joypad && !_try_start_gamepad_repeat(in_event, "ui_up")) {
			return true;
		}
		_focus_previous_item();
	} else if (in_event->is_action("ui_left", true)) {
		return _try_step_out(in_event);
	} else if (in_event->is_action("ui_right", true)) {
		return _try_step_into_submenu(in_event);
	} else if (in_event->is_action("ui_accept", true)) {
		_accept_focused_item();
	}
	return false;
}

// Where items take clicks: the panel without its margins and the scroll bar.
Rect2 PopupMenu::_get_item_clickable_area() const {
	Rect2 area = panel->get_global_rect();
	const VScrollBar *scroll_bar = scroll_container->get_v_scroll_bar();
	if (scroll_bar->is_visible_in_stage()) {
		const int bar_width = scroll_bar->get_size().width;
		if (is_layout_rtl()) {
			area.position.x += bar_width;
			area.size.width -= bar_width;
		}
		area.size.width -= bar_width;
	}

	const Ref<StyleBox> &style = theme_cache.panel_style;
	area.position += Point2(style->get_margin(SIDE_LEFT), style->get_margin(SIDE_TOP));
	area.size -= Size2(style->get_margin(SIDE_LEFT) + style->get_margin(SIDE_RIGHT), style->get_margin(SIDE_TOP) + style->get_margin(SIDE_BOTTOM));
	const float scale = get_content_scale_factor();
	area.position *= scale;
	area.size *= scale;
	return area;
}

// A press on the window shadow counts as a press outside the menu.
bool PopupMenu::_try_close_outside_panel(const Point2 &in_position) {
	if (!get_flag(FLAG_POPUP)) {
		return false;
	}
	Rect2 panel_area = panel->get_global_rect();
	panel_area.position *= get_content_scale_factor();
	panel_area.size *= get_content_scale_factor();
	if (panel_area.has_point(in_position)) {
		return false;
	}
	_close_pressed();
	return true;
}

bool PopupMenu::_can_press_item(int in_index) const {
	return in_index >= 0 && !items[in_index].separator && !items[in_index].disabled;
}

// Returns the item the press lands on, or -1 when it picks nothing.
int PopupMenu::_try_press_at(const Point2 &in_position, const Rect2 &in_area) {
	is_scrolling = is_layout_rtl() ? in_position.x < in_area.position.x - in_area.size.width : in_position.x > in_area.size.width + in_area.position.x;
	if (_try_close_outside_panel(in_position)) {
		return -1;
	}
	if (!in_area.has_point(in_position)) {
		if (mouse_over >= 0) {
			_mouse_over_update(in_position);
		}
		return -1;
	}

	const int over = _get_mouse_over(in_position);
	if (!_can_press_item(over) || (items[over].submenu && items[over].submenu->is_visible())) {
		return -1;
	}
	_mouse_over_update(in_position);
	return over;
}

void PopupMenu::_open_or_activate(int in_index) {
	PopupMenu *submenu = items[in_index].submenu;
	if (submenu == nullptr) {
		activate_item(in_index);
	} else if (!submenu->is_visible()) {
		_activate_submenu(in_index);
	}
}

void PopupMenu::_release_click(const Point2 &in_position, const Rect2 &in_area) {
	if (is_scrolling) {
		is_scrolling = false;
		return;
	}
	const bool was_grabbed = during_grabbed_click;
	during_grabbed_click = false;
	initial_button_mask.clear();
	if (!in_area.has_point(in_position)) {
		return;
	}
	// A release right after the menu opened is the end of the click that opened it.
	if (was_grabbed && OS::get_singleton()->get_ticks_msec() - popup_time_msec < 400) {
		return;
	}

	const int over = _get_mouse_over(in_position);
	if (over < 0) {
		if (!was_grabbed && !panel->get_global_rect().has_point(in_position / get_content_scale_factor())) {
			hide();
		}
		return;
	}
	if (items[over].separator) {
		return;
	}
	_play_activation_sound(over);
	if (!items[over].disabled) {
		_open_or_activate(over);
	}
}

void PopupMenu::_handle_mouse_button(const Ref<InputEventMouseButton> &in_button, const Rect2 &in_area) {
	// A button held while the menu opened picks on release, so one click can open and pick.
	const MouseButton button = in_button->get_button_index();
	if (button != MouseButton::LEFT && !initial_button_mask.has_flag(mouse_button_to_mask(button))) {
		return;
	}
	if (in_button->is_pressed()) {
		during_grabbed_click = false;
		_try_press_at(in_button->get_position(), in_area);
	} else {
		_release_click(in_button->get_position(), in_area);
	}
}

bool PopupMenu::_is_in_autohide_area(const Point2 &in_position) const {
	for (const Rect2 &area : autohide_areas) {
		if (area.has_point(in_position)) {
			return true;
		}
	}
	return false;
}

// Returns true when the pointer moved off this submenu onto its parent.
bool PopupMenu::_try_leave_submenu(const Point2 &in_position) {
	PopupMenu *parent_menu = Object::cast_to<PopupMenu>(get_parent());
	RETURN_VALUE_IF_NULL(parent_menu, true);
	const Point2 in_parent_areas = get_mouse_position() - parent_menu->panel_offset_start;
	if (!scroll_container->get_global_rect().has_point(in_position) && _is_in_autohide_area(in_parent_areas)) {
		_close_or_suspend();
		return true;
	}
	// The pointer came back before the menu closed.
	if (!parent_menu->close_suspended_timer->is_stopped()) {
		parent_menu->close_suspended_timer->stop();
	}
	return false;
}

void PopupMenu::_handle_mouse_motion(const Ref<InputEventMouseMotion> &in_motion, const Rect2 &in_area) {
	if (in_motion->get_velocity().is_zero_approx() || in_motion->get_relative() == Vector2()) {
		return;
	}
	activated_by_keyboard = false;
	const Point2 at = in_motion->get_position();
	if (this_submenu_index != -1 && _try_leave_submenu(at)) {
		return;
	}
	if (mouse_over == -1 && !in_area.has_point(at)) {
		// Where the pointer left tells a move toward the submenu from a move away.
		if (is_embedded()) {
			PopupMenu *parent_menu = Object::cast_to<PopupMenu>(get_parent());
			(parent_menu ? parent_menu : this)->last_submenu_mouse_position = at;
		}
		return;
	}
	_mouse_over_update(at);
}

void PopupMenu::_release_touch(const Point2 &in_position, const Rect2 &in_area) {
	if (is_scrolling || touch_dragging) {
		is_scrolling = false;
		touch_dragging = false;
		return;
	}
	if (!in_area.has_point(in_position)) {
		return;
	}
	const int over = _get_mouse_over(in_position);
	if (!_can_press_item(over)) {
		return;
	}
	// Only a tap that ends on the item it started on picks it.
	if (over == touch_pressed_item) {
		const bool opens_submenu = items[over].submenu != nullptr;
		_open_or_activate(over);
		if (opens_submenu) {
			return;
		}
	}
	touch_pressed_item = -1;
}

void PopupMenu::_handle_touch(const Ref<InputEventScreenTouch> &in_touch, const Rect2 &in_area) {
	if (in_touch->is_pressed()) {
		touch_dragging = false;
		touch_drag_accum = Vector2();
		activated_by_keyboard = false;
		touch_pressed_item = _try_press_at(in_touch->get_position(), in_area);
	} else if (in_touch->is_released()) {
		_release_touch(in_touch->get_position(), in_area);
	}
}

void PopupMenu::_handle_drag(const Ref<InputEventScreenDrag> &in_drag) {
	// The scroll bar already has the drag.
	if (is_scrolling) {
		return;
	}
	const Vector2 relative = in_drag->get_relative();
	if (!touch_dragging) {
		touch_drag_accum += relative;
		if (touch_drag_accum.length() <= DRAG_THRESHOLD) {
			return;
		}
		touch_dragging = true;
		touch_pressed_item = -1;
	}
	scroll_container->set_v_scroll(scroll_container->get_v_scroll() - relative.y);
}

void PopupMenu::_handle_pointer_event(const Ref<InputEvent> &in_event) {
	const Rect2 area = _get_item_clickable_area();
	const Ref<InputEventMouseButton> button = in_event;
	const Ref<InputEventMouseMotion> motion = in_event;
	const Ref<InputEventScreenTouch> touch = in_event;
	const Ref<InputEventScreenDrag> drag = in_event;
	if (button.is_valid()) {
		_handle_mouse_button(button, area);
	} else if (motion.is_valid()) {
		_handle_mouse_motion(motion, area);
	} else if (touch.is_valid()) {
		_handle_touch(touch, area);
	} else if (drag.is_valid()) {
		_handle_drag(drag);
	}
}

void PopupMenu::_extend_search_string(char32_t in_typed) {
	const uint64_t now = OS::get_singleton()->get_ticks_msec();
	const uint64_t max_gap = uint64_t(GET_PROJECT_SETTING_CACHED(uint64_t, "gui/timers/incremental_search_max_interval_msec"));
	if (now - search_time_msec > max_gap) {
		search_string = "";
	}
	search_time_msec = now;
	// Typing one letter again keeps the string, so it steps through the items that start with it.
	const String typed = String::chr(in_typed);
	if (typed != search_string) {
		search_string += typed;
	}
}

void PopupMenu::_focus_next_match() {
	const int count = items.size();
	if (mouse_over >= count) {
		return;
	}
	// Every other item once, starting after the focused one.
	const int tries = mouse_over < 0 ? count : count - 1;
	for (int step = 0; step < tries; step++) {
		const int i = (mouse_over + 1 + step) % count;
		if (items[i].text.findn(search_string) == 0) {
			_highlight_item(i);
			set_input_as_handled();
			return;
		}
	}
}

void PopupMenu::_search_by_typing(const Ref<InputEventKey> &in_key) {
	if (search_bar->is_visible() || !allow_search || !in_key->get_unicode() || !in_key->is_pressed()) {
		return;
	}
	_extend_search_string(in_key->get_unicode());
	_focus_next_match();
}

void PopupMenu::_input_from_window_internal(const Ref<InputEvent> &in_event) {
	if (!items.is_empty()) {
		const bool is_joypad = Object::cast_to<InputEventJoypadMotion>(*in_event) || Object::cast_to<InputEventJoypadButton>(*in_event);
		if (is_joypad && !has_focus_or_active_popup()) {
			return;
		}
		if (in_event->is_pressed() && _handle_action_press(in_event, is_joypad)) {
			return;
		}
	}

	const Ref<InputEventKey> key = in_event;
	if (key.is_valid()) {
		_search_by_typing(key);
	} else if (in_event->get_device() != InputEvent::DEVICE_ID_EMULATION) {
		_handle_pointer_event(in_event);
	}
}

bool PopupMenu::_is_mouse_moving_toward_submenu(const Vector2 &in_relative, bool in_is_submenu_left, const Vector2 &in_mouse_position, const Vector<Point2> &in_active_submenu_target_line) const {
	// The move points at the submenu when it falls between the directions to both ends of the near side.
	// Turning each direction by a quarter makes that two sign tests, with no need to normalize.
	const real_t quarter_turn = in_is_submenu_left ? -Math::PI * 0.5 : Math::PI * 0.5;
	const Vector2 above_top = (in_active_submenu_target_line[0] - in_mouse_position).rotated(quarter_turn);
	const Vector2 below_bottom = (in_active_submenu_target_line[1] - in_mouse_position).rotated(-quarter_turn);
	return below_bottom.dot(in_relative) > 0 && above_top.dot(in_relative) > 0;
}

// Returns false when the open submenu holds an index that no longer exists.
bool PopupMenu::_try_close_nested_submenu(PopupMenu *in_submenu) {
	const int nested = in_submenu->active_submenu_index;
	if (nested == -1) {
		return true;
	}
	RETURN_VALUE_IF_MSG(nested < 0 || nested >= in_submenu->items.size(), false, vformat("Invalid active_submenu_index index %d in _mouse_over_update.", nested));
	in_submenu->items[nested].submenu->_close_pressed();
	return true;
}

bool PopupMenu::_try_hover_submenu_item(int in_over, const Point2 &in_position) {
	PopupMenu *submenu = items[in_over].submenu;
	if (submenu->is_visible()) {
		if (submenu_over == in_over) {
			last_submenu_mouse_position = is_embedded() ? in_position : Point2(DisplaySystem::get_singleton()->mouse_get_position() - get_position());
		}
		// The pointer is back on the parent item, so a submenu of the submenu closes.
		return _try_close_nested_submenu(submenu);
	}
	if (!is_scrolling && submenu_over != in_over && !close_was_suspended && active_submenu_index == -1) {
		submenu_timer->start();
		submenu_over = in_over;
	}
	return true;
}

void PopupMenu::_mouse_over_update(const Point2 &in_over) {
	const int over = _get_mouse_over(in_over);
	if (!_can_press_item(over)) {
		mouse_over = -1;
		submenu_over = -1;
		submenu_timer->stop();
		queue_accessibility_update();
		control->queue_redraw();
		return;
	}
	if (items[over].submenu) {
		if (!_try_hover_submenu_item(over, in_over)) {
			return;
		}
	} else {
		submenu_timer->stop();
		submenu_over = -1;
	}

	if (over != mouse_over) {
		mouse_over = over;
		play_theme_sound(theme_cache.item_hovered_sound);
		queue_accessibility_update();
		control->queue_redraw();
	}
}

PopupMenu::ItemColumns PopupMenu::_measure_item_columns() const {
	ItemColumns columns;
	columns.rtl = control->is_layout_rtl();
	columns.width = control->get_size().width;
	columns.gutter_compact = theme_cache.gutter_compact;

	for (int i = 0; i < items.size(); i++) {
		const Item &item = items[i];
		if (item.separator || !item.visible) {
			continue;
		}
		columns.icon = MAX(_get_item_icon_size(i).width, columns.icon);
		if (item.checkable_type) {
			columns.has_check_gutter = true;
			// A compact gutter has one column, which a checkable item with an icon does not fit.
			columns.gutter_compact = columns.gutter_compact && item.icon.is_null();
		}
	}
	if (!columns.has_check_gutter) {
		return columns;
	}

	const Ref<Texture2D> marks[] = { theme_cache.checked, theme_cache.radio_checked, theme_cache.checked_disabled, theme_cache.radio_checked_disabled, theme_cache.unchecked, theme_cache.radio_unchecked, theme_cache.unchecked_disabled, theme_cache.radio_unchecked_disabled };
	for (const Ref<Texture2D> &mark : marks) {
		columns.check = MAX(columns.check, mark->get_width());
	}
	return columns;
}

Texture2D *PopupMenu::_get_check_mark(const Item &in_item) const {
	const bool radio = in_item.checkable_type == Item::CHECKABLE_TYPE_RADIO_BUTTON;
	if (in_item.indeterminate) {
		return (in_item.disabled ? theme_cache.indeterminate_disabled : theme_cache.indeterminate).ptr();
	}
	if (!in_item.checked) {
		const Ref<Texture2D> &normal = radio ? theme_cache.radio_unchecked : theme_cache.unchecked;
		const Ref<Texture2D> &disabled = radio ? theme_cache.radio_unchecked_disabled : theme_cache.unchecked_disabled;
		return (in_item.disabled ? disabled : normal).ptr();
	}
	const Ref<Texture2D> &normal = radio ? theme_cache.radio_checked : theme_cache.checked;
	const Ref<Texture2D> &disabled = radio ? theme_cache.radio_checked_disabled : theme_cache.checked_disabled;
	return (in_item.disabled ? disabled : normal).ptr();
}

void PopupMenu::_draw_separator_line(const Ref<StyleBox> &in_style, const Point2 &in_position, float in_length, float in_row_height) {
	const int thickness = in_style->get_minimum_size().height;
	const int drop = Math::floor((in_row_height - thickness) / 2.0);
	in_style->draw(control->get_canvas_item(), Rect2(in_position + Point2(0, drop), Size2(in_length, thickness)));
}

// A separator with a label or an icon gets a line on each side of it, centered in the menu.
void PopupMenu::_draw_separator(const ItemColumns &in_columns, const ItemRow &in_row, const Point2 &in_cursor) {
	const Item &item = items[in_row.index];
	if (item.xl_text.is_empty() && item.icon.is_null()) {
		_draw_separator_line(theme_cache.separator_style, in_cursor, in_columns.width, in_row.height);
		return;
	}

	int content = item.text_buf->get_size().width + theme_cache.h_separation * 2;
	if (item.icon.is_valid()) {
		content += in_row.icon_size.width + theme_cache.h_separation;
	}
	const int center = in_columns.width / 2;
	const int content_left = center - content / 2;
	const int content_right = center + content / 2;
	if (content_left > in_cursor.x) {
		_draw_separator_line(theme_cache.labeled_separator_left, in_cursor, MAX(0, content_left - in_cursor.x), in_row.height);
	}
	if (content_right < in_columns.width) {
		_draw_separator_line(theme_cache.labeled_separator_right, Point2(content_right, in_cursor.y), MAX(0, in_columns.width - content_right), in_row.height);
	}
}

void PopupMenu::_draw_check_mark(const ItemColumns &in_columns, const ItemRow &in_row, const Point2 &in_cursor) {
	const Item &item = items[in_row.index];
	const Texture2D *mark = _get_check_mark(item);
	const real_t x = in_columns.rtl ? in_columns.width - in_cursor.x - mark->get_width() : in_cursor.x;
	mark->draw(control->get_canvas_item(), Point2(x, in_cursor.y + real_t(Math::floor((in_row.height - mark->get_height()) / 2.0))), item.icon_modulate);
}

// `in_lead` is the room between the cursor and the icon, on the reading side.
void PopupMenu::_draw_item_icon(const ItemColumns &in_columns, const ItemRow &in_row, const Point2 &in_cursor, real_t in_lead) {
	const Item &item = items[in_row.index];
	const Point2 at = in_columns.rtl ? Point2(in_columns.width - in_cursor.x - in_lead - in_row.icon_size.width, in_cursor.y) : in_cursor + Point2(in_lead, 0);
	const Point2 centering(0, Math::floor((in_row.height - in_row.icon_size.height) / 2.0));
	item.icon->draw_rect(control->get_canvas_item(), Rect2(at + centering, in_row.icon_size), false, item.icon_modulate);
}

void PopupMenu::_draw_submenu_arrow(const ItemColumns &in_columns, const ItemRow &in_row, const Point2 &in_cursor) {
	const Ref<Texture2D> &arrow = in_columns.rtl ? theme_cache.submenu_mirrored : theme_cache.submenu;
	const real_t x = in_columns.rtl ? theme_cache.item_end_padding : in_columns.width - arrow->get_width() - theme_cache.item_end_padding;
	arrow->draw(control->get_canvas_item(), Point2(x, in_cursor.y + Math::floor(in_row.height - arrow->get_height()) / 2), items[in_row.index].icon_modulate);
}

void PopupMenu::_draw_text_line(const Ref<TextLine> &in_line, const Point2 &in_position, const TextOutline &in_outline, const Color &in_color) {
	if (in_outline.size > 0 && in_outline.color.a > 0) {
		in_line->draw_outline(control->get_canvas_item(), in_position, in_outline.size, in_outline.color);
	}
	in_line->draw(control->get_canvas_item(), in_position, in_color);
}

// The room the check mark and icon columns take before a label.
real_t PopupMenu::_get_label_indent(const ItemColumns &in_columns) const {
	if (in_columns.gutter_compact) {
		return MAX(in_columns.icon, in_columns.check) + theme_cache.h_separation;
	}
	real_t indent = 0;
	if (in_columns.icon > 0) {
		indent += in_columns.icon + theme_cache.h_separation;
	}
	if (in_columns.has_check_gutter) {
		indent += in_columns.check + theme_cache.h_separation;
	}
	return indent;
}

void PopupMenu::_draw_item_label(const ItemColumns &in_columns, const ItemRow &in_row, const Point2 &in_cursor) {
	const Item &item = items[in_row.index];
	const Size2 extent = item.text_buf->get_size();
	const real_t x = in_columns.rtl ? in_columns.width - extent.width - in_cursor.x : in_cursor.x;
	Color color = item.disabled ? theme_cache.font_disabled_color : theme_cache.font_color;
	if (in_row.highlighted && !item.disabled) {
		color = theme_cache.font_hover_color;
	}
	const TextOutline outline = { theme_cache.font_outline_size, theme_cache.font_outline_color };
	_draw_text_line(item.text_buf, Point2(x, in_cursor.y + real_t(Math::floor((in_row.height - extent.y) / 2.0))), outline, color);
}

void PopupMenu::_draw_item_accelerator(const ItemColumns &in_columns, const ItemRow &in_row, const Point2 &in_cursor) {
	const Item &item = items[in_row.index];
	const Size2 extent = item.accel_text_buf->get_size();
	const real_t x = in_columns.rtl ? theme_cache.item_end_padding : in_columns.width - extent.x - theme_cache.item_end_padding;
	const TextOutline outline = { theme_cache.font_outline_size, theme_cache.font_outline_color };
	const Color &color = in_row.highlighted ? theme_cache.font_hover_color : theme_cache.font_accelerator_color;
	_draw_text_line(item.accel_text_buf, Point2(x, in_cursor.y + real_t(Math::floor((in_row.height - extent.y) / 2.0))), outline, color);
}

// A separator centers its icon and label as one block.
void PopupMenu::_draw_separator_content(const ItemColumns &in_columns, const ItemRow &in_row, const Point2 &in_cursor) {
	const Item &item = items[in_row.index];
	int lead = (in_columns.width - item.text_buf->get_size().width) / 2;
	if (item.icon.is_valid()) {
		lead -= (in_row.icon_size.width + theme_cache.h_separation) / 2;
		_draw_item_icon(in_columns, in_row, in_cursor, lead);
		if (!in_columns.rtl) {
			lead += in_row.icon_size.width + theme_cache.h_separation;
		}
	}
	if (item.submenu) {
		_draw_submenu_arrow(in_columns, in_row, in_cursor);
	}
	if (item.xl_text.is_empty()) {
		return;
	}
	const TextOutline outline = { theme_cache.font_separator_outline_size, theme_cache.font_separator_outline_color };
	const Point2 at(lead, in_cursor.y + Math::floor((in_row.height - item.text_buf->get_size().y) / 2.0));
	_draw_text_line(item.text_buf, at, outline, theme_cache.font_separator_color);
}

void PopupMenu::_draw_regular_content(const ItemColumns &in_columns, const ItemRow &in_row, const Point2 &in_cursor) {
	const Item &item = items[in_row.index];
	if (item.checkable_type) {
		_draw_check_mark(in_columns, in_row, in_cursor);
	}
	if (item.icon.is_valid()) {
		const bool own_column = !in_columns.gutter_compact && in_columns.has_check_gutter;
		_draw_item_icon(in_columns, in_row, in_cursor, own_column ? in_columns.check + theme_cache.h_separation : 0);
	}
	if (item.submenu) {
		_draw_submenu_arrow(in_columns, in_row, in_cursor);
	}
	_draw_item_label(in_columns, in_row, in_cursor + Point2(_get_label_indent(in_columns), 0));
}

void PopupMenu::_draw_item_row(const ItemColumns &in_columns, const ItemRow &in_row) {
	const Item &item = items[in_row.index];
	const bool chosen = item.checkable_type && item.checked && !item.separator;
	if (in_row.highlighted || chosen) {
		const Rect2 backing(in_row.origin + Point2(0, -theme_cache.v_separation / 2), Size2(in_columns.width, in_row.height + theme_cache.v_separation));
		// The pointer's row wins over the chosen one.
		const Ref<StyleBox> &style = in_row.highlighted ? theme_cache.hover_style : theme_cache.checked_row_style;
		style->draw(control->get_canvas_item(), backing);
	}

	Point2 cursor = in_row.origin + Point2(item.indent * theme_cache.indent, 0);
	if (item.separator) {
		_draw_separator(in_columns, in_row, cursor);
		_draw_separator_content(in_columns, in_row, cursor);
	} else {
		cursor.x += theme_cache.item_start_padding;
		_draw_regular_content(in_columns, in_row, cursor);
	}
	if (_has_accelerator(item)) {
		_draw_item_accelerator(in_columns, in_row, cursor);
	}
}

void PopupMenu::_draw_items() {
	control->set_custom_minimum_size(Size2(0, _get_items_total_height()));
	const ItemColumns columns = _measure_item_columns();

	real_t top = 0;
	bool first_visible = true;
	for (int i = 0; i < items.size(); i++) {
		if (!items[i].visible) {
			continue;
		}
		// The first row has half a separation above it, the others a whole one.
		top += first_visible ? theme_cache.v_separation / 2 : theme_cache.v_separation;
		first_visible = false;
		_shape_item(i);

		ItemRow row;
		row.index = i;
		row.origin = Point2(0, top);
		row.height = _get_item_height(i);
		row.icon_size = _get_item_icon_size(i);
		row.highlighted = (active_submenu_index == -1 && i == mouse_over) || i == active_submenu_index;
		_draw_item_row(columns, row);

		// Hit tests and submenu placement read these back.
		items.write[i]._ofs_cache = top;
		items.write[i]._height_cache = row.height;
		top += row.height;
	}
}

void PopupMenu::_update_search_bar_visibility() {
	if (search_bar) {
		if (search_bar_enabled) {
			int item_count = 0;
			for (const Item &item : items) {
				if (!item.separator) {
					item_count++;
				}
			}
			search_bar->set_visible(item_count >= search_bar_min_item_count);
		} else {
			search_bar->hide();
		}
	}
}

bool PopupMenu::_is_item_selectable(int in_index) const {
	const Item &item = items[in_index];
	return !item.separator && !item.disabled && item.visible;
}

// Walks from `in_from` to `in_to`, both included. Returns -1 when nothing there can be selected.
int PopupMenu::_find_selectable_item(int in_from, int in_to, int in_step) const {
	for (int i = in_from; i >= 0 && i < items.size() && (in_to - i) * in_step >= 0; i += in_step) {
		if (_is_item_selectable(i)) {
			return i;
		}
	}
	return -1;
}

// The next selectable item after the focused one, going round the ends.
int PopupMenu::_find_wrapping_item(int in_step) const {
	const int last = items.size() - 1;
	int start = mouse_over + in_step;
	if (start < 0 || start > last) {
		start = in_step > 0 ? 0 : last;
	}
	const int found = _find_selectable_item(start, in_step > 0 ? last : 0, in_step);
	if (found >= 0) {
		return found;
	}
	return _find_selectable_item(in_step > 0 ? 0 : last, in_step > 0 ? start - 1 : start, in_step);
}

void PopupMenu::_move_focus_to(int in_index) {
	mouse_over = in_index;
	play_theme_sound(theme_cache.focus_sound);
	emit_signal(CACHED_NAME("id_focused"), items[in_index].id);
	scroll_to_item(in_index);
	control->queue_redraw();
}

void PopupMenu::_highlight_item(int in_index) {
	prev_mouse_over = mouse_over;
	_move_focus_to(in_index);
	queue_accessibility_update();
}

bool PopupMenu::_highlight_first_available_item(int in_from, int in_to, bool in_reversed) {
	const int to = in_to > -1 ? in_to : items.size();
	const int found = in_reversed ? _find_selectable_item(in_from, to, -1) : _find_selectable_item(in_from, to - 1, 1);
	if (found < 0) {
		return false;
	}
	_highlight_item(found);
	return true;
}

void PopupMenu::_search_bar_text_changed(const String &in_new_text) {
	_filter_items(in_new_text);

	queue_accessibility_update();
	control->queue_redraw();
	child_controls_changed();
	notify_property_list_changed();
	_menu_changed();
}

void PopupMenu::_search_bar_focus_entered() {
	prev_mouse_over = mouse_over;
	mouse_over = -1;
	queue_accessibility_update();
	control->queue_redraw();
}

bool PopupMenu::_has_visible_item() const {
	for (const Item &item : items) {
		if (item.visible) {
			return true;
		}
	}
	return false;
}

void PopupMenu::_show_all_items() {
	for (Item &item : items) {
		item.visible = true;
	}
}

// A match stays on screen together with everything in its submenu.
void PopupMenu::_reveal_item(int in_index) {
	Item &item = items.write[in_index];
	item.visible = true;
	if (item.submenu) {
		item.submenu->_show_all_items();
	}
}

void PopupMenu::_filter_items(const String &in_query) {
	// Submenus go first, because a parent item shows when anything under it matches.
	for (Item &item : items) {
		if (item.submenu) {
			item.submenu->_filter_items(in_query);
		}
	}
	if (in_query.is_empty()) {
		_show_all_items();
		return;
	}

	PackedStringArray labels;
	labels.reserve(items.size());
	Vector<int> owners;
	owners.reserve(items.size());
	for (int i = 0; i < items.size(); i++) {
		Item &item = items.write[i];
		item.visible = item.submenu && item.submenu->_has_visible_item();
		if (!item.separator) {
			labels.append(item.text);
			owners.append(i);
		}
	}

	FuzzySearch fuzzy;
	fuzzy.set_max_results(labels.size());
	fuzzy.set_max_misses(search_bar_fuzzy_search_max_misses);
	fuzzy.set_use_exact_tokens(!search_bar_fuzzy_search_enabled);
	for (const Ref<FuzzySearchMatch> &match : fuzzy.search_all(in_query, labels)) {
		_reveal_item(owners[match->get_original_index()]);
	}
}

void PopupMenu::_close_pressed() {
	if (this_submenu_index != -1 && active_submenu_index != -1) { // Close secondary submenus on first submenu close.
		RETURN_IF_BAD_INDEX_MSG(active_submenu_index, items.size(), vformat("Invalid active_submenu_index index %d in _close_pressed.", active_submenu_index));
		items[active_submenu_index].submenu->_close_pressed();
	}
	Popup::_close_pressed();
}

void PopupMenu::_cancel_submenu_close() {
	submenu_mouse_exited_ticks_msec = -1;
	mouse_movement_was_tested = false;
	close_suspended_timer->stop();
	close_was_suspended = false;
	submenu_timer->stop();
}

// Closes this submenu unless the pointer is on its way to it.
void PopupMenu::_close_unless_approaching(PopupMenu *in_parent, const Point2 &in_pointer) {
	in_parent->mouse_movement_was_tested = true;
	// Embedded windows report positions relative to themselves.
	if (is_embedded()) {
		in_parent->last_submenu_mouse_position += get_position() - in_parent->get_position();
	}
	const Vector2 screen_pointer = in_pointer + in_parent->get_position();
	const Vector2 since_exit = in_pointer - in_parent->last_submenu_mouse_position;
	if (!_is_mouse_moving_toward_submenu(since_exit, in_parent->is_active_submenu_left, screen_pointer, in_parent->active_submenu_target_line)) {
		in_parent->close_suspended_timer->stop();
		in_parent->close_was_suspended = false;
		_close_pressed();
	}
}

void PopupMenu::_close_or_suspend() {
	if (this_submenu_index == -1) {
		_close_pressed();
		return;
	}
	PopupMenu *parent_menu = Object::cast_to<PopupMenu>(get_parent());
	RETURN_IF_NULL(parent_menu);
	const Point2 pointer = is_embedded() ? parent_menu->get_mouse_position() * parent_menu->get_content_scale_factor() : Point2(DisplaySystem::get_singleton()->mouse_get_position() - parent_menu->get_position());
	if (parent_menu->_get_mouse_over(pointer) == this_submenu_index) {
		parent_menu->_cancel_submenu_close();
		return;
	}

	if (parent_menu->submenu_mouse_exited_ticks_msec == -1) {
		parent_menu->submenu_mouse_exited_ticks_msec = OS::get_singleton()->get_ticks_msec();
	}
	// The close is put off once, to give the pointer time to reach the submenu.
	if (!parent_menu->close_was_suspended && parent_menu->close_suspended_timer->is_stopped()) {
		parent_menu->close_suspended_timer->start();
		parent_menu->close_was_suspended = true;
		parent_menu->submenu_timer->stop();
		return;
	}

	const uint64_t away_msec = OS::get_singleton()->get_ticks_msec() - parent_menu->submenu_mouse_exited_ticks_msec;
	if (parent_menu->mouse_movement_was_tested) {
		if (away_msec > CLOSE_SUSPENDED_TIMER_DELAY * 1000) {
			_close_pressed();
		}
	} else if (away_msec > 30) {
		// The direction is only clear after the pointer has moved for a moment.
		_close_unless_approaching(parent_menu, pointer);
	}
}

void PopupMenu::_shape_item(int in_idx_arg) const {
	if (items.write[in_idx_arg].dirty) {
		items.write[in_idx_arg].text_buf->clear();

		Ref<Font> font = items[in_idx_arg].separator ? theme_cache.font_separator : theme_cache.font;
		int font_size = items[in_idx_arg].separator ? theme_cache.font_separator_size : theme_cache.font_size;

		if (items[in_idx_arg].text_direction == Control::TEXT_DIRECTION_INHERITED) {
			items.write[in_idx_arg].text_buf->set_direction(is_layout_rtl() ? TextSystem::DIRECTION_RTL : TextSystem::DIRECTION_LTR);
		} else {
			items.write[in_idx_arg].text_buf->set_direction((TextSystem::Direction)items[in_idx_arg].text_direction);
		}
		const String &lang = items[in_idx_arg].language.is_empty() ? _get_locale() : items[in_idx_arg].language;
		items.write[in_idx_arg].text_buf->add_string(items.write[in_idx_arg].xl_text, font, font_size, lang);

		items.write[in_idx_arg].accel_text_buf->clear();
		items.write[in_idx_arg].accel_text_buf->set_direction(is_layout_rtl() ? TextSystem::DIRECTION_RTL : TextSystem::DIRECTION_LTR);
		items.write[in_idx_arg].accel_text_buf->add_string(_get_accel_text(items.write[in_idx_arg]), font, font_size, lang);
		items.write[in_idx_arg].dirty = false;
	}
}

void PopupMenu::_menu_changed() {
	_update_search_bar_visibility();
	emit_signal(CACHED_NAME("menu_changed"));
}

void PopupMenu::_update_shadow_offsets() const {
	if (!DisplaySystem::get_singleton()->is_window_transparency_available() && !is_embedded()) {
		panel->set_offsets_preset(Control::PRESET_FULL_RECT, Control::PRESET_MODE_MINSIZE, 0);
		return;
	}

	Ref<StyleBoxFlat> sb = theme_cache.panel_style;
	if (sb.is_null()) {
		panel->set_offsets_preset(Control::PRESET_FULL_RECT, Control::PRESET_MODE_MINSIZE, 0);
		return;
	}

	const int shadow_size = sb->get_shadow_size();
	if (shadow_size == 0) {
		panel->set_offsets_preset(Control::PRESET_FULL_RECT, Control::PRESET_MODE_MINSIZE, 0);
		return;
	}

	// Offset the background panel so it leaves space inside the window for the shadows to be drawn.
	const Point2 shadow_offset = sb->get_shadow_offset();
	if (is_layout_rtl()) {
		panel->set_offset(SIDE_LEFT, MAX(0, shadow_size + shadow_offset.x));
		panel->set_offset(SIDE_RIGHT, MIN(0, -shadow_size + shadow_offset.x));
	} else {
		panel->set_offset(SIDE_LEFT, MAX(0, shadow_size - shadow_offset.x));
		panel->set_offset(SIDE_RIGHT, MIN(0, -shadow_size - shadow_offset.x));
	}
	panel->set_offset(SIDE_TOP, MAX(0, shadow_size - shadow_offset.y));
	panel->set_offset(SIDE_BOTTOM, MIN(0, -shadow_size - shadow_offset.y));
}

Rect2i PopupMenu::_popup_adjust_rect() const {
	Rect2i current = Popup::_popup_adjust_rect();
	if (current == Rect2i()) {
		return current;
	}

	pre_popup_rect = current;

	_update_shadow_offsets();

	if (is_layout_rtl()) {
		current.position -= Vector2(-panel->get_offset(SIDE_RIGHT), panel->get_offset(SIDE_TOP)) * get_content_scale_factor();
	} else {
		current.position -= Vector2(panel->get_offset(SIDE_LEFT), panel->get_offset(SIDE_TOP)) * get_content_scale_factor();
	}
	current.size += Vector2(panel->get_offset(SIDE_LEFT) - panel->get_offset(SIDE_RIGHT), panel->get_offset(SIDE_TOP) - panel->get_offset(SIDE_BOTTOM)) * get_content_scale_factor();

	return current;
}

void PopupMenu::add_child_notify(Entity *in_child) {
	Window::add_child_notify(in_child);

	if (global_menu.is_valid()) {
		PopupMenu *pm = Object::cast_to<PopupMenu>(in_child);
		for (int i = 0; i < items.size(); i++) {
			if (items[i].submenu == in_child) {
				RID submenu_rid = pm->bind_global_menu();
				NativeMenu::get_singleton()->set_item_submenu(global_menu, i, submenu_rid);
				items.write[i].submenu_bound = true;
			}
		}
	}
	_menu_changed();
}

void PopupMenu::remove_child_notify(Entity *in_child) {
	Window::remove_child_notify(in_child);

	PopupMenu *pm = Object::cast_to<PopupMenu>(in_child);
	if (!pm) {
		return;
	}
	if (Object::cast_to<PopupMenu>(in_child) && global_menu.is_valid()) {
		for (int i = 0; i < items.size(); i++) {
			if (items[i].submenu == in_child) {
				NativeMenu::get_singleton()->set_item_submenu(global_menu, i, RID());
				items.write[i].submenu_bound = false;
			}
		}
		pm->unbind_global_menu();
	}
	_menu_changed();
}

void PopupMenu::_accessibility_action_click(const Variant &in_data_arg, int in_idx_arg) {
	activate_item(in_idx_arg);
}

RID PopupMenu::get_focused_accessibility_element() const {
	if (mouse_over == -1) {
		return get_accessibility_element();
	} else {
		const Item &item = items[mouse_over];
		return item.accessibility_item_element;
	}
}

String PopupMenu::_get_accessibility_name() const {
	if (has_meta("_menu_name")) {
		return get_meta("_menu_name", get_name());
	} else {
		return Window::_get_accessibility_name();
	}
}

void PopupMenu::_drop_accessibility_elements() {
	for (Item &item : items) {
		item.accessibility_item_element = RID();
	}
	accessibility_scroll_element = RID();
}

// Tells the screen reader about one item. `in_position` counts the items that are not separators.
void PopupMenu::_describe_item(int in_index, const Rect2 &in_bounds, int in_position) {
	// Indexed by the checkable type.
	static constexpr AccessibilitySystemEnums::AccessibilityRole roles[] = {
		AccessibilitySystemEnums::AccessibilityRole::ROLE_MENU_ITEM,
		AccessibilitySystemEnums::AccessibilityRole::ROLE_MENU_ITEM_CHECK_BOX,
		AccessibilitySystemEnums::AccessibilityRole::ROLE_MENU_ITEM_RADIO,
	};
	AccessibilitySystem *accessibility = AccessibilitySystem::get_singleton();
	const Item &item = items[in_index];
	const RID element = item.accessibility_item_element;

	accessibility->update_set_role(element, roles[item.checkable_type]);
	if (item.checkable_type != Item::CHECKABLE_TYPE_NONE) {
		accessibility->update_set_checked(element, item.checked);
	}
	accessibility->update_add_action(element, AccessibilitySystemEnums::AccessibilityAction::ACTION_CLICK, member_callable(this, &PopupMenu::_accessibility_action_click).bind(in_index));
	accessibility->update_set_list_item_index(element, in_position);
	accessibility->update_set_list_item_level(element, 0);
	accessibility->update_set_list_item_selected(element, in_index == mouse_over);
	accessibility->update_set_name(element, item.xl_text);
	accessibility->update_set_flag(element, AccessibilitySystemEnums::AccessibilityFlags::FLAG_DISABLED, item.disabled);
	accessibility->update_set_flag(element, AccessibilitySystemEnums::AccessibilityFlags::FLAG_HIDDEN, !item.visible);
	accessibility->update_set_tooltip(element, item.tooltip);
	accessibility->update_set_bounds(element, in_bounds);
	item.accessibility_item_dirty = false;
}

// Only items that are new, changed or whose focus changed are described again.
void PopupMenu::_update_item_elements() {
	const float width = control->get_size().width;
	Point2 top_left = scroll_container->get_global_position();
	int at = 0;
	bool first_visible = true;
	for (int i = 0; i < items.size(); i++) {
		const Item &item = items[i];
		if (item.accessibility_item_element.is_null()) {
			item.accessibility_item_element = AccessibilitySystem::get_singleton()->create_sub_element(accessibility_scroll_element, AccessibilitySystemEnums::AccessibilityRole::ROLE_MENU_ITEM);
			item.accessibility_item_dirty = true;
		}
		// The gap goes before the item, so the bounds match the drawn rows despite rounding.
		if (item.visible) {
			top_left.y += first_visible ? 0 : theme_cache.v_separation;
			first_visible = false;
		}

		const float height = _get_item_height(i);
		if (item.accessibility_item_dirty || i == prev_mouse_over || i == mouse_over) {
			const Point2 indented = top_left + Point2(item.indent * theme_cache.indent, 0);
			_describe_item(i, Rect2(indented, Size2(width, height + theme_cache.v_separation)), at);
		}

		if (item.visible) {
			top_left.y += height;
			at += item.separator ? 0 : 1;
		}
	}
}

void PopupMenu::_update_accessibility() {
	const RID element = get_accessibility_element();
	RETURN_IF(element.is_null());

	AccessibilitySystem *accessibility = AccessibilitySystem::get_singleton();
	accessibility->update_set_role(element, AccessibilitySystemEnums::AccessibilityRole::ROLE_MENU);
	int count = 0;
	for (const Item &item : items) {
		if (item.visible && !item.separator) {
			count++;
		}
	}
	accessibility->update_set_list_item_count(element, count);

	if (accessibility_scroll_element.is_null()) {
		accessibility_scroll_element = accessibility->create_sub_element(element, AccessibilitySystemEnums::AccessibilityRole::ROLE_CONTAINER);
	}
	const VScrollBar *scroll_bar = scroll_container->get_v_scroll_bar();
	accessibility->update_set_transform(accessibility_scroll_element, Transform2D(0, Vector2i(0, -scroll_bar->get_value())));
	accessibility->update_set_bounds(accessibility_scroll_element, Rect2(0, 0, get_size().x, scroll_bar->get_max()));
	_update_item_elements();
	prev_mouse_over = -1;
}

void PopupMenu::_apply_theme() {
	search_bar->set_right_icon(get_theme_icon(CACHED_NAME("search")));
	vbox_container->add_theme_constant_override(CACHED_NAME("separation"), theme_cache.search_bar_separation);
	panel->add_theme_style_override(SCENE_NAME(panel), theme_cache.panel_style);
	if (is_visible()) {
		_update_shadow_offsets();
	}
#ifdef TOOLS_ENABLED
	update_configuration_warnings();
#endif
}

void PopupMenu::_retranslate_items() {
	NativeMenu *native = NativeMenu::get_singleton();
	const bool mirrored = global_menu.is_valid();
	if (mirrored) {
		native->set_interface_direction(global_menu, control->is_layout_rtl());
	}
	for (int i = 0; i < items.size(); i++) {
		Item &item = items.write[i];
		item.xl_text = _atr(i, item.text);
		item.dirty = true;
		item.accessibility_item_dirty = true;
		if (mirrored) {
			native->set_item_text(global_menu, i, item.xl_text);
		}
		_shape_item(i);
		queue_accessibility_update();
	}
	child_controls_changed();
	_menu_changed();
	control->queue_redraw();
}

// A resize made while the menu is open is kept when it closes.
void PopupMenu::_forget_popup_rect_if_resized() {
	if (!is_visible()) {
		return;
	}
	const Vector2i shadow = Vector2i(panel->get_offset(SIDE_LEFT) - panel->get_offset(SIDE_RIGHT), panel->get_offset(SIDE_TOP) - panel->get_offset(SIDE_BOTTOM));
	if (pre_popup_rect.size + shadow != get_size()) {
		pre_popup_rect = Rect2i();
	}
}

void PopupMenu::_repeat_focus_step(int in_step) {
	gamepad_event_delay_ms = GAMEPAD_EVENT_REPEAT_RATE_MS + gamepad_event_delay_ms;
	const int found = _find_wrapping_item(in_step);
	if (found >= 0) {
		_move_focus_to(found);
	}
}

// Moves the focus while a direction is held. Returns true when the direction was let go.
bool PopupMenu::_try_repeat_gamepad_move() {
	if (!joypad_event_process || !has_focus_or_active_popup()) {
		return false;
	}
	Input *input = Input::get_singleton();
	if (input->is_action_just_released("ui_up") || input->is_action_just_released("ui_down")) {
		gamepad_event_delay_ms = DEFAULT_GAMEPAD_EVENT_DELAY_MS;
		set_internal_frame_enabled(false);
		return true;
	}

	gamepad_event_delay_ms -= get_frame_delta();
	if (gamepad_event_delay_ms > 0) {
		return false;
	}
	if (input->is_action_pressed("ui_down")) {
		_repeat_focus_step(1);
	}
	if (input->is_action_pressed("ui_up")) {
		_repeat_focus_step(-1);
	}
	return false;
}

// Operating system windows get no motion events outside themselves, so a submenu polls the pointer.
void PopupMenu::_close_if_pointer_left_area() {
	if (activated_by_keyboard || is_embedded() || autohide_areas.is_empty() || this_submenu_index == -1) {
		return;
	}
	PopupMenu *parent_menu = Object::cast_to<PopupMenu>(get_parent());
	RETURN_IF_NULL(parent_menu);
	const Point2 pointer = DisplaySystem::get_singleton()->mouse_get_position() - get_position();
	const Point2 in_parent_areas = pointer - parent_menu->panel_offset_start;
	const Rect2 own_area(Point2(), control->get_size() * get_content_scale_factor());
	if (!own_area.has_point(in_parent_areas) && _is_in_autohide_area(in_parent_areas)) {
		_close_or_suspend();
	}
}

void PopupMenu::_return_focus_to_search_bar() {
	LineEdit *parent_search_bar = Object::cast_to<LineEdit>(get_parent());
	if (parent_search_bar == nullptr || !parent_search_bar->is_visible()) {
		return;
	}
	Window *window = Object::cast_to<Window>(parent_search_bar->get_viewport());
	if (window) {
		window->grab_focus();
	}
}

void PopupMenu::_on_hidden() {
	this_submenu_index = -1;
	if (!search_bar->get_text().is_empty()) {
		search_bar->clear();
		_search_bar_text_changed("");
	}
	if (is_embedded()) {
		_return_focus_to_search_bar();
	}
	if (mouse_over >= 0) {
		prev_mouse_over = mouse_over;
		mouse_over = -1;
		queue_accessibility_update();
		control->queue_redraw();
	}
	for (int i = 0; i < items.size(); i++) {
		if (items[i].submenu) {
			items[i].submenu->hide();
		}
	}
	set_internal_frame_enabled(false);

	// A hidden menu has no shadow, so its size holds no room for one.
	panel->set_offsets_preset(Control::PRESET_FULL_RECT, Control::PRESET_MODE_MINSIZE, 0);
	if (pre_popup_rect != Rect2i()) {
		set_position(pre_popup_rect.position);
		set_size(pre_popup_rect.size);
		pre_popup_rect = Rect2i();
	}
}

void PopupMenu::_on_shown() {
	if (!is_embedded()) {
		joypad_event_process = false;
		set_internal_frame_enabled(true);
	}
	// Shown without a `popup_*()` call, so only the offsets change.
	if (pre_popup_rect == Rect2i()) {
		_update_shadow_offsets();
	}
}

void PopupMenu::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_EXIT_STAGE: {
			if (system_menu_id != NativeMenu::INVALID_MENU_ID) {
				unbind_global_menu();
			}
			[[fallthrough]];
		}
		case NOTIFICATION_ACCESSIBILITY_INVALIDATE: {
			_drop_accessibility_elements();
		} break;

		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			_update_accessibility();
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			PopupMenu *parent_menu = Object::cast_to<PopupMenu>(get_parent());
			if (parent_menu) {
				set_submenu_popup_delay(parent_menu->get_submenu_popup_delay());
			}
			if (system_menu_id != NativeMenu::INVALID_MENU_ID) {
				bind_global_menu();
			}
		} break;

		case Control::NOTIFICATION_LAYOUT_DIRECTION_CHANGED:
		case NOTIFICATION_THEME_CHANGED: {
			_apply_theme();
			[[fallthrough]];
		}
		case NOTIFICATION_TRANSLATION_CHANGED: {
			_retranslate_items();
		} break;

		case NOTIFICATION_WM_MOUSE_ENTER: {
			// The context menu of the search bar keeps the focus while it is open.
			if (is_embedded() && search_bar->is_menu_visible()) {
				return;
			}
			grab_focus();
		} break;

		case NOTIFICATION_WM_MOUSE_EXIT: {
			mouse_over = -1;
			queue_accessibility_update();
			control->queue_redraw();
		} break;

		case NOTIFICATION_WM_SIZE_CHANGED: {
			_forget_popup_rect_if_resized();
		} break;

		case NOTIFICATION_POST_POPUP: {
			popup_time_msec = OS::get_singleton()->get_ticks_msec();
			initial_button_mask = Input::get_singleton()->get_mouse_button_mask();
			during_grabbed_click = (bool)initial_button_mask;
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			if (!_try_repeat_gamepad_move()) {
				_close_if_pointer_left_area();
			}
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible()) {
				_on_shown();
			} else {
				_on_hidden();
			}
		} break;
	}
}

/* Adding items. */

PopupMenu::Item PopupMenu::_make_item(const String &in_label, int in_id_arg) const {
	Item item;
	item.text = in_label;
	item.xl_text = atr(in_label);
	item.id = in_id_arg == -1 ? items.size() : in_id_arg;
	return item;
}

PopupMenu::Item PopupMenu::_make_shortcut_item(const Ref<Shortcut> &in_shortcut, int in_id_arg, bool in_global) {
	_ref_shortcut(in_shortcut);
	Item item = _make_item(in_shortcut->get_name(), in_id_arg);
	item.shortcut = in_shortcut;
	item.shortcut_is_global = in_global;
	return item;
}

// Adds the entry for an item to the native menu and returns its index there.
int PopupMenu::_add_native_entry(int in_index) {
	const Item &item = items[in_index];
	const Callable activate = member_callable(this, &PopupMenu::activate_item);
	return NativeMenu::get_singleton()->add_item(global_menu, item.xl_text, activate, item.shortcut_is_global ? activate : Callable(), in_index);
}

// The native menu shows the submenu itself, so this menu no longer watches it close.
void PopupMenu::_link_native_submenu(int in_native_index, PopupMenu *in_submenu) {
	const RID submenu_rid = in_submenu->bind_global_menu();
	NativeMenu::get_singleton()->set_item_submenu(global_menu, in_native_index, submenu_rid);
	const Callable hidden = member_callable(this, &PopupMenu::_submenu_hidden);
	if (in_submenu->is_connected("popup_hide", hidden)) {
		in_submenu->disconnect("popup_hide", hidden);
	}
}

bool PopupMenu::_has_usable_shortcut(const Item &in_item) const {
	return !in_item.shortcut_is_disabled && in_item.shortcut.is_valid() && in_item.shortcut->has_valid_event();
}

// A native item shows one accelerator, from the first key event the menu can express.
void PopupMenu::_set_native_shortcut(int in_native_index, const Item &in_item) {
	const Array events = in_item.shortcut->get_events();
	for (const Variant &event : events) {
		const Ref<InputEventKey> key = event;
		if (key.is_valid() && _set_item_accelerator(in_native_index, key)) {
			return;
		}
	}
}

void PopupMenu::_set_native_accelerator(int in_native_index, const Item &in_item) {
	if (_has_usable_shortcut(in_item)) {
		_set_native_shortcut(in_native_index, in_item);
	} else if (in_item.accel != Key::NONE) {
		NativeMenu::get_singleton()->set_item_accelerator(global_menu, in_native_index, in_item.accel);
	}
}

void PopupMenu::_set_native_checkable(int in_native_index, const Item &in_item) {
	if (in_item.checkable_type == Item::CHECKABLE_TYPE_CHECK_BOX) {
		NativeMenu::get_singleton()->set_item_checkable(global_menu, in_native_index, true);
	} else if (in_item.checkable_type == Item::CHECKABLE_TYPE_RADIO_BUTTON) {
		NativeMenu::get_singleton()->set_item_radio_checkable(global_menu, in_native_index, true);
	}
}

// Copies a freshly added item to the bound native menu.
void PopupMenu::_mirror_new_item(int in_index) {
	NativeMenu *native = NativeMenu::get_singleton();
	const int native_index = _add_native_entry(in_index);
	Item &item = items.write[in_index];
	if (item.submenu) {
		_link_native_submenu(native_index, item.submenu);
		item.submenu_bound = true;
		return;
	}
	_set_native_accelerator(native_index, item);
	if (item.icon.is_valid()) {
		native->set_item_icon(global_menu, native_index, item.icon);
	}
	_set_native_checkable(native_index, item);
	if (item.max_states != 0 || item.state != 0) {
		native->set_item_max_states(global_menu, native_index, item.max_states);
		native->set_item_state(global_menu, native_index, item.state);
	}
}

// Copies an item and every state it has gathered to the native menu being bound.
void PopupMenu::_mirror_bound_item(int in_index) {
	NativeMenu *native = NativeMenu::get_singleton();
	const int native_index = _add_native_entry(in_index);
	Item &item = items.write[in_index];
	if (item.submenu) {
		_link_native_submenu(native_index, item.submenu);
		item.submenu_bound = true;
	}
	_set_native_checkable(native_index, item);
	native->set_item_checked(global_menu, native_index, item.checked);
	native->set_item_disabled(global_menu, native_index, item.disabled);
	native->set_item_max_states(global_menu, native_index, item.max_states);
	native->set_item_icon(global_menu, native_index, item.icon);
	native->set_item_state(global_menu, native_index, item.state);
	native->set_item_indentation_level(global_menu, native_index, item.indent);
	native->set_item_tooltip(global_menu, native_index, item.tooltip);
	_set_native_accelerator(native_index, item);
}

// Stores a new item and shows it. The caller announces the change.
void PopupMenu::_append_item(const Item &in_item) {
	items.push_back(in_item);
	const int index = items.size() - 1;
	if (global_menu.is_valid()) {
		_mirror_new_item(index);
	} else if (in_item.submenu) {
		const Callable hidden = member_callable(this, &PopupMenu::_submenu_hidden);
		if (!in_item.submenu->is_connected("popup_hide", hidden)) {
			in_item.submenu->connect("popup_hide", hidden);
		}
	}
	_shape_item(index);
	queue_accessibility_update();
	control->queue_redraw();
	child_controls_changed();
}

void PopupMenu::add_item(const String &in_label, int in_id_arg, Key in_accel) {
	Item item = _make_item(in_label, in_id_arg);
	item.accel = in_accel;
	_append_item(item);
	notify_property_list_changed();
	_menu_changed();
}

void PopupMenu::add_icon_item(const Ref<Texture2D> &in_icon, const String &in_label, int in_id_arg, Key in_accel) {
	Item item = _make_item(in_label, in_id_arg);
	item.accel = in_accel;
	item.icon = in_icon;
	_append_item(item);
	notify_property_list_changed();
	_menu_changed();
}

void PopupMenu::add_check_item(const String &in_label, int in_id_arg, Key in_accel) {
	Item item = _make_item(in_label, in_id_arg);
	item.accel = in_accel;
	item.checkable_type = Item::CHECKABLE_TYPE_CHECK_BOX;
	_append_item(item);
	notify_property_list_changed();
	_menu_changed();
}

void PopupMenu::add_icon_check_item(const Ref<Texture2D> &in_icon, const String &in_label, int in_id_arg, Key in_accel) {
	Item item = _make_item(in_label, in_id_arg);
	item.accel = in_accel;
	item.icon = in_icon;
	item.checkable_type = Item::CHECKABLE_TYPE_CHECK_BOX;
	_append_item(item);
	notify_property_list_changed();
	_menu_changed();
}

void PopupMenu::add_radio_check_item(const String &in_label, int in_id_arg, Key in_accel) {
	Item item = _make_item(in_label, in_id_arg);
	item.accel = in_accel;
	item.checkable_type = Item::CHECKABLE_TYPE_RADIO_BUTTON;
	_append_item(item);
	notify_property_list_changed();
	_menu_changed();
}

void PopupMenu::add_icon_radio_check_item(const Ref<Texture2D> &in_icon, const String &in_label, int in_id_arg, Key in_accel) {
	Item item = _make_item(in_label, in_id_arg);
	item.accel = in_accel;
	item.icon = in_icon;
	item.checkable_type = Item::CHECKABLE_TYPE_RADIO_BUTTON;
	_append_item(item);
	notify_property_list_changed();
	_menu_changed();
}

void PopupMenu::add_multistate_item(const String &in_label, int in_max_states, int in_default_state, int in_id_arg, Key in_accel) {
	Item item = _make_item(in_label, in_id_arg);
	item.accel = in_accel;
	item.max_states = in_max_states;
	item.state = in_default_state;
	_append_item(item);
	_menu_changed();
	notify_property_list_changed();
}

void PopupMenu::add_shortcut(const Ref<Shortcut> &in_shortcut, int in_id_arg, bool in_global, bool in_allow_echo) {
	RETURN_IF_MSG(in_shortcut.is_null(), "Cannot add item with invalid Shortcut.");
	Item item = _make_shortcut_item(in_shortcut, in_id_arg, in_global);
	item.allow_echo = in_allow_echo;
	_append_item(item);
	notify_property_list_changed();
	_menu_changed();
}

void PopupMenu::add_icon_shortcut(const Ref<Texture2D> &in_icon, const Ref<Shortcut> &in_shortcut, int in_id_arg, bool in_global, bool in_allow_echo) {
	RETURN_IF_MSG(in_shortcut.is_null(), "Cannot add item with invalid Shortcut.");
	Item item = _make_shortcut_item(in_shortcut, in_id_arg, in_global);
	item.allow_echo = in_allow_echo;
	item.icon = in_icon;
	_append_item(item);
	notify_property_list_changed();
	_menu_changed();
}

void PopupMenu::add_check_shortcut(const Ref<Shortcut> &in_shortcut, int in_id_arg, bool in_global) {
	RETURN_IF_MSG(in_shortcut.is_null(), "Cannot add item with invalid Shortcut.");
	Item item = _make_shortcut_item(in_shortcut, in_id_arg, in_global);
	item.checkable_type = Item::CHECKABLE_TYPE_CHECK_BOX;
	_append_item(item);
	notify_property_list_changed();
	_menu_changed();
}

void PopupMenu::add_icon_check_shortcut(const Ref<Texture2D> &in_icon, const Ref<Shortcut> &in_shortcut, int in_id_arg, bool in_global) {
	RETURN_IF_MSG(in_shortcut.is_null(), "Cannot add item with invalid Shortcut.");
	Item item = _make_shortcut_item(in_shortcut, in_id_arg, in_global);
	item.icon = in_icon;
	item.checkable_type = Item::CHECKABLE_TYPE_CHECK_BOX;
	_append_item(item);
	notify_property_list_changed();
	_menu_changed();
}

void PopupMenu::add_radio_check_shortcut(const Ref<Shortcut> &in_shortcut, int in_id_arg, bool in_global) {
	RETURN_IF_MSG(in_shortcut.is_null(), "Cannot add item with invalid Shortcut.");
	Item item = _make_shortcut_item(in_shortcut, in_id_arg, in_global);
	item.checkable_type = Item::CHECKABLE_TYPE_RADIO_BUTTON;
	_append_item(item);
	notify_property_list_changed();
	_menu_changed();
}

void PopupMenu::add_icon_radio_check_shortcut(const Ref<Texture2D> &in_icon, const Ref<Shortcut> &in_shortcut, int in_id_arg, bool in_global) {
	RETURN_IF_MSG(in_shortcut.is_null(), "Cannot add item with invalid Shortcut.");
	Item item = _make_shortcut_item(in_shortcut, in_id_arg, in_global);
	item.icon = in_icon;
	item.checkable_type = Item::CHECKABLE_TYPE_RADIO_BUTTON;
	_append_item(item);
	notify_property_list_changed();
	_menu_changed();
}

void PopupMenu::add_submenu_entity_item(const String &in_label, PopupMenu *in_submenu, int in_id_arg) {
	RETURN_IF_NULL(in_submenu);

	if (in_submenu->get_parent() != this) {
		RETURN_IF_MSG(in_submenu->get_parent() != nullptr, vformat("The submenu \"%s\" already has a different parent.", in_submenu->get_name()));
		add_child(in_submenu);
	}

	Item item = _make_item(in_label, in_id_arg);
	item.submenu = in_submenu;
	_append_item(item);
	notify_property_list_changed();
	_menu_changed();
}

/* Methods to modify existing items. */

void PopupMenu::set_item_text(int in_idx_arg, const String &in_text) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());
	if (items[in_idx_arg].text == in_text) {
		return;
	}
	items.write[in_idx_arg].text = in_text;
	items.write[in_idx_arg].xl_text = _atr(in_idx_arg, in_text);
	items.write[in_idx_arg].dirty = true;
	items.write[in_idx_arg].accessibility_item_dirty = true;

	if (global_menu.is_valid()) {
		NativeMenu::get_singleton()->set_item_text(global_menu, in_idx_arg, items[in_idx_arg].xl_text);
	}

	_shape_item(in_idx_arg);
	queue_accessibility_update();
	control->queue_redraw();

	child_controls_changed();
	_menu_changed();
}

void PopupMenu::set_item_text_direction(int in_idx_arg, Control::TextDirection in_text_direction) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());
	RETURN_IF((int)in_text_direction < -1 || (int)in_text_direction > 3);

	if (items[in_idx_arg].text_direction != in_text_direction) {
		items.write[in_idx_arg].text_direction = in_text_direction;
		items.write[in_idx_arg].dirty = true;
		items.write[in_idx_arg].accessibility_item_dirty = true;

		_shape_item(in_idx_arg);
		queue_accessibility_update();
		control->queue_redraw();
	}
}

void PopupMenu::set_item_language(int in_idx_arg, const String &in_language) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());
	if (items[in_idx_arg].language != in_language) {
		items.write[in_idx_arg].language = in_language;
		items.write[in_idx_arg].dirty = true;
		items.write[in_idx_arg].accessibility_item_dirty = true;

		_shape_item(in_idx_arg);
		queue_accessibility_update();
		control->queue_redraw();
	}
}

void PopupMenu::set_item_auto_translate_mode(int in_idx_arg, AutoTranslateMode in_mode) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());
	if (items[in_idx_arg].auto_translate_mode == in_mode) {
		return;
	}
	items.write[in_idx_arg].auto_translate_mode = in_mode;
	items.write[in_idx_arg].xl_text = _atr(in_idx_arg, items[in_idx_arg].text);
	items.write[in_idx_arg].dirty = true;
	control->queue_redraw();
}

void PopupMenu::set_item_icon(int in_idx_arg, const Ref<Texture2D> &in_icon) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items[in_idx_arg].icon == in_icon) {
		return;
	}

	items.write[in_idx_arg].icon = in_icon;

	if (global_menu.is_valid()) {
		NativeMenu::get_singleton()->set_item_icon(global_menu, in_idx_arg, items[in_idx_arg].icon);
	}

	control->queue_redraw();
	child_controls_changed();
	_menu_changed();
}

void PopupMenu::set_item_icon_max_width(int in_idx_arg, int in_width_arg) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items[in_idx_arg].icon_max_width == in_width_arg) {
		return;
	}

	items.write[in_idx_arg].icon_max_width = in_width_arg;

	control->queue_redraw();
	child_controls_changed();
	_menu_changed();
}

void PopupMenu::set_item_icon_modulate(int in_idx_arg, const Color &in_modulate) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items[in_idx_arg].icon_modulate == in_modulate) {
		return;
	}

	items.write[in_idx_arg].icon_modulate = in_modulate;
	control->queue_redraw();
}

void PopupMenu::set_item_checked(int in_idx_arg, bool in_checked) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items[in_idx_arg].checked == in_checked) {
		return;
	}

	items.write[in_idx_arg].checked = in_checked;
	items.write[in_idx_arg].accessibility_item_dirty = true;
	items.write[in_idx_arg].indeterminate = false;

	if (global_menu.is_valid()) {
		NativeMenu::get_singleton()->set_item_checked(global_menu, in_idx_arg, in_checked);
	}

	queue_accessibility_update();
	control->queue_redraw();
	child_controls_changed();
	_menu_changed();
}

void PopupMenu::set_item_indeterminate(int in_idx_arg, bool in_indeterminate) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items[in_idx_arg].indeterminate == in_indeterminate) {
		return;
	}

	items.write[in_idx_arg].indeterminate = in_indeterminate;
	items.write[in_idx_arg].accessibility_item_dirty = true;
	items.write[in_idx_arg].checked = false;

	if (global_menu.is_valid()) {
		NativeMenu::get_singleton()->set_item_indeterminate(global_menu, in_idx_arg, in_indeterminate);
	}

	queue_accessibility_update();
	control->queue_redraw();
	child_controls_changed();
	_menu_changed();
}

void PopupMenu::set_item_id(int in_idx_arg, int in_id_arg) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items[in_idx_arg].id == in_id_arg) {
		return;
	}

	items.write[in_idx_arg].id = in_id_arg;

	// `global_menu` does not know about IDs so there is no need to update it.

	control->queue_redraw();
	child_controls_changed();
	_menu_changed();
}

void PopupMenu::set_item_accelerator(int in_idx_arg, Key in_accel) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items[in_idx_arg].accel == in_accel) {
		return;
	}

	items.write[in_idx_arg].accel = in_accel;
	items.write[in_idx_arg].dirty = true;
	items.write[in_idx_arg].accessibility_item_dirty = true;

	if (global_menu.is_valid()) {
		NativeMenu::get_singleton()->set_item_accelerator(global_menu, in_idx_arg, in_accel);
	}

	queue_accessibility_update();
	control->queue_redraw();
	child_controls_changed();
	_menu_changed();
}

void PopupMenu::set_item_metadata(int in_idx_arg, const Variant &in_meta) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items[in_idx_arg].metadata == in_meta) {
		return;
	}

	items.write[in_idx_arg].metadata = in_meta;
	child_controls_changed();
	_menu_changed();
}

void PopupMenu::set_item_disabled(int in_idx_arg, bool in_disabled) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items[in_idx_arg].disabled == in_disabled) {
		return;
	}

	items.write[in_idx_arg].disabled = in_disabled;
	items.write[in_idx_arg].accessibility_item_dirty = true;

	if (global_menu.is_valid()) {
		NativeMenu::get_singleton()->set_item_disabled(global_menu, in_idx_arg, in_disabled);
	}

	queue_accessibility_update();
	control->queue_redraw();
	child_controls_changed();
	_menu_changed();
}

void PopupMenu::set_item_submenu_entity(int in_idx_arg, PopupMenu *in_submenu) {
	RETURN_IF_NULL(in_submenu);
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (in_submenu->get_parent() != this) {
		RETURN_IF_MSG(in_submenu->get_parent() != nullptr, vformat("The submenu \"%s\" already has a different parent.", in_submenu->get_name()));
		add_child(in_submenu);
	}

	if (global_menu.is_valid()) {
		if (items[in_idx_arg].submenu_bound) {
			PopupMenu *pm = items[in_idx_arg].submenu;
			if (pm) {
				NativeMenu::get_singleton()->set_item_submenu(global_menu, in_idx_arg, RID());
				pm->unbind_global_menu();
			}
			items.write[in_idx_arg].submenu_bound = false;
		}
	}

	items.write[in_idx_arg].submenu = in_submenu;

	if (global_menu.is_valid()) {
		PopupMenu *pm = items[in_idx_arg].submenu;
		if (pm) {
			RID submenu_rid = pm->bind_global_menu();
			NativeMenu::get_singleton()->set_item_submenu(global_menu, in_idx_arg, submenu_rid);
			items.write[in_idx_arg].submenu_bound = true;
		}
	} else if (!in_submenu->is_connected("popup_hide", member_callable(this, &PopupMenu::_submenu_hidden))) {
		in_submenu->connect("popup_hide", member_callable(this, &PopupMenu::_submenu_hidden));
	}
	control->queue_redraw();
	child_controls_changed();
	_menu_changed();
}

void PopupMenu::_close_suspended_timeout() {
	if (submenu_over != -1 && is_embedded()) {
		RETURN_IF_BAD_INDEX_MSG(submenu_over, items.size(), vformat("Invalid submenu index %d in _close_suspended_timeout.", submenu_over));
		if (items[submenu_over].submenu->is_visible()) {
			items[submenu_over].submenu->_close_or_suspend();
		}
	}
	if (active_submenu_index != -1 && items[active_submenu_index].submenu->is_visible()) {
		// Closes the submenu if the mouse is moved off the parent item toward the submenu,
		// but comes to a stop before reaching the submenu and the timeout is reached.
		items[active_submenu_index].submenu->_close_pressed();
	}
}

void PopupMenu::_submenu_hidden() {
	// Ensure the submenu_timer is not running to avoid any race conditions between opening and closing submenus.
	if (!submenu_timer->is_stopped()) {
		PRINT_WARNING_VERBOSE("The submenu_timer should never be running when the _submenu_hidden signal is emitted.");
		return;
	}
	if (active_submenu_index == -1) {
		PRINT_WARNING_VERBOSE("The active_submenu_index should never be -1 when _submenu_hidden is entered.");
		return;
	}
	active_submenu_index = -1;
	submenu_over = -1;
	submenu_mouse_exited_ticks_msec = -1;
	mouse_movement_was_tested = false;
	close_was_suspended = false;
	queue_accessibility_update();
	control->queue_redraw();
	if (!activated_by_keyboard) {
		Point2 mouse_pos = is_embedded() ? get_mouse_position() * get_content_scale_factor() : Point2(DisplaySystem::get_singleton()->mouse_get_position() - get_position());
		_mouse_over_update(mouse_pos);
	}
}

void PopupMenu::toggle_item_checked(int in_idx_arg) {
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());
	items.write[in_idx_arg].checked = !items[in_idx_arg].checked;
	items.write[in_idx_arg].accessibility_item_dirty = true;

	if (global_menu.is_valid()) {
		NativeMenu::get_singleton()->set_item_checked(global_menu, in_idx_arg, items[in_idx_arg].checked);
	}

	queue_accessibility_update();
	control->queue_redraw();
	child_controls_changed();
	_menu_changed();
}

String PopupMenu::get_item_text(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), "");
	return items[in_idx_arg].text;
}

String PopupMenu::get_item_xl_text(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), "");
	return items[in_idx_arg].xl_text;
}

Control::TextDirection PopupMenu::get_item_text_direction(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), Control::TEXT_DIRECTION_INHERITED);
	return items[in_idx_arg].text_direction;
}

String PopupMenu::get_item_language(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), "");
	return items[in_idx_arg].language;
}

Entity::AutoTranslateMode PopupMenu::get_item_auto_translate_mode(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), AUTO_TRANSLATE_MODE_INHERIT);
	return items[in_idx_arg].auto_translate_mode;
}

int PopupMenu::get_item_idx_from_text(const String &text) const {
	for (int idx = 0; idx < items.size(); idx++) {
		if (items[idx].text == text) {
			return idx;
		}
	}

	return -1;
}

Ref<Texture2D> PopupMenu::get_item_icon(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), Ref<Texture2D>());
	return items[in_idx_arg].icon;
}

int PopupMenu::get_item_icon_max_width(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), 0);
	return items[in_idx_arg].icon_max_width;
}

Color PopupMenu::get_item_icon_modulate(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), Color());
	return items[in_idx_arg].icon_modulate;
}

Key PopupMenu::get_item_accelerator(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), Key::NONE);
	return items[in_idx_arg].accel;
}

Variant PopupMenu::get_item_metadata(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), Variant());
	return items[in_idx_arg].metadata;
}

bool PopupMenu::is_item_disabled(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), false);
	return items[in_idx_arg].disabled;
}

bool PopupMenu::is_item_checked(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), false);
	return items[in_idx_arg].checked;
}

bool PopupMenu::is_item_indeterminate(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), false);
	return items[in_idx_arg].indeterminate;
}

int PopupMenu::get_item_id(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), 0);
	return items[in_idx_arg].id;
}

int PopupMenu::get_item_index(int in_id_arg) const {
	for (int i = 0; i < items.size(); i++) {
		if (items[i].id == in_id_arg) {
			return i;
		}
	}

	return -1;
}

PopupMenu *PopupMenu::get_item_submenu_entity(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), nullptr);
	return items[in_idx_arg].submenu;
}

String PopupMenu::get_item_tooltip(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), "");
	return items[in_idx_arg].tooltip;
}

Ref<Shortcut> PopupMenu::get_item_shortcut(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), Ref<Shortcut>());
	return items[in_idx_arg].shortcut;
}

int PopupMenu::get_item_indent(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), 0);
	return items[in_idx_arg].indent;
}

int PopupMenu::get_item_max_states(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), -1);
	return items[in_idx_arg].max_states;
}

int PopupMenu::get_item_state(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), -1);
	return items[in_idx_arg].state;
}

void PopupMenu::set_item_as_separator(int in_idx_arg, bool in_separator) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items[in_idx_arg].separator == in_separator) {
		return;
	}

	items.write[in_idx_arg].separator = in_separator;
	items.write[in_idx_arg].accessibility_item_dirty = true;

	queue_accessibility_update();
	control->queue_redraw();
}

bool PopupMenu::is_item_separator(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), false);
	return items[in_idx_arg].separator;
}

void PopupMenu::set_item_as_checkable(int in_idx_arg, bool in_checkable) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	int type = (int)(in_checkable ? Item::CHECKABLE_TYPE_CHECK_BOX : Item::CHECKABLE_TYPE_NONE);
	if (type == items[in_idx_arg].checkable_type) {
		return;
	}

	items.write[in_idx_arg].checkable_type = in_checkable ? Item::CHECKABLE_TYPE_CHECK_BOX : Item::CHECKABLE_TYPE_NONE;
	items.write[in_idx_arg].accessibility_item_dirty = true;

	if (global_menu.is_valid()) {
		NativeMenu::get_singleton()->set_item_checkable(global_menu, in_idx_arg, in_checkable);
	}

	queue_accessibility_update();
	control->queue_redraw();
	_menu_changed();
}

void PopupMenu::set_item_as_radio_checkable(int in_idx_arg, bool in_radio_checkable) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	int type = (int)(in_radio_checkable ? Item::CHECKABLE_TYPE_RADIO_BUTTON : Item::CHECKABLE_TYPE_NONE);
	if (type == items[in_idx_arg].checkable_type) {
		return;
	}

	items.write[in_idx_arg].checkable_type = in_radio_checkable ? Item::CHECKABLE_TYPE_RADIO_BUTTON : Item::CHECKABLE_TYPE_NONE;
	items.write[in_idx_arg].accessibility_item_dirty = true;

	if (global_menu.is_valid()) {
		NativeMenu::get_singleton()->set_item_radio_checkable(global_menu, in_idx_arg, in_radio_checkable);
	}

	queue_accessibility_update();
	control->queue_redraw();
	_menu_changed();
}

void PopupMenu::set_item_tooltip(int in_idx_arg, const String &in_tooltip) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items[in_idx_arg].tooltip == in_tooltip) {
		return;
	}

	items.write[in_idx_arg].tooltip = in_tooltip;
	items.write[in_idx_arg].accessibility_item_dirty = true;

	if (global_menu.is_valid()) {
		NativeMenu::get_singleton()->set_item_tooltip(global_menu, in_idx_arg, in_tooltip);
	}

	queue_accessibility_update();
	control->queue_redraw();
	_menu_changed();
}

void PopupMenu::set_item_shortcut(int in_idx_arg, const Ref<Shortcut> &in_shortcut, bool in_global) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items[in_idx_arg].shortcut == in_shortcut && items[in_idx_arg].shortcut_is_global == in_global && items[in_idx_arg].shortcut.is_valid() == in_shortcut.is_valid()) {
		return;
	}

	if (items[in_idx_arg].shortcut.is_valid()) {
		_unref_shortcut(items[in_idx_arg].shortcut);
	}
	items.write[in_idx_arg].shortcut = in_shortcut;
	items.write[in_idx_arg].shortcut_is_global = in_global;
	items.write[in_idx_arg].dirty = true;

	if (items[in_idx_arg].shortcut.is_valid()) {
		_ref_shortcut(items[in_idx_arg].shortcut);
	}

	if (global_menu.is_valid()) {
		NativeMenu *nmenu = NativeMenu::get_singleton();
		nmenu->set_item_accelerator(global_menu, in_idx_arg, Key::NONE);
		if (!items[in_idx_arg].shortcut_is_disabled && items[in_idx_arg].shortcut.is_valid() && items[in_idx_arg].shortcut->has_valid_event()) {
			Array events = items[in_idx_arg].shortcut->get_events();
			for (int j = 0; j < events.size(); j++) {
				Ref<InputEventKey> ie = events[j];
				if (ie.is_valid() && _set_item_accelerator(in_idx_arg, ie)) {
					break;
				}
			}
			if (in_global) {
				nmenu->set_item_key_callback(global_menu, in_idx_arg, member_callable(this, &PopupMenu::activate_item));
			} else {
				nmenu->set_item_key_callback(global_menu, in_idx_arg, Callable());
			}
		}
	}

	control->queue_redraw();
	_menu_changed();
}

void PopupMenu::set_item_indent(int in_idx_arg, int in_indent_arg) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items.write[in_idx_arg].indent == in_indent_arg) {
		return;
	}
	items.write[in_idx_arg].indent = in_indent_arg;

	if (global_menu.is_valid()) {
		NativeMenu::get_singleton()->set_item_indentation_level(global_menu, in_idx_arg, in_indent_arg);
	}

	control->queue_redraw();
	child_controls_changed();
	_menu_changed();
}

void PopupMenu::set_item_max_states(int in_idx_arg, int in_max_states) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items[in_idx_arg].max_states == in_max_states) {
		return;
	}

	items.write[in_idx_arg].max_states = in_max_states;

	if (global_menu.is_valid()) {
		NativeMenu::get_singleton()->set_item_max_states(global_menu, in_idx_arg, in_max_states);
	}

	control->queue_redraw();
	_menu_changed();
}

void PopupMenu::set_item_multistate(int in_idx_arg, int in_state_arg) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items[in_idx_arg].state == in_state_arg) {
		return;
	}

	items.write[in_idx_arg].state = in_state_arg;
	items.write[in_idx_arg].accessibility_item_dirty = true;

	if (global_menu.is_valid()) {
		NativeMenu::get_singleton()->set_item_state(global_menu, in_idx_arg, in_state_arg);
	}

	queue_accessibility_update();
	control->queue_redraw();
	_menu_changed();
}

void PopupMenu::set_item_shortcut_disabled(int in_idx_arg, bool in_disabled) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items[in_idx_arg].shortcut_is_disabled == in_disabled) {
		return;
	}

	items.write[in_idx_arg].shortcut_is_disabled = in_disabled;

	if (global_menu.is_valid()) {
		NativeMenu *nmenu = NativeMenu::get_singleton();
		nmenu->set_item_accelerator(global_menu, in_idx_arg, Key::NONE);
		if (!items[in_idx_arg].shortcut_is_disabled && items[in_idx_arg].shortcut.is_valid() && items[in_idx_arg].shortcut->has_valid_event()) {
			Array events = items[in_idx_arg].shortcut->get_events();
			for (int j = 0; j < events.size(); j++) {
				Ref<InputEventKey> ie = events[j];
				if (ie.is_valid() && _set_item_accelerator(in_idx_arg, ie)) {
					break;
				}
			}
		}
	}

	control->queue_redraw();
	_menu_changed();
}

void PopupMenu::set_item_index(int in_idx_arg, int in_target_idx) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (in_target_idx < 0) {
		in_target_idx += get_item_count();
	}
	RETURN_IF_BAD_INDEX(in_target_idx, items.size());

	if (in_idx_arg == in_target_idx) {
		return;
	}

	Item item = items[in_idx_arg];
	items.remove_at(in_idx_arg);
	items.insert(in_target_idx, item);

	if (global_menu.is_valid()) {
		NativeMenu *nmenu = NativeMenu::get_singleton();
		nmenu->set_item_index(global_menu, in_idx_arg, in_target_idx);
		// Update tags of all affected items to their new index.
		for (int i = MIN(in_idx_arg, in_target_idx); i <= MAX(in_idx_arg, in_target_idx); i++) {
			nmenu->set_item_tag(global_menu, i, i);
		}
	}

	queue_accessibility_update();
	control->queue_redraw();
	_menu_changed();
}

void PopupMenu::toggle_item_multistate(int in_idx_arg) {
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());
	if (0 >= items[in_idx_arg].max_states) {
		return;
	}

	++items.write[in_idx_arg].state;
	if (items.write[in_idx_arg].max_states <= items[in_idx_arg].state) {
		items.write[in_idx_arg].state = 0;
	}
	items.write[in_idx_arg].accessibility_item_dirty = true;

	if (global_menu.is_valid()) {
		NativeMenu::get_singleton()->set_item_state(global_menu, in_idx_arg, items[in_idx_arg].state);
	}

	queue_accessibility_update();
	control->queue_redraw();
	_menu_changed();
}

bool PopupMenu::is_item_checkable(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), false);
	return items[in_idx_arg].checkable_type;
}

bool PopupMenu::is_item_radio_checkable(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), false);
	return items[in_idx_arg].checkable_type == Item::CHECKABLE_TYPE_RADIO_BUTTON;
}

bool PopupMenu::is_item_shortcut_global(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), false);
	return items[in_idx_arg].shortcut_is_global;
}

bool PopupMenu::is_item_shortcut_disabled(int in_idx_arg) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), false);
	return items[in_idx_arg].shortcut_is_disabled;
}

void PopupMenu::set_focused_item(int in_idx_arg) {
	if (in_idx_arg != -1) {
		RETURN_IF_BAD_INDEX(in_idx_arg, items.size());
	}

	if (mouse_over == in_idx_arg) {
		return;
	}

	prev_mouse_over = mouse_over;
	mouse_over = in_idx_arg;
	if (mouse_over != -1) {
		scroll_to_item(mouse_over);
	}
	queue_accessibility_update();
	control->queue_redraw();
}

int PopupMenu::get_focused_item() const {
	return mouse_over;
}

void PopupMenu::set_item_count(int in_count) {
	RETURN_IF(in_count < 0);
	int prev_size = items.size();

	if (prev_size == in_count) {
		return;
	}

	NativeMenu *nmenu = NativeMenu::get_singleton();
	bool is_global = global_menu.is_valid();

	if (is_global && prev_size > in_count) {
		for (int i = prev_size - 1; i >= in_count; i--) {
			nmenu->remove_item(global_menu, i);
			if (items[i].accessibility_item_element.is_valid()) {
				AccessibilitySystem::get_singleton()->free_element(items.write[i].accessibility_item_element);
				items.write[i].accessibility_item_element = RID();
			}
		}
	}

	items.resize(in_count);

	if (prev_size < in_count) {
		for (int i = prev_size; i < in_count; i++) {
			items.write[i].id = i;
			if (is_global) {
				nmenu->add_item(global_menu, String(), member_callable(this, &PopupMenu::activate_item), Callable(), i);
			}
		}
	}

	control->queue_redraw();
	child_controls_changed();
	notify_property_list_changed();
	_menu_changed();
}

int PopupMenu::get_item_count() const {
	return items.size();
}

void PopupMenu::scroll_to_item(int in_idx_arg) {
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	// Calculate the position of the item relative to the visible area.
	int item_y = items[in_idx_arg]._ofs_cache;
	int visible_height = scroll_container->get_size().height;
	int relative_y = item_y - scroll_container->get_v_scroll();

	// If item is not fully visible, adjust scroll.
	if (relative_y < 0) {
		scroll_container->set_v_scroll(item_y);
	} else if (relative_y + items[in_idx_arg]._height_cache > visible_height) {
		scroll_container->set_v_scroll(item_y + items[in_idx_arg]._height_cache - visible_height);
	}
}

void PopupMenu::set_prefer_native_menu(bool in_enabled) {
	if (prefer_native != in_enabled) {
		prefer_native = in_enabled;
		if (prefer_native) {
			bind_global_menu();
		} else {
			unbind_global_menu();
		}
	}
}

bool PopupMenu::is_prefer_native_menu() const {
	return prefer_native;
}

bool PopupMenu::is_native_menu() const {
#ifdef TOOLS_ENABLED
	if (is_part_of_edited_scene()) {
		return false;
	}
#endif

	return global_menu.is_valid();
}

// The key and modifiers of an event, in the form accelerators are stored.
static Key get_accelerator_code(const Ref<InputEventKey> &in_key) {
	Key code = in_key->get_keycode();
	if (code == Key::NONE) {
		code = (Key)in_key->get_unicode();
	}
	if (in_key->is_ctrl_pressed()) {
		code |= KeyModifierMask::CTRL;
	}
	if (in_key->is_alt_pressed()) {
		code |= KeyModifierMask::ALT;
	}
	if (in_key->is_meta_pressed()) {
		code |= KeyModifierMask::META;
	}
	if (in_key->is_shift_pressed()) {
		code |= KeyModifierMask::SHIFT;
	}
	return code;
}

bool PopupMenu::_is_triggered_by(int in_index, const Ref<InputEvent> &in_event, bool in_for_global_only) const {
	const Item &item = items[in_index];
	return item.shortcut.is_valid() && item.shortcut->matches_event(in_event) && (item.shortcut_is_global || !in_for_global_only);
}

bool PopupMenu::activate_item_by_event(const Ref<InputEvent> &in_event, bool in_for_global_only) {
	RETURN_VALUE_IF(in_event.is_null(), false);
	const Ref<InputEventKey> key = in_event;
	const Key code = key.is_valid() ? get_accelerator_code(key) : Key::NONE;

	for (int i = 0; i < items.size(); i++) {
		if (is_item_disabled(i) || items[i].shortcut_is_disabled || (!items[i].allow_echo && in_event->is_echo())) {
			continue;
		}
		if (_is_triggered_by(i, in_event, in_for_global_only) || (code != Key::NONE && items[i].accel == code)) {
			activate_item(i);
			return true;
		}
		if (items[i].submenu && items[i].submenu->activate_item_by_event(in_event, in_for_global_only)) {
			return true;
		}
	}
	return false;
}

void PopupMenu::_about_to_popup() {
	ERR_MAIN_THREAD_GUARD;
	emit_signal(CACHED_NAME("about_to_popup"));
}

void PopupMenu::_about_to_close() {
	ERR_MAIN_THREAD_GUARD;
	emit_signal(CACHED_NAME("popup_hide"));
}

PopupMenu::PickKind PopupMenu::_get_pick_kind(int in_index) const {
	if (items[in_index].checkable_type) {
		return PickKind::CHECKABLE;
	}
	return items[in_index].max_states > 0 ? PickKind::MULTISTATE : PickKind::PLAIN;
}

bool PopupMenu::_closes_on_pick(PickKind in_kind) const {
	switch (in_kind) {
		case PickKind::CHECKABLE:
			return hide_on_checkable_item_selection;
		case PickKind::MULTISTATE:
			return hide_on_multistate_item_selection;
		case PickKind::PLAIN:
			return hide_on_item_selection;
	}
	return true;
}

void PopupMenu::activate_item(int in_idx_arg) {
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());
	RETURN_IF(items[in_idx_arg].separator);
	const int id = items[in_idx_arg].id >= 0 ? items[in_idx_arg].id : in_idx_arg;
	const PickKind kind = _get_pick_kind(in_idx_arg);

	// Close the chain of parent menus, up to the first one that stays open after this kind of pick.
	for (PopupMenu *parent_menu = Object::cast_to<PopupMenu>(get_parent()); parent_menu; parent_menu = Object::cast_to<PopupMenu>(parent_menu->get_parent())) {
		if (!_closes_on_pick(kind) || !parent_menu->_closes_on_pick(kind)) {
			break;
		}
		parent_menu->hide();
	}
	if (_closes_on_pick(kind)) {
		hide();
	}

	emit_signal(SCENE_NAME(id_pressed), id);
	emit_signal(CACHED_NAME("index_pressed"), in_idx_arg);
}

// Gives back what an item holds outside the menu.
void PopupMenu::_release_item(Item &out_item) {
	if (out_item.accessibility_item_element.is_valid()) {
		AccessibilitySystem::get_singleton()->free_element(out_item.accessibility_item_element);
		out_item.accessibility_item_element = RID();
	}
	if (out_item.shortcut.is_valid()) {
		_unref_shortcut(out_item.shortcut);
	}
}

void PopupMenu::remove_item(int in_idx_arg) {
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());
	_release_item(items.write[in_idx_arg]);
	items.remove_at(in_idx_arg);

	if (global_menu.is_valid()) {
		NativeMenu::get_singleton()->remove_item(global_menu, in_idx_arg);
	}

	control->queue_redraw();
	child_controls_changed();
	_menu_changed();
}

void PopupMenu::add_separator(const String &in_text, int in_id_arg) {
	Item sep;
	sep.separator = true;
	sep.id = in_id_arg;
	sep.accessibility_item_dirty = true;
	if (!in_text.is_empty()) {
		sep.text = in_text;
		sep.xl_text = atr(in_text);
	}
	items.push_back(sep);

	if (global_menu.is_valid()) {
		NativeMenu::get_singleton()->add_separator(global_menu);
	}

	control->queue_redraw();
	_menu_changed();
}

void PopupMenu::_clear_native_items() {
	NativeMenu *native = NativeMenu::get_singleton();
	for (int i = items.size() - 1; i >= 0; i--) {
		Item &item = items.write[i];
		if (item.submenu) {
			item.submenu->unbind_global_menu();
			item.submenu_bound = false;
		}
		native->remove_item(global_menu, i);
	}
}

void PopupMenu::clear(bool in_free_submenus) {
	for (Item &item : items) {
		_release_item(item);
		if (in_free_submenus && item.submenu) {
			remove_child(item.submenu);
			item.submenu->queue_destroy();
		}
	}
	if (global_menu.is_valid()) {
		_clear_native_items();
	}
	items.clear();

	prev_mouse_over = -1;
	mouse_over = -1;
	queue_accessibility_update();
	control->queue_redraw();
	child_controls_changed();
	notify_property_list_changed();
	_menu_changed();
}

void PopupMenu::_ref_shortcut(Ref<Shortcut> in_sc) {
	if (!shortcut_refcount.has(in_sc)) {
		shortcut_refcount[in_sc] = 1;
		in_sc->connect_changed(member_callable(this, &PopupMenu::_shortcut_changed));
	} else {
		shortcut_refcount[in_sc] += 1;
	}
}

void PopupMenu::_unref_shortcut(Ref<Shortcut> in_sc) {
	RETURN_IF(!shortcut_refcount.has(in_sc));
	shortcut_refcount[in_sc]--;
	if (shortcut_refcount[in_sc] == 0) {
		in_sc->disconnect_changed(member_callable(this, &PopupMenu::_shortcut_changed));
		shortcut_refcount.erase(in_sc);
	}
}

void PopupMenu::_shortcut_changed() {
	for (int i = 0; i < items.size(); i++) {
		Item &item = items.write[i];
		item.dirty = true;
		if (global_menu.is_null() || item.separator) {
			continue;
		}
		NativeMenu *native = NativeMenu::get_singleton();
		native->set_item_accelerator(global_menu, i, Key::NONE);
		_set_native_accelerator(i, item);
		if (_has_usable_shortcut(item)) {
			native->set_item_key_callback(global_menu, i, item.shortcut_is_global ? member_callable(this, &PopupMenu::activate_item) : Callable());
		}
	}
	control->queue_redraw();
}

// Hide on item selection determines whether or not the popup will close after item selection
void PopupMenu::set_hide_on_item_selection(bool in_enabled) {
	hide_on_item_selection = in_enabled;
}

bool PopupMenu::is_hide_on_item_selection() const {
	return hide_on_item_selection;
}

void PopupMenu::set_hide_on_checkable_item_selection(bool in_enabled) {
	hide_on_checkable_item_selection = in_enabled;
}

bool PopupMenu::is_hide_on_checkable_item_selection() const {
	return hide_on_checkable_item_selection;
}

void PopupMenu::set_hide_on_multistate_item_selection(bool in_enabled) {
	hide_on_multistate_item_selection = in_enabled;
}

bool PopupMenu::is_hide_on_multistate_item_selection() const {
	return hide_on_multistate_item_selection;
}

void PopupMenu::set_submenu_popup_delay(float in_time) {
	if (in_time <= 0) {
		in_time = 0.01;
	}
	submenu_timer_popup_delay = in_time;
	submenu_timer->set_wait_time(in_time);
}

float PopupMenu::get_submenu_popup_delay() const {
	return submenu_timer->get_wait_time();
}

void PopupMenu::set_allow_search(bool in_allow) {
	allow_search = in_allow;
}

bool PopupMenu::get_allow_search() const {
	return allow_search;
}

void PopupMenu::set_search_bar_enabled(bool in_enabled) {
	search_bar_enabled = in_enabled;
	_update_search_bar_visibility();
}

bool PopupMenu::is_search_bar_enabled() const {
	return search_bar_enabled;
}

void PopupMenu::set_search_bar_min_item_count(int in_count) {
	RETURN_IF(in_count < 0);
	search_bar_min_item_count = in_count;
	_update_search_bar_visibility();
}

int PopupMenu::get_search_bar_min_item_count() const {
	return search_bar_min_item_count;
}

void PopupMenu::set_search_bar_fuzzy_search_enabled(bool in_enabled) {
	search_bar_fuzzy_search_enabled = in_enabled;
}

bool PopupMenu::is_search_bar_fuzzy_search_enabled() const {
	return search_bar_fuzzy_search_enabled;
}

void PopupMenu::set_search_bar_fuzzy_search_max_misses(int in_max_misses) {
	RETURN_IF(in_max_misses < 0);
	search_bar_fuzzy_search_max_misses = in_max_misses;
}

int PopupMenu::get_search_bar_fuzzy_search_max_misses() const {
	return search_bar_fuzzy_search_max_misses;
}

#ifdef TOOLS_ENABLED
PackedStringArray PopupMenu::get_configuration_warnings() const {
	PackedStringArray warnings = Popup::get_configuration_warnings();

	if (!DisplaySystem::get_singleton()->is_window_transparency_available() && !GET_PROJECT_SETTING_CACHED(bool, "display/window/subwindows/embed_subwindows")) {
		Ref<StyleBoxFlat> sb = theme_cache.panel_style;
		if (sb.is_valid() && (sb->get_shadow_size() > 0 || sb->get_corner_radius(CORNER_TOP_LEFT) > 0 || sb->get_corner_radius(CORNER_TOP_RIGHT) > 0 || sb->get_corner_radius(CORNER_BOTTOM_LEFT) > 0 || sb->get_corner_radius(CORNER_BOTTOM_RIGHT) > 0)) {
			warnings.push_back(RTR("The current theme style has shadows and/or rounded corners for popups, but those won't display correctly if \"display/window/per_pixel_transparency/allowed\" isn't enabled in the Project Settings, nor if it isn't supported."));
		}
	}

	return warnings;
}
#endif

void PopupMenu::add_autohide_area(const Rect2 &in_area) {
	autohide_areas.push_back(in_area);
}

void PopupMenu::clear_autohide_areas() {
	autohide_areas.clear();
}

bool PopupMenu::_set(const StringName &in_name_arg, const Variant &in_value) {
	if (property_helper.property_set_value(in_name_arg, in_value)) {
		return true;
	}

	return false;
}

void PopupMenu::register_members() {
	ClassRegistry::bind_method(D_METHOD("activate_item_by_event", "event", "for_global_only"), &PopupMenu::activate_item_by_event, DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("set_prefer_native_menu", "enabled"), &PopupMenu::set_prefer_native_menu);
	ClassRegistry::bind_method(D_METHOD("is_prefer_native_menu"), &PopupMenu::is_prefer_native_menu);
	ClassRegistry::bind_method(D_METHOD("is_native_menu"), &PopupMenu::is_native_menu);

	ClassRegistry::bind_method(D_METHOD("add_item", "label", "id", "accel"), &PopupMenu::add_item, DEFVAL(-1), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("add_icon_item", "texture", "label", "id", "accel"), &PopupMenu::add_icon_item, DEFVAL(-1), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("add_check_item", "label", "id", "accel"), &PopupMenu::add_check_item, DEFVAL(-1), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("add_icon_check_item", "texture", "label", "id", "accel"), &PopupMenu::add_icon_check_item, DEFVAL(-1), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("add_radio_check_item", "label", "id", "accel"), &PopupMenu::add_radio_check_item, DEFVAL(-1), DEFVAL(0));
	ClassRegistry::bind_method(D_METHOD("add_icon_radio_check_item", "texture", "label", "id", "accel"), &PopupMenu::add_icon_radio_check_item, DEFVAL(-1), DEFVAL(0));

	ClassRegistry::bind_method(D_METHOD("add_multistate_item", "label", "max_states", "default_state", "id", "accel"), &PopupMenu::add_multistate_item, DEFVAL(0), DEFVAL(-1), DEFVAL(0));

	ClassRegistry::bind_method(D_METHOD("add_shortcut", "shortcut", "id", "global", "allow_echo"), &PopupMenu::add_shortcut, DEFVAL(-1), DEFVAL(false), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("add_icon_shortcut", "texture", "shortcut", "id", "global", "allow_echo"), &PopupMenu::add_icon_shortcut, DEFVAL(-1), DEFVAL(false), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("add_check_shortcut", "shortcut", "id", "global"), &PopupMenu::add_check_shortcut, DEFVAL(-1), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("add_icon_check_shortcut", "texture", "shortcut", "id", "global"), &PopupMenu::add_icon_check_shortcut, DEFVAL(-1), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("add_radio_check_shortcut", "shortcut", "id", "global"), &PopupMenu::add_radio_check_shortcut, DEFVAL(-1), DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("add_icon_radio_check_shortcut", "texture", "shortcut", "id", "global"), &PopupMenu::add_icon_radio_check_shortcut, DEFVAL(-1), DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("add_submenu_entity_item", "label", "submenu", "id"), &PopupMenu::add_submenu_entity_item, DEFVAL(-1));

	ClassRegistry::bind_method(D_METHOD("set_item_text", "index", "text"), &PopupMenu::set_item_text);
	ClassRegistry::bind_method(D_METHOD("set_item_text_direction", "index", "direction"), &PopupMenu::set_item_text_direction);
	ClassRegistry::bind_method(D_METHOD("set_item_language", "index", "language"), &PopupMenu::set_item_language);
	ClassRegistry::bind_method(D_METHOD("set_item_auto_translate_mode", "index", "mode"), &PopupMenu::set_item_auto_translate_mode);
	ClassRegistry::bind_method(D_METHOD("set_item_icon", "index", "icon"), &PopupMenu::set_item_icon);
	ClassRegistry::bind_method(D_METHOD("set_item_icon_max_width", "index", "width"), &PopupMenu::set_item_icon_max_width);
	ClassRegistry::bind_method(D_METHOD("set_item_icon_modulate", "index", "modulate"), &PopupMenu::set_item_icon_modulate);
	ClassRegistry::bind_method(D_METHOD("set_item_checked", "index", "checked"), &PopupMenu::set_item_checked);
	ClassRegistry::bind_method(D_METHOD("set_item_indeterminate", "index", "indeterminate"), &PopupMenu::set_item_indeterminate);
	ClassRegistry::bind_method(D_METHOD("set_item_id", "index", "id"), &PopupMenu::set_item_id);
	ClassRegistry::bind_method(D_METHOD("set_item_accelerator", "index", "accel"), &PopupMenu::set_item_accelerator);
	ClassRegistry::bind_method(D_METHOD("set_item_metadata", "index", "metadata"), &PopupMenu::set_item_metadata);
	ClassRegistry::bind_method(D_METHOD("set_item_disabled", "index", "disabled"), &PopupMenu::set_item_disabled);
	ClassRegistry::bind_method(D_METHOD("set_item_submenu_entity", "index", "submenu"), &PopupMenu::set_item_submenu_entity);
	ClassRegistry::bind_method(D_METHOD("set_item_as_separator", "index", "enable"), &PopupMenu::set_item_as_separator);
	ClassRegistry::bind_method(D_METHOD("set_item_as_checkable", "index", "enable"), &PopupMenu::set_item_as_checkable);
	ClassRegistry::bind_method(D_METHOD("set_item_as_radio_checkable", "index", "enable"), &PopupMenu::set_item_as_radio_checkable);
	ClassRegistry::bind_method(D_METHOD("set_item_tooltip", "index", "tooltip"), &PopupMenu::set_item_tooltip);
	ClassRegistry::bind_method(D_METHOD("set_item_shortcut", "index", "shortcut", "global"), &PopupMenu::set_item_shortcut, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("set_item_indent", "index", "indent"), &PopupMenu::set_item_indent);
	ClassRegistry::bind_method(D_METHOD("set_item_multistate", "index", "state"), &PopupMenu::set_item_multistate);
	ClassRegistry::bind_method(D_METHOD("set_item_multistate_max", "index", "max_states"), &PopupMenu::set_item_max_states);
	ClassRegistry::bind_method(D_METHOD("set_item_shortcut_disabled", "index", "disabled"), &PopupMenu::set_item_shortcut_disabled);
	ClassRegistry::bind_method(D_METHOD("set_item_index", "index", "target_index"), &PopupMenu::set_item_index);

	ClassRegistry::bind_method(D_METHOD("toggle_item_checked", "index"), &PopupMenu::toggle_item_checked);
	ClassRegistry::bind_method(D_METHOD("toggle_item_multistate", "index"), &PopupMenu::toggle_item_multistate);

	ClassRegistry::bind_method(D_METHOD("get_item_text", "index"), &PopupMenu::get_item_text);
	ClassRegistry::bind_method(D_METHOD("get_item_text_direction", "index"), &PopupMenu::get_item_text_direction);
	ClassRegistry::bind_method(D_METHOD("get_item_language", "index"), &PopupMenu::get_item_language);
	ClassRegistry::bind_method(D_METHOD("get_item_auto_translate_mode", "index"), &PopupMenu::get_item_auto_translate_mode);
	ClassRegistry::bind_method(D_METHOD("get_item_icon", "index"), &PopupMenu::get_item_icon);
	ClassRegistry::bind_method(D_METHOD("get_item_icon_max_width", "index"), &PopupMenu::get_item_icon_max_width);
	ClassRegistry::bind_method(D_METHOD("get_item_icon_modulate", "index"), &PopupMenu::get_item_icon_modulate);
	ClassRegistry::bind_method(D_METHOD("is_item_checked", "index"), &PopupMenu::is_item_checked);
	ClassRegistry::bind_method(D_METHOD("is_item_indeterminate", "index"), &PopupMenu::is_item_indeterminate);
	ClassRegistry::bind_method(D_METHOD("get_item_id", "index"), &PopupMenu::get_item_id);
	ClassRegistry::bind_method(D_METHOD("get_item_index", "id"), &PopupMenu::get_item_index);
	ClassRegistry::bind_method(D_METHOD("get_item_accelerator", "index"), &PopupMenu::get_item_accelerator);
	ClassRegistry::bind_method(D_METHOD("get_item_metadata", "index"), &PopupMenu::get_item_metadata);
	ClassRegistry::bind_method(D_METHOD("is_item_disabled", "index"), &PopupMenu::is_item_disabled);
	ClassRegistry::bind_method(D_METHOD("get_item_submenu_entity", "index"), &PopupMenu::get_item_submenu_entity);
	ClassRegistry::bind_method(D_METHOD("is_item_separator", "index"), &PopupMenu::is_item_separator);
	ClassRegistry::bind_method(D_METHOD("is_item_checkable", "index"), &PopupMenu::is_item_checkable);
	ClassRegistry::bind_method(D_METHOD("is_item_radio_checkable", "index"), &PopupMenu::is_item_radio_checkable);
	ClassRegistry::bind_method(D_METHOD("is_item_shortcut_disabled", "index"), &PopupMenu::is_item_shortcut_disabled);
	ClassRegistry::bind_method(D_METHOD("get_item_tooltip", "index"), &PopupMenu::get_item_tooltip);
	ClassRegistry::bind_method(D_METHOD("get_item_shortcut", "index"), &PopupMenu::get_item_shortcut);
	ClassRegistry::bind_method(D_METHOD("get_item_indent", "index"), &PopupMenu::get_item_indent);

	ClassRegistry::bind_method(D_METHOD("get_item_multistate_max", "index"), &PopupMenu::get_item_max_states);
	ClassRegistry::bind_method(D_METHOD("get_item_multistate", "index"), &PopupMenu::get_item_state);

	ClassRegistry::bind_method(D_METHOD("set_focused_item", "index"), &PopupMenu::set_focused_item);
	ClassRegistry::bind_method(D_METHOD("get_focused_item"), &PopupMenu::get_focused_item);
	ClassRegistry::bind_method(D_METHOD("set_item_count", "count"), &PopupMenu::set_item_count);
	ClassRegistry::bind_method(D_METHOD("get_item_count"), &PopupMenu::get_item_count);

	ClassRegistry::bind_method(D_METHOD("scroll_to_item", "index"), &PopupMenu::scroll_to_item);

	ClassRegistry::bind_method(D_METHOD("remove_item", "index"), &PopupMenu::remove_item);

	ClassRegistry::bind_method(D_METHOD("add_separator", "label", "id"), &PopupMenu::add_separator, DEFVAL(String()), DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("clear", "free_submenus"), &PopupMenu::clear, DEFVAL(false));

	ClassRegistry::bind_method(D_METHOD("set_hide_on_item_selection", "enable"), &PopupMenu::set_hide_on_item_selection);
	ClassRegistry::bind_method(D_METHOD("is_hide_on_item_selection"), &PopupMenu::is_hide_on_item_selection);

	ClassRegistry::bind_method(D_METHOD("set_hide_on_checkable_item_selection", "enable"), &PopupMenu::set_hide_on_checkable_item_selection);
	ClassRegistry::bind_method(D_METHOD("is_hide_on_checkable_item_selection"), &PopupMenu::is_hide_on_checkable_item_selection);

	ClassRegistry::bind_method(D_METHOD("set_hide_on_state_item_selection", "enable"), &PopupMenu::set_hide_on_multistate_item_selection);
	ClassRegistry::bind_method(D_METHOD("is_hide_on_state_item_selection"), &PopupMenu::is_hide_on_multistate_item_selection);

	ClassRegistry::bind_method(D_METHOD("set_submenu_popup_delay", "seconds"), &PopupMenu::set_submenu_popup_delay);
	ClassRegistry::bind_method(D_METHOD("get_submenu_popup_delay"), &PopupMenu::get_submenu_popup_delay);

	ClassRegistry::bind_method(D_METHOD("set_allow_search", "allow"), &PopupMenu::set_allow_search);
	ClassRegistry::bind_method(D_METHOD("get_allow_search"), &PopupMenu::get_allow_search);

	ClassRegistry::bind_method(D_METHOD("is_system_menu"), &PopupMenu::is_system_menu);
	ClassRegistry::bind_method(D_METHOD("set_system_menu", "system_menu_id"), &PopupMenu::set_system_menu);
	ClassRegistry::bind_method(D_METHOD("get_system_menu"), &PopupMenu::get_system_menu);

	ClassRegistry::bind_method(D_METHOD("set_search_bar_enabled", "enabled"), &PopupMenu::set_search_bar_enabled);
	ClassRegistry::bind_method(D_METHOD("is_search_bar_enabled"), &PopupMenu::is_search_bar_enabled);
	ClassRegistry::bind_method(D_METHOD("set_search_bar_min_item_count", "count"), &PopupMenu::set_search_bar_min_item_count);
	ClassRegistry::bind_method(D_METHOD("get_search_bar_min_item_count"), &PopupMenu::get_search_bar_min_item_count);
	ClassRegistry::bind_method(D_METHOD("set_search_bar_fuzzy_search_enabled", "enabled"), &PopupMenu::set_search_bar_fuzzy_search_enabled);
	ClassRegistry::bind_method(D_METHOD("is_search_bar_fuzzy_search_enabled"), &PopupMenu::is_search_bar_fuzzy_search_enabled);
	ClassRegistry::bind_method(D_METHOD("set_search_bar_fuzzy_search_max_misses", "max_misses"), &PopupMenu::set_search_bar_fuzzy_search_max_misses);
	ClassRegistry::bind_method(D_METHOD("get_search_bar_fuzzy_search_max_misses"), &PopupMenu::get_search_bar_fuzzy_search_max_misses);

	ClassRegistry::bind_method(D_METHOD("set_shrink_height", "shrink"), &PopupMenu::set_shrink_height);
	ClassRegistry::bind_method(D_METHOD("get_shrink_height"), &PopupMenu::get_shrink_height);

	ClassRegistry::bind_method(D_METHOD("set_shrink_width", "shrink"), &PopupMenu::set_shrink_width);
	ClassRegistry::bind_method(D_METHOD("get_shrink_width"), &PopupMenu::get_shrink_width);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "hide_on_item_selection"), "set_hide_on_item_selection", "is_hide_on_item_selection");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "hide_on_checkable_item_selection"), "set_hide_on_checkable_item_selection", "is_hide_on_checkable_item_selection");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "hide_on_state_item_selection"), "set_hide_on_state_item_selection", "is_hide_on_state_item_selection");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "submenu_popup_delay", PROPERTY_HINT_NONE, "suffix:s"), "set_submenu_popup_delay", "get_submenu_popup_delay");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "allow_search"), "set_allow_search", "get_allow_search");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "system_menu_id", PROPERTY_HINT_ENUM, "None:0,Application Menu:2,Window Menu:3,Help Menu:4,Dock:5"), "set_system_menu", "get_system_menu");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "prefer_native_menu"), "set_prefer_native_menu", "is_prefer_native_menu");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "shrink_height"), "set_shrink_height", "get_shrink_height");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "shrink_width"), "set_shrink_width", "get_shrink_width");

	ADD_GROUP("Search Bar", "search_bar_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "search_bar_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_search_bar_enabled", "is_search_bar_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "search_bar_min_item_count", PROPERTY_HINT_RANGE, "0,20,1,or_greater"), "set_search_bar_min_item_count", "get_search_bar_min_item_count");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "search_bar_fuzzy_search_enabled"), "set_search_bar_fuzzy_search_enabled", "is_search_bar_fuzzy_search_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "search_bar_fuzzy_search_max_misses", PROPERTY_HINT_RANGE, "0,2,1,or_greater"), "set_search_bar_fuzzy_search_max_misses", "get_search_bar_fuzzy_search_max_misses");

	ADD_ARRAY_COUNT("Items", "item_count", "set_item_count", "get_item_count", "item_");

	ADD_SIGNAL(MethodInfo("id_pressed", PropertyInfo(Variant::INT, "id")));
	ADD_SIGNAL(MethodInfo("id_focused", PropertyInfo(Variant::INT, "id")));
	ADD_SIGNAL(MethodInfo("index_pressed", PropertyInfo(Variant::INT, "index")));
	ADD_SIGNAL(MethodInfo("menu_changed"));

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, PopupMenu, panel_style, "panel");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, PopupMenu, hover_style, "hover");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, PopupMenu, checked_row_style, "checked_row");

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, PopupMenu, separator_style, "separator");
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, PopupMenu, labeled_separator_left);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, PopupMenu, labeled_separator_right);

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, PopupMenu, v_separation);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, PopupMenu, h_separation);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, PopupMenu, search_bar_separation);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, PopupMenu, indent);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, PopupMenu, item_start_padding);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, PopupMenu, item_end_padding);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, PopupMenu, icon_max_width);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, PopupMenu, gutter_compact);

	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, PopupMenu, checked);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, PopupMenu, checked_disabled);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, PopupMenu, indeterminate);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, PopupMenu, indeterminate_disabled);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, PopupMenu, unchecked);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, PopupMenu, unchecked_disabled);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, PopupMenu, radio_checked);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, PopupMenu, radio_checked_disabled);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, PopupMenu, radio_unchecked);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, PopupMenu, radio_unchecked_disabled);

	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, PopupMenu, search);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, PopupMenu, submenu);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, PopupMenu, submenu_mirrored);

	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT, PopupMenu, font);
	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT_SIZE, PopupMenu, font_size);
	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT, PopupMenu, font_separator);
	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT_SIZE, PopupMenu, font_separator_size);

	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, PopupMenu, font_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, PopupMenu, font_hover_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, PopupMenu, font_disabled_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, PopupMenu, font_accelerator_color);
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_CONSTANT, PopupMenu, font_outline_size, "outline_size");
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, PopupMenu, font_outline_color);

	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, PopupMenu, font_separator_color);
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_CONSTANT, PopupMenu, font_separator_outline_size, "separator_outline_size");
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, PopupMenu, font_separator_outline_color);

	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_SOUND, PopupMenu, focus_sound, "focus", "Control");
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, PopupMenu, item_hovered_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, PopupMenu, item_activated_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, PopupMenu, item_activated_disabled_sound);

	Item defaults(true);

	base_property_helper.set_prefix("item_");
	base_property_helper.set_array_length_getter(&PopupMenu::get_item_count);
	base_property_helper.register_property(PropertyInfo(Variant::STRING, "text"), defaults.text, &PopupMenu::set_item_text, &PopupMenu::get_item_text);
	base_property_helper.register_property(PropertyInfo(Variant::OBJECT, "icon", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), defaults.icon, &PopupMenu::set_item_icon, &PopupMenu::get_item_icon);
	base_property_helper.register_property(PropertyInfo(Variant::INT, "checkable", PROPERTY_HINT_ENUM, "No,As checkbox,As radio button"), defaults.checkable_type, &PopupMenu::_set_item_checkable_type, &PopupMenu::_get_item_checkable_type);
	base_property_helper.register_property(PropertyInfo(Variant::BOOL, "checked"), defaults.checked, &PopupMenu::set_item_checked, &PopupMenu::is_item_checked);
	base_property_helper.register_property(PropertyInfo(Variant::BOOL, "indeterminate"), defaults.indeterminate, &PopupMenu::set_item_indeterminate, &PopupMenu::is_item_indeterminate);
	base_property_helper.register_property(PropertyInfo(Variant::INT, "id", PROPERTY_HINT_RANGE, "0,10,1,or_greater", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_STORE_IF_NULL), defaults.id, &PopupMenu::set_item_id, &PopupMenu::get_item_id);
	base_property_helper.register_property(PropertyInfo(Variant::BOOL, "disabled"), defaults.disabled, &PopupMenu::set_item_disabled, &PopupMenu::is_item_disabled);
	base_property_helper.register_property(PropertyInfo(Variant::BOOL, "separator"), defaults.separator, &PopupMenu::set_item_as_separator, &PopupMenu::is_item_separator);
	PropertyListHelper::register_base_helper(get_static_class_name(), &base_property_helper);
}

void PopupMenu::_native_popup(const Rect2i &in_rect_arg) {
	Point2i popup_pos = in_rect_arg.position;
	if (is_embedded()) {
		popup_pos = get_embedder()->get_screen_transform().xform(popup_pos); // Note: for embedded windows "screen transform" is transform relative to embedder not the actual screen.
		DisplaySystemEnums::WindowID wid = get_window_id();
		if (wid == DisplaySystemEnums::INVALID_WINDOW_ID) {
			wid = DisplaySystemEnums::MAIN_WINDOW_ID;
		}
		popup_pos += DisplaySystem::get_singleton()->window_get_position(wid);
	}
	float win_scale = get_parent_visible_window()->get_content_scale_factor();
	NativeMenu::get_singleton()->set_minimum_width(global_menu, in_rect_arg.size.x * win_scale);
	NativeMenu::get_singleton()->popup(global_menu, popup_pos);
}

String PopupMenu::_atr(int in_idx_arg, const String &in_text) const {
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, items.size(), atr(in_text));
	switch (items[in_idx_arg].auto_translate_mode) {
		case AUTO_TRANSLATE_MODE_INHERIT: {
			return atr(in_text);
		} break;
		case AUTO_TRANSLATE_MODE_ALWAYS: {
			return tr(in_text);
		} break;
		case AUTO_TRANSLATE_MODE_DISABLED: {
			return in_text;
		} break;
	}

	RETURN_VALUE_AFTER_ERROR_MSG(atr(in_text), "Unexpected auto translate mode: " + itos(items[in_idx_arg].auto_translate_mode));
}

void PopupMenu::_popup_base(const Rect2i &in_bounds_arg) {
	bool native = global_menu.is_valid();
#ifdef TOOLS_ENABLED
	if (is_part_of_edited_scene()) {
		native = false;
	}
#endif

	if (native) {
		_native_popup(in_bounds_arg != Rect2i() ? in_bounds_arg : Rect2i(get_position(), Size2i()));
	} else {
		if (is_inside_stage()) {
			set_flag(FLAG_POPUP, true);
			set_flag(FLAG_NO_FOCUS, !is_embedded());
		}

		moved = Vector2();
		popup_time_msec = OS::get_singleton()->get_ticks_msec();

		Popup::_popup_base(in_bounds_arg);
	}
}
void PopupMenu::set_shrink_height(bool in_shrink) {
	shrink_height = in_shrink;
}

bool PopupMenu::get_shrink_height() const {
	return shrink_height;
}

void PopupMenu::set_shrink_width(bool in_shrink) {
	shrink_width = in_shrink;
}

bool PopupMenu::get_shrink_width() const {
	return shrink_width;
}

// The GraphEdit above `in_from`, or nothing.
static Entity *find_graph_edit(Entity *in_from) {
	for (Entity *entity = in_from; entity; entity = entity->get_parent()) {
		GraphEdit *graph = Object::cast_to<GraphEdit>(entity);
		if (graph) {
			return graph;
		}
	}
	return nullptr;
}

// A menu inside a graph element that does not scale menus follows the zoom of the graph instead.
PopupMenu::ScaleSource PopupMenu::_find_scale_source() const {
	for (Entity *entity = get_parent(); entity; entity = entity->get_parent()) {
		GraphElement *element = Object::cast_to<GraphElement>(entity);
		if (element == nullptr) {
			continue;
		}
		if (element->is_scaling_menus()) {
			break;
		}
		return { find_graph_edit(element->get_parent()), false };
	}
	return { get_parent(), true };
}

float PopupMenu::_get_popup_scale(Entity *in_source) const {
	Viewport *host_viewport = get_parent_viewport();
	if (host_viewport == nullptr || in_source == nullptr) {
		return 1.0;
	}
	Size2 scale = is_embedded() ? host_viewport->get_popup_base_transform().get_scale() : host_viewport->get_popup_base_transform_native().get_scale();
	CanvasItem *canvas_item = Object::cast_to<CanvasItem>(in_source);
	if (canvas_item) {
		scale *= canvas_item->get_global_transform_with_canvas().get_scale();
	}
	return MIN(scale.x, scale.y);
}

// Sizes the window around the items, within its maximum size.
void PopupMenu::_fit_to_contents(float in_scale) {
	Size2 minimum = get_contents_minimum_size() * in_scale;
	const Size2 maximum = get_max_size();
	if (maximum.height > 0) {
		minimum.height = MIN(minimum.height, maximum.height);
	}
	if (maximum.width > 0) {
		minimum.width = MIN(minimum.width, maximum.width);
	}
	// The window keeps whole pixels, and one short of the contents shows the scroll bar.
	minimum.height = Math::ceil(minimum.height);
	set_min_size(minimum);
	// Setting a size of zero shrinks the window to the minimum.
	const Size2i extent = get_size();
	set_size(Vector2i(shrink_width ? 0 : extent.x, shrink_height ? 0 : extent.y));
}

void PopupMenu::_pre_popup(const Size2i &in_size_arg) {
	const ScaleSource source = _find_scale_source();
	const float scale = _get_popup_scale(source.entity);
	set_content_scale_factor(scale);
	if (!is_wrapping_controls()) {
		return;
	}
	if (source.scales_with_parent) {
		set_size(in_size_arg);
	}
	_fit_to_contents(scale);
}

void PopupMenu::set_visible(bool in_visible) {
	bool native = global_menu.is_valid();
#ifdef TOOLS_ENABLED
	if (is_part_of_edited_scene()) {
		native = false;
	}
#endif

	if (in_visible) {
		PopupMenu *parent_popup = Object::cast_to<PopupMenu>(get_parent());
		if (!parent_popup) {
			if (search_bar->is_visible()) {
				search_bar->edit();
			}
		}
	}

	if (native) {
		if (in_visible) {
			_native_popup(Rect2i(get_position(), get_size()));
		}
	} else {
		if (in_visible && is_inside_stage()) {
			set_flag(FLAG_POPUP, true);
			set_flag(FLAG_NO_FOCUS, !is_embedded());
		}

		Popup::set_visible(in_visible);
	}
}

RID PopupMenuItems::get_focused_accessibility_element() const {
	return popup->get_focused_accessibility_element();
}

void PopupMenuItems::gui_input(const Ref<InputEvent> &in_event) {
	if (in_event->is_action("ui_up") || in_event->is_action("ui_down")) {
		// We've already handled these in `PopupMenu::_input_from_window`, and these events will be handled as focus navigation if we don't stop them from propagating, causing focus to jump to the search bar.
		accept_event();
		return;
	}
}

PopupMenu::PopupMenu() {
	set_flag(FLAG_TRANSPARENT, true);
	set_default_canvas_item_texture_filter(Viewport::DEFAULT_CANVAS_ITEM_TEXTURE_FILTER_PARENT_NODE);
	set_default_canvas_item_texture_repeat(Viewport::DEFAULT_CANVAS_ITEM_TEXTURE_REPEAT_PARENT_NODE);

	// The panel used to draw the panel style.
	panel = heap_new(PanelContainer);
	panel->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	add_child(panel, false, INTERNAL_MODE_FRONT);

	vbox_container = heap_new(VBoxContainer);
	panel->add_child(vbox_container, false, INTERNAL_MODE_FRONT);

	search_bar = heap_new(LineEdit);
	search_bar->set_visible(false);
	search_bar->set_clear_button_enabled(true);
	search_bar->set_placeholder(ETR("Search"));
	search_bar->set_keep_editing_on_text_submit(true);
	search_bar->set_virtual_keyboard_show_on_focus(false);
	search_bar->connect(SCENE_NAME(text_changed), member_callable(this, &PopupMenu::_search_bar_text_changed));
	search_bar->connect(SCENE_NAME(focus_entered), member_callable(this, &PopupMenu::_search_bar_focus_entered));
	vbox_container->add_child(search_bar, false, INTERNAL_MODE_FRONT);

	scroll_container = heap_new(ScrollContainer);
	scroll_container->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	vbox_container->add_child(scroll_container, false, INTERNAL_MODE_FRONT);
	scroll_container->add_theme_style_override(SCENE_NAME(panel), heap_new(StyleBoxEmpty));

	// The control which will display the items.
	control = heap_new(PopupMenuItems(this));
	control->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	control->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	control->set_focus_mode(Control::FOCUS_ALL);
	scroll_container->add_child(control, false, INTERNAL_MODE_FRONT);
	control->connect(SCENE_NAME(draw), member_callable(this, &PopupMenu::_draw_items));

	submenu_timer = heap_new(Timer);
	submenu_timer->set_wait_time(submenu_timer_popup_delay); // Default is 0.2.
	submenu_timer->set_one_shot(true);
	submenu_timer->connect("timeout", member_callable(this, &PopupMenu::_submenu_timeout));
	add_child(submenu_timer, false, INTERNAL_MODE_FRONT);

	close_suspended_timer = heap_new(Timer);
	close_suspended_timer->set_wait_time(CLOSE_SUSPENDED_TIMER_DELAY);
	close_suspended_timer->set_one_shot(true);
	close_suspended_timer->connect("timeout", member_callable(this, &PopupMenu::_close_suspended_timeout));
	add_child(close_suspended_timer, false, INTERNAL_MODE_FRONT);

	property_helper.setup_for_instance(base_property_helper, this);

#ifdef TOOLS_ENABLED
	ProjectSettings::get_singleton()->connect("settings_changed", member_callable((Entity *)this, &Entity::update_configuration_warnings));
#endif
}

PopupMenu::~PopupMenu() {
	unbind_global_menu();
}

String PopupMenuItems::get_tooltip(const Point2 &in_pos_arg) const {
	int over = popup->_get_mouse_over(get_global_transform_with_canvas().xform(in_pos_arg) * popup->get_content_scale_factor());
	if (over < 0 || over >= popup->items.size()) {
		return "";
	}
	return popup->items[over].tooltip;
}
