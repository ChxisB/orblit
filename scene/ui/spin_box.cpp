/**************************************************************************/
/*  spin_box.cpp                                                          */

#include "spin_box.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/theme/theme_db.h"
#include "systems/display/accessibility_system.h"

namespace spin_box_support {

// Screen readers step a value of zero step size by one.
double accessibility_step(const SpinBox *in_spin_box) {
	return in_spin_box->get_step() > 0 ? in_spin_box->get_step() : 1;
}

// True when sprintf accepts the format. A rejected format puts sprintf's own message in out_problem.
bool is_valid_format(const String &in_format, String &out_problem) {
	bool error = false;
	const Variant sample = 0.0;
	const String text = in_format.sprintf(Span(&sample, 1), &error);
	if (error) {
		out_problem = text;
	}
	return !error;
}

} // namespace spin_box_support

void SpinBoxLineEdit::_nudge_owner_value(double in_direction) {
	SpinBox *owner = Object::cast_to<SpinBox>(get_parent());
	if (owner) {
		owner->set_value(owner->get_value() + in_direction * spin_box_support::accessibility_step(owner));
	}
}

// The callable signature for accessibility actions carries a payload that these two actions do not use.
void SpinBoxLineEdit::_accessibility_action_inc(const Variant &) {
	_nudge_owner_value(1);
}

void SpinBoxLineEdit::_accessibility_action_dec(const Variant &) {
	_nudge_owner_value(-1);
}

String SpinBoxLineEdit::_get_accessibility_name() const {
	SpinBox *owner = Object::cast_to<SpinBox>(get_parent());
	return owner ? owner->_get_accessibility_name() : Control::_get_accessibility_name();
}

void SpinBoxLineEdit::_notification(int in_what) {
	ERR_MAIN_THREAD_GUARD;
	if (in_what != NOTIFICATION_ACCESSIBILITY_UPDATE) {
		return;
	}
	const RID element = get_accessibility_element();
	RETURN_IF(element.is_null());

	SpinBox *owner = Object::cast_to<SpinBox>(get_parent());
	if (!owner) {
		return;
	}
	AccessibilitySystem *access = AccessibilitySystem::get_singleton();
	access->update_set_role(element, AccessibilitySystemEnums::AccessibilityRole::ROLE_SPIN_BUTTON);
	access->update_set_description(element, owner->get_accessibility_description());
	access->update_set_live(element, owner->get_accessibility_live());
	access->update_set_num_value(element, owner->get_value());
	access->update_set_num_range(element, owner->get_min(), owner->get_max());
	access->update_set_num_step(element, spin_box_support::accessibility_step(owner));
	access->update_add_action(element, AccessibilitySystemEnums::AccessibilityAction::ACTION_DECREMENT, member_callable(this, &SpinBoxLineEdit::_accessibility_action_dec));
	access->update_add_action(element, AccessibilitySystemEnums::AccessibilityAction::ACTION_INCREMENT, member_callable(this, &SpinBoxLineEdit::_accessibility_action_inc));
}

Size2 SpinBox::get_minimum_size() const {
	Size2 minimum = line_edit->get_bound_minimum_size();
	minimum.width += arrow_layout.block_width;
	return minimum;
}

void SpinBox::set_horizontal_alignment(HorizontalAlignment in_alignment) {
	line_edit->set_horizontal_alignment(in_alignment);
}

HorizontalAlignment SpinBox::get_horizontal_alignment() const {
	return line_edit->get_horizontal_alignment();
}

void SpinBox::set_editable(bool in_enabled) {
	line_edit->set_editable(in_enabled);
	queue_redraw();
}

bool SpinBox::is_editable() const {
	return line_edit->is_editable();
}

void SpinBox::set_select_all_on_focus(bool in_enabled) {
	line_edit->set_select_all_on_focus(in_enabled);
}

bool SpinBox::is_select_all_on_focus() const {
	return line_edit->is_select_all_on_focus();
}

void SpinBox::set_format(const String &in_format_arg) {
	set_format_with_plural(in_format_arg, plural_format);
}

void SpinBox::set_plural_format(const String &in_format_arg) {
	set_format_with_plural(format, in_format_arg);
}

void SpinBox::set_format_with_plural(const String &in_format_arg, const String &in_plural) {
	if (format == in_format_arg && plural_format == in_plural) {
		return;
	}
	format = in_format_arg;
	plural_format = in_plural;
	format_uses_string = format.contains("%s");

	_refresh_text();
	update_configuration_warnings();
}

void SpinBox::set_format_auto_translate_mode(AutoTranslateMode in_mode) {
	if (format_auto_translate_mode == in_mode) {
		return;
	}
	format_auto_translate_mode = in_mode;
	_refresh_text();
	notify_property_list_changed();
}

void SpinBox::set_update_on_text_changed(bool in_enabled) {
	if (update_on_text_changed == in_enabled) {
		return;
	}
	update_on_text_changed = in_enabled;

	if (in_enabled) {
		line_edit->connect(SCENE_NAME(text_changed), member_callable(this, &SpinBox::_text_changed), CONNECT_DEFERRED);
	} else {
		line_edit->disconnect(SCENE_NAME(text_changed), member_callable(this, &SpinBox::_text_changed));
	}
}

void SpinBox::_value_changed(double in_value) {
	_update_button_limits();
	Range::_value_changed(in_value);
}

// An arrow is disabled once the value sits on a limit the range does not allow passing.
void SpinBox::_update_button_limits() {
	const double value = get_value();
	const bool up_blocked = value == get_max() && !is_greater_allowed();
	const bool down_blocked = value == get_min() && !is_lesser_allowed();

	if (up_state.disabled != up_blocked || down_state.disabled != down_blocked) {
		up_state.disabled = up_blocked;
		down_state.disabled = down_blocked;
		queue_redraw();
	}
}

PackedStringArray SpinBox::get_configuration_warnings() const {
	PackedStringArray warnings = Range::get_configuration_warnings();
	String problem;

	if (!format.is_empty() && !spin_box_support::is_valid_format(format, problem)) {
		warnings.push_back(vformat(RTR("The format property is not valid: %s."), problem));
	}
	if (plural_format.is_empty()) {
		return warnings;
	}
	if (!spin_box_support::is_valid_format(plural_format, problem)) {
		warnings.push_back(vformat(RTR("The plural_format property is not valid: %s."), problem));
	}
	if (format.is_empty()) {
		warnings.push_back(RTR("The format property is empty, while plural_format was specified. It will have no effect."));
	} else if (_is_plural_format_mismatched()) {
		warnings.push_back(RTR("The format and plural_format properties must either both contain %s or both leave it out."));
	}
	return warnings;
}

void SpinBox::_validate_property(PropertyInfo &in_property) const {
	if (in_property.name == "exp_edit") {
		in_property.usage = PROPERTY_USAGE_NONE;
	} else if (format_auto_translate_mode == AUTO_TRANSLATE_MODE_DISABLED && in_property.name == "plural_format") {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

void SpinBox::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_DRAW: {
			_refresh_text_if_number_changed();
			_update_layout();
			_draw_buttons();
		} break;

		case NOTIFICATION_MOUSE_EXIT: {
			_set_hover(NO_ARROW);
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			_update_layout();
			_refresh_text();
			_update_button_limits();
		} break;

		case NOTIFICATION_START: {
			connect(CoreStringName(changed), member_callable(this, &SpinBox::_update_button_limits));
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			drag.allowed = false;
			_end_drag();
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			_end_drag();
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED: {
			if (format_auto_translate_mode != AUTO_TRANSLATE_MODE_DISABLED) {
				_refresh_text();
			}
			queue_redraw();
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			member_callable((Control *)this, &Control::update_minimum_size).call_deferred();
			member_callable((Control *)get_line_edit(), &Control::update_minimum_size).call_deferred();
		} break;

		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED: {
			queue_redraw();
		} break;
	}
}

void SpinBox::register_members() {
	// The order of these calls is the order of the methods in the API dump.
	ClassRegistry::bind_method(D_METHOD("set_horizontal_alignment", "alignment"), &SpinBox::set_horizontal_alignment);
	ClassRegistry::bind_method(D_METHOD("get_horizontal_alignment"), &SpinBox::get_horizontal_alignment);
	ClassRegistry::bind_method(D_METHOD("set_format", "format"), &SpinBox::set_format);
	ClassRegistry::bind_method(D_METHOD("get_format"), &SpinBox::get_format);
	ClassRegistry::bind_method(D_METHOD("set_plural_format", "format"), &SpinBox::set_plural_format);
	ClassRegistry::bind_method(D_METHOD("get_plural_format"), &SpinBox::get_plural_format);
	ClassRegistry::bind_method(D_METHOD("set_format_auto_translate_mode", "mode"), &SpinBox::set_format_auto_translate_mode);
	ClassRegistry::bind_method(D_METHOD("get_format_auto_translate_mode"), &SpinBox::get_format_auto_translate_mode);
	ClassRegistry::bind_method(D_METHOD("set_editable", "enabled"), &SpinBox::set_editable);
	ClassRegistry::bind_method(D_METHOD("set_custom_arrow_step", "arrow_step"), &SpinBox::set_custom_arrow_step);
	ClassRegistry::bind_method(D_METHOD("get_custom_arrow_step"), &SpinBox::get_custom_arrow_step);
	ClassRegistry::bind_method(D_METHOD("set_custom_arrow_round", "round"), &SpinBox::set_custom_arrow_round);
	ClassRegistry::bind_method(D_METHOD("is_custom_arrow_rounding"), &SpinBox::is_custom_arrow_rounding);
	ClassRegistry::bind_method(D_METHOD("is_editable"), &SpinBox::is_editable);
	ClassRegistry::bind_method(D_METHOD("set_update_on_text_changed", "enabled"), &SpinBox::set_update_on_text_changed);
	ClassRegistry::bind_method(D_METHOD("get_update_on_text_changed"), &SpinBox::get_update_on_text_changed);
	ClassRegistry::bind_method(D_METHOD("set_select_all_on_focus", "enabled"), &SpinBox::set_select_all_on_focus);
	ClassRegistry::bind_method(D_METHOD("is_select_all_on_focus"), &SpinBox::is_select_all_on_focus);
	ClassRegistry::bind_method(D_METHOD("apply"), &SpinBox::apply);
	ClassRegistry::bind_method(D_METHOD("get_line_edit"), &SpinBox::get_line_edit);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "alignment", PROPERTY_HINT_ENUM, "Left,Center,Right,Fill"), "set_horizontal_alignment", "get_horizontal_alignment");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "editable"), "set_editable", "is_editable");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "update_on_text_changed"), "set_update_on_text_changed", "get_update_on_text_changed");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "custom_arrow_step", PROPERTY_HINT_RANGE, "0,10000,0.0001,or_greater"), "set_custom_arrow_step", "get_custom_arrow_step");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "custom_arrow_round"), "set_custom_arrow_round", "is_custom_arrow_rounding");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "select_all_on_focus"), "set_select_all_on_focus", "is_select_all_on_focus");

	ADD_GROUP("Format", "");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "format", PROPERTY_HINT_PLACEHOLDER_TEXT, "%s"), "set_format", "get_format");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "plural_format", PROPERTY_HINT_PLACEHOLDER_TEXT, "%s"), "set_plural_format", "get_plural_format");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "format_auto_translate_mode", PROPERTY_HINT_ENUM, "Inherit,Always,Disabled"), "set_format_auto_translate_mode", "get_format_auto_translate_mode");

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, SpinBox, buttons_vertical_separation);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, SpinBox, field_and_buttons_separation);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, SpinBox, buttons_width);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, SpinBox, icon_max_width);

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, SpinBox, up_icon, "up");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, SpinBox, up_hover_icon, "up_hover");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, SpinBox, up_pressed_icon, "up_pressed");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, SpinBox, up_disabled_icon, "up_disabled");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, SpinBox, down_icon, "down");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, SpinBox, down_hover_icon, "down_hover");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, SpinBox, down_pressed_icon, "down_pressed");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, SpinBox, down_disabled_icon, "down_disabled");

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, SpinBox, up_base_stylebox, "up_background");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, SpinBox, up_hover_stylebox, "up_background_hovered");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, SpinBox, up_pressed_stylebox, "up_background_pressed");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, SpinBox, up_disabled_stylebox, "up_background_disabled");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, SpinBox, down_base_stylebox, "down_background");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, SpinBox, down_hover_stylebox, "down_background_hovered");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, SpinBox, down_pressed_stylebox, "down_background_pressed");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, SpinBox, down_disabled_stylebox, "down_background_disabled");

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_COLOR, SpinBox, up_icon_modulate, "up_icon_modulate");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_COLOR, SpinBox, up_hover_icon_modulate, "up_hover_icon_modulate");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_COLOR, SpinBox, up_pressed_icon_modulate, "up_pressed_icon_modulate");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_COLOR, SpinBox, up_disabled_icon_modulate, "up_disabled_icon_modulate");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_COLOR, SpinBox, down_icon_modulate, "down_icon_modulate");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_COLOR, SpinBox, down_hover_icon_modulate, "down_hover_icon_modulate");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_COLOR, SpinBox, down_pressed_icon_modulate, "down_pressed_icon_modulate");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_COLOR, SpinBox, down_disabled_icon_modulate, "down_disabled_icon_modulate");

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, SpinBox, field_and_buttons_separator, "field_and_buttons_separator");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, SpinBox, up_down_buttons_separator, "up_down_buttons_separator");

	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, SpinBox, focus_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, SpinBox, pressed_sound);
	BIND_THEME_ITEM(Theme::DATA_TYPE_SOUND, SpinBox, pressed_disabled_sound);
	// The drag sounds are looked up under the Slider theme type.
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_SOUND, SpinBox, drag_started_sound, "drag_started_sound", "Slider");
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_SOUND, SpinBox, drag_ended_sound, "drag_ended_sound", "Slider");

	ADD_CLASS_DEPENDENCY("LineEdit");
}

SpinBox::SpinBox() {
	line_edit = heap_new(SpinBoxLineEdit);
	line_edit->set_emoji_menu_enabled(false);
	line_edit->set_use_parent_material(true);
	add_child(line_edit, false, INTERNAL_MODE_FRONT);

	line_edit->set_theme_type_variation("SpinBoxInnerLineEdit");
	line_edit->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	line_edit->set_mouse_filter(MOUSE_FILTER_PASS);
	line_edit->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_LEFT);

	// The first two run at the next message queue flush, not inside the line edit's own signal.
	line_edit->connect(SCENE_NAME(text_submitted), member_callable(this, &SpinBox::_text_submitted), CONNECT_DEFERRED);
	line_edit->connect("editing_toggled", member_callable(this, &SpinBox::_line_edit_editing_toggled), CONNECT_DEFERRED);
	line_edit->connect(SCENE_NAME(gui_input), member_callable(this, &SpinBox::_line_edit_gui_input));

	repeat_timer = heap_new(Timer);
	repeat_timer->connect("timeout", member_callable(this, &SpinBox::_repeat_arrow));
	add_child(repeat_timer, false, INTERNAL_MODE_FRONT);
}
