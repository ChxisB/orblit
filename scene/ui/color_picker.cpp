/**************************************************************************/
/*  color_picker.cpp                                                      */

#include "color_picker.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/io/image.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/math/expression.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/resources/atlas_texture.h"
#include "scene/resources/color_palette.h"
#include "scene/resources/image_texture.h"
#include "scene/resources/style_box_flat.h"
#include "scene/resources/style_box_texture.h"
#include "scene/stage/stage.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/color_mode.h"
#include "scene/ui/color_picker_shape.h"
#include "scene/ui/file_dialog.h"
#include "scene/ui/grid_container.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/link_button.h"
#include "scene/ui/margin_container.h"
#include "scene/ui/menu_button.h"
#include "scene/ui/panel.h"
#include "scene/ui/popup_menu.h"
#include "scene/ui/slider.h"
#include "scene/ui/spin_box.h"
#include "scene/ui/texture_rect.h"
#include "systems/display/accessibility_system.h"
#include "systems/display/display_system.h"

#ifdef MACOS_ENABLED
#include "core/os/os.h"
#endif

// Too bright to be shown as it is.
static bool is_color_overbright(const Color &in_color) {
	return in_color.r > 1.0 || in_color.g > 1.0 || in_color.b > 1.0;
}

// A hex code has no way to write a channel below zero or above one.
static bool can_write_as_hex(const Color &in_color) {
	return !is_color_overbright(in_color) && in_color.r >= 0 && in_color.g >= 0 && in_color.b >= 0;
}

// Writes a color as hex. Writes channel numbers in brackets when hex cannot
// hold the color, or when asked to.
static String color_to_string(const Color &in_color, bool in_show_alpha, bool in_force_numbers = false) {
	if (!in_force_numbers && can_write_as_hex(in_color)) {
		return "#" + in_color.to_html(in_show_alpha);
	}
	String text = "(" + String::num(in_color.r, 3) + ", " + String::num(in_color.g, 3) + ", " + String::num(in_color.b, 3);
	if (in_show_alpha) {
		text += ", " + String::num(in_color.a, 3);
	}
	return text + ")";
}

// Design tools accept hex codes of odd lengths. These are read the same way.
static String expand_short_hex(const String &in_digits) {
	switch (in_digits.length()) {
		case 1:
			return in_digits.repeat(6);
		case 2:
			return in_digits.repeat(3);
		case 5:
			return in_digits.left(4);
		case 7:
			return in_digits.left(6);
		default:
			return in_digits;
	}
}

// Reads a hex code or a color name. Anything else keeps `in_fallback`.
static Color parse_hex_or_name(const String &in_text, const Color &in_fallback) {
	const String text = in_text.strip_edges();
	const Color named = Color::from_string(text, in_fallback);
	String digits = text.trim_prefix("#");
	if (digits.is_valid_hex_number(false)) {
		digits = expand_short_hex(digits);
	}
	return Color::from_string(digits, named);
}

static bool is_left_release(const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseButton> button = in_event;
	return button.is_valid() && !button->is_pressed() && button->get_button_index() == MouseButton::LEFT;
}

// The pixels around a point that the magnifier shows.
static Rect2i zoom_region(const Vector2 &in_center) {
	return Rect2i(in_center.x - 8, in_center.y - 8, 17, 17);
}

// A popup in its own window does not stop the main viewport from taking input.
static void set_viewport_input_blocked(Control *in_control, bool in_blocked) {
	if (!in_control->get_stage()->get_root()->is_embedding_subwindows()) {
		in_control->get_viewport()->set_disable_input(in_blocked);
	}
}

static void popup_palette_dialog(FileDialog *in_dialog, const String &in_title, FileDialog::FileMode in_mode, const String &in_file) {
	List<String> extensions;
	ResourceLoader::get_recognized_extensions_for_type("ColorPalette", &extensions);

	in_dialog->set_title(in_title);
	in_dialog->clear_filters();
	for (const String &extension : extensions) {
		in_dialog->add_filter("*." + extension);
	}
	in_dialog->set_file_mode(in_mode);
	in_dialog->set_current_file(in_file);
	in_dialog->popup_file_dialog();
}

static PackedColorArray to_color_array(const List<Color> &in_colors) {
	PackedColorArray array;
	array.resize(in_colors.size());
	Color *write = array.ptrw();
	for (const Color &color : in_colors) {
		*write++ = color;
	}
	return array;
}

static void move_to_back_or_append(List<Color> &r_colors, const Color &in_color) {
	List<Color>::Element *element = r_colors.find(in_color);
	if (element) {
		r_colors.move_to_back(element);
	} else {
		r_colors.push_back(in_color);
	}
}

void ColorPicker::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			const RID element = get_accessibility_element();
			RETURN_IF(element.is_null());

			AccessibilitySystem::get_singleton()->update_set_role(element, AccessibilitySystemEnums::AccessibilityRole::ROLE_COLOR_PICKER);
			AccessibilitySystem::get_singleton()->update_set_color_value(element, color);
		} break;

		case NOTIFICATION_ENTER_STAGE: {
			_update_color();
		} break;

#ifdef MACOS_ENABLED
		case NOTIFICATION_VISIBILITY_CHANGED: {
			_on_visibility_changed();
		} break;
#endif

		case NOTIFICATION_START: {
			_connect_screen_picker();
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			_apply_theme();
		} break;

		case NOTIFICATION_WM_CLOSE_REQUEST: {
			if (picker_window != nullptr && picker_window->is_visible()) {
				picker_window->hide();
			}
		} break;

		case NOTIFICATION_FOCUS_ENTER:
		case NOTIFICATION_FOCUS_EXIT: {
			if (current_shape != SHAPE_NONE) {
				shapes[_get_current_shape_index()]->cursor_editing = false;
			}
		} break;

		// Runs only while a gamepad direction is held or a pick is under way.
		case NOTIFICATION_INTERNAL_FRAME: {
			if (is_picking_color) {
				_follow_mouse_while_picking();
			} else {
				_repeat_gamepad_direction();
			}
		} break;
	}
}

void ColorPicker::_update_theme_item_cache() {
	VBoxContainer::_update_theme_item_cache();

	theme_cache.base_scale = get_theme_default_base_scale();
}

bool ColorPicker::_can_capture_screen() const {
	// Screen capture misbehaves when popups are drawn inside the main window, so
	// that mode picks from the window instead.
	return DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_SCREEN_CAPTURE) && !get_stage()->get_root()->is_embedding_subwindows();
}

void ColorPicker::_connect_screen_picker() {
	if (DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_NATIVE_COLOR_PICKER)) {
		btn_pick->set_tooltip_text(ETR("Pick a color from the screen."));
		btn_pick->connect(SCENE_NAME(pressed), member_callable(this, &ColorPicker::_pick_button_pressed_native));
	} else if (_can_capture_screen()) {
		btn_pick->set_tooltip_text(ETR("Pick a color from the screen."));
		btn_pick->connect(SCENE_NAME(pressed), member_callable(this, &ColorPicker::_pick_from_screen));
	} else {
		btn_pick->set_tooltip_text(ETR("Pick a color from the application window."));
		btn_pick->connect(SCENE_NAME(pressed), member_callable(this, &ColorPicker::_pick_from_window));
	}
}

void ColorPicker::_apply_theme() {
	_apply_button_theme();
	_apply_shape_theme();
	_apply_row_theme();
	_apply_mode_button_theme();

	internal_margin->begin_bulk_theme_override();
	for (const char *side : { "margin_bottom", "margin_left", "margin_right", "margin_top" }) {
		internal_margin->add_theme_constant_override(side, theme_cache.content_margin);
	}
	internal_margin->end_bulk_theme_override();

	_reset_sliders_theme();
	_apply_text_row_theme();
	_update_controls();

	// Swatches are sized from the picker, whose size is not final yet.
	member_callable(this, &ColorPicker::update_presets).call_deferred();
	member_callable(this, &ColorPicker::update_recent_presets).call_deferred();
}

void ColorPicker::_apply_button_theme() {
	btn_pick->set_button_icon(theme_cache.screen_picker);
	_set_fold_icon(btn_preset, btn_preset->is_pressed());
	_set_fold_icon(btn_recent_preset, btn_recent_preset->is_pressed());
	btn_add_preset->set_button_icon(theme_cache.add_preset);
	menu_btn->set_button_icon(theme_cache.menu_option);
	btn_mode->set_button_icon(theme_cache.menu_option);

	const Size2 icon_button_size(28 * theme_cache.base_scale, 0);
	btn_pick->set_custom_minimum_size(icon_button_size);
	btn_shape->set_custom_minimum_size(icon_button_size);
	btn_mode->set_custom_minimum_size(icon_button_size);
}

// Sized after the sliders. Containers sort in the order their minimum sizes
// change, and a hidden one keeps the size from its last sort.
void ColorPicker::_apply_text_row_theme() {
	const Size2 icon_button_size(28 * theme_cache.base_scale, 0);
	hex_label->set_custom_minimum_size(Size2(38 * theme_cache.base_scale, 0));
	text_type->set_custom_minimum_size(icon_button_size);
	text_copy->set_button_icon(theme_cache.color_copy);
	text_copy->set_custom_minimum_size(icon_button_size);
}

void ColorPicker::_apply_shape_theme() {
	for (uint32_t i = 0; i < shapes.size(); i++) {
		ColorPickerShape *shape = shapes[i];
		if (shape->is_initialized) {
			shape->update_theme();
			for (Control *control : shape->controls) {
				control->queue_redraw();
			}
		}
		shape_popup->set_item_icon(i, shape->get_icon());
	}

	if (current_shape != SHAPE_NONE) {
		btn_shape->set_button_icon(shape_popup->get_item_icon(_get_current_shape_index()));
	}
}

void ColorPicker::_apply_row_theme() {
	for (int i = 0; i < SLIDER_MAX; i++) {
		slider_rows[i].label->set_custom_minimum_size(Size2(theme_cache.label_width, 0));
		if (i != SLIDER_INTENSITY) {
			slider_rows[i].slider->add_theme_constant_override(CACHED_NAME("center_grabber"), theme_cache.center_slider_grabbers);
		}
	}
}

void ColorPicker::_apply_mode_button_theme() {
	for (Button *button : mode_btns) {
		button->begin_bulk_theme_override();
		button->add_theme_style_override(SCENE_NAME(pressed), theme_cache.mode_button_pressed);
		button->add_theme_style_override("hover_pressed", theme_cache.mode_button_hover_pressed);
		button->add_theme_style_override(CoreStringName(normal), theme_cache.mode_button_normal);
		button->add_theme_style_override(SCENE_NAME(hover), theme_cache.mode_button_hover);
		button->end_bulk_theme_override();
	}
}

Ref<StyleBoxFlat> ColorPicker::_make_plain_track() const {
	Ref<StyleBoxFlat> track(heap_new(StyleBoxFlat));
	track->set_content_margin(SIDE_TOP, _get_track_height());
	track->set_bg_color(Color(0.2, 0.23, 0.31).lerp(Color(0, 0, 0, 1), 0.3).clamp());
	return track;
}

void ColorPicker::_reset_sliders_theme() {
	const Ref<StyleBoxFlat> track = _make_plain_track();
	for (int i : TINTED_ROWS) {
		HSlider *slider = slider_rows[i].slider;
		slider->begin_bulk_theme_override();
		slider->add_theme_icon_override(CACHED_NAME("grabber"), theme_cache.bar_arrow);
		slider->add_theme_icon_override(CACHED_NAME("grabber_highlight"), theme_cache.bar_arrow);
		slider->add_theme_constant_override(CACHED_NAME("grabber_offset"), 8 * theme_cache.base_scale);
		if (!colorize_sliders) {
			slider->add_theme_style_override(CACHED_NAME("slider"), track);
		}
		slider->end_bulk_theme_override();
	}
}

void ColorPicker::_set_slider_tracks(const Ref<StyleBox> &in_track) {
	for (int i : TINTED_ROWS) {
		slider_rows[i].slider->add_theme_style_override("slider", in_track);
	}
}

void ColorPicker::set_focus_on_line_edit() {
	member_callable((Control *)c_text, &Control::grab_focus).call_deferred(false);
}

void ColorPicker::set_focus_on_picker_shape() {
	if (current_shape != SHAPE_NONE) {
		shapes[_get_current_shape_index()]->grab_focus();
	}
}

void ColorPicker::_name_row(int in_index, const String &in_label, const String &in_spoken_name) {
	const SliderRow &row = slider_rows[in_index];
	row.label->set_text(in_label);
	row.slider->set_accessibility_name(in_spoken_name);
	row.spin_box->set_accessibility_name(in_spoken_name);
}

void ColorPicker::_set_row_visible(int in_index, bool in_visible) {
	const SliderRow &row = slider_rows[in_index];
	row.label->set_visible(in_visible);
	row.slider->set_visible(in_visible);
	row.spin_box->set_visible(in_visible);
}

void ColorPicker::_update_controls() {
	const ColorMode::Scale &scale = modes[current_mode]->get_scale();
	for (int i = 0; i < MODE_SLIDER_COUNT; i++) {
		_name_row(i, scale.labels[i], scale.labels[i]);
	}
	_name_row(SLIDER_ALPHA, "A", ETR("Alpha"));
	_name_row(SLIDER_INTENSITY, "I", ETR("Intensity"));
	_set_row_visible(SLIDER_ALPHA, edit_alpha);
	_set_row_visible(SLIDER_INTENSITY, edit_intensity);

	_update_shape_controls();
}

void ColorPicker::_update_shape_controls() {
	for (uint32_t i = 0; i < shapes.size(); i++) {
		ColorPickerShape *shape = shapes[i];
		const bool is_active = _get_current_shape_index() == int(i);
		if (!shape->is_initialized) {
			// A shape builds its controls when it is first shown.
			if (!is_active) {
				continue;
			}
			shape->initialize_controls();
		}
		for (Control *control : shape->controls) {
			control->set_visible(is_active);
		}
	}
	btn_shape->set_visible(current_shape != SHAPE_NONE);
}

void ColorPicker::_apply_pick_color(const Color &in_color, bool in_update_sliders, bool in_split_intensity) {
	// A typed color joins the recent ones once something replaces it.
	if (text_changed) {
		add_recent_preset(color);
		text_changed = false;
	}

	color = in_color;
	if (in_split_intensity) {
		_split_color_intensity();
	}
	_sync_hue_components();

	if (is_inside_stage()) {
		_update_color(in_update_sliders);
	}
}

void ColorPicker::set_pick_color(const Color &in_color) {
	_apply_pick_color(in_color, true, true);
}

void ColorPicker::set_old_color(const Color &in_color) {
	old_color = in_color;
}

void ColorPicker::set_display_old_color(bool in_enabled) {
	display_old_color = in_enabled;
}

bool ColorPicker::is_displaying_old_color() const {
	return display_old_color;
}

void ColorPicker::set_edit_alpha(bool in_show) {
	if (edit_alpha == in_show) {
		return;
	}
	edit_alpha = in_show;
	_update_controls();

	if (is_inside_stage()) {
		_update_color();
	}
}

bool ColorPicker::is_editing_alpha() const {
	return edit_alpha;
}

void ColorPicker::set_edit_intensity(bool in_show) {
	if (edit_intensity == in_show) {
		return;
	}
	if (in_show) {
		set_pick_color(color);
	} else {
		// Without an intensity slider the color is edited as it is.
		_update_color_from_normalized();
		color_normalized = color;
		intensity = 0;
	}
	edit_intensity = in_show;
	_update_controls();

	if (is_inside_stage()) {
		_update_color();
	}
}

bool ColorPicker::is_editing_intensity() const {
	return edit_intensity;
}

void ColorPicker::_slider_drag_started() {
	currently_dragging = true;
}

void ColorPicker::_slider_moved() {
	if (updating) {
		return;
	}
	ColorMode *mode = modes[current_mode];

	intensity = slider_rows[SLIDER_INTENSITY].spin_box->get_value();
	color_normalized = mode->get_color();
	if (edit_intensity && is_color_overbright(color_normalized)) {
		mode->absorb_overbright();
		color_normalized = mode->get_color();
	}
	_update_color_from_normalized();
	_update_intensity_format();
	mode->store_in_picker();

	_apply_pick_color(color, false, false);
	if (!deferred_mode_enabled || !currently_dragging) {
		emit_signal(CACHED_NAME("color_changed"), color);
	}
}

void ColorPicker::_slider_drag_ended() {
	currently_dragging = false;
	if (deferred_mode_enabled) {
		emit_signal(CACHED_NAME("color_changed"), color);
	}
}

#ifdef TOOLS_ENABLED
void ColorPicker::_load_colors(const char *in_key, List<Color> &r_cache, List<Color> &r_colors) {
	if (r_cache.is_empty()) {
		const PackedColorArray saved = _load_setting(in_key, PackedColorArray());
		for (const Color &saved_color : saved) {
			r_cache.push_back(saved_color);
		}
	}
	for (const Color &cached : r_cache) {
		r_colors.push_back(cached);
	}
}

void ColorPicker::set_editor_settings(Object *in_editor_settings) {
	if (editor_settings) {
		return;
	}
	editor_settings = in_editor_settings;

	_load_colors("presets", preset_cache, presets);
	_load_colors("recent_presets", recent_preset_cache, recent_presets);
	update_presets();
	update_recent_presets();
}

Variant ColorPicker::_load_setting(const char *in_key, const Variant &in_fallback) const {
	return editor_settings->call(CACHED_NAME("get_project_metadata"), "color_picker", in_key, in_fallback);
}

void ColorPicker::set_quick_open_callback(const Callable &in_file_selected) {
	quick_open_callback = in_file_selected;
}

void ColorPicker::set_palette_saved_callback(const Callable &in_palette_saved) {
	palette_saved_callback = in_palette_saved;
}

void ColorPicker::_quick_open_palette_file_selected(const String &in_path) {
	_ensure_file_dialog();
	file_dialog->set_file_mode(FileDialog::FILE_MODE_OPEN_FILE);
	_palette_file_selected(in_path);
}

GridContainer *ColorPicker::get_slider_container() {
	return slider_gc;
}
#endif // TOOLS_ENABLED

void ColorPicker::_store_setting(const char *in_key, const Variant &in_value) {
#ifdef TOOLS_ENABLED
	if (editor_settings) {
		editor_settings->call(CACHED_NAME("set_project_metadata"), "color_picker", in_key, in_value);
	}
#endif // TOOLS_ENABLED
}

void ColorPicker::_store_presets() {
	_store_setting("presets", get_presets());
}

void ColorPicker::_store_recent_presets() {
	_store_setting("recent_presets", get_recent_presets());
}

Vector<float> ColorPicker::_get_slider_values() const {
	Vector<float> values;
	for (int i : TINTED_ROWS) {
		values.push_back(slider_rows[i].slider->get_value());
	}
	return values;
}

void ColorPicker::_sync_hue_components() {
	if (!okhsl_cached) {
		ok_hsl_h = color_normalized.get_ok_hsl_h();
		ok_hsl_s = color_normalized.get_ok_hsl_s();
		ok_hsl_l = color_normalized.get_ok_hsl_l();
	}
	if (!hsv_cached) {
		h = color_normalized.get_h();
		s = color_normalized.get_s();
		v = color_normalized.get_v();
	}
	hsv_cached = false;
	okhsl_cached = false;
}

void ColorPicker::_write_hue_components() {
	if (current_shape != SHAPE_NONE && shapes[_get_current_shape_index()]->is_ok_hsl()) {
		color_normalized.set_ok_hsl(ok_hsl_h, ok_hsl_s, ok_hsl_l, color_normalized.a);
	} else {
		color_normalized.set_hsv(h, s, v, color_normalized.a);
	}
}

// Intensity is in stops of light, so it scales the linear channels.
Color ColorPicker::_with_intensity(const Color &in_color) const {
	if (intensity == 0.0f) {
		return in_color;
	}
	const float gain = Math::pow(2, intensity);
	Color linear = in_color.srgb_to_linear();
	linear.r *= gain;
	linear.g *= gain;
	linear.b *= gain;
	return linear.linear_to_srgb();
}

void ColorPicker::_update_color_from_normalized() {
	color = _with_intensity(color_normalized);
}

void ColorPicker::_split_color_intensity() {
	const Color linear = color.srgb_to_linear();
	const float multiplier = ColorMode::peak_multiplier(linear);
	color_normalized = Color(linear.r / multiplier, linear.g / multiplier, linear.b / multiplier, linear.a).linear_to_srgb();
	intensity = Math::log2(multiplier);
}

ColorPresetButton *ColorPicker::_find_swatch(const Container *in_container, int in_first_child, const Color &in_color) const {
	for (int i = in_first_child; i < in_container->get_child_count(); i++) {
		ColorPresetButton *swatch = Object::cast_to<ColorPresetButton>(in_container->get_child(i));
		if (swatch && in_color == swatch->get_preset_color()) {
			return swatch;
		}
	}
	return nullptr;
}

void ColorPicker::_select_from_preset_container(const Color &in_color) {
	if (preset_group->get_pressed_button()) {
		preset_group->get_pressed_button()->set_pressed(false);
	}
	// The add button comes first and is not a swatch.
	ColorPresetButton *swatch = _find_swatch(preset_container, 1, in_color);
	if (swatch) {
		swatch->set_pressed(true);
	}
}

bool ColorPicker::_try_select_recent(const Color &in_color) {
	ColorPresetButton *swatch = _find_swatch(recent_preset_hbc, 0, in_color);
	if (!swatch) {
		return false;
	}
	swatch->set_pressed(true);
	return true;
}

Color ColorPicker::_evaluate_color_expression(const String &in_text) const {
	Ref<Expression> expression;
	expression.instantiate();
	if (expression->parse(in_text) != OK) {
		return color;
	}
	const Variant result = expression->execute(Array(), nullptr, false, true);
	// Unlike the Variant conversion, text that names no color keeps this one.
	switch (result.get_type()) {
		case Variant::COLOR:
			return result;
		case Variant::STRING:
			return Color::from_string(result, color);
		case Variant::INT:
			return Color::hex(result);
		default:
			return color;
	}
}

void ColorPicker::_html_submitted(const String &in_html) {
	if (updating) {
		return;
	}
	Color typed = text_is_constructor || !can_write_as_hex(color) ? _evaluate_color_expression(in_html) : parse_hex_or_name(in_html, color);
	if (!is_editing_alpha()) {
		typed.a = color.a;
	}
	if (typed == color) {
		return;
	}
	color = typed;

	if (is_inside_stage()) {
		set_pick_color(color);
		emit_signal(CACHED_NAME("color_changed"), color);
	}
}

void ColorPicker::_update_color(bool in_update_sliders) {
	updating = true;

	if (in_update_sliders) {
		_load_sliders();
	}
	_update_text_value();

	if (current_shape != SHAPE_NONE) {
		for (Control *control : shapes[_get_current_shape_index()]->controls) {
			control->queue_redraw();
		}
	}
	sample->queue_redraw();
	for (int i : TINTED_ROWS) {
		slider_rows[i].slider->queue_redraw();
	}

	updating = false;
	queue_accessibility_update();
}

void ColorPicker::_load_sliders() {
	const ColorMode *mode = modes[current_mode];
	const ColorMode::Scale &scale = mode->get_scale();
	for (int i = 0; i < MODE_SLIDER_COUNT; i++) {
		const SliderRow &row = slider_rows[i];
		row.slider->set_max(scale.maximums[i]);
		row.slider->set_step(scale.step);
		row.slider->set_value(mode->get_slider_value(i));
		row.spin_box->set_custom_arrow_step(scale.spin_step);
		row.spin_box->set_allow_greater(scale.takes_overbright);
	}

	HSlider *alpha_slider = slider_rows[SLIDER_ALPHA].slider;
	alpha_slider->set_max(scale.alpha_maximum);
	alpha_slider->set_step(scale.step);
	alpha_slider->set_value(mode->get_alpha_slider_value());

	slider_rows[SLIDER_INTENSITY].slider->set_value(intensity);
	_update_intensity_format();
}

void ColorPicker::_update_intensity_format() {
	slider_rows[SLIDER_INTENSITY].spin_box->set_format(intensity < 0 ? "" : "+%s");
}

int ColorPicker::_get_preset_size() const {
	return (int(get_minimum_size().width) - preset_container->get_h_separation() * (PRESET_COLUMN_COUNT - 1)) / PRESET_COLUMN_COUNT;
}

void ColorPicker::_resize_swatches(int in_size) {
	if (in_size == prev_preset_size) {
		return;
	}
	prev_preset_size = in_size;
	for (int i = 1; i < preset_container->get_child_count(); i++) {
		ColorPresetButton *swatch = Object::cast_to<ColorPresetButton>(preset_container->get_child(i));
		swatch->set_custom_minimum_size(Size2(in_size, in_size));
	}
}

void ColorPicker::_rebuild_swatches(int in_size) {
	// The add button stays as the first child.
	for (int i = 1; i < preset_container->get_child_count(); i++) {
		preset_container->get_child(i)->queue_destroy();
	}

	presets = preset_cache;
	for (const Color &preset : presets) {
		_add_preset_button(in_size, preset);
	}
	presets_just_loaded = false;
}

#ifdef TOOLS_ENABLED
void ColorPicker::_show_stored_palette_name() {
	const String stored_name = _load_setting("palette_name", String());
	palette_path = _load_setting("palette_path", String());
	const bool edited = _load_setting("palette_edited", false);
	if (stored_name.is_empty()) {
		palette_path = String();
		palette_name->hide();
		return;
	}

	palette_name->set_text(stored_name);
	if (btn_preset->is_pressed() && !presets.is_empty()) {
		palette_name->show();
	}
	if (edited) {
		palette_name->set_text(vformat("%s*", palette_name->get_text().remove_char('*')));
		palette_name->set_tooltip_text(TTRC("The changes to this palette have not been saved to a file."));
	}
}
#endif // TOOLS_ENABLED

void ColorPicker::update_presets() {
	const int size = _get_preset_size();
	btn_add_preset->set_custom_minimum_size(Size2(size, size));
	_resize_swatches(size);

#ifdef TOOLS_ENABLED
	if (editor_settings) {
		_show_stored_palette_name();
	}
#endif // TOOLS_ENABLED

	if (presets_just_loaded || presets.is_empty() || Engine::get_singleton()->is_editor_hint()) {
		_rebuild_swatches(size);
	}
	_on_visibility_changed();
}

// Recent colors are shared between the editor's pickers, so each one rebuilds
// its row from the cache.
void ColorPicker::update_recent_presets() {
#ifdef TOOLS_ENABLED
	if (!editor_settings) {
		return;
	}
	const int count = recent_preset_hbc->get_child_count();
	for (int i = 0; i < count; i++) {
		heap_delete(recent_preset_hbc->get_child(0));
	}

	recent_presets.clear();
	for (const Color &preset : recent_preset_cache) {
		recent_presets.push_back(preset);
	}
	const int size = _get_preset_size();
	for (const Color &preset : recent_presets) {
		_add_recent_preset_button(size, preset);
	}
	_on_visibility_changed();
#endif // TOOLS_ENABLED
}

#ifdef TOOLS_ENABLED
// The expression form is picked up by the text update that follows.
void ColorPicker::_text_type_toggled() {
	text_is_constructor = !text_is_constructor;
	_update_color();
}
#endif // TOOLS_ENABLED

void ColorPicker::_text_copy_pressed() {
	DisplaySystem::get_singleton()->clipboard_set(c_text->get_text());
}

Color ColorPicker::get_pick_color() const {
	return color;
}

Color ColorPicker::get_old_color() const {
	return old_color;
}

void ColorPicker::set_picker_shape(PickerShapeType in_shape) {
	RETURN_IF_BAD_INDEX(in_shape, SHAPE_MAX);
	if (in_shape == current_shape) {
		return;
	}
	if (current_shape != SHAPE_NONE) {
		shape_popup->set_item_checked(_get_current_shape_index(), false);
	}
	if (in_shape != SHAPE_NONE) {
		shape_popup->set_item_checked(shape_to_index(in_shape), true);
		btn_shape->set_button_icon(shape_popup->get_item_icon(shape_to_index(in_shape)));
	}

	current_shape = in_shape;
	_store_setting("picker_shape", current_shape);

	_sync_hue_components();
	_update_controls();
	_update_color();
}

ColorPicker::PickerShapeType ColorPicker::get_picker_shape() const {
	return current_shape;
}

void ColorPicker::_add_preset_button(int in_size, const Color &in_color) {
	ColorPresetButton *swatch = heap_new(ColorPresetButton(in_color, in_size, false));
	SET_DRAG_FORWARDING_GCDU(swatch, ColorPicker);
	swatch->set_button_group(preset_group);
	preset_container->add_child(swatch);
	swatch->set_pressed(true);
	swatch->connect(SCENE_NAME(gui_input), member_callable(this, &ColorPicker::_preset_input).bind(in_color));
}

// The newest recent color sits on the left.
void ColorPicker::_add_recent_preset_button(int in_size, const Color &in_color) {
	ColorPresetButton *swatch = heap_new(ColorPresetButton(in_color, in_size, true));
	swatch->set_button_group(recent_preset_group);
	recent_preset_hbc->add_child(swatch);
	recent_preset_hbc->move_child(swatch, 0);
	swatch->set_pressed(true);
	swatch->connect(SCENE_NAME(toggled), member_callable(this, &ColorPicker::_recent_preset_pressed).bind(swatch));
}

void ColorPicker::_load_palette() {
	popup_palette_dialog(file_dialog, ETR("Load Color Palette"), FileDialog::FILE_MODE_OPEN_FILE, "");
}

void ColorPicker::_save_palette_as() {
	popup_palette_dialog(file_dialog, ETR("Save Color Palette"), FileDialog::FILE_MODE_SAVE_FILE, "new_palette.ores");
}

// Saves over the loaded palette, or asks for a path when there is none.
void ColorPicker::_save_palette() {
	if (palette_path.is_empty()) {
		_save_palette_as();
		return;
	}
	file_dialog->set_file_mode(FileDialog::FILE_MODE_SAVE_FILE);
	_palette_file_selected(palette_path);
}

bool ColorPicker::_try_read_palette(const String &in_path) {
	const Ref<ColorPalette> palette = ResourceLoader::load(in_path, "", ResourceFormatLoader::CACHE_MODE_IGNORE);
	RETURN_VALUE_IF_MSG(palette.is_null(), false, vformat("Cannot open color palette file for reading at: %s", in_path));

	preset_cache.clear();
	presets.clear();
	const PackedColorArray colors = palette->get_colors();
	for (const Color &saved : colors) {
		preset_cache.push_back(saved);
		presets.push_back(saved);
	}
	presets_just_loaded = true;

	_store_setting("presets", colors);
	_store_setting("palette_edited", false);
	return true;
}

bool ColorPicker::_try_write_palette(const String &in_path) {
	Ref<ColorPalette> palette;
	palette.instantiate();
	palette->set_colors(get_presets());
	const Error error = ResourceSaver::save(palette, in_path);
	RETURN_VALUE_IF_MSG(error != OK, false, vformat("Cannot open color palette file for writing at: %s", in_path));
#ifdef TOOLS_ENABLED
	if (palette_saved_callback.is_valid()) {
		palette_saved_callback.call_deferred(in_path);
	}
#endif // TOOLS_ENABLED
	return true;
}

void ColorPicker::_adopt_palette_path(const String &in_path) {
	palette_name->set_text(in_path.get_file().get_basename());
	palette_name->set_tooltip_text("");
	palette_name->show();
	palette_path = in_path;
	btn_preset->set_pressed(true);

	_store_setting("palette_name", palette_name->get_text());
	_store_setting("palette_path", palette_path);
	_store_setting("palette_edited", false);
}

void ColorPicker::_palette_file_selected(const String &in_path) {
	const FileDialog::FileMode mode = file_dialog->get_file_mode();
	switch (mode) {
		case FileDialog::FILE_MODE_OPEN_FILE: {
			if (!_try_read_palette(in_path)) {
				return;
			}
		} break;
		case FileDialog::FILE_MODE_SAVE_FILE: {
			if (!_try_write_palette(in_path)) {
				return;
			}
		} break;
		default:
			break;
	}

	_adopt_palette_path(in_path);
	if (mode == FileDialog::FILE_MODE_OPEN_FILE) {
		update_presets();
	}
}

void ColorPicker::_fold_toggled(bool in_open, Button *in_header, Container *in_content) {
	in_content->set_visible(in_open);
	_set_fold_icon(in_header, in_open);
	palette_name->set_visible(btn_preset->is_pressed() && !palette_name->get_text().is_empty());
}

void ColorPicker::_set_fold_icon(Button *in_header, bool in_open) {
	in_header->set_button_icon(in_open ? theme_cache.expanded_arrow : theme_cache.folded_arrow);
}

// The last menu entry is the colorize checkbox rather than a mode.
void ColorPicker::_mode_menu_pressed(ColorModeType in_mode) {
	RETURN_IF_BAD_INDEX(in_mode, MODE_MAX + 1);

	if (in_mode == MODE_MAX) {
		set_colorize_sliders(!colorize_sliders);
	} else {
		set_color_mode(in_mode);
	}
}

Variant ColorPicker::_get_drag_data_fw(const Point2 &in_point, Control *in_from_control) {
	const ColorPresetButton *dragged = Object::cast_to<ColorPresetButton>(in_from_control);
	if (!dragged) {
		return Variant();
	}

	set_drag_preview(heap_new(ColorPresetButton(dragged->get_preset_color(), _get_preset_size(), false)));

	Dictionary saved_data;
	saved_data["type"] = "color_preset";
	saved_data["color_preset"] = dragged->get_index();
	return saved_data;
}

bool ColorPicker::_can_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from_control) const {
	const Dictionary saved_data = in_data_arg;
	return saved_data.has("type") && String(saved_data["type"]) == "color_preset";
}

// Moves the dragged swatch to where it was dropped.
void ColorPicker::_drop_data_fw(const Point2 &in_point, const Variant &in_data_arg, Control *in_from_control) {
	if (!_can_drop_data_fw(in_point, in_data_arg, in_from_control)) {
		return;
	}
	const Dictionary saved_data = in_data_arg;
	const int from = saved_data["color_preset"];
	const int to = in_from_control->get_index();
	if (from != to && to != -1) {
		preset_container->move_child(preset_container->get_child(from), to);
		_store_swatch_order();
	}
}

// The saved colors follow the order of the swatches. The add button comes first.
void ColorPicker::_store_swatch_order() {
	presets.clear();
	for (int i = 1; i < preset_container->get_child_count(); i++) {
		const ColorPresetButton *swatch = Object::cast_to<ColorPresetButton>(preset_container->get_child(i));
		if (swatch && !swatch->is_queued_for_deletion()) {
			presets.push_back(swatch->get_preset_color());
			move_to_back_or_append(preset_cache, swatch->get_preset_color());
		}
	}
	if (!palette_name->get_text().is_empty()) {
		_mark_palette_edited(palette_name->get_text().trim_suffix("*"));
	}
	_store_presets();
	_store_setting("palette_edited", true);
}

void ColorPicker::_ensure_file_dialog() {
	if (file_dialog) {
		return;
	}

	file_dialog = heap_new(FileDialog);
	file_dialog->set_access(FileDialog::ACCESS_FILESYSTEM);
	const String folder = Engine::get_singleton()->is_editor_hint() ? "res://" : "user://";
	file_dialog->set_current_dir(ProjectSettings::get_singleton()->globalize_path(folder));
	add_child(file_dialog, false, INTERNAL_MODE_FRONT);
	file_dialog->connect("file_selected", member_callable(this, &ColorPicker::_palette_file_selected));
}

void ColorPicker::_mark_palette_edited(const String &in_base_name) {
	palette_name->set_text(vformat("%s*", in_base_name));
	palette_name->set_tooltip_text(ETR("The changes to this palette have not been saved to a file."));
}

// Adding a saved color again moves it to the end.
void ColorPicker::add_preset(const Color &in_color) {
	List<Color>::Element *existing = presets.find(in_color);
	if (existing) {
		presets.move_to_back(existing);
		ColorPresetButton *swatch = _find_swatch(preset_container, 1, in_color);
		if (swatch) {
			preset_container->move_child(swatch, preset_container->get_child_count() - 1);
			swatch->set_pressed(true);
		}
	} else {
		presets.push_back(in_color);
		_add_preset_button(_get_preset_size(), in_color);
	}
	move_to_back_or_append(preset_cache, in_color);

	if (!palette_name->get_text().is_empty()) {
		_mark_palette_edited(palette_name->get_text().trim_suffix("*"));
	}
	_store_presets();
	_store_setting("palette_edited", true);
}

void ColorPicker::add_recent_preset(const Color &in_color) {
	if (!_try_select_recent(in_color)) {
		// Drop the oldest once the row is full.
		if (recent_preset_hbc->get_child_count() >= PRESET_COLUMN_COUNT) {
			recent_preset_cache.pop_front();
			recent_presets.pop_front();
			recent_preset_hbc->get_child(PRESET_COLUMN_COUNT - 1)->queue_destroy();
		}
		recent_presets.push_back(in_color);
		recent_preset_cache.push_back(in_color);
		_add_recent_preset_button(_get_preset_size(), in_color);
	}
	_select_from_preset_container(in_color);
	_store_recent_presets();
}

void ColorPicker::erase_preset(const Color &in_color) {
	List<Color>::Element *element = presets.find(in_color);
	if (!element) {
		return;
	}
	presets.erase(element);
	preset_cache.erase(preset_cache.find(in_color));

	ColorPresetButton *swatch = _find_swatch(preset_container, 1, in_color);
	if (swatch) {
		swatch->queue_destroy();
		// Focus the button before it, so that keyboard and gamepad users keep
		// their place.
		Object::cast_to<Control>(preset_container->get_child(swatch->get_index() - 1))->grab_focus();
	}

	_mark_palette_edited(palette_name->get_text().remove_char('*'));
	if (presets.is_empty()) {
		palette_name->set_text("");
		palette_path = String();
		palette_name->hide();
	}
	_store_presets();
	_store_setting("palette_edited", true);
	_store_setting("palette_name", palette_name->get_text());
	_store_setting("palette_path", palette_path);
}

void ColorPicker::erase_recent_preset(const Color &in_color) {
	List<Color>::Element *element = recent_presets.find(in_color);
	if (!element) {
		return;
	}
	recent_presets.erase(element);
	recent_preset_cache.erase(recent_preset_cache.find(in_color));

	ColorPresetButton *swatch = _find_swatch(recent_preset_hbc, 0, in_color);
	if (swatch) {
		swatch->queue_destroy();
	}
	_store_recent_presets();
}

PackedColorArray ColorPicker::get_presets() const {
	return to_color_array(presets);
}

PackedColorArray ColorPicker::get_recent_presets() const {
	return to_color_array(recent_presets);
}

void ColorPicker::set_color_mode(ColorModeType in_mode) {
	RETURN_IF_BAD_INDEX(in_mode, MODE_MAX);

	if (current_mode == in_mode) {
		return;
	}

	mode_popup->set_item_checked(current_mode, false);
	mode_popup->set_item_checked(in_mode, true);

	// Only the first modes have a button.
	if (in_mode < MODE_BUTTON_COUNT) {
		mode_btns[in_mode]->set_pressed(true);
	} else if (current_mode < MODE_BUTTON_COUNT) {
		mode_btns[current_mode]->set_pressed(false);
	}

	current_mode = in_mode;
	_store_setting("color_mode", current_mode);

	if (is_inside_stage()) {
		_update_controls();
		_update_color();
	}
}

ColorPicker::ColorModeType ColorPicker::get_color_mode() const {
	return current_mode;
}

void ColorPicker::set_colorize_sliders(bool in_colorize_sliders) {
	if (colorize_sliders == in_colorize_sliders) {
		return;
	}

	colorize_sliders = in_colorize_sliders;
	mode_popup->set_item_checked(MODE_MAX + 1, colorize_sliders);

	// A colorized track is painted by hand, so its style box draws nothing.
	if (colorize_sliders) {
		_set_slider_tracks(Ref<StyleBoxEmpty>(heap_new(StyleBoxEmpty)));
	} else {
		_set_slider_tracks(_make_plain_track());
	}
}

bool ColorPicker::is_colorizing_sliders() const {
	return colorize_sliders;
}

void ColorPicker::set_deferred_mode(bool in_enabled) {
	deferred_mode_enabled = in_enabled;
}

bool ColorPicker::is_deferred_mode() const {
	return deferred_mode_enabled;
}

void ColorPicker::_update_text_value() {
	const bool alpha_shown = edit_alpha && color.a < 1;
	if (text_is_constructor || !can_write_as_hex(color)) {
		text_type->set_text("");
		text_type->set_button_icon(theme_cache.color_script);
		text_type->set_disabled(!can_write_as_hex(color));
		hex_label->set_text(ETR("Expr"));
		c_text->set_text("Color" + color_to_string(color, alpha_shown, true));
		c_text->set_tooltip_text(RTR("Execute an expression as a color."));
	} else {
		text_type->set_text("#");
		text_type->set_button_icon(nullptr);
		text_type->set_disabled(false);
		hex_label->set_text(ETR("Hex"));
		c_text->set_text(color.to_html(alpha_shown));
		c_text->set_tooltip_text(ETR("Enter a hex code (\"#ff0000\") or named color (\"red\")."));
	}
}

// The left half of the sample, where the old color is shown.
Rect2 ColorPicker::_get_old_sample_rect() const {
	return Rect2(Point2(), Size2(sample->get_size().width * 0.5, sample->get_size().height * 0.95));
}

void ColorPicker::_restore_old_color() {
	if (!old_color.is_equal_approx(color)) {
		play_theme_sound(theme_cache.pressed_sound);
	}
	set_pick_color(old_color);
}

void ColorPicker::_sample_input(const Ref<InputEvent> &in_event) {
	if (!display_old_color) {
		return;
	}

	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid() && button->is_pressed() && button->get_button_index() == MouseButton::LEFT && _get_old_sample_rect().has_point(button->get_position())) {
		_restore_old_color();
		sample->set_focus_mode(FOCUS_NONE);
		emit_signal(CACHED_NAME("color_changed"), color);
	}

	if (in_event->is_action_pressed(CACHED_NAME("ui_accept"), false, true)) {
		_restore_old_color();
		emit_signal(CACHED_NAME("color_changed"), color);
	}
}

// Draws a color over a checkerboard that shows through when it is transparent.
void ColorPicker::_draw_sample_rect(const Rect2 &in_rect, const Color &in_color) {
	if (in_color.a < 1.0) {
		sample->draw_texture_rect(theme_cache.sample_bg, in_rect, true);
	}
	sample->draw_rect(in_rect, in_color);
}

void ColorPicker::_draw_old_sample(const Rect2 &in_rect) {
	_draw_sample_rect(in_rect, old_color);

	if (!old_color.is_equal_approx(color)) {
		// A revert icon in black or white, whichever shows against the old color.
		const bool is_dark = Math::lerp(0.75f, old_color.get_luminance(), old_color.a) < 0.455;
		sample->draw_texture(theme_cache.sample_revert, in_rect.size * 0.5 - theme_cache.sample_revert->get_size() * 0.5, is_dark ? Color(1, 1, 1) : Color(0.01, 0.01, 0.01));
		sample->set_focus_mode(FOCUS_ALL);
	} else {
		sample->set_focus_mode(FOCUS_NONE);
	}

	if (is_color_overbright(old_color)) {
		sample->draw_texture(theme_cache.overbright_indicator, Point2());
	}
}

// Shows the current color. With an old color to compare, it takes the right
// half and the old one takes the left.
void ColorPicker::_sample_draw() {
	const Size2 size = sample->get_size();
	Rect2 current_rect(Point2(), Size2(size.width, size.height * 0.95));
	if (display_old_color) {
		current_rect = Rect2(Point2(size.width * 0.5, 0), Size2(size.width * 0.5, size.height * 0.95));
		_draw_old_sample(_get_old_sample_rect());
	}
	_draw_sample_rect(current_rect, color);

	if (display_old_color && !old_color.is_equal_approx(color) && sample->has_focus(true)) {
		theme_cache.sample_focus->draw(sample->get_canvas_item(), _get_old_sample_rect());
	}
	if (is_color_overbright(color)) {
		sample->draw_texture(theme_cache.overbright_indicator, Point2(size.width * 0.5, 0));
	}
}

void ColorPicker::_slider_draw(int in_which) {
	if (colorize_sliders) {
		modes[current_mode]->draw_track(in_which);
	}
}

void ColorPicker::_alpha_slider_draw() {
	if (!colorize_sliders) {
		return;
	}
	HSlider *slider = slider_rows[SLIDER_ALPHA].slider;
	slider->draw_texture_rect(theme_cache.sample_bg, Rect2(Point2(0, 0), Size2(slider->get_size().x, _get_track_height())), true);

	Color transparent = color_normalized;
	transparent.a = 0;
	Color opaque = color_normalized;
	opaque.a = 1;
	ColorMode::draw_gradient(slider, _get_track_height(), { transparent, opaque });
}

// Letting go of a slider or a spin box records the color as recently used.
void ColorPicker::_slider_or_spin_input(const Ref<InputEvent> &in_event) {
	// The release also reached the spin box's text field, which is not a pick.
	if (line_edit_mouse_release) {
		line_edit_mouse_release = false;
		return;
	}
	if (is_left_release(in_event)) {
		add_recent_preset(color);
	}
}

void ColorPicker::_line_edit_input(const Ref<InputEvent> &in_event) {
	if (is_left_release(in_event)) {
		line_edit_mouse_release = true;
	}
}

void ColorPicker::_apply_preset(const Color &in_color) {
	set_pick_color(in_color);
	add_recent_preset(color);
	emit_signal(CACHED_NAME("color_changed"), in_color);
}

void ColorPicker::_preset_input(const Ref<InputEvent> &in_event, const Color &in_color) {
	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid() && button->is_pressed()) {
		if (button->get_button_index() == MouseButton::LEFT) {
			_apply_preset(in_color);
		} else if (button->get_button_index() == MouseButton::RIGHT && can_add_swatches) {
			erase_preset(in_color);
			play_theme_sound(theme_cache.pressed_sound);
			emit_signal(CACHED_NAME("preset_removed"), in_color);
		}
	}

	if (in_event->is_action_pressed(CACHED_NAME("ui_accept"), false, true)) {
		_apply_preset(in_color);
	} else if (in_event->is_action_pressed(CACHED_NAME("ui_colorpicker_delete_preset"), false, true) && can_add_swatches) {
		erase_preset(in_color);
		emit_signal(CACHED_NAME("preset_removed"), in_color);
	}
}

void ColorPicker::_recent_preset_pressed(bool in_pressed, ColorPresetButton *in_preset) {
	if (!in_pressed) {
		return;
	}
	const Color chosen = in_preset->get_preset_color();
	// Setting an equal color again would recompute its intensity.
	if (color != chosen) {
		set_pick_color(chosen);
	}

	// An erased color can keep its swatch, so the list may not hold it.
	List<Color>::Element *recent = recent_presets.find(chosen);
	if (recent) {
		recent_presets.move_to_back(recent);
	}
	List<Color>::Element *cached = recent_preset_cache.find(chosen);
	if (cached) {
		recent_preset_cache.move_to_back(cached);
	}

	recent_preset_hbc->move_child(in_preset, 0);
	emit_signal(CACHED_NAME("color_changed"), chosen);
}

void ColorPicker::_text_changed(const String &) {
	text_changed = true;
}

void ColorPicker::_add_preset_pressed() {
	add_preset(color);
	emit_signal(CACHED_NAME("preset_added"), color);
}

void ColorPicker::_pick_button_pressed_native() {
	if (DisplaySystem::get_singleton()->color_picker(member_callable(this, &ColorPicker::_native_cb))) {
		return;
	}
	// The system picker did not open.
	if (_can_capture_screen()) {
		_pick_from_screen();
	} else {
		_pick_from_window();
	}
}

void ColorPicker::_native_cb(bool in_status, const Color &in_color) {
	if (in_status) {
		set_pick_color(in_color);
		emit_signal(CACHED_NAME("color_changed"), color);
	}
}

// The preview beside the cursor: a swatch inside a frame.
void ColorPicker::_build_pick_preview() {
	picker_preview = heap_new(Panel);
	picker_preview->set_mouse_filter(MOUSE_FILTER_IGNORE);
	picker_preview->set_size(Vector2i(55, 72));
	picker_window->add_child(picker_preview);

	picker_preview_color = heap_new(Panel);
	picker_preview_color->set_mouse_filter(MOUSE_FILTER_IGNORE);
	picker_preview->add_child(picker_preview_color);

	picker_preview_style_box.instantiate();
	picker_preview->add_theme_style_override(SCENE_NAME(panel), picker_preview_style_box);
	picker_preview_style_box_color.instantiate();
	picker_preview_color->add_theme_style_override(SCENE_NAME(panel), picker_preview_style_box_color);
}

// A magnifier above the swatch, and the swatch moved below it.
void ColorPicker::_add_zoom_view() {
	picker_preview_color->set_size(Vector2i(51, 15));
	picker_preview_color->set_position(Vector2i(2, 55));

	picker_texture_zoom = heap_new(TextureRect);
	picker_texture_zoom->set_mouse_filter(MOUSE_FILTER_IGNORE);
	picker_texture_zoom->set_custom_minimum_size(Vector2i(51, 51));
	picker_texture_zoom->set_position(Vector2i(2, 2));
	picker_texture_zoom->set_texture_filter(CanvasItem::TEXTURE_FILTER_NEAREST);
	picker_preview->add_child(picker_texture_zoom);
}

void ColorPicker::_show_preview_color(const Color &in_color) {
	picker_preview_style_box_color->set_bg_color(in_color);
	// A frame that contrasts with the color.
	picker_preview_style_box->set_bg_color(in_color.get_luminance() < 0.5 ? Color(1.0f, 1.0f, 1.0f) : Color(0.0f, 0.0f, 0.0f));
}

// A small window that follows the cursor and reads the pixel under it.
void ColorPicker::_build_screen_picker() {
	picker_window = heap_new(Popup);
	// A magnifier needs the window to be left out of screen captures.
	const bool can_zoom = DisplaySystem::get_singleton()->has_feature(DisplaySystemEnums::FEATURE_SCREEN_EXCLUDE_FROM_CAPTURE);
	if (can_zoom) {
		picker_window->set_size(Vector2i(55, 72));
		picker_window->set_flag(Window::FLAG_EXCLUDE_FROM_CAPTURE, true);
	} else {
		picker_window->set_size(Vector2i(28, 28));
	}
	picker_window->connect(SCENE_NAME(visibility_changed), member_callable(this, &ColorPicker::_pick_finished));
	picker_window->connect(SCENE_NAME(window_input), member_callable(this, &ColorPicker::_screen_picker_input));

	_build_pick_preview();
	if (can_zoom) {
		_add_zoom_view();
	} else {
		picker_preview_color->set_size(Vector2i(24, 24));
		picker_preview_color->set_position(Vector2i(2, 2));
	}

	add_child(picker_window, false, INTERNAL_MODE_FRONT);
}

void ColorPicker::_pick_from_screen() {
	is_picking_color = true;
	pre_picking_color = color;

	if (!picker_window) {
		_build_screen_picker();
	}
	set_internal_frame_enabled(true);
	picker_window->popup();
}

void ColorPicker::_follow_mouse_while_picking() {
	DisplaySystem *display = DisplaySystem::get_singleton();
	const Vector2 mouse = display->mouse_get_position();
	const Color under_mouse = display->screen_get_pixel(mouse);
	_show_preview_color(under_mouse);

	if (display->has_feature(DisplaySystemEnums::FEATURE_SCREEN_EXCLUDE_FROM_CAPTURE)) {
		const Ref<Image> around = display->screen_get_image_rect(zoom_region(mouse));
		picker_window->set_position(mouse - Vector2(28, 28));
		picker_texture_zoom->set_texture(ImageTexture::create_from_image(around));
	} else {
		// Without a magnifier the window must stay clear of the pixel it reads,
		// and on the screen.
		const Size2i screen_size = display->screen_get_size(DisplaySystemEnums::SCREEN_WITH_MOUSE_FOCUS);
		const Vector2i screen_position = display->screen_get_position(DisplaySystemEnums::SCREEN_WITH_MOUSE_FOCUS);
		const float x = mouse.x < screen_position.x + screen_size.width - 51 ? 8 : -36;
		const float y = mouse.y < screen_position.y + screen_size.height - 51 ? 8 : -36;
		picker_window->set_position(mouse + Vector2(x, y));
	}

	set_pick_color(under_mouse);
}

// Holding a gamepad direction moves the shape cursor again and again.
void ColorPicker::_repeat_gamepad_direction() {
	const Input *input = Input::get_singleton();
	if (input->is_action_just_released("ui_left") || input->is_action_just_released("ui_right") || input->is_action_just_released("ui_up") || input->is_action_just_released("ui_down")) {
		gamepad_repeat_timer = GAMEPAD_REPEAT_DELAY;
		accept_event();
		set_internal_frame_enabled(false);
		return;
	}
	if (current_shape == SHAPE_NONE) {
		return;
	}

	gamepad_repeat_timer -= get_frame_delta();
	if (gamepad_repeat_timer <= 0) {
		gamepad_repeat_timer = GAMEPAD_REPEAT_INTERVAL + gamepad_repeat_timer;
		// A stick counts as fully pushed or not at all. Smaller values would be
		// lost when the cursor position is rounded.
		shapes[_get_current_shape_index()]->update_cursor(ColorPickerShape::get_held_direction(), true);
		accept_event();
	}
}

// Left click takes the color under the cursor and right click cancels. Other
// buttons pass through to the window below.
void ColorPicker::_screen_picker_input(const Ref<InputEvent> &in_event) {
	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_null()) {
		return;
	}
	if (button->get_button_index() == MouseButton::LEFT) {
		if (button->is_pressed()) {
			picker_window->hide();
			_pick_finished();
		}
	} else if (button->get_button_index() == MouseButton::RIGHT) {
		set_pick_color(pre_picking_color);
		is_picking_color = false;
		set_internal_frame_enabled(false);
		picker_window->hide();
	} else {
		_forward_to_window_below(in_event);
	}
}

void ColorPicker::_forward_to_window_below(const Ref<InputEvent> &in_event) {
	for (Window *host_window = picker_window->get_parent_visible_window(); host_window; host_window = host_window->get_parent_visible_window()) {
		const Point2i mouse = host_window->get_mouse_position();
		const Size2i size = host_window->get_size();
		if (mouse.x >= 0 && mouse.y >= 0 && mouse.x <= size.x && mouse.y <= size.y) {
			Ref<InputEventMouseButton> forwarded = in_event->duplicate();
			forwarded->set_position(mouse);
			forwarded->set_global_position(mouse);
			host_window->push_input(forwarded, true);
			return;
		}
	}
}

void ColorPicker::_pick_finished() {
	if (picker_window->is_visible()) {
		return;
	}

	if (Input::get_singleton()->is_action_just_pressed(CACHED_NAME("ui_cancel"))) {
		set_pick_color(pre_picking_color);
	} else {
		emit_signal(CACHED_NAME("color_changed"), color);
	}
	is_picking_color = false;
	set_internal_frame_enabled(false);
	picker_window->hide();
}

void ColorPicker::_block_input_on_popup_show() {
	set_viewport_input_blocked(this, true);
}

void ColorPicker::_enable_input_on_popup_hide() {
	set_viewport_input_blocked(this, false);
}

// A window that covers the screen or the parent window with a snapshot of it,
// for systems that cannot read the screen.
void ColorPicker::_build_window_picker() {
	picker_window = heap_new(Popup);
	picker_window->hide();
	picker_window->set_transient(true);
	add_child(picker_window, false, INTERNAL_MODE_FRONT);

	picker_texture_rect = heap_new(TextureRect);
	picker_texture_rect->set_anchors_preset(Control::PRESET_FULL_RECT);
	picker_texture_rect->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	picker_texture_rect->set_default_cursor_shape(Control::CURSOR_CROSS);
	picker_window->add_child(picker_texture_rect);
	picker_texture_rect->connect(SCENE_NAME(gui_input), member_callable(this, &ColorPicker::_picker_texture_input));

	_build_pick_preview();
	_add_zoom_view();
}

void ColorPicker::_show_zoom(const Ref<Texture2D> &in_source, const Vector2 &in_center) {
	Ref<AtlasTexture> magnified;
	magnified.instantiate();
	magnified->set_atlas(in_source);
	magnified->set_region(zoom_region(in_center));
	picker_texture_zoom->set_texture(magnified);
}

// The picker is drawn inside another viewport, so snapshot that viewport.
Rect2i ColorPicker::_capture_embedder() {
	const Ref<ImageTexture> snapshot = ImageTexture::create_from_image(picker_window->get_embedder()->get_texture()->get_image());
	const Rect2i screen_rect = picker_window->get_embedder()->get_visible_rect();
	picker_window->set_position(Point2i());
	picker_texture_rect->set_texture(snapshot);

	Vector2 mouse = picker_window->get_mouse_position();
	picker_preview->set_position(mouse - Vector2(28, 28));
	const Vector2 scale = screen_rect.size / snapshot->get_image()->get_size();
	mouse /= scale;
	_show_zoom(snapshot, mouse);
	return screen_rect;
}

// Pastes every window of the application into one image. Windows are pasted in
// list order, so one that is behind may end up on top.
Rect2i ColorPicker::_capture_windows() {
	const Rect2i screen_rect = picker_window->get_parent_rect();
	picker_window->set_position(screen_rect.position);

	const Ref<Image> composite = Image::create_empty(screen_rect.size.x, screen_rect.size.y, false, Image::FORMAT_RGB8);
	const Vector<DisplaySystemEnums::WindowID> window_ids = DisplaySystem::get_singleton()->get_window_list();
	for (const DisplaySystemEnums::WindowID &window_id : window_ids) {
		const Window *host_window = Window::get_from_id(window_id);
		if (!host_window) {
			continue;
		}
		const Ref<Image> image = host_window->get_texture()->get_image();
		if (image.is_null() || image->is_empty()) {
			continue;
		}
		image->convert(Image::FORMAT_RGB8);
		composite->blit_rect(image, Rect2i(Point2i(0, 0), image->get_size()), host_window->get_position());
	}

	const Ref<ImageTexture> snapshot = ImageTexture::create_from_image(composite);
	picker_texture_rect->set_texture(snapshot);

	const Vector2 mouse = screen_rect.position - DisplaySystem::get_singleton()->mouse_get_position();
	picker_preview->set_position(mouse - Vector2(28, 28));
	_show_zoom(snapshot, mouse);
	return screen_rect;
}

void ColorPicker::_pick_from_window() {
	if (!is_inside_stage()) {
		return;
	}
	pre_picking_color = color;

	if (!picker_window) {
		_build_window_picker();
	}
	const Rect2i screen_rect = picker_window->is_embedded() ? _capture_embedder() : _capture_windows();
	picker_window->set_size(screen_rect.size);
	picker_window->popup();
}

void ColorPicker::_picker_texture_input(const Ref<InputEvent> &in_event) {
	if (!is_inside_stage()) {
		return;
	}

	if (is_left_release(in_event)) {
		set_pick_color(picker_color);
		emit_signal(CACHED_NAME("color_changed"), color);
		picker_window->hide();
	}

	const Ref<InputEventMouseMotion> motion = in_event;
	if (motion.is_null()) {
		return;
	}
	const Ref<Image> image = picker_texture_rect->get_texture()->get_image();
	if (image.is_null() || image->is_empty()) {
		return;
	}
	Vector2 pixel = motion->get_position();
	picker_preview->set_position(pixel - Vector2(28, 28));
	const Vector2 scale = picker_texture_rect->get_size() / image->get_size();
	pixel /= scale;
	picker_color = image->get_pixel(pixel.x, pixel.y);
	_show_preview_color(picker_color);

	const Ref<AtlasTexture> magnified = picker_texture_zoom->get_texture();
	if (magnified.is_valid()) {
		magnified->set_region(zoom_region(pixel));
	}
}

void ColorPicker::_html_focus_exit() {
	// The field's own context menu takes focus without ending the edit.
	if (c_text->is_menu_visible()) {
		return;
	}

	if (is_visible_in_stage()) {
		_html_submitted(c_text->get_text());
	} else {
		_update_text_value();
	}
}

void ColorPicker::set_can_add_swatches(bool in_enabled) {
	if (can_add_swatches == in_enabled) {
		return;
	}
	can_add_swatches = in_enabled;
	btn_add_preset->set_disabled(!in_enabled);
	btn_add_preset->set_focus_mode(in_enabled ? FOCUS_ALL : FOCUS_NONE);
}

bool ColorPicker::are_swatches_enabled() const {
	return can_add_swatches;
}

void ColorPicker::set_presets_visible(bool in_visible) {
	if (presets_visible == in_visible) {
		return;
	}
	presets_visible = in_visible;
	swatches_vbc->set_visible(in_visible);
}

bool ColorPicker::are_presets_visible() const {
	return presets_visible;
}

void ColorPicker::set_modes_visible(bool in_visible) {
	if (color_modes_visible == in_visible) {
		return;
	}
	color_modes_visible = in_visible;
	mode_hbc->set_visible(in_visible);
}

bool ColorPicker::are_modes_visible() const {
	return color_modes_visible;
}

// Reading the screen needs a permission on macOS. The hint asks for it.
void ColorPicker::_update_permission_hint() {
#ifdef MACOS_ENABLED
	perm_hb->set_visible(sampler_visible && !OS::get_singleton()->get_granted_permissions().has("macos.permission.RECORD_SCREEN"));
#endif
}

void ColorPicker::_on_visibility_changed() {
	if (is_visible_in_stage()) {
		_update_permission_hint();
	}
}

void ColorPicker::set_sampler_visible(bool in_visible) {
	if (sampler_visible == in_visible) {
		return;
	}
	sampler_visible = in_visible;
	sample_hbc->set_visible(in_visible);
	_update_permission_hint();
}

bool ColorPicker::is_sampler_visible() const {
	return sampler_visible;
}

void ColorPicker::set_sliders_visible(bool in_visible) {
	if (sliders_visible == in_visible) {
		return;
	}
	sliders_visible = in_visible;
	slider_gc->set_visible(in_visible);
}

bool ColorPicker::are_sliders_visible() const {
	return sliders_visible;
}

void ColorPicker::set_hex_visible(bool in_visible) {
	if (hex_visible == in_visible) {
		return;
	}
	hex_visible = in_visible;
	hex_hbc->set_visible(in_visible);
}

bool ColorPicker::is_hex_visible() const {
	return hex_visible;
}

void ColorPicker::_add_menu_option(const StringName &in_icon, const String &in_label, MenuOption in_option, const String &in_tooltip) {
	options_menu->add_icon_item(get_theme_icon(in_icon, CACHED_NAME("FileDialog")), in_label, static_cast<int>(in_option));
	options_menu->set_item_tooltip(-1, in_tooltip);
}

// Rebuilt on every opening, because what can be done depends on the swatches.
void ColorPicker::_fill_options_menu() {
	options_menu->clear();
	options_menu->reset_size();

	_add_menu_option(CACHED_NAME("save"), ETR("Save"), MenuOption::MENU_SAVE, ETR("Save the current color palette to reuse later."));
	options_menu->set_item_disabled(-1, presets.is_empty());
	_add_menu_option(CACHED_NAME("save"), ETR("Save As"), MenuOption::MENU_SAVE_AS, ETR("Save the current color palette as a new to reuse later."));
	options_menu->set_item_disabled(-1, palette_path.is_empty());
	_add_menu_option(CACHED_NAME("load"), ETR("Load"), MenuOption::MENU_LOAD, ETR("Load existing color palette."));
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint()) {
		_add_menu_option(CACHED_NAME("load"), TTRC("Quick Load"), MenuOption::MENU_QUICKLOAD, TTRC("Load existing color palette."));
	}
#endif // TOOLS_ENABLED
	_add_menu_option(CACHED_NAME("clear"), ETR("Clear"), MenuOption::MENU_CLEAR, ETR("Clear the currently loaded color palettes in the picker."));
	options_menu->set_item_disabled(-1, presets.is_empty());
}

void ColorPicker::_clear_palette() {
	const PackedColorArray colors = get_presets();
	for (const Color &saved : colors) {
		erase_preset(saved);
	}

	palette_name->set_text("");
	palette_name->set_tooltip_text("");
	palette_path = String();
	btn_preset->set_pressed(false);

	_store_setting("palette_name", palette_name->get_text());
	_store_setting("palette_path", palette_path);
	_store_setting("palette_edited", false);
}

void ColorPicker::_options_menu_pressed(int in_which) {
	_ensure_file_dialog();

	switch (static_cast<MenuOption>(in_which)) {
		case MenuOption::MENU_SAVE:
			_save_palette();
			break;
		case MenuOption::MENU_SAVE_AS:
			_save_palette_as();
			break;
		case MenuOption::MENU_LOAD:
			_load_palette();
			break;
#ifdef TOOLS_ENABLED
		case MenuOption::MENU_QUICKLOAD:
			// The editor's quick open dialog answers through this picker.
			if (quick_open_callback.is_valid()) {
				file_dialog->set_file_mode(FileDialog::FILE_MODE_OPEN_FILE);
				quick_open_callback.call_deferred();
			}
			break;
#endif // TOOLS_ENABLED
		case MenuOption::MENU_CLEAR:
			_clear_palette();
			break;
		default:
			break;
	}
}

void ColorPicker::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_pick_color", "color"), &ColorPicker::set_pick_color);
	ClassRegistry::bind_method(D_METHOD("get_pick_color"), &ColorPicker::get_pick_color);
	ClassRegistry::bind_method(D_METHOD("set_deferred_mode", "mode"), &ColorPicker::set_deferred_mode);
	ClassRegistry::bind_method(D_METHOD("is_deferred_mode"), &ColorPicker::is_deferred_mode);
	ClassRegistry::bind_method(D_METHOD("set_color_mode", "color_mode"), &ColorPicker::set_color_mode);
	ClassRegistry::bind_method(D_METHOD("get_color_mode"), &ColorPicker::get_color_mode);
	ClassRegistry::bind_method(D_METHOD("set_edit_alpha", "show"), &ColorPicker::set_edit_alpha);
	ClassRegistry::bind_method(D_METHOD("is_editing_alpha"), &ColorPicker::is_editing_alpha);
	ClassRegistry::bind_method(D_METHOD("set_edit_intensity", "show"), &ColorPicker::set_edit_intensity);
	ClassRegistry::bind_method(D_METHOD("is_editing_intensity"), &ColorPicker::is_editing_intensity);
	ClassRegistry::bind_method(D_METHOD("set_can_add_swatches", "enabled"), &ColorPicker::set_can_add_swatches);
	ClassRegistry::bind_method(D_METHOD("are_swatches_enabled"), &ColorPicker::are_swatches_enabled);
	ClassRegistry::bind_method(D_METHOD("set_presets_visible", "visible"), &ColorPicker::set_presets_visible);
	ClassRegistry::bind_method(D_METHOD("are_presets_visible"), &ColorPicker::are_presets_visible);
	ClassRegistry::bind_method(D_METHOD("set_modes_visible", "visible"), &ColorPicker::set_modes_visible);
	ClassRegistry::bind_method(D_METHOD("are_modes_visible"), &ColorPicker::are_modes_visible);
	ClassRegistry::bind_method(D_METHOD("set_sampler_visible", "visible"), &ColorPicker::set_sampler_visible);
	ClassRegistry::bind_method(D_METHOD("is_sampler_visible"), &ColorPicker::is_sampler_visible);
	ClassRegistry::bind_method(D_METHOD("set_sliders_visible", "visible"), &ColorPicker::set_sliders_visible);
	ClassRegistry::bind_method(D_METHOD("are_sliders_visible"), &ColorPicker::are_sliders_visible);
	ClassRegistry::bind_method(D_METHOD("set_hex_visible", "visible"), &ColorPicker::set_hex_visible);
	ClassRegistry::bind_method(D_METHOD("is_hex_visible"), &ColorPicker::is_hex_visible);
	ClassRegistry::bind_method(D_METHOD("add_preset", "color"), &ColorPicker::add_preset);
	ClassRegistry::bind_method(D_METHOD("erase_preset", "color"), &ColorPicker::erase_preset);
	ClassRegistry::bind_method(D_METHOD("get_presets"), &ColorPicker::get_presets);
	ClassRegistry::bind_method(D_METHOD("add_recent_preset", "color"), &ColorPicker::add_recent_preset);
	ClassRegistry::bind_method(D_METHOD("erase_recent_preset", "color"), &ColorPicker::erase_recent_preset);
	ClassRegistry::bind_method(D_METHOD("get_recent_presets"), &ColorPicker::get_recent_presets);
	ClassRegistry::bind_method(D_METHOD("set_picker_shape", "shape"), &ColorPicker::set_picker_shape);
	ClassRegistry::bind_method(D_METHOD("get_picker_shape"), &ColorPicker::get_picker_shape);

	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "color"), "set_pick_color", "get_pick_color");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "edit_alpha"), "set_edit_alpha", "is_editing_alpha");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "edit_intensity"), "set_edit_intensity", "is_editing_intensity");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "color_mode", PROPERTY_HINT_ENUM, "RGB,HSV,LINEAR,OKHSL"), "set_color_mode", "get_color_mode");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "deferred_mode"), "set_deferred_mode", "is_deferred_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "picker_shape", PROPERTY_HINT_ENUM, "HSV Rectangle,HSV Rectangle Wheel,VHS Circle,OKHSL Circle,OK HS Rectangle:5,OK HL Rectangle,None:4"), "set_picker_shape", "get_picker_shape");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "can_add_swatches"), "set_can_add_swatches", "are_swatches_enabled");
	ADD_GROUP("Customization", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "sampler_visible"), "set_sampler_visible", "is_sampler_visible");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "color_modes_visible"), "set_modes_visible", "are_modes_visible");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "sliders_visible"), "set_sliders_visible", "are_sliders_visible");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "hex_visible"), "set_hex_visible", "is_hex_visible");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "presets_visible"), "set_presets_visible", "are_presets_visible");

	ADD_SIGNAL(MethodInfo("color_changed", PropertyInfo(Variant::COLOR, "color")));
	ADD_SIGNAL(MethodInfo("preset_added", PropertyInfo(Variant::COLOR, "color")));
	ADD_SIGNAL(MethodInfo("preset_removed", PropertyInfo(Variant::COLOR, "color")));

	BIND_ENUM_VALUE(MODE_RGB);
	BIND_ENUM_VALUE(MODE_HSV);
	BIND_ENUM_VALUE(MODE_LINEAR);
	BIND_ENUM_VALUE(MODE_OKHSL);

	BIND_ENUM_VALUE(SHAPE_HSV_RECTANGLE);
	BIND_ENUM_VALUE(SHAPE_HSV_WHEEL);
	BIND_ENUM_VALUE(SHAPE_VHS_CIRCLE);
	BIND_ENUM_VALUE(SHAPE_OKHSL_CIRCLE);
	BIND_ENUM_VALUE(SHAPE_NONE);
	BIND_ENUM_VALUE(SHAPE_OK_HS_RECTANGLE);
	BIND_ENUM_VALUE(SHAPE_OK_HL_RECTANGLE);

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_CONSTANT, ColorPicker, content_margin, "margin");
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, ColorPicker, label_width);

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, ColorPicker, sv_width);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, ColorPicker, sv_height);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, ColorPicker, h_width);

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, ColorPicker, center_slider_grabbers);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, ColorPicker, sample_focus);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, ColorPicker, picker_focus_rectangle);
	BIND_THEME_ITEM(Theme::DATA_TYPE_STYLEBOX, ColorPicker, picker_focus_circle);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, ColorPicker, focused_not_editing_cursor_color);

	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, ColorPicker, menu_option);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, ColorPicker, screen_picker);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, ColorPicker, expanded_arrow);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, ColorPicker, folded_arrow);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, ColorPicker, add_preset);

	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, ColorPicker, shape_rect);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, ColorPicker, shape_rect_wheel);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, ColorPicker, shape_circle);

	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, ColorPicker, bar_arrow);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, ColorPicker, sample_bg);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, ColorPicker, sample_revert);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, ColorPicker, overbright_indicator);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, ColorPicker, picker_cursor);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, ColorPicker, picker_cursor_bg);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, ColorPicker, color_hue);

	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, ColorPicker, color_script);
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, ColorPicker, color_copy);

	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_STYLEBOX, ColorPicker, mode_button_normal, "tab_unselected", "TabContainer");
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_STYLEBOX, ColorPicker, mode_button_pressed, "tab_selected", "TabContainer");
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_STYLEBOX, ColorPicker, mode_button_hover, "tab_selected", "TabContainer");
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_STYLEBOX, ColorPicker, mode_button_hover_pressed, "tab_selected", "TabContainer");

	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_SOUND, ColorPicker, pressed_sound, "pressed_sound", "BaseButton");
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_SOUND, ColorPicker, drag_started_sound, "drag_started_sound", "Slider");
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_SOUND, ColorPicker, drag_ended_sound, "drag_ended_sound", "Slider");

	ADD_CLASS_DEPENDENCY("LineEdit");
	ADD_CLASS_DEPENDENCY("MenuButton");
	ADD_CLASS_DEPENDENCY("PopupMenu");
}

MenuButton *ColorPicker::_add_menu_button(Control *in_parent) {
	MenuButton *button = heap_new(MenuButton);
	button->set_flat(false);
	button->set_theme_type_variation("FlatMenuButton");
	in_parent->add_child(button);
	button->set_focus_mode(FOCUS_ALL);
	return button;
}

void ColorPicker::_block_input_while_open(PopupMenu *in_popup) {
	in_popup->connect("about_to_popup", member_callable(this, &ColorPicker::_block_input_on_popup_show));
	in_popup->connect(CACHED_NAME("popup_hide"), member_callable(this, &ColorPicker::_enable_input_on_popup_hide));
}

// The pick button, the color sample and the shape menu.
void ColorPicker::_build_sample_row(VBoxContainer *in_column) {
	sample_hbc = heap_new(HBoxContainer);
	in_column->add_child(sample_hbc);

	btn_pick = heap_new(Button);
	btn_pick->set_icon_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	btn_pick->set_accessibility_name(ETR("Pick"));
	sample_hbc->add_child(btn_pick);

	sample = heap_new(TextureRect);
	sample_hbc->add_child(sample);
	sample->set_h_size_flags(SIZE_EXPAND_FILL);
	sample->connect(SCENE_NAME(gui_input), member_callable(this, &ColorPicker::_sample_input));
	sample->connect(SCENE_NAME(draw), member_callable(this, &ColorPicker::_sample_draw));

	btn_shape = _add_menu_button(sample_hbc);
	btn_shape->set_toggle_mode(true);
	btn_shape->set_tooltip_text(ETR("Select a picker shape."));
	btn_shape->set_icon_alignment(HORIZONTAL_ALIGNMENT_CENTER);
}

void ColorPicker::_build_shapes() {
	shapes.push_back(heap_new(ColorPickerShapeRectangle(this)));
	shapes.push_back(heap_new(ColorPickerShapeWheel(this)));
	shapes.push_back(heap_new(ColorPickerShapeVHSCircle(this)));
	shapes.push_back(heap_new(ColorPickerShapeOKHSLCircle(this)));
	shapes.push_back(heap_new(ColorPickerShapeOKHSRectangle(this)));
	shapes.push_back(heap_new(ColorPickerShapeOKHLRectangle(this)));

	shape_popup = btn_shape->get_popup();
	for (uint32_t i = 0; i < shapes.size(); i++) {
		shape_popup->add_radio_check_item(shapes[i]->get_name(), index_to_shape(i));
	}
	shape_popup->set_item_checked(_get_current_shape_index(), true);
	shape_popup->connect(SCENE_NAME(id_pressed), member_callable(this, &ColorPicker::set_picker_shape));
	_block_input_while_open(shape_popup);
}

// A button for each of the first modes, and a menu that lists them all.
void ColorPicker::_build_mode_row(VBoxContainer *in_column) {
	modes.push_back(heap_new(ColorModeRGB(this)));
	modes.push_back(heap_new(ColorModeHSV(this)));
	modes.push_back(heap_new(ColorModeLinear(this)));
	modes.push_back(heap_new(ColorModeOKHSL(this)));

	mode_hbc = heap_new(HBoxContainer);
	in_column->add_child(mode_hbc);
	mode_group.instantiate();
	for (int i = 0; i < MODE_BUTTON_COUNT; i++) {
		Button *button = heap_new(Button);
		mode_btns[i] = button;
		mode_hbc->add_child(button);
		button->set_focus_mode(FOCUS_ALL);
		button->set_h_size_flags(SIZE_EXPAND_FILL);
		button->set_toggle_mode(true);
		button->set_text(modes[i]->get_name());
		button->set_button_group(mode_group);
		button->connect(SCENE_NAME(pressed), member_callable(this, &ColorPicker::set_color_mode).bind(ColorModeType(i)));
	}
	mode_btns[0]->set_pressed(true);

	btn_mode = _add_menu_button(mode_hbc);
	btn_mode->set_toggle_mode(true);
	btn_mode->set_accessibility_name(ETR("Select a picker mode."));
	btn_mode->set_tooltip_text(ETR("Select a picker mode."));
	btn_mode->set_icon_alignment(HORIZONTAL_ALIGNMENT_CENTER);

	mode_popup = btn_mode->get_popup();
	for (uint32_t i = 0; i < modes.size(); i++) {
		mode_popup->add_radio_check_item(modes[i]->get_name(), i);
	}
	mode_popup->add_separator();
	mode_popup->add_check_item(ETR("Colorized Sliders"), MODE_MAX);
	mode_popup->set_item_checked(current_mode, true);
	mode_popup->set_item_checked(MODE_MAX + 1, true);
	mode_popup->connect(SCENE_NAME(id_pressed), member_callable(this, &ColorPicker::_mode_menu_pressed));
	_block_input_while_open(mode_popup);
}

void ColorPicker::_connect_slider_row(int in_index) {
	const SliderRow &row = slider_rows[in_index];

	LineEdit *line = row.spin_box->get_line_edit();
	line->connect(SCENE_NAME(text_changed), member_callable(this, &ColorPicker::_text_changed));
	line->connect(SCENE_NAME(gui_input), member_callable(this, &ColorPicker::_line_edit_input));
	line->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	row.spin_box->connect(SCENE_NAME(gui_input), member_callable(this, &ColorPicker::_slider_or_spin_input));

	row.slider->set_h_size_flags(SIZE_EXPAND_FILL);
	row.slider->connect("drag_started", member_callable(this, &ColorPicker::_slider_drag_started));
	row.slider->connect(SCENE_NAME(value_changed), member_callable(this, &ColorPicker::_slider_moved).unbind(1));
	row.slider->connect("drag_ended", member_callable(this, &ColorPicker::_slider_drag_ended).unbind(1));
	if (in_index < MODE_SLIDER_COUNT) {
		row.slider->connect(SCENE_NAME(draw), member_callable(this, &ColorPicker::_slider_draw).bind(in_index));
	} else if (in_index == SLIDER_ALPHA) {
		row.slider->connect(SCENE_NAME(draw), member_callable(this, &ColorPicker::_alpha_slider_draw));
	}
	row.slider->connect(SCENE_NAME(gui_input), member_callable(this, &ColorPicker::_slider_or_spin_input));
}

void ColorPicker::_add_slider_row(int in_index) {
	SliderRow &row = slider_rows[in_index];

	row.label = heap_new(Label);
	row.label->set_v_size_flags(SIZE_SHRINK_CENTER);
	row.label->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	slider_gc->add_child(row.label);

	row.slider = heap_new(HSlider);
	row.slider->set_v_size_flags(SIZE_SHRINK_CENTER);
	row.slider->set_focus_mode(FOCUS_ACCESSIBILITY);
	slider_gc->add_child(row.slider);

	// The slider and the spin box share one value.
	row.spin_box = heap_new(SpinBox);
	row.slider->share(row.spin_box);
	row.spin_box->set_select_all_on_focus(true);
	slider_gc->add_child(row.spin_box);

	_connect_slider_row(in_index);
}

void ColorPicker::_build_slider_grid(VBoxContainer *in_column) {
	slider_gc = heap_new(GridContainer);
	in_column->add_child(slider_gc);
	slider_gc->set_h_size_flags(SIZE_EXPAND_FILL);
	slider_gc->set_columns(3);
	for (int i = 0; i < SLIDER_MAX; i++) {
		_add_slider_row(i);
	}

	// Intensity runs both ways from zero and can be typed past the slider's end.
	const SliderRow &row = slider_rows[SLIDER_INTENSITY];
	row.slider->set_min(-10);
	row.slider->set_max(10);
	row.slider->set_step(0.001);
	row.spin_box->set_allow_greater(true);
	row.spin_box->set_custom_arrow_step(1);
	row.spin_box->set_custom_arrow_round(true);
}

void ColorPicker::_set_up_text_type_button() {
#ifdef TOOLS_ENABLED
	// Only the editor can switch the field to expressions.
	if (Engine::get_singleton()->is_editor_hint()) {
		text_type->set_tooltip_text(TTRC("Switch between hexadecimal and code values."));
		text_type->connect(SCENE_NAME(pressed), member_callable(this, &ColorPicker::_text_type_toggled));
		return;
	}
#endif // TOOLS_ENABLED
	text_type->set_accessibility_name(ETR("Hexadecimal Values"));
	text_type->set_flat(true);
}

void ColorPicker::_build_hex_row(VBoxContainer *in_column) {
	hex_hbc = heap_new(HBoxContainer);
	hex_hbc->set_alignment(ALIGNMENT_BEGIN);
	in_column->add_child(hex_hbc);
	hex_label = heap_new(Label(ETR("Hex")));
	hex_hbc->add_child(hex_label);

	text_type = heap_new(Button);
	hex_hbc->add_child(text_type);
	text_type->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	text_type->set_tooltip_auto_translate_mode(AUTO_TRANSLATE_MODE_ALWAYS);
	text_type->set_text("#");
	_set_up_text_type_button();

	c_text = heap_new(LineEdit);
	hex_hbc->add_child(c_text);
	c_text->set_h_size_flags(SIZE_EXPAND_FILL);
	c_text->set_select_all_on_focus(true);
	c_text->set_accessibility_name(ETR("Hex code or named color"));
	c_text->set_tooltip_text(ETR("Enter a hex code (\"#ff0000\") or named color (\"red\")."));
	c_text->set_placeholder(ETR("Hex code or named color"));
	c_text->connect(SCENE_NAME(text_submitted), member_callable(this, &ColorPicker::_html_submitted));
	c_text->connect(SCENE_NAME(text_changed), member_callable(this, &ColorPicker::_text_changed));
	c_text->connect(SCENE_NAME(focus_exited), member_callable(this, &ColorPicker::_html_focus_exit));

	text_copy = heap_new(Button);
	hex_hbc->add_child(text_copy);
	text_copy->set_icon_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	text_copy->set_tooltip_text(ETR("Copy the color value."));
	text_copy->set_accessibility_name(ETR("Copy Color"));
	text_copy->connect(SCENE_NAME(pressed), member_callable(this, &ColorPicker::_text_copy_pressed));
}

// The saved colors with their header, menu and palette name.
void ColorPicker::_build_swatches() {
	preset_container = heap_new(GridContainer);
	preset_container->set_h_size_flags(SIZE_EXPAND_FILL);
	preset_container->set_columns(PRESET_COLUMN_COUNT);
	preset_container->hide();
	preset_group.instantiate();

	HBoxContainer *header = heap_new(HBoxContainer);
	header->set_h_size_flags(SIZE_EXPAND_FILL);
	swatches_vbc->add_child(header);

	btn_preset = heap_new(Button);
	btn_preset->set_text(ETR("Swatches"));
	btn_preset->set_flat(true);
	btn_preset->set_toggle_mode(true);
	btn_preset->set_focus_mode(FOCUS_ALL);
	btn_preset->set_text_alignment(HORIZONTAL_ALIGNMENT_LEFT);
	btn_preset->set_h_size_flags(SIZE_EXPAND_FILL);
	btn_preset->connect(SCENE_NAME(toggled), member_callable(this, &ColorPicker::_fold_toggled).bind(btn_preset, preset_container));
	header->add_child(btn_preset);

	menu_btn = _add_menu_button(header);
	menu_btn->set_tooltip_text(ETR("Show all options available."));
	menu_btn->connect("about_to_popup", member_callable(this, &ColorPicker::_fill_options_menu));
	options_menu = menu_btn->get_popup();
	options_menu->connect(SCENE_NAME(id_pressed), member_callable(this, &ColorPicker::_options_menu_pressed));
	_block_input_while_open(options_menu);

	palette_name = heap_new(Label);
	palette_name->hide();
	palette_name->set_mouse_filter(MOUSE_FILTER_PASS);
	swatches_vbc->add_child(palette_name);
	swatches_vbc->add_child(preset_container);

	btn_add_preset = heap_new(Button);
	btn_add_preset->set_icon_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	btn_add_preset->set_tooltip_text(ETR("Add current color as a preset."));
	btn_add_preset->connect(SCENE_NAME(pressed), member_callable(this, &ColorPicker::_add_preset_pressed));
	preset_container->add_child(btn_add_preset);
}

void ColorPicker::_build_recent_swatches() {
	recent_preset_hbc = heap_new(HBoxContainer);
	recent_preset_hbc->set_v_size_flags(SIZE_SHRINK_BEGIN);
	recent_preset_hbc->hide();
	recent_preset_group.instantiate();

	btn_recent_preset = heap_new(Button(ETR("Recent Colors")));
	btn_recent_preset->set_flat(true);
	btn_recent_preset->set_toggle_mode(true);
	btn_recent_preset->set_focus_mode(FOCUS_ALL);
	btn_recent_preset->set_text_alignment(HORIZONTAL_ALIGNMENT_LEFT);
	btn_recent_preset->connect(SCENE_NAME(toggled), member_callable(this, &ColorPicker::_fold_toggled).bind(btn_recent_preset, recent_preset_hbc));
	swatches_vbc->add_child(btn_recent_preset);
	swatches_vbc->add_child(recent_preset_hbc);
}

void ColorPicker::_build_permission_hint(VBoxContainer *in_column) {
	perm_hb = heap_new(HBoxContainer);
	perm_hb->set_alignment(BoxContainer::ALIGNMENT_CENTER);

	LinkButton *link = heap_new(LinkButton);
	link->set_text(ETR("Screen Recording permission missing!"));
	link->set_tooltip_text(ETR("Screen Recording permission is required to pick colors from the other application windows.\nClick here to request access..."));
	link->connect(SCENE_NAME(pressed), member_callable(this, &ColorPicker::_req_permission));
	perm_hb->add_child(link);
	in_column->add_child(perm_hb);
	perm_hb->set_visible(false);
}

// The picker is laid out as one column inside a themed margin.
ColorPicker::ColorPicker() {
	internal_margin = heap_new(MarginContainer);
	add_child(internal_margin, false, INTERNAL_MODE_FRONT);
	VBoxContainer *column = heap_new(VBoxContainer);
	internal_margin->add_child(column);

	// Each shape adds its controls here when it is first shown.
	shape_container = heap_new(HBoxContainer);
	shape_container->set_alignment(ALIGNMENT_CENTER);
	column->add_child(shape_container);

	_build_sample_row(column);
	_build_shapes();
	_build_mode_row(column);
	_build_slider_grid(column);
	_build_hex_row(column);
	_update_controls();
	updating = false;

	swatches_vbc = heap_new(VBoxContainer);
	column->add_child(swatches_vbc);
	_build_swatches();
	_build_recent_swatches();
	set_pick_color(Color(1, 1, 1));
	_build_permission_hint(column);
}

void ColorPicker::_req_permission() {
#ifdef MACOS_ENABLED
	OS::get_singleton()->request_permission("macos.permission.RECORD_SCREEN");
#endif
}

ColorPicker::~ColorPicker() {
	for (ColorMode *mode : modes) {
		heap_delete(mode);
	}
	for (ColorPickerShape *shape : shapes) {
		heap_delete(shape);
	}
}

// Accepting closes the popup, keeping the color.
void ColorPickerPopupPanel::_input_from_window(const Ref<InputEvent> &in_event) {
	if (in_event->is_action_pressed(CACHED_NAME("ui_accept"), false, true)) {
		_close_pressed();
	}
	PopupPanel::_input_from_window(in_event);
}

void ColorPickerButton::_about_to_popup() {
	set_viewport_input_blocked(this, true);
	set_pressed(true);
	if (picker) {
		picker->set_old_color(color);
	}
}

void ColorPickerButton::_color_changed(const Color &in_color) {
	color = in_color;
	queue_accessibility_update();
	queue_redraw();
	emit_signal(CACHED_NAME("color_changed"), color);
}

void ColorPickerButton::_modal_closed() {
	if (picker->is_visible_in_stage()) {
		// Escape puts the color back as it was when the popup opened.
		if (Input::get_singleton()->is_action_just_pressed(CACHED_NAME("ui_cancel"))) {
			set_pick_color(picker->get_old_color());
			emit_signal(CACHED_NAME("color_changed"), color);
		}
		emit_signal(CACHED_NAME("popup_closed"));
		set_pressed(false);
	}
	set_viewport_input_blocked(this, false);
}

// The popup opens centered under the button. It opens above only when it does
// not fit below and the button is in the lower half of the viewport.
void ColorPickerButton::_place_popup(const Size2 &in_minimum_size) {
	const float viewport_height = get_viewport_rect().size.y;
	const bool fits_below = get_global_position().y + get_size().y + in_minimum_size.y <= viewport_height;
	const bool in_lower_half = get_global_position().y * 2 + get_size().y > viewport_height;
	const float x = (get_size().x - in_minimum_size.x) / 2;
	const float y = !fits_below && in_lower_half ? -in_minimum_size.y : get_size().y;
	popup->set_position(get_screen_position() + Vector2(x, y));
}

void ColorPickerButton::_focus_picker() {
	if (!picker->is_hex_visible() && picker->get_picker_shape() != ColorPicker::SHAPE_NONE) {
		member_callable(picker, &ColorPicker::set_focus_on_picker_shape).call_deferred();
	} else if (DisplaySystem::get_singleton()->has_hardware_keyboard()) {
		picker->set_focus_on_line_edit();
	}
}

void ColorPickerButton::pressed() {
	_update_picker();

	// A click outside the popup closes it first. If that click was on this
	// button, do not open it again.
	if (popup_was_open) {
		popup_was_open = popup->is_visible();
		return;
	}

	const Size2 minimum_size = popup->get_contents_minimum_size();
	popup->reset_size();
	picker->update_presets();
	picker->update_recent_presets();
	_place_popup(minimum_size);
	popup->popup();
	_focus_picker();
}

void ColorPickerButton::gui_input(const Ref<InputEvent> &in_event) {
	RETURN_IF(in_event.is_null());

	const Ref<InputEventMouseButton> button = in_event;
	const bool left_press = button.is_valid() && button->get_button_index() == MouseButton::LEFT && button->is_pressed();
	const bool accept = in_event->is_action("ui_accept", true) && !in_event->is_echo();
	if (left_press || accept) {
		popup_was_open = popup && popup->is_visible();
	}

	BaseButton::gui_input(in_event);
}

void ColorPickerButton::_draw_color() {
	const Rect2 rect(theme_cache.normal_style->get_offset(), get_size() - theme_cache.normal_style->get_minimum_size());
	draw_texture_rect(theme_cache.background_icon, rect, true);
	draw_rect(rect, color);

	if (is_color_overbright(color)) {
		draw_texture(theme_cache.overbright_indicator, theme_cache.normal_style->get_offset());
	}
}

void ColorPickerButton::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			const RID element = get_accessibility_element();
			RETURN_IF(element.is_null());

			AccessibilitySystem::get_singleton()->update_set_role(element, AccessibilitySystemEnums::AccessibilityRole::ROLE_BUTTON);
			AccessibilitySystem::get_singleton()->update_set_popup_type(element, AccessibilitySystemEnums::AccessibilityPopupType::POPUP_DIALOG);
			AccessibilitySystem::get_singleton()->update_set_color_value(element, color);
		} break;

		case NOTIFICATION_DRAW: {
			_draw_color();
		} break;

		case NOTIFICATION_WM_CLOSE_REQUEST: {
			if (popup) {
				popup->hide();
			}
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (popup && !is_visible_in_stage()) {
				popup->hide();
			}
		} break;
	}
}

void ColorPickerButton::set_pick_color(const Color &in_color) {
	if (color == in_color) {
		return;
	}
	color = in_color;
	if (picker) {
		picker->set_pick_color(in_color);
	}
	queue_accessibility_update();
	queue_redraw();
}

Color ColorPickerButton::get_pick_color() const {
	return color;
}

void ColorPickerButton::set_edit_alpha(bool in_show) {
	if (edit_alpha == in_show) {
		return;
	}
	edit_alpha = in_show;
	if (picker) {
		picker->set_edit_alpha(in_show);
	}
}

bool ColorPickerButton::is_editing_alpha() const {
	return edit_alpha;
}

void ColorPickerButton::set_edit_intensity(bool in_show) {
	if (edit_intensity == in_show) {
		return;
	}
	edit_intensity = in_show;
	if (picker) {
		picker->set_edit_intensity(in_show);
	}
}

bool ColorPickerButton::is_editing_intensity() const {
	return edit_intensity;
}

ColorPicker *ColorPickerButton::get_picker() {
	_update_picker();
	return picker;
}

PopupPanel *ColorPickerButton::get_popup() {
	_update_picker();
	return popup;
}

// Builds the popup and its picker on first use.
void ColorPickerButton::_update_picker() {
	if (picker) {
		return;
	}
	popup = heap_new(ColorPickerPopupPanel);
	popup->set_wrap_controls(true);
	picker = heap_new(ColorPicker);
	picker->set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	popup->add_child(picker);
	add_child(popup, false, INTERNAL_MODE_FRONT);

	picker->connect("color_changed", member_callable(this, &ColorPickerButton::_color_changed));
	popup->connect("about_to_popup", member_callable(this, &ColorPickerButton::_about_to_popup));
	popup->connect("popup_hide", member_callable(this, &ColorPickerButton::_modal_closed));
	popup->connect("stage_exiting", member_callable(this, &ColorPickerButton::_modal_closed));
	picker->connect(SCENE_NAME(minimum_size_changed), member_callable((Window *)popup, &Window::reset_size));

	picker->set_pick_color(color);
	picker->set_edit_alpha(edit_alpha);
	picker->set_edit_intensity(edit_intensity);
	picker->set_display_old_color(true);
	emit_signal(CACHED_NAME("picker_created"));
}

void ColorPickerButton::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_pick_color", "color"), &ColorPickerButton::set_pick_color);
	ClassRegistry::bind_method(D_METHOD("get_pick_color"), &ColorPickerButton::get_pick_color);
	ClassRegistry::bind_method(D_METHOD("get_picker"), &ColorPickerButton::get_picker);
	ClassRegistry::bind_method(D_METHOD("get_popup"), &ColorPickerButton::get_popup);
	ClassRegistry::bind_method(D_METHOD("set_edit_alpha", "show"), &ColorPickerButton::set_edit_alpha);
	ClassRegistry::bind_method(D_METHOD("is_editing_alpha"), &ColorPickerButton::is_editing_alpha);
	ClassRegistry::bind_method(D_METHOD("set_edit_intensity", "show"), &ColorPickerButton::set_edit_intensity);
	ClassRegistry::bind_method(D_METHOD("is_editing_intensity"), &ColorPickerButton::is_editing_intensity);
	ClassRegistry::bind_method(D_METHOD("_about_to_popup"), &ColorPickerButton::_about_to_popup);

	ADD_SIGNAL(MethodInfo("color_changed", PropertyInfo(Variant::COLOR, "color")));
	ADD_SIGNAL(MethodInfo("popup_closed"));
	ADD_SIGNAL(MethodInfo("picker_created"));
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "color"), "set_pick_color", "get_pick_color");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "edit_alpha"), "set_edit_alpha", "is_editing_alpha");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "edit_intensity"), "set_edit_intensity", "is_editing_intensity");

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, ColorPickerButton, normal_style, "normal");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, ColorPickerButton, background_icon, "bg");
	BIND_THEME_ITEM_EXT(Theme::DATA_TYPE_ICON, ColorPickerButton, overbright_indicator, "overbright_indicator", "ColorPicker");
}

ColorPickerButton::ColorPickerButton(const String &in_text) :
		Button(in_text) {
	set_toggle_mode(true);
}

// Fills the swatch with its color, inside the style box's border.
void ColorPresetButton::_draw_flat_swatch(const Ref<StyleBoxFlat> &in_style, const Rect2 &in_rect) {
	in_style->set_border_width(SIDE_BOTTOM, 2);
	const bool is_down = get_draw_mode() == DRAW_PRESSED || get_draw_mode() == DRAW_HOVER_PRESSED;
	in_style->set_border_color(is_down ? Color(1, 1, 1, 1) : Color(0, 0, 0, 1));

	if (preset_color.a < 1) {
		// A white base and a checkerboard, seen through the color.
		in_style->set_bg_color(Color(1, 1, 1));
		in_style->draw(get_canvas_item(), in_rect);
		const Rect2 inside = in_rect.grow_individual(-in_style->get_margin(SIDE_LEFT), -in_style->get_margin(SIDE_TOP), -in_style->get_margin(SIDE_RIGHT), -in_style->get_margin(SIDE_BOTTOM));
		draw_texture_rect(theme_cache.background_icon, inside, true);
	}
	in_style->set_bg_color(preset_color);
	in_style->draw(get_canvas_item(), in_rect);
}

void ColorPresetButton::_draw_textured_swatch(const Ref<StyleBoxTexture> &in_style, const Rect2 &in_rect) {
	if (preset_color.a < 1) {
		// The checkerboard tiles when the style box's own texture does.
		const StyleBoxTexture::AxisStretchMode stretch = in_style->get_h_axis_stretch_mode();
		const bool tiles = stretch == StyleBoxTexture::AXIS_STRETCH_MODE_TILE || stretch == StyleBoxTexture::AXIS_STRETCH_MODE_TILE_FIT;
		draw_texture_rect(theme_cache.background_icon, in_rect, tiles);
	}
	in_style->set_modulate(preset_color);
	in_style->draw(get_canvas_item(), in_rect);
}

void ColorPresetButton::_draw_swatch() {
	const Rect2 rect(Point2(0, 0), get_size());
	// The theme's style box is shared, so color a copy.
	const Ref<StyleBox> style = theme_cache.foreground_style->duplicate();
	const Ref<StyleBoxFlat> flat = style;
	const Ref<StyleBoxTexture> textured = style;

	if (flat.is_valid()) {
		_draw_flat_swatch(flat, rect);
	} else if (textured.is_valid()) {
		_draw_textured_swatch(textured, rect);
	} else {
		PRINT_WARNING("Unsupported StyleBox used for ColorPresetButton. Use StyleBoxFlat or StyleBoxTexture instead.");
	}

	if (has_focus(true)) {
		theme_cache.focus_style->draw(get_canvas_item(), Rect2(Point2(), get_size()));
	}
	if (is_color_overbright(preset_color)) {
		draw_texture(theme_cache.overbright_indicator, Vector2(0, 0));
	}
}

void ColorPresetButton::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ACCESSIBILITY_UPDATE: {
			const RID element = get_accessibility_element();
			RETURN_IF(element.is_null());

			AccessibilitySystem::get_singleton()->update_set_role(element, AccessibilitySystemEnums::AccessibilityRole::ROLE_BUTTON);
			AccessibilitySystem::get_singleton()->update_set_color_value(element, preset_color);
		} break;

		case NOTIFICATION_DRAW: {
			_draw_swatch();
		} break;
	}
}

String ColorPresetButton::get_tooltip(const Point2 &in_pos_arg) const {
	const String hint = recent ? ETR("Color: %s\nLMB: Apply color") : ETR("Color: %s\nLMB: Apply color\nRMB: Remove preset");
	return vformat(atr(hint), color_to_string(preset_color, preset_color.a < 1));
}

void ColorPresetButton::register_members() {
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, ColorPresetButton, foreground_style, "preset_fg");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, ColorPresetButton, focus_style, "preset_focus");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, ColorPresetButton, background_icon, "preset_bg");
	BIND_THEME_ITEM(Theme::DATA_TYPE_ICON, ColorPresetButton, overbright_indicator);
}

ColorPresetButton::ColorPresetButton(const Color &in_color, int in_size, bool in_recent) {
	preset_color = in_color;
	recent = in_recent;
	set_toggle_mode(true);
	set_custom_minimum_size(Size2(in_size, in_size));
	set_accessibility_name(vformat(atr(ETR("Color: %s")), color_to_string(in_color, in_color.a < 1)));
	set_tooltip_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
}
