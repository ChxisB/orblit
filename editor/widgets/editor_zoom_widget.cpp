/**************************************************************************/
/*  editor_zoom_widget.cpp                                                */

#include "editor_zoom_widget.h"

#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "core/os/keyboard.h"
#include "core/string/translation_system.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"

void EditorZoomWidget::_update_zoom_label() {
	const String &lang = _get_locale();

	String zoom_text;
	// The zoom level displayed is relative to the editor scale
	// (like in most image editors). Its lower bound is clamped to 1 as some people
	// lower the editor scale to increase the available real estate,
	// even if their display doesn't have a particularly low DPI.
	if (zoom >= 10) {
		zoom_text = TranslationSystem::get_singleton()->format_number(rtos(Math::round((zoom / MAX(1, EDSCALE)) * 100)), lang);
	} else {
		// 2 decimal places if the zoom is below 10%, 1 decimal place if it's below 1000%.
		zoom_text = TranslationSystem::get_singleton()->format_number(rtos(Math::snapped((zoom / MAX(1, EDSCALE)) * 100, (zoom >= 0.1) ? 0.1 : 0.01)), lang);
	}
	zoom_text += " " + TranslationSystem::get_singleton()->get_percent_sign(lang);
	zoom_reset->set_text(zoom_text);
}

void EditorZoomWidget::_button_zoom_by(int in_direction) {
	bool by_integer = Input::get_singleton()->is_key_pressed(Key::ALT);
	// Integer mode steps one scaling factor at a time.
	set_zoom_by_increments(in_direction * (by_integer ? 1 : 6), by_integer);
	emit_signal(CACHED_NAME("zoom_changed"), zoom);
}

void EditorZoomWidget::_button_zoom_minus() {
	_button_zoom_by(-1);
}

void EditorZoomWidget::_button_zoom_reset() {
	set_zoom(1.0 * MAX(1, EDSCALE));
	emit_signal(CACHED_NAME("zoom_changed"), zoom);
}

void EditorZoomWidget::_button_zoom_plus() {
	_button_zoom_by(1);
}

float EditorZoomWidget::get_zoom() {
	return zoom;
}

void EditorZoomWidget::set_zoom(float in_zoom) {
	float new_zoom = CLAMP(in_zoom, min_zoom, max_zoom);
	if (zoom != new_zoom) {
		zoom = new_zoom;
		_update_zoom_label();
	}
}

float EditorZoomWidget::get_min_zoom() {
	return min_zoom;
}

float EditorZoomWidget::get_max_zoom() {
	return max_zoom;
}

void EditorZoomWidget::setup_zoom_limits(float in_min, float in_max) {
	RETURN_IF(in_min < 0 || in_min > in_max);

	min_zoom = in_min;
	max_zoom = in_max;

	if (zoom > max_zoom) {
		set_zoom(max_zoom);
		emit_signal(CACHED_NAME("zoom_changed"), zoom);
	} else if (zoom < min_zoom) {
		set_zoom(min_zoom);
		emit_signal(CACHED_NAME("zoom_changed"), zoom);
	}
}

void EditorZoomWidget::set_zoom_by_increments(int in_increment_count, bool in_integer_only) {
	// Remove editor scale from the index computation.
	float zoom_noscale = zoom / MAX(1, EDSCALE);

	if (in_integer_only) {
		// At certain editor scales, the unscaled value can be very close to an integer value, but not exactly an integer value.
		// Since this would break the logic below, we need to snap the value to an integer.
		if (Math::is_equal_approx(zoom_noscale, Math::round(zoom_noscale))) {
			zoom_noscale = Math::round(zoom_noscale);
		}

		// Only visit integer scaling factors above 100%, and fractions with an integer denominator below 100%
		// (1/2 = 50%, 1/3 = 33.33%, 1/4 = 25%, …).
		// This is useful when working on pixel art projects to avoid distortion.
		// This algorithm is designed to handle fractional start zoom values correctly
		// (e.g. 190% will zoom up to 200% and down to 100%).
		if (zoom_noscale + in_increment_count * 0.001 >= 1.0 - CMP_EPSILON) {
			// New zoom is certain to be above 100%.
			if (in_increment_count >= 1) {
				// Zooming.
				set_zoom(Math::floor(zoom_noscale + in_increment_count) * MAX(1, EDSCALE));
			} else {
				// Dezooming.
				set_zoom(Math::ceil(zoom_noscale + in_increment_count) * MAX(1, EDSCALE));
			}
		} else {
			if (in_increment_count >= 1) {
				// Zooming in. Convert the current zoom into a denominator.
				float new_zoom = 1.0 / Math::ceil(1.0 / zoom_noscale - in_increment_count);
				if (Math::is_equal_approx(zoom_noscale, new_zoom)) {
					// New zoom is identical to the old zoom, so try again.
					// This can happen due to floating-point precision issues.
					new_zoom = 1.0 / Math::ceil(1.0 / zoom_noscale - in_increment_count - 1);
				}
				set_zoom(new_zoom * MAX(1, EDSCALE));
			} else {
				// Zooming out. Convert the current zoom into a denominator.
				float new_zoom = 1.0 / Math::floor(1.0 / zoom_noscale - in_increment_count);
				if (Math::is_equal_approx(zoom_noscale, new_zoom)) {
					// New zoom is identical to the old zoom, so try again.
					// This can happen due to floating-point precision issues.
					new_zoom = 1.0 / Math::floor(1.0 / zoom_noscale - in_increment_count + 1);
				}
				set_zoom(new_zoom * MAX(1, EDSCALE));
			}
		}
	} else {
		if (zoom < CMP_EPSILON || in_increment_count == 0) {
			return;
		}

		// Zoom is calculated as pow(zoom_factor, zoom_step).
		// This ensures the zoom will always equal 100% when zoom_step is 0.
		float zoom_factor = GET_EDITOR_SETTING("editors/planar/zoom_speed_factor");
		float current_zoom_step = Math::round(Math::log(zoom_noscale) / Math::log(zoom_factor));
		float new_zoom = Math::pow(zoom_factor, current_zoom_step + in_increment_count);

		// Restore Editor scale transformation.
		new_zoom *= MAX(1, EDSCALE);

		set_zoom(new_zoom);
	}
}

void EditorZoomWidget::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_THEME_CHANGED: {
			zoom_minus->set_button_icon(get_editor_theme_icon(CACHED_NAME("ZoomLess")));
			zoom_plus->set_button_icon(get_editor_theme_icon(CACHED_NAME("ZoomMore")));
		} break;
	}
}

void EditorZoomWidget::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_zoom", "zoom"), &EditorZoomWidget::set_zoom);
	ClassRegistry::bind_method(D_METHOD("get_zoom"), &EditorZoomWidget::get_zoom);
	ClassRegistry::bind_method(D_METHOD("set_zoom_by_increments", "increment", "integer_only"), &EditorZoomWidget::set_zoom_by_increments);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "zoom"), "set_zoom", "get_zoom");

	ADD_SIGNAL(MethodInfo("zoom_changed", PropertyInfo(Variant::FLOAT, "zoom")));
}

void EditorZoomWidget::set_shortcut_context(Entity *in_node_arg) const {
	zoom_minus->set_shortcut_context(in_node_arg);
	zoom_plus->set_shortcut_context(in_node_arg);
	zoom_reset->set_shortcut_context(in_node_arg);
}

EditorZoomWidget::EditorZoomWidget() {
	// Zoom buttons
	zoom_minus = heap_new(Button);
	zoom_minus->set_accessibility_name(TTRC("Zoom Out"));
	zoom_minus->set_flat(true);
	zoom_minus->set_shortcut(ED_SHORTCUT_ARRAY("canvas_item_editor/zoom_minus", TTRC("Zoom Out"), { int32_t(KeyModifierMask::CMD_OR_CTRL | Key::MINUS), int32_t(KeyModifierMask::CMD_OR_CTRL | Key::KP_SUBTRACT) }));
	zoom_minus->set_shortcut_context(this);
	zoom_minus->set_focus_mode(FOCUS_ACCESSIBILITY);
	add_child(zoom_minus);
	zoom_minus->connect(SCENE_NAME(pressed), member_callable(this, &EditorZoomWidget::_button_zoom_minus));

	zoom_reset = heap_new(Button);
	zoom_reset->set_flat(true);
	zoom_reset->set_accessibility_name(TTRC("Reset Zoom"));

	Ref<StyleBoxEmpty> empty_stylebox = heap_new(StyleBoxEmpty);
	zoom_reset->add_theme_style_override(CoreStringName(normal), empty_stylebox);
	zoom_reset->add_theme_style_override(SCENE_NAME(hover), empty_stylebox);
	zoom_reset->add_theme_style_override("focus", empty_stylebox);
	zoom_reset->add_theme_style_override(SCENE_NAME(pressed), empty_stylebox);
	zoom_reset->add_theme_constant_override("outline_size", Math::ceil(2 * EDSCALE));
	zoom_reset->add_theme_color_override("font_outline_color", Color(0, 0, 0));
	zoom_reset->add_theme_color_override(SCENE_NAME(font_color), Color(1, 1, 1));

	zoom_reset->set_shortcut(ED_GET_SHORTCUT("canvas_item_editor/zoom_100_percent"));
	zoom_reset->set_shortcut_context(this);
	zoom_reset->set_focus_mode(FOCUS_ACCESSIBILITY);
	zoom_reset->set_text_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	// Prevent the button's size from changing when the text size changes
	zoom_reset->set_custom_minimum_size(Size2(56 * EDSCALE, 0));
	add_child(zoom_reset);
	zoom_reset->connect(SCENE_NAME(pressed), member_callable(this, &EditorZoomWidget::_button_zoom_reset));

	zoom_plus = heap_new(Button);
	zoom_plus->set_accessibility_name(TTRC("Zoom In"));
	zoom_plus->set_flat(true);
	zoom_plus->set_shortcut(ED_SHORTCUT_ARRAY("canvas_item_editor/zoom_plus", TTRC("Zoom In"), { int32_t(KeyModifierMask::CMD_OR_CTRL | Key::EQUAL), int32_t(KeyModifierMask::CMD_OR_CTRL | Key::KP_ADD) }));
	zoom_plus->set_shortcut_context(this);
	zoom_plus->set_focus_mode(FOCUS_ACCESSIBILITY);
	add_child(zoom_plus);
	zoom_plus->connect(SCENE_NAME(pressed), member_callable(this, &EditorZoomWidget::_button_zoom_plus));

	_update_zoom_label();

	add_theme_constant_override("separation", 0);
}
