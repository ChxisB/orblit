/**************************************************************************/
/*  menu_bar.cpp                                                          */

#include "menu_bar.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/stage/window.h"
#include "scene/theme/theme_db.h"
#include "systems/display/accessibility_system.h"

void MenuBar::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());
	if (is_native_menu()) {
		// Handled by OS.
		return;
	}

	MutexLock lock(mutex);
	if (in_event->is_action("ui_left", true) && in_event->is_pressed()) {
		int new_sel = selected_menu;
		int old_sel = (selected_menu < 0) ? 0 : selected_menu;
		do {
			new_sel--;
			if (new_sel < 0) {
				new_sel = menu_cache.size() - 1;
			}
			if (old_sel == new_sel) {
				return;
			}
		} while (menu_cache[new_sel].hidden || menu_cache[new_sel].disabled);

		if (selected_menu != new_sel) {
			selected_menu = new_sel;
			focused_menu = selected_menu;
			if (active_menu >= 0) {
				get_menu_popup(active_menu)->hide();
			}
			_open_popup(selected_menu, true);
		}
		return;
	} else if (in_event->is_action("ui_right", true) && in_event->is_pressed()) {
		int new_sel = selected_menu;
		int old_sel = (selected_menu < 0) ? menu_cache.size() - 1 : selected_menu;
		do {
			new_sel++;
			if (new_sel >= menu_cache.size()) {
				new_sel = 0;
			}
			if (old_sel == new_sel) {
				return;
			}
		} while (menu_cache[new_sel].hidden || menu_cache[new_sel].disabled);

		if (selected_menu != new_sel) {
			selected_menu = new_sel;
			focused_menu = selected_menu;
			if (active_menu >= 0) {
				get_menu_popup(active_menu)->hide();
			}
			_open_popup(selected_menu, true);
		}
		return;
	} else if (in_event->is_action("ui_accept", true) && in_event->is_pressed()) {
		if (focused_menu == -1) {
			focused_menu = 0;
		}
		selected_menu = focused_menu;
		if (active_menu >= 0) {
			get_menu_popup(active_menu)->hide();
		}
		_open_popup(selected_menu, true);
	}

	Ref<InputEventMouseMotion> mm = in_event;
	if (mm.is_valid()) {
		int old_sel = selected_menu;
		focused_menu = _get_index_at_point(mm->get_position());
		if (focused_menu >= 0) {
			selected_menu = focused_menu;
		}
		if (selected_menu != old_sel) {
			queue_redraw();
		}
	}

	int event_device_id = in_event->get_device();
	Ref<InputEventMouseButton> mb = in_event;
	if (mb.is_valid() && event_device_id != InputEvent::DEVICE_ID_EMULATION) {
		if (mb->is_pressed() && (mb->get_button_index() == MouseButton::LEFT || mb->get_button_index() == MouseButton::RIGHT)) {
			int index = _get_index_at_point(mb->get_position());
			if (index >= 0) {
				_open_popup(index);
			}
		}
	}

	Ref<InputEventScreenTouch> touch = in_event;
	if (touch.is_valid() && event_device_id != InputEvent::DEVICE_ID_EMULATION) {
		if (touch->is_released()) {
			int index = _get_index_at_point(touch->get_position());
			if (index >= 0) {
				_open_popup(index);
			}
		}
	}
}

void MenuBar::_place_popup(int in_index) {
	PopupMenu *pm = get_menu_popup(in_index);

	Rect2 item_rect = _get_menu_item_rect(in_index);
	item_rect.position *= get_screen_transform().get_scale();
	item_rect.size *= get_screen_transform().get_scale();

	Rect2 rect = get_screen_rect();
	rect.position.x += item_rect.position.x;
	rect.position.y += rect.size.height;
	if (get_viewport()->is_embedding_subwindows() && pm->get_force_native()) {
		Transform2D xform = get_viewport()->get_popup_base_transform_native();
		rect = xform.xform(rect);
	}

	pm->set_size(Size2(item_rect.size.x, 0));
	if (is_layout_rtl()) {
		rect.position.x += item_rect.size.x - pm->get_size().width;
	}
	pm->set_position(rect.position);
}

void MenuBar::_open_popup(int in_index, bool in_focus_item) {
	RETURN_IF_BAD_INDEX(in_index, menu_cache.size());

	PopupMenu *pm = get_menu_popup(in_index);
	if (pm->is_visible()) {
		pm->hide();
		return;
	}

	active_menu = in_index;

	_place_popup(in_index);
	pm->popup();

	if (in_focus_item) {
		for (int i = 0; i < pm->get_item_count(); i++) {
			if (!pm->is_item_disabled(i)) {
				pm->set_focused_item(i);
				break;
			}
		}
	}

	queue_redraw();
}

void MenuBar::shortcut_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	if (disable_shortcuts) {
		return;
	}

	if (in_event->is_pressed() && (Object::cast_to<InputEventKey>(in_event.ptr()) || Object::cast_to<InputEventJoypadButton>(in_event.ptr()) || Object::cast_to<InputEventAction>(*in_event) || Object::cast_to<InputEventShortcut>(*in_event))) {
		if (!get_parent() || !is_visible_in_stage()) {
			return;
		}

		Vector<PopupMenu *> popups = _get_popups();
		for (int i = 0; i < popups.size(); i++) {
			if (menu_cache[i].hidden || menu_cache[i].disabled) {
				continue;
			}
			if (popups[i]->activate_item_by_event(in_event, false)) {
				accept_event();
				return;
			}
		}
	}
}

void MenuBar::_popup_visibility_changed(bool in_visible) {
	if (!in_visible) {
		active_menu = -1;
		focused_menu = -1;
		set_internal_frame_enabled(false);
		queue_redraw();
		return;
	}

	if (switch_on_hover) {
		set_internal_frame_enabled(true);
	}
}

bool MenuBar::is_native_menu() const {
#ifdef TOOLS_ENABLED
	if (is_part_of_edited_scene()) {
		return false;
	}
#endif

	return (NativeMenu::get_singleton()->has_feature(NativeMenu::FEATURE_GLOBAL_MENU) && prefer_native);
}

void MenuBar::bind_global_menu() {
#ifdef TOOLS_ENABLED
	if (is_part_of_edited_scene()) {
		return;
	}
#endif
	if (!NativeMenu::get_singleton()->has_feature(NativeMenu::FEATURE_GLOBAL_MENU)) {
		return;
	}

	if (!global_menu_tag.is_empty()) {
		return; // Already bound.
	}

	NativeMenu *nmenu = NativeMenu::get_singleton();
	RID main_menu = nmenu->get_system_menu(NativeMenu::MAIN_MENU_ID);

	global_menu_tag = "__MenuBar#" + itos(get_instance_id());

	int global_start_idx = -1;
	int count = nmenu->get_item_count(main_menu);
	String prev_tag;
	if (start_index >= 0) {
		for (int i = 0; i < count; i++) {
			String tag = nmenu->get_item_tag(main_menu, i).operator String().get_slicec('#', 1);
			if (!tag.is_empty() && tag != prev_tag) {
				MenuBar *mb = ObjectRegistry::get_instance<MenuBar>(ObjectID(static_cast<uint64_t>(tag.to_int())));
				if (mb && mb->get_start_index() >= start_index) {
					global_start_idx = i;
					break;
				}
			}
			prev_tag = tag;
		}
	}
	if (global_start_idx == -1) {
		global_start_idx = count;
	}

	Vector<PopupMenu *> popups = _get_popups();
	for (int i = 0; i < menu_cache.size(); i++) {
		RID submenu_rid = popups[i]->bind_global_menu();
		if (!popups[i]->is_system_menu()) {
			int index = nmenu->add_submenu_item(main_menu, menu_cache[i].name, submenu_rid, global_menu_tag + "#" + itos(i), global_start_idx + i);
			menu_cache.write[i].submenu_rid = submenu_rid;
			menu_cache.write[i].sysmenu_id = NativeMenu::INVALID_MENU_ID;
			nmenu->set_item_hidden(main_menu, index, menu_cache[i].hidden);
			nmenu->set_item_disabled(main_menu, index, menu_cache[i].disabled);
			nmenu->set_item_tooltip(main_menu, index, menu_cache[i].tooltip);
		} else {
			menu_cache.write[i].submenu_rid = RID();
			menu_cache.write[i].sysmenu_id = popups[i]->get_system_menu();
		}
	}
}

void MenuBar::unbind_global_menu() {
	if (global_menu_tag.is_empty()) {
		return;
	}

	NativeMenu *nmenu = NativeMenu::get_singleton();
	RID main_menu = nmenu->get_system_menu(NativeMenu::MAIN_MENU_ID);

	Vector<PopupMenu *> popups = _get_popups();
	for (int i = menu_cache.size() - 1; i >= 0; i--) {
		if (!popups[i]->is_system_menu()) {
			if (menu_cache[i].submenu_rid.is_valid()) {
				int item_idx = nmenu->find_item_index_with_submenu(main_menu, menu_cache[i].submenu_rid);
				if (item_idx >= 0) {
					nmenu->remove_item(main_menu, item_idx);
				}
			}
			popups[i]->unbind_global_menu();
			menu_cache.write[i].submenu_rid = RID();
		}
		menu_cache.write[i].sysmenu_id = NativeMenu::INVALID_MENU_ID;
	}

	global_menu_tag = String();
}

void MenuBar::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			RID ae = get_accessibility_element();
			RETURN_IF(ae.is_null());

			AccessibilitySystem::get_singleton()->update_set_role(ae, AccessibilitySystemEnums::AccessibilityRole::ROLE_MENU_BAR);
		} break;
		case NOTIFICATION_ENTER_STAGE: {
			if (get_menu_count() > 0) {
				_refresh_menu_names();
			}
			if (is_native_menu()) {
				bind_global_menu();
			}
		} break;
		case NOTIFICATION_EXIT_STAGE: {
			unbind_global_menu();
		} break;
		case NOTIFICATION_MOUSE_EXIT: {
			focused_menu = -1;
			selected_menu = -1;
			queue_redraw();
		} break;
		case NOTIFICATION_TRANSLATION_CHANGED: {
			NativeMenu *nmenu = NativeMenu::get_singleton();
			bool is_global = !global_menu_tag.is_empty();
			RID main_menu = is_global ? nmenu->get_system_menu(NativeMenu::MAIN_MENU_ID) : RID();
			for (int i = 0; i < menu_cache.size(); i++) {
				shape(menu_cache.write[i]);
				if (is_global) {
					if (menu_cache[i].submenu_rid.is_valid()) {
						int item_idx = nmenu->find_item_index_with_submenu(main_menu, menu_cache[i].submenu_rid);
						if (item_idx >= 0) {
							nmenu->set_item_text(main_menu, item_idx, atr(menu_cache[i].name));
						}
					} else if (menu_cache[i].sysmenu_id != NativeMenu::INVALID_MENU_ID) {
						nmenu->set_system_menu_text(menu_cache[i].sysmenu_id, atr(menu_cache[i].name));
					}
				}
			}
			if (!is_global) {
				update_minimum_size();
			}
		} break;
		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED:
		case NOTIFICATION_THEME_CHANGED: {
			for (int i = 0; i < menu_cache.size(); i++) {
				shape(menu_cache.write[i]);
			}
			if (global_menu_tag.is_empty()) {
				update_minimum_size();
			}
		} break;
		case NOTIFICATION_WM_POSITION_CHANGED: {
			// A popup that stays open must keep following its menu item.
			PopupMenu *open_popup = active_menu >= 0 ? get_menu_popup(active_menu) : nullptr;
			if (open_popup && open_popup->is_visible()) {
				_place_popup(active_menu);
			}
		} break;
		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_native_menu()) {
				if (is_visible_in_stage()) {
					bind_global_menu();
				} else {
					unbind_global_menu();
				}
			}
		} break;
		case NOTIFICATION_DRAW: {
			if (is_native_menu()) {
				return;
			}
			for (int i = 0; i < menu_cache.size(); i++) {
				_draw_menu_item(i);
			}
		} break;
		case NOTIFICATION_INTERNAL_FRAME: {
			MutexLock lock(mutex);

			if (is_native_menu()) {
				// Handled by OS.
				return;
			}
			Vector2 pos = get_local_mouse_position();
			if (pos == old_mouse_pos) {
				return;
			}
			old_mouse_pos = pos;

			int index = _get_index_at_point(pos);
			if (index >= 0 && index != active_menu) {
				selected_menu = index;
				focused_menu = selected_menu;
				if (active_menu >= 0) {
					get_menu_popup(active_menu)->hide();
				}
				_open_popup(index);
			}
		} break;
	}
}

int MenuBar::_get_index_at_point(const Point2 &in_point) const {
	Ref<StyleBox> style = theme_cache.normal;
	int offset = 0;
	Point2 point = in_point;
	if (is_layout_rtl()) {
		point.x = get_size().x - point.x;
	}

	for (int i = 0; i < menu_cache.size(); i++) {
		if (menu_cache[i].hidden) {
			continue;
		}
		Size2 size = menu_cache[i].text_buf->get_size() + style->get_minimum_size();
		if (point.x >= offset && point.x < offset + size.x) {
			if (point.y >= 0 && point.y < size.y) {
				return i;
			}
		}
		offset += size.x + theme_cache.h_separation;
	}
	return -1;
}

Rect2 MenuBar::_get_menu_item_rect(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, menu_cache.size(), Rect2());

	Ref<StyleBox> style = theme_cache.normal;

	int offset = 0;
	for (int i = 0; i < in_index; i++) {
		if (menu_cache[i].hidden) {
			continue;
		}
		Size2 size = menu_cache[i].text_buf->get_size() + style->get_minimum_size();
		offset += size.x + theme_cache.h_separation;
	}

	Size2 size = menu_cache[in_index].text_buf->get_size() + style->get_minimum_size();
	if (is_layout_rtl()) {
		return Rect2(Point2(get_size().x - offset - size.x, 0), size);
	} else {
		return Rect2(Point2(offset, 0), size);
	}
}

void MenuBar::_draw_menu_item(int in_index) {
	RETURN_IF_BAD_INDEX(in_index, menu_cache.size());

	RID ci = get_canvas_item();
	bool hovered = (focused_menu == in_index);
	bool pressed = (active_menu == in_index);
	bool rtl = is_layout_rtl();

	if (menu_cache[in_index].hidden) {
		return;
	}

	Color color;
	Ref<StyleBox> style;
	Rect2 item_rect = _get_menu_item_rect(in_index);

	if (menu_cache[in_index].disabled) {
		if (rtl && has_theme_stylebox(CACHED_NAME("disabled_mirrored"))) {
			style = theme_cache.disabled_mirrored;
		} else {
			style = theme_cache.disabled;
		}
		if (!flat) {
			style->draw(ci, item_rect);
		}
		color = theme_cache.font_disabled_color;
	} else if (hovered && pressed && has_theme_stylebox("hover_pressed")) {
		if (rtl && has_theme_stylebox(CACHED_NAME("hover_pressed_mirrored"))) {
			style = theme_cache.hover_pressed_mirrored;
		} else {
			style = theme_cache.hover_pressed;
		}
		if (!flat) {
			style->draw(ci, item_rect);
		}
		if (has_theme_color(CACHED_NAME("font_hover_pressed_color"))) {
			color = theme_cache.font_hover_pressed_color;
		}
	} else if (pressed) {
		if (rtl && has_theme_stylebox(CACHED_NAME("pressed_mirrored"))) {
			style = theme_cache.pressed_mirrored;
		} else {
			style = theme_cache.pressed;
		}
		if (!flat) {
			style->draw(ci, item_rect);
		}
		if (has_theme_color(CACHED_NAME("font_pressed_color"))) {
			color = theme_cache.font_pressed_color;
		} else {
			color = theme_cache.font_color;
		}
	} else if (hovered) {
		if (rtl && has_theme_stylebox(CACHED_NAME("hover_mirrored"))) {
			style = theme_cache.hover_mirrored;
		} else {
			style = theme_cache.hover;
		}
		if (!flat) {
			style->draw(ci, item_rect);
		}
		color = theme_cache.font_hover_color;
	} else {
		if (rtl && has_theme_stylebox(CACHED_NAME("normal_mirrored"))) {
			style = theme_cache.normal_mirrored;
		} else {
			style = theme_cache.normal;
		}
		if (!flat) {
			style->draw(ci, item_rect);
		}
		// Focus colors only take precedence over normal state.
		if (has_focus(true)) {
			color = theme_cache.font_focus_color;
		} else {
			color = theme_cache.font_color;
		}
	}

	Point2 text_ofs = item_rect.position + Point2(style->get_margin(SIDE_LEFT), style->get_margin(SIDE_TOP));

	Color font_outline_color = theme_cache.font_outline_color;
	int outline_size = theme_cache.outline_size;
	if (outline_size > 0 && font_outline_color.a > 0) {
		menu_cache[in_index].text_buf->draw_outline(ci, text_ofs, outline_size, font_outline_color);
	}
	menu_cache[in_index].text_buf->draw(ci, text_ofs, color);
}

void MenuBar::shape(Menu &in_menu) {
	in_menu.text_buf->clear();
	if (text_direction == Control::TEXT_DIRECTION_INHERITED) {
		in_menu.text_buf->set_direction(is_layout_rtl() ? TextSystem::DIRECTION_RTL : TextSystem::DIRECTION_LTR);
	} else {
		in_menu.text_buf->set_direction((TextSystem::Direction)text_direction);
	}
	const String &lang = language.is_empty() ? _get_locale() : language;
	in_menu.text_buf->add_string(atr(in_menu.name), theme_cache.font, theme_cache.font_size, lang);
}

void MenuBar::_refresh_menu_names() {
	NativeMenu *nmenu = NativeMenu::get_singleton();
	bool is_global = !global_menu_tag.is_empty();
	RID main_menu = is_global ? nmenu->get_system_menu(NativeMenu::MAIN_MENU_ID) : RID();

	bool dirty = false;
	Vector<PopupMenu *> popups = _get_popups();
	for (int i = 0; i < popups.size(); i++) {
		String menu_name = popups[i]->get_title().is_empty() ? String(popups[i]->get_name()) : popups[i]->get_title();
		if (!popups[i]->has_meta("_menu_name") && menu_name != get_menu_title(i)) {
			menu_cache.write[i].name = menu_name;
			shape(menu_cache.write[i]);
			dirty = true;
			if (is_global && menu_cache[i].submenu_rid.is_valid()) {
				int item_idx = nmenu->find_item_index_with_submenu(main_menu, menu_cache[i].submenu_rid);
				if (item_idx >= 0) {
					nmenu->set_item_text(main_menu, item_idx, atr(menu_cache[i].name));
				}
			}
		}
	}

	if (dirty && !is_global) {
		queue_redraw();
		update_minimum_size();
	}
}

Vector<PopupMenu *> MenuBar::_get_popups() const {
	Vector<PopupMenu *> popups;
	for (int i = 0; i < get_child_count(); i++) {
		PopupMenu *pm = Object::cast_to<PopupMenu>(get_child(i));
		if (!pm) {
			continue;
		}
		popups.push_back(pm);
	}
	return popups;
}

int MenuBar::get_menu_idx_from_control(PopupMenu *in_child) const {
	RETURN_VALUE_IF_NULL(in_child, -1);
	RETURN_VALUE_IF(in_child->get_parent() != this, -1);

	Vector<PopupMenu *> popups = _get_popups();
	for (int i = 0; i < popups.size(); i++) {
		if (popups[i] == in_child) {
			return i;
		}
	}

	return -1;
}

void MenuBar::_popup_changed(ObjectID in_menu) {
	PopupMenu *pm = ObjectRegistry::get_instance<PopupMenu>(in_menu);
	if (!pm) {
		return;
	}

	int idx = get_menu_idx_from_control(pm);

	String menu_name = pm->get_title().is_empty() ? String(pm->get_name()) : pm->get_title();
	menu_name = String(pm->get_meta("_menu_name", menu_name));

	menu_cache.write[idx].name = menu_name;
	shape(menu_cache.write[idx]);

	update_minimum_size();
	queue_redraw();
}

void MenuBar::add_child_notify(Entity *in_child) {
	Control::add_child_notify(in_child);

	PopupMenu *pm = Object::cast_to<PopupMenu>(in_child);
	if (!pm) {
		return;
	}
	String menu_name = pm->get_title().is_empty() ? String(pm->get_name()) : pm->get_title();
	Menu menu = Menu(menu_name);
	shape(menu);

	pm->connect("title_changed", member_callable(this, &MenuBar::_popup_changed).bind(pm->get_instance_id()), CONNECT_REFERENCE_COUNTED);

	menu_cache.push_back(menu);
	in_child->connect("renamed", member_callable(this, &MenuBar::_refresh_menu_names));
	in_child->connect("about_to_popup", member_callable(this, &MenuBar::_popup_visibility_changed).bind(true));
	in_child->connect("popup_hide", member_callable(this, &MenuBar::_popup_visibility_changed).bind(false));

	if (!global_menu_tag.is_empty()) {
		NativeMenu *nmenu = NativeMenu::get_singleton();
		RID main_menu = nmenu->get_system_menu(NativeMenu::MAIN_MENU_ID);

		RID submenu_rid = pm->bind_global_menu();
		if (!pm->is_system_menu()) {
			nmenu->add_submenu_item(main_menu, atr(menu.name), submenu_rid, global_menu_tag + "#" + itos(menu_cache.size() - 1), _find_global_start_index() + menu_cache.size() - 1);
			menu_cache.write[menu_cache.size() - 1].submenu_rid = submenu_rid;
			menu_cache.write[menu_cache.size() - 1].sysmenu_id = NativeMenu::INVALID_MENU_ID;
		} else {
			menu_cache.write[menu_cache.size() - 1].submenu_rid = RID();
			menu_cache.write[menu_cache.size() - 1].sysmenu_id = pm->get_system_menu();
		}
	}
	update_minimum_size();
}

void MenuBar::move_child_notify(Entity *in_child) {
	Control::move_child_notify(in_child);

	PopupMenu *pm = Object::cast_to<PopupMenu>(in_child);
	if (!pm) {
		return;
	}

	int old_idx = -1;
	String menu_name = pm->get_title().is_empty() ? String(pm->get_name()) : pm->get_title();
	menu_name = String(pm->get_meta("_menu_name", menu_name));
	// Find the previous menu index of the control.
	for (int i = 0; i < get_menu_count(); i++) {
		if (get_menu_title(i) == menu_name) {
			old_idx = i;
			break;
		}
	}
	Menu menu = menu_cache[old_idx];
	menu_cache.remove_at(old_idx);
	int new_idx = get_menu_idx_from_control(pm);
	menu_cache.insert(new_idx, menu);

	if (!global_menu_tag.is_empty()) {
		if (!pm->is_system_menu()) {
			NativeMenu *nmenu = NativeMenu::get_singleton();
			RID main_menu = nmenu->get_system_menu(NativeMenu::MAIN_MENU_ID);

			int global_start = _find_global_start_index();
			if (menu.submenu_rid.is_valid()) {
				int item_idx = nmenu->find_item_index_with_submenu(main_menu, menu.submenu_rid);
				if (item_idx >= 0) {
					nmenu->remove_item(main_menu, item_idx);
				}
			}
			if (new_idx != -1) {
				nmenu->add_submenu_item(main_menu, atr(menu.name), menu.submenu_rid, global_menu_tag + "#" + itos(new_idx), global_start + new_idx);
			}
		}
	}
}

void MenuBar::remove_child_notify(Entity *in_child) {
	Control::remove_child_notify(in_child);

	PopupMenu *pm = Object::cast_to<PopupMenu>(in_child);
	if (!pm) {
		return;
	}

	int idx = get_menu_idx_from_control(pm);

	if (!global_menu_tag.is_empty()) {
		if (!pm->is_system_menu()) {
			if (menu_cache[idx].submenu_rid.is_valid()) {
				NativeMenu *nmenu = NativeMenu::get_singleton();
				RID main_menu = nmenu->get_system_menu(NativeMenu::MAIN_MENU_ID);
				int item_idx = nmenu->find_item_index_with_submenu(main_menu, menu_cache[idx].submenu_rid);
				if (item_idx >= 0) {
					nmenu->remove_item(main_menu, item_idx);
				}
			}
			pm->unbind_global_menu();
		}
	}

	pm->disconnect("title_changed", member_callable(this, &MenuBar::_popup_changed));
	menu_cache.remove_at(idx);

	in_child->remove_meta("_menu_name");
	in_child->update_configuration_warnings();
	in_child->remove_meta("_menu_tooltip");

	in_child->disconnect("renamed", member_callable(this, &MenuBar::_refresh_menu_names));
	in_child->disconnect("about_to_popup", member_callable(this, &MenuBar::_popup_visibility_changed));
	in_child->disconnect("popup_hide", member_callable(this, &MenuBar::_popup_visibility_changed));

	update_minimum_size();
}

void MenuBar::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_switch_on_hover", "enable"), &MenuBar::set_switch_on_hover);
	ClassRegistry::bind_method(D_METHOD("is_switch_on_hover"), &MenuBar::is_switch_on_hover);
	ClassRegistry::bind_method(D_METHOD("set_disable_shortcuts", "disabled"), &MenuBar::set_disable_shortcuts);

	ClassRegistry::bind_method(D_METHOD("set_prefer_global_menu", "enabled"), &MenuBar::set_prefer_global_menu);
	ClassRegistry::bind_method(D_METHOD("is_prefer_global_menu"), &MenuBar::is_prefer_global_menu);
	ClassRegistry::bind_method(D_METHOD("is_native_menu"), &MenuBar::is_native_menu);

	ClassRegistry::bind_method(D_METHOD("get_menu_count"), &MenuBar::get_menu_count);

	ClassRegistry::bind_method(D_METHOD("set_text_direction", "direction"), &MenuBar::set_text_direction);
	ClassRegistry::bind_method(D_METHOD("get_text_direction"), &MenuBar::get_text_direction);
	ClassRegistry::bind_method(D_METHOD("set_language", "language"), &MenuBar::set_language);
	ClassRegistry::bind_method(D_METHOD("get_language"), &MenuBar::get_language);
	ClassRegistry::bind_method(D_METHOD("set_flat", "enabled"), &MenuBar::set_flat);
	ClassRegistry::bind_method(D_METHOD("is_flat"), &MenuBar::is_flat);
	ClassRegistry::bind_method(D_METHOD("set_start_index", "enabled"), &MenuBar::set_start_index);
	ClassRegistry::bind_method(D_METHOD("get_start_index"), &MenuBar::get_start_index);

	ClassRegistry::bind_method(D_METHOD("set_menu_title", "menu", "title"), &MenuBar::set_menu_title);
	ClassRegistry::bind_method(D_METHOD("get_menu_title", "menu"), &MenuBar::get_menu_title);

	ClassRegistry::bind_method(D_METHOD("set_menu_tooltip", "menu", "tooltip"), &MenuBar::set_menu_tooltip);
	ClassRegistry::bind_method(D_METHOD("get_menu_tooltip", "menu"), &MenuBar::get_menu_tooltip);

	ClassRegistry::bind_method(D_METHOD("set_menu_disabled", "menu", "disabled"), &MenuBar::set_menu_disabled);
	ClassRegistry::bind_method(D_METHOD("is_menu_disabled", "menu"), &MenuBar::is_menu_disabled);

	ClassRegistry::bind_method(D_METHOD("set_menu_hidden", "menu", "hidden"), &MenuBar::set_menu_hidden);
	ClassRegistry::bind_method(D_METHOD("is_menu_hidden", "menu"), &MenuBar::is_menu_hidden);

	ClassRegistry::bind_method(D_METHOD("get_menu_popup", "menu"), &MenuBar::get_menu_popup);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "flat"), "set_flat", "is_flat");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "start_index"), "set_start_index", "get_start_index");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "switch_on_hover"), "set_switch_on_hover", "is_switch_on_hover");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "prefer_global_menu"), "set_prefer_global_menu", "is_prefer_global_menu");

	ADD_GROUP("BiDi", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "text_direction", PROPERTY_HINT_ENUM, "Auto,Left-to-Right,Right-to-Left,Inherited"), "set_text_direction", "get_text_direction");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "language", PROPERTY_HINT_LOCALE_ID, ""), "set_language", "get_language");

	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, MenuBar, normal);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, MenuBar, normal_mirrored);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, MenuBar, disabled);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, MenuBar, disabled_mirrored);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, MenuBar, pressed);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, MenuBar, pressed_mirrored);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, MenuBar, hover);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, MenuBar, hover_mirrored);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, MenuBar, hover_pressed);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, MenuBar, hover_pressed_mirrored);

	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT, MenuBar, font);
	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT_SIZE, MenuBar, font_size);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, MenuBar, outline_size);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, MenuBar, font_outline_color);

	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, MenuBar, font_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, MenuBar, font_disabled_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, MenuBar, font_pressed_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, MenuBar, font_hover_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, MenuBar, font_hover_pressed_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, MenuBar, font_focus_color);

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, MenuBar, h_separation);

	ADD_CLASS_DEPENDENCY("PopupMenu");
}

void MenuBar::set_switch_on_hover(bool in_enabled) {
	switch_on_hover = in_enabled;
}

bool MenuBar::is_switch_on_hover() {
	return switch_on_hover;
}

void MenuBar::set_disable_shortcuts(bool in_disabled) {
	disable_shortcuts = in_disabled;
}

void MenuBar::set_text_direction(Control::TextDirection in_text_direction) {
	RETURN_IF((int)in_text_direction < -1 || (int)in_text_direction > 3);
	if (text_direction != in_text_direction) {
		text_direction = in_text_direction;
		update_minimum_size();
		queue_redraw();
	}
}

Control::TextDirection MenuBar::get_text_direction() const {
	return text_direction;
}

void MenuBar::set_language(const String &in_language) {
	if (language != in_language) {
		language = in_language;
		update_minimum_size();
		queue_redraw();
	}
}

String MenuBar::get_language() const {
	return language;
}

void MenuBar::set_flat(bool in_enabled) {
	if (flat != in_enabled) {
		flat = in_enabled;
		queue_redraw();
	}
}

bool MenuBar::is_flat() const {
	return flat;
}

void MenuBar::set_start_index(int in_index) {
	if (start_index != in_index) {
		start_index = in_index;
		if (!global_menu_tag.is_empty()) {
			unbind_global_menu();
			bind_global_menu();
		}
	}
}

int MenuBar::get_start_index() const {
	return start_index;
}

void MenuBar::set_prefer_global_menu(bool in_enabled) {
	if (prefer_native != in_enabled) {
		prefer_native = in_enabled;
		if (prefer_native) {
			bind_global_menu();
		} else {
			unbind_global_menu();
		}
	}
}

bool MenuBar::is_prefer_global_menu() const {
	return prefer_native;
}

Size2 MenuBar::get_minimum_size() const {
	if (is_native_menu()) {
		return Size2();
	}

	Ref<StyleBox> style = theme_cache.normal;

	Vector2 size;
	for (int i = 0; i < menu_cache.size(); i++) {
		if (menu_cache[i].hidden) {
			continue;
		}
		Size2 sz = menu_cache[i].text_buf->get_size() + style->get_minimum_size();
		size.y = MAX(size.y, sz.y);
		size.x += sz.x;
	}
	if (menu_cache.size() > 1) {
		size.x += theme_cache.h_separation * (menu_cache.size() - 1);
	}
	return size;
}

int MenuBar::get_menu_count() const {
	return menu_cache.size();
}

void MenuBar::set_menu_title(int in_menu, const String &in_title) {
	RETURN_IF_BAD_INDEX(in_menu, menu_cache.size());
	PopupMenu *pm = get_menu_popup(in_menu);
	String menu_name = pm->get_title().is_empty() ? String(pm->get_name()) : pm->get_title();
	if (in_title == menu_name) {
		pm->remove_meta("_menu_name");
	} else {
		pm->set_meta("_menu_name", in_title);
	}
	pm->update_configuration_warnings();
	menu_cache.write[in_menu].name = in_title;
	shape(menu_cache.write[in_menu]);
	if (!global_menu_tag.is_empty() && menu_cache[in_menu].submenu_rid.is_valid()) {
		NativeMenu *nmenu = NativeMenu::get_singleton();
		RID main_menu = nmenu->get_system_menu(NativeMenu::MAIN_MENU_ID);
		int item_idx = nmenu->find_item_index_with_submenu(main_menu, menu_cache[in_menu].submenu_rid);
		if (item_idx >= 0) {
			nmenu->set_item_text(main_menu, item_idx, atr(menu_cache[in_menu].name));
		}
	}
	update_minimum_size();
}

String MenuBar::get_menu_title(int in_menu) const {
	RETURN_VALUE_IF_BAD_INDEX(in_menu, menu_cache.size(), String());
	return menu_cache[in_menu].name;
}

void MenuBar::set_menu_tooltip(int in_menu, const String &in_tooltip) {
	RETURN_IF_BAD_INDEX(in_menu, menu_cache.size());
	PopupMenu *pm = get_menu_popup(in_menu);
	pm->set_meta("_menu_tooltip", in_tooltip);
	menu_cache.write[in_menu].tooltip = in_tooltip;
	if (!global_menu_tag.is_empty() && menu_cache[in_menu].submenu_rid.is_valid()) {
		NativeMenu *nmenu = NativeMenu::get_singleton();
		RID main_menu = nmenu->get_system_menu(NativeMenu::MAIN_MENU_ID);
		int item_idx = nmenu->find_item_index_with_submenu(main_menu, menu_cache[in_menu].submenu_rid);
		if (item_idx >= 0) {
			nmenu->set_item_tooltip(main_menu, item_idx, in_tooltip);
		}
	}
}

String MenuBar::get_menu_tooltip(int in_menu) const {
	RETURN_VALUE_IF_BAD_INDEX(in_menu, menu_cache.size(), String());
	return menu_cache[in_menu].tooltip;
}

void MenuBar::set_menu_disabled(int in_menu, bool in_disabled) {
	RETURN_IF_BAD_INDEX(in_menu, menu_cache.size());
	menu_cache.write[in_menu].disabled = in_disabled;
	if (!global_menu_tag.is_empty() && menu_cache[in_menu].submenu_rid.is_valid()) {
		NativeMenu *nmenu = NativeMenu::get_singleton();
		RID main_menu = nmenu->get_system_menu(NativeMenu::MAIN_MENU_ID);
		int item_idx = nmenu->find_item_index_with_submenu(main_menu, menu_cache[in_menu].submenu_rid);
		if (item_idx >= 0) {
			nmenu->set_item_disabled(main_menu, item_idx, in_disabled);
		}
	}
}

bool MenuBar::is_menu_disabled(int in_menu) const {
	RETURN_VALUE_IF_BAD_INDEX(in_menu, menu_cache.size(), false);
	return menu_cache[in_menu].disabled;
}

void MenuBar::set_menu_hidden(int in_menu, bool in_hidden) {
	RETURN_IF_BAD_INDEX(in_menu, menu_cache.size());
	menu_cache.write[in_menu].hidden = in_hidden;
	if (!global_menu_tag.is_empty() && menu_cache[in_menu].submenu_rid.is_valid()) {
		NativeMenu *nmenu = NativeMenu::get_singleton();
		RID main_menu = nmenu->get_system_menu(NativeMenu::MAIN_MENU_ID);
		int item_idx = nmenu->find_item_index_with_submenu(main_menu, menu_cache[in_menu].submenu_rid);
		if (item_idx >= 0) {
			nmenu->set_item_hidden(main_menu, item_idx, in_hidden);
		}
	}
	update_minimum_size();
}

bool MenuBar::is_menu_hidden(int in_menu) const {
	RETURN_VALUE_IF_BAD_INDEX(in_menu, menu_cache.size(), false);
	return menu_cache[in_menu].hidden;
}

PopupMenu *MenuBar::get_menu_popup(int in_idx_arg) const {
	Vector<PopupMenu *> controls = _get_popups();
	if (in_idx_arg >= 0 && in_idx_arg < controls.size()) {
		return controls[in_idx_arg];
	} else {
		return nullptr;
	}
}

String MenuBar::get_tooltip(const Point2 &in_pos_arg) const {
	int index = _get_index_at_point(in_pos_arg);
	if (index >= 0 && index < menu_cache.size()) {
		return menu_cache[index].tooltip;
	} else {
		return String();
	}
}

MenuBar::MenuBar() {
	set_focus_mode(FOCUS_ACCESSIBILITY);
	set_shortcut_input_enabled(true);
}

MenuBar::~MenuBar() {
}
