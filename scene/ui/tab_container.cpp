/**************************************************************************/
/*  tab_container.cpp                                                     */

#include "tab_container.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/popup.h"
#include "systems/display/accessibility_system.h"

namespace {

// A theme item of the tab bar, and the cached value of the container that overrides it.
template <typename TValue, typename TCache>
struct TabBarForward {
	StringName item;
	TValue TCache::*value;
};

// What the tab bar keeps for one tab. A page loses all of it on the way out of its container.
struct TabContainerCarriedTab {
	String title;
	String tooltip;
	Ref<Texture2D> icon;
	Ref<Texture2D> button_icon;
	bool disabled = false;
	bool hidden = false;
	Variant metadata;
	int icon_max_width = 0;

	static TabContainerCarriedTab read(const TabContainer &in_from, int in_index) {
		TabContainerCarriedTab tab;
		tab.title = in_from.get_tab_title(in_index);
		tab.tooltip = in_from.get_tab_tooltip(in_index);
		tab.icon = in_from.get_tab_icon(in_index);
		tab.button_icon = in_from.get_tab_button_icon(in_index);
		tab.disabled = in_from.is_tab_disabled(in_index);
		tab.hidden = in_from.is_tab_hidden(in_index);
		tab.metadata = in_from.get_tab_metadata(in_index);
		tab.icon_max_width = in_from.get_tab_bar()->get_tab_icon_max_width(in_index);
		return tab;
	}

	void write(TabContainer &out_to, int in_index) const {
		out_to.set_tab_title(in_index, title);
		out_to.set_tab_tooltip(in_index, tooltip);
		out_to.set_tab_icon(in_index, icon);
		out_to.set_tab_button_icon(in_index, button_icon);
		out_to.set_tab_disabled(in_index, disabled);
		out_to.set_tab_hidden(in_index, hidden);
		out_to.set_tab_metadata(in_index, metadata);
		// Straight to the tab bar, so the header is not laid out a second time.
		out_to.get_tab_bar()->set_tab_icon_max_width(in_index, icon_max_width);
	}
};

} // namespace

TabContainer::CachedTab *TabContainer::get_pending_tab(int in_idx_arg) const {
	if (in_idx_arg >= pending_tabs.size()) {
		RETURN_VALUE_IF(pending_tabs.resize(in_idx_arg + 1) != OK, nullptr);
	}
	RETURN_VALUE_IF_BAD_INDEX(in_idx_arg, pending_tabs.size(), nullptr);

	return pending_tabs.ptrw() + in_idx_arg;
}

Control *TabContainer::_as_tab_control(Entity *in_child) const {
	Control *page = as_sortable_control(in_child, SortableVisibilityMode::IGNORE);
	return page == internal_container || children_removing.has(page) ? nullptr : page;
}

bool TabContainer::_is_title_property(const String &in_name, int &out_index) const {
	return in_name.ends_with("title") && property_helper.is_property_valid(in_name, &out_index);
}

void TabContainer::_get_property_list(List<PropertyInfo> *in_list_arg) const {
	List<PropertyInfo> properties;
	property_helper.get_property_list(&properties);

	for (PropertyInfo &info : properties) {
		int index = 0;
		if (_is_title_property(info.name, index)) {
			Control *tab_control = get_tab_control(index);
			RETURN_IF_NULL(tab_control);
			// A title that is only the name of the child is not stored.
			if (get_tab_title(index) == tab_control->get_name()) {
				info.usage &= ~PROPERTY_USAGE_STORAGE;
			}
		}
		in_list_arg->push_back(info);
	}
}

bool TabContainer::_property_get_revert(const StringName &in_name_arg, Variant &out_property) const {
	int index = 0;
	if (!_is_title_property(in_name_arg, index)) {
		return property_helper.property_get_revert(in_name_arg, out_property);
	}
	Control *tab_control = get_tab_control(index);
	RETURN_VALUE_IF_NULL(tab_control, false);
	out_property = String(tab_control->get_name());
	return true;
}

void TabContainer::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_EXIT_STAGE:
		case NOTIFICATION_ACCESSIBILITY_INVALIDATE: {
			tab_panels.clear();
		} break;

		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			const RID ae = get_accessibility_element();
			RETURN_IF(ae.is_null());
			_update_accessibility(ae);
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			_apply_queued_state();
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
			_draw_backgrounds();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_visible()) {
				_show_current_only();
			}
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED:
		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED: {
			_on_direction_changed();
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			theme_changing = true;
			// Deferred, so that every item of the change has arrived.
			member_callable(this, &TabContainer::_on_theme_changed).call_deferred();
		} break;
	}
}

void TabContainer::_update_accessibility(const RID &in_element) {
	int tab_index = 0;
	for (int i = 0; i < get_child_count(); i++) {
		Entity *child = get_child(i);
		const Window *child_window = Object::cast_to<Window>(child);
		if ((child_window && !child_window->is_embedded()) || child->is_part_of_edited_scene()) {
			continue;
		}
		if (_as_tab_control(child)) {
			_describe_tab_panel(in_element, child, tab_index++);
		} else {
			AccessibilitySystem::get_singleton()->update_add_child(in_element, child->get_accessibility_element());
		}
	}
}

// Each page sits in a panel of its own, linked to its tab. Only the current panel is shown.
void TabContainer::_describe_tab_panel(const RID &in_element, Entity *in_page, int in_index) {
	AccessibilitySystem *accessibility = AccessibilitySystem::get_singleton();
	if (!tab_panels.has(in_page)) {
		tab_panels[in_page] = accessibility->create_sub_element(in_element, AccessibilitySystemEnums::AccessibilityRole::ROLE_TAB_PANEL);
	}
	const RID panel = tab_panels[in_page];
	const RID tab = tab_bar->get_tab_accessibility_element(in_index);

	accessibility->update_add_related_controls(tab, panel);
	accessibility->update_add_related_labeled_by(panel, tab);
	accessibility->update_set_flag(panel, AccessibilitySystemEnums::AccessibilityFlags::FLAG_HIDDEN, in_index != tab_bar->get_current_tab());
	accessibility->update_add_child(panel, in_page->get_accessibility_element());
}

void TabContainer::_apply_queued_state() {
	// A child renamed while outside the tree has not told its tab.
	if (get_tab_count() > 0) {
		_refresh_tab_names();
	}
	if (setup_current_tab >= -1) {
		set_current_tab(setup_current_tab);
		setup_current_tab = -2;
	}
}

// The children hear about the change of visibility after this. Showing the right page first keeps a
// tab change made just before the container was shown.
void TabContainer::_show_current_only() {
	updating_visibility = true;
	const Vector<Control *> pages = _get_tab_controls();
	const int current = get_current_tab();
	const Control *side = _get_side_control();
	for (int i = 0; i < pages.size(); i++) {
		pages[i]->set_visible(i == current || pages[i] == side);
	}
	updating_visibility = false;
	_maximum_size_changed();
}

Vector<Control *> TabContainer::_get_tab_controls() const {
	Vector<Control *> pages;
	RETURN_VALUE_IF_WRONG_THREAD(pages);

	for (Entity *child : iterate_children()) {
		if (Control *page = _as_tab_control(child)) {
			pages.push_back(page);
		}
	}
	return pages;
}

Control *TabContainer::get_tab_control(int in_idx_arg) const {
	if (in_idx_arg < 0) {
		return nullptr;
	}
	RETURN_VALUE_IF_WRONG_THREAD(nullptr);

	int index = 0;
	for (Entity *child : iterate_children()) {
		Control *page = _as_tab_control(child);
		if (page && index++ == in_idx_arg) {
			return page;
		}
	}
	return nullptr;
}

int TabContainer::get_tab_idx_from_control(Control *in_child) const {
	RETURN_VALUE_IF_NULL(in_child, -1);
	RETURN_VALUE_IF(in_child->get_parent() != this, -1);
	RETURN_VALUE_IF_WRONG_THREAD(-1);

	int index = 0;
	for (Entity *child : iterate_children()) {
		const Control *page = _as_tab_control(child);
		if (page == in_child) {
			return index;
		}
		index += page ? 1 : 0;
	}
	return -1;
}

void TabContainer::add_child_notify(Entity *in_child) {
	Container::add_child_notify(in_child);

	Control *page = in_child == internal_container ? nullptr : as_sortable_control(in_child, SortableVisibilityMode::IGNORE);
	if (!page) {
		return;
	}
	_add_tab_for(page);
	_watch_page(page);

	// The tab bar sends no "tab_changed" signal outside the stage.
	if (!is_inside_stage()) {
		_repaint_call_deferred();
	}
	notify_property_list_changed();
}

void TabContainer::_add_tab_for(Control *in_page) {
	in_page->hide();
	tab_bar->add_tab(in_page->get_meta("_tab_name", in_page->get_name()));
	const int index = tab_bar->get_tab_count() - 1;
	in_page->set_meta("_tab_index", index);
	_apply_pending_tab(index);

	_update_margins();
	if (get_tab_count() == 1) {
		_repaint_call_deferred();
		queue_redraw();
	}
	queue_accessibility_update();
}

void TabContainer::_apply_pending_tab(int in_index) {
	if (in_index >= pending_tabs.size()) {
		return;
	}
	const CachedTab &pending = pending_tabs[in_index];
	if (pending.has_title) {
		set_tab_title(in_index, pending.title);
	}
	set_tab_icon(in_index, pending.icon);
	set_tab_disabled(in_index, pending.disabled);
	set_tab_hidden(in_index, pending.hidden);

	// The last one waiting has its child now.
	if (in_index == pending_tabs.size() - 1) {
		pending_tabs.clear();
	}
}

void TabContainer::_watch_page(Control *in_page) {
	in_page->connect("renamed", member_callable(this, &TabContainer::_refresh_tab_names));
	in_page->connect(SCENE_NAME(visibility_changed), member_callable(this, &TabContainer::_on_tab_visibility_changed).bind(in_page));
}

void TabContainer::move_child_notify(Entity *in_child) {
	Container::move_child_notify(in_child);

	if (in_child == internal_container) {
		return;
	}
	if (Control *page = as_sortable_control(in_child, SortableVisibilityMode::IGNORE)) {
		tab_bar->move_tab(page->get_meta("_tab_index"), get_tab_idx_from_control(page));
	}
	_refresh_tab_indices();
	queue_accessibility_update();
	notify_property_list_changed();
}

void TabContainer::remove_child_notify(Entity *in_child) {
	Container::remove_child_notify(in_child);

	if (const RID *panel = tab_panels.getptr(in_child)) {
		AccessibilitySystem::get_singleton()->free_element(*panel);
		tab_panels.erase(in_child);
	}

	Control *page = in_child == internal_container ? nullptr : as_sortable_control(in_child, SortableVisibilityMode::IGNORE);
	if (!page) {
		return;
	}
	_remove_tab_of(page);
	_unwatch_page(in_child);

	// The tab bar sends no "tab_changed" signal outside the stage.
	if (!is_inside_stage()) {
		_repaint_call_deferred();
	}
	notify_property_list_changed();
}

void TabContainer::_remove_tab_of(Control *in_page) {
	const int index = get_tab_idx_from_control(in_page);
	// The child is still listed here, so it is skipped while the tab bar reports the change.
	children_removing.push_back(in_page);
	tab_bar->remove_tab(index);
	_refresh_tab_indices();
	children_removing.erase(in_page);

	_update_margins();
	if (get_tab_count() == 0) {
		_repaint_call_deferred();
		queue_redraw();
	}
	queue_accessibility_update();
}

void TabContainer::_unwatch_page(Entity *in_page) {
	in_page->remove_meta("_tab_index");
	in_page->remove_meta("_tab_name");
	in_page->disconnect("renamed", member_callable(this, &TabContainer::_refresh_tab_names));
	in_page->disconnect(SCENE_NAME(visibility_changed), member_callable(this, &TabContainer::_on_tab_visibility_changed));
}

void TabContainer::_refresh_tab_indices() {
	const Vector<Control *> pages = _get_tab_controls();
	for (int i = 0; i < pages.size(); i++) {
		pages[i]->set_meta("_tab_index", i);
	}
}

void TabContainer::_refresh_tab_names() {
	const Vector<Control *> pages = _get_tab_controls();
	for (int i = 0; i < pages.size(); i++) {
		tab_bar->set_tab_title(i, pages[i]->get_meta("_tab_name", pages[i]->get_name()));
	}
}

void TabContainer::move_tab_from_tab_container(TabContainer *in_from, int in_from_index, int in_to_index) {
	RETURN_IF_NULL(in_from);
	RETURN_IF_BAD_INDEX(in_from_index, in_from->get_tab_count());
	RETURN_IF_BAD_INDEX(in_to_index, get_tab_count() + 1);

	// Read before the child leaves, because leaving erases its tab.
	const TabContainerCarriedTab carried = TabContainerCarriedTab::read(*in_from, in_from_index);
	Control *page = in_from->get_tab_control(in_from_index);
	in_from->remove_child(page);
	add_child(page, true);

	const int to_index = MIN(in_to_index, get_tab_count() - 1);
	move_child(page, get_tab_control(to_index)->get_index(false));
	carried.write(*this, to_index);

	if (!is_tab_disabled(to_index)) {
		set_current_tab(to_index);
	}
}

Variant TabContainer::_get_drag_data_fw(const Point2 &in_point, Control *in_from_control) {
	if (!drag_to_rearrange_enabled) {
		return Variant();
	}
	return tab_bar->_handle_get_drag_data("tab_container_tab", in_point);
}

bool TabContainer::_can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from_control) const {
	return drag_to_rearrange_enabled && tab_bar->_handle_can_drop_data("tab_container_tab", in_point, in_data_arg);
}

void TabContainer::_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from_control) {
	if (drag_to_rearrange_enabled) {
		tab_bar->_handle_drop_data("tab_container_tab", in_point, in_data_arg, member_callable(this, &TabContainer::_drag_move_tab), member_callable(this, &TabContainer::_drag_move_tab_from));
	}
}

void TabContainer::_drag_move_tab(int in_from_index, int in_to_index) {
	move_child(get_tab_control(in_from_index), get_tab_control(in_to_index)->get_index(false));
}

void TabContainer::_drag_move_tab_from(TabBar *in_from_tabbar, int in_from_index, int in_to_index) {
	if (TabContainer *from = TabContainer::get_tab_bar_container(in_from_tabbar)) {
		move_tab_from_tab_container(from, in_from_index, in_to_index);
	}
}

void TabContainer::set_popup(Entity *in_popup) {
	const bool had_popup = get_popup();

	Popup *popup = Object::cast_to<Popup>(in_popup);
	const ObjectID popup_id = popup ? popup->get_instance_id() : ObjectID();
	if (popup_obj_id == popup_id) {
		return;
	}
	popup_obj_id = popup_id;

	if (!popup_button) {
		_create_popup_button();
	}
	if (had_popup != bool(popup)) {
		popup_button->set_visible(popup != nullptr);
		_update_margins();
		update_minimum_size();
		update_desired_size();
	}
}

void TabContainer::_create_popup_button() {
	popup_button = heap_new(Button);
	popup_button->set_action_mode(BaseButton::ACTION_MODE_BUTTON_PRESS);
	popup_button->set_flat(true);
	if (is_inside_stage()) {
		popup_button->set_button_icon(theme_cache.menu_icon);
	}
	popup_button->add_theme_color_override("icon_pressed_color", Color(1, 1, 1));
	popup_button->add_theme_color_override("icon_hover_pressed_color", Color(1, 1, 1));

	internal_container->add_child(popup_button);
	_place_popup_button();

	popup_button->connect(SCENE_NAME(mouse_entered), member_callable(this, &TabContainer::_popup_button_hovered).bind(true));
	popup_button->connect(SCENE_NAME(mouse_exited), member_callable(this, &TabContainer::_popup_button_hovered).bind(false));
	popup_button->connect(SCENE_NAME(pressed), member_callable(this, &TabContainer::_popup_button_pressed));
}

// At the far end of the row in either direction of text.
void TabContainer::_place_popup_button() {
	internal_container->move_child(popup_button, is_layout_rtl() ? 0 : 1);
}

void TabContainer::_popup_button_hovered(bool in_hover) {
	popup_button->set_button_icon(in_hover ? theme_cache.menu_hl_icon : theme_cache.menu_icon);
}

void TabContainer::_popup_button_pressed() {
	Popup *popup = get_popup();
	RETURN_IF_NULL(popup);

	emit_signal(CACHED_NAME("pre_popup_pressed"));
	popup->set_position(_get_popup_position(popup));
	popup->popup();
}

// Under the button and aligned with its far edge. Above it while the tabs are at the bottom.
Vector2 TabContainer::_get_popup_position(const Popup *in_popup) const {
	Vector2 position = popup_button->get_screen_position();
	if (!is_layout_rtl()) {
		position.x += popup_button->get_size().x - in_popup->get_size().width;
	}
	position.y += tabs_position == POSITION_BOTTOM ? -in_popup->get_size().height : popup_button->get_size().y;
	return position;
}

Popup *TabContainer::get_popup() const {
	if (!popup_obj_id.is_valid()) {
		return nullptr;
	}
	Popup *popup = ObjectRegistry::get_instance<Popup>(popup_obj_id);
	if (!popup) {
#ifdef DEBUG_ENABLED
		PRINT_ERROR("Popup assigned to TabContainer is gone!");
#endif
		popup_obj_id = ObjectID();
	}
	return popup;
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

// Keeps one page showing when a child is shown or hidden from outside.
void TabContainer::_on_tab_visibility_changed(Control *in_child) {
	if (updating_visibility) {
		return;
	}
	const int index = get_tab_idx_from_control(in_child);
	if (index == -1 || in_child == _get_side_control()) {
		return;
	}
	const bool shown = in_child->is_visible();
	updating_visibility = true;

	if (shown && tab_bar->get_current_tab() != index) {
		set_current_tab(index);
	} else if (!shown && tab_bar->get_current_tab() == index) {
		_leave_hidden_tab(in_child);
	}

	updating_visibility = false;
}

// The current page was hidden, so the current tab moves off it where it can.
void TabContainer::_leave_hidden_tab(Control *in_page) {
	if (get_deselect_enabled() || get_tab_count() == 0) {
		set_current_tab(-1);
	} else if (get_tab_count() == 1) {
		in_page->show(); // The only tab cannot be deselected.
	} else if (!select_next_available() && !select_previous_available()) {
		set_current_tab(-1);
	}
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

void TabContainer::set_tab_alignment(TabBar::AlignmentMode in_alignment) {
	if (tab_bar->get_tab_alignment() == in_alignment) {
		return;
	}
	tab_bar->set_tab_alignment(in_alignment);
	_update_margins();
}

void TabContainer::set_tab_sizing(TabBar::SizingMode in_sizing) {
	if (tab_bar->get_tab_sizing() == in_sizing) {
		return;
	}
	tab_bar->set_tab_sizing(in_sizing);
	_update_margins();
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

void TabContainer::set_tabs_visible(bool in_visible) {
	if (in_visible == tabs_visible) {
		return;
	}
	tabs_visible = in_visible;
	internal_container->set_visible(in_visible);

	_repaint_call_deferred();
	queue_redraw();
}

void TabContainer::set_tab_title(int in_tab, const String &in_title) {
	Control *child = get_tab_control(in_tab);
	if (_is_pending_tab(child)) {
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

	// The child remembers a title of its own, to take it to another container.
	if (in_title == child->get_name()) {
		child->remove_meta("_tab_name");
	} else {
		child->set_meta("_tab_name", in_title);
	}

	_repaint();
	queue_redraw();
}

void TabContainer::set_tab_icon(int in_tab, const Ref<Texture2D> &in_icon) {
	if (_is_pending_tab(get_tab_control(in_tab))) {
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

void TabContainer::set_tab_icon_max_width(int in_tab, int in_width_arg) {
	if (tab_bar->get_tab_icon_max_width(in_tab) == in_width_arg) {
		return;
	}
	tab_bar->set_tab_icon_max_width(in_tab, in_width_arg);
	_update_margins();
	_repaint();
	queue_redraw();
}

void TabContainer::set_tab_disabled(int in_tab, bool in_disabled) {
	if (_is_pending_tab(get_tab_control(in_tab))) {
		CachedTab *tab = get_pending_tab(in_tab);
		RETURN_IF_NULL(tab);
		tab->disabled = in_disabled;
		return;
	}
	if (tab_bar->is_tab_disabled(in_tab) == in_disabled) {
		return;
	}
	tab_bar->set_tab_disabled(in_tab, in_disabled);
	_refresh_tab_extent();
}

void TabContainer::set_tab_hidden(int in_tab, bool in_hidden) {
	Control *child = get_tab_control(in_tab);
	if (_is_pending_tab(child)) {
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
	_refresh_tab_extent();
	_repaint_call_deferred();
}

// A tab changed the room it takes.
void TabContainer::_refresh_tab_extent() {
	_update_margins();
	update_desired_size();
	// A tab bar that clips has the same least width whatever its tabs hold.
	if (!get_clip_tabs()) {
		update_minimum_size();
	}
}

void TabContainer::set_tab_button_icon(int in_tab, const Ref<Texture2D> &in_icon) {
	tab_bar->set_tab_button_icon(in_tab, in_icon);
	_update_margins();
	_repaint();
}

void TabContainer::set_use_hidden_tabs_for_min_size(bool in_use_hidden_tabs) {
	if (use_hidden_tabs_for_min_size == in_use_hidden_tabs) {
		return;
	}
	use_hidden_tabs_for_min_size = in_use_hidden_tabs;
	update_minimum_size();
	update_desired_size();
}

void TabContainer::_on_theme_changed() {
	if (!theme_changing) {
		return;
	}

	tab_bar->begin_bulk_theme_override();
	_forward_theme_styles();
	_forward_theme_icons();
	_forward_theme_colors();
	_forward_theme_text();
	_forward_theme_sounds();
	tab_bar->end_bulk_theme_override();

	if (popup_button) {
		popup_button->set_button_icon(theme_cache.menu_icon);
	}

	_update_margins();
	if (get_tab_count() == 0) {
		update_minimum_size();
		update_desired_size();
	} else {
		_repaint();
	}
	queue_redraw();

	theme_changing = false;
}

void TabContainer::_forward_theme_styles() {
	static const TabBarForward<Ref<StyleBox>, ThemeCache> styles[] = {
		{ StringName("tab_unselected", true), &ThemeCache::tab_unselected_style },
		{ StringName("tab_hovered", true), &ThemeCache::tab_hovered_style },
		{ StringName("tab_selected", true), &ThemeCache::tab_selected_style },
		{ StringName("tab_disabled", true), &ThemeCache::tab_disabled_style },
		{ StringName("tab_focus", true), &ThemeCache::tab_focus_style },
		{ StringName("tab_group", true), &ThemeCache::tab_group_style },
	};
	for (const TabBarForward<Ref<StyleBox>, ThemeCache> &forward : styles) {
		tab_bar->add_theme_style_override(forward.item, theme_cache.*forward.value);
	}
}

void TabContainer::_forward_theme_icons() {
	static const TabBarForward<Ref<Texture2D>, ThemeCache> icons[] = {
		{ StringName("increment", true), &ThemeCache::increment_icon },
		{ StringName("increment_highlight", true), &ThemeCache::increment_hl_icon },
		{ StringName("decrement", true), &ThemeCache::decrement_icon },
		{ StringName("decrement_highlight", true), &ThemeCache::decrement_hl_icon },
		{ StringName("drop_mark", true), &ThemeCache::drop_mark_icon },
	};
	for (const TabBarForward<Ref<Texture2D>, ThemeCache> &forward : icons) {
		tab_bar->add_theme_icon_override(forward.item, theme_cache.*forward.value);
	}
}

void TabContainer::_forward_theme_colors() {
	static const TabBarForward<Color, ThemeCache> colors[] = {
		{ StringName("drop_mark_color", true), &ThemeCache::drop_mark_color },
		{ StringName("font_selected_color", true), &ThemeCache::font_selected_color },
		{ StringName("font_hovered_color", true), &ThemeCache::font_hovered_color },
		{ StringName("font_unselected_color", true), &ThemeCache::font_unselected_color },
		{ StringName("font_disabled_color", true), &ThemeCache::font_disabled_color },
		{ StringName("font_outline_color", true), &ThemeCache::font_outline_color },
		{ StringName("icon_selected_color", true), &ThemeCache::icon_selected_color },
		{ StringName("icon_hovered_color", true), &ThemeCache::icon_hovered_color },
		{ StringName("icon_unselected_color", true), &ThemeCache::icon_unselected_color },
		{ StringName("icon_disabled_color", true), &ThemeCache::icon_disabled_color },
	};
	for (const TabBarForward<Color, ThemeCache> &forward : colors) {
		tab_bar->add_theme_color_override(forward.item, theme_cache.*forward.value);
	}
}

// The font and the spacing around it.
void TabContainer::_forward_theme_text() {
	tab_bar->add_theme_font_override(SCENE_NAME(font), theme_cache.tab_font);
	tab_bar->add_theme_font_size_override(SCENE_NAME(font_size), theme_cache.tab_font_size);

	static const TabBarForward<int, ThemeCache> constants[] = {
		{ StringName("h_separation", true), &ThemeCache::icon_separation },
		{ StringName("tab_separation", true), &ThemeCache::tab_separation },
		{ StringName("icon_max_width", true), &ThemeCache::icon_max_width },
		{ StringName("outline_size", true), &ThemeCache::outline_size },
	};
	for (const TabBarForward<int, ThemeCache> &forward : constants) {
		tab_bar->add_theme_constant_override(forward.item, theme_cache.*forward.value);
	}
}

// A sound the theme leaves empty is not forced on the tab bar, which keeps its own.
void TabContainer::_forward_theme_sounds() {
	static const TabBarForward<Ref<AudioStream>, ThemeCache> sounds[] = {
		{ StringName("focus_sound", true), &ThemeCache::focus_sound },
		{ StringName("hover_sound", true), &ThemeCache::hover_sound },
		{ StringName("pressed_sound", true), &ThemeCache::pressed_sound },
		{ StringName("pressed_disabled_sound", true), &ThemeCache::pressed_disabled_sound },
		{ StringName("drag_started_sound", true), &ThemeCache::drag_started_sound },
		{ StringName("drag_ended_sound", true), &ThemeCache::drag_ended_sound },
	};
	for (const TabBarForward<Ref<AudioStream>, ThemeCache> &forward : sounds) {
		const Ref<AudioStream> &sound = theme_cache.*forward.value;
		if (sound.is_valid()) {
			tab_bar->add_theme_sound_override(forward.item, sound);
		}
	}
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

	_register_properties();
	_register_theme_items();
	_register_tab_properties();
}

void TabContainer::_register_properties() {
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
}

void TabContainer::_register_theme_items() {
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
}

void TabContainer::_register_tab_properties() {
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
	// The tab bar sits in the header row, which remembers the container it belongs to.
	const Entity *row = in_tab_bar ? Object::cast_to<HBoxContainer>(in_tab_bar->get_parent()) : nullptr;
	if (!row || !row->has_meta(TAB_CONTAINER_META)) {
		return nullptr;
	}
	return Object::cast_to<TabContainer>(row->get_meta(TAB_CONTAINER_META).get_validated_object());
}

void TabContainer::_create_header() {
	internal_container = heap_new(HBoxContainer);
	internal_container->add_theme_constant_override(CACHED_NAME("separation"), 0);
	internal_container->set_anchors_and_offsets_preset(Control::PRESET_TOP_WIDE);
	internal_container->set_use_parent_material(true);
	add_child(internal_container, false, INTERNAL_MODE_FRONT);
	internal_container->set_meta(TAB_CONTAINER_META, this);
}

void TabContainer::_create_tab_bar() {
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
}

TabContainer::TabContainer() {
	if (TAB_CONTAINER_META.is_empty()) {
		TAB_CONTAINER_META = StringName("_tab_container", true);
	}
	connect(SCENE_NAME(maximum_size_changed), member_callable(this, &TabContainer::_maximum_size_changed));

	_create_header();
	_create_tab_bar();

	property_helper.setup_for_instance(base_property_helper, this);
	property_helper.enable_out_of_bounds_assign();
}
