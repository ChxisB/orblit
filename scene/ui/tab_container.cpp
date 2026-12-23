/**************************************************************************/
/*  tab_container.cpp                                                     */

#include "tab_container.h"

#include "core/input/input_event.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/popup.h"
#include "systems/display/accessibility_system.h"

bool TabContainer::_is_tab_bar_owned() const {
	return internal_container->get_parent() == this;
}

TabContainer::CachedTab *TabContainer::get_pending_tab(int in_idx_arg) const {
	if (in_idx_arg >= pending_tabs.size()) {
		RETURN_VALUE_IF(pending_tabs.resize(in_idx_arg + 1) != OK, nullptr);
	}
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, pending_tabs.size(), nullptr);

	return pending_tabs.ptrw() + in_idx_arg;
}

int TabContainer::_get_internal_container_height() const {
	int height = 0;
	if (tabs_visible && (get_tab_count() > 0 || internal_container->get_child_count() != 1)) {
		height = internal_container->get_bound_minimum_size().height + theme_cache.tabbar_style->get_margin(SIDE_TOP) + theme_cache.tabbar_style->get_margin(SIDE_BOTTOM);
	}

	return height;
}

Control *TabContainer::_as_tab_control(Entity *in_child) const {
	Control *control = as_sortable_control(in_child, SortableVisibilityMode::IGNORE);
	if (!control || control == internal_container || children_removing.has(control)) {
		return nullptr;
	}
	return control;
}

void TabContainer::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	List<PropertyInfo> properties;
	property_helper.get_property_list(&properties);

	for (PropertyInfo &info : properties) {
		int index;
		if (info.name.ends_with("title") && property_helper.is_property_valid(info.name, &index)) {
			Control *tab_control = get_tab_control(index);
			RETURN_IF_NULL(tab_control);
			if (get_tab_title(index) == tab_control->get_name()) {
				// Don't store default title.
				info.usage &= ~PROPERTY_USAGE_STORAGE;
			}
		}
		in_list_arg->push_back(info);
	}
}

bool TabContainer::_property_get_revert(const StringName &in_name_arg, Variant &out_property) const {
	const String sname = in_name_arg;

	int index;
	if (sname.ends_with("title") && property_helper.is_property_valid(sname, &index)) {
		Control *tab_control = get_tab_control(index);
		RETURN_VALUE_IF_NULL(tab_control, false);
		out_property = String(tab_control->get_name());
		return true;
	}
	return property_helper.property_get_revert(in_name_arg, out_property);
}

void TabContainer::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_EXIT_STAGE:
		case NOTIFICATION_ACCESSIBILITY_INVALIDATE: {
			tab_panels.clear();
		} break;

		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			RID ae = get_accessibility_element();
			RETURN_IF(ae.is_null());

			int tab_index = 0;
			int tab_cur = tab_bar->get_current_tab();
			for (int i = 0; i < get_child_count(); i++) {
				Entity *child_node = get_child(i);
				Window *child_wnd = Object::cast_to<Window>(child_node);
				if (child_wnd && !child_wnd->is_embedded()) {
					continue;
				}
				if (child_node->is_part_of_edited_scene()) {
					continue;
				}
				Control *control = _as_tab_control(child_node);
				if (!control) {
					AccessibilitySystem::get_singleton()->update_add_child(ae, child_node->get_accessibility_element());
				} else {
					if (!tab_panels.has(child_node)) {
						tab_panels[child_node] = AccessibilitySystem::get_singleton()->create_sub_element(ae, AccessibilitySystemEnums::AccessibilityRole::ROLE_TAB_PANEL);
					}
					RID panel = tab_panels[child_node];
					RID tab = tab_bar->get_tab_accessibility_element(tab_index);

					AccessibilitySystem::get_singleton()->update_add_related_controls(tab, panel);
					AccessibilitySystem::get_singleton()->update_add_related_labeled_by(panel, tab);
					AccessibilitySystem::get_singleton()->update_set_flag(panel, AccessibilitySystemEnums::AccessibilityFlags::FLAG_HIDDEN, tab_index != tab_cur);
					AccessibilitySystem::get_singleton()->update_add_child(panel, child_node->get_accessibility_element());

					tab_index++;
				}
			}
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			// If some nodes happen to be renamed outside the tree, the tab names need to be updated manually.
			if (get_tab_count() > 0) {
				_refresh_tab_names();
			}

			if (setup_current_tab >= -1) {
				set_current_tab(setup_current_tab);
				setup_current_tab = -2;
			}
		} break;

		case NOTIFICATION_START:
		case NOTIFICATION_RESIZED: {
			_update_margins();
			if (_get_side_control()) {
				// The least width on each side is held at the new size.
				_repaint();
			}
		} break;

		case NOTIFICATION_DRAW: {
			RID canvas = get_canvas_item();
			Size2 size = get_size();

			// Draw only the tab area if the header is hidden.
			if (!tabs_visible || !_is_tab_bar_owned()) {
				theme_cache.panel_style->draw(canvas, Rect2(0, 0, size.width, size.height));
				return;
			}
			int header_height = _get_internal_container_height();
			int header_voffset = int(tabs_position == POSITION_BOTTOM) * (size.height - header_height);

			// Draw background for the tabbar.
			theme_cache.tabbar_style->draw(canvas, Rect2(0, header_voffset, size.width, header_height));
			// Draw the background for the tab's content.
			theme_cache.panel_style->draw(canvas, Rect2(0, int(tabs_position == POSITION_TOP) * header_height, size.width, size.height - header_height));
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (!is_visible()) {
				return;
			}

			updating_visibility = true;

			// As the visibility change notification will be triggered for all children soon after,
			// beat it to the punch and make sure that the correct node is the only one visible first.
			// Otherwise, it can prevent a tab change done right before this container was made visible.
			Vector<Control *> controls = _get_tab_controls();
			int current = setup_current_tab > -2 ? setup_current_tab : get_current_tab();
			const Control *side = _get_side_control();
			for (int i = 0; i < controls.size(); i++) {
				controls[i]->set_visible(i == current || controls[i] == side);
			}

			updating_visibility = false;
			_maximum_size_changed();
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED:
		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED: {
			if (popup_button) {
				popup_button->set_button_icon(theme_cache.menu_icon);
				internal_container->move_child(popup_button, is_layout_rtl() ? 0 : 1);
			}

			_update_margins();
			member_callable(this, &TabContainer::_repaint).call_deferred();
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			theme_changing = true;
			member_callable(this, &TabContainer::_on_theme_changed).call_deferred(); // Wait until all changed theme.
		} break;
	}
}

void TabContainer::_on_theme_changed() {
	if (!theme_changing) {
		return;
	}

	tab_bar->begin_bulk_theme_override();

	tab_bar->add_theme_style_override(CACHED_NAME("tab_unselected"), theme_cache.tab_unselected_style);
	tab_bar->add_theme_style_override(CACHED_NAME("tab_hovered"), theme_cache.tab_hovered_style);
	tab_bar->add_theme_style_override(CACHED_NAME("tab_selected"), theme_cache.tab_selected_style);
	tab_bar->add_theme_style_override(CACHED_NAME("tab_disabled"), theme_cache.tab_disabled_style);
	tab_bar->add_theme_style_override(CACHED_NAME("tab_focus"), theme_cache.tab_focus_style);
	tab_bar->add_theme_style_override(CACHED_NAME("tab_group"), theme_cache.tab_group_style);

	tab_bar->add_theme_icon_override(CACHED_NAME("increment"), theme_cache.increment_icon);
	tab_bar->add_theme_icon_override(CACHED_NAME("increment_highlight"), theme_cache.increment_hl_icon);
	tab_bar->add_theme_icon_override(CACHED_NAME("decrement"), theme_cache.decrement_icon);
	tab_bar->add_theme_icon_override(CACHED_NAME("decrement_highlight"), theme_cache.decrement_hl_icon);
	tab_bar->add_theme_icon_override(CACHED_NAME("drop_mark"), theme_cache.drop_mark_icon);
	tab_bar->add_theme_color_override(CACHED_NAME("drop_mark_color"), theme_cache.drop_mark_color);

	tab_bar->add_theme_color_override(CACHED_NAME("font_selected_color"), theme_cache.font_selected_color);
	tab_bar->add_theme_color_override(CACHED_NAME("font_hovered_color"), theme_cache.font_hovered_color);
	tab_bar->add_theme_color_override(CACHED_NAME("font_unselected_color"), theme_cache.font_unselected_color);
	tab_bar->add_theme_color_override(CACHED_NAME("font_disabled_color"), theme_cache.font_disabled_color);
	tab_bar->add_theme_color_override(CACHED_NAME("font_outline_color"), theme_cache.font_outline_color);

	tab_bar->add_theme_color_override(CACHED_NAME("icon_selected_color"), theme_cache.icon_selected_color);
	tab_bar->add_theme_color_override(CACHED_NAME("icon_hovered_color"), theme_cache.icon_hovered_color);
	tab_bar->add_theme_color_override(CACHED_NAME("icon_unselected_color"), theme_cache.icon_unselected_color);
	tab_bar->add_theme_color_override(CACHED_NAME("icon_disabled_color"), theme_cache.icon_disabled_color);

	tab_bar->add_theme_font_override(SCENE_NAME(font), theme_cache.tab_font);
	tab_bar->add_theme_font_size_override(SCENE_NAME(font_size), theme_cache.tab_font_size);

	tab_bar->add_theme_constant_override(CACHED_NAME("h_separation"), theme_cache.icon_separation);
	tab_bar->add_theme_constant_override(CACHED_NAME("tab_separation"), theme_cache.tab_separation);
	tab_bar->add_theme_constant_override(CACHED_NAME("icon_max_width"), theme_cache.icon_max_width);
	tab_bar->add_theme_constant_override(CACHED_NAME("outline_size"), theme_cache.outline_size);

	if (theme_cache.focus_sound.is_valid()) {
		tab_bar->add_theme_sound_override(CACHED_NAME("focus_sound"), theme_cache.focus_sound);
	}
	if (theme_cache.hover_sound.is_valid()) {
		tab_bar->add_theme_sound_override(CACHED_NAME("hover_sound"), theme_cache.hover_sound);
	}
	if (theme_cache.pressed_sound.is_valid()) {
		tab_bar->add_theme_sound_override(CACHED_NAME("pressed_sound"), theme_cache.pressed_sound);
	}
	if (theme_cache.pressed_disabled_sound.is_valid()) {
		tab_bar->add_theme_sound_override(CACHED_NAME("pressed_disabled_sound"), theme_cache.pressed_disabled_sound);
	}
	if (theme_cache.drag_started_sound.is_valid()) {
		tab_bar->add_theme_sound_override(CACHED_NAME("drag_started_sound"), theme_cache.drag_started_sound);
	}
	if (theme_cache.drag_ended_sound.is_valid()) {
		tab_bar->add_theme_sound_override(CACHED_NAME("drag_ended_sound"), theme_cache.drag_ended_sound);
	}

	tab_bar->end_bulk_theme_override();

	if (popup_button) {
		popup_button->set_button_icon(theme_cache.menu_icon);
	}

	_update_margins();
	if (get_tab_count() > 0) {
		_repaint();
	} else {
		update_minimum_size();
		update_desired_size();
	}
	queue_redraw();

	theme_changing = false;
}

void TabContainer::_repaint_call_deferred() {
	layout_pending_start();
	member_callable(this, &TabContainer::_repaint_internal).call_deferred();
}

void TabContainer::_repaint() {
	layout_pending_start();
	_repaint_internal();
}

void TabContainer::_repaint_internal() {
	float top_margin = theme_cache.tabbar_style->get_margin(SIDE_TOP);
	float bottom_margin = theme_cache.tabbar_style->get_margin(SIDE_BOTTOM);

	// Move the TabBar to the top or bottom.
	// Don't change the left and right offsets since the TabBar will resize and may change tab offset.
	if (_is_tab_bar_owned()) {
		if (tabs_position == POSITION_BOTTOM) {
			internal_container->set_anchor_and_offset(SIDE_BOTTOM, 1.0, -bottom_margin);
			internal_container->set_anchor_and_offset(SIDE_TOP, 1.0, top_margin - _get_internal_container_height());
		} else {
			internal_container->set_anchor_and_offset(SIDE_TOP, 0.0, top_margin);
			internal_container->set_anchor_and_offset(SIDE_BOTTOM, 0.0, _get_internal_container_height() - bottom_margin);
		}
	}

	updating_visibility = true;
	Control *current_control = get_current_tab_control();
	Control *side_control = _get_side_control();
	// First hide all non-current controls, so that visibility order does not depend on tab order.
	for (Control *c : _get_tab_controls()) {
		if (c != current_control && c != side_control) {
			c->hide();
		}
	}
	// Then show the current control.
	if (current_control) {
		current_control->show();
		current_control->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);

		if (tabs_visible && _is_tab_bar_owned()) {
			if (tabs_position == POSITION_BOTTOM) {
				current_control->set_offset(SIDE_BOTTOM, -_get_internal_container_height());
			} else {
				current_control->set_offset(SIDE_TOP, _get_internal_container_height());
			}
		}

		current_control->set_offset(SIDE_TOP, current_control->get_offset(SIDE_TOP) + theme_cache.panel_style->get_margin(SIDE_TOP));
		current_control->set_offset(SIDE_LEFT, current_control->get_offset(SIDE_LEFT) + theme_cache.panel_style->get_margin(SIDE_LEFT));
		current_control->set_offset(SIDE_RIGHT, current_control->get_offset(SIDE_RIGHT) - theme_cache.panel_style->get_margin(SIDE_RIGHT));
		current_control->set_offset(SIDE_BOTTOM, current_control->get_offset(SIDE_BOTTOM) - theme_cache.panel_style->get_margin(SIDE_BOTTOM));

		if (side_control) {
			_fit_side_by_side(current_control, side_control);
		}
	}
	updating_visibility = false;

	update_minimum_size();
	layout_pending_finish();
}

Control *TabContainer::_get_side_control() const {
	Control *side = ObjectRegistry::get_instance<Control>(side_control_id);
	if (!side || side->get_parent() != this || side == get_current_tab_control()) {
		return nullptr;
	}
	return side;
}

// The ratio is held so that each side keeps its least width. A width too narrow for both shares evenly.
float TabContainer::_get_fitted_side_ratio(float in_ratio) const {
	const float width = get_size().width;
	if (width <= 0) {
		return 0.5;
	}
	const float edge = (side_least + side_gap / 2.0f) / width;
	return edge >= 0.5f ? 0.5f : CLAMP(in_ratio, edge, 1.0f - edge);
}

// The current control keeps the offsets it was given, so the two share the width by anchors.
void TabContainer::_fit_side_by_side(Control *in_current, Control *in_side) const {
	const float split = _get_fitted_side_ratio(side_ratio);
	in_side->show();
	in_side->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	for (const Side side : { SIDE_LEFT, SIDE_TOP, SIDE_BOTTOM }) {
		in_side->set_offset(side, in_current->get_offset(side));
	}
	in_side->set_anchor_and_offset(SIDE_RIGHT, split, -side_gap / 2.0);
	in_current->set_anchor_and_offset(SIDE_LEFT, split, side_gap / 2.0);
}

bool TabContainer::_is_in_side_gap(const Point2 &in_pos_arg) const {
	const Control *side = _get_side_control();
	if (!side || side_gap <= 0) {
		return false;
	}
	const float center = _get_fitted_side_ratio(side_ratio) * get_size().width;
	return Rect2(center - side_gap / 2.0f, side->get_position().y, side_gap, side->get_size().height).has_point(in_pos_arg);
}

void TabContainer::set_side_tab(int in_tab, int in_gap, int in_least) {
	RETURN_IF(in_tab < -1 || in_tab >= get_tab_count());
	Control *control = in_tab >= 0 ? get_tab_control(in_tab) : nullptr;
	side_control_id = control ? control->get_instance_id() : ObjectID();
	side_gap = in_gap;
	side_least = in_least;
	_repaint();
}

void TabContainer::set_side_ratio(float in_ratio) {
	side_ratio = CLAMP(in_ratio, 0.0f, 1.0f);
	if (_get_side_control()) {
		_repaint();
	}
}

float TabContainer::get_side_ratio() const {
	return side_ratio;
}

void TabContainer::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	const Ref<InputEventMouseButton> mb = in_event;
	if (mb.is_valid() && mb->get_button_index() == MouseButton::LEFT) {
		if (mb->is_pressed() ? _is_in_side_gap(mb->get_position()) : dragging_side) {
			dragging_side = mb->is_pressed();
			accept_event();
		}
		return;
	}

	const Ref<InputEventMouseMotion> mm = in_event;
	if (mm.is_valid() && dragging_side && get_size().width > 0) {
		// The stored share is the one on screen, so a drag past the least width does not hide in the number.
		set_side_ratio(_get_fitted_side_ratio(mm->get_position().x / get_size().width));
		accept_event();
	}
}

Control::CursorShape TabContainer::get_cursor_shape(const Point2 &in_pos_arg) const {
	return _is_in_side_gap(in_pos_arg) ? CURSOR_HSPLIT : Container::get_cursor_shape(in_pos_arg);
}

int TabContainer::get_side_tab() const {
	Control *side = _get_side_control();
	return side ? get_tab_idx_from_control(side) : -1;
}

void TabContainer::_update_margins() {
	if (!_is_tab_bar_owned()) {
		return;
	}
	// Directly check for validity, to avoid errors when quitting.
	bool has_popup = popup_obj_id.is_valid();

	int left_margin = theme_cache.tabbar_style->get_margin(SIDE_LEFT);
	int right_margin = theme_cache.tabbar_style->get_margin(SIDE_RIGHT);

	if (is_layout_rtl()) {
		SWAP(left_margin, right_margin);
	}

	if (get_tab_count() == 0) {
		internal_container->set_offset(SIDE_LEFT, left_margin);
		internal_container->set_offset(SIDE_RIGHT, -right_margin);
		_maximum_size_changed();
		return;
	}

	switch (get_tab_alignment()) {
		case TabBar::ALIGNMENT_LEFT: {
			internal_container->set_offset(SIDE_LEFT, left_margin + theme_cache.side_margin);
			internal_container->set_offset(SIDE_RIGHT, -right_margin);
		} break;

		case TabBar::ALIGNMENT_CENTER: {
			internal_container->set_offset(SIDE_LEFT, left_margin);
			internal_container->set_offset(SIDE_RIGHT, -right_margin);
		} break;

		case TabBar::ALIGNMENT_RIGHT: {
			internal_container->set_offset(SIDE_LEFT, left_margin);

			if (has_popup) {
				internal_container->set_offset(SIDE_RIGHT, -right_margin);
				_maximum_size_changed();
				return;
			}

			int first_tab_pos = tab_bar->get_tab_rect(0).position.x;
			Rect2 last_tab_rect = tab_bar->get_tab_rect(get_tab_count() - 1);
			int total_tabs_width = left_margin + right_margin + last_tab_rect.position.x - first_tab_pos + last_tab_rect.size.width;

			// Calculate if all the tabs would still fit if the margin was present.
			if (get_clip_tabs() && (tab_bar->get_offset_buttons_visible() || (get_tab_count() > 1 && (total_tabs_width + theme_cache.side_margin) > get_size().width))) {
				internal_container->set_offset(SIDE_RIGHT, -right_margin);
			} else {
				internal_container->set_offset(SIDE_RIGHT, -right_margin - theme_cache.side_margin);
			}
		} break;

		case TabBar::ALIGNMENT_MAX:
			break; // Can't happen, but silences warning.
	}

	_maximum_size_changed();
}

Vector<Control *> TabContainer::_get_tab_controls() const {
	Vector<Control *> controls;
	RETURN_VALUE_IF_WRONG_THREAD(controls);

	for (Entity *child : iterate_children()) {
		Control *control = _as_tab_control(child);
		if (control) {
			controls.push_back(control);
		}
	}
	return controls;
}

Variant TabContainer::_get_drag_data_fw(const Point2 &in_point, Control *in_from_control) {
	if (!drag_to_rearrange_enabled) {
		return Variant();
	}
	return tab_bar->_handle_get_drag_data("tab_container_tab", in_point);
}

bool TabContainer::_can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from_control) const {
	if (!drag_to_rearrange_enabled) {
		return false;
	}
	return tab_bar->_handle_can_drop_data("tab_container_tab", in_point, in_data_arg);
}

void TabContainer::_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from_control) {
	if (!drag_to_rearrange_enabled) {
		return;
	}
	return tab_bar->_handle_drop_data("tab_container_tab", in_point, in_data_arg, member_callable(this, &TabContainer::_drag_move_tab), member_callable(this, &TabContainer::_drag_move_tab_from));
}

void TabContainer::_drag_move_tab(int in_from_index, int in_to_index) {
	move_child(get_tab_control(in_from_index), get_tab_control(in_to_index)->get_index(false));
}

void TabContainer::_drag_move_tab_from(TabBar *in_from_tabbar, int in_from_index, int in_to_index) {
	TabContainer *from_tab_container = TabContainer::get_tab_bar_container(in_from_tabbar);
	if (!from_tab_container) {
		return;
	}
	move_tab_from_tab_container(from_tab_container, in_from_index, in_to_index);
}

void TabContainer::_popup_button_hovered(bool in_hover) {
	if (in_hover) {
		popup_button->set_button_icon(theme_cache.menu_hl_icon);
	} else {
		popup_button->set_button_icon(theme_cache.menu_icon);
	}
}

void TabContainer::_popup_button_pressed() {
	Popup *popup = get_popup();
	RETURN_IF_NULL(popup);

	emit_signal(CACHED_NAME("pre_popup_pressed"));

	Vector2 popup_pos = popup_button->get_screen_position();
	popup_pos.x += (is_layout_rtl() ? 0 : popup_button->get_size().x - popup->get_size().width);
	if (tabs_position == POSITION_BOTTOM) {
		popup_pos.y -= popup->get_size().height;
	} else {
		popup_pos.y += popup_button->get_size().y;
	}

	popup->set_position(popup_pos);
	popup->popup();
	return;
}

void TabContainer::move_tab_from_tab_container(TabContainer *in_from, int in_from_index, int in_to_index) {
	RETURN_IF_NULL(in_from);
	RETURN_IF_BAD_INDEX(in_from_index, in_from->get_tab_count());
	RETURN_IF_BAD_INDEX(in_to_index, get_tab_count() + 1);

	// Get the tab properties before they get erased by the child removal.
	String tab_title = in_from->get_tab_title(in_from_index);
	String tab_tooltip = in_from->get_tab_tooltip(in_from_index);
	Ref<Texture2D> tab_icon = in_from->get_tab_icon(in_from_index);
	Ref<Texture2D> tab_button_icon = in_from->get_tab_button_icon(in_from_index);
	bool tab_disabled = in_from->is_tab_disabled(in_from_index);
	bool tab_hidden = in_from->is_tab_hidden(in_from_index);
	Variant tab_metadata = in_from->get_tab_metadata(in_from_index);
	int tab_icon_max_width = in_from->get_tab_bar()->get_tab_icon_max_width(in_from_index);

	Control *moving_tabc = in_from->get_tab_control(in_from_index);
	in_from->remove_child(moving_tabc);
	add_child(moving_tabc, true);

	if (in_to_index < 0 || in_to_index > get_tab_count() - 1) {
		in_to_index = get_tab_count() - 1;
	}
	move_child(moving_tabc, get_tab_control(in_to_index)->get_index(false));

	set_tab_title(in_to_index, tab_title);
	set_tab_tooltip(in_to_index, tab_tooltip);
	set_tab_icon(in_to_index, tab_icon);
	set_tab_button_icon(in_to_index, tab_button_icon);
	set_tab_disabled(in_to_index, tab_disabled);
	set_tab_hidden(in_to_index, tab_hidden);
	set_tab_metadata(in_to_index, tab_metadata);
	get_tab_bar()->set_tab_icon_max_width(in_to_index, tab_icon_max_width);

	if (!is_tab_disabled(in_to_index)) {
		set_current_tab(in_to_index);
	}
}

void TabContainer::_on_tab_clicked(int in_tab) {
	emit_signal(CACHED_NAME("tab_clicked"), in_tab);
}

void TabContainer::_on_tab_hovered(int in_tab) {
	emit_signal(CACHED_NAME("tab_hovered"), in_tab);
}

void TabContainer::_on_tab_changed(int in_tab) {
	// A tab chosen on its own ends the pairing.
	side_control_id = ObjectID();
	_repaint();
	queue_redraw();
	queue_accessibility_update();

	emit_signal(CACHED_NAME("tab_changed"), in_tab);
}

void TabContainer::_on_tab_selected(int in_tab) {
	if (in_tab != get_previous_tab()) {
		_repaint_call_deferred();
	}

	emit_signal(CACHED_NAME("tab_selected"), in_tab);
}

void TabContainer::_on_tab_button_pressed(int in_tab) {
	emit_signal(CACHED_NAME("tab_button_pressed"), in_tab);
}

void TabContainer::_on_active_tab_rearranged(int in_tab) {
	emit_signal(CACHED_NAME("active_tab_rearranged"), in_tab);
}

void TabContainer::_on_tab_visibility_changed(Control *in_child) {
	if (updating_visibility) {
		return;
	}
	int tab_index = get_tab_idx_from_control(in_child);
	if (tab_index == -1 || in_child == _get_side_control()) {
		return;
	}
	// Only allow one tab to be visible.
	bool made_visible = in_child->is_visible();
	updating_visibility = true;

	if (!made_visible && tab_bar->get_current_tab() == tab_index) {
		if (get_deselect_enabled() || get_tab_count() == 0) {
			// Deselect.
			set_current_tab(-1);
		} else if (get_tab_count() == 1) {
			// Only tab, cannot deselect.
			in_child->show();
		} else {
			// Set a different tab to be the current tab.
			bool selected = select_next_available();
			if (!selected) {
				selected = select_previous_available();
			}
			if (!selected) {
				// No available tabs, deselect.
				set_current_tab(-1);
			}
		}
	} else if (made_visible && tab_bar->get_current_tab() != tab_index) {
		set_current_tab(tab_index);
	}

	updating_visibility = false;
}

void TabContainer::_refresh_tab_indices() {
	Vector<Control *> controls = _get_tab_controls();
	for (int i = 0; i < controls.size(); i++) {
		controls[i]->set_meta("_tab_index", i);
	}
}

void TabContainer::_refresh_tab_names() {
	Vector<Control *> controls = _get_tab_controls();
	for (int i = 0; i < controls.size(); i++) {
		tab_bar->set_tab_title(i, controls[i]->get_meta("_tab_name", controls[i]->get_name()));
	}
}

void TabContainer::add_child_notify(Entity *in_child) {
	Container::add_child_notify(in_child);

	if (in_child == internal_container) {
		return;
	}

	Control *c = as_sortable_control(in_child, SortableVisibilityMode::IGNORE);
	if (!c) {
		return;
	}
	c->hide();

	tab_bar->add_tab(in_child->get_meta("_tab_name", in_child->get_name()));
	int idx = tab_bar->get_tab_count() - 1;
	c->set_meta("_tab_index", idx);

	if (idx < pending_tabs.size()) {
		const CachedTab &tab = pending_tabs[idx];
		if (tab.has_title) {
			set_tab_title(idx, tab.title);
		}
		set_tab_icon(idx, tab.icon);
		set_tab_disabled(idx, tab.disabled);
		set_tab_hidden(idx, tab.hidden);

		if (idx == pending_tabs.size() - 1) {
			// Last tab was assigned.
			pending_tabs.clear();
		}
	}

	_update_margins();
	if (get_tab_count() == 1) {
		_repaint_call_deferred();
		queue_redraw();
	}
	queue_accessibility_update();

	in_child->connect("renamed", member_callable(this, &TabContainer::_refresh_tab_names));
	in_child->connect(SCENE_NAME(visibility_changed), member_callable(this, &TabContainer::_on_tab_visibility_changed).bind(c));

	// TabBar won't emit the "tab_changed" signal when not inside the tree.
	if (!is_inside_stage()) {
		_repaint_call_deferred();
	}
	notify_property_list_changed();
}

void TabContainer::move_child_notify(Entity *in_child) {
	Container::move_child_notify(in_child);

	if (in_child == internal_container) {
		return;
	}

	Control *c = as_sortable_control(in_child, SortableVisibilityMode::IGNORE);
	if (c) {
		tab_bar->move_tab(c->get_meta("_tab_index"), get_tab_idx_from_control(c));
	}

	_refresh_tab_indices();
	queue_accessibility_update();
	notify_property_list_changed();
}

void TabContainer::remove_child_notify(Entity *in_child) {
	Container::remove_child_notify(in_child);

	if (tab_panels.has(in_child)) {
		AccessibilitySystem::get_singleton()->free_element(tab_panels[in_child]);
		tab_panels.erase(in_child);
	}

	if (in_child == internal_container) {
		return;
	}

	Control *c = as_sortable_control(in_child, SortableVisibilityMode::IGNORE);
	if (!c) {
		return;
	}

	int idx = get_tab_idx_from_control(c);

	// As the child hasn't been removed yet, keep track of it so when the "tab_changed" signal is fired it can be ignored.
	children_removing.push_back(c);

	tab_bar->remove_tab(idx);
	_refresh_tab_indices();

	children_removing.erase(c);

	_update_margins();
	if (get_tab_count() == 0) {
		_repaint_call_deferred();
		queue_redraw();
	}
	queue_accessibility_update();

	in_child->remove_meta("_tab_index");
	in_child->remove_meta("_tab_name");
	in_child->disconnect("renamed", member_callable(this, &TabContainer::_refresh_tab_names));
	in_child->disconnect(SCENE_NAME(visibility_changed), member_callable(this, &TabContainer::_on_tab_visibility_changed));

	// TabBar won't emit the "tab_changed" signal when not inside the tree.
	if (!is_inside_stage()) {
		_repaint_call_deferred();
	}
	notify_property_list_changed();
}

TabBar *TabContainer::get_tab_bar() const {
	return tab_bar;
}

int TabContainer::get_tab_count() const {
	return tab_bar->get_tab_count();
}

void TabContainer::set_current_tab(int in_current) {
	if (!is_inside_stage()) {
		setup_current_tab = in_current;
		return;
	}

	tab_bar->set_current_tab(in_current);
}

int TabContainer::get_current_tab() const {
	// A tab chosen before entering the stage waits in the queue. Saving a scene reads it here.
	return setup_current_tab >= -1 ? setup_current_tab : tab_bar->get_current_tab();
}

int TabContainer::get_previous_tab() const {
	return tab_bar->get_previous_tab();
}

bool TabContainer::select_previous_available() {
	return tab_bar->select_previous_available();
}

bool TabContainer::select_next_available() {
	return tab_bar->select_next_available();
}

void TabContainer::set_deselect_enabled(bool in_enabled) {
	tab_bar->set_deselect_enabled(in_enabled);
}

bool TabContainer::get_deselect_enabled() const {
	return tab_bar->get_deselect_enabled();
}

Control *TabContainer::get_tab_control(int in_idx_arg) const {
	if (in_idx_arg < 0) {
		return nullptr;
	}
	RETURN_VALUE_IF_WRONG_THREAD(nullptr);

	for (Entity *child : iterate_children()) {
		Control *control = _as_tab_control(child);
		if (!control) {
			continue;
		}

		if (in_idx_arg > 0) {
			in_idx_arg--;
		} else {
			return control;
		}
	}
	return nullptr;
}

Control *TabContainer::get_current_tab_control() const {
	return get_tab_control(tab_bar->get_current_tab());
}

int TabContainer::get_tab_idx_at_point(const Point2 &in_point) const {
	return tab_bar->get_tab_idx_at_point(in_point);
}

int TabContainer::get_tab_idx_from_control(Control *in_child) const {
	RETURN_VALUE_IF_NULL(in_child, -1);
	RETURN_VALUE_IF(in_child->get_parent() != this, -1);
	RETURN_VALUE_IF_WRONG_THREAD(-1);

	int idx = 0;
	for (Entity *child : iterate_children()) {
		Control *control = _as_tab_control(child);
		if (!control) {
			continue;
		}

		if (control == in_child) {
			return idx;
		}
		idx++;
	}
	return -1;
}

void TabContainer::set_tab_alignment(TabBar::AlignmentMode in_alignment) {
	if (tab_bar->get_tab_alignment() == in_alignment) {
		return;
	}

	tab_bar->set_tab_alignment(in_alignment);
	_update_margins();
}

TabBar::AlignmentMode TabContainer::get_tab_alignment() const {
	return tab_bar->get_tab_alignment();
}

void TabContainer::set_tab_sizing(TabBar::SizingMode in_sizing) {
	if (tab_bar->get_tab_sizing() == in_sizing) {
		return;
	}

	tab_bar->set_tab_sizing(in_sizing);
	_update_margins();
}

TabBar::SizingMode TabContainer::get_tab_sizing() const {
	return tab_bar->get_tab_sizing();
}

void TabContainer::set_tabs_position(TabPosition in_tabs_position) {
	RETURN_IF_BAD_INDEX(in_tabs_position, POSITION_MAX);
	if (in_tabs_position == tabs_position) {
		return;
	}
	tabs_position = in_tabs_position;

	tab_bar->set_tab_style_v_flip(tabs_position == POSITION_BOTTOM);

	_repaint_call_deferred();
	queue_redraw();
}

TabContainer::TabPosition TabContainer::get_tabs_position() const {
	return tabs_position;
}

void TabContainer::set_tab_focus_mode(Control::FocusMode in_focus_mode) {
	tab_bar->set_focus_mode(in_focus_mode);
}

Control::FocusMode TabContainer::get_tab_focus_mode() const {
	return tab_bar->get_focus_mode();
}

void TabContainer::set_clip_tabs(bool in_clip_tabs) {
	tab_bar->set_clip_tabs(in_clip_tabs);
}

bool TabContainer::get_clip_tabs() const {
	return tab_bar->get_clip_tabs();
}

void TabContainer::set_tabs_visible(bool in_visible) {
	if (in_visible == tabs_visible) {
		return;
	}

	tabs_visible = in_visible;
	internal_container->set_visible(tabs_visible);

	_repaint_call_deferred();
	queue_redraw();
}

bool TabContainer::are_tabs_visible() const {
	return tabs_visible;
}

void TabContainer::set_tab_title(int in_tab, const String &in_title) {
	Control *child = get_tab_control(in_tab);
	if (!child && !is_ready()) {
		CachedTab *tab = get_pending_tab(in_tab);
		RETURN_IF_NULL(tab);
		tab->title = in_title;
		tab->has_title = true;
		return;
	}
	RETURN_IF_NULL(child);

	if (tab_bar->get_tab_title(in_tab) == in_title) {
		return;
	}

	tab_bar->set_tab_title(in_tab, in_title);

	if (in_title == child->get_name()) {
		child->remove_meta("_tab_name");
	} else {
		child->set_meta("_tab_name", in_title);
	}

	_repaint();
	queue_redraw();
}

String TabContainer::get_tab_title(int in_tab) const {
	return tab_bar->get_tab_title(in_tab);
}

void TabContainer::set_tab_tooltip(int in_tab, const String &in_tooltip) {
	tab_bar->set_tab_tooltip(in_tab, in_tooltip);
}

String TabContainer::get_tab_tooltip(int in_tab) const {
	return tab_bar->get_tab_tooltip(in_tab);
}

void TabContainer::set_tab_icon(int in_tab, const Ref<Texture2D> &in_icon) {
	Control *child = get_tab_control(in_tab);
	if (!child && !is_ready()) {
		CachedTab *tab = get_pending_tab(in_tab);
		RETURN_IF_NULL(tab);
		tab->icon = in_icon;
		return;
	}

	if (tab_bar->get_tab_icon(in_tab) == in_icon) {
		return;
	}

	tab_bar->set_tab_icon(in_tab, in_icon);

	_update_margins();
	_repaint();
	queue_redraw();
}

Ref<Texture2D> TabContainer::get_tab_icon(int in_tab) const {
	return tab_bar->get_tab_icon(in_tab);
}

void TabContainer::set_tab_icon_max_width(int in_tab, int in_width_arg) {
	if (tab_bar->get_tab_icon_max_width(in_tab) == in_width_arg) {
		return;
	}

	tab_bar->set_tab_icon_max_width(in_tab, in_width_arg);

	_update_margins();
	_repaint();
	queue_redraw();
}

int TabContainer::get_tab_icon_max_width(int in_tab) const {
	return tab_bar->get_tab_icon_max_width(in_tab);
}

void TabContainer::set_tab_disabled(int in_tab, bool in_disabled) {
	Control *child = get_tab_control(in_tab);
	if (!child && !is_ready()) {
		CachedTab *tab = get_pending_tab(in_tab);
		RETURN_IF_NULL(tab);
		tab->disabled = in_disabled;
		return;
	}

	if (tab_bar->is_tab_disabled(in_tab) == in_disabled) {
		return;
	}

	tab_bar->set_tab_disabled(in_tab, in_disabled);

	_update_margins();
	update_desired_size();
	if (!get_clip_tabs()) {
		update_minimum_size();
	}
}

bool TabContainer::is_tab_disabled(int in_tab) const {
	return tab_bar->is_tab_disabled(in_tab);
}

void TabContainer::set_tab_hidden(int in_tab, bool in_hidden) {
	Control *child = get_tab_control(in_tab);
	if (!child && !is_ready()) {
		CachedTab *tab = get_pending_tab(in_tab);
		RETURN_IF_NULL(tab);
		tab->hidden = in_hidden;
		return;
	}
	RETURN_IF_NULL(child);

	if (tab_bar->is_tab_hidden(in_tab) == in_hidden) {
		return;
	}

	tab_bar->set_tab_hidden(in_tab, in_hidden);
	child->hide();

	_update_margins();
	update_desired_size();
	if (!get_clip_tabs()) {
		update_minimum_size();
	}
	_repaint_call_deferred();
}

bool TabContainer::is_tab_hidden(int in_tab) const {
	return tab_bar->is_tab_hidden(in_tab);
}

void TabContainer::set_tab_metadata(int in_tab, const Variant &in_metadata) {
	tab_bar->set_tab_metadata(in_tab, in_metadata);
}

Variant TabContainer::get_tab_metadata(int in_tab) const {
	return tab_bar->get_tab_metadata(in_tab);
}

void TabContainer::set_tab_button_icon(int in_tab, const Ref<Texture2D> &in_icon) {
	tab_bar->set_tab_button_icon(in_tab, in_icon);

	_update_margins();
	_repaint();
}

Ref<Texture2D> TabContainer::get_tab_button_icon(int in_tab) const {
	return tab_bar->get_tab_button_icon(in_tab);
}

Size2 TabContainer::_get_minimum_size(bool in_use_desired_sizes) const {
	Size2 ms;

	if (tabs_visible && _is_tab_bar_owned()) {
		ms = in_use_desired_sizes ? internal_container->get_bound_desired_size() : internal_container->get_minimum_size();
		ms.width += theme_cache.tabbar_style->get_margin(SIDE_LEFT) + theme_cache.tabbar_style->get_margin(SIDE_RIGHT);
		ms.height += theme_cache.tabbar_style->get_margin(SIDE_TOP) + theme_cache.tabbar_style->get_margin(SIDE_BOTTOM);

		if (get_popup()) {
			ms.width += in_use_desired_sizes ? popup_button->get_bound_desired_size().x : popup_button->get_minimum_size().x;
		}

		if (theme_cache.side_margin > 0 && get_tab_alignment() != TabBar::ALIGNMENT_CENTER &&
				(get_tab_alignment() != TabBar::ALIGNMENT_RIGHT || !get_popup())) {
			ms.width += theme_cache.side_margin;
		}
	}

	Vector<Control *> controls = _get_tab_controls();
	const Control *side = _get_side_control();
	real_t side_width = 0;
	Size2 largest_child_min_size;
	for (int i = 0; i < controls.size(); i++) {
		Control *c = controls[i];

		if (!c->is_visible() && !use_hidden_tabs_for_min_size) {
			continue;
		}

		Size2 min_size = in_use_desired_sizes ? c->get_bound_desired_size() : c->get_bound_minimum_size();
		Size2 max_size = c->get_custom_maximum_size();

		real_t width = (max_size.x >= 0 && c->get_h_size_flags().has_flag(Control::SIZE_MAXIMIZE)) ? max_size.x : min_size.x;
		real_t height = (max_size.y >= 0 && c->get_v_size_flags().has_flag(Control::SIZE_MAXIMIZE)) ? max_size.y : min_size.y;

		if (c == side) {
			// A paired control sits beside the current one, so its width adds to it.
			side_width = width + side_gap;
			width = 0;
		}
		largest_child_min_size = largest_child_min_size.max(Size2(width, height));
	}
	largest_child_min_size.width += side_width;
	ms.height += largest_child_min_size.height;

	Size2 panel_ms = theme_cache.panel_style->get_minimum_size();

	ms.width = MAX(ms.width, largest_child_min_size.width + panel_ms.width);
	ms.height += panel_ms.height;

	return ms;
}

Size2 TabContainer::get_minimum_size() const {
	return _get_minimum_size(false);
}

Size2 TabContainer::get_desired_size() const {
	return _get_minimum_size(true);
}

Size2 TabContainer::get_inner_combined_maximum_size() const {
	Size2 ms = Container::get_inner_combined_maximum_size();

	if (tabs_visible && tab_bar) {
		Size2 tab_bar_ms = tab_bar->get_minimum_size();
		ms.height -= tab_bar_ms.height;

		if (theme_cache.tabbar_style.is_valid()) {
			ms.height -= theme_cache.tabbar_style->get_margin(SIDE_TOP) + theme_cache.tabbar_style->get_margin(SIDE_BOTTOM);
		}
	}

	if (theme_cache.panel_style.is_valid()) {
		ms -= theme_cache.panel_style->get_minimum_size();
	}

	return ms;
}

void TabContainer::_maximum_size_changed() {
	if (!tab_bar) {
		return;
	}

	Size2 ms = get_combined_maximum_size();
	if (theme_cache.tabbar_style.is_valid()) {
		if (ms.width >= 0) {
			ms.width -= theme_cache.tabbar_style->get_margin(SIDE_LEFT) + theme_cache.tabbar_style->get_margin(SIDE_RIGHT);
			if (get_popup() && popup_button) {
				ms.width -= popup_button->get_minimum_size().x;
			}
			if (theme_cache.side_margin > 0 && get_tab_alignment() != TabBar::ALIGNMENT_CENTER &&
					(get_tab_alignment() != TabBar::ALIGNMENT_RIGHT || !get_popup())) {
				ms.width -= theme_cache.side_margin;
			}
			ms.width = MAX(ms.width, 0);
		}
		if (ms.height >= 0) {
			ms.height -= theme_cache.tabbar_style->get_margin(SIDE_TOP) + theme_cache.tabbar_style->get_margin(SIDE_BOTTOM);
			ms.height = MAX(ms.height, 0);
		}
	}
	internal_container->set_parent_maximum_size_cache(Size2(-1, -1));
	tab_bar->set_custom_maximum_size(ms);
}

void TabContainer::set_popup(Entity *in_popup) {
	bool had_popup = get_popup();

	Popup *popup = Object::cast_to<Popup>(in_popup);
	ObjectID popup_id = popup ? popup->get_instance_id() : ObjectID();
	if (popup_obj_id == popup_id) {
		return;
	}
	popup_obj_id = popup_id;

	if (!popup_button) {
		popup_button = heap_new(Button);
		popup_button->set_action_mode(BaseButton::ACTION_MODE_BUTTON_PRESS);
		popup_button->set_flat(true);
		if (is_inside_stage()) {
			popup_button->set_button_icon(theme_cache.menu_icon);
		}
		popup_button->add_theme_color_override("icon_pressed_color", Color(1, 1, 1));
		popup_button->add_theme_color_override("icon_hover_pressed_color", Color(1, 1, 1));

		internal_container->add_child(popup_button);
		internal_container->move_child(popup_button, is_layout_rtl() ? 0 : 1);

		popup_button->connect(SCENE_NAME(mouse_entered), member_callable(this, &TabContainer::_popup_button_hovered).bind(true));
		popup_button->connect(SCENE_NAME(mouse_exited), member_callable(this, &TabContainer::_popup_button_hovered).bind(false));
		popup_button->connect(SCENE_NAME(pressed), member_callable(this, &TabContainer::_popup_button_pressed));
	}

	if (had_popup != bool(popup)) {
		popup_button->set_visible(popup != nullptr);
		_update_margins();
		update_minimum_size();
		update_desired_size();
	}
}

Popup *TabContainer::get_popup() const {
	if (popup_obj_id.is_valid()) {
		Popup *popup = ObjectRegistry::get_instance<Popup>(popup_obj_id);
		if (popup) {
			return popup;
		} else {
#ifdef DEBUG_ENABLED
			PRINT_ERROR("Popup assigned to TabContainer is gone!");
#endif
			popup_obj_id = ObjectID();
		}
	}

	return nullptr;
}

void TabContainer::set_switch_on_drag_hover(bool in_enabled) {
	tab_bar->set_switch_on_drag_hover(in_enabled);
}

bool TabContainer::get_switch_on_drag_hover() const {
	return tab_bar->get_switch_on_drag_hover();
}

void TabContainer::set_drag_to_rearrange_enabled(bool in_enabled) {
	drag_to_rearrange_enabled = in_enabled;
}

bool TabContainer::get_drag_to_rearrange_enabled() const {
	return drag_to_rearrange_enabled;
}

void TabContainer::set_tabs_rearrange_group(int in_group_id) {
	tab_bar->set_tabs_rearrange_group(in_group_id);
}

int TabContainer::get_tabs_rearrange_group() const {
	return tab_bar->get_tabs_rearrange_group();
}

void TabContainer::set_use_hidden_tabs_for_min_size(bool in_use_hidden_tabs) {
	if (use_hidden_tabs_for_min_size == in_use_hidden_tabs) {
		return;
	}

	use_hidden_tabs_for_min_size = in_use_hidden_tabs;
	update_minimum_size();
	update_desired_size();
}

bool TabContainer::get_use_hidden_tabs_for_min_size() const {
	return use_hidden_tabs_for_min_size;
}

Vector<int> TabContainer::get_allowed_size_flags_horizontal() const {
	Vector<int> flags;
	flags.append(SIZE_MAXIMIZE);
	return flags;
}

Vector<int> TabContainer::get_allowed_size_flags_vertical() const {
	Vector<int> flags;
	flags.append(SIZE_MAXIMIZE);
	return flags;
}

void TabContainer::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_tab_count"), &TabContainer::get_tab_count);
	ClassRegistry::bind_method(D_METHOD("set_current_tab", "tab_idx"), &TabContainer::set_current_tab);
	ClassRegistry::bind_method(D_METHOD("get_current_tab"), &TabContainer::get_current_tab);
	ClassRegistry::bind_method(D_METHOD("get_previous_tab"), &TabContainer::get_previous_tab);
	ClassRegistry::bind_method(D_METHOD("select_previous_available"), &TabContainer::select_previous_available);
	ClassRegistry::bind_method(D_METHOD("select_next_available"), &TabContainer::select_next_available);
	ClassRegistry::bind_method(D_METHOD("get_current_tab_control"), &TabContainer::get_current_tab_control);
	ClassRegistry::bind_method(D_METHOD("get_tab_bar"), &TabContainer::get_tab_bar);
	ClassRegistry::bind_method(D_METHOD("get_tab_control", "tab_idx"), &TabContainer::get_tab_control);
	ClassRegistry::bind_method(D_METHOD("set_tab_alignment", "alignment"), &TabContainer::set_tab_alignment);
	ClassRegistry::bind_method(D_METHOD("get_tab_alignment"), &TabContainer::get_tab_alignment);
	ClassRegistry::bind_method(D_METHOD("set_tab_sizing", "tab_sizing"), &TabContainer::set_tab_sizing);
	ClassRegistry::bind_method(D_METHOD("get_tab_sizing"), &TabContainer::get_tab_sizing);
	ClassRegistry::bind_method(D_METHOD("set_tabs_position", "tabs_position"), &TabContainer::set_tabs_position);
	ClassRegistry::bind_method(D_METHOD("get_tabs_position"), &TabContainer::get_tabs_position);
	ClassRegistry::bind_method(D_METHOD("set_clip_tabs", "clip_tabs"), &TabContainer::set_clip_tabs);
	ClassRegistry::bind_method(D_METHOD("get_clip_tabs"), &TabContainer::get_clip_tabs);
	ClassRegistry::bind_method(D_METHOD("set_tabs_visible", "visible"), &TabContainer::set_tabs_visible);
	ClassRegistry::bind_method(D_METHOD("are_tabs_visible"), &TabContainer::are_tabs_visible);

	ClassRegistry::bind_method(D_METHOD("set_tab_title", "tab_idx", "title"), &TabContainer::set_tab_title);
	ClassRegistry::bind_method(D_METHOD("get_tab_title", "tab_idx"), &TabContainer::get_tab_title);
	ClassRegistry::bind_method(D_METHOD("set_tab_tooltip", "tab_idx", "tooltip"), &TabContainer::set_tab_tooltip);
	ClassRegistry::bind_method(D_METHOD("get_tab_tooltip", "tab_idx"), &TabContainer::get_tab_tooltip);
	ClassRegistry::bind_method(D_METHOD("set_tab_icon", "tab_idx", "icon"), &TabContainer::set_tab_icon);
	ClassRegistry::bind_method(D_METHOD("get_tab_icon", "tab_idx"), &TabContainer::get_tab_icon);
	ClassRegistry::bind_method(D_METHOD("set_tab_icon_max_width", "tab_idx", "width"), &TabContainer::set_tab_icon_max_width);
	ClassRegistry::bind_method(D_METHOD("get_tab_icon_max_width", "tab_idx"), &TabContainer::get_tab_icon_max_width);
	ClassRegistry::bind_method(D_METHOD("set_tab_disabled", "tab_idx", "disabled"), &TabContainer::set_tab_disabled);
	ClassRegistry::bind_method(D_METHOD("is_tab_disabled", "tab_idx"), &TabContainer::is_tab_disabled);
	ClassRegistry::bind_method(D_METHOD("set_tab_hidden", "tab_idx", "hidden"), &TabContainer::set_tab_hidden);
	ClassRegistry::bind_method(D_METHOD("is_tab_hidden", "tab_idx"), &TabContainer::is_tab_hidden);
	ClassRegistry::bind_method(D_METHOD("set_tab_metadata", "tab_idx", "metadata"), &TabContainer::set_tab_metadata);
	ClassRegistry::bind_method(D_METHOD("get_tab_metadata", "tab_idx"), &TabContainer::get_tab_metadata);
	ClassRegistry::bind_method(D_METHOD("set_tab_button_icon", "tab_idx", "icon"), &TabContainer::set_tab_button_icon);
	ClassRegistry::bind_method(D_METHOD("get_tab_button_icon", "tab_idx"), &TabContainer::get_tab_button_icon);

	ClassRegistry::bind_method(D_METHOD("get_tab_idx_at_point", "point"), &TabContainer::get_tab_idx_at_point);
	ClassRegistry::bind_method(D_METHOD("get_tab_idx_from_control", "control"), &TabContainer::get_tab_idx_from_control);
	ClassRegistry::bind_method(D_METHOD("set_popup", "popup"), &TabContainer::set_popup);
	ClassRegistry::bind_method(D_METHOD("get_popup"), &TabContainer::get_popup);
	ClassRegistry::bind_method(D_METHOD("set_switch_on_drag_hover", "enabled"), &TabContainer::set_switch_on_drag_hover);
	ClassRegistry::bind_method(D_METHOD("get_switch_on_drag_hover"), &TabContainer::get_switch_on_drag_hover);
	ClassRegistry::bind_method(D_METHOD("set_drag_to_rearrange_enabled", "enabled"), &TabContainer::set_drag_to_rearrange_enabled);
	ClassRegistry::bind_method(D_METHOD("get_drag_to_rearrange_enabled"), &TabContainer::get_drag_to_rearrange_enabled);
	ClassRegistry::bind_method(D_METHOD("set_tabs_rearrange_group", "group_id"), &TabContainer::set_tabs_rearrange_group);
	ClassRegistry::bind_method(D_METHOD("get_tabs_rearrange_group"), &TabContainer::get_tabs_rearrange_group);
	ClassRegistry::bind_method(D_METHOD("set_use_hidden_tabs_for_min_size", "enabled"), &TabContainer::set_use_hidden_tabs_for_min_size);
	ClassRegistry::bind_method(D_METHOD("get_use_hidden_tabs_for_min_size"), &TabContainer::get_use_hidden_tabs_for_min_size);
	ClassRegistry::bind_method(D_METHOD("set_tab_focus_mode", "focus_mode"), &TabContainer::set_tab_focus_mode);
	ClassRegistry::bind_method(D_METHOD("get_tab_focus_mode"), &TabContainer::get_tab_focus_mode);
	ClassRegistry::bind_method(D_METHOD("set_deselect_enabled", "enabled"), &TabContainer::set_deselect_enabled);
	ClassRegistry::bind_method(D_METHOD("get_deselect_enabled"), &TabContainer::get_deselect_enabled);

	ADD_SIGNAL(MethodInfo("active_tab_rearranged", PropertyInfo(Variant::INT, "idx_to")));
	ADD_SIGNAL(MethodInfo("tab_changed", PropertyInfo(Variant::INT, "tab")));
	ADD_SIGNAL(MethodInfo("tab_clicked", PropertyInfo(Variant::INT, "tab")));
	ADD_SIGNAL(MethodInfo("tab_hovered", PropertyInfo(Variant::INT, "tab")));
	ADD_SIGNAL(MethodInfo("tab_selected", PropertyInfo(Variant::INT, "tab")));
	ADD_SIGNAL(MethodInfo("tab_button_pressed", PropertyInfo(Variant::INT, "tab")));
	ADD_SIGNAL(MethodInfo("pre_popup_pressed"));

	ADD_PROPERTY(PropertyInfo(Variant::INT, "tab_alignment", PROPERTY_HINT_ENUM, "Left,Center,Right"), "set_tab_alignment", "get_tab_alignment");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "tab_sizing", PROPERTY_HINT_ENUM, "Fit Content,Uniform,Justify,Expand"), "set_tab_sizing", "get_tab_sizing");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "current_tab", PROPERTY_HINT_RANGE, "-1,4096,1"), "set_current_tab", "get_current_tab");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "tabs_position", PROPERTY_HINT_ENUM, "Top,Bottom"), "set_tabs_position", "get_tabs_position");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "clip_tabs"), "set_clip_tabs", "get_clip_tabs");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "tabs_visible"), "set_tabs_visible", "are_tabs_visible");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "switch_on_drag_hover"), "set_switch_on_drag_hover", "get_switch_on_drag_hover");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "drag_to_rearrange_enabled"), "set_drag_to_rearrange_enabled", "get_drag_to_rearrange_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "tabs_rearrange_group"), "set_tabs_rearrange_group", "get_tabs_rearrange_group");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_hidden_tabs_for_min_size"), "set_use_hidden_tabs_for_min_size", "get_use_hidden_tabs_for_min_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "tab_focus_mode", PROPERTY_HINT_ENUM, "None,Click,All"), "set_tab_focus_mode", "get_tab_focus_mode");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "deselect_enabled"), "set_deselect_enabled", "get_deselect_enabled");

	ADD_CLASS_DEPENDENCY("TabBar");
	ADD_CLASS_DEPENDENCY("Button");

	BIND_ENUM_VALUE(POSITION_TOP);
	BIND_ENUM_VALUE(POSITION_BOTTOM);
	BIND_ENUM_VALUE(POSITION_MAX);

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, TabContainer, side_margin);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, TabContainer, tab_separation);

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, TabContainer, panel_style, "panel");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, TabContainer, tabbar_style, "tabbar_background");

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, TabContainer, menu_icon, "menu");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, TabContainer, menu_hl_icon, "menu_highlight");

	// TabBar overrides.
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, TabContainer, icon_separation);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, TabContainer, icon_max_width);

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, TabContainer, tab_unselected_style, "tab_unselected");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, TabContainer, tab_hovered_style, "tab_hovered");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, TabContainer, tab_selected_style, "tab_selected");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, TabContainer, tab_disabled_style, "tab_disabled");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, TabContainer, tab_focus_style, "tab_focus");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, TabContainer, tab_group_style, "tab_group");

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, TabContainer, increment_icon, "increment");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, TabContainer, increment_hl_icon, "increment_highlight");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, TabContainer, decrement_icon, "decrement");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, TabContainer, decrement_hl_icon, "decrement_highlight");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, TabContainer, drop_mark_icon, "drop_mark");
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TabContainer, drop_mark_color);

	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TabContainer, font_selected_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TabContainer, font_hovered_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TabContainer, font_unselected_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TabContainer, font_disabled_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TabContainer, font_outline_color);

	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TabContainer, icon_selected_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TabContainer, icon_hovered_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TabContainer, icon_unselected_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TabContainer, icon_disabled_color);

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_FONT, TabContainer, tab_font, "font");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_FONT_SIZE, TabContainer, tab_font_size, "font_size");
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, TabContainer, outline_size);

	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, TabContainer, focus_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, TabContainer, hover_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, TabContainer, pressed_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, TabContainer, pressed_disabled_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, TabContainer, drag_started_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, TabContainer, drag_ended_sound);

	CachedTab defaults;

	base_property_helper.set_prefix("tab_");
	base_property_helper.set_array_length_getter(&TabContainer::get_tab_count);
	base_property_helper.register_property(PropertyInfo(Variant::STRING, "title"), defaults.title, &TabContainer::set_tab_title, &TabContainer::get_tab_title);
	base_property_helper.register_property(PropertyInfo(Variant::OBJECT, "icon", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), defaults.icon, &TabContainer::set_tab_icon, &TabContainer::get_tab_icon);
	base_property_helper.register_property(PropertyInfo(Variant::BOOL, "disabled"), defaults.disabled, &TabContainer::set_tab_disabled, &TabContainer::is_tab_disabled);
	base_property_helper.register_property(PropertyInfo(Variant::BOOL, "hidden"), defaults.hidden, &TabContainer::set_tab_hidden, &TabContainer::is_tab_hidden);
	PropertyListHelper::register_base_helper(get_static_class_name(), &base_property_helper);
}

TabContainer *TabContainer::get_tab_bar_container(TabBar *in_tab_bar) {
	if (!in_tab_bar) {
		return nullptr;
	}
	HBoxContainer *parent = Object::cast_to<HBoxContainer>(in_tab_bar->get_parent()); // The internal container.
	if (!parent || !parent->has_meta(TAB_CONTAINER_META)) {
		return nullptr;
	}
	return Object::cast_to<TabContainer>(parent->get_meta(TAB_CONTAINER_META).get_validated_object());
}

TabContainer::TabContainer() {
	if (TAB_CONTAINER_META.is_empty()) {
		TAB_CONTAINER_META = StringName("_tab_container", true);
	}
	connect(SCENE_NAME(maximum_size_changed), member_callable(this, &TabContainer::_maximum_size_changed));

	internal_container = heap_new(HBoxContainer);
	internal_container->add_theme_constant_override(CACHED_NAME("separation"), 0);
	internal_container->set_anchors_and_offsets_preset(Control::PRESET_TOP_WIDE);
	internal_container->set_use_parent_material(true);
	add_child(internal_container, false, INTERNAL_MODE_FRONT);
	internal_container->set_meta(TAB_CONTAINER_META, this);

	tab_bar = heap_new(TabBar);
	SET_DRAG_FORWARDING_GCDU(tab_bar, TabContainer);
	tab_bar->set_use_parent_material(true);

	tab_bar->set_h_size_flags(SIZE_EXPAND_FILL);
	internal_container->add_child(tab_bar);
	tab_bar->connect("tab_changed", member_callable(this, &TabContainer::_on_tab_changed));
	tab_bar->connect("tab_clicked", member_callable(this, &TabContainer::_on_tab_clicked));
	tab_bar->connect("tab_hovered", member_callable(this, &TabContainer::_on_tab_hovered));
	tab_bar->connect("tab_selected", member_callable(this, &TabContainer::_on_tab_selected));
	tab_bar->connect("tab_button_pressed", member_callable(this, &TabContainer::_on_tab_button_pressed));
	tab_bar->connect("active_tab_rearranged", member_callable(this, &TabContainer::_on_active_tab_rearranged));

	property_helper.setup_for_instance(base_property_helper, this);
	property_helper.enable_out_of_bounds_assign();
}
