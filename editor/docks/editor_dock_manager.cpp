/**************************************************************************/
/*  editor_dock_manager.cpp                                               */

#include "editor_dock_manager.h"

#include "core/object/callable_mp.h"
#include "editor/docks/dock_tab_container.h"
#include "editor/docks/editor_dock.h"
#include "editor/docks/floating_docks.h"
#include "editor/editor_main_screen.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/window_wrapper.h"
#include "scene/stage/window.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/split_container.h"
#include "scene/ui/tab_container.h"
#include "systems/display/display_system.h"

////////////////////////////////////////////////
////////////////////////////////////////////////

void DockSplitContainer::_notification(int in_what) {
	switch (in_what) {
		case EditorSettings::NOTIFICATION_EDITOR_SETTINGS_CHANGED: {
			if (!EditorSettings::get_singleton()->check_changed_settings_in_group("interface/touchscreen")) {
				return;
			}
			set_touch_dragger_enabled(GET_EDITOR_SETTING("interface/touchscreen/enable_touch_optimizations"));
		} break;
	}
}

void DockSplitContainer::_update_visibility() {
	if (is_updating) {
		return;
	}
	is_updating = true;
	bool any_visible = false;
	for (int i = 0; i < get_child_count(false); i++) {
		Control *c = Object::cast_to<Control>(get_child(i, false));
		if (!c || !c->is_visible() || c->is_set_as_top_level()) {
			continue;
		}
		any_visible = c;
		break;
	}
	set_visible(any_visible);
	is_updating = false;
}

void DockSplitContainer::add_child_notify(Entity *in_child) {
	SplitContainer::add_child_notify(in_child);

	Control *child_control = nullptr;
	for (int i = 0; i < get_child_count(false); i++) {
		Control *c = Object::cast_to<Control>(get_child(i, false));
		if (!c || c->is_set_as_top_level()) {
			continue;
		}
		if (in_child == c) {
			child_control = c;
			break;
		}
	}
	if (!child_control) {
		return;
	}

	child_control->connect(SCENE_NAME(visibility_changed), member_callable(this, &DockSplitContainer::_update_visibility));
	_update_visibility();
}

void DockSplitContainer::remove_child_notify(Entity *in_child) {
	SplitContainer::remove_child_notify(in_child);

	Control *child_control = nullptr;
	for (int i = 0; i < get_child_count(false); i++) {
		Control *c = Object::cast_to<Control>(get_child(i, false));
		if (!c || c->is_set_as_top_level()) {
			continue;
		}
		if (in_child == c) {
			child_control = c;
			break;
		}
	}
	if (!child_control) {
		return;
	}

	child_control->disconnect(SCENE_NAME(visibility_changed), member_callable(this, &DockSplitContainer::_update_visibility));
	_update_visibility();
}

Control *DockSplitContainer::get_child_as_control(int in_index) const {
	return Object::cast_to<Control>(get_child(in_index));
}

DockSplitContainer::DockSplitContainer() {
	if (GET_EDITOR_SETTING("interface/touchscreen/enable_touch_optimizations")) {
		member_callable((SplitContainer *)this, &SplitContainer::set_touch_dragger_enabled).call_deferred(true);
	}
	set_drag_nested_intersections(true);
}

////////////////////////////////////////////////
////////////////////////////////////////////////

EditorDock *EditorDockManager::_get_dock_tab_dragged() {
	if (dock_tab_dragged) {
		return dock_tab_dragged;
	}

	Dictionary dock_drop_data = EditorNode::get_singleton()->get_viewport()->gui_get_drag_data();

	// Check if we are dragging a dock.
	if (dock_drop_data.get("type", "").operator String() != "tab") {
		return nullptr;
	}

	const String tab_type = dock_drop_data.get("tab_type", "");
	if (tab_type == "tab_container_tab") {
		Entity *source_tab_bar = EditorNode::get_singleton()->get_entity(dock_drop_data["from_path"]);
		DockTabContainer *source_tab_container = Object::cast_to<DockTabContainer>(TabContainer::get_tab_bar_container(Object::cast_to<TabBar>(source_tab_bar)));
		if (!source_tab_container) {
			return nullptr;
		}

		dock_tab_dragged = source_tab_container->get_dock(dock_drop_data["tab_index"]);
		if (!dock_tab_dragged) {
			return nullptr;
		}

		for (int i = 0; i < EditorDock::DOCK_SLOT_MAX; i++) {
			dock_slots[i]->show_drag_hint();
		}

		return dock_tab_dragged;
	}
	return nullptr;
}

void EditorDockManager::_dock_drag_stopped() {
	dock_tab_dragged = nullptr;
}

void EditorDockManager::_dock_split_dragged(int in_offset_arg) {
	EditorNode::get_singleton()->save_editor_layout_delayed();
}

void EditorDockManager::_update_layout() {
	if (!dock_context_popup->is_inside_stage() || EditorNode::get_singleton()->is_exiting()) {
		return;
	}
	dock_context_popup->docks_updated();
	update_docks_menu();
	EditorNode::get_singleton()->save_editor_layout_delayed();
}

DockTabContainer *EditorDockManager::get_dock_container(int in_slot) const {
	RETURN_VALUE_IF_BAD_INDEX(in_slot, EditorDock::DOCK_SLOT_MAX, nullptr);
	return dock_slots[in_slot];
}

EditorDock *EditorDockManager::get_dock_by_name(const String &in_name_arg) const {
	for (EditorDock *dock : all_docks) {
		if (dock->get_display_title() == in_name_arg) {
			return dock;
		}
	}
	return nullptr;
}

void EditorDockManager::update_docks_menu() {
	docks_menu->clear();
	docks_menu->reset_size();

	const Ref<Texture2D> default_icon = docks_menu->get_editor_theme_icon(CACHED_NAME("Window"));
	const Color closed_icon_color_mod = Color(1, 1, 1, 0.5);

	bool global_menu = !bool(GET_EDITOR_SETTING("interface/editor/appearance/use_embedded_menu")) && NativeMenu::get_singleton()->has_feature(NativeMenu::FEATURE_GLOBAL_MENU);
	bool dark_mode = DisplaySystem::get_singleton()->is_dark_mode_supported() && DisplaySystem::get_singleton()->is_dark_mode();
	int icon_max_width = EditorNode::get_singleton()->get_editor_theme()->get_constant(CACHED_NAME("class_icon_size"), EditorStringName(Editor));

	// Add docks.
	docks_menu_docks.clear();
	int id = 0;
	const Callable icon_fetch = member_callable(EditorNode::get_singleton(), &EditorNode::get_editor_theme_native_menu_icon).bind(global_menu, dark_mode);
	for (EditorDock *dock : all_docks) {
		if (!dock->enabled || !dock->global) {
			continue;
		}
		if (dock->shortcut.is_valid()) {
			docks_menu->add_shortcut(dock->shortcut, id);
			docks_menu->set_item_text(id, dock->get_display_title());
		} else {
			docks_menu->add_item(dock->get_display_title(), id);
		}
		docks_menu->set_item_icon_max_width(id, icon_max_width);

		const Ref<Texture2D> icon = dock->get_effective_icon(icon_fetch);
		docks_menu->set_item_icon(id, icon.is_valid() ? icon : default_icon);
		if (!dock->is_open) {
			docks_menu->set_item_icon_modulate(id, closed_icon_color_mod);
			docks_menu->set_item_tooltip(id, vformat(TTR("Open the %s dock."), TTR(dock->get_display_title())));
		} else {
			docks_menu->set_item_tooltip(id, vformat(TTR("Focus on the %s dock."), TTR(dock->get_display_title())));
		}
		docks_menu_docks.push_back(dock);
		id++;
	}
}

void EditorDockManager::_docks_menu_option(int in_id_arg) {
	EditorDock *dock = docks_menu_docks[in_id_arg];
	RETURN_IF_NULL(dock);
	RETURN_IF_MSG(!all_docks.has(dock), vformat("Menu option for unknown dock '%s'.", dock->get_display_title()));
	if (dock->enabled && dock->is_open) {
		PopupMenu *parent_menu = Object::cast_to<PopupMenu>(docks_menu->get_parent());
		RETURN_IF_NULL(parent_menu);
		parent_menu->hide();
	}
	force_focus_dock(dock);
}

void EditorDockManager::_window_close_request(WindowWrapper *in_wrapper) {
	// Give the dock back to the original owner.
	EditorDock *dock = _close_window(in_wrapper);
	RETURN_IF(!all_docks.has(dock));

	if (dock->dock_slot_index != EditorDock::DOCK_SLOT_NONE) {
		dock->is_open = false;
		force_focus_dock(dock);
	} else {
		close_dock(dock);
	}
}

EditorDock *EditorDockManager::_close_window(WindowWrapper *in_wrapper) {
	in_wrapper->set_block_signals(true);
	EditorDock *dock = Object::cast_to<EditorDock>(in_wrapper->release_wrapped_control());
	in_wrapper->set_block_signals(false);
	RETURN_VALUE_IF(!all_docks.has(dock), nullptr);

	dock->dock_window = nullptr;
	dock_windows.erase(in_wrapper);
	in_wrapper->queue_destroy();
	return dock;
}

void EditorDockManager::_open_dock_in_window(EditorDock *in_dock, bool in_show_window, bool in_reset_size) {
	RETURN_IF_NULL(in_dock);

	DockTabContainer *parent_container = in_dock->get_parent_container();
	const Rect2 floating_rect = parent_container
			? parent_container->get_floating_dock_rect(in_dock)
			: DockTabContainer::get_default_floating_dock_rect(in_dock);
	Size2 dock_size = floating_rect.size;
	Point2 dock_screen_pos = floating_rect.position;

	WindowWrapper *wrapper = heap_new(WindowWrapper);
	wrapper->set_window_title(vformat(TTR("%s - Orblit Engine"), TTR(in_dock->get_display_title())));
	wrapper->set_margins_enabled(true);

	EditorNode::get_singleton()->get_gui_base()->add_child(wrapper);

	_move_dock(in_dock, nullptr);
	in_dock->update_layout(EditorDock::DOCK_LAYOUT_FLOATING, EditorDock::DOCK_SLOT_NONE);
	in_dock->current_layout = EditorDock::DOCK_LAYOUT_FLOATING;
	wrapper->set_wrapped_control(in_dock);

	in_dock->dock_window = wrapper;
	in_dock->is_open = true;
	in_dock->show();

	wrapper->connect("window_close_requested", member_callable(this, &EditorDockManager::_window_close_request).bind(wrapper));
	dock_windows.push_back(wrapper);

	if (in_show_window) {
		wrapper->restore_window(Rect2i(dock_screen_pos, dock_size), EditorNode::get_singleton()->get_gui_base()->get_window()->get_current_screen());
		_update_layout();
		if (in_reset_size) {
			// Use a default size of one third the current window size.
			Size2i popup_size = EditorNode::get_singleton()->get_window()->get_size() / 3.0;
			in_dock->get_window()->set_size(popup_size);
			in_dock->get_window()->move_to_center();
		}
		focus_dock(in_dock);
	}
}

void EditorDockManager::_restore_dock_to_saved_window(EditorDock *in_dock, const Dictionary &in_window_dump) {
	if (!in_dock->dock_window) {
		_open_dock_in_window(in_dock, false);
	}

	in_dock->dock_window->restore_window_from_saved_position(
			in_window_dump.get("window_rect", Rect2i()),
			in_window_dump.get("window_screen", -1),
			in_window_dump.get("window_screen_rect", Rect2i()));
}

void EditorDockManager::_move_dock(EditorDock *in_dock, Control *in_target, int in_tab_index, bool in_set_current) {
	RETURN_IF_NULL(in_dock);
	RETURN_IF_MSG(!all_docks.has(in_dock), vformat("Cannot move unknown dock '%s'.", in_dock->get_display_title()));

	Entity *parent = in_dock->get_parent();
	if (parent == in_target) {
		if (parent && in_tab_index >= 0) {
			// Only change the tab index.
			in_dock->set_tab_index(in_tab_index, in_set_current);
		}
		return;
	}

	// Remove dock from its existing parent.
	if (parent) {
		if (in_dock->dock_window) {
			_close_window(in_dock->dock_window);
		} else {
			DockTabContainer *parent_tabs = Object::cast_to<DockTabContainer>(parent);
			EditorDock *previous_dock = nullptr;
			if (parent_tabs) {
				in_dock->previous_tab_index = parent_tabs->get_tab_idx_from_control(in_dock);

				if (parent_tabs->get_current_tab() == in_dock->previous_tab_index && parent_tabs->get_previous_tab() != -1) {
					previous_dock = parent_tabs->get_dock(parent_tabs->get_previous_tab());
				}
			}
			parent->set_block_signals(true);
			parent->remove_child(in_dock);
			parent->set_block_signals(false);
			if (parent_tabs) {
				if (previous_dock) {
					// Swap to previous tab when closing current tab.
					for (int i = 0; i < parent_tabs->get_tab_count(); i++) {
						if (parent_tabs->get_dock(i) == previous_dock) {
							parent_tabs->set_current_tab(i);
							break;
						}
					}
				}
				parent_tabs->update_visibility();
			}
		}
	}

	if (in_dock->unpinned) {
		in_dock->unpinned = false;
		floating_docks->remove_dock(in_dock);
	}

	if (!in_target) {
		in_dock->is_open = false;
		return;
	}

	// Prevent extra visibility signals from firing.
	in_dock->hide();

	DockTabContainer *dock_tab_container = Object::cast_to<DockTabContainer>(in_target);
	if (dock_tab_container && in_target != closed_dock_parent && (dock_tab_container->layout != in_dock->current_layout || dock_tab_container->dock_slot != in_dock->dock_slot_index)) {
		in_dock->update_layout(dock_tab_container->layout, dock_tab_container->dock_slot);
		in_dock->current_layout = dock_tab_container->layout;
		in_dock->dock_slot_index = dock_tab_container->dock_slot;
	}

	// Add dock to its new parent, at the given tab index.
	in_target->set_block_signals(true);
	in_target->add_child(in_dock);
	in_target->set_block_signals(false);

	if (dock_tab_container) {
		if (dock_tab_container->is_inside_stage()) {
			in_dock->update_tab_style();
		}
		if (in_tab_index >= 0) {
			in_dock->set_tab_index(in_tab_index, in_set_current);
		}
		dock_tab_container->update_visibility();
	}
}

void EditorDockManager::_queue_update_tab_style(EditorDock *in_dock) {
	if (dirty_docks.is_empty()) {
		member_callable(this, &EditorDockManager::_update_dirty_dock_tabs).call_deferred();
	}
	dirty_docks.insert(in_dock);
}

void EditorDockManager::_update_dirty_dock_tabs() {
	bool update_menu = false;
	for (EditorDock *dock : dirty_docks) {
		update_menu = update_menu || dock->global;
		dock->update_tab_style();
	}
	dirty_docks.clear();

	if (update_menu) {
		update_docks_menu();
	}
}

void EditorDockManager::_save_dock_slot(Ref<ConfigFile> in_layout, const String &in_section, const EditorDock *in_dock) const {
	const String config_key = DockTabContainer::get_config_key(in_dock->dock_slot_index);
	const String name = in_dock->get_effective_layout_key();

	String names = in_layout->get_value(in_section, config_key, "");
	if (names.is_empty()) {
		names = name;
	} else {
		names += "," + name;
	}
	in_layout->set_value(in_section, config_key, names);
}

void EditorDockManager::save_docks_to_config(Ref<ConfigFile> in_layout, const String &in_section) const {
	// Save docks by dock slot.
	for (int i = 0; i < EditorDock::DOCK_SLOT_MAX; i++) {
		dock_slots[i]->save_docks_to_config(in_layout, in_section);
	}

	// Clear the special dock slot for docks without default slots (index -1 = dock_0).
	// This prevents closed docks from being infinitely appended to the config on each save.
	const String no_slot_config_key = "dock_0";
	if (in_layout->has_section_key(in_section, no_slot_config_key)) {
		in_layout->erase_section_key(in_section, no_slot_config_key);
	}

	// Save docks in windows.
	Dictionary floating_docks_dump;
	for (WindowWrapper *wrapper : dock_windows) {
		EditorDock *dock = Object::cast_to<EditorDock>(wrapper->get_wrapped_control());

		Dictionary window_dump;
		window_dump["window_rect"] = wrapper->get_window_rect();

		int screen = wrapper->get_window_screen();
		window_dump["window_screen"] = wrapper->get_window_screen();
		window_dump["window_screen_rect"] = DisplaySystem::get_singleton()->screen_get_usable_rect(screen);

		String name = dock->get_effective_layout_key();
		if (!dock->transient) {
			floating_docks_dump[name] = window_dump;
		}

		// Append to regular dock section so we know where to restore it to.
		_save_dock_slot(in_layout, in_section, dock);
	}
	in_layout->set_value(in_section, "dock_floating", floating_docks_dump);

	// An unpinned dock is listed in its slot too, so it comes back to the slot when it is pinned.
	Array unpinned_dump;
	Array shown_dump;
	for (const EditorDock *dock : all_docks) {
		if (!dock->unpinned) {
			continue;
		}
		_save_dock_slot(in_layout, in_section, dock);
		unpinned_dump.push_back(dock->get_effective_layout_key());
		if (floating_docks->is_dock_shown(dock)) {
			shown_dump.push_back(dock->get_effective_layout_key());
		}
	}
	in_layout->set_value(in_section, "dock_unpinned", unpinned_dump);
	in_layout->set_value(in_section, "dock_unpinned_shown", shown_dump);

	Array closed_docks_dump;
	for (const EditorDock *dock : all_docks) {
		const String section_name = in_section + "/" + dock->get_effective_layout_key();
		dock->save_layout_to_config(in_layout, section_name);

		if (dock->is_open) {
			continue;
		}

		// Save closed docks.
		const String name = dock->get_effective_layout_key();
		if (!dock->transient) {
			closed_docks_dump.push_back(name);
		}

		_save_dock_slot(in_layout, in_section, dock);
	}
	in_layout->set_value(in_section, "dock_closed", closed_docks_dump);

	// Distraction-free mode hides both the sides and lower docks, so skip to avoid overriding those values.
	if (!EditorNode::get_singleton()->is_distraction_free_mode_enabled()) {
		// Save SplitContainer offsets.

		for (int i = 0; i < vsplits.size(); i++) {
			if (vsplits[i]->is_visible_in_stage()) {
				in_layout->set_value(in_section, "dock_split_" + itos(i + 1), vsplits[i]->get_split_offset());
			}
		}

		PackedInt32Array split_offsets = main_hsplit->get_split_offsets();
		int index = 0;
		for (int i = 0; i < vsplits.size(); i++) {
			int value = 0;
			if (vsplits[i]->is_visible() && index < split_offsets.size()) {
				value = split_offsets[index] / EDSCALE;
				index++;
			}
			in_layout->set_value(in_section, "dock_hsplit_" + itos(i + 1), value);
		}

		// The main v-split contains only one singular split.
		int value = 0;
		if (main_vsplit->get_child_as_control(1)->is_visible()) {
			value = main_vsplit->get_split_offsets()[0];
		}
		in_layout->set_value(in_section, "dock_main_split", value);

		// Same for the bottom docks.
		value = 0;
		if (bottom_hsplit->get_child_as_control(1)->is_visible()) {
			value = bottom_hsplit->get_split_offsets()[0];
		}
		in_layout->set_value(in_section, "dock_bottom_split", value);
	}
}

void EditorDockManager::load_docks_from_config(Ref<ConfigFile> in_layout, const String &in_section, bool in_first_load) {
	Dictionary floating_docks_dump = in_layout->get_value(in_section, "dock_floating", Dictionary());
	Array closed_docks = in_layout->get_value(in_section, "dock_closed", Array());

	bool allow_floating_docks = EditorNode::get_singleton()->is_multi_window_enabled() && (!in_first_load || GET_EDITOR_SETTING("interface/multi_window/restore_windows_on_load"));

	// Store the docks by name for easy lookup.
	HashMap<String, EditorDock *> dock_map;
	for (EditorDock *dock : all_docks) {
		dock_map[dock->get_effective_layout_key()] = dock;
	}

	// Load docks by slot. Index -1 is for docks that have no slot.
	for (int i = -1; i < EditorDock::DOCK_SLOT_MAX; i++) {
		const String key = DockTabContainer::get_config_key(i);
		if (!in_layout->has_section_key(in_section, key)) {
			continue;
		}

		Vector<String> names = String(in_layout->get_value(in_section, key)).split(",");
		for (int j = names.size() - 1; j >= 0; j--) {
			const String &name = names[j];
			const String section_name = in_section + "/" + name;

			if (!dock_map.has(name)) {
				continue;
			}
			EditorDock *dock = dock_map[name];

			if (!dock->enabled) {
				// Don't open disabled docks.
				dock->load_layout_from_config(in_layout, section_name);
				continue;
			}

			if (allow_floating_docks && floating_docks_dump.has(name)) {
				_restore_dock_to_saved_window(dock, floating_docks_dump[name]);
			} else if (i >= 0 && !(dock->transient && !dock->is_open)) {
				// Safe to include transient open docks here because they won't be in the closed dock dump.
				if (closed_docks.has(name)) {
					dock->is_open = false;
					dock->hide();
					dock->emit_signal(CACHED_NAME("closed"));
					_move_dock(dock, closed_dock_parent);
				} else {
					dock->is_open = true;
					_move_dock(dock, dock_slots[i], 0, false);
				}
			}
			dock->load_layout_from_config(in_layout, section_name);

			dock->dock_slot_index = i;
			dock->previous_tab_index = i >= 0 ? j : 0;
		}
	}

	// Set the selected tabs.
	for (int i = 0; i < EditorDock::DOCK_SLOT_MAX; i++) {
		int selected_tab_idx = in_layout->get_value(in_section, DockTabContainer::get_config_key(i) + "_selected_tab_idx", -1);
		dock_slots[i]->load_selected_tab(selected_tab_idx);
	}

	if (in_layout->has_section_key(in_section, "dock_unpinned")) {
		Array unpinned = in_layout->get_value(in_section, "dock_unpinned", Array());
		Array shown = in_layout->get_value(in_section, "dock_unpinned_shown", Array());
		for (int i = 0; i < unpinned.size(); i++) {
			const String name = unpinned[i];
			if (!dock_map.has(name)) {
				continue;
			}
			EditorDock *dock = dock_map[name];
			unpin_dock(dock);
			if (dock->unpinned && shown.has(name)) {
				floating_docks->show_dock(dock);
			}
		}
	} else {
		// A layout saved before the floating layout has every dock pinned. It floats once.
		unpin_side_docks();
	}

	// Load SplitContainer offsets.

	PackedInt32Array offsets;

	for (int i = 0; i < vsplits.size(); i++) {
		if (!in_layout->has_section_key(in_section, "dock_split_" + itos(i + 1))) {
			continue;
		}
		int ofs = in_layout->get_value(in_section, "dock_split_" + itos(i + 1));
		vsplits[i]->set_split_offset(ofs);

		// Only visible ones need a split offset for the main hsplit, even though they all have a value saved.
		if (vsplits[i]->is_visible() && in_layout->has_section_key(in_section, "dock_hsplit_" + itos(i + 1))) {
			int offset = in_layout->get_value(in_section, "dock_hsplit_" + itos(i + 1));
			offsets.push_back(offset * EDSCALE);
		}
	}
	main_hsplit->set_split_offsets(offsets);

	// The main v-split contains only one singular split.
	if (main_vsplit->get_child_as_control(1)->is_visible()) {
		offsets = { in_layout->get_value(in_section, "dock_main_split", 0) };
		main_vsplit->set_split_offsets(offsets);
	}

	// Same for the bottom docks.
	if (bottom_hsplit->get_child_as_control(1)->is_visible()) {
		offsets = { in_layout->get_value(in_section, "dock_bottom_split", 0) };
		bottom_hsplit->set_split_offsets(offsets);
	}

	update_docks_menu();
}

void EditorDockManager::set_dock_slot_highlighted(int in_slot, bool in_highlighted) {
	RETURN_IF_BAD_INDEX(in_slot, EditorDock::DOCK_SLOT_MAX);
	if (in_highlighted) {
		dock_slots[in_slot]->show_drag_hint();
	} else {
		dock_slots[in_slot]->get_drag_hint()->hide();
	}
	dock_slots[in_slot]->get_drag_hint()->set_highlighted(in_highlighted);
}

void EditorDockManager::set_dock_enabled(EditorDock *in_dock, bool in_enabled) {
	RETURN_IF_NULL(in_dock);
	RETURN_IF_MSG(!all_docks.has(in_dock), vformat("Cannot set enabled unknown dock '%s'.", in_dock->get_display_title()));

	if (in_dock->enabled == in_enabled) {
		return;
	}

	in_dock->enabled = in_enabled;
	if (in_enabled) {
		open_dock(in_dock, false);
	} else {
		close_dock(in_dock);
	}
}

void EditorDockManager::close_dock(EditorDock *in_dock) {
	RETURN_IF_NULL(in_dock);
	RETURN_IF_MSG(!all_docks.has(in_dock), vformat("Cannot close unknown dock '%s'.", in_dock->get_display_title()));

	if (!in_dock->is_open) {
		return;
	}

	in_dock->is_open = false;
	in_dock->emit_signal(CACHED_NAME("closed"));

	DockTabContainer *parent_container = in_dock->get_parent_container();
	if (parent_container) {
		parent_container->dock_closed(in_dock);
	}

	_move_dock(in_dock, closed_dock_parent);

	_update_layout();
}

void EditorDockManager::open_dock(EditorDock *in_dock, bool in_set_current) {
	RETURN_IF_NULL(in_dock);
	RETURN_IF_MSG(!all_docks.has(in_dock), vformat("Cannot open unknown dock '%s'.", in_dock->get_display_title()));

	if (in_dock->is_open) {
		// Show the dock if it is already open.
		if (in_set_current) {
			_make_dock_visible(in_dock, false);
		}
		return;
	}

	in_dock->is_open = true;

	// Open dock to its previous location.
	if (in_dock->dock_slot_index != EditorDock::DOCK_SLOT_NONE) {
		DockTabContainer *slot = dock_slots[in_dock->dock_slot_index];
		int tab_index = in_dock->previous_tab_index;
		if (tab_index < 0) {
			tab_index = slot->get_tab_count();
		}

		_move_dock(in_dock, slot, tab_index, in_set_current && slot->can_switch_dock());
	} else {
		_open_dock_in_window(in_dock, true, true);
		return;
	}

	_update_layout();
}

void EditorDockManager::make_dock_floating(EditorDock *in_dock) {
	RETURN_IF_NULL(in_dock);
	RETURN_IF_MSG(!all_docks.has(in_dock), vformat("Cannot make unknown dock '%s' floating.", in_dock->get_display_title()));

	if (!in_dock->dock_window) {
		_open_dock_in_window(in_dock);
	}
}

void EditorDockManager::_make_dock_visible(EditorDock *in_dock, bool in_grab_focus) {
	if (in_dock->dock_window) {
		if (in_grab_focus) {
			in_dock->get_window()->grab_focus();
			in_dock->emit_signal("_focused");
		}
		return;
	}

	if (in_dock->unpinned) {
		floating_docks->show_dock(in_dock);
		return;
	}

	DockTabContainer *tab_container = in_dock->get_parent_container();
	if (!tab_container || (!forced_focus && !tab_container->can_switch_dock())) {
		return;
	}

	if (in_grab_focus) {
		tab_container->get_tab_bar()->grab_focus(true);
		in_dock->emit_signal("_focused");
	}

	if (!in_dock->is_visible_in_stage()) {
		int tab_index = tab_container->get_tab_idx_from_control(in_dock);
		tab_container->set_current_tab(tab_index);
	}
}

void EditorDockManager::focus_dock(EditorDock *in_dock) {
	RETURN_IF_NULL(in_dock);
	RETURN_IF_MSG(!all_docks.has(in_dock), vformat("Cannot focus unknown dock '%s'.", in_dock->get_display_title()));

	if (!in_dock->enabled) {
		return;
	}

	if (!in_dock->is_open) {
		in_dock->emit_signal("opened");
		open_dock(in_dock, false);
	}

	_make_dock_visible(in_dock, true);
}

void EditorDockManager::force_focus_dock(EditorDock *in_dock) {
	forced_focus = true;
	focus_dock(in_dock);
	forced_focus = false;
}

void EditorDockManager::add_dock(EditorDock *in_dock) {
	RETURN_IF_NULL(in_dock);
	RETURN_IF_MSG(all_docks.has(in_dock), vformat("Cannot add dock '%s', already added.", in_dock->get_display_title()));

	in_dock->dock_slot_index = in_dock->default_slot;
	all_docks.push_back(in_dock);
	in_dock->connect("_tab_style_changed", member_callable(this, &EditorDockManager::_queue_update_tab_style).bind(in_dock));
	in_dock->connect("renamed", member_callable(this, &EditorDockManager::_queue_update_tab_style).bind(in_dock));

	if (in_dock->default_slot != EditorDock::DOCK_SLOT_NONE) {
		open_dock(in_dock, false);
	} else {
		closed_dock_parent->add_child(in_dock);
		in_dock->hide();
		_update_layout();
	}
}

void EditorDockManager::remove_dock(EditorDock *in_dock) {
	RETURN_IF_NULL(in_dock);
	RETURN_IF_MSG(!all_docks.has(in_dock), vformat("Cannot remove unknown dock '%s'.", in_dock->get_display_title()));

	_move_dock(in_dock, nullptr);

	all_docks.erase(in_dock);
	in_dock->disconnect("_tab_style_changed", member_callable(this, &EditorDockManager::_queue_update_tab_style));
	in_dock->disconnect("renamed", member_callable(this, &EditorDockManager::_queue_update_tab_style));
	_update_layout();
}

bool EditorDockManager::can_unpin_dock(const EditorDock *in_dock) const {
	// Only the side docks float. The bottom ones stay in the bar under the viewport.
	return in_dock->is_open && !in_dock->unpinned && !in_dock->dock_window && in_dock->get_parent_container() &&
			in_dock->dock_slot_index >= EditorDock::DOCK_SLOT_LEFT_UL && in_dock->dock_slot_index <= EditorDock::DOCK_SLOT_RIGHT_BR;
}

bool EditorDockManager::is_dock_unpinned(const EditorDock *in_dock) const {
	return in_dock->unpinned;
}

void EditorDockManager::unpin_dock(EditorDock *in_dock) {
	RETURN_IF_NULL(in_dock);
	RETURN_IF_MSG(!all_docks.has(in_dock), vformat("Cannot unpin unknown dock '%s'.", in_dock->get_display_title()));
	if (!can_unpin_dock(in_dock)) {
		return;
	}

	Control *holder = floating_docks->add_dock(in_dock, in_dock->dock_slot_index >= EditorDock::DOCK_SLOT_RIGHT_UL);
	_move_dock(in_dock, holder);
	in_dock->unpinned = true;
	in_dock->show();
	_update_layout();
}

void EditorDockManager::pin_dock(EditorDock *in_dock) {
	RETURN_IF_NULL(in_dock);
	RETURN_IF_MSG(!all_docks.has(in_dock), vformat("Cannot pin unknown dock '%s'.", in_dock->get_display_title()));
	if (!in_dock->unpinned) {
		return;
	}

	DockTabContainer *slot = dock_slots[in_dock->dock_slot_index];
	const int tab_index = in_dock->previous_tab_index < 0 ? slot->get_tab_count() : in_dock->previous_tab_index;
	_move_dock(in_dock, slot, tab_index, slot->can_switch_dock());
	_update_layout();
}

void EditorDockManager::unpin_side_docks() {
	// The dock in front on the right stays open, as the Inspector does in the design.
	EditorDock *front = nullptr;
	for (int i = EditorDock::DOCK_SLOT_RIGHT_UL; i <= EditorDock::DOCK_SLOT_RIGHT_BR && !front; i++) {
		const int current = dock_slots[i]->get_current_tab();
		front = current >= 0 ? dock_slots[i]->get_dock(current) : nullptr;
	}

	for (EditorDock *dock : all_docks) {
		unpin_dock(dock);
	}
	if (front && front->unpinned) {
		floating_docks->show_dock(front);
	}
}

void EditorDockManager::set_docks_visible(bool in_show) {
	if (docks_visible == in_show) {
		return;
	}
	docks_visible = in_show;
	floating_docks->set_visible(in_show);
	for (int i = 0; i < EditorDock::DOCK_SLOT_MAX; i++) {
		// Show and hide in reverse order due to the SplitContainer prioritizing the last split offset.
		dock_slots[docks_visible ? i : EditorDock::DOCK_SLOT_MAX - i - 1]->update_visibility();
	}
	_update_layout();
}

bool EditorDockManager::are_docks_visible() const {
	return docks_visible;
}

void EditorDockManager::update_tab_styles() {
	for (EditorDock *dock : all_docks) {
		dock->update_tab_style();
	}
}

void EditorDockManager::set_tab_icon_max_width(int in_max_width) {
	for (int i = 0; i < EditorDock::DOCK_SLOT_MAX; i++) {
		dock_slots[i]->add_theme_constant_override(CACHED_NAME("icon_max_width"), in_max_width);
	}
}

void EditorDockManager::_register_split(DockSplitContainer **in_var_arg, DockSplitContainer *in_split) {
	*in_var_arg = in_split;
	in_split->connect("dragged", member_callable(this, &EditorDockManager::_dock_split_dragged));
}

void EditorDockManager::add_vsplit(DockSplitContainer *in_split) {
	vsplits.push_back(in_split);
	in_split->connect("dragged", member_callable(this, &EditorDockManager::_dock_split_dragged));
}

void EditorDockManager::register_dock_slot(DockTabContainer *in_tab_container) {
	RETURN_IF_NULL(in_tab_container);
	dock_slots[in_tab_container->dock_slot] = in_tab_container;

	in_tab_container->set_dock_context_popup(dock_context_popup);
	in_tab_container->connect("tab_changed", member_callable(this, &EditorDockManager::_update_layout).unbind(1));
	in_tab_container->connect("active_tab_rearranged", member_callable(this, &EditorDockManager::_update_layout).unbind(1));
}

int EditorDockManager::get_vsplit_count() const {
	return vsplits.size();
}

PopupMenu *EditorDockManager::get_docks_menu() {
	return docks_menu;
}

EditorDockManager::EditorDockManager() {
	singleton = this;

	closed_dock_parent = heap_new(Control);
	closed_dock_parent->hide();
	EditorNode::get_singleton()->get_gui_base()->add_child(closed_dock_parent);

	dock_context_popup = heap_new(DockContextPopup);
	EditorNode::get_singleton()->get_gui_base()->add_child(dock_context_popup);
	EditorNode::get_singleton()->add_child(heap_new(DockShortcutHandler));

	docks_menu = heap_new(PopupMenu);
	docks_menu->set_hide_on_item_selection(false);
	docks_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorDockManager::_docks_menu_option));
	EditorNode::get_singleton()->get_gui_base()->connect(SCENE_NAME(theme_changed), member_callable(this, &EditorDockManager::update_docks_menu));
}

////////////////////////////////////////////////
////////////////////////////////////////////////

void DockContextPopup::_notification(int in_what) {
	switch (in_what) {
		case Control::NOTIFICATION_LAYOUT_DIRECTION_CHANGED:
		case NOTIFICATION_TRANSLATION_CHANGED:
		case NOTIFICATION_THEME_CHANGED: {
			if (make_float_button) {
				make_float_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("MakeFloating")));
			}
			if (is_layout_rtl()) {
				tab_move_left_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Forward")));
				tab_move_right_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Back")));
				tab_move_left_button->set_tooltip_text(TTR("Move this dock right one tab."));
				tab_move_right_button->set_tooltip_text(TTR("Move this dock left one tab."));
			} else {
				tab_move_left_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Back")));
				tab_move_right_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Forward")));
				tab_move_left_button->set_tooltip_text(TTR("Move this dock left one tab."));
				tab_move_right_button->set_tooltip_text(TTR("Move this dock right one tab."));
			}
			close_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Close")));
		} break;
	}
}

void DockContextPopup::_slot_clicked(int in_slot) {
	DockTabContainer *target_tab_container = dock_manager->dock_slots[in_slot];
	if (context_dock->get_parent_container() != target_tab_container) {
		dock_manager->_move_dock(context_dock, target_tab_container, target_tab_container->get_tab_count());
		dock_manager->_update_layout();
		hide();
	}
}

void DockContextPopup::_tab_move_left() {
	TabContainer *tab_container = context_dock->get_parent_container();
	if (!tab_container) {
		return;
	}
	int new_index = tab_container->get_tab_idx_from_control(context_dock) - 1;
	context_dock->set_tab_index(new_index, true);
	dock_manager->_update_layout();
	dock_select->queue_redraw();
}

void DockContextPopup::_tab_move_right() {
	TabContainer *tab_container = context_dock->get_parent_container();
	if (!tab_container) {
		return;
	}
	int new_index = tab_container->get_tab_idx_from_control(context_dock) + 1;
	context_dock->set_tab_index(new_index, true);
	dock_manager->_update_layout();
	dock_select->queue_redraw();
}

void DockContextPopup::_close_dock() {
	hide();
	dock_manager->close_dock(context_dock);
}

void DockContextPopup::_unpin_dock() {
	hide();
	dock_manager->unpin_dock(context_dock);
}

void DockContextPopup::_float_dock() {
	hide();
	dock_manager->_open_dock_in_window(context_dock);
}

void DockContextPopup::_update_buttons() {
	unpin_button->set_disabled(!dock_manager->can_unpin_dock(context_dock));
	unpin_button->set_tooltip_text(unpin_button->is_disabled() ? TTRC("This dock stays in its bar.") : TTRC("Float this dock over the viewport."));
	if (context_dock->global || context_dock->closable) {
		close_button->set_tooltip_text(TTRC("Close this dock."));
		close_button->set_disabled(false);
	} else {
		close_button->set_tooltip_text(TTRC("This dock can't be closed."));
		close_button->set_disabled(true);
	}
	if (EditorNode::get_singleton()->is_multi_window_enabled()) {
		if (!(context_dock->available_layouts & EditorDock::DOCK_LAYOUT_FLOATING)) {
			make_float_button->set_tooltip_text(TTRC("This dock does not support floating."));
			make_float_button->set_disabled(true);
		} else {
			make_float_button->set_tooltip_text(TTRC("Make this dock floating."));
			make_float_button->set_disabled(false);
		}
	}

	// Update tab move buttons.
	tab_move_left_button->set_disabled(true);
	tab_move_right_button->set_disabled(true);
	DockTabContainer *context_tab_container = context_dock->get_parent_container();
	if (context_tab_container && context_tab_container->get_tab_count() > 0) {
		int context_tab_index = context_tab_container->get_tab_idx_from_control(context_dock);
		tab_move_left_button->set_disabled(context_tab_index == 0);
		tab_move_right_button->set_disabled(context_tab_index >= context_tab_container->get_tab_count() - 1);
	}
	reset_size();
}

void DockContextPopup::set_dock(EditorDock *in_dock) {
	context_dock = in_dock;
	dock_select->context_dock = in_dock;
	_update_buttons();
}

void DockContextPopup::docks_updated() {
	if (!is_visible()) {
		return;
	}
	_update_buttons();
}

DockContextPopup::DockContextPopup() {
	dock_manager = EditorDockManager::get_singleton();

	dock_select_popup_vb = heap_new(VBoxContainer);
	add_child(dock_select_popup_vb);

	HBoxContainer *header_hb = heap_new(HBoxContainer);
	tab_move_left_button = heap_new(Button);
	tab_move_left_button->set_accessibility_name(TTRC("Move Tab Left"));
	tab_move_left_button->set_flat(true);
	tab_move_left_button->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	tab_move_left_button->connect(SCENE_NAME(pressed), member_callable(this, &DockContextPopup::_tab_move_left));
	header_hb->add_child(tab_move_left_button);

	Label *position_label = heap_new(Label);
	position_label->set_text(TTRC("Dock Position"));
	position_label->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	position_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	header_hb->add_child(position_label);

	tab_move_right_button = heap_new(Button);
	tab_move_right_button->set_accessibility_name(TTRC("Move Tab Right"));
	tab_move_right_button->set_flat(true);
	tab_move_right_button->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	tab_move_right_button->connect(SCENE_NAME(pressed), member_callable(this, &DockContextPopup::_tab_move_right));

	header_hb->add_child(tab_move_right_button);
	dock_select_popup_vb->add_child(header_hb);

	dock_select = heap_new(DockSlotGrid);
	dock_select_popup_vb->add_child(dock_select);
	dock_select->connect("slot_clicked", member_callable(this, &DockContextPopup::_slot_clicked));

	Control *separator = heap_new(Control);
	separator->set_custom_minimum_size(Vector2(0, 8 * EDSCALE));
	dock_select_popup_vb->add_child(separator);

	unpin_button = heap_new(Button);
	unpin_button->set_text(TTRC("Unpin"));
	unpin_button->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	unpin_button->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	unpin_button->connect(SCENE_NAME(pressed), member_callable(this, &DockContextPopup::_unpin_dock));
	dock_select_popup_vb->add_child(unpin_button);

	make_float_button = heap_new(Button);
	make_float_button->set_text(TTRC("Make Floating"));
	if (!EditorNode::get_singleton()->is_multi_window_enabled()) {
		make_float_button->set_disabled(true);
		make_float_button->set_tooltip_text(EditorNode::get_singleton()->get_multiwindow_support_tooltip_text());
	}
	make_float_button->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	make_float_button->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	make_float_button->connect(SCENE_NAME(pressed), member_callable(this, &DockContextPopup::_float_dock));
	dock_select_popup_vb->add_child(make_float_button);

	close_button = heap_new(Button);
	close_button->set_text(TTRC("Close"));
	close_button->set_focus_mode(Control::FOCUS_ACCESSIBILITY);
	close_button->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	close_button->connect(SCENE_NAME(pressed), member_callable(this, &DockContextPopup::_close_dock));
	dock_select_popup_vb->add_child(close_button);
}

void DockShortcutHandler::shortcut_input(const Ref<InputEvent> &in_event) {
	if (in_event.is_null() || !in_event->is_pressed() || in_event->is_echo()) {
		return;
	}

	for (EditorDock *dock : EditorDockManager::get_singleton()->all_docks) {
		const Ref<Shortcut> &dock_shortcut = dock->get_dock_shortcut();
		if (dock_shortcut.is_valid() && dock_shortcut->matches_event(in_event)) {
			bool was_visible = dock->is_visible();
			if (!dock->transient || dock->is_open) {
				EditorDockManager::get_singleton()->force_focus_dock(dock);
			}
			DockTabContainer *dock_container = dock->get_parent_container();
			if (dock_container) {
				dock_container->dock_focused(dock, was_visible);
			}
			get_viewport()->set_input_as_handled();
			break;
		}
	}
}

void DockSlotGrid::_update_rect_cache() {
	for (int i = 0; i < EditorDock::DOCK_SLOT_MAX; i++) {
		Rect2 rect = EditorDockManager::get_singleton()->dock_slots[i]->grid_rect;
		if (is_layout_rtl()) {
			rect.position.x = GRID_SIZE.x - rect.position.x - rect.size.x;
		}
		rect.position = rect.position * CELL_SIZE * EDSCALE + (rect.position + Vector2i(0, 1)) * MARGINS * EDSCALE;
		rect.size = rect.size * CELL_SIZE * EDSCALE + (rect.size - Vector2i(1, 1)) * MARGINS * EDSCALE;
		rect_cache[i] = rect;
	}
}

void DockSlotGrid::register_members() {
	ADD_SIGNAL(MethodInfo("slot_clicked", PropertyInfo(Variant::INT, "slot")));
}

void DockSlotGrid::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED:
		case NOTIFICATION_TRANSLATION_CHANGED: {
			rect_cache_dirty = true;
		} break;

		case NOTIFICATION_DRAW: {
			if (rect_cache_dirty) {
				_update_rect_cache();
				rect_cache_dirty = false;
			}
			Color used_dock_color = Color(0.6, 0.6, 0.6, 0.8);
			Color hovered_dock_color = Color(0.8, 0.8, 0.8, 0.8);
			Color tab_selected_color = get_theme_color(CACHED_NAME("mono_color"), EditorStringName(Editor));
			Color tab_unselected_color = used_dock_color;
			Color unused_dock_color = used_dock_color;
			unused_dock_color.a = 0.4;
			Color unusable_dock_color = unused_dock_color;
			unusable_dock_color.a = 0.1;
			Color tab_unusable_color = unusable_dock_color;

			TabContainer *context_tab_container = context_dock->get_parent_container();
			int context_tab_index = -1;
			if (context_tab_container && context_tab_container->get_tab_count() > 0) {
				context_tab_index = context_tab_container->get_tab_idx_from_control(context_dock);
			}

			for (int i = 0; i < EditorDock::DOCK_SLOT_MAX; i++) {
				const Rect2i slot_rect = rect_cache[i];
				int max_tabs = EditorDockManager::get_singleton()->dock_slots[i]->grid_rect.size.x * TABS_PER_CELL;

				DockTabContainer *dock_slot = EditorDockManager::get_singleton()->dock_slots[i];
				bool is_context_slot = context_tab_container == dock_slot;
				bool is_slot_available = context_dock->available_layouts & dock_slot->layout;
				int tabs_to_draw = MIN(max_tabs, dock_slot->get_tab_count());

				if (i == context_dock->dock_slot_index) {
					draw_rect(slot_rect, tab_selected_color);
				} else if (!is_slot_available) {
					draw_rect(slot_rect, unusable_dock_color);
				} else if (i == hovered_slot) {
					draw_rect(slot_rect, hovered_dock_color);
				} else if (tabs_to_draw == 0) {
					draw_rect(slot_rect, unused_dock_color);
				} else {
					draw_rect(slot_rect, used_dock_color);
				}

				real_t tab_width = ((slot_rect.size.x - (max_tabs - 1) * TAB_MARGIN * EDSCALE) / max_tabs);
				real_t initial_offset = (slot_rect.size.x - (max_tabs * tab_width + (max_tabs - 1) * TAB_MARGIN * EDSCALE)) * 0.5;

				for (int j = 0; j < tabs_to_draw; j++) {
					real_t pos_x = is_layout_rtl()
							? slot_rect.size.x - (initial_offset + (j + 1) * tab_width + j * TAB_MARGIN * EDSCALE)
							: initial_offset + j * (tab_width + TAB_MARGIN * EDSCALE);
					const Rect2 tab_rect = Rect2(slot_rect.position + Vector2(pos_x, -MARGINS.y * EDSCALE + MARGINS.y * EDSCALE / 4), Vector2(tab_width, MARGINS.y * EDSCALE / 2));
					if (is_context_slot && context_tab_index == j) {
						draw_rect(tab_rect, tab_selected_color);
					} else if (is_slot_available) {
						draw_rect(tab_rect, tab_unselected_color);
					} else {
						draw_rect(tab_rect, tab_unusable_color);
					}
				}
			}
		} break;

		case NOTIFICATION_MOUSE_EXIT: {
			if (hovered_slot > -1) {
				EditorDockManager::get_singleton()->set_dock_slot_highlighted(hovered_slot, false);
				hovered_slot = -1;
				queue_redraw();
			}
		} break;
	}
}

void DockSlotGrid::gui_input(const Ref<InputEvent> &in_event) {
	Ref<InputEventMouse> me = in_event;
	if (me.is_valid()) {
		Vector2 point = me->get_position();

		int over_dock_slot = -1;
		for (int i = 0; i < EditorDock::DOCK_SLOT_MAX; i++) {
			if (rect_cache[i].has_point(point)) {
				over_dock_slot = i;
				break;
			}
		}

		if (over_dock_slot != hovered_slot) {
			if (hovered_slot != -1) {
				EditorDockManager::get_singleton()->set_dock_slot_highlighted(hovered_slot, false);
			}
			hovered_slot = over_dock_slot;
			if (hovered_slot != -1 && hovered_slot != context_dock->dock_slot_index &&
					context_dock->available_layouts & EditorDockManager::get_singleton()->dock_slots[hovered_slot]->layout) {
				EditorDockManager::get_singleton()->set_dock_slot_highlighted(hovered_slot, true);
			}
			queue_redraw();
		}

		if (over_dock_slot == -1) {
			return;
		}

		Ref<InputEventMouseButton> mb = me;
		DockTabContainer *target_tab_container = EditorDockManager::get_singleton()->dock_slots[over_dock_slot];
		if (context_dock->get_parent_container() == target_tab_container) {
			return;
		}

		if (!(context_dock->available_layouts & target_tab_container->layout)) {
			return;
		}

		if (mb.is_valid() && mb->get_button_index() == MouseButton::LEFT && mb->is_pressed()) {
			emit_signal("slot_clicked", over_dock_slot);
		}
	}
}

Size2 DockSlotGrid::get_minimum_size() const {
	return GRID_SIZE * CELL_SIZE * EDSCALE + (GRID_SIZE - Vector2i(1, 0)) * MARGINS * EDSCALE;
}
