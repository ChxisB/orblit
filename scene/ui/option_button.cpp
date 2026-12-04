/**************************************************************************/
/*  option_button.cpp                                                     */

#include "option_button.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/theme/theme_db.h"
#include "systems/display/accessibility_system.h"

static const int NONE_SELECTED = -1;

void OptionButton::shortcut_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	if (disable_shortcuts) {
		return;
	}

	if (in_event->is_pressed() && !in_event->is_echo() && !is_disabled() && is_visible_in_stage() && popup->activate_item_by_event(in_event, false)) {
		accept_event();
		return;
	}

	Button::shortcut_input(in_event);
}

Size2 OptionButton::get_minimum_size() const {
	Size2 minsize;
	if (fit_to_longest_item) {
		minsize = _cached_size;
	} else {
		minsize = Button::get_minimum_size();
	}

	if (has_theme_icon(CACHED_NAME("arrow"))) {
		const Size2 padding = _get_largest_stylebox_size();
		const Size2 arrow_size = theme_cache.arrow_icon->get_size();

		Size2 content_size = minsize - padding;
		content_size.width += arrow_size.width + MAX(0, theme_cache.h_separation);
		content_size.height = MAX(content_size.height, arrow_size.height);

		minsize = content_size + padding;
	}

	if (fit_to_longest_item) {
		// Make the width at least the width of the popup.
		minsize.width = MAX(minsize.width, popup->get_contents_minimum_size().width);
	}

	return minsize;
}

void OptionButton::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			RID ae = get_accessibility_element();
			RETURN_IF(ae.is_null());

			AccessibilitySystem::get_singleton()->update_set_role(ae, AccessibilitySystemEnums::AccessibilityRole::ROLE_BUTTON);
			AccessibilitySystem::get_singleton()->update_set_popup_type(ae, AccessibilitySystemEnums::AccessibilityPopupType::POPUP_LIST);
		} break;

		case NOTIFICATION_POSTINITIALIZE: {
			_refresh_size_cache();
			if (has_theme_icon(CACHED_NAME("arrow"))) {
				if (is_layout_rtl()) {
					_set_internal_margin(SIDE_LEFT, theme_cache.arrow_icon->get_width());
				} else {
					_set_internal_margin(SIDE_RIGHT, theme_cache.arrow_icon->get_width());
				}
			}
		} break;

		case NOTIFICATION_DRAW: {
			if (!has_theme_icon(CACHED_NAME("arrow"))) {
				return;
			}

			RID ci = get_canvas_item();
			Color clr = Color(1, 1, 1);
			if (theme_cache.modulate_arrow) {
				switch (get_draw_mode()) {
					case DRAW_PRESSED:
						clr = theme_cache.font_pressed_color;
						break;
					case DRAW_HOVER:
						clr = theme_cache.font_hover_color;
						break;
					case DRAW_HOVER_PRESSED:
						clr = theme_cache.font_hover_pressed_color;
						break;
					case DRAW_DISABLED:
						clr = theme_cache.font_disabled_color;
						break;
					default:
						if (has_focus(true)) {
							clr = theme_cache.font_focus_color;
						} else {
							clr = theme_cache.font_color;
						}
				}
			}

			Size2 size = get_size();

			Point2 ofs;
			if (is_layout_rtl()) {
				ofs = Point2(theme_cache.arrow_margin, int(Math::abs((size.height - theme_cache.arrow_icon->get_height()) / 2)));
			} else {
				ofs = Point2(size.width - theme_cache.arrow_icon->get_width() - theme_cache.arrow_margin, int(Math::abs((size.height - theme_cache.arrow_icon->get_height()) / 2)));
			}
			theme_cache.arrow_icon->draw(ci, ofs, clr);
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED:
		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED: {
			popup->set_layout_direction((Window::LayoutDirection)get_layout_direction());
			[[fallthrough]];
		}
		case NOTIFICATION_THEME_CHANGED: {
			if (has_theme_icon(CACHED_NAME("arrow"))) {
				if (is_layout_rtl()) {
					_set_internal_margin(SIDE_LEFT, theme_cache.arrow_icon->get_width());
					_set_internal_margin(SIDE_RIGHT, 0.f);
				} else {
					_set_internal_margin(SIDE_LEFT, 0.f);
					_set_internal_margin(SIDE_RIGHT, theme_cache.arrow_icon->get_width());
				}
			}
			_refresh_size_cache();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (!is_visible_in_stage()) {
				popup->hide();
			}
		} break;
	}
}

bool OptionButton::_set(const StringName &in_name_arg, const Variant &in_value) {
	int index;
	const String sname = in_name_arg;

	if (property_helper.is_property_valid(sname, &index)) {
		bool valid;
		popup->set(sname.trim_prefix("popup/"), in_value, &valid);

		if (index == current) {
			// Force refreshing currently displayed item.
			current = NONE_SELECTED;
			_select(index, false);
		}

		const String property = sname.get_slicec('/', 2);
		if (property == "text" || property == "icon") {
			_queue_update_size_cache();
		}

		return valid;
	}
	return false;
}

void OptionButton::_focused(int in_which) {
	emit_signal(CACHED_NAME("item_focused"), popup->get_item_index(in_which));
}

void OptionButton::_selected(int in_which) {
	_select(in_which, true);
}

void OptionButton::pressed() {
	if (popup->is_visible()) {
		popup->hide();
		return;
	}

	show_popup();
}

void OptionButton::add_icon_item(const Ref<Texture2D> &in_icon, const String &in_label, int in_id_arg) {
	bool first_selectable = !has_selectable_items();
	popup->add_icon_radio_check_item(in_icon, in_label, in_id_arg);
	if (first_selectable) {
		select(get_item_count() - 1);
	}
	_queue_update_size_cache();
}

void OptionButton::add_item(const String &in_label, int in_id_arg) {
	bool first_selectable = !has_selectable_items();
	popup->add_radio_check_item(in_label, in_id_arg);
	if (first_selectable) {
		select(get_item_count() - 1);
	}
	_queue_update_size_cache();
}

void OptionButton::set_item_text(int in_idx_arg, const String &in_text) {
	popup->set_item_text(in_idx_arg, in_text);

	if (current == in_idx_arg) {
		set_text(in_text);
	}
	_queue_update_size_cache();
}

void OptionButton::set_item_icon(int in_idx_arg, const Ref<Texture2D> &in_icon) {
	popup->set_item_icon(in_idx_arg, in_icon);

	if (current == in_idx_arg) {
		set_button_icon(in_icon);
	}
	_queue_update_size_cache();
}

void OptionButton::set_item_id(int in_idx_arg, int in_id_arg) {
	popup->set_item_id(in_idx_arg, in_id_arg);
}

void OptionButton::set_item_metadata(int in_idx_arg, const Variant &in_metadata) {
	popup->set_item_metadata(in_idx_arg, in_metadata);
}

void OptionButton::set_item_tooltip(int in_idx_arg, const String &in_tooltip) {
	popup->set_item_tooltip(in_idx_arg, in_tooltip);
}

void OptionButton::set_item_auto_translate_mode(int in_idx_arg, AutoTranslateMode in_mode) {
	if (in_idx_arg < 0) {
		in_idx_arg += get_item_count();
	}
	if (popup->get_item_auto_translate_mode(in_idx_arg) == in_mode) {
		return;
	}
	popup->set_item_auto_translate_mode(in_idx_arg, in_mode);

	if (current == in_idx_arg) {
		set_text(popup->get_item_text(in_idx_arg));
	}
	_queue_update_size_cache();
}

void OptionButton::set_item_disabled(int in_idx_arg, bool in_disabled) {
	popup->set_item_disabled(in_idx_arg, in_disabled);
}

String OptionButton::get_item_text(int in_idx_arg) const {
	return popup->get_item_text(in_idx_arg);
}

Ref<Texture2D> OptionButton::get_item_icon(int in_idx_arg) const {
	return popup->get_item_icon(in_idx_arg);
}

int OptionButton::get_item_id(int in_idx_arg) const {
	if (in_idx_arg == NONE_SELECTED) {
		return NONE_SELECTED;
	}

	return popup->get_item_id(in_idx_arg);
}

int OptionButton::get_item_index(int in_id_arg) const {
	return popup->get_item_index(in_id_arg);
}

Variant OptionButton::get_item_metadata(int in_idx_arg) const {
	return popup->get_item_metadata(in_idx_arg);
}

String OptionButton::get_item_tooltip(int in_idx_arg) const {
	return popup->get_item_tooltip(in_idx_arg);
}

Entity::AutoTranslateMode OptionButton::get_item_auto_translate_mode(int in_idx_arg) const {
	return popup->get_item_auto_translate_mode(in_idx_arg);
}

bool OptionButton::is_item_disabled(int in_idx_arg) const {
	return popup->is_item_disabled(in_idx_arg);
}

bool OptionButton::is_item_separator(int in_idx_arg) const {
	return popup->is_item_separator(in_idx_arg);
}
void OptionButton::set_item_count(int in_count) {
	RETURN_IF(in_count < 0);

	int count_old = get_item_count();
	if (in_count == count_old) {
		return;
	}

	if (current > in_count - 1) {
		_select(in_count - 1, false);
	}

	popup->set_item_count(in_count);

	if (in_count > count_old) {
		for (int i = count_old; i < in_count; i++) {
			popup->set_item_as_radio_checkable(i, true);
		}
	}

	if (!initialized) {
		if (queued_current != current) {
			current = queued_current;
		}
		initialized = true;
	}

	_refresh_size_cache();
	notify_property_list_changed();
}

bool OptionButton::has_selectable_items() const {
	for (int i = 0; i < get_item_count(); i++) {
		if (!is_item_disabled(i) && !is_item_separator(i)) {
			return true;
		}
	}
	return false;
}
int OptionButton::get_selectable_item(bool in_from_last) const {
	if (!in_from_last) {
		for (int i = 0; i < get_item_count(); i++) {
			if (!is_item_disabled(i) && !is_item_separator(i)) {
				return i;
			}
		}
	} else {
		for (int i = get_item_count() - 1; i >= 0; i--) {
			if (!is_item_disabled(i) && !is_item_separator(i)) {
				return i;
			}
		}
	}
	return -1;
}

int OptionButton::get_item_count() const {
	return popup->get_item_count();
}

void OptionButton::set_fit_to_longest_item(bool in_fit) {
	if (in_fit == fit_to_longest_item) {
		return;
	}
	fit_to_longest_item = in_fit;

	_refresh_size_cache();
}

bool OptionButton::is_fit_to_longest_item() const {
	return fit_to_longest_item;
}

void OptionButton::set_allow_reselect(bool in_allow) {
	allow_reselect = in_allow;
}

bool OptionButton::get_allow_reselect() const {
	return allow_reselect;
}

void OptionButton::set_search_bar_enabled(bool in_enabled) {
	popup->set_search_bar_enabled(in_enabled);
}

bool OptionButton::is_search_bar_enabled() const {
	return popup->is_search_bar_enabled();
}

void OptionButton::set_search_bar_min_item_count(int in_count) {
	popup->set_search_bar_min_item_count(in_count);
}

int OptionButton::get_search_bar_min_item_count() const {
	return popup->get_search_bar_min_item_count();
}

void OptionButton::set_search_bar_fuzzy_search_enabled(bool in_enabled) {
	popup->set_search_bar_fuzzy_search_enabled(in_enabled);
}

bool OptionButton::is_search_bar_fuzzy_search_enabled() const {
	return popup->is_search_bar_fuzzy_search_enabled();
}

void OptionButton::set_search_bar_fuzzy_search_max_misses(int in_max_misses) {
	popup->set_search_bar_fuzzy_search_max_misses(in_max_misses);
}

int OptionButton::get_search_bar_fuzzy_search_max_misses() const {
	return popup->get_search_bar_fuzzy_search_max_misses();
}

void OptionButton::add_separator(const String &in_text) {
	popup->add_separator(in_text);
}

void OptionButton::clear() {
	popup->clear();
	set_text("");
	set_button_icon(Ref<Texture2D>());
	current = NONE_SELECTED;
	_refresh_size_cache();
}

void OptionButton::_select(int in_which, bool in_emit) {
	if (in_which == current && !allow_reselect) {
		return;
	}

	if (in_which == NONE_SELECTED) {
		for (int i = 0; i < popup->get_item_count(); i++) {
			popup->set_item_checked(i, false);
		}

		current = NONE_SELECTED;
		set_text("");
		set_button_icon(Ref<Texture2D>());
	} else {
		RETURN_IF_BAD_INDEX(in_which, popup->get_item_count());

		for (int i = 0; i < popup->get_item_count(); i++) {
			popup->set_item_checked(i, i == in_which);
		}

		current = in_which;
		set_text(popup->get_item_text(current));
		set_button_icon(popup->get_item_icon(current));
	}

	if (is_inside_stage() && in_emit) {
		emit_signal(SCENE_NAME(item_selected), current);
	}
}

void OptionButton::_select_int(int in_which) {
	if (in_which < NONE_SELECTED) {
		return;
	}
	if (in_which >= popup->get_item_count()) {
		if (!initialized) {
			queued_current = in_which;
		}
		return;
	}
	_select(in_which, false);
}

void OptionButton::_refresh_size_cache() {
	cache_refresh_pending = false;

	if (fit_to_longest_item) {
		_cached_size = theme_cache.normal->get_minimum_size();
		for (int i = 0; i < get_item_count(); i++) {
			_cached_size = _cached_size.max(get_minimum_size_for_text_and_icon(popup->get_item_xl_text(i), get_item_icon(i)));
		}
	}
	update_minimum_size();
}

void OptionButton::_queue_update_size_cache() {
	if (cache_refresh_pending) {
		return;
	}
	cache_refresh_pending = true;

	member_callable(this, &OptionButton::_refresh_size_cache).call_deferred();
}

String OptionButton::_get_translated_text(const String &in_text) const {
	if (0 <= current && current < popup->get_item_count()) {
		AutoTranslateMode mode = popup->get_item_auto_translate_mode(current);
		switch (mode) {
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
		RETURN_VALUE_AFTER_ERROR_MSG(atr(in_text), "Unexpected auto translate mode: " + itos(mode));
	}
	return atr(in_text);
}

void OptionButton::select(int in_idx_arg) {
	_select(in_idx_arg, false);
}

int OptionButton::get_selected() const {
	return current;
}

int OptionButton::get_selected_id() const {
	return get_item_id(current);
}

Variant OptionButton::get_selected_metadata() const {
	int idx = get_selected();
	if (idx < 0) {
		return Variant();
	}
	return get_item_metadata(current);
}

void OptionButton::remove_item(int in_idx_arg) {
	popup->remove_item(in_idx_arg);
	if (current == in_idx_arg) {
		_select(NONE_SELECTED);
	}
	_queue_update_size_cache();
}

PopupMenu *OptionButton::get_popup() const {
	return popup;
}

void OptionButton::show_popup() {
	if (!get_viewport()) {
		return;
	}

	// If not triggered by the mouse, start the popup with the checked item (or the first enabled one) focused.
	if (current != NONE_SELECTED && !popup->is_item_disabled(current)) {
		if (!_was_pressed_by_mouse()) {
			popup->set_focused_item(current);
		} else {
			popup->scroll_to_item(current);
		}
	} else {
		for (int i = 0; i < popup->get_item_count(); i++) {
			if (!popup->is_item_disabled(i)) {
				if (!_was_pressed_by_mouse()) {
					popup->set_focused_item(i);
				} else {
					popup->scroll_to_item(i);
				}

				break;
			}
		}
	}

	Rect2 rect = get_screen_rect();
	rect.position.y += rect.size.height;
	if (get_viewport()->is_embedding_subwindows() && popup->get_force_native()) {
		Transform2D xform = get_viewport()->get_popup_base_transform_native();
		rect = xform.xform(rect);
	}
	rect.size.height = 0;
	popup->set_min_size(Size2(0, 0));
	popup->popup(rect);
}

void OptionButton::_validate_property(PropertyInfo &in_property) const {
	if (in_property.name == "text" || in_property.name == "icon") {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

void OptionButton::register_members() {
	ClassRegistry::bind_method(D_METHOD("add_item", "label", "id"), &OptionButton::add_item, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("add_icon_item", "texture", "label", "id"), &OptionButton::add_icon_item, DEFVAL(-1));
	ClassRegistry::bind_method(D_METHOD("set_item_text", "idx", "text"), &OptionButton::set_item_text);
	ClassRegistry::bind_method(D_METHOD("set_item_icon", "idx", "texture"), &OptionButton::set_item_icon);
	ClassRegistry::bind_method(D_METHOD("set_item_disabled", "idx", "disabled"), &OptionButton::set_item_disabled);
	ClassRegistry::bind_method(D_METHOD("set_item_id", "idx", "id"), &OptionButton::set_item_id);
	ClassRegistry::bind_method(D_METHOD("set_item_metadata", "idx", "metadata"), &OptionButton::set_item_metadata);
	ClassRegistry::bind_method(D_METHOD("set_item_tooltip", "idx", "tooltip"), &OptionButton::set_item_tooltip);
	ClassRegistry::bind_method(D_METHOD("set_item_auto_translate_mode", "idx", "mode"), &OptionButton::set_item_auto_translate_mode);
	ClassRegistry::bind_method(D_METHOD("set_search_bar_enabled", "enabled"), &OptionButton::set_search_bar_enabled);
	ClassRegistry::bind_method(D_METHOD("set_search_bar_min_item_count", "count"), &OptionButton::set_search_bar_min_item_count);
	ClassRegistry::bind_method(D_METHOD("get_search_bar_min_item_count"), &OptionButton::get_search_bar_min_item_count);
	ClassRegistry::bind_method(D_METHOD("set_search_bar_fuzzy_search_enabled", "enabled"), &OptionButton::set_search_bar_fuzzy_search_enabled);
	ClassRegistry::bind_method(D_METHOD("is_search_bar_fuzzy_search_enabled"), &OptionButton::is_search_bar_fuzzy_search_enabled);
	ClassRegistry::bind_method(D_METHOD("set_search_bar_fuzzy_search_max_misses", "max_misses"), &OptionButton::set_search_bar_fuzzy_search_max_misses);
	ClassRegistry::bind_method(D_METHOD("get_search_bar_fuzzy_search_max_misses"), &OptionButton::get_search_bar_fuzzy_search_max_misses);
	ClassRegistry::bind_method(D_METHOD("get_item_text", "idx"), &OptionButton::get_item_text);
	ClassRegistry::bind_method(D_METHOD("get_item_icon", "idx"), &OptionButton::get_item_icon);
	ClassRegistry::bind_method(D_METHOD("get_item_id", "idx"), &OptionButton::get_item_id);
	ClassRegistry::bind_method(D_METHOD("get_item_index", "id"), &OptionButton::get_item_index);
	ClassRegistry::bind_method(D_METHOD("get_item_metadata", "idx"), &OptionButton::get_item_metadata);
	ClassRegistry::bind_method(D_METHOD("get_item_tooltip", "idx"), &OptionButton::get_item_tooltip);
	ClassRegistry::bind_method(D_METHOD("get_item_auto_translate_mode", "idx"), &OptionButton::get_item_auto_translate_mode);
	ClassRegistry::bind_method(D_METHOD("is_item_disabled", "idx"), &OptionButton::is_item_disabled);
	ClassRegistry::bind_method(D_METHOD("is_item_separator", "idx"), &OptionButton::is_item_separator);
	ClassRegistry::bind_method(D_METHOD("is_search_bar_enabled"), &OptionButton::is_search_bar_enabled);
	ClassRegistry::bind_method(D_METHOD("add_separator", "text"), &OptionButton::add_separator, DEFVAL(String()));
	ClassRegistry::bind_method(D_METHOD("clear"), &OptionButton::clear);
	ClassRegistry::bind_method(D_METHOD("select", "idx"), &OptionButton::select);
	ClassRegistry::bind_method(D_METHOD("get_selected"), &OptionButton::get_selected);
	ClassRegistry::bind_method(D_METHOD("get_selected_id"), &OptionButton::get_selected_id);
	ClassRegistry::bind_method(D_METHOD("get_selected_metadata"), &OptionButton::get_selected_metadata);
	ClassRegistry::bind_method(D_METHOD("remove_item", "idx"), &OptionButton::remove_item);
	ClassRegistry::bind_method(D_METHOD("_select_int", "idx"), &OptionButton::_select_int);

	ClassRegistry::bind_method(D_METHOD("get_popup"), &OptionButton::get_popup);
	ClassRegistry::bind_method(D_METHOD("show_popup"), &OptionButton::show_popup);

	ClassRegistry::bind_method(D_METHOD("set_item_count", "count"), &OptionButton::set_item_count);
	ClassRegistry::bind_method(D_METHOD("get_item_count"), &OptionButton::get_item_count);
	ClassRegistry::bind_method(D_METHOD("has_selectable_items"), &OptionButton::has_selectable_items);
	ClassRegistry::bind_method(D_METHOD("get_selectable_item", "from_last"), &OptionButton::get_selectable_item, DEFVAL(false));
	ClassRegistry::bind_method(D_METHOD("set_fit_to_longest_item", "fit"), &OptionButton::set_fit_to_longest_item);
	ClassRegistry::bind_method(D_METHOD("is_fit_to_longest_item"), &OptionButton::is_fit_to_longest_item);
	ClassRegistry::bind_method(D_METHOD("set_allow_reselect", "allow"), &OptionButton::set_allow_reselect);
	ClassRegistry::bind_method(D_METHOD("get_allow_reselect"), &OptionButton::get_allow_reselect);
	ClassRegistry::bind_method(D_METHOD("set_disable_shortcuts", "disabled"), &OptionButton::set_disable_shortcuts);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "selected"), "_select_int", "get_selected");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "fit_to_longest_item"), "set_fit_to_longest_item", "is_fit_to_longest_item");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "allow_reselect"), "set_allow_reselect", "get_allow_reselect");

	ADD_GROUP("Search Bar", "search_bar_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "search_bar_enabled", PROPERTY_HINT_GROUP_ENABLE), "set_search_bar_enabled", "is_search_bar_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "search_bar_min_item_count", PROPERTY_HINT_RANGE, "0,20,1,or_greater"), "set_search_bar_min_item_count", "get_search_bar_min_item_count");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "search_bar_fuzzy_search_enabled"), "set_search_bar_fuzzy_search_enabled", "is_search_bar_fuzzy_search_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "search_bar_fuzzy_search_max_misses", PROPERTY_HINT_RANGE, "0,2,1,or_greater"), "set_search_bar_fuzzy_search_max_misses", "get_search_bar_fuzzy_search_max_misses");

	ADD_ARRAY_COUNT("Items", "item_count", "set_item_count", "get_item_count", "popup/item_");

	ADD_SIGNAL(MethodInfo("item_selected", PropertyInfo(Variant::INT, "index")));
	ADD_SIGNAL(MethodInfo("item_focused", PropertyInfo(Variant::INT, "index")));

	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, OptionButton, normal);

	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, OptionButton, font_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, OptionButton, font_focus_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, OptionButton, font_pressed_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, OptionButton, font_hover_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, OptionButton, font_hover_pressed_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, OptionButton, font_disabled_color);

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, OptionButton, h_separation);

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, OptionButton, arrow_icon, "arrow");
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, OptionButton, arrow_margin);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, OptionButton, modulate_arrow);

	PopupMenu::Item defaults(true);

	base_property_helper.set_prefix("popup/item_");
	base_property_helper.set_array_length_getter(&OptionButton::get_item_count);
	base_property_helper.register_property(PropertyInfo(Variant::STRING, "text"), defaults.text, &OptionButton::_dummy_setter, &OptionButton::get_item_text);
	base_property_helper.register_property(PropertyInfo(Variant::OBJECT, "icon", PROPERTY_HINT_RESOURCE_TYPE, Texture2D::get_static_class_name()), defaults.icon, &OptionButton::_dummy_setter, &OptionButton::get_item_icon);
	base_property_helper.register_property(PropertyInfo(Variant::INT, "id", PROPERTY_HINT_RANGE, "0,10,1,or_greater", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_STORE_IF_NULL), defaults.id, &OptionButton::_dummy_setter, &OptionButton::get_item_id);
	base_property_helper.register_property(PropertyInfo(Variant::BOOL, "disabled"), defaults.disabled, &OptionButton::_dummy_setter, &OptionButton::is_item_disabled);
	base_property_helper.register_property(PropertyInfo(Variant::BOOL, "separator"), defaults.separator, &OptionButton::_dummy_setter, &OptionButton::is_item_separator);
	PropertyListHelper::register_base_helper(get_static_class_name(), &base_property_helper);

	ADD_CLASS_DEPENDENCY("PopupMenu");
}

void OptionButton::set_disable_shortcuts(bool in_disabled) {
	disable_shortcuts = in_disabled;
}

#ifdef TOOLS_ENABLED
PackedStringArray OptionButton::get_configuration_warnings() const {
	PackedStringArray warnings = Button::get_configuration_warnings();
	warnings.append_array(popup->get_configuration_warnings());
	return warnings;
}
#endif

OptionButton::OptionButton(const String &in_text) :
		Button(in_text) {
	set_toggle_mode(true);
	set_shortcut_input_enabled(true);
	set_text_alignment(HORIZONTAL_ALIGNMENT_LEFT);
	set_action_mode(ACTION_MODE_BUTTON_PRESS);

	popup = heap_new(PopupMenu);
	popup->set_shrink_width(false);
	popup->hide();
	add_child(popup, false, INTERNAL_MODE_FRONT);
	popup->connect("index_pressed", member_callable(this, &OptionButton::_selected));
	popup->connect("id_focused", member_callable(this, &OptionButton::_focused));
	popup->connect("popup_hide", member_callable((BaseButton *)this, &BaseButton::set_pressed).bind(false));

	property_helper.setup_for_instance(base_property_helper, this);
}

OptionButton::~OptionButton() {
}
