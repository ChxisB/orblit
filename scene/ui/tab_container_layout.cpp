/**************************************************************************/
/*  tab_container_layout.cpp                                              */

#include "core/input/input_event.h"
#include "core/object/callable_mp.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/tab_container.h"

// A page that maximizes along an axis asks for its maximum size there.
static Size2 _get_tab_page_size(const Control *in_page, bool in_use_desired_sizes) {
	const Size2 min_size = in_use_desired_sizes ? in_page->get_bound_desired_size() : in_page->get_bound_minimum_size();
	const Size2 max_size = in_page->get_custom_maximum_size();
	const bool fill_x = max_size.x >= 0 && in_page->get_h_size_flags().has_flag(Control::SIZE_MAXIMIZE);
	const bool fill_y = max_size.y >= 0 && in_page->get_v_size_flags().has_flag(Control::SIZE_MAXIMIZE);
	return Size2(fill_x ? max_size.x : min_size.x, fill_y ? max_size.y : min_size.y);
}

// The row can be taken out of the container, to sit somewhere else. It then takes no room here.
bool TabContainer::_is_tab_bar_owned() const {
	return internal_container->get_parent() == this;
}

// The row takes no room when it is hidden, or holds nothing but a tab bar without tabs.
int TabContainer::_get_header_height() const {
	if (!tabs_visible || (get_tab_count() == 0 && internal_container->get_child_count() == 1)) {
		return 0;
	}
	return int(internal_container->get_bound_minimum_size().height + theme_cache.tabbar_style->get_margin(SIDE_TOP) + theme_cache.tabbar_style->get_margin(SIDE_BOTTOM));
}

Size2 TabContainer::_get_header_style_margins() const {
	const Ref<StyleBox> &style = theme_cache.tabbar_style;
	return Size2(style->get_margin(SIDE_LEFT) + style->get_margin(SIDE_RIGHT), style->get_margin(SIDE_TOP) + style->get_margin(SIDE_BOTTOM));
}

void TabContainer::_on_direction_changed() {
	if (popup_button) {
		popup_button->set_button_icon(theme_cache.menu_icon);
		_place_popup_button();
	}

	_update_margins();
	member_callable(this, &TabContainer::_repaint).call_deferred();
}

void TabContainer::_draw_backgrounds() {
	const RID canvas = get_canvas_item();
	const Size2 size = get_size();

	// Only the page area is drawn while the row is hidden or sits elsewhere.
	if (!tabs_visible || !_is_tab_bar_owned()) {
		theme_cache.panel_style->draw(canvas, Rect2(Point2(), size));
		return;
	}
	const int header = _get_header_height();
	const bool bottom = tabs_position == POSITION_BOTTOM;
	theme_cache.tabbar_style->draw(canvas, Rect2(0, bottom ? int(size.height - header) : 0, size.width, header));
	theme_cache.panel_style->draw(canvas, Rect2(0, bottom ? 0 : header, size.width, size.height - header));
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
	if (_is_tab_bar_owned()) {
		_place_header();
	}

	updating_visibility = true;
	_show_pages();
	updating_visibility = false;

	update_minimum_size();
	layout_pending_finish();
}

// Only the top and bottom edges move. The tab bar shifts its tabs when its own width changes.
void TabContainer::_place_header() {
	const float top_margin = theme_cache.tabbar_style->get_margin(SIDE_TOP);
	const float bottom_margin = theme_cache.tabbar_style->get_margin(SIDE_BOTTOM);

	if (tabs_position == POSITION_BOTTOM) {
		internal_container->set_anchor_and_offset(SIDE_BOTTOM, 1.0, -bottom_margin);
		internal_container->set_anchor_and_offset(SIDE_TOP, 1.0, top_margin - _get_header_height());
	} else {
		internal_container->set_anchor_and_offset(SIDE_TOP, 0.0, top_margin);
		internal_container->set_anchor_and_offset(SIDE_BOTTOM, 0.0, _get_header_height() - bottom_margin);
	}
}

// The others are hidden before the current page is shown, so the order of the tabs does not decide
// the order of the visibility changes.
void TabContainer::_show_pages() {
	Control *current = get_current_tab_control();
	Control *side = _get_side_control();
	for (Control *page : _get_tab_controls()) {
		if (page != current && page != side) {
			page->hide();
		}
	}
	if (!current) {
		return;
	}
	current->show();
	_fill_page_area(current);
	if (side) {
		_fit_side_by_side(current, side);
	}
}

// The whole container, less the header row and the margins of the panel behind the page.
void TabContainer::_fill_page_area(Control *in_page) const {
	in_page->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);

	if (tabs_visible && _is_tab_bar_owned()) {
		const bool bottom = tabs_position == POSITION_BOTTOM;
		in_page->set_offset(bottom ? SIDE_BOTTOM : SIDE_TOP, (bottom ? -1 : 1) * _get_header_height());
	}

	for (const Side edge : { SIDE_TOP, SIDE_LEFT, SIDE_RIGHT, SIDE_BOTTOM }) {
		const float margin = theme_cache.panel_style->get_margin(edge);
		const bool far_edge = edge == SIDE_RIGHT || edge == SIDE_BOTTOM;
		in_page->set_offset(edge, in_page->get_offset(edge) + (far_edge ? -margin : margin));
	}
}

// The row keeps the margins of its style. The side margin is added at the edge the tabs align to.
void TabContainer::_update_margins() {
	if (!_is_tab_bar_owned()) {
		return;
	}
	int left = theme_cache.tabbar_style->get_margin(SIDE_LEFT);
	int right = theme_cache.tabbar_style->get_margin(SIDE_RIGHT);
	if (is_layout_rtl()) {
		SWAP(left, right);
	}

	const bool has_tabs = get_tab_count() > 0;
	const TabBar::AlignmentMode alignment = get_tab_alignment();
	const bool pad_left = has_tabs && alignment == TabBar::ALIGNMENT_LEFT;
	internal_container->set_offset(SIDE_LEFT, pad_left ? left + theme_cache.side_margin : left);

	const bool pad_right = has_tabs && alignment == TabBar::ALIGNMENT_RIGHT && _has_room_for_side_margin(left + right);
	internal_container->set_offset(SIDE_RIGHT, pad_right ? -right - theme_cache.side_margin : -right);

	_maximum_size_changed();
}

// Whether right aligned tabs can take the side margin. The popup button sits at that edge itself,
// and a clipping tab bar must not be pushed into showing its scroll buttons.
bool TabContainer::_has_room_for_side_margin(int in_style_margins) const {
	// The id is checked rather than the popup, to avoid errors when quitting.
	if (popup_obj_id.is_valid()) {
		return false;
	}
	if (!get_clip_tabs()) {
		return true;
	}
	if (tab_bar->get_offset_buttons_visible()) {
		return false;
	}
	if (get_tab_count() == 1) {
		return true;
	}
	const int first_start = tab_bar->get_tab_rect(0).position.x;
	const Rect2 last = tab_bar->get_tab_rect(get_tab_count() - 1);
	const int tabs_width = in_style_margins + last.position.x - first_start + last.size.width;
	return tabs_width + theme_cache.side_margin <= get_size().width;
}

// Whether the side margin adds to the width the container needs.
bool TabContainer::_takes_side_margin() const {
	if (theme_cache.side_margin <= 0 || get_tab_alignment() == TabBar::ALIGNMENT_CENTER) {
		return false;
	}
	return get_tab_alignment() != TabBar::ALIGNMENT_RIGHT || !get_popup();
}

Size2 TabContainer::_get_header_minimum_size(bool in_use_desired_sizes) const {
	Size2 ms = in_use_desired_sizes ? internal_container->get_bound_desired_size() : internal_container->get_minimum_size();
	ms += _get_header_style_margins();

	if (get_popup()) {
		ms.width += in_use_desired_sizes ? popup_button->get_bound_desired_size().x : popup_button->get_minimum_size().x;
	}
	if (_takes_side_margin()) {
		ms.width += theme_cache.side_margin;
	}
	return ms;
}

// The largest page. A page paired beside the current one adds its width instead.
Size2 TabContainer::_get_pages_minimum_size(bool in_use_desired_sizes) const {
	const Vector<Control *> pages = _get_tab_controls();
	const Control *side = _get_side_control();
	real_t side_width = 0;
	Size2 largest;
	for (const Control *page : pages) {
		if (!page->is_visible() && !use_hidden_tabs_for_min_size) {
			continue;
		}
		Size2 page_size = _get_tab_page_size(page, in_use_desired_sizes);
		if (page == side) {
			side_width = page_size.width + side_gap;
			page_size.width = 0;
		}
		largest = largest.max(page_size);
	}
	largest.width += side_width;
	return largest;
}

Size2 TabContainer::_get_minimum_size(bool in_use_desired_sizes) const {
	const bool has_header = tabs_visible && _is_tab_bar_owned();
	const Size2 header = has_header ? _get_header_minimum_size(in_use_desired_sizes) : Size2();
	const Size2 pages = _get_pages_minimum_size(in_use_desired_sizes);
	const Size2 panel = theme_cache.panel_style->get_minimum_size();
	return Size2(MAX(header.width, pages.width + panel.width), header.height + pages.height + panel.height);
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
		ms.height -= tab_bar->get_minimum_size().height;
		if (theme_cache.tabbar_style.is_valid()) {
			ms.height -= _get_header_style_margins().height;
		}
	}
	if (theme_cache.panel_style.is_valid()) {
		ms -= theme_cache.panel_style->get_minimum_size();
	}
	return ms;
}

// The room left for the tabs once the rest of the row has its share. A negative axis has no limit.
Size2 TabContainer::_get_tab_bar_maximum_size() const {
	Size2 ms = get_combined_maximum_size();
	if (!theme_cache.tabbar_style.is_valid()) {
		return ms;
	}
	const Size2 margins = _get_header_style_margins();
	if (ms.width >= 0) {
		ms.width -= margins.width;
		if (get_popup() && popup_button) {
			ms.width -= popup_button->get_minimum_size().x;
		}
		if (_takes_side_margin()) {
			ms.width -= theme_cache.side_margin;
		}
		ms.width = MAX(ms.width, 0);
	}
	if (ms.height >= 0) {
		ms.height = MAX(ms.height - margins.height, 0);
	}
	return ms;
}

void TabContainer::_maximum_size_changed() {
	if (!tab_bar) {
		return;
	}
	const Size2 room = _get_tab_bar_maximum_size();
	internal_container->set_parent_maximum_size_cache(Size2(-1, -1));
	tab_bar->set_custom_maximum_size(room);
}

Vector<int> TabContainer::get_allowed_size_flags_horizontal() const {
	return Vector<int>{ SIZE_MAXIMIZE };
}

Vector<int> TabContainer::get_allowed_size_flags_vertical() const {
	return get_allowed_size_flags_horizontal();
}

// The pair of tabs shown side by side.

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
	for (const Side edge : { SIDE_LEFT, SIDE_TOP, SIDE_BOTTOM }) {
		in_side->set_offset(edge, in_current->get_offset(edge));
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

int TabContainer::get_side_tab() const {
	Control *side = _get_side_control();
	return side ? get_tab_idx_from_control(side) : -1;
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
