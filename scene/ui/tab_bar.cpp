/**************************************************************************/
/*  tab_bar.cpp                                                           */

#include "tab_bar.h"

#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/stage/timer.h"
#include "scene/theme/theme_db.h"
#include "systems/display/accessibility_system.h"

namespace tab_bar_storage {

// Where the tab that sat at `in_index` ends up once the tab at `in_from` is
// moved to `in_to`. Tabs between the two positions shift by one.
inline int index_after_move(int in_index, int in_from, int in_to) {
	if (in_index == in_from) {
		return in_to;
	}
	if (in_index > in_from && in_index <= in_to) {
		return in_index - 1;
	}
	if (in_index < in_from && in_index >= in_to) {
		return in_index + 1;
	}
	return in_index;
}

} // namespace tab_bar_storage

// Text shaping.

void TabBar::_shape_title(int in_tab) {
	Tab &tab = tabs.write[in_tab];
	const Ref<TextLine> &line = tab.shaped_text;

	line->clear();
	line->set_width(-1);
	if (tab.text_direction == Control::TEXT_DIRECTION_INHERITED) {
		line->set_direction(is_layout_rtl() ? TextSystem::DIRECTION_RTL : TextSystem::DIRECTION_LTR);
	} else {
		line->set_direction(static_cast<TextSystem::Direction>(tab.text_direction));
	}

	const String language = tab.language.is_empty() ? _get_locale() : tab.language;
	line->add_string(atr(tab.text), theme_cache.font, theme_cache.font_size, language);
}

// Keeping the layout, redraw and size hints in step after a change.

void TabBar::_relayout_and_follow_selection() {
	_relayout();
	_trim_excess_scroll();
	if (scroll_to_selected) {
		ensure_tab_visible(current_tab);
	}
}

// A new size or a new theme can move the visible window by itself. The view
// only chases the selected tab when that happened.
void TabBar::_relayout_after_metrics_change() {
	const int old_first = first_drawn_tab;
	const int old_last = last_drawn_tab;

	_relayout();
	_trim_excess_scroll();

	const bool window_moved = first_drawn_tab != old_first || last_drawn_tab != old_last;
	if (scroll_to_selected && window_moved) {
		ensure_tab_visible(current_tab);
	}
}

void TabBar::_request_resize() {
	queue_redraw();
	update_desired_size();
	update_minimum_size();
}

// Notifications.

void TabBar::_repeat_gamepad_navigation() {
	Input *input = Input::get_singleton();

	if (input->is_action_just_released("ui_left") || input->is_action_just_released("ui_right")) {
		gamepad_repeat_countdown = GAMEPAD_FIRST_REPEAT_DELAY;
		set_internal_frame_enabled(false);
		return;
	}

	gamepad_repeat_countdown -= get_frame_delta();
	if (gamepad_repeat_countdown > 0) {
		return;
	}
	gamepad_repeat_countdown += GAMEPAD_REPEAT_INTERVAL;

	if (input->is_action_pressed("ui_right")) {
		_navigate_to(_get_available_tab_toward(true));
	}
	if (input->is_action_pressed("ui_left")) {
		_navigate_to(_get_available_tab_toward(false));
	}
}

void TabBar::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			if (scroll_to_selected) {
				ensure_tab_visible(current_tab);
			}
			// Set even when no tab was added, so a later current tab is not deferred.
			startup_complete = true;
		} break;

		case NOTIFICATION_INTERNAL_FRAME: {
			_repeat_gamepad_navigation();
		} break;

		case NOTIFICATION_EXIT_STAGE:
		case NOTIFICATION_ACCESSIBILITY_INVALIDATE: {
			_forget_accessibility_elements();
		} break;

		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			_update_accessibility();
		} break;

		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED: {
			queue_redraw();
		} break;

		case NOTIFICATION_THEME_CHANGED:
		case NOTIFICATION_TRANSLATION_CHANGED: {
			for (int i = 0; i < tabs.size(); i++) {
				_shape_title(i);
			}
			queue_accessibility_update();
			queue_redraw();

			_relayout_after_metrics_change();
			update_desired_size();
			update_minimum_size();
		} break;

		case NOTIFICATION_RESIZED: {
			_relayout_after_metrics_change();
		} break;

		case NOTIFICATION_DRAG_END: {
			if (valid_drag_over) {
				valid_drag_over = false;
				play_theme_sound(theme_cache.drag_ended_sound);
				queue_redraw();
			}
			[[fallthrough]];
		}

		case NOTIFICATION_MOUSE_EXIT: {
			if (!hover_switch_timer->is_stopped()) {
				hover_switch_timer->stop();
			}
		} break;

		case NOTIFICATION_DRAW: {
			_draw_tabs();
		} break;
	}
}

// Accessibility.

RID TabBar::_ensure_tab_element(int in_tab, RID in_bar) const {
	const Tab &tab = tabs[in_tab];
	if (tab.accessibility_element.is_null()) {
		tab.accessibility_element = AccessibilitySystem::get_singleton()->create_sub_element(in_bar, AccessibilitySystemEnums::AccessibilityRole::ROLE_TAB);
		tab.accessibility_stale = true;
	}
	return tab.accessibility_element;
}

RID TabBar::get_tab_accessibility_element(int in_tab) const {
	const RID bar = get_accessibility_element();
	RETURN_VALUE_IF(bar.is_null(), RID());
	return _ensure_tab_element(in_tab, bar);
}

RID TabBar::get_focused_accessibility_element() const {
	if (current_tab == -1) {
		return get_accessibility_element();
	}
	return tabs[current_tab].accessibility_element;
}

void TabBar::_on_accessibility_scroll_into_view(const Variant &, int in_tab) {
	ensure_tab_visible(in_tab);
}

void TabBar::_on_accessibility_focus(const Variant &, int in_tab) {
	set_current_tab(in_tab);
}

void TabBar::_publish_tab_accessibility(int in_tab, RID in_bar) {
	const RID element = _ensure_tab_element(in_tab, in_bar);
	const Tab &tab = tabs[in_tab];
	if (!tab.accessibility_stale) {
		return;
	}

	using Action = AccessibilitySystemEnums::AccessibilityAction;
	using Flag = AccessibilitySystemEnums::AccessibilityFlags;
	AccessibilitySystem *access = AccessibilitySystem::get_singleton();

	access->update_add_action(element, Action::ACTION_SCROLL_INTO_VIEW, member_callable(this, &TabBar::_on_accessibility_scroll_into_view).bind(in_tab));
	access->update_add_action(element, Action::ACTION_FOCUS, member_callable(this, &TabBar::_on_accessibility_focus).bind(in_tab));

	access->update_set_list_item_index(element, in_tab);
	access->update_set_name(element, atr(tab.text));
	access->update_set_list_item_selected(element, in_tab == current_tab);
	access->update_set_flag(element, Flag::FLAG_DISABLED, tab.disabled);
	access->update_set_flag(element, Flag::FLAG_HIDDEN, tab.hidden);
	access->update_set_tooltip(element, tab.tooltip);
	access->update_set_bounds(element, Rect2(Point2(tab.x_offset, 0), Size2(tab.width, get_size().height)));

	tab.accessibility_stale = false;
}

void TabBar::_update_accessibility() {
	const RID bar = get_accessibility_element();
	RETURN_IF(bar.is_null());

	AccessibilitySystem *access = AccessibilitySystem::get_singleton();
	access->update_set_role(bar, AccessibilitySystemEnums::AccessibilityRole::ROLE_TAB_BAR);
	access->update_set_list_item_count(bar, tabs.size());

	for (int i = 0; i < tabs.size(); i++) {
		_publish_tab_accessibility(i, bar);
	}
}

void TabBar::_forget_accessibility_elements() {
	for (int i = 0; i < tabs.size(); i++) {
		tabs.write[i].accessibility_element = RID();
	}
}

void TabBar::_free_tab_accessibility(int in_tab) {
	RID &element = tabs.write[in_tab].accessibility_element;
	if (element.is_valid()) {
		AccessibilitySystem::get_singleton()->free_element(element);
		element = RID();
	}
}

// Adding, removing and moving tabs.

void TabBar::_reset_to_empty() {
	first_drawn_tab = 0;
	last_drawn_tab = 0;
	current_tab = -1;
	previous_tab = -1;
}

void TabBar::_clamp_scroll_window() {
	first_drawn_tab = MIN(first_drawn_tab, tabs.size() - 1);
	last_drawn_tab = MIN(last_drawn_tab, tabs.size() - 1);
}

void TabBar::add_tab(const String &in_title, const Ref<Texture2D> &in_icon) {
	Tab tab;
	tab.text = in_title;
	tab.icon = in_icon;
	tabs.push_back(tab);

	_shape_title(tabs.size() - 1);
	_relayout();
	if (scroll_to_selected) {
		ensure_tab_visible(current_tab);
	}
	queue_accessibility_update();
	_request_resize();

	// Without deselecting, the first tab is selected at once. Outside the
	// stage no signal is sent, because nothing can listen yet.
	if (deselect_enabled || tabs.size() != 1) {
		return;
	}
	if (is_inside_stage()) {
		set_current_tab(0);
	} else {
		current_tab = 0;
		previous_tab = -1;
	}
}

void TabBar::clear_tabs() {
	if (tabs.is_empty()) {
		return;
	}

	for (int i = 0; i < tabs.size(); i++) {
		_free_tab_accessibility(i);
	}
	tabs.clear();
	_reset_to_empty();

	queue_accessibility_update();
	_request_resize();
	notify_property_list_changed();
}

void TabBar::set_tab_count(int in_count) {
	if (in_count == tabs.size()) {
		return;
	}
	RETURN_IF(in_count < 0);

	for (int i = in_count; i < tabs.size(); i++) {
		_free_tab_accessibility(i);
	}
	tabs.resize(in_count);

	if (in_count == 0) {
		_reset_to_empty();
	} else {
		_clamp_scroll_window();
		current_tab = MIN(current_tab, in_count - 1);
		if (current_tab == -1 && !_can_clear_selection()) {
			current_tab = 0;
		}
		_relayout_and_follow_selection();
	}

	if (!startup_complete) {
		startup_complete = true;
		if (deferred_current_tab != NO_DEFERRED_TAB && deferred_current_tab != current_tab) {
			set_current_tab(deferred_current_tab);
		}
	}

	queue_accessibility_update();
	_request_resize();
	notify_property_list_changed();
}

int TabBar::_find_selectable_near(int in_tab) const {
	for (int i = in_tab; i < tabs.size(); i++) {
		if (tabs[i].is_selectable()) {
			return i;
		}
	}
	for (int i = in_tab - 1; i >= 0; i--) {
		if (tabs[i].is_selectable()) {
			return i;
		}
	}
	return -1;
}

void TabBar::remove_tab(int in_tab) {
	RETURN_IF_BAD_INDEX(in_tab, tabs.size());

	_free_tab_accessibility(in_tab);
	tabs.remove_at(in_tab);

	const bool removed_selected = current_tab == in_tab;
	if (current_tab >= in_tab && current_tab > 0) {
		current_tab--;
	}
	if (previous_tab >= in_tab && previous_tab > 0) {
		previous_tab--;
	}

	if (tabs.is_empty()) {
		_reset_to_empty();
	} else {
		// The selection moves to a neighbor without sending `tab_selected`.
		if (current_tab != -1) {
			current_tab = _find_selectable_near(current_tab);
		}
		_clamp_scroll_window();
		_relayout_and_follow_selection();
	}

	queue_accessibility_update();
	_request_resize();
	notify_property_list_changed();

	if (removed_selected && is_inside_stage()) {
		emit_signal(CACHED_NAME("tab_changed"), current_tab);
	}
}

void TabBar::move_tab(int in_from, int in_to) {
	if (in_from == in_to) {
		return;
	}
	RETURN_IF_BAD_INDEX(in_from, tabs.size());
	RETURN_IF_BAD_INDEX(in_to, tabs.size());

	Tab moved = tabs[in_from];
	moved.accessibility_stale = true;
	tabs.remove_at(in_from);
	tabs.insert(in_to, moved);

	current_tab = tab_bar_storage::index_after_move(current_tab, in_from, in_to);
	previous_tab = tab_bar_storage::index_after_move(previous_tab, in_from, in_to);

	_relayout_and_follow_selection();
	queue_accessibility_update();
	queue_redraw();
	notify_property_list_changed();
}

// Selection.

bool TabBar::_has_selectable_tab() const {
	for (const Tab &tab : tabs) {
		if (tab.is_selectable()) {
			return true;
		}
	}
	return false;
}

// With nothing to select, clearing the selection is the only valid state.
bool TabBar::_can_clear_selection() const {
	return deselect_enabled || !_has_selectable_tab();
}

void TabBar::set_current_tab(int in_tab) {
	if (in_tab == -1) {
		RETURN_IF_MSG(!_can_clear_selection(), "Cannot deselect tabs, deselection is not enabled.");
	} else {
		// Before the first tab count is known, an index past the end is kept for later.
		if (!startup_complete && in_tab >= get_tab_count()) {
			deferred_current_tab = in_tab;
			return;
		}
		RETURN_IF_BAD_INDEX(in_tab, get_tab_count());
	}

	previous_tab = current_tab;
	current_tab = in_tab;

	emit_signal(CACHED_NAME("tab_selected"), current_tab);
	if (current_tab == previous_tab) {
		return;
	}

	_relayout();
	if (scroll_to_selected) {
		ensure_tab_visible(current_tab);
	}
	queue_accessibility_update();
	queue_redraw();

	emit_signal(CACHED_NAME("tab_changed"), current_tab);
}

// Neither search wraps around the ends.

int TabBar::get_previous_available(int in_from) const {
	RETURN_VALUE_IF(in_from < -1 || in_from > get_tab_count(), -1);
	const int start = in_from == -1 ? current_tab : in_from;
	for (int i = start - 1; i >= 0; i--) {
		if (tabs[i].is_selectable()) {
			return i;
		}
	}
	return -1;
}

int TabBar::get_next_available(int in_from) const {
	RETURN_VALUE_IF(in_from < -1 || in_from > get_tab_count(), -1);
	const int start = in_from == -1 ? current_tab : in_from;
	for (int i = start + 1; i < tabs.size(); i++) {
		if (tabs[i].is_selectable()) {
			return i;
		}
	}
	return -1;
}

bool TabBar::select_previous_available() {
	const int target = get_previous_available();
	if (target != -1) {
		set_current_tab(target);
	}
	return target != -1;
}

bool TabBar::select_next_available() {
	const int target = get_next_available();
	if (target != -1) {
		set_current_tab(target);
	}
	return target != -1;
}

void TabBar::set_deselect_enabled(bool in_enabled) {
	if (deselect_enabled == in_enabled) {
		return;
	}
	deselect_enabled = in_enabled;
	if (!deselect_enabled && current_tab == -1 && !tabs.is_empty()) {
		select_next_available();
	}
}

// Per-tab content. Changes that can resize a tab lay the bar out again.

void TabBar::set_tab_title(int in_tab, const String &in_title) {
	RETURN_IF_BAD_INDEX(in_tab, tabs.size());
	if (tabs[in_tab].text == in_title) {
		return;
	}

	tabs.write[in_tab].text = in_title;
	_shape_title(in_tab);
	_relayout_and_follow_selection();
	queue_accessibility_update();
	_request_resize();
}

String TabBar::get_tab_title(int in_tab) const {
	RETURN_VALUE_IF_BAD_INDEX(in_tab, tabs.size(), "");
	return tabs[in_tab].text;
}

void TabBar::set_tab_tooltip(int in_tab, const String &in_tooltip) {
	RETURN_IF_BAD_INDEX(in_tab, tabs.size());
	tabs.write[in_tab].tooltip = in_tooltip;
	queue_accessibility_update();
}

String TabBar::get_tab_tooltip(int in_tab) const {
	RETURN_VALUE_IF_BAD_INDEX(in_tab, tabs.size(), "");
	return tabs[in_tab].tooltip;
}

void TabBar::set_tab_text_direction(int in_tab, Control::TextDirection in_direction) {
	RETURN_IF_BAD_INDEX(in_tab, tabs.size());
	RETURN_IF(static_cast<int>(in_direction) < -1 || static_cast<int>(in_direction) > 3);
	if (tabs[in_tab].text_direction == in_direction) {
		return;
	}

	tabs.write[in_tab].text_direction = in_direction;
	_shape_title(in_tab);
	queue_accessibility_update();
	queue_redraw();
}

Control::TextDirection TabBar::get_tab_text_direction(int in_tab) const {
	RETURN_VALUE_IF_BAD_INDEX(in_tab, tabs.size(), Control::TEXT_DIRECTION_INHERITED);
	return tabs[in_tab].text_direction;
}

void TabBar::set_tab_language(int in_tab, const String &in_language) {
	RETURN_IF_BAD_INDEX(in_tab, tabs.size());
	if (tabs[in_tab].language == in_language) {
		return;
	}

	tabs.write[in_tab].language = in_language;
	_shape_title(in_tab);
	_relayout_and_follow_selection();
	queue_accessibility_update();
	_request_resize();
}

String TabBar::get_tab_language(int in_tab) const {
	RETURN_VALUE_IF_BAD_INDEX(in_tab, tabs.size(), "");
	return tabs[in_tab].language;
}

void TabBar::set_tab_icon(int in_tab, const Ref<Texture2D> &in_icon) {
	RETURN_IF_BAD_INDEX(in_tab, tabs.size());
	if (tabs[in_tab].icon == in_icon) {
		return;
	}

	tabs.write[in_tab].icon = in_icon;
	_relayout_and_follow_selection();
	_request_resize();
}

Ref<Texture2D> TabBar::get_tab_icon(int in_tab) const {
	RETURN_VALUE_IF_BAD_INDEX(in_tab, tabs.size(), Ref<Texture2D>());
	return tabs[in_tab].icon;
}

void TabBar::set_tab_icon_max_width(int in_tab, int in_width) {
	RETURN_IF_BAD_INDEX(in_tab, tabs.size());
	if (tabs[in_tab].icon_max_width == in_width) {
		return;
	}

	tabs.write[in_tab].icon_max_width = in_width;
	_relayout_and_follow_selection();
	_request_resize();
}

int TabBar::get_tab_icon_max_width(int in_tab) const {
	RETURN_VALUE_IF_BAD_INDEX(in_tab, tabs.size(), 0);
	return tabs[in_tab].icon_max_width;
}

void TabBar::set_tab_button_icon(int in_tab, const Ref<Texture2D> &in_icon) {
	RETURN_IF_BAD_INDEX(in_tab, tabs.size());
	if (tabs[in_tab].right_button == in_icon) {
		return;
	}

	tabs.write[in_tab].right_button = in_icon;
	_relayout_and_follow_selection();
	_request_resize();
}

Ref<Texture2D> TabBar::get_tab_button_icon(int in_tab) const {
	RETURN_VALUE_IF_BAD_INDEX(in_tab, tabs.size(), Ref<Texture2D>());
	return tabs[in_tab].right_button;
}

void TabBar::set_tab_disabled(int in_tab, bool in_disabled) {
	RETURN_IF_BAD_INDEX(in_tab, tabs.size());
	if (tabs[in_tab].disabled == in_disabled) {
		return;
	}

	tabs.write[in_tab].disabled = in_disabled;
	_relayout_and_follow_selection();
	queue_accessibility_update();
	_request_resize();
}

bool TabBar::is_tab_disabled(int in_tab) const {
	RETURN_VALUE_IF_BAD_INDEX(in_tab, tabs.size(), false);
	return tabs[in_tab].disabled;
}

void TabBar::set_tab_hidden(int in_tab, bool in_hidden) {
	RETURN_IF_BAD_INDEX(in_tab, tabs.size());
	if (tabs[in_tab].hidden == in_hidden) {
		return;
	}

	tabs.write[in_tab].hidden = in_hidden;
	_relayout_and_follow_selection();
	queue_accessibility_update();
	_request_resize();
}

bool TabBar::is_tab_hidden(int in_tab) const {
	RETURN_VALUE_IF_BAD_INDEX(in_tab, tabs.size(), false);
	return tabs[in_tab].hidden;
}

void TabBar::set_tab_metadata(int in_tab, const Variant &in_metadata) {
	RETURN_IF_BAD_INDEX(in_tab, tabs.size());
	tabs.write[in_tab].metadata = in_metadata;
}

Variant TabBar::get_tab_metadata(int in_tab) const {
	RETURN_VALUE_IF_BAD_INDEX(in_tab, tabs.size(), Variant());
	return tabs[in_tab].metadata;
}

void TabBar::set_font_color_override_all(int in_tab, const Color &in_color) {
	RETURN_IF_BAD_INDEX(in_tab, tabs.size());

	for (Color &override_color : tabs.write[in_tab].font_color_overrides) {
		override_color = in_color;
	}
	queue_redraw();
}

void TabBar::set_font_color_override(int in_tab, DrawMode in_mode, const Color &in_color) {
	RETURN_IF_BAD_INDEX(in_tab, tabs.size());
	RETURN_IF_BAD_INDEX(in_mode, DrawMode::DRAW_MAX);
	if (tabs[in_tab].font_color_overrides[in_mode] == in_color) {
		return;
	}

	tabs.write[in_tab].font_color_overrides[in_mode] = in_color;
	queue_redraw();
}

Color TabBar::get_font_color_override(int in_tab, DrawMode in_mode) const {
	RETURN_VALUE_IF_BAD_INDEX(in_tab, tabs.size(), Color());
	RETURN_VALUE_IF_BAD_INDEX(in_mode, DrawMode::DRAW_MAX, Color());
	return tabs[in_tab].font_color_overrides[in_mode];
}

// Bar-wide settings.

void TabBar::set_tab_alignment(AlignmentMode in_alignment) {
	RETURN_IF_BAD_INDEX(in_alignment, ALIGNMENT_MAX);
	if (tab_alignment == in_alignment) {
		return;
	}

	tab_alignment = in_alignment;
	_relayout();
	queue_redraw();
}

void TabBar::set_tab_sizing(SizingMode in_sizing) {
	RETURN_IF_BAD_INDEX(in_sizing, TAB_SIZING_MAX);
	if (tab_sizing == in_sizing) {
		return;
	}

	tab_sizing = in_sizing;
	_relayout();
	queue_redraw();
	update_minimum_size();
}

void TabBar::set_clip_tabs(bool in_clip_tabs) {
	if (clip_tabs == in_clip_tabs) {
		return;
	}
	clip_tabs = in_clip_tabs;

	if (!clip_tabs) {
		first_drawn_tab = 0;
		last_drawn_tab = 0;
	}

	_relayout();
	if (scroll_to_selected) {
		ensure_tab_visible(current_tab);
	}
	_request_resize();
}

void TabBar::set_tab_close_display_policy(CloseButtonDisplayPolicy in_policy) {
	RETURN_IF_BAD_INDEX(in_policy, CLOSE_BUTTON_MAX);
	if (close_policy == in_policy) {
		return;
	}

	close_policy = in_policy;
	_relayout_and_follow_selection();
	_request_resize();
}

void TabBar::set_max_tab_width(int in_width) {
	RETURN_IF(in_width < 0);
	if (max_tab_width == in_width) {
		return;
	}

	max_tab_width = in_width;
	_relayout_and_follow_selection();
	_request_resize();
}

void TabBar::set_scroll_to_selected(bool in_enabled) {
	scroll_to_selected = in_enabled;
	if (in_enabled) {
		ensure_tab_visible(current_tab);
	}
}

// Registration.

void TabBar::register_members() {
	// The order of these calls is the order of the methods in the API dump.
	ClassRegistry::bind_method(D_METHOD("set_tab_count", "count"), &TabBar::set_tab_count);
	ClassRegistry::bind_method(D_METHOD("get_tab_count"), &TabBar::get_tab_count);
	ClassRegistry::bind_method(D_METHOD("set_current_tab", "tab_idx"), &TabBar::set_current_tab);
	ClassRegistry::bind_method(D_METHOD("get_current_tab"), &TabBar::get_current_tab);
	ClassRegistry::bind_method(D_METHOD("get_previous_tab"), &TabBar::get_previous_tab);
	ClassRegistry::bind_method(D_METHOD("select_previous_available"), &TabBar::select_previous_available);
	ClassRegistry::bind_method(D_METHOD("select_next_available"), &TabBar::select_next_available);
	ClassRegistry::bind_method(D_METHOD("set_tab_title", "tab_idx", "title"), &TabBar::set_tab_title);
	ClassRegistry::bind_method(D_METHOD("get_tab_title", "tab_idx"), &TabBar::get_tab_title);
	ClassRegistry::bind_method(D_METHOD("set_tab_tooltip", "tab_idx", "tooltip"), &TabBar::set_tab_tooltip);
	ClassRegistry::bind_method(D_METHOD("get_tab_tooltip", "tab_idx"), &TabBar::get_tab_tooltip);
	ClassRegistry::bind_method(D_METHOD("set_tab_text_direction", "tab_idx", "direction"), &TabBar::set_tab_text_direction);
	ClassRegistry::bind_method(D_METHOD("get_tab_text_direction", "tab_idx"), &TabBar::get_tab_text_direction);
	ClassRegistry::bind_method(D_METHOD("set_tab_language", "tab_idx", "language"), &TabBar::set_tab_language);
	ClassRegistry::bind_method(D_METHOD("get_tab_language", "tab_idx"), &TabBar::get_tab_language);
	ClassRegistry::bind_method(D_METHOD("set_tab_icon", "tab_idx", "icon"), &TabBar::set_tab_icon);
	ClassRegistry::bind_method(D_METHOD("get_tab_icon", "tab_idx"), &TabBar::get_tab_icon);
	ClassRegistry::bind_method(D_METHOD("set_tab_icon_max_width", "tab_idx", "width"), &TabBar::set_tab_icon_max_width);
	ClassRegistry::bind_method(D_METHOD("get_tab_icon_max_width", "tab_idx"), &TabBar::get_tab_icon_max_width);
	ClassRegistry::bind_method(D_METHOD("set_tab_button_icon", "tab_idx", "icon"), &TabBar::set_tab_button_icon);
	ClassRegistry::bind_method(D_METHOD("get_tab_button_icon", "tab_idx"), &TabBar::get_tab_button_icon);
	ClassRegistry::bind_method(D_METHOD("set_tab_disabled", "tab_idx", "disabled"), &TabBar::set_tab_disabled);
	ClassRegistry::bind_method(D_METHOD("is_tab_disabled", "tab_idx"), &TabBar::is_tab_disabled);
	ClassRegistry::bind_method(D_METHOD("set_tab_hidden", "tab_idx", "hidden"), &TabBar::set_tab_hidden);
	ClassRegistry::bind_method(D_METHOD("is_tab_hidden", "tab_idx"), &TabBar::is_tab_hidden);
	ClassRegistry::bind_method(D_METHOD("set_tab_metadata", "tab_idx", "metadata"), &TabBar::set_tab_metadata);
	ClassRegistry::bind_method(D_METHOD("get_tab_metadata", "tab_idx"), &TabBar::get_tab_metadata);
	ClassRegistry::bind_method(D_METHOD("remove_tab", "tab_idx"), &TabBar::remove_tab);
	ClassRegistry::bind_method(D_METHOD("add_tab", "title", "icon"), &TabBar::add_tab, DEFVAL(""), DEFVAL(Ref<Texture2D>()));
	ClassRegistry::bind_method(D_METHOD("get_tab_idx_at_point", "point"), &TabBar::get_tab_idx_at_point);
	ClassRegistry::bind_method(D_METHOD("set_tab_alignment", "alignment"), &TabBar::set_tab_alignment);
	ClassRegistry::bind_method(D_METHOD("get_tab_alignment"), &TabBar::get_tab_alignment);
	ClassRegistry::bind_method(D_METHOD("set_tab_sizing", "tab_sizing"), &TabBar::set_tab_sizing);
	ClassRegistry::bind_method(D_METHOD("get_tab_sizing"), &TabBar::get_tab_sizing);
	ClassRegistry::bind_method(D_METHOD("set_clip_tabs", "clip_tabs"), &TabBar::set_clip_tabs);
	ClassRegistry::bind_method(D_METHOD("get_clip_tabs"), &TabBar::get_clip_tabs);
	ClassRegistry::bind_method(D_METHOD("get_tab_offset"), &TabBar::get_tab_offset);
	ClassRegistry::bind_method(D_METHOD("get_offset_buttons_visible"), &TabBar::get_offset_buttons_visible);
	ClassRegistry::bind_method(D_METHOD("ensure_tab_visible", "idx"), &TabBar::ensure_tab_visible);
	ClassRegistry::bind_method(D_METHOD("get_tab_rect", "tab_idx"), &TabBar::get_tab_rect);
	ClassRegistry::bind_method(D_METHOD("move_tab", "from", "to"), &TabBar::move_tab);
	ClassRegistry::bind_method(D_METHOD("set_close_with_middle_mouse", "enabled"), &TabBar::set_close_with_middle_mouse);
	ClassRegistry::bind_method(D_METHOD("get_close_with_middle_mouse"), &TabBar::get_close_with_middle_mouse);
	ClassRegistry::bind_method(D_METHOD("set_tab_close_display_policy", "policy"), &TabBar::set_tab_close_display_policy);
	ClassRegistry::bind_method(D_METHOD("get_tab_close_display_policy"), &TabBar::get_tab_close_display_policy);
	ClassRegistry::bind_method(D_METHOD("set_max_tab_width", "width"), &TabBar::set_max_tab_width);
	ClassRegistry::bind_method(D_METHOD("get_max_tab_width"), &TabBar::get_max_tab_width);
	ClassRegistry::bind_method(D_METHOD("set_scrolling_enabled", "enabled"), &TabBar::set_scrolling_enabled);
	ClassRegistry::bind_method(D_METHOD("get_scrolling_enabled"), &TabBar::get_scrolling_enabled);
	ClassRegistry::bind_method(D_METHOD("set_drag_to_rearrange_enabled", "enabled"), &TabBar::set_drag_to_rearrange_enabled);
	ClassRegistry::bind_method(D_METHOD("get_drag_to_rearrange_enabled"), &TabBar::get_drag_to_rearrange_enabled);
	ClassRegistry::bind_method(D_METHOD("set_switch_on_drag_hover", "enabled"), &TabBar::set_switch_on_drag_hover);
	ClassRegistry::bind_method(D_METHOD("get_switch_on_drag_hover"), &TabBar::get_switch_on_drag_hover);
	ClassRegistry::bind_method(D_METHOD("set_tabs_rearrange_group", "group_id"), &TabBar::set_tabs_rearrange_group);
	ClassRegistry::bind_method(D_METHOD("get_tabs_rearrange_group"), &TabBar::get_tabs_rearrange_group);
	ClassRegistry::bind_method(D_METHOD("set_scroll_to_selected", "enabled"), &TabBar::set_scroll_to_selected);
	ClassRegistry::bind_method(D_METHOD("get_scroll_to_selected"), &TabBar::get_scroll_to_selected);
	ClassRegistry::bind_method(D_METHOD("set_select_with_rmb", "enabled"), &TabBar::set_select_with_rmb);
	ClassRegistry::bind_method(D_METHOD("get_select_with_rmb"), &TabBar::get_select_with_rmb);
	ClassRegistry::bind_method(D_METHOD("set_deselect_enabled", "enabled"), &TabBar::set_deselect_enabled);
	ClassRegistry::bind_method(D_METHOD("get_deselect_enabled"), &TabBar::get_deselect_enabled);
	ClassRegistry::bind_method(D_METHOD("clear_tabs"), &TabBar::clear_tabs);

	for (const char *signal_name : { "tab_selected", "tab_changed", "tab_clicked", "tab_rmb_clicked", "tab_close_pressed", "tab_button_pressed", "tab_hovered" }) {
		ADD_SIGNAL(MethodInfo(signal_name, PropertyInfo(Variant::INT, "tab")));
	}
	ADD_SIGNAL(MethodInfo("active_tab_rearranged", PropertyInfo(Variant::INT, "idx_to")));

	ADD_PROPERTY(PropertyInfo(Variant::INT, "current_tab", PROPERTY_HINT_RANGE, "-1,4096,1"), "set_current_tab", "get_current_tab");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "tab_alignment", PROPERTY_HINT_ENUM, "Left,Center,Right"), "set_tab_alignment", "get_tab_alignment");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "tab_sizing", PROPERTY_HINT_ENUM, "Fit Content,Uniform,Justify,Expand"), "set_tab_sizing", "get_tab_sizing");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "clip_tabs"), "set_clip_tabs", "get_clip_tabs");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "close_with_middle_mouse"), "set_close_with_middle_mouse", "get_close_with_middle_mouse");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "tab_close_display_policy", PROPERTY_HINT_ENUM, "Show Never,Show Active Only,Show Always"), "set_tab_close_display_policy", "get_tab_close_display_policy");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_tab_width", PROPERTY_HINT_RANGE, "0,99999,1,suffix:px"), "set_max_tab_width", "get_max_tab_width");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "scrolling_enabled"), "set_scrolling_enabled", "get_scrolling_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "drag_to_rearrange_enabled"), "set_drag_to_rearrange_enabled", "get_drag_to_rearrange_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "switch_on_drag_hover"), "set_switch_on_drag_hover", "get_switch_on_drag_hover");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "tabs_rearrange_group"), "set_tabs_rearrange_group", "get_tabs_rearrange_group");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "scroll_to_selected"), "set_scroll_to_selected", "get_scroll_to_selected");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "select_with_rmb"), "set_select_with_rmb", "get_select_with_rmb");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "deselect_enabled"), "set_deselect_enabled", "get_deselect_enabled");

	ADD_ARRAY_COUNT("Tabs", "tab_count", "set_tab_count", "get_tab_count", "tab_");

	BIND_ENUM_VALUE(ALIGNMENT_LEFT);
	BIND_ENUM_VALUE(ALIGNMENT_CENTER);
	BIND_ENUM_VALUE(ALIGNMENT_RIGHT);
	BIND_ENUM_VALUE(ALIGNMENT_MAX);

	BIND_ENUM_VALUE(TAB_SIZING_FIT_CONTENT);
	BIND_ENUM_VALUE(TAB_SIZING_UNIFORM);
	BIND_ENUM_VALUE(TAB_SIZING_JUSTIFY);
	BIND_ENUM_VALUE(TAB_SIZING_EXPAND);
	BIND_ENUM_VALUE(TAB_SIZING_MAX);

	BIND_ENUM_VALUE(CLOSE_BUTTON_SHOW_NEVER);
	BIND_ENUM_VALUE(CLOSE_BUTTON_SHOW_ACTIVE_ONLY);
	BIND_ENUM_VALUE(CLOSE_BUTTON_SHOW_ALWAYS);
	BIND_ENUM_VALUE(CLOSE_BUTTON_MAX);

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, TabBar, h_separation);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, TabBar, tab_separation);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, TabBar, icon_max_width);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, TabBar, hover_switch_wait_msec);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, TabBar, outline_size);

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, TabBar, tab_unselected_style, "tab_unselected");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, TabBar, tab_hovered_style, "tab_hovered");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, TabBar, tab_selected_style, "tab_selected");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, TabBar, tab_disabled_style, "tab_disabled");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, TabBar, tab_focus_style, "tab_focus");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, TabBar, tab_group_style, "tab_group");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, TabBar, button_pressed_style, "button_pressed");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, TabBar, button_hl_style, "button_highlight");

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, TabBar, increment_icon, "increment");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, TabBar, increment_hl_icon, "increment_highlight");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, TabBar, decrement_icon, "decrement");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, TabBar, decrement_hl_icon, "decrement_highlight");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, TabBar, drop_mark_icon, "drop_mark");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, TabBar, close_icon, "close");

	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TabBar, drop_mark_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TabBar, font_selected_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TabBar, font_hovered_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TabBar, font_unselected_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TabBar, font_disabled_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TabBar, font_outline_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TabBar, icon_selected_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TabBar, icon_hovered_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TabBar, icon_unselected_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, TabBar, icon_disabled_color);

	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT, TabBar, font);
	BIND_THEME_ITEM(Theme::DATA_TYPE_FONT_SIZE, TabBar, font_size);

	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, TabBar, focus_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, TabBar, hover_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, TabBar, pressed_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, TabBar, pressed_disabled_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, TabBar, drag_started_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, TabBar, drag_ended_sound);

	// Per-tab properties are listed by a helper that compares against an untouched tab.
	const Tab defaults{ Tab::DefaultsOnly{} };
	base_property_helper.set_prefix("tab_");
	base_property_helper.set_array_length_getter(&TabBar::get_tab_count);
	base_property_helper.register_property(PropertyInfo(Variant::STRING, "title"), defaults.text, &TabBar::set_tab_title, &TabBar::get_tab_title);
	base_property_helper.register_property(PropertyInfo(Variant::STRING, "tooltip"), defaults.tooltip, &TabBar::set_tab_tooltip, &TabBar::get_tab_tooltip);
	base_property_helper.register_property(PropertyInfo(Variant::OBJECT, "icon", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), defaults.icon, &TabBar::set_tab_icon, &TabBar::get_tab_icon);
	base_property_helper.register_property(PropertyInfo(Variant::BOOL, "disabled"), defaults.disabled, &TabBar::set_tab_disabled, &TabBar::is_tab_disabled);
	PropertyListHelper::register_base_helper(get_static_class_name(), &base_property_helper);
}

TabBar::TabBar() {
	const float minimum_height = get_minimum_size().height;

	set_focus_mode(FOCUS_ACCESSIBILITY);
	set_size(Size2(get_size().width, minimum_height));
	set_focus_mode(FOCUS_ALL);
	connect(SCENE_NAME(mouse_exited), member_callable(this, &TabBar::_on_mouse_exited));

	hover_switch_timer = heap_new(Timer);
	hover_switch_timer->connect("timeout", member_callable(this, &TabBar::_on_hover_switch_timeout));
	hover_switch_timer->set_one_shot(true);
	add_child(hover_switch_timer, false, INTERNAL_MODE_FRONT);

	property_helper.setup_for_instance(base_property_helper, this);
}
