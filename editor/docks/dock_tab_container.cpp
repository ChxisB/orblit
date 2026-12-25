/**************************************************************************/
/*  dock_tab_container.cpp                                                */

#include "dock_tab_container.h"

#include "core/object/callable_mp.h"
#include "editor/docks/editor_dock.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/resources/style_box_flat.h"
#include "systems/rendering/rendering_system.h"

bool EditorDockDragHint::can_drop_data(const Point2 &in_point, const Variant &in_data_arg) const {
	return can_drop_dock;
}

void EditorDockDragHint::drop_data(const Point2 &in_point, const Variant &in_data_arg) {
	// Drop dock into last spot if not over tabbar.
	if (mouse_inside_tabbar) {
		drop_tabbar->_handle_drop_data("tab_container_tab", in_point - (drop_tabbar->get_global_position() - get_global_position()), in_data_arg, member_callable(this, &EditorDockDragHint::_drag_move_tab), member_callable(this, &EditorDockDragHint::_drag_move_tab_from));
	} else {
		EditorDockManager *dock_manager = EditorDockManager::get_singleton();
		if (mouse_margin_index == -1) {
			dock_manager->_move_dock(dock_manager->_get_dock_tab_dragged(), dock_container, drop_tabbar->get_tab_count());
		} else {
			DockTabContainer *target_container = EditorDockManager::get_singleton()->get_dock_container(mouse_margin_target_slot);
			dock_manager->_move_dock(dock_manager->_get_dock_tab_dragged(), target_container, target_container->get_tab_count());
		}
	}
}

void EditorDockDragHint::_drag_move_tab(int in_from_index, int in_to_index) {
	dock_container->get_dock(in_from_index)->set_tab_index(in_to_index, true);
}

void EditorDockDragHint::_drag_move_tab_from(TabBar *in_from_tabbar, int in_from_index, int in_to_index) {
	EditorDockManager *dock_manager = EditorDockManager::get_singleton();
	dock_manager->_move_dock(dock_manager->_get_dock_tab_dragged(), dock_container, in_to_index);
}

void EditorDockDragHint::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	Ref<InputEventMouseMotion> mm = in_event;
	if (mm.is_valid()) {
		if (mouse_inside_tabbar) {
			// Always redraw, to update tab indicators.
			queue_redraw();
		}
		const Point2 pos = mm->get_position();
		mouse_inside_tabbar = drop_tabbar_parent->get_global_rect().has_point(mm->get_global_position());

		if (mouse_inside_tabbar) {
			mouse_margin_index = -1;
			return;
		}
		const Vector2 size = get_size();

		int new_margin_index = -1;
		if (pos.x < size.x * SIDE_DROP_MARGIN && dock_container) {
			new_margin_index = SIDE_LEFT;
		} else if (pos.x > size.x * (1.0 - SIDE_DROP_MARGIN)) {
			new_margin_index = SIDE_RIGHT;
		} else if (pos.y < size.y * SIDE_DROP_MARGIN) {
			new_margin_index = SIDE_TOP;
		} else if (pos.y > size.y * (1.0 - SIDE_DROP_MARGIN)) {
			new_margin_index = SIDE_BOTTOM;
		}
		if (new_margin_index > -1) {
			mouse_margin_target_slot = dock_container->get_margin_drop_slot(new_margin_index);
			if (mouse_margin_target_slot == -1) {
				new_margin_index = -1;
			} else {
				EditorDock *dragged_dock = EditorDockManager::get_singleton()->_get_dock_tab_dragged();
				DockTabContainer *target_container = EditorDockManager::get_singleton()->get_dock_container(mouse_margin_target_slot);
				if (!dragged_dock->can_move_to(target_container)) {
					new_margin_index = -1;
				}
			}
		}

		if (new_margin_index != mouse_margin_index) {
			mouse_margin_index = new_margin_index;
			queue_redraw();
		}
	}
}

void EditorDockDragHint::set_slot(DockTabContainer *in_slot) {
	dock_container = in_slot;
	drop_tabbar = in_slot->get_tab_bar();
	drop_tabbar_parent = (Control *)in_slot->get_internal_container();
}

void EditorDockDragHint::set_highlighted(bool in_highlighted) {
	if (highlighted == in_highlighted) {
		return;
	}
	highlighted = in_highlighted;
	queue_redraw();
}

int EditorDockDragHint::_get_drop_radius() const {
	// Themes without docks as islands have no such constant, and keep the corner setting.
	if (has_theme_constant(CACHED_NAME("island_radius"), EditorStringName(Editor))) {
		return get_theme_constant(CACHED_NAME("island_radius"), EditorStringName(Editor));
	}
	return EDSCALE * GET_EDITOR_SETTING("interface/theme/corner_radius").operator int();
}

void EditorDockDragHint::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			const Color valid_drop_color = get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor));
			dock_drop_highlight->set_border_color(valid_drop_color);
			dock_drop_highlight->set_bg_color(valid_drop_color * Color(1, 1, 1, 0.08));
			dock_drop_highlight->set_corner_radius_all(_get_drop_radius());
			if (mouse_inside) {
				queue_redraw();
			}
		} break;

		case NOTIFICATION_MOUSE_ENTER:
		case NOTIFICATION_MOUSE_EXIT: {
			mouse_inside = in_what == NOTIFICATION_MOUSE_ENTER;
			queue_redraw();
		} break;

		case NOTIFICATION_DRAG_BEGIN: {
			EditorDock *dragged_dock = EditorDockManager::get_singleton()->_get_dock_tab_dragged();
			if (!dragged_dock) {
				return;
			}

			can_drop_dock = dragged_dock->can_move_to(dock_container);

		} break;
		case NOTIFICATION_DRAG_END: {
			EditorDockManager::get_singleton()->_dock_drag_stopped();
			can_drop_dock = false;
			mouse_inside = false;
			highlighted = false;
			mouse_margin_index = -1;
			hide();
		} break;

		case NOTIFICATION_DRAW: {
			if (!highlighted && (!can_drop_dock || !mouse_inside)) {
				return;
			}

			const Vector2 size = get_size();
			Rect2 dock_rect = Rect2(Point2(), size);
			if (mouse_margin_index == SIDE_LEFT) {
				dock_rect.size.x = size.x * SIDE_DROP_MARGIN;
			} else if (mouse_margin_index == SIDE_RIGHT) {
				dock_rect.position.x = size.x * (1.0 - SIDE_DROP_MARGIN);
				dock_rect.size.x = size.x * 0.2;
			} else if (mouse_margin_index == SIDE_TOP) {
				dock_rect.size.y = size.y * SIDE_DROP_MARGIN;
			} else if (mouse_margin_index == SIDE_BOTTOM) {
				dock_rect.position.y = size.y * (1.0 - SIDE_DROP_MARGIN);
				dock_rect.size.y = size.y * 0.2;
			}
			// Draw highlights around docks that can be dropped.
			dock_rect = dock_rect.grow(2 * EDSCALE);
			draw_style_box(dock_drop_highlight, dock_rect);

			// Only display tabbar hint if the mouse is over the tabbar.
			if (mouse_inside_tabbar) {
				draw_set_transform(Vector2(drop_tabbar->get_global_position().x - get_global_position().x, drop_tabbar_parent->get_position().y)); // The TabBar isn't always on top.
				drop_tabbar->_draw_tab_drop(get_canvas_item());
			}
		} break;
	}
}

EditorDockDragHint::EditorDockDragHint() {
	set_as_top_level(true);
	hide();

	dock_drop_highlight.instantiate();
	dock_drop_highlight->set_border_width_all(Math::round(2 * EDSCALE));
}

void DockTabContainer::_pre_popup(const Size2i &in_size_arg) {
	dock_context_popup->set_dock(get_dock(get_current_tab()));
}

void DockTabContainer::_tab_rmb_clicked(int in_tab_idx) {
	EditorDock *hovered_dock = get_dock(in_tab_idx);
	if (!hovered_dock) {
		return;
	}

	// Right click context menu.
	dock_context_popup->set_dock(hovered_dock);
	dock_context_popup->set_position(get_tab_bar()->get_screen_position() + get_tab_bar()->get_local_mouse_position());
	dock_context_popup->popup();
}

void DockTabContainer::_tab_clicked() {
	EditorDock *current_dock = get_dock(get_current_tab());
	if (!current_dock) {
		return;
	}
	EditorDockManager::get_singleton()->force_focus_dock(current_dock);
}

void DockTabContainer::_notification(int in_what) {
	if (in_what == NOTIFICATION_POSTINITIALIZE) {
		connect("pre_popup_pressed", member_callable(this, &DockTabContainer::_pre_popup).bind(Size2i()));
		connect("child_order_changed", member_callable(this, &DockTabContainer::update_visibility));
	}
	// Every change of tab, size or theme sorts the children.
	if (in_what == NOTIFICATION_SORT_CHILDREN && ring.is_valid()) {
		RS::get_singleton()->canvas_item_clear(ring);
		if (Control *current = get_current_tab_control()) {
			get_theme_stylebox(SCENE_NAME(panel), CACHED_NAME("IslandRing"))->draw(ring, current->get_rect());
		}
	}
}

void DockTabContainer::update_visibility() {
	// Hide the dock container if there are no tabs.
	set_visible(EditorDockManager::get_singleton()->are_docks_visible() && get_tab_count() > 0);
}

DockTabContainer::TabStyle DockTabContainer::get_tab_style() const {
	return (TabStyle)GET_EDITOR_SETTING("interface/editor/docks/dock_tab_style").operator int();
}

bool DockTabContainer::can_switch_dock() const {
	return EditorDockManager::get_singleton()->are_docks_visible();
}

void DockTabContainer::add_margin_valid_drop(int in_margin, int in_target_dock_slot) {
	ASSERT_IN_DEV_BUILD(!valid_drop_margins.has(in_margin));
	valid_drop_margins[in_margin] = in_target_dock_slot;
}

int DockTabContainer::get_margin_drop_slot(int in_margin) const {
	const int *target_slot = valid_drop_margins.getptr(in_margin);
	if (!target_slot) {
		return -1;
	}
	DockTabContainer *tab_container = EditorDockManager::get_singleton()->get_dock_container(*target_slot);
	if (!tab_container->is_visible()) {
		return *target_slot;
	}
	return -1;
}

void DockTabContainer::save_docks_to_config(Ref<ConfigFile> in_layout, const String &in_section) {
	PackedStringArray names;
	names.reserve_exact(get_tab_count());
	for (int i = 0; i < get_tab_count(); i++) {
		const String name = get_dock(i)->get_effective_layout_key();
		names.append(name);
	}

	const String config_key = DockTabContainer::get_config_key(dock_slot);
	if (!names.is_empty()) {
		in_layout->set_value(in_section, config_key, String(",").join(names));
	} else if (in_layout->has_section_key(in_section, config_key)) {
		in_layout->erase_section_key(in_section, config_key);
	}

	const String tab_key = config_key + "_selected_tab_idx";
	int selected_tab_idx = get_current_tab();
	if (selected_tab_idx >= 0) {
		in_layout->set_value(in_section, tab_key, selected_tab_idx);
	} else if (in_layout->has_section_key(in_section, tab_key)) {
		in_layout->erase_section_key(in_section, tab_key);
	}
}

void DockTabContainer::load_selected_tab(int in_idx_arg) {
	EditorDock *selected_dock = get_dock(in_idx_arg);
	if (!selected_dock) {
		return;
	}
	set_block_signals(true);
	set_current_tab(in_idx_arg);
	set_block_signals(false);
}

void DockTabContainer::set_dock_context_popup(DockContextPopup *in_popup) {
	dock_context_popup = in_popup;
	set_popup(dock_context_popup);
}

void DockTabContainer::move_dock_index(EditorDock *in_dock, int in_to_index, bool in_set_current) {
	set_block_signals(true);
	int target_index = CLAMP(in_to_index, 0, get_tab_count() - 1);
	move_child(in_dock, get_dock(target_index)->get_index(false));

	if (in_set_current && !in_dock->is_visible_in_stage()) {
		set_current_tab(target_index);
	}
	set_block_signals(false);
}

EditorDock *DockTabContainer::get_dock(int in_idx_arg) const {
	return Object::cast_to<EditorDock>(get_tab_control(in_idx_arg));
}

EditorDock *DockTabContainer::get_dock_by_name(const String &in_name_arg) const {
	for (int i = 0; i < get_tab_count(); i++) {
		EditorDock *dock = get_dock(i);
		CONTINUE_IF(!dock);
		if (dock->get_display_title() == in_name_arg) {
			return dock;
		}
	}
	return nullptr;
}

void DockTabContainer::show_drag_hint() {
	if (!is_visible_in_stage()) {
		return;
	}
	drag_hint->set_rect(get_drag_hint_rect());
	drag_hint->show();
}

Rect2 DockTabContainer::get_default_floating_dock_rect(EditorDock *in_dock) {
	Size2 borders = Size2(4, 4) * EDSCALE;
	Rect2 ret;
	ret.position = in_dock->get_screen_position();
	ret.size = in_dock->get_size() + borders * 2;
	return ret;
}

DockTabContainer::~DockTabContainer() {
	if (ring.is_valid()) {
		RS::get_singleton()->free_rid(ring);
	}
}

DockTabContainer::DockTabContainer(int in_slot) {
	RETURN_IF_BAD_INDEX(in_slot, EditorDock::DOCK_SLOT_MAX);
	dock_slot = in_slot;
	set_theme_type_variation("DockTabContainer");

	// The main screen's content has no padding round it. Its viewport is ringed where it is framed.
	if (dock_slot != EditorDock::DOCK_SLOT_MAIN_SCREEN) {
		ring = RS::get_singleton()->canvas_item_create();
		RS::get_singleton()->canvas_item_set_parent(ring, get_canvas_item());
		// Over every dock.
		RS::get_singleton()->canvas_item_set_draw_index(ring, INT32_MAX);
	}

	set_drag_to_rearrange_enabled(true);
	set_tabs_rearrange_group(1);
	hide();

	drag_hint = heap_new(EditorDockDragHint);
	drag_hint->set_slot(this);
	drag_hint->hide();
	EditorNode::get_singleton()->get_gui_base()->add_child(drag_hint);

	get_tab_bar()->set_switch_on_release(true);
	get_tab_bar()->connect("tab_rmb_clicked", member_callable(this, &DockTabContainer::_tab_rmb_clicked));
	get_tab_bar()->connect("tab_clicked", member_callable(this, &DockTabContainer::_tab_clicked).unbind(1));
}

Rect2 SideDockTabContainer::get_floating_dock_rect(EditorDock *in_dock) {
	if (in_dock->is_visible_in_stage()) {
		return DockTabContainer::get_default_floating_dock_rect(in_dock);
	}
	const float tab_bar_height = get_tab_bar()->get_size().y;
	return Rect2(get_screen_position() + Vector2(0, tab_bar_height), get_size() - Vector2(0, tab_bar_height));
}

SideDockTabContainer::SideDockTabContainer(int in_slot, const Rect2i &in_slot_rect) :
		DockTabContainer(in_slot) {
	grid_rect = in_slot_rect;
	set_custom_minimum_size(Size2(170 * EDSCALE, 0));
	set_v_size_flags(Control::SIZE_EXPAND_FILL);
	set_use_hidden_tabs_for_min_size(true);
}

Rect2 BottomSideDockTabContainer::get_floating_dock_rect(EditorDock *in_dock) {
	if (in_dock->is_visible_in_stage()) {
		return DockTabContainer::get_default_floating_dock_rect(in_dock);
	}
	const float tab_bar_height = get_tab_bar()->get_size().y;
	return Rect2(get_screen_position() + Vector2(0, tab_bar_height), get_size() - Vector2(0, tab_bar_height));
}

BottomSideDockTabContainer::BottomSideDockTabContainer(int in_slot, const Rect2i &in_slot_rect) :
		DockTabContainer(in_slot) {
	grid_rect = in_slot_rect;
	layout = EditorDock::DOCK_LAYOUT_HORIZONTAL;

	set_custom_minimum_size(Size2(0, 170 * EDSCALE));
	set_h_size_flags(Control::SIZE_EXPAND_FILL);
	set_use_hidden_tabs_for_min_size(true);
}
