/**************************************************************************/
/*  editor_properties_number.cpp                                          */

#include "core/object/callable_mp.h"
#include "core/string/translation_system.h"
#include "editor/editor_string_names.h"
#include "editor/inspector/editor_properties.h"
#include "editor/inspector/editor_property_rules.h"
#include "editor/widgets/editor_spin_slider.h"
#include "scene/resources/font.h"
#include "scene/ui/popup_menu.h"

namespace {

// Limits and suffix that integer and float sliders take from the same hint.
void number_apply_bounds(EditorSpinSlider *in_spin, const EditorPropertyRangeHint &in_hint) {
	in_spin->set_min(in_hint.min);
	in_spin->set_max(in_hint.max);
	in_spin->set_allow_greater(in_hint.or_greater);
	in_spin->set_allow_lesser(in_hint.or_less);
	in_spin->set_suffix(in_hint.suffix);
}

EditorSpinSlider *number_new_spin() {
	EditorSpinSlider *spin = heap_new(EditorSpinSlider);
	spin->set_flat(true);
	return spin;
}

} //namespace

// Integer

EditorPropertyInteger::EditorPropertyInteger() {
	spin = number_new_spin();
	spin->set_editing_integer(true);
	spin->connect(SCENE_NAME(value_changed), member_callable(this, &EditorPropertyInteger::_value_changed));
	add_child(spin);
	add_focusable(spin);
}

void EditorPropertyInteger::_set_read_only(bool in_read_only) {
	spin->set_read_only(in_read_only);
}

void EditorPropertyInteger::_value_changed(int64_t val) {
	emit_changed(get_edited_property(), val);
}

void EditorPropertyInteger::set_deferred_drag_mode_enabled(bool in_enabled) {
	EditorProperty::set_deferred_drag_mode_enabled(in_enabled);
	spin->set_deferred_drag_mode_enabled(in_enabled);
}

void EditorPropertyInteger::update_property() {
	const int64_t current = get_edited_property_display_value();
	spin->set_value_no_signal(current);
#ifdef DEBUG_ENABLED
	// The slider stores a double, so integers beyond 2^53 lose their low digits on the way in.
	if (current != (int64_t)(double)(current)) {
		PRINT_WARNING("Cannot reliably represent '" + itos(current) + "' in the inspector, value is too large.");
	}
#endif
}

void EditorPropertyInteger::setup(const EditorPropertyRangeHint &in_range_hint) {
	number_apply_bounds(spin, in_range_hint);
	spin->set_step(Math::round(in_range_hint.step));

	if (in_range_hint.hide_control) {
		spin->set_control_state(EditorSpinSlider::CONTROL_STATE_HIDE);
	} else if (in_range_hint.prefer_slider) {
		spin->set_control_state(EditorSpinSlider::CONTROL_STATE_PREFER_SLIDER);
	} else {
		spin->set_control_state(EditorSpinSlider::CONTROL_STATE_DEFAULT);
	}
}

// Float

EditorPropertyFloat::EditorPropertyFloat() {
	spin = number_new_spin();
	spin->connect(SCENE_NAME(value_changed), member_callable(this, &EditorPropertyFloat::_value_changed));
	add_child(spin);
	add_focusable(spin);
}

void EditorPropertyFloat::_set_read_only(bool in_read_only) {
	spin->set_read_only(in_read_only);
}

void EditorPropertyFloat::_value_changed(double val) {
	emit_changed(get_edited_property(), radians_as_degrees ? Math::deg_to_rad(val) : val);
}

void EditorPropertyFloat::set_deferred_drag_mode_enabled(bool in_enabled) {
	EditorProperty::set_deferred_drag_mode_enabled(in_enabled);
	spin->set_deferred_drag_mode_enabled(in_enabled);
}

void EditorPropertyFloat::update_property() {
	const double stored = get_edited_property_value();
	spin->set_value_no_signal(radians_as_degrees ? Math::rad_to_deg(stored) : stored);
}

void EditorPropertyFloat::setup(const EditorPropertyRangeHint &in_range_hint) {
	radians_as_degrees = in_range_hint.radians_as_degrees;
	number_apply_bounds(spin, in_range_hint);
	spin->set_step(in_range_hint.step);
	spin->set_exp_ratio(in_range_hint.exp_range);
	if (in_range_hint.hide_control) {
		spin->set_control_state(EditorSpinSlider::CONTROL_STATE_HIDE);
	}
}

// Easing

EditorPropertyEasing::EditorPropertyEasing() {
	easing_draw = heap_new(Control);
	easing_draw->set_default_cursor_shape(Control::CURSOR_MOVE);
	easing_draw->connect(SCENE_NAME(draw), member_callable(this, &EditorPropertyEasing::_draw_easing));
	easing_draw->connect(SCENE_NAME(gui_input), member_callable(this, &EditorPropertyEasing::_drag_easing));
	add_child(easing_draw);

	preset = heap_new(PopupMenu);
	preset->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	preset->connect(SCENE_NAME(id_pressed), member_callable(this, &EditorPropertyEasing::_set_preset));
	add_child(preset);

	// The slider only appears on a double click, to type an exact exponent.
	spin = number_new_spin();
	spin->set_min(-100);
	spin->set_max(100);
	spin->set_step(0);
	spin->set_control_state(EditorSpinSlider::CONTROL_STATE_HIDE);
	spin->set_allow_lesser(true);
	spin->set_allow_greater(true);
	spin->connect(SCENE_NAME(value_changed), member_callable(this, &EditorPropertyEasing::_spin_value_changed));
	spin->get_line_edit()->connect(SCENE_NAME(focus_exited), member_callable(this, &EditorPropertyEasing::_spin_focus_exited));
	spin->hide();
	add_child(spin);
}

void EditorPropertyEasing::_set_read_only(bool in_read_only) {
	spin->set_read_only(in_read_only);
}

void EditorPropertyEasing::_on_easing_button(const Ref<InputEventMouseButton> &in_event) {
	const MouseButton button = in_event->get_button_index();
	if (button == MouseButton::LEFT && in_event->is_double_click()) {
		_setup_spin();
	}

	if (button == MouseButton::RIGHT && in_event->is_pressed()) {
		preset->set_position(easing_draw->get_screen_position() + in_event->get_position());
		preset->reset_size();
		preset->popup();
		// The menu steals the release event, so the curve must not look as if it were still grabbed.
		dragging = false;
		easing_draw->queue_redraw();
	}

	if (button == MouseButton::LEFT) {
		dragging = in_event->is_pressed();
		easing_draw->queue_redraw();
	}
}

void EditorPropertyEasing::_on_easing_drag(float in_delta_x) {
	if (in_delta_x == 0) {
		return;
	}
	const float current = get_edited_property_value();
	emit_changed(get_edited_property(), EditorPropertyRules::drag_easing_exponent(current, in_delta_x, flip));
}

void EditorPropertyEasing::_drag_easing(const Ref<InputEvent> &in_ev) {
	if (is_read_only()) {
		return;
	}

	const Ref<InputEventMouseButton> button = in_ev;
	if (button.is_valid()) {
		_on_easing_button(button);
	}

	const Ref<InputEventMouseMotion> motion = in_ev;
	if (dragging && motion.is_valid() && motion->get_button_mask().has_flag(MouseButtonMask::LEFT)) {
		_on_easing_drag(motion->get_relative().x);
	}
}

void EditorPropertyEasing::_draw_easing() {
	const float exponent = get_edited_property_value();
	const Ref<Font> font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	const int font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	const Color text_color = get_theme_color(is_read_only() ? CACHED_NAME("font_uneditable_color") : SCENE_NAME(font_color), CACHED_NAME("LineEdit"));
	const Color line_color = dragging ? get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor)) : text_color * Color(1, 1, 1, 0.9);

	const int segments = 48;
	easing_draw->draw_polyline(EditorPropertyRules::sample_easing_curve(exponent, flip, easing_draw->get_size(), segments), line_color, 1.0, true);

	const int decimals = EditorPropertyRules::get_easing_decimals(exponent);
	const String formatted = TranslationSystem::get_singleton()->format_number(rtos(exponent).pad_decimals(decimals), _get_locale());
	font->draw_string(easing_draw->get_canvas_item(), Point2(10, 10 + font->get_ascent(font_size)), formatted, HORIZONTAL_ALIGNMENT_LEFT, -1, font_size, text_color);
}

void EditorPropertyEasing::update_property() {
	const float current = get_edited_property_value();
	spin->set_value_no_signal(current);
	easing_draw->queue_redraw();
}

void EditorPropertyEasing::_set_preset(int in_preset) {
	static const float exponents[EASING_MAX] = { 0.0, 1.0, 2.0, 0.5, -2.0, -0.5 };
	emit_changed(get_edited_property(), exponents[in_preset]);
}

void EditorPropertyEasing::_setup_spin() {
	spin->setup_and_show();
	spin->get_line_edit()->set_text(TranslationSystem::get_singleton()->format_number(rtos(get_edited_property_value()), _get_locale()));
	spin->show();
}

void EditorPropertyEasing::_spin_value_changed(double in_value) {
	// Past a million the curve runs off to infinity, which has crashed the drawing code.
	double typed = CLAMP(in_value, -1'000'000, 1'000'000);
	if (positive_only) {
		typed = MAX(0.0, typed);
	}
	emit_changed(get_edited_property(), typed);
	_spin_focus_exited();
}

void EditorPropertyEasing::_spin_focus_exited() {
	spin->hide();
	dragging = false;
	easing_draw->queue_redraw();
}

void EditorPropertyEasing::setup(bool in_positive_only, bool in_flip) {
	flip = in_flip;
	positive_only = in_positive_only;

	// The texts need a translation context, so they are filled in on NOTIFICATION_TRANSLATION_CHANGED.
	const int always_present[] = { EASING_LINEAR, EASING_IN, EASING_OUT, EASING_ZERO };
	for (const int id : always_present) {
		preset->add_item("", id);
	}
	if (!positive_only) {
		preset->add_item("", EASING_IN_OUT);
		preset->add_item("", EASING_OUT_IN);
	}
}

void EditorPropertyEasing::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		const auto set_icon = [this](int in_id, const char *in_icon) {
			preset->set_item_icon(preset->get_item_index(in_id), get_editor_theme_icon(StringName(in_icon)));
		};
		set_icon(EASING_LINEAR, "CurveLinear");
		set_icon(EASING_IN, "CurveIn");
		set_icon(EASING_OUT, "CurveOut");
		set_icon(EASING_ZERO, "CurveConstant");
		if (!positive_only) {
			set_icon(EASING_IN_OUT, "CurveInOut");
			set_icon(EASING_OUT_IN, "CurveOutIn");
		}

		const Ref<Font> font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
		const int font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
		easing_draw->set_custom_minimum_size(Size2(0, font->get_height(font_size) * 2));
	} else if (in_what == NOTIFICATION_TRANSLATION_CHANGED) {
		const auto set_text = [this](int in_id, const String &in_text) {
			preset->set_item_text(preset->get_item_index(in_id), in_text);
		};
		set_text(EASING_LINEAR, TTR("Linear", "Ease Type"));
		set_text(EASING_IN, TTR("Ease In", "Ease Type"));
		set_text(EASING_OUT, TTR("Ease Out", "Ease Type"));
		set_text(EASING_ZERO, TTR("Zero", "Ease Type"));
		if (!positive_only) {
			set_text(EASING_IN_OUT, TTR("Ease In-Out", "Ease Type"));
			set_text(EASING_OUT_IN, TTR("Ease Out-In", "Ease Type"));
		}
	}
}
