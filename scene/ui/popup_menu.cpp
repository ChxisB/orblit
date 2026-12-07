/**************************************************************************/
/*  popup_menu.cpp                                                        */

#include "popup_menu.h"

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

RID PopupMenu::bind_global_menu() {
#ifdef TOOLS_ENABLED
	if (is_part_of_edited_scene()) {
		return RID();
	}
#endif
	if (!NativeMenu::get_singleton()->has_feature(NativeMenu::FEATURE_POPUP_MENU)) {
		return RID();
	}

	if (global_menu.is_valid()) {
		return global_menu; // Already bound;
	}

	NativeMenu *nmenu = NativeMenu::get_singleton();

	if (system_menu_id != NativeMenu::INVALID_MENU_ID && nmenu->has_system_menu(system_menu_id)) {
		if (system_menus.has(system_menu_id)) {
			PRINT_WARNING(vformat("Attempting to bind PopupMenu to the system menu %s, but another menu is already bound to it. This menu: %s, current menu: %s", nmenu->get_system_menu_name(system_menu_id), get_description(), system_menus[system_menu_id]->get_description()));
			global_menu = nmenu->create_menu();
		} else {
			system_menus[system_menu_id] = this;
			system_menu = nmenu->get_system_menu(system_menu_id);
			global_menu = system_menu;
		}
	} else {
		global_menu = nmenu->create_menu();
	}

	nmenu->set_interface_direction(global_menu, control->is_layout_rtl());
	nmenu->set_popup_open_callback(global_menu, member_callable(this, &PopupMenu::_about_to_popup));
	nmenu->set_popup_close_callback(global_menu, member_callable(this, &PopupMenu::_about_to_close));
	for (int i = 0; i < items.size(); i++) {
		Item &item = items.write[i];
		if (item.separator) {
			nmenu->add_separator(global_menu);
		} else {
			int index = nmenu->add_item(global_menu, item.xl_text, member_callable(this, &PopupMenu::activate_item), item.shortcut_is_global ? member_callable(this, &PopupMenu::activate_item) : Callable(), i);
			if (item.submenu) {
				RID submenu_rid = item.submenu->bind_global_menu();
				nmenu->set_item_submenu(global_menu, index, submenu_rid);
				item.submenu_bound = true;
				if (item.submenu->is_connected("popup_hide", member_callable(this, &PopupMenu::_submenu_hidden))) {
					item.submenu->disconnect("popup_hide", member_callable(this, &PopupMenu::_submenu_hidden));
				}
			}
			if (item.checkable_type == Item::CHECKABLE_TYPE_CHECK_BOX) {
				nmenu->set_item_checkable(global_menu, index, true);
			} else if (item.checkable_type == Item::CHECKABLE_TYPE_RADIO_BUTTON) {
				nmenu->set_item_radio_checkable(global_menu, index, true);
			}
			nmenu->set_item_checked(global_menu, index, item.checked);
			nmenu->set_item_disabled(global_menu, index, item.disabled);
			nmenu->set_item_max_states(global_menu, index, item.max_states);
			nmenu->set_item_icon(global_menu, index, item.icon);
			nmenu->set_item_state(global_menu, index, item.state);
			nmenu->set_item_indentation_level(global_menu, index, item.indent);
			nmenu->set_item_tooltip(global_menu, index, item.tooltip);
			if (!item.shortcut_is_disabled && item.shortcut.is_valid() && item.shortcut->has_valid_event()) {
				Array events = item.shortcut->get_events();
				for (const Variant &v : events) {
					Ref<InputEventKey> ie = v;
					if (ie.is_valid() && _set_item_accelerator(index, ie)) {
						break;
					}
				}
			} else if (item.accel != Key::NONE) {
				nmenu->set_item_accelerator(global_menu, index, item.accel);
			}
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
	if (in_item.shortcut.is_valid()) {
		return keycode_compact_text(in_item.shortcut->get_as_text());
	} else if (in_item.accel != Key::NONE) {
		return keycode_compact_text(keycode_get_string(in_item.accel));
	}
	return String();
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

Size2 PopupMenu::_get_contents_minimum_size() const {
	Size2 minsize = theme_cache.panel_style->get_minimum_size();
	minsize.width += scroll_container->get_v_scroll_bar()->get_size().width;
	// Take shadows into account.
	minsize.width += panel->get_offset(SIDE_LEFT) - panel->get_offset(SIDE_RIGHT);
	minsize.height += panel->get_offset(SIDE_TOP) - panel->get_offset(SIDE_BOTTOM);

	real_t body_max_w = 0.0; // Indentation, text, and submenu arrow.
	real_t icon_max_w = 0.0;
	real_t accel_max_w = 0.0;
	bool has_check_gutter = false;
	bool gutter_compact = theme_cache.gutter_compact;

	for (int i = 0; i < items.size(); i++) {
		_shape_item(i);

		icon_max_w = MAX(_get_item_icon_size(i).width, icon_max_w);

		if (items[i].checkable_type && !items[i].separator) {
			has_check_gutter = true;
			if (items[i].icon.is_valid()) {
				gutter_compact = false;
			}
		}

		if (items[i].accel != Key::NONE || (items[i].shortcut.is_valid() && items[i].shortcut->has_valid_event())) {
			real_t accel_w = theme_cache.h_separation * 2 + items[i].accel_text_buf->get_size().x;
			accel_max_w = MAX(accel_w, accel_max_w);
		}

		real_t body_w = items[i].indent * theme_cache.indent + items[i].text_buf->get_size().x;
		if (items[i].submenu) {
			body_w += theme_cache.submenu->get_width();
		}
		body_max_w = MAX(body_max_w, body_w);

		minsize.height += _get_item_height(i) + theme_cache.v_separation;
	}

	body_max_w = theme_cache.item_start_padding + body_max_w + accel_max_w + theme_cache.item_end_padding;

	const int check_w = MAX(theme_cache.checked->get_width(), theme_cache.radio_checked->get_width());
	if (gutter_compact) {
		body_max_w += MAX(icon_max_w, check_w) + theme_cache.h_separation;
	} else {
		if (icon_max_w > 0) {
			body_max_w += icon_max_w + theme_cache.h_separation;
		}
		if (has_check_gutter) {
			body_max_w += check_w + theme_cache.h_separation;
		}
	}

	if (search_bar->is_visible()) {
		Size2 sb_min_size = search_bar->get_minimum_size();
		minsize.width += MAX(body_max_w, sb_min_size.width);
		minsize.height += sb_min_size.height + theme_cache.search_bar_separation;
	} else {
		minsize.width += body_max_w;
	}

	if (is_inside_stage()) {
		int height_limit = get_usable_parent_rect().size.height;
		if (minsize.height > height_limit) {
			minsize.height = height_limit;
		}
	}

	minsize.height = Math::ceil(minsize.height); // Ensures enough height at fractional content scales to prevent the v_scroll_bar from showing.
	return minsize;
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

void PopupMenu::_activate_submenu(int in_over, bool in_by_keyboard) {
	RETURN_IF_BAD_INDEX_MSG(in_over, items.size(), vformat("Invalid submenu index %d in _activate_submenu.", in_over));
	PopupMenu *submenu_popup = items[in_over].submenu;
	if (submenu_popup->is_visible()) {
		PRINT_WARNING_VERBOSE(vformat("_activate_submenu should not be called on an open submenu - index: %d.", in_over));
		return;
	}
	submenu_popup->this_submenu_index = in_over;
	active_submenu_index = in_over;

	submenu_popup->get_window()->set_exclusive(false); // Ensure mouse inputs to parent menu are not inhibited by the submenu in exclusive mode.

	const float win_scale = get_content_scale_factor();

	const Point2 this_pos = get_position();
	Rect2 this_rect = Rect2(this_pos, panel->get_size());

	submenu_popup->reset_size(); // Shrink the popup size to its contents.
	const Size2 submenu_size = submenu_popup->get_size();

	// Calculate the submenu's position.
	Point2 submenu_pos = Point2(0, 0);
	Rect2i screen_rect = is_embedded() ? Rect2i(get_embedder()->get_visible_rect()) : get_parent_rect();
	active_submenu_target_line.clear();

	panel_offset_start = Point2(panel->get_offset(SIDE_LEFT), panel->get_offset(SIDE_TOP)) * win_scale;
	const Point2 panel_offset_end = Point2(-panel->get_offset(SIDE_RIGHT), -panel->get_offset(SIDE_BOTTOM)) * win_scale;
	const Vector2 this_size = this_rect.size * win_scale;
	const float theme_v_separation = theme_cache.v_separation * win_scale;
	const float scroll_offset = control->get_position().y * win_scale;
	const float scroll_container_offset = scroll_container->get_global_position().y * win_scale;
	const float ofs_cache = items[in_over]._ofs_cache * win_scale;
	const float height_cache = items[in_over]._height_cache * win_scale;
	const float item_top_y = ofs_cache + scroll_offset + scroll_container_offset - int(theme_v_separation * 0.5);

	if (is_layout_rtl()) {
		is_active_submenu_left = true;
		submenu_pos.x = this_pos.x - submenu_size.width + panel_offset_end.x;
		if (submenu_pos.x < screen_rect.position.x) {
			submenu_pos.x = this_pos.x + this_rect.size.width - panel_offset_start.x;
			is_active_submenu_left = false;
		}
	} else {
		is_active_submenu_left = false;
		submenu_pos.x = this_pos.x + this_size.x + panel_offset_start.x;
		if (submenu_pos.x + submenu_size.width > screen_rect.position.x + screen_rect.size.width) {
			submenu_pos.x = this_pos.x - submenu_size.width + panel_offset_end.x;
			is_active_submenu_left = true;
		}
	}

	submenu_pos.y = this_pos.y + item_top_y - submenu_popup->theme_cache.panel_style->get_margin(SIDE_TOP) * win_scale;
	if (submenu_popup->search_bar->is_visible()) {
		submenu_pos.y -= (submenu_popup->search_bar->get_minimum_size().y + submenu_popup->theme_cache.search_bar_separation) * win_scale;
	}

	submenu_popup->set_position(submenu_pos);
	submenu_popup->activated_by_keyboard = in_by_keyboard;
	// If not triggered by the mouse, start the popup with its first enabled item focused.
	if (in_by_keyboard) {
		for (int i = 0; i < submenu_popup->get_item_count(); i++) {
			if (!submenu_popup->is_item_disabled(i)) {
				submenu_popup->set_focused_item(i);
				break;
			}
		}
	}
	submenu_popup->popup();
	// The autohide areas are set on the submenu, but are aligned over the parent menu,
	// so we spoof `this_rect` position as the negative relative offset of the parent from the submenu.
	this_rect.position = -(submenu_popup->get_position() - this_pos);

	const Rect2 safe_area(get_position(), get_size());
	Viewport *vp = submenu_popup->get_embedder();
	if (vp) {
		vp->subwindow_set_popup_safe_rect(submenu_popup, safe_area);
	} else {
		DisplaySystem::get_singleton()->window_set_popup_safe_rect(submenu_popup->get_window_id(), safe_area);
	}
	// Set the mouse movement target line at the top and bottom points of the submenu vertical side abutting the parent menu.
	if (is_active_submenu_left) {
		active_submenu_target_line.push_back(Point2(submenu_popup->get_position().x + submenu_popup->get_size().x, submenu_popup->get_position().y));
	} else {
		active_submenu_target_line.push_back(submenu_popup->get_position());
	}
	active_submenu_target_line.push_back(Point2(active_submenu_target_line[0].x, active_submenu_target_line[0].y + submenu_popup->get_size().y));

	submenu_popup->clear_autohide_areas();
	// Add an autohide area above the submenu item unless it's the top item.
	// This avoids a narrow strip of area that can trigger the submenu to reload when reentering the parent item from the top.
	const int y_to_item_top = item_top_y - panel_offset_start.y;
	Rect2 top_rect = Rect2(this_rect.position.x, this_rect.position.y, this_size.width, y_to_item_top);
	if (active_submenu_index != 0) {
		submenu_popup->add_autohide_area(top_rect);
	}
	// If there is an area below the submenu item, add an autohide area there unless it's the last item.
	if (active_submenu_index != items.size() - 1) {
		const int y_to_item_bottom = y_to_item_top + height_cache + theme_v_separation;
		submenu_popup->add_autohide_area(Rect2(this_rect.position.x, this_rect.position.y + y_to_item_bottom, this_size.x, this_size.y - y_to_item_bottom));
	}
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

void PopupMenu::_input_from_window_internal(const Ref<InputEvent> &in_event) {
	if (!items.is_empty()) {
		Input *input = Input::get_singleton();
		Ref<InputEventJoypadMotion> joypadmotion_event = in_event;
		Ref<InputEventJoypadButton> joypadbutton_event = in_event;
		bool is_joypad_event = (joypadmotion_event.is_valid() || joypadbutton_event.is_valid());

		if (is_joypad_event && !has_focus_or_active_popup()) {
			return;
		}

		if (in_event->is_pressed()) {
			if (search_bar_enabled && (in_event->is_action("ui_focus_next", true) || in_event->is_action("ui_focus_prev", true))) {
				if (mouse_over == -1 && search_bar->has_focus()) {
					_highlight_first_available_item();
				}
				return;
			}

			if (in_event->is_action("ui_down", true)) {
				if (is_joypad_event) {
					if (!input->is_action_just_pressed_by_event("ui_down", in_event, true)) {
						return;
					}
					joypad_event_process = true;
					set_internal_frame_enabled(true);
				}
				int search_from = mouse_over + 1;
				if (search_from >= items.size()) {
					search_from = 0;
				}

				bool match_found = _highlight_first_available_item(search_from);
				if (!match_found) {
					// If the last item is not selectable, try re-searching from the start.
					match_found = _highlight_first_available_item(0, search_from);
				}
				if (match_found) {
					control->grab_focus();
					set_input_as_handled();
				}
			} else if (in_event->is_action("ui_up", true)) {
				if (is_joypad_event) {
					if (!input->is_action_just_pressed_by_event("ui_up", in_event, true)) {
						return;
					}
					joypad_event_process = true;
					set_internal_frame_enabled(true);
				}
				int search_from = mouse_over - 1;
				if (search_from < 0) {
					search_from = items.size() - 1;
				}

				bool match_found = _highlight_first_available_item(search_from, 0, true);
				if (!match_found) {
					// If the first item is not selectable, try re-searching from the end.
					_highlight_first_available_item(items.size() - 1, search_from, true);
				}
				if (match_found) {
					control->grab_focus();
					set_input_as_handled();
				}
			} else if (in_event->is_action("ui_left", true)) {
				Entity *n = get_parent();
				if (n) {
					if (PopupMenu *parent_popup = Object::cast_to<PopupMenu>(n)) {
						parent_popup->activated_by_keyboard = true;
						hide();
						set_input_as_handled();
					} else if (Object::cast_to<MenuBar>(n)) {
						Object::cast_to<MenuBar>(n)->gui_input(in_event);
						set_input_as_handled();
						return;
					}
				}
			} else if (in_event->is_action("ui_right", true)) {
				if (mouse_over >= 0 && mouse_over < items.size() && !items[mouse_over].separator && items[mouse_over].submenu && submenu_over != mouse_over) {
					play_theme_sound(items[mouse_over].disabled ? theme_cache.item_activated_disabled_sound : theme_cache.item_activated_sound);
					_activate_submenu(mouse_over, true);
					set_input_as_handled();
				} else {
					Entity *n = get_parent();
					if (n && Object::cast_to<MenuBar>(n)) {
						Object::cast_to<MenuBar>(n)->gui_input(in_event);
						set_input_as_handled();
						return;
					}
				}
			} else if (in_event->is_action("ui_accept", true)) {
				if (mouse_over >= 0 && mouse_over < items.size() && !items[mouse_over].separator) {
					play_theme_sound(items[mouse_over].disabled ? theme_cache.item_activated_disabled_sound : theme_cache.item_activated_sound);

					if (items[mouse_over].submenu && submenu_over != mouse_over) {
						_activate_submenu(mouse_over, true);
					} else {
						activate_item(mouse_over);
					}

					set_input_as_handled();
				}
			}
		}
	}

	// Make the item area exclude shadows and the vertical margins and scrollbar.
	Rect2 item_clickable_area = panel->get_global_rect();
	if (scroll_container->get_v_scroll_bar()->is_visible_in_stage()) {
		int scroll_width = scroll_container->get_v_scroll_bar()->get_size().width;
		if (is_layout_rtl()) {
			item_clickable_area.position.x += scroll_width;
			item_clickable_area.size.width -= scroll_width;
		}
		item_clickable_area.size.width -= scroll_width;
	}

	float win_scale = get_content_scale_factor();
	item_clickable_area.position.x += theme_cache.panel_style->get_margin(SIDE_LEFT);
	item_clickable_area.position.y += theme_cache.panel_style->get_margin(SIDE_TOP);
	item_clickable_area.position *= win_scale;
	item_clickable_area.size.width -= theme_cache.panel_style->get_margin(SIDE_LEFT) + theme_cache.panel_style->get_margin(SIDE_RIGHT);
	item_clickable_area.size.y -= theme_cache.panel_style->get_margin(SIDE_TOP) + theme_cache.panel_style->get_margin(SIDE_BOTTOM);
	item_clickable_area.size *= win_scale;

	int event_device_id = in_event->get_device();

	Ref<InputEventMouseButton> b = in_event;
	if (b.is_valid() && event_device_id != InputEvent::DEVICE_ID_EMULATION) {
		MouseButton button_idx = b->get_button_index();
		// Activate the item on release of either the left mouse button or
		// any mouse button held down when the popup was opened.
		// This allows for opening the popup and triggering an action in a single mouse click.
		if (button_idx == MouseButton::LEFT || initial_button_mask.has_flag(mouse_button_to_mask(button_idx))) {
			if (b->is_pressed()) {
				during_grabbed_click = false;
				is_scrolling = is_layout_rtl() ? b->get_position().x < item_clickable_area.position.x - item_clickable_area.size.width : b->get_position().x > item_clickable_area.size.width + item_clickable_area.position.x;

				// Hide it if the shadows have been clicked.
				if (get_flag(FLAG_POPUP)) {
					Rect2 panel_area = panel->get_global_rect();
					panel_area.position *= win_scale;
					panel_area.size *= win_scale;
					if (!panel_area.has_point(b->get_position())) {
						_close_pressed();
						return;
					}
				}

				if (!item_clickable_area.has_point(b->get_position())) {
					if (mouse_over >= 0) {
						_mouse_over_update(b->get_position());
					}
					return;
				}

				int over = _get_mouse_over(b->get_position());
				if (over < 0 || items[over].separator || items[over].disabled || (items[over].submenu && items[over].submenu->is_visible())) {
					return;
				}

				_mouse_over_update(b->get_position());
			} else {
				if (is_scrolling) {
					is_scrolling = false;
					return;
				}
				bool was_during_grabbed_click = during_grabbed_click;
				during_grabbed_click = false;
				initial_button_mask.clear();

				if (!item_clickable_area.has_point(b->get_position())) {
					return;
				}

				// Disable clicks under a time threshold to avoid selection right when opening the popup.
				if (was_during_grabbed_click && OS::get_singleton()->get_ticks_msec() - popup_time_msec < 400) {
					return;
				}

				int over = _get_mouse_over(b->get_position());
				if (over < 0) {
					if (panel->get_global_rect().has_point(b->get_position() / win_scale)) {
						return;
					}
					if (!was_during_grabbed_click) {
						hide();
					}
					return;
				}

				if (items[over].separator) {
					return;
				}

				play_theme_sound(items[over].disabled ? theme_cache.item_activated_disabled_sound : theme_cache.item_activated_sound);

				if (items[over].disabled) {
					return;
				}

				if (items[over].submenu) {
					if (!items[over].submenu->is_visible()) {
						_activate_submenu(over);
					}
					return;
				}
				activate_item(over);
			}
		}
	}

	Ref<InputEventMouseMotion> m = in_event;
	if (m.is_valid() && event_device_id != InputEvent::DEVICE_ID_EMULATION) {
		if (m->get_velocity().is_zero_approx() || m->get_relative() == Vector2(0, 0)) {
			return;
		}
		activated_by_keyboard = false;

		if (this_submenu_index != -1) { // Is a submenu.
			PopupMenu *parent_popup = Object::cast_to<PopupMenu>(get_parent());
			RETURN_IF_NULL(parent_popup);
			Point2 areas_mouse_pos = get_mouse_position() - parent_popup->panel_offset_start;
			for (const Rect2 &E : autohide_areas) {
				if (!scroll_container->get_global_rect().has_point(m->get_position()) && E.has_point(areas_mouse_pos)) {
					_close_or_suspend();
					return;
				}
			}
		}

		if (this_submenu_index != -1) { // Is a submenu.
			// The mouse left the safe area, but came back again, so cancel the auto-closing.
			if (PopupMenu *parent_popup = Object::cast_to<PopupMenu>(get_parent())) {
				if (!parent_popup->close_suspended_timer->is_stopped()) {
					parent_popup->close_suspended_timer->stop();
				}
			}
		}

		if (mouse_over == -1 && !item_clickable_area.has_point(m->get_position())) {
			Vector2 m_relative = m->get_relative();
			if (is_embedded() && m_relative != Vector2()) { // Only if the mouse has moved relative.
				if (PopupMenu *parent_popup = Object::cast_to<PopupMenu>(get_parent())) { // Is a submenu.
					parent_popup->last_submenu_mouse_position = m->get_position();
				} else {
					last_submenu_mouse_position = m->get_position();
				}
			}
			return;
		}
		_mouse_over_update(m->get_position());
	}

	Ref<InputEventScreenTouch> touch = in_event;
	if (touch.is_valid() && event_device_id != InputEvent::DEVICE_ID_EMULATION) {
		Point2 pos = touch->get_position();

		if (touch->is_pressed()) {
			touch_dragging = false;
			touch_drag_accum = Vector2();
			touch_pressed_item = -1;
			activated_by_keyboard = false;

			// Check scrollbar hit.
			is_scrolling = is_layout_rtl() ? pos.x < item_clickable_area.position.x - item_clickable_area.size.width : pos.x > item_clickable_area.size.width + item_clickable_area.position.x;

			// Hide it if the shadows have been clicked.
			if (get_flag(FLAG_POPUP)) {
				Rect2 panel_area = panel->get_global_rect();
				panel_area.position *= win_scale;
				panel_area.size *= win_scale;
				if (!panel_area.has_point(pos)) {
					_close_pressed();
					return;
				}
			}

			if (!item_clickable_area.has_point(pos)) {
				if (mouse_over >= 0) {
					_mouse_over_update(pos);
				}
				return;
			}

			int over = _get_mouse_over(pos);
			if (over < 0 || items[over].separator || items[over].disabled || (items[over].submenu && items[over].submenu->is_visible())) {
				return;
			}

			touch_pressed_item = over;
			_mouse_over_update(pos);
		}

		if (touch->is_released()) {
			if (is_scrolling || touch_dragging) {
				is_scrolling = false;
				touch_dragging = false;
				return;
			}

			if (!item_clickable_area.has_point(pos)) {
				return;
			}

			int over = _get_mouse_over(pos);
			if (over < 0 || items[over].separator || items[over].disabled) {
				return;
			}

			// Verify tap released on the same item it started on.
			if (over == touch_pressed_item) {
				if (items[over].submenu) {
					if (!items[over].submenu->is_visible()) {
						_activate_submenu(over);
					}
					return;
				}
				activate_item(over);
			}

			touch_pressed_item = -1;
		}
	}

	Ref<InputEventScreenDrag> drag = in_event;
	if (drag.is_valid() && event_device_id != InputEvent::DEVICE_ID_EMULATION) {
		if (is_scrolling) {
			// Scrollbar is active; no need to perform drag-scroll.
			return;
		}

		Vector2 relative = drag->get_relative();
		if (!touch_dragging) {
			touch_drag_accum += relative;
			if (touch_drag_accum.length() > DRAG_THRESHOLD) {
				touch_dragging = true;
				touch_pressed_item = -1;
			}
		}

		if (touch_dragging) {
			scroll_container->set_v_scroll(scroll_container->get_v_scroll() - relative.y);
		}
	}

	Ref<InputEventKey> k = in_event;

	if (!search_bar->is_visible() && allow_search && k.is_valid() && k->get_unicode() && k->is_pressed()) {
		uint64_t now = OS::get_singleton()->get_ticks_msec();
		uint64_t diff = now - search_time_msec;
		uint64_t max_interval = uint64_t(GET_PROJECT_SETTING_CACHED(uint64_t, "gui/timers/incremental_search_max_interval_msec"));
		search_time_msec = now;

		if (diff > max_interval) {
			search_string = "";
		}

		if (String::chr(k->get_unicode()) != search_string) {
			search_string += String::chr(k->get_unicode());
		}

		for (int i = mouse_over + 1; i <= items.size(); i++) {
			if (i == items.size()) {
				if (mouse_over <= 0) {
					break;
				} else {
					i = 0;
				}
			}

			if (i == mouse_over) {
				break;
			}

			if (items[i].text.findn(search_string) == 0) {
				prev_mouse_over = mouse_over;
				mouse_over = i;
				play_theme_sound(theme_cache.focus_sound);
				emit_signal(CACHED_NAME("id_focused"), items[i].id);
				scroll_to_item(i);
				queue_accessibility_update();
				control->queue_redraw();
				set_input_as_handled();
				break;
			}
		}
	}
}

bool PopupMenu::_is_mouse_moving_toward_submenu(const Vector2 &in_relative, bool in_is_submenu_left, const Vector2 &in_mouse_position, const Vector<Point2> &in_active_submenu_target_line) const {
	Vector2 top_target = (in_active_submenu_target_line[0] - in_mouse_position).rotated(in_is_submenu_left ? -Math::PI * 0.5 : Math::PI * 0.5);
	Vector2 bottom_target = (in_active_submenu_target_line[1] - in_mouse_position).rotated(in_is_submenu_left ? Math::PI * 0.5 : -Math::PI * 0.5);
	// The top_target vector is perpendicular to the vector between the mouse position and the top point of the submenu target line.
	// The dot product is > 0 if the relative vector is +/- 90 degrees of the top_vector.
	// The bottom_target vector is perpendicular to the vector between the mouse position and the bottom point of the submenu target line,
	// but pointing in the opposite direction of the top_target vector. Thus, the intersection of top and bottom test semicircles is the area
	// in which the relative vector is deemed to be moving toward the submenu.
	// Without normalization, the comparison is correct by testing only the sign, but would not work against a range of +/- 1.
	return bottom_target.dot(in_relative) > 0 && top_target.dot(in_relative) > 0;
}

void PopupMenu::_mouse_over_update(const Point2 &in_over) {
	int over_index = _get_mouse_over(in_over);
	int id = (over_index < 0 || items[over_index].separator || items[over_index].disabled) ? -1 : (items[over_index].id >= 0 ? items[over_index].id : over_index);
	if (id < 0) {
		mouse_over = -1;
		submenu_over = -1;
		submenu_timer->stop();
		queue_accessibility_update();
		control->queue_redraw();
		return;
	}
	if (items[over_index].submenu) {
		if (items[over_index].submenu->is_visible()) {
			if (submenu_over == over_index) {
				last_submenu_mouse_position = is_embedded() ? in_over : Point2(DisplaySystem::get_singleton()->mouse_get_position() - get_position());
			}
			if (items[over_index].submenu->active_submenu_index != -1) { // Close any secondary popup open on the visible submenu when the mouse is on the parent item.
				PopupMenu *secondary_popup = Object::cast_to<PopupMenu>(items[over_index].submenu);
				RETURN_IF_BAD_INDEX_MSG(secondary_popup->active_submenu_index, secondary_popup->items.size(), vformat("Invalid active_submenu_index index %d in _mouse_over_update.", secondary_popup->active_submenu_index));
				secondary_popup->items[secondary_popup->active_submenu_index].submenu->_close_pressed();
			}
		} else if (!is_scrolling && submenu_over != over_index && !close_was_suspended && active_submenu_index == -1) {
			submenu_timer->start();
			submenu_over = over_index;
		}
	} else {
		submenu_timer->stop();
		submenu_over = -1;
	}

	if (over_index != mouse_over) {
		mouse_over = over_index;
		if (!items[over_index].disabled) {
			play_theme_sound(theme_cache.item_hovered_sound);
		}
		queue_accessibility_update();
		control->queue_redraw();
	}
}

void PopupMenu::_draw_items() {
	control->set_custom_minimum_size(Size2(0, _get_items_total_height()));
	RID ci = control->get_canvas_item();

	// Space between the item content and the sides of popup menu.
	bool rtl = control->is_layout_rtl();
	// In Item::checkable_type enum order (less the non-checkable member), with disabled repeated at the end.
	Ref<Texture2D> check[] = { theme_cache.checked, theme_cache.radio_checked, theme_cache.checked_disabled, theme_cache.radio_checked_disabled };
	Ref<Texture2D> uncheck[] = { theme_cache.unchecked, theme_cache.radio_unchecked, theme_cache.unchecked_disabled, theme_cache.radio_unchecked_disabled };
	Ref<Texture2D> indeterminate[] = { theme_cache.indeterminate, theme_cache.indeterminate_disabled };
	Ref<Texture2D> submenu;
	if (rtl) {
		submenu = theme_cache.submenu_mirrored;
	} else {
		submenu = theme_cache.submenu;
	}

	float display_width = control->get_size().width;

	// Find the widest icon and whether any items have a checkbox, and store the offsets for each.
	real_t icon_max_w = 0.0;
	real_t check_max_w = 0.0;
	bool has_check_gutter = false;
	bool gutter_compact = theme_cache.gutter_compact;
	for (int i = 0; i < items.size(); i++) {
		if (items[i].separator || !items[i].visible) {
			continue;
		}

		icon_max_w = MAX(_get_item_icon_size(i).width, icon_max_w);

		if (items[i].checkable_type) {
			has_check_gutter = true;
			if (items[i].icon.is_valid()) {
				gutter_compact = false;
			}
		}
	}
	if (has_check_gutter) {
		for (int i = 0; i < 4; i++) {
			check_max_w = MAX(check_max_w, check[i]->get_width());
			check_max_w = MAX(check_max_w, uncheck[i]->get_width());
		}
	}

	Point2 ofs;

	// Loop through all items and draw each.
	bool first_visible = true;
	for (int i = 0; i < items.size(); i++) {
		if (!items[i].visible) {
			continue;
		}

		// For the first visible item only add half a separation. For all other items, add a whole separation to the offset.
		ofs.y += first_visible ? theme_cache.v_separation / 2 : theme_cache.v_separation;
		first_visible = false;

		_shape_item(i);

		Point2 item_ofs = ofs;
		Size2 icon_size = _get_item_icon_size(i);
		float h = _get_item_height(i);
		if ((active_submenu_index == -1 && i == mouse_over) || i == active_submenu_index) {
			theme_cache.hover_style->draw(ci, Rect2(item_ofs + Point2(0, -theme_cache.v_separation / 2), Size2(display_width, h + theme_cache.v_separation)));
		}

		String text = items[i].xl_text;

		// Separator
		item_ofs.x += items[i].indent * theme_cache.indent;
		if (items[i].separator) {
			if (!text.is_empty() || items[i].icon.is_valid()) {
				int content_size = items[i].text_buf->get_size().width + theme_cache.h_separation * 2;
				if (items[i].icon.is_valid()) {
					content_size += icon_size.width + theme_cache.h_separation;
				}

				int content_center = display_width / 2;
				int content_left = content_center - content_size / 2;
				int content_right = content_center + content_size / 2;
				if (content_left > item_ofs.x) {
					int sep_h = theme_cache.labeled_separator_left->get_minimum_size().height;
					int sep_ofs = Math::floor((h - sep_h) / 2.0);
					theme_cache.labeled_separator_left->draw(ci, Rect2(item_ofs + Point2(0, sep_ofs), Size2(MAX(0, content_left - item_ofs.x), sep_h)));
				}
				if (content_right < display_width) {
					int sep_h = theme_cache.labeled_separator_right->get_minimum_size().height;
					int sep_ofs = Math::floor((h - sep_h) / 2.0);
					theme_cache.labeled_separator_right->draw(ci, Rect2(Point2(content_right, item_ofs.y + sep_ofs), Size2(MAX(0, display_width - content_right), sep_h)));
				}
			} else {
				int sep_h = theme_cache.separator_style->get_minimum_size().height;
				int sep_ofs = Math::floor((h - sep_h) / 2.0);
				theme_cache.separator_style->draw(ci, Rect2(item_ofs + Point2(0, sep_ofs), Size2(display_width, sep_h)));
			}
		}

		Color icon_color = items[i].icon_modulate;

		// For non-separator items, add some padding for the content.
		if (!items[i].separator) {
			item_ofs.x += theme_cache.item_start_padding;
		}

		// Checkboxes
		if (items[i].checkable_type && !items[i].separator) {
			int disabled = int(items[i].disabled) * 2;
			Texture2D *icon;
			if (items[i].indeterminate) {
				icon = indeterminate[disabled].ptr();
			} else {
				icon = (items[i].checked ? check[items[i].checkable_type - 1 + disabled] : uncheck[items[i].checkable_type - 1 + disabled]).ptr();
			}

			if (rtl) {
				icon->draw(ci, Size2(control->get_size().width - item_ofs.x - icon->get_width(), item_ofs.y) + Point2(0, Math::floor((h - icon->get_height()) / 2.0)), icon_color);
			} else {
				icon->draw(ci, item_ofs + Point2(0, Math::floor((h - icon->get_height()) / 2.0)), icon_color);
			}
		}

		int separator_ofs = (display_width - items[i].text_buf->get_size().width) / 2;

		// Icon
		if (items[i].icon.is_valid()) {
			const Point2 icon_offset = Point2(0, Math::floor((h - icon_size.height) / 2.0));
			Point2 icon_pos;

			if (items[i].separator) {
				separator_ofs -= (icon_size.width + theme_cache.h_separation) / 2;

				if (rtl) {
					icon_pos = Size2(control->get_size().width - item_ofs.x - separator_ofs - icon_size.width, item_ofs.y);
				} else {
					icon_pos = item_ofs + Size2(separator_ofs, 0);
					separator_ofs += icon_size.width + theme_cache.h_separation;
				}
			} else {
				const real_t check_w = (gutter_compact || !has_check_gutter) ? 0 : (check_max_w + theme_cache.h_separation);
				if (rtl) {
					icon_pos = Size2(control->get_size().width - item_ofs.x - check_w - icon_size.width, item_ofs.y);
				} else {
					icon_pos = item_ofs + Size2(check_w, 0);
				}
			}

			items[i].icon->draw_rect(ci, Rect2(icon_pos + icon_offset, icon_size), false, icon_color);
		}

		// Submenu arrow on right hand side.
		if (items[i].submenu) {
			if (rtl) {
				submenu->draw(ci, Point2(theme_cache.item_end_padding, item_ofs.y + Math::floor(h - submenu->get_height()) / 2), icon_color);
			} else {
				submenu->draw(ci, Point2(display_width - submenu->get_width() - theme_cache.item_end_padding, item_ofs.y + Math::floor(h - submenu->get_height()) / 2), icon_color);
			}
		}

		// Text
		if (items[i].separator) {
			if (!text.is_empty()) {
				Vector2 text_pos = Point2(separator_ofs, item_ofs.y + Math::floor((h - items[i].text_buf->get_size().y) / 2.0));

				if (theme_cache.font_separator_outline_size > 0 && theme_cache.font_separator_outline_color.a > 0) {
					items[i].text_buf->draw_outline(ci, text_pos, theme_cache.font_separator_outline_size, theme_cache.font_separator_outline_color);
				}
				items[i].text_buf->draw(ci, text_pos, theme_cache.font_separator_color);
			}
		} else {
			if (gutter_compact) {
				item_ofs.x += MAX(icon_max_w, check_max_w) + theme_cache.h_separation;
			} else {
				if (icon_max_w > 0) {
					item_ofs.x += icon_max_w + theme_cache.h_separation;
				}
				if (has_check_gutter) {
					item_ofs.x += check_max_w + theme_cache.h_separation;
				}
			}
			if (rtl) {
				Vector2 text_pos = Size2(control->get_size().width - items[i].text_buf->get_size().width - item_ofs.x, item_ofs.y) + Point2(0, Math::floor((h - items[i].text_buf->get_size().y) / 2.0));
				if (theme_cache.font_outline_size > 0 && theme_cache.font_outline_color.a > 0) {
					items[i].text_buf->draw_outline(ci, text_pos, theme_cache.font_outline_size, theme_cache.font_outline_color);
				}
				items[i].text_buf->draw(ci, text_pos, items[i].disabled ? theme_cache.font_disabled_color : (((active_submenu_index == -1 && i == mouse_over) || i == active_submenu_index) ? theme_cache.font_hover_color : theme_cache.font_color));
			} else {
				Vector2 text_pos = item_ofs + Point2(0, Math::floor((h - items[i].text_buf->get_size().y) / 2.0));
				if (theme_cache.font_outline_size > 0 && theme_cache.font_outline_color.a > 0) {
					items[i].text_buf->draw_outline(ci, text_pos, theme_cache.font_outline_size, theme_cache.font_outline_color);
				}
				items[i].text_buf->draw(ci, text_pos, items[i].disabled ? theme_cache.font_disabled_color : (((active_submenu_index == -1 && i == mouse_over) || i == active_submenu_index) ? theme_cache.font_hover_color : theme_cache.font_color));
			}
		}

		// Accelerator / Shortcut
		if (items[i].accel != Key::NONE || (items[i].shortcut.is_valid() && items[i].shortcut->has_valid_event())) {
			if (rtl) {
				item_ofs.x = theme_cache.item_end_padding;
			} else {
				item_ofs.x = display_width - items[i].accel_text_buf->get_size().x - theme_cache.item_end_padding;
			}
			Vector2 text_pos = item_ofs + Point2(0, Math::floor((h - items[i].accel_text_buf->get_size().y) / 2.0));
			if (theme_cache.font_outline_size > 0 && theme_cache.font_outline_color.a > 0) {
				items[i].accel_text_buf->draw_outline(ci, text_pos, theme_cache.font_outline_size, theme_cache.font_outline_color);
			}
			items[i].accel_text_buf->draw(ci, text_pos, ((active_submenu_index == -1 && i == mouse_over) || i == active_submenu_index) ? theme_cache.font_hover_color : theme_cache.font_accelerator_color);
		}

		// Cache the item vertical offset from the first item and the height.
		items.write[i]._ofs_cache = ofs.y;
		items.write[i]._height_cache = h;

		ofs.y += h;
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

bool PopupMenu::_highlight_first_available_item(int in_from, int in_to, bool in_reversed) {
	bool highlighted = false;
	int to = in_to > -1 ? in_to : items.size();

	for (int i = in_from;
			in_reversed ? (i >= to) : (i < to);
			in_reversed ? i-- : i++) {
		if (!items[i].separator && !items[i].disabled && items[i].visible) {
			prev_mouse_over = mouse_over;
			mouse_over = i;
			play_theme_sound(theme_cache.focus_sound);
			emit_signal(CACHED_NAME("id_focused"), items[i].id);
			scroll_to_item(i);
			queue_accessibility_update();
			control->queue_redraw();
			highlighted = true;
			break;
		}
	}
	return highlighted;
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

void PopupMenu::_filter_items(const String &in_query) {
	for (PopupMenu::Item &item : items) {
		if (item.submenu) {
			item.submenu->_filter_items(in_query);
		}
	}

	for (PopupMenu::Item &item : items) {
		item.visible = true;
	}

	if (in_query.is_empty()) {
		return;
	}

	PackedStringArray search_candidates;
	search_candidates.reserve(items.size());

	Vector<int> search_candidate_to_item;
	search_candidate_to_item.reserve(items.size());

	for (int i = 0; i < items.size(); i++) {
		Item &item = items.write[i];
		item.visible = false;

		if (item.submenu) {
			for (const PopupMenu::Item &submenu_item : item.submenu->items) {
				if (submenu_item.visible) {
					item.visible = true;
					break;
				}
			}
		}

		if (!item.separator) {
			search_candidates.append(item.text);
			search_candidate_to_item.append(i);
		}
	}

	FuzzySearch fuzzy;
	fuzzy.set_max_results(search_candidates.size());
	fuzzy.set_max_misses(search_bar_fuzzy_search_max_misses);
	fuzzy.set_use_exact_tokens(!search_bar_fuzzy_search_enabled);

	for (const Ref<FuzzySearchMatch> &result : fuzzy.search_all(in_query, search_candidates)) {
		PopupMenu::Item &item = items.write[search_candidate_to_item[result->get_original_index()]];
		item.visible = true;
		if (item.submenu) {
			for (PopupMenu::Item &submenu_item : item.submenu->items) {
				submenu_item.visible = true;
			}
		}
	}
}

void PopupMenu::_close_pressed() {
	if (this_submenu_index != -1 && active_submenu_index != -1) { // Close secondary submenus on first submenu close.
		RETURN_IF_BAD_INDEX_MSG(active_submenu_index, items.size(), vformat("Invalid active_submenu_index index %d in _close_pressed.", active_submenu_index));
		items[active_submenu_index].submenu->_close_pressed();
	}
	Popup::_close_pressed();
}

void PopupMenu::_close_or_suspend() {
	if (this_submenu_index != -1) { // Is a submenu.
		PopupMenu *parent_popup = Object::cast_to<PopupMenu>(get_parent());
		RETURN_IF_NULL(parent_popup);
		Point2 mouse_pos = is_embedded() ? parent_popup->get_mouse_position() * parent_popup->get_content_scale_factor() : Point2(DisplaySystem::get_singleton()->mouse_get_position() - parent_popup->get_position());
		if (parent_popup->_get_mouse_over(mouse_pos) == this_submenu_index) {
			parent_popup->submenu_mouse_exited_ticks_msec = -1;
			parent_popup->mouse_movement_was_tested = false;
			parent_popup->close_suspended_timer->stop();
			parent_popup->close_was_suspended = false;
			parent_popup->submenu_timer->stop();
			return;
		}
		if (parent_popup->submenu_mouse_exited_ticks_msec == -1) { // ticks are reset to -1 when any open submenu is hidden.
			parent_popup->submenu_mouse_exited_ticks_msec = OS::get_singleton()->get_ticks_msec();
		}
		if (!parent_popup->close_was_suspended && parent_popup->close_suspended_timer->is_stopped()) { // Provisionally suspend submenu close until the check below after several msecs.
			parent_popup->close_suspended_timer->start();
			parent_popup->close_was_suspended = true; // Stays true until the submenu is closed so it can only be suspended once.
			parent_popup->submenu_timer->stop();
		} else if (!parent_popup->mouse_movement_was_tested && OS::get_singleton()->get_ticks_msec() - parent_popup->submenu_mouse_exited_ticks_msec > 30) {
			// Allow the mouse to move away for several msecs before calculating the relative vector to the mouse exit point out of the submenu item.
			parent_popup->mouse_movement_was_tested = true;
			if (is_embedded()) { // Correct for relative positioning of embedded subwindows.
				parent_popup->last_submenu_mouse_position += get_position() - parent_popup->get_position();
			}
			const Vector2 screen_mouse_position = mouse_pos + parent_popup->get_position();
			Vector2 mouse_relative_to_submenu_exit = mouse_pos - parent_popup->last_submenu_mouse_position;
			// If the mouse is not moving toward the submenu target line, force the submenu closed.
			if (!_is_mouse_moving_toward_submenu(mouse_relative_to_submenu_exit, parent_popup->is_active_submenu_left, screen_mouse_position, parent_popup->active_submenu_target_line)) {
				parent_popup->close_suspended_timer->stop();
				parent_popup->close_was_suspended = false;
				_close_pressed();
			}
		} else if (parent_popup->mouse_movement_was_tested && OS::get_singleton()->get_ticks_msec() - parent_popup->submenu_mouse_exited_ticks_msec > CLOSE_SUSPENDED_TIMER_DELAY * 1000) {
			_close_pressed(); // This is called when the mouse is moved off an open submenu onto an autohide area.
		}
	} else { // Is the parent popup menu.
		_close_pressed();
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

void PopupMenu::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_EXIT_STAGE: {
			if (system_menu_id != NativeMenu::INVALID_MENU_ID) {
				unbind_global_menu();
			}
			[[fallthrough]];
		}

		case NOTIFICATION_ACCESSIBILITY_INVALIDATE: {
			for (int i = 0; i < items.size(); i++) {
				items.write[i].accessibility_item_element = RID();
			}
			accessibility_scroll_element = RID();
		} break;

		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			RID ae = get_accessibility_element();
			RETURN_IF(ae.is_null());

			AccessibilitySystem::get_singleton()->update_set_role(ae, AccessibilitySystemEnums::AccessibilityRole::ROLE_MENU);

			int item_count = 0;
			for (const Item &item : items) {
				if (item.visible && !item.separator) {
					item_count++;
				}
			}
			AccessibilitySystem::get_singleton()->update_set_list_item_count(ae, item_count);

			if (accessibility_scroll_element.is_null()) {
				accessibility_scroll_element = AccessibilitySystem::get_singleton()->create_sub_element(ae, AccessibilitySystemEnums::AccessibilityRole::ROLE_CONTAINER);
			}

			Transform2D scroll_xform;
			scroll_xform.set_origin(Vector2i(0, -scroll_container->get_v_scroll_bar()->get_value()));
			AccessibilitySystem::get_singleton()->update_set_transform(accessibility_scroll_element, scroll_xform);
			AccessibilitySystem::get_singleton()->update_set_bounds(accessibility_scroll_element, Rect2(0, 0, get_size().x, scroll_container->get_v_scroll_bar()->get_max()));

			float display_width = control->get_size().width;
			Point2 ofs = scroll_container->get_global_position();

			int item_index = 0;
			bool first_visible = true;
			for (int i = 0; i < items.size(); i++) {
				const Item &item = items.write[i];

				if (item.accessibility_item_element.is_null()) {
					item.accessibility_item_element = AccessibilitySystem::get_singleton()->create_sub_element(accessibility_scroll_element, AccessibilitySystemEnums::AccessibilityRole::ROLE_MENU_ITEM);
					item.accessibility_item_dirty = true;
				}

				if (item.visible) {
					// Avoid discrepancy between min size and drawn items due to rounding.
					ofs.y += first_visible ? 0 : theme_cache.v_separation;
					first_visible = false;
				}

				Point2 item_ofs = ofs;
				item_ofs.x += item.indent * theme_cache.indent;
				float h = _get_item_height(i);

				if (item.accessibility_item_dirty || i == prev_mouse_over || i == mouse_over) {
					switch (item.checkable_type) {
						case Item::CHECKABLE_TYPE_NONE: {
							AccessibilitySystem::get_singleton()->update_set_role(item.accessibility_item_element, AccessibilitySystemEnums::AccessibilityRole::ROLE_MENU_ITEM);
						} break;
						case Item::CHECKABLE_TYPE_CHECK_BOX: {
							AccessibilitySystem::get_singleton()->update_set_role(item.accessibility_item_element, AccessibilitySystemEnums::AccessibilityRole::ROLE_MENU_ITEM_CHECK_BOX);
							AccessibilitySystem::get_singleton()->update_set_checked(item.accessibility_item_element, item.checked);
						} break;
						case Item::CHECKABLE_TYPE_RADIO_BUTTON: {
							AccessibilitySystem::get_singleton()->update_set_role(item.accessibility_item_element, AccessibilitySystemEnums::AccessibilityRole::ROLE_MENU_ITEM_RADIO);
							AccessibilitySystem::get_singleton()->update_set_checked(item.accessibility_item_element, item.checked);
						} break;
					}

					AccessibilitySystem::get_singleton()->update_add_action(item.accessibility_item_element, AccessibilitySystemEnums::AccessibilityAction::ACTION_CLICK, member_callable(this, &PopupMenu::_accessibility_action_click).bind(i));
					AccessibilitySystem::get_singleton()->update_set_list_item_index(item.accessibility_item_element, item_index);
					AccessibilitySystem::get_singleton()->update_set_list_item_level(item.accessibility_item_element, 0);
					AccessibilitySystem::get_singleton()->update_set_list_item_selected(item.accessibility_item_element, i == mouse_over);
					AccessibilitySystem::get_singleton()->update_set_name(item.accessibility_item_element, item.xl_text);
					AccessibilitySystem::get_singleton()->update_set_flag(item.accessibility_item_element, AccessibilitySystemEnums::AccessibilityFlags::FLAG_DISABLED, item.disabled);
					AccessibilitySystem::get_singleton()->update_set_flag(item.accessibility_item_element, AccessibilitySystemEnums::AccessibilityFlags::FLAG_HIDDEN, !item.visible);
					AccessibilitySystem::get_singleton()->update_set_tooltip(item.accessibility_item_element, item.tooltip);

					AccessibilitySystem::get_singleton()->update_set_bounds(item.accessibility_item_element, Rect2(item_ofs, Size2(display_width, h + theme_cache.v_separation)));

					item.accessibility_item_dirty = false;
				}

				if (item.visible) {
					ofs.y += h;

					if (!item.separator) {
						item_index++;
					}
				}
			}
			prev_mouse_over = -1;

		} break;

		case NOTIFICATION_ENTER_STAGE: {
			PopupMenu *pm = Object::cast_to<PopupMenu>(get_parent());
			if (pm) {
				// Inherit submenu's popup delay time from parent menu.
				float pm_delay = pm->get_submenu_popup_delay();
				set_submenu_popup_delay(pm_delay);
			}
			if (system_menu_id != NativeMenu::INVALID_MENU_ID) {
				bind_global_menu();
			}
		} break;

		case Control::NOTIFICATION_LAYOUT_DIRECTION_CHANGED:
		case NOTIFICATION_THEME_CHANGED: {
			search_bar->set_right_icon(get_theme_icon(CACHED_NAME("search")));
			vbox_container->add_theme_constant_override(CACHED_NAME("separation"), theme_cache.search_bar_separation);

			panel->add_theme_style_override(SCENE_NAME(panel), theme_cache.panel_style);

			if (is_visible()) {
				_update_shadow_offsets();
			}

#ifdef TOOLS_ENABLED
			update_configuration_warnings();
#endif

			[[fallthrough]];
		}
		case NOTIFICATION_TRANSLATION_CHANGED: {
			NativeMenu *nmenu = NativeMenu::get_singleton();
			bool is_global = global_menu.is_valid();
			if (is_global) {
				nmenu->set_interface_direction(global_menu, control->is_layout_rtl());
			}
			for (int i = 0; i < items.size(); i++) {
				Item &item = items.write[i];
				item.xl_text = _atr(i, item.text);
				item.dirty = true;
				if (is_global) {
					nmenu->set_item_text(global_menu, i, item.xl_text);
				}
				item.accessibility_item_dirty = true;
				_shape_item(i);
				queue_accessibility_update();
			}

			child_controls_changed();
			_menu_changed();
			control->queue_redraw();
		} break;

		case NOTIFICATION_WM_MOUSE_ENTER: {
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
			if (is_visible()) {
				const Vector2i offsets = Vector2i(panel->get_offset(SIDE_LEFT) - panel->get_offset(SIDE_RIGHT), panel->get_offset(SIDE_TOP) - panel->get_offset(SIDE_BOTTOM));
				// Check if the size actually changed.
				if (pre_popup_rect.size + offsets != get_size()) {
					// Play safe, and stick with the new size.
					pre_popup_rect = Rect2i();
				}
			}
		} break;

		case NOTIFICATION_POST_POPUP: {
			popup_time_msec = OS::get_singleton()->get_ticks_msec();
			initial_button_mask = Input::get_singleton()->get_mouse_button_mask();
			during_grabbed_click = (bool)initial_button_mask;
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			Input *input = Input::get_singleton();

			if (joypad_event_process && has_focus_or_active_popup()) {
				if (input->is_action_just_released("ui_up") || input->is_action_just_released("ui_down")) {
					gamepad_event_delay_ms = DEFAULT_GAMEPAD_EVENT_DELAY_MS;
					set_internal_frame_enabled(false);
					return;
				}

				gamepad_event_delay_ms -= get_frame_delta();
				if (gamepad_event_delay_ms <= 0) {
					if (input->is_action_pressed("ui_down")) {
						gamepad_event_delay_ms = GAMEPAD_EVENT_REPEAT_RATE_MS + gamepad_event_delay_ms;
						int search_from = mouse_over + 1;
						if (search_from >= items.size()) {
							search_from = 0;
						}

						bool match_found = false;
						for (int i = search_from; i < items.size(); i++) {
							if (!items[i].separator && !items[i].disabled && items[i].visible) {
								mouse_over = i;
								play_theme_sound(theme_cache.focus_sound);
								emit_signal(CACHED_NAME("id_focused"), items[i].id);
								scroll_to_item(i);
								control->queue_redraw();
								match_found = true;
								break;
							}
						}

						if (!match_found) {
							// If the last item is not selectable, try re-searching from the start.
							for (int i = 0; i < search_from; i++) {
								if (!items[i].separator && !items[i].disabled && items[i].visible) {
									mouse_over = i;
									play_theme_sound(theme_cache.focus_sound);
									emit_signal(CACHED_NAME("id_focused"), items[i].id);
									scroll_to_item(i);
									control->queue_redraw();
									break;
								}
							}
						}
					}

					if (input->is_action_pressed("ui_up")) {
						gamepad_event_delay_ms = GAMEPAD_EVENT_REPEAT_RATE_MS + gamepad_event_delay_ms;
						int search_from = mouse_over - 1;
						if (search_from < 0) {
							search_from = items.size() - 1;
						}

						bool match_found = false;
						for (int i = search_from; i >= 0; i--) {
							if (!items[i].separator && !items[i].disabled && items[i].visible) {
								mouse_over = i;
								play_theme_sound(theme_cache.focus_sound);
								emit_signal(CACHED_NAME("id_focused"), items[i].id);
								scroll_to_item(i);
								control->queue_redraw();
								match_found = true;
								break;
							}
						}

						if (!match_found) {
							// If the first item is not selectable, try re-searching from the end.
							for (int i = items.size() - 1; i >= search_from; i--) {
								if (!items[i].separator && !items[i].disabled && items[i].visible) {
									mouse_over = i;
									play_theme_sound(theme_cache.focus_sound);
									emit_signal(CACHED_NAME("id_focused"), items[i].id);
									scroll_to_item(i);
									control->queue_redraw();
									break;
								}
							}
						}
					}
				}
			}

			// Only used when using operating system windows, and only on submenus.
			if (!activated_by_keyboard && !is_embedded() && autohide_areas.size() && this_submenu_index != -1) {
				PopupMenu *parent_popup = Object::cast_to<PopupMenu>(get_parent());
				RETURN_IF_NULL(parent_popup);
				const float win_scale = get_content_scale_factor();
				Point2 mouse_pos = DisplaySystem::get_singleton()->mouse_get_position() - get_position();
				Point2 areas_mouse_pos = mouse_pos - parent_popup->panel_offset_start;
				for (const Rect2 &E : autohide_areas) {
					if (!Rect2(Point2(), control->get_size() * win_scale).has_point(areas_mouse_pos) && E.has_point(areas_mouse_pos)) {
						_close_or_suspend();
						return;
					}
				}
			}
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (!is_visible()) {
				this_submenu_index = -1;

				if (!search_bar->get_text().is_empty()) {
					search_bar->clear();
					_search_bar_text_changed("");
				}

				if (is_embedded()) {
					LineEdit *parent_search_bar = Object::cast_to<LineEdit>(get_parent());
					if (parent_search_bar && parent_search_bar->is_visible()) {
						Window *window_parent = Object::cast_to<Window>(parent_search_bar->get_viewport());
						if (window_parent) {
							window_parent->grab_focus();
						}
					}
				}

				if (mouse_over >= 0) {
					prev_mouse_over = mouse_over;
					mouse_over = -1;
					queue_accessibility_update();
					control->queue_redraw();
				}

				for (int i = 0; i < items.size(); i++) {
					if (!items[i].submenu) {
						continue;
					}
					items[i].submenu->hide();
				}

				set_internal_frame_enabled(false);

				// Remove the extra space used by the shadows, so they can be ignored when the popup is hidden.
				panel->set_offsets_preset(Control::PRESET_FULL_RECT, Control::PRESET_MODE_MINSIZE, 0);

				if (pre_popup_rect != Rect2i()) {
					set_position(pre_popup_rect.position);
					set_size(pre_popup_rect.size);

					pre_popup_rect = Rect2i();
				}
			} else {
				if (!is_embedded()) {
					joypad_event_process = false;
					set_internal_frame_enabled(true);
				}

				// The popup was made visible directly (without `popup_*()`), so just update the offsets without touching the rect.
				if (pre_popup_rect == Rect2i()) {
					_update_shadow_offsets();
				}
			}
		} break;
	}
}

/* Methods to add items with or without icon, checkbox, shortcut.
 * Be sure to keep them in sync when adding new properties in the Item struct.
 */

#define ITEM_SETUP_WITH_ACCEL(in_label, in_id_arg, in_accel) \
	item.text = in_label; \
	item.xl_text = atr(in_label); \
	item.id = in_id_arg == -1 ? items.size() : in_id_arg; \
	item.accel = in_accel;

void PopupMenu::add_item(const String &in_label, int in_id_arg, Key in_accel) {
	Item item;
	ITEM_SETUP_WITH_ACCEL(in_label, in_id_arg, in_accel);
	items.push_back(item);

	if (global_menu.is_valid()) {
		NativeMenu *nmenu = NativeMenu::get_singleton();
		int index = nmenu->add_item(global_menu, item.xl_text, member_callable(this, &PopupMenu::activate_item), Callable(), items.size() - 1);
		if (item.accel != Key::NONE) {
			nmenu->set_item_accelerator(global_menu, index, item.accel);
		}
	}

	_shape_item(items.size() - 1);
	queue_accessibility_update();
	control->queue_redraw();

	child_controls_changed();
	notify_property_list_changed();
	_menu_changed();
}

void PopupMenu::add_icon_item(const Ref<Texture2D> &in_icon, const String &in_label, int in_id_arg, Key in_accel) {
	Item item;
	ITEM_SETUP_WITH_ACCEL(in_label, in_id_arg, in_accel);
	item.icon = in_icon;
	items.push_back(item);

	if (global_menu.is_valid()) {
		NativeMenu *nmenu = NativeMenu::get_singleton();
		int index = nmenu->add_item(global_menu, item.xl_text, member_callable(this, &PopupMenu::activate_item), Callable(), items.size() - 1);
		if (item.accel != Key::NONE) {
			nmenu->set_item_accelerator(global_menu, index, item.accel);
		}
		nmenu->set_item_icon(global_menu, index, item.icon);
	}

	_shape_item(items.size() - 1);
	queue_accessibility_update();
	control->queue_redraw();

	child_controls_changed();
	notify_property_list_changed();
	_menu_changed();
}

void PopupMenu::add_check_item(const String &in_label, int in_id_arg, Key in_accel) {
	Item item;
	ITEM_SETUP_WITH_ACCEL(in_label, in_id_arg, in_accel);
	item.checkable_type = Item::CHECKABLE_TYPE_CHECK_BOX;
	items.push_back(item);

	if (global_menu.is_valid()) {
		NativeMenu *nmenu = NativeMenu::get_singleton();
		int index = nmenu->add_item(global_menu, item.xl_text, member_callable(this, &PopupMenu::activate_item), Callable(), items.size() - 1);
		if (item.accel != Key::NONE) {
			nmenu->set_item_accelerator(global_menu, index, item.accel);
		}
		nmenu->set_item_checkable(global_menu, index, true);
	}

	_shape_item(items.size() - 1);
	queue_accessibility_update();
	control->queue_redraw();

	child_controls_changed();
	notify_property_list_changed();
	_menu_changed();
}

void PopupMenu::add_icon_check_item(const Ref<Texture2D> &in_icon, const String &in_label, int in_id_arg, Key in_accel) {
	Item item;
	ITEM_SETUP_WITH_ACCEL(in_label, in_id_arg, in_accel);
	item.icon = in_icon;
	item.checkable_type = Item::CHECKABLE_TYPE_CHECK_BOX;
	items.push_back(item);

	if (global_menu.is_valid()) {
		NativeMenu *nmenu = NativeMenu::get_singleton();
		int index = nmenu->add_item(global_menu, item.xl_text, member_callable(this, &PopupMenu::activate_item), Callable(), items.size() - 1);
		if (item.accel != Key::NONE) {
			nmenu->set_item_accelerator(global_menu, index, item.accel);
		}
		nmenu->set_item_icon(global_menu, index, item.icon);
		nmenu->set_item_checkable(global_menu, index, true);
	}

	_shape_item(items.size() - 1);
	queue_accessibility_update();
	control->queue_redraw();

	child_controls_changed();
	notify_property_list_changed();
	_menu_changed();
}

void PopupMenu::add_radio_check_item(const String &in_label, int in_id_arg, Key in_accel) {
	Item item;
	ITEM_SETUP_WITH_ACCEL(in_label, in_id_arg, in_accel);
	item.checkable_type = Item::CHECKABLE_TYPE_RADIO_BUTTON;
	items.push_back(item);

	if (global_menu.is_valid()) {
		NativeMenu *nmenu = NativeMenu::get_singleton();
		int index = nmenu->add_item(global_menu, item.xl_text, member_callable(this, &PopupMenu::activate_item), Callable(), items.size() - 1);
		if (item.accel != Key::NONE) {
			nmenu->set_item_accelerator(global_menu, index, item.accel);
		}
		nmenu->set_item_radio_checkable(global_menu, index, true);
	}

	_shape_item(items.size() - 1);
	queue_accessibility_update();
	control->queue_redraw();

	child_controls_changed();
	notify_property_list_changed();
	_menu_changed();
}

void PopupMenu::add_icon_radio_check_item(const Ref<Texture2D> &in_icon, const String &in_label, int in_id_arg, Key in_accel) {
	Item item;
	ITEM_SETUP_WITH_ACCEL(in_label, in_id_arg, in_accel);
	item.icon = in_icon;
	item.checkable_type = Item::CHECKABLE_TYPE_RADIO_BUTTON;
	items.push_back(item);

	if (global_menu.is_valid()) {
		NativeMenu *nmenu = NativeMenu::get_singleton();
		int index = nmenu->add_item(global_menu, item.xl_text, member_callable(this, &PopupMenu::activate_item), Callable(), items.size() - 1);
		if (item.accel != Key::NONE) {
			nmenu->set_item_accelerator(global_menu, index, item.accel);
		}
		nmenu->set_item_icon(global_menu, index, item.icon);
		nmenu->set_item_radio_checkable(global_menu, index, true);
	}

	_shape_item(items.size() - 1);
	queue_accessibility_update();
	control->queue_redraw();

	child_controls_changed();
	notify_property_list_changed();
	_menu_changed();
}

void PopupMenu::add_multistate_item(const String &in_label, int in_max_states, int in_default_state, int in_id_arg, Key in_accel) {
	Item item;
	ITEM_SETUP_WITH_ACCEL(in_label, in_id_arg, in_accel);
	item.max_states = in_max_states;
	item.state = in_default_state;
	items.push_back(item);

	if (global_menu.is_valid()) {
		NativeMenu *nmenu = NativeMenu::get_singleton();
		int index = nmenu->add_item(global_menu, item.xl_text, member_callable(this, &PopupMenu::activate_item), Callable(), items.size() - 1);
		if (item.accel != Key::NONE) {
			nmenu->set_item_accelerator(global_menu, index, item.accel);
		}
		nmenu->set_item_max_states(global_menu, index, item.max_states);
		nmenu->set_item_state(global_menu, index, item.state);
	}

	_shape_item(items.size() - 1);
	queue_accessibility_update();
	control->queue_redraw();

	child_controls_changed();
	_menu_changed();
	notify_property_list_changed();
}

#define ITEM_SETUP_WITH_SHORTCUT(in_shortcut, in_id_arg, in_global, in_allow_echo) \
	RETURN_IF_MSG(in_shortcut.is_null(), "Cannot add item with invalid Shortcut."); \
	_ref_shortcut(in_shortcut); \
	item.text = in_shortcut->get_name(); \
	item.xl_text = atr(item.text); \
	item.id = in_id_arg == -1 ? items.size() : in_id_arg; \
	item.shortcut = in_shortcut; \
	item.shortcut_is_global = in_global; \
	item.allow_echo = in_allow_echo;

void PopupMenu::add_shortcut(const Ref<Shortcut> &in_shortcut, int in_id_arg, bool in_global, bool in_allow_echo) {
	Item item;
	ITEM_SETUP_WITH_SHORTCUT(in_shortcut, in_id_arg, in_global, in_allow_echo);
	items.push_back(item);

	if (global_menu.is_valid()) {
		NativeMenu *nmenu = NativeMenu::get_singleton();
		int index = nmenu->add_item(global_menu, item.xl_text, member_callable(this, &PopupMenu::activate_item), in_global ? member_callable(this, &PopupMenu::activate_item) : Callable(), items.size() - 1);
		if (!item.shortcut_is_disabled && item.shortcut.is_valid() && item.shortcut->has_valid_event()) {
			Array events = item.shortcut->get_events();
			for (int j = 0; j < events.size(); j++) {
				Ref<InputEventKey> ie = events[j];
				if (ie.is_valid() && _set_item_accelerator(index, ie)) {
					break;
				}
			}
		}
	}

	_shape_item(items.size() - 1);
	queue_accessibility_update();
	control->queue_redraw();

	child_controls_changed();
	notify_property_list_changed();
	_menu_changed();
}

void PopupMenu::add_icon_shortcut(const Ref<Texture2D> &in_icon, const Ref<Shortcut> &in_shortcut, int in_id_arg, bool in_global, bool in_allow_echo) {
	Item item;
	ITEM_SETUP_WITH_SHORTCUT(in_shortcut, in_id_arg, in_global, in_allow_echo);
	item.icon = in_icon;
	items.push_back(item);

	if (global_menu.is_valid()) {
		NativeMenu *nmenu = NativeMenu::get_singleton();
		int index = nmenu->add_item(global_menu, item.xl_text, member_callable(this, &PopupMenu::activate_item), in_global ? member_callable(this, &PopupMenu::activate_item) : Callable(), items.size() - 1);
		if (!item.shortcut_is_disabled && item.shortcut.is_valid() && item.shortcut->has_valid_event()) {
			Array events = item.shortcut->get_events();
			for (int j = 0; j < events.size(); j++) {
				Ref<InputEventKey> ie = events[j];
				if (ie.is_valid() && _set_item_accelerator(index, ie)) {
					break;
				}
			}
		}
		nmenu->set_item_icon(global_menu, index, item.icon);
	}

	_shape_item(items.size() - 1);
	queue_accessibility_update();
	control->queue_redraw();

	child_controls_changed();
	notify_property_list_changed();
	_menu_changed();
}

void PopupMenu::add_check_shortcut(const Ref<Shortcut> &in_shortcut, int in_id_arg, bool in_global) {
	Item item;
	ITEM_SETUP_WITH_SHORTCUT(in_shortcut, in_id_arg, in_global, false); // Echo for check shortcuts doesn't make sense.
	item.checkable_type = Item::CHECKABLE_TYPE_CHECK_BOX;
	items.push_back(item);

	if (global_menu.is_valid()) {
		NativeMenu *nmenu = NativeMenu::get_singleton();
		int index = nmenu->add_item(global_menu, item.xl_text, member_callable(this, &PopupMenu::activate_item), in_global ? member_callable(this, &PopupMenu::activate_item) : Callable(), items.size() - 1);
		if (!item.shortcut_is_disabled && item.shortcut.is_valid() && item.shortcut->has_valid_event()) {
			Array events = item.shortcut->get_events();
			for (int j = 0; j < events.size(); j++) {
				Ref<InputEventKey> ie = events[j];
				if (ie.is_valid() && _set_item_accelerator(index, ie)) {
					break;
				}
			}
		}
		nmenu->set_item_checkable(global_menu, index, true);
	}

	_shape_item(items.size() - 1);
	queue_accessibility_update();
	control->queue_redraw();

	child_controls_changed();
	notify_property_list_changed();
	_menu_changed();
}

void PopupMenu::add_icon_check_shortcut(const Ref<Texture2D> &in_icon, const Ref<Shortcut> &in_shortcut, int in_id_arg, bool in_global) {
	Item item;
	ITEM_SETUP_WITH_SHORTCUT(in_shortcut, in_id_arg, in_global, false);
	item.icon = in_icon;
	item.checkable_type = Item::CHECKABLE_TYPE_CHECK_BOX;
	items.push_back(item);

	if (global_menu.is_valid()) {
		NativeMenu *nmenu = NativeMenu::get_singleton();
		int index = nmenu->add_item(global_menu, item.xl_text, member_callable(this, &PopupMenu::activate_item), in_global ? member_callable(this, &PopupMenu::activate_item) : Callable(), items.size() - 1);
		if (!item.shortcut_is_disabled && item.shortcut.is_valid() && item.shortcut->has_valid_event()) {
			Array events = item.shortcut->get_events();
			for (int j = 0; j < events.size(); j++) {
				Ref<InputEventKey> ie = events[j];
				if (ie.is_valid() && _set_item_accelerator(index, ie)) {
					break;
				}
			}
		}
		nmenu->set_item_icon(global_menu, index, item.icon);
		nmenu->set_item_checkable(global_menu, index, true);
	}

	_shape_item(items.size() - 1);
	queue_accessibility_update();
	control->queue_redraw();

	child_controls_changed();
	notify_property_list_changed();
	_menu_changed();
}

void PopupMenu::add_radio_check_shortcut(const Ref<Shortcut> &in_shortcut, int in_id_arg, bool in_global) {
	Item item;
	ITEM_SETUP_WITH_SHORTCUT(in_shortcut, in_id_arg, in_global, false);
	item.checkable_type = Item::CHECKABLE_TYPE_RADIO_BUTTON;
	items.push_back(item);

	if (global_menu.is_valid()) {
		NativeMenu *nmenu = NativeMenu::get_singleton();
		int index = nmenu->add_item(global_menu, item.xl_text, member_callable(this, &PopupMenu::activate_item), in_global ? member_callable(this, &PopupMenu::activate_item) : Callable(), items.size() - 1);
		if (!item.shortcut_is_disabled && item.shortcut.is_valid() && item.shortcut->has_valid_event()) {
			Array events = item.shortcut->get_events();
			for (int j = 0; j < events.size(); j++) {
				Ref<InputEventKey> ie = events[j];
				if (ie.is_valid() && _set_item_accelerator(index, ie)) {
					break;
				}
			}
		}
		nmenu->set_item_radio_checkable(global_menu, index, true);
	}

	_shape_item(items.size() - 1);
	queue_accessibility_update();
	control->queue_redraw();

	child_controls_changed();
	notify_property_list_changed();
	_menu_changed();
}

void PopupMenu::add_icon_radio_check_shortcut(const Ref<Texture2D> &in_icon, const Ref<Shortcut> &in_shortcut, int in_id_arg, bool in_global) {
	Item item;
	ITEM_SETUP_WITH_SHORTCUT(in_shortcut, in_id_arg, in_global, false);
	item.icon = in_icon;
	item.checkable_type = Item::CHECKABLE_TYPE_RADIO_BUTTON;
	items.push_back(item);

	if (global_menu.is_valid()) {
		NativeMenu *nmenu = NativeMenu::get_singleton();
		int index = nmenu->add_item(global_menu, item.xl_text, member_callable(this, &PopupMenu::activate_item), in_global ? member_callable(this, &PopupMenu::activate_item) : Callable(), items.size() - 1);
		if (!item.shortcut_is_disabled && item.shortcut.is_valid() && item.shortcut->has_valid_event()) {
			Array events = item.shortcut->get_events();
			for (int j = 0; j < events.size(); j++) {
				Ref<InputEventKey> ie = events[j];
				if (ie.is_valid() && _set_item_accelerator(index, ie)) {
					break;
				}
			}
		}
		nmenu->set_item_icon(global_menu, index, item.icon);
		nmenu->set_item_radio_checkable(global_menu, index, true);
	}

	_shape_item(items.size() - 1);
	queue_accessibility_update();
	control->queue_redraw();

	child_controls_changed();
	notify_property_list_changed();
	_menu_changed();
}

void PopupMenu::add_submenu_entity_item(const String &in_label, PopupMenu *in_submenu, int in_id_arg) {
	RETURN_IF_NULL(in_submenu);

	if (in_submenu->get_parent() != this) {
		RETURN_IF_MSG(in_submenu->get_parent() != nullptr, vformat("The submenu \"%s\" already has a different parent.", in_submenu->get_name()));
		add_child(in_submenu);
	}

	Item item;
	item.text = in_label;
	item.xl_text = atr(in_label);
	item.id = in_id_arg == -1 ? items.size() : in_id_arg;
	item.accessibility_item_dirty = true;
	item.submenu = in_submenu;
	items.push_back(item);

	if (global_menu.is_valid()) {
		NativeMenu *nmenu = NativeMenu::get_singleton();
		int index = nmenu->add_item(global_menu, item.xl_text, member_callable(this, &PopupMenu::activate_item), Callable(), items.size() - 1);
		RID submenu_rid = in_submenu->bind_global_menu();
		nmenu->set_item_submenu(global_menu, index, submenu_rid);
		items.write[index].submenu_bound = true;
	} else if (!in_submenu->is_connected("popup_hide", member_callable(this, &PopupMenu::_submenu_hidden))) {
		in_submenu->connect("popup_hide", member_callable(this, &PopupMenu::_submenu_hidden));
	}

	_shape_item(items.size() - 1);
	queue_accessibility_update();
	control->queue_redraw();

	child_controls_changed();
	notify_property_list_changed();
	_menu_changed();
}

#undef ITEM_SETUP_WITH_ACCEL
#undef ITEM_SETUP_WITH_SHORTCUT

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

bool PopupMenu::activate_item_by_event(const Ref<InputEvent> &in_event, bool in_for_global_only) {
	RETURN_VALUE_IF(in_event.is_null(), false);
	Key code = Key::NONE;
	Ref<InputEventKey> k = in_event;

	if (k.is_valid()) {
		code = k->get_keycode();
		if (code == Key::NONE) {
			code = (Key)k->get_unicode();
		}
		if (k->is_ctrl_pressed()) {
			code |= KeyModifierMask::CTRL;
		}
		if (k->is_alt_pressed()) {
			code |= KeyModifierMask::ALT;
		}
		if (k->is_meta_pressed()) {
			code |= KeyModifierMask::META;
		}
		if (k->is_shift_pressed()) {
			code |= KeyModifierMask::SHIFT;
		}
	}

	for (int i = 0; i < items.size(); i++) {
		if (is_item_disabled(i) || items[i].shortcut_is_disabled || (!items[i].allow_echo && in_event->is_echo())) {
			continue;
		}

		if (items[i].shortcut.is_valid() && items[i].shortcut->matches_event(in_event) && (items[i].shortcut_is_global || !in_for_global_only)) {
			activate_item(i);
			return true;
		}

		if (code != Key::NONE && items[i].accel == code) {
			activate_item(i);
			return true;
		}

		if (items[i].submenu) {
			if (items[i].submenu->activate_item_by_event(in_event, in_for_global_only)) {
				return true;
			}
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

void PopupMenu::activate_item(int in_idx_arg) {
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());
	RETURN_IF(items[in_idx_arg].separator);
	int id = items[in_idx_arg].id >= 0 ? items[in_idx_arg].id : in_idx_arg;

	//hide all parent PopupMenus
	Entity *next = get_parent();
	PopupMenu *pop = Object::cast_to<PopupMenu>(next);
	while (pop) {
		// We close all parents that are chained together,
		// with hide_on_item_selection enabled

		if (items[in_idx_arg].checkable_type) {
			if (!hide_on_checkable_item_selection || !pop->is_hide_on_checkable_item_selection()) {
				break;
			}
		} else if (0 < items[in_idx_arg].max_states) {
			if (!hide_on_multistate_item_selection || !pop->is_hide_on_multistate_item_selection()) {
				break;
			}
		} else if (!hide_on_item_selection || !pop->is_hide_on_item_selection()) {
			break;
		}

		pop->hide();
		next = next->get_parent();
		pop = Object::cast_to<PopupMenu>(next);
	}

	// Hides popup by default; unless otherwise specified
	// by using set_hide_on_item_selection and set_hide_on_checkable_item_selection

	bool need_hide = true;

	if (items[in_idx_arg].checkable_type) {
		if (!hide_on_checkable_item_selection) {
			need_hide = false;
		}
	} else if (0 < items[in_idx_arg].max_states) {
		if (!hide_on_multistate_item_selection) {
			need_hide = false;
		}
	} else if (!hide_on_item_selection) {
		need_hide = false;
	}

	if (need_hide) {
		hide();
	}

	emit_signal(SCENE_NAME(id_pressed), id);
	emit_signal(CACHED_NAME("index_pressed"), in_idx_arg);
}

void PopupMenu::remove_item(int in_idx_arg) {
	RETURN_IF_BAD_INDEX(in_idx_arg, items.size());

	if (items[in_idx_arg].accessibility_item_element.is_valid()) {
		AccessibilitySystem::get_singleton()->free_element(items.write[in_idx_arg].accessibility_item_element);
		items.write[in_idx_arg].accessibility_item_element = RID();
	}
	if (items[in_idx_arg].shortcut.is_valid()) {
		_unref_shortcut(items[in_idx_arg].shortcut);
	}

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

void PopupMenu::clear(bool in_free_submenus) {
	for (Item &I : items) {
		if (I.accessibility_item_element.is_valid()) {
			AccessibilitySystem::get_singleton()->free_element(I.accessibility_item_element);
			I.accessibility_item_element = RID();
		}
		if (I.shortcut.is_valid()) {
			_unref_shortcut(I.shortcut);
		}

		if (in_free_submenus && I.submenu) {
			remove_child(I.submenu);
			I.submenu->queue_destroy();
		}
	}

	if (global_menu.is_valid()) {
		NativeMenu *nmenu = NativeMenu::get_singleton();
		for (int i = items.size() - 1; i >= 0; i--) {
			Item &item = items.write[i];
			if (item.submenu) {
				item.submenu->unbind_global_menu();
				item.submenu_bound = false;
			}
			nmenu->remove_item(global_menu, i);
		}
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
		if (global_menu.is_valid() && !item.separator) {
			NativeMenu *nmenu = NativeMenu::get_singleton();
			nmenu->set_item_accelerator(global_menu, i, Key::NONE);
			if (!item.shortcut_is_disabled && item.shortcut.is_valid() && item.shortcut->has_valid_event()) {
				Array events = item.shortcut->get_events();
				for (const Variant &v : events) {
					Ref<InputEventKey> ie = v;
					if (ie.is_valid() && _set_item_accelerator(i, ie)) {
						break;
					}
				}
				if (item.shortcut_is_global) {
					nmenu->set_item_key_callback(global_menu, i, member_callable(this, &PopupMenu::activate_item));
				} else {
					nmenu->set_item_key_callback(global_menu, i, Callable());
				}
			}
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

void PopupMenu::_pre_popup(const Size2i &in_size_arg) {
	real_t popup_scale = 1.0;
	bool scale_with_parent = true;
	Entity *parent_node = get_parent();

	// Use parent GraphEdit content scale to avoid too tiny or too big menus when using GraphEdit zoom, applied only if menu is a child of GraphElement.
	{
		Entity *p = parent_node;
		while (p) {
			GraphElement *gelement = Object::cast_to<GraphElement>(p);
			if (gelement) {
				scale_with_parent = gelement->is_scaling_menus();
				if (!scale_with_parent) {
					parent_node = nullptr;
					p = gelement->get_parent();
					while (p) {
						GraphEdit *gedit = Object::cast_to<GraphEdit>(p);
						if (gedit) {
							parent_node = gedit;
							break;
						}
						p = p->get_parent();
					}
				}
				break;
			}
			p = p->get_parent();
		}
	}

	Viewport *vp = get_parent_viewport();
	if (vp && parent_node) {
		Size2 scale = is_embedded() ? vp->get_popup_base_transform().get_scale() : vp->get_popup_base_transform_native().get_scale();
		CanvasItem *c = Object::cast_to<CanvasItem>(parent_node);
		if (c) {
			scale *= c->get_global_transform_with_canvas().get_scale();
		}
		popup_scale = MIN(scale.x, scale.y);
	}

	set_content_scale_factor(popup_scale);
	if (is_wrapping_controls()) {
		if (scale_with_parent) {
			set_size(in_size_arg);
		}
		Size2 minsize = get_contents_minimum_size() * popup_scale;
		Size2 maxsize = get_max_size();
		if (maxsize.height > 0) {
			minsize.height = MIN(minsize.height, maxsize.height);
		}
		if (maxsize.width > 0) {
			minsize.width = MIN(minsize.width, maxsize.width);
		}
		minsize.height = Math::ceil(minsize.height); // Ensures enough height at fractional content scales to prevent the v_scroll_bar from showing.
		set_min_size(minsize); // `height` is truncated here by the cast to Size2i for Window.min_size.
		Size2i sz = get_size(); // Shrinkwraps to min size.
		set_size(Vector2i(shrink_width ? 0 : sz.x, shrink_height ? 0 : sz.y));
	}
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
