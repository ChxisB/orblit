/**************************************************************************/
/*  tab_bar_drag_drop.cpp                                                 */

#include "core/object/callable_mp.h"
#include "scene/stage/timer.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/box_container.h"
#include "scene/ui/label.h"
#include "scene/ui/tab_bar.h"
#include "scene/ui/texture_rect.h"

// A drag carries a dictionary with these keys. `type` is always "tab" and
// `tab_type` tells apart the kinds of tab strip that may exchange tabs.
namespace tab_bar_drag {
constexpr const char *KEY_TYPE = "type";
constexpr const char *KEY_TAB_TYPE = "tab_type";
constexpr const char *KEY_TAB_INDEX = "tab_index";
constexpr const char *KEY_FROM_PATH = "from_path";
constexpr const char *TYPE_TAB = "tab";
// Drags and drops started from code have no pointer. They pass a point at
// infinity, which stands for the current tab.
const Vector2 NO_POINTER = Vector2(Math::INF, Math::INF);

inline String get_string(const Dictionary &in_data, const char *in_key) {
	return in_data.get(in_key, "").operator String();
}
} // namespace tab_bar_drag

// Entry points from the engine.

Variant TabBar::get_drag_data(const Point2 &in_point) {
	if (!drag_drop_allowed) {
		return Variant();
	}

	const Variant inherited_data = Control::get_drag_data(in_point);
	if (inherited_data != Variant()) {
		return inherited_data;
	}
	if (drag_to_rearrange_enabled) {
		return _handle_get_drag_data("tab_bar_tab", in_point);
	}
	return Variant();
}

bool TabBar::can_drop_data(const Point2 &in_point, const Variant &in_data) const {
	if (switch_on_drag_hover) {
		_handle_switch_on_hover(in_data);
	}

	if (Control::can_drop_data(in_point, in_data)) {
		return true;
	}
	if (drag_to_rearrange_enabled) {
		return _handle_can_drop_data("tab_bar_tab", in_point, in_data);
	}
	return false;
}

void TabBar::drop_data(const Point2 &in_point, const Variant &in_data) {
	Control::drop_data(in_point, in_data);

	if (drag_to_rearrange_enabled) {
		_handle_drop_data("tab_bar_tab", in_point, in_data, member_callable(this, &TabBar::move_tab), member_callable(this, &TabBar::_move_tab_from));
	}
}

// Starting a drag.

void TabBar::_add_drag_icon(HBoxContainer *in_preview, int in_tab) const {
	if (tabs[in_tab].icon.is_null()) {
		return;
	}

	TextureRect *icon = heap_new(TextureRect);
	icon->set_texture(tabs[in_tab].icon);
	icon->set_stretch_mode(TextureRect::STRETCH_KEEP_ASPECT_CENTERED);
	icon->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	icon->set_custom_minimum_size(_get_icon_size(in_tab));
	icon->set_modulate(theme_cache.icon_selected_color);
	in_preview->add_child(icon);
}

void TabBar::_add_drag_title(HBoxContainer *in_preview, int in_tab) const {
	const String title = get_tab_title(in_tab);
	if (title.is_empty()) {
		return;
	}

	Label *label = heap_new(Label(title));
	// Follows how the tab itself translates its title.
	label->set_auto_translate_mode(get_auto_translate_mode());
	label->add_theme_font_override(SCENE_NAME(font), theme_cache.font);
	label->add_theme_font_size_override(SCENE_NAME(font_size), theme_cache.font_size);
	label->add_theme_constant_override(CACHED_NAME("outline_size"), theme_cache.outline_size);
	label->add_theme_color_override(SCENE_NAME(font_color), theme_cache.font_selected_color);
	label->add_theme_color_override(CACHED_NAME("font_outline_color"), theme_cache.font_outline_color);
	// An empty style keeps the theme's label margins out of the preview.
	label->add_theme_style_override(CoreStringName(normal), heap_new(StyleBoxEmpty()));
	in_preview->add_child(label);
}

Variant TabBar::_handle_get_drag_data(const String &in_type, const Point2 &in_point) {
	const int dragged_tab = in_point == tab_bar_drag::NO_POINTER ? current_tab : get_tab_idx_at_point(in_point);
	if (dragged_tab < 0) {
		return Variant();
	}

	HBoxContainer *preview = heap_new(HBoxContainer);
	preview->add_theme_constant_override(CACHED_NAME("separation"), theme_cache.h_separation);
	_add_drag_icon(preview, dragged_tab);
	_add_drag_title(preview, dragged_tab);
	set_drag_preview(preview);

	Dictionary drag_data;
	drag_data[tab_bar_drag::KEY_TYPE] = tab_bar_drag::TYPE_TAB;
	drag_data[tab_bar_drag::KEY_TAB_TYPE] = in_type;
	drag_data[tab_bar_drag::KEY_TAB_INDEX] = dragged_tab;
	drag_data[tab_bar_drag::KEY_FROM_PATH] = get_path();
	return drag_data;
}

// Accepting a drop.

TabBar *TabBar::_get_rearrange_partner(const EntityPath &in_path) const {
	if (get_tabs_rearrange_group() == -1) {
		return nullptr;
	}
	TabBar *other = Object::cast_to<TabBar>(get_entity(in_path));
	if (other != nullptr && other->get_tabs_rearrange_group() == get_tabs_rearrange_group()) {
		return other;
	}
	return nullptr;
}

bool TabBar::_handle_can_drop_data(const String &in_type, const Point2 &, const Variant &in_data) const {
	// The point is unused. TabContainer forwards the same arguments to every drag function.
	Dictionary saved_data = in_data;
	if (tab_bar_drag::get_string(saved_data, tab_bar_drag::KEY_TYPE) != tab_bar_drag::TYPE_TAB || tab_bar_drag::get_string(saved_data, tab_bar_drag::KEY_TAB_TYPE) != in_type) {
		return false;
	}

	const EntityPath from_path = saved_data[tab_bar_drag::KEY_FROM_PATH];
	return from_path == get_path() || _get_rearrange_partner(from_path) != nullptr;
}

// Dropping.

int TabBar::_get_drop_slot_in_bar(int in_dragged_tab, int in_hovered_tab, const Point2 &in_point) const {
	const bool rtl = is_layout_rtl();
	if (in_hovered_tab == -1) {
		// Dropped past the row: the tab goes to whichever end is nearer.
		const int first_tab_left = tabs.is_empty() ? 0 : get_tab_rect(0).position.x;
		return (rtl ^ (in_point.x < first_tab_left)) ? 0 : get_tab_count() - 1;
	}

	// The tab lands before or after the hovered one, and taking its own
	// place out of the row shifts the slot by one.
	const Rect2 rect = get_tab_rect(in_hovered_tab);
	int slot = in_hovered_tab;
	if (rtl ^ (in_point.x <= rect.position.x + rect.size.width / 2)) {
		if (in_hovered_tab > in_dragged_tab) {
			slot -= 1;
		}
	} else if (in_dragged_tab > in_hovered_tab) {
		slot += 1;
	}
	return slot;
}

int TabBar::_get_drop_slot_from_other_bar(int in_hovered_tab, const Point2 &in_point) const {
	const bool rtl = is_layout_rtl();
	if (in_hovered_tab == -1) {
		return tabs.is_empty() || (rtl ^ (in_point.x < get_tab_rect(0).position.x)) ? 0 : get_tab_count();
	}

	const Rect2 rect = get_tab_rect(in_hovered_tab);
	if (rtl ^ (in_point.x > rect.position.x + rect.size.width / 2)) {
		return in_hovered_tab + 1;
	}
	return in_hovered_tab;
}

void TabBar::_handle_drop_data(const String &in_type, const Point2 &in_point, const Variant &in_data, const Callable &in_move_tab_callback, const Callable &in_move_tab_from_other_callback) {
	Dictionary saved_data = in_data;
	if (tab_bar_drag::get_string(saved_data, tab_bar_drag::KEY_TYPE) != tab_bar_drag::TYPE_TAB || tab_bar_drag::get_string(saved_data, tab_bar_drag::KEY_TAB_TYPE) != in_type) {
		return;
	}

	const int dragged_tab = saved_data[tab_bar_drag::KEY_TAB_INDEX];
	const int hovered_tab_at_drop = in_point == tab_bar_drag::NO_POINTER ? current_tab : get_closest_tab_idx_to_point(in_point);
	const EntityPath from_path = saved_data[tab_bar_drag::KEY_FROM_PATH];

	if (from_path == get_path()) {
		if (dragged_tab == hovered_tab_at_drop) {
			return;
		}

		const int slot = _get_drop_slot_in_bar(dragged_tab, hovered_tab_at_drop, in_point);
		in_move_tab_callback.call(dragged_tab, slot);
		if (!is_tab_disabled(slot)) {
			emit_signal(CACHED_NAME("active_tab_rearranged"), slot);
			set_current_tab(slot);
		}
		return;
	}

	TabBar *from_bar = _get_rearrange_partner(from_path);
	if (from_bar == nullptr || dragged_tab >= from_bar->get_tab_count()) {
		return;
	}
	in_move_tab_from_other_callback.call(from_bar, dragged_tab, _get_drop_slot_from_other_bar(hovered_tab_at_drop, in_point));
}

void TabBar::_move_tab_from(TabBar *in_from_bar, int in_from_index, int in_to_index) {
	Tab moving_tab = in_from_bar->tabs[in_from_index];
	// The accessibility element belongs to the bar that created it.
	moving_tab.accessibility_element = RID();
	moving_tab.accessibility_stale = true;
	in_from_bar->remove_tab(in_from_index);
	tabs.insert(in_to_index, moving_tab);

	if (tabs.size() > 1) {
		if (current_tab >= in_to_index) {
			current_tab++;
		}
		if (previous_tab >= in_to_index) {
			previous_tab++;
		}
	}

	if (!is_tab_disabled(in_to_index)) {
		set_current_tab(in_to_index);
	} else {
		_relayout();
		queue_redraw();
	}

	queue_accessibility_update();
	update_desired_size();
	update_minimum_size();
}

// Hover switching.

void TabBar::_handle_switch_on_hover(const Variant &in_data) const {
	Dictionary saved_data = in_data;
	// A dragged tab is being rearranged, so hovering must not select anything.
	if (tab_bar_drag::get_string(saved_data, tab_bar_drag::KEY_TYPE) == tab_bar_drag::TYPE_TAB) {
		return;
	}

	if (hovered_tab > -1 && hovered_tab != current_tab) {
		if (hover_switch_timer->is_stopped()) {
			hover_switch_timer->start(theme_cache.hover_switch_wait_msec * 0.001);
		}
	} else if (!hover_switch_timer->is_stopped()) {
		hover_switch_timer->stop();
	}
}

void TabBar::_on_hover_switch_timeout() {
	set_current_tab(hovered_tab);
}

// Drop mark.

int TabBar::_get_drop_mark_x_beside(int in_closest_tab, float in_mouse_x) const {
	const bool rtl = is_layout_rtl();
	const Rect2 rect = get_tab_rect(in_closest_tab);
	int x = rect.position.x;

	// The mark sits half a separation outside the tab, but not at the row's ends.
	const bool has_tab_to_left = -1 != (rtl ? get_next_available(in_closest_tab) : get_previous_available(in_closest_tab));
	const bool has_tab_to_right = -1 != (rtl ? get_previous_available(in_closest_tab) : get_next_available(in_closest_tab));

	if (in_mouse_x > rect.get_center().x) {
		x += rect.size.x;
		if (has_tab_to_right) {
			x += Math::ceil(0.5f * theme_cache.tab_separation);
		}
	} else if (has_tab_to_left) {
		x -= Math::floor(0.5f * theme_cache.tab_separation);
	}
	return x;
}

int TabBar::_get_drop_mark_x_at_row_end(float in_mouse_x) const {
	const bool rtl = is_layout_rtl();
	if (rtl ^ (in_mouse_x < get_tab_rect(0).position.x)) {
		const Rect2 first = get_tab_rect(0);
		int x = first.position.x;
		if (rtl) {
			x += first.size.width;
		}
		return x;
	}

	const Rect2 last = get_tab_rect(get_tab_count() - 1);
	int x = last.position.x;
	if (!rtl) {
		x += last.size.width;
	}
	return x;
}

int TabBar::_get_drop_mark_x() const {
	if (tabs.is_empty()) {
		// The mark sits where the first tab would be.
		return is_layout_rtl() ? get_size().x : 0;
	}

	const float mouse_x = get_local_mouse_position().x;
	const int closest_tab = get_closest_tab_idx_to_point(get_local_mouse_position());
	if (closest_tab != -1) {
		return _get_drop_mark_x_beside(closest_tab, mouse_x);
	}
	return _get_drop_mark_x_at_row_end(mouse_x);
}

void TabBar::_draw_tab_drop(RID in_canvas_item) {
	const Ref<Texture2D> &mark = theme_cache.drop_mark_icon;
	const Point2 corner(_get_drop_mark_x() - mark->get_width() / 2, (get_size().height - mark->get_height()) / 2);
	mark->draw(in_canvas_item, corner, theme_cache.drop_mark_color);
}
