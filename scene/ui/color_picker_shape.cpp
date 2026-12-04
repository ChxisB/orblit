/**************************************************************************/
/*  color_picker_shape.cpp                                                */

#include "color_picker_shape.h"

#include "core/input/input.h"
#include "core/object/callable_mp.h"
#include "scene/resources/material.h"
#include "scene/ui/margin_container.h"
#include "systems/rendering/rendering_system.h"

#include <plugins/misc/ok_color_shader.h>

// A hue that a step along a rim may not jump over. It is crossed between two
// quarters of the rim, by moving one way along one axis.
struct HueEdge {
	int axis;
	int sign;
	int quarter_a;
	int quarter_b;
	float hue;
};

static constexpr HueEdge HUE_EDGES[] = {
	{ 1, 1, 0, 1, 0.25f }, // Bottom.
	{ 1, -1, 2, 3, 0.75f }, // Top.
	{ 0, -1, 1, 2, 0.5f }, // Left.
	{ 0, 1, 3, 0, 0.0f }, // Right.
};

static const HueEdge *find_crossed_edge(const Vector2 &in_step, float in_from_hue, float in_to_hue) {
	const int from = in_from_hue * 4;
	const int to = in_to_hue * 4;
	for (const HueEdge &edge : HUE_EDGES) {
		const bool crosses = (from == edge.quarter_a && to == edge.quarter_b) || (from == edge.quarter_b && to == edge.quarter_a);
		if (crosses && in_step[edge.axis] * edge.sign > 0) {
			return &edge;
		}
	}
	return nullptr;
}

void ColorPickerShape::init_shaders() {
	wheel_shader.instantiate();
	wheel_shader->set_code(R"(
// ColorPicker wheel shader.

shader_type canvas_item;

uniform float wheel_radius = 0.42;

void fragment() {
	float x = UV.x - 0.5;
	float y = UV.y - 0.5;
	float a = atan(y, x);
	x += 0.001;
	y += 0.001;
	float b = float(sqrt(x * x + y * y) < 0.5) * float(sqrt(x * x + y * y) > wheel_radius);
	x -= 0.002;
	float b2 = float(sqrt(x * x + y * y) < 0.5) * float(sqrt(x * x + y * y) > wheel_radius);
	y -= 0.002;
	float b3 = float(sqrt(x * x + y * y) < 0.5) * float(sqrt(x * x + y * y) > wheel_radius);
	x += 0.002;
	float b4 = float(sqrt(x * x + y * y) < 0.5) * float(sqrt(x * x + y * y) > wheel_radius);

	COLOR = vec4(clamp((abs(fract(((a - TAU) / TAU) + vec3(3.0, 2.0, 1.0) / 3.0) * 6.0 - 3.0) - 1.0), 0.0, 1.0), (b + b2 + b3 + b4) / 4.00);
}
)");

	circle_shader.instantiate();
	circle_shader->set_code(R"(
// ColorPicker circle shader.

shader_type canvas_item;

uniform float v = 1.0;

void fragment() {
	float x = UV.x - 0.5;
	float y = UV.y - 0.5;
	float a = atan(y, x);
	x += 0.001;
	y += 0.001;
	float b = float(sqrt(x * x + y * y) < 0.5);
	x -= 0.002;
	float b2 = float(sqrt(x * x + y * y) < 0.5);
	y -= 0.002;
	float b3 = float(sqrt(x * x + y * y) < 0.5);
	x += 0.002;
	float b4 = float(sqrt(x * x + y * y) < 0.5);

	COLOR = vec4(mix(vec3(1.0), clamp(abs(fract(vec3((a - TAU) / TAU) + vec3(1.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - vec3(3.0)) - vec3(1.0), 0.0, 1.0), ((float(sqrt(x * x + y * y)) * 2.0)) / 1.0) * vec3(v), (b + b2 + b3 + b4) / 4.00);
})");

	circle_ok_color_shader.instantiate();
	circle_ok_color_shader->set_code(OK_COLOR_SHADER + R"(
// ColorPicker ok color hsl circle shader.

uniform float ok_hsl_l = 1.0;

void fragment() {
	float x = UV.x - 0.5;
	float y = UV.y - 0.5;
	float h = atan(y, x) / (2.0 * M_PI);
	float s = sqrt(x * x + y * y) * 2.0;
	vec3 col = okhsl_to_srgb(vec3(h, s, ok_hsl_l));
	x += 0.001;
	y += 0.001;
	float b = float(sqrt(x * x + y * y) < 0.5);
	x -= 0.002;
	float b2 = float(sqrt(x * x + y * y) < 0.5);
	y -= 0.002;
	float b3 = float(sqrt(x * x + y * y) < 0.5);
	x += 0.002;
	float b4 = float(sqrt(x * x + y * y) < 0.5);
	COLOR = vec4(col, (b + b2 + b3 + b4) / 4.00);
})");

	rectangle_ok_color_hs_shader.instantiate();
	rectangle_ok_color_hs_shader->set_code(OK_COLOR_SHADER + R"(
// ColorPicker ok color hs rectangle shader.

uniform float ok_hsl_l = 0.0;

void fragment() {
	float h = UV.x;
	float s = 1.0 - UV.y;
	vec3 col = okhsl_to_srgb(vec3(h, s, ok_hsl_l));
	COLOR = vec4(col, 1.0);
})");

	rectangle_ok_color_hl_shader.instantiate();
	rectangle_ok_color_hl_shader->set_code(OK_COLOR_SHADER + R"(
// ColorPicker ok color hl rectangle shader.

uniform float ok_hsl_s = 0.0;

void fragment() {
	float h = UV.x;
	float l = 1.0 - UV.y;
	vec3 col = okhsl_to_srgb(vec3(h, ok_hsl_s, l));
	COLOR = vec4(col, 1.0);
})");
}

void ColorPickerShape::finish_shaders() {
	wheel_shader.unref();
	circle_shader.unref();
	circle_ok_color_shader.unref();
	rectangle_ok_color_hs_shader.unref();
	rectangle_ok_color_hl_shader.unref();
}

bool ColorPickerShape::is_direction_held() {
	const Input *input = Input::get_singleton();
	return input->is_action_pressed("ui_up") || input->is_action_pressed("ui_down") || input->is_action_pressed("ui_left") || input->is_action_pressed("ui_right");
}

Vector2 ColorPickerShape::get_held_direction() {
	const Input *input = Input::get_singleton();
	return Vector2(
			input->is_action_pressed("ui_right") - input->is_action_pressed("ui_left"),
			input->is_action_pressed("ui_down") - input->is_action_pressed("ui_up"));
}

void ColorPickerShape::_emit_color_changed() {
	picker->emit_signal(CACHED_NAME("color_changed"), picker->color);
}

void ColorPickerShape::_begin_drag() {
	picker->play_theme_sound(picker->theme_cache.drag_started_sound);
	is_dragging = true;
}

void ColorPickerShape::_end_drag() {
	_emit_color_changed();
	picker->add_recent_preset(picker->color);
	picker->play_theme_sound(picker->theme_cache.drag_ended_sound);
	is_dragging = false;
}

bool ColorPickerShape::_try_get_drag_position(const Ref<InputEvent> &in_event, Vector2 &r_position, bool *r_is_click) {
	const Ref<InputEventMouseButton> button = in_event;
	if (button.is_valid()) {
		if (button->get_button_index() != MouseButton::LEFT) {
			return false;
		}
		if (r_is_click) {
			*r_is_click = true;
		}
		if (!button->is_pressed()) {
			_end_drag();
			return false;
		}
		_begin_drag();
		r_position = button->get_position();
		return true;
	}

	const Ref<InputEventMouseMotion> motion = in_event;
	if (!is_dragging || motion.is_null()) {
		return false;
	}
	r_position = motion->get_position();
	return true;
}

Vector2 ColorPickerShape::_get_unit_position(const Control *in_control, const Vector2 &in_position) {
	return (in_position / in_control->get_size()).clampf(0.0, 1.0);
}

double ColorPickerShape::_get_strip_fraction(const Control *in_strip, const Vector2 &in_position) {
	return CLAMP(in_position.y / in_strip->get_size().y, 0.0, 1.0);
}

float ColorPickerShape::_get_hue_at_angle(real_t in_radians) {
	return ((in_radians >= 0) ? in_radians : (Math::TAU + in_radians)) / Math::TAU;
}

void ColorPickerShape::_apply_color() {
	picker->_write_hue_components();
	picker->_update_color_from_normalized();
	// The components just edited must not be read back from RGB.
	picker->hsv_cached = true;
	picker->okhsl_cached = true;
	picker->_apply_pick_color(picker->color, true, false);

	if (!picker->deferred_mode_enabled) {
		_emit_color_changed();
	}
}

void ColorPickerShape::_make_interactive(Control *in_surface, const Callable &in_input, const Callable &in_draw) {
	in_surface->connect(SCENE_NAME(gui_input), in_input);
	in_surface->connect(SCENE_NAME(draw), in_draw);
	_connect_focus(in_surface);
}

Control *ColorPickerShape::_add_strip(const Callable &in_input, const Callable &in_draw) {
	Control *strip = heap_new(Control);
	picker->shape_container->add_child(strip);
	_make_interactive(strip, in_input, in_draw);
	return strip;
}

void ColorPickerShape::_connect_focus(Control *in_surface) {
	in_surface->set_focus_mode(Control::FOCUS_ALL);
	in_surface->connect(SCENE_NAME(focus_entered), member_callable(this, &ColorPickerShape::_shape_focus_entered));
	in_surface->connect(SCENE_NAME(focus_exited), member_callable(this, &ColorPickerShape::_shape_focus_exited));
}

void ColorPickerShape::_shape_focus_entered() {
	// Focus that arrives by a direction press is only passing through.
	if (!is_direction_held()) {
		cursor_editing = true;
	}
}

void ColorPickerShape::_shape_focus_exited() {
	cursor_editing = false;
}

// Accept starts and stops editing with directions. Cancel only stops it.
void ColorPickerShape::_toggle_cursor_editing(const Ref<InputEvent> &in_event, Control *in_control) {
	if (in_event->is_action_pressed("ui_accept", false, true)) {
		cursor_editing = !cursor_editing;
		in_control->queue_redraw();
		picker->accept_event();
	}

	if (cursor_editing && in_event->is_action_pressed("ui_cancel", false, true)) {
		cursor_editing = false;
		in_control->queue_redraw();
		picker->accept_event();
	}
}

void ColorPickerShape::_move_with_directions(const Ref<InputEvent> &in_event) {
	const bool is_direction = in_event->is_action_pressed("ui_left", true) || in_event->is_action_pressed("ui_right", true) || in_event->is_action_pressed("ui_up", true) || in_event->is_action_pressed("ui_down", true);
	if (!is_direction) {
		return;
	}

	if (Object::cast_to<InputEventJoypadMotion>(in_event.ptr()) || Object::cast_to<InputEventJoypadButton>(in_event.ptr())) {
		// A held stick repeats from the picker's internal frame instead.
		if (picker->is_internal_frame_enabled()) {
			picker->accept_event();
			return;
		}
		picker->set_internal_frame_enabled(true);
	}

	update_cursor(get_held_direction(), in_event->is_echo());
	picker->accept_event();
}

void ColorPickerShape::_handle_cursor_editing(const Ref<InputEvent> &in_event, Control *in_control) {
	_toggle_cursor_editing(in_event, in_control);
	if (cursor_editing) {
		_move_with_directions(in_event);
	}
}

void ColorPickerShape::_draw_focus_rect(Control *in_control, const Rect2 &in_rect) {
	if (!in_control->has_focus(true)) {
		return;
	}

	const Rect2 area = in_rect.has_area() ? in_rect : Rect2(Vector2(), in_control->get_size());
	const RID item = in_control->get_canvas_item();
	// A tint shows that directions do not move the cursor yet.
	if (!cursor_editing) {
		RenderingSystem::get_singleton()->canvas_item_add_rect(item, area, picker->theme_cache.focused_not_editing_cursor_color);
	}
	picker->theme_cache.picker_focus_rectangle->draw(item, area);
}

void ColorPickerShape::_draw_focus_circle(Control *in_control) {
	if (!in_control->has_focus(true)) {
		return;
	}

	const Rect2 area(Vector2(), in_control->get_size());
	const RID item = in_control->get_canvas_item();
	if (!cursor_editing) {
		RenderingSystem::get_singleton()->canvas_item_add_circle(item, area.get_center(), area.get_size().y * 0.5, picker->theme_cache.focused_not_editing_cursor_color);
	}
	picker->theme_cache.picker_focus_circle->draw(item, area);
}

// Saturation runs across the square and value up it, for the picker's hue.
void ColorPickerShape::_draw_sv_square(Control *in_control, const Rect2 &in_square, bool in_draw_focus) {
	const Vector2 end = in_square.get_end();
	const PackedVector2Array corners = {
		in_square.position,
		Vector2(end.x, in_square.position.y),
		end,
		Vector2(in_square.position.x, end.y),
	};
	// White fading to black downwards, then the hue fading in to the right.
	in_control->draw_polygon(corners, { Color(1, 1, 1, 1), Color(1, 1, 1, 1), Color(0, 0, 0, 1), Color(0, 0, 0, 1) });
	const Color top = Color::from_hsv(picker->h, 1, 1);
	const Color bottom = Color::from_hsv(picker->h, 1, 0);
	in_control->draw_polygon(corners, { Color(top, 0), Color(top, 1), Color(bottom, 1), Color(bottom, 0) });

	const Vector2 cursor(
			CLAMP(in_square.position.x + in_square.size.x * picker->s, in_square.position.x, end.x),
			CLAMP(in_square.position.y + in_square.size.y * (1.0 - picker->v), in_square.position.y, end.y));
	if (in_draw_focus) {
		_draw_focus_rect(in_control, in_square);
	}
	_draw_cursor(in_control, cursor);
}

void ColorPickerShape::_draw_cursor(Control *in_control, const Vector2 &in_center, bool in_draw_background) {
	const Vector2 corner = in_center - picker->theme_cache.picker_cursor->get_size() * 0.5;
	if (in_draw_background) {
		in_control->draw_texture(picker->theme_cache.picker_cursor_bg, corner, Color(picker->color, 1.0));
	}
	in_control->draw_texture(picker->theme_cache.picker_cursor, corner);
}

// Hue is the angle around the disc and saturation the distance from its middle.
void ColorPickerShape::_draw_circle_cursor(Control *in_control, float in_hue, float in_saturation) {
	const Vector2 center = in_control->get_size() * 0.5;
	const Vector2 cursor(
			center.x + (center.x * Math::cos(in_hue * Math::TAU) * in_saturation),
			center.y + (center.y * Math::sin(in_hue * Math::TAU) * in_saturation));
	_draw_cursor(in_control, cursor);
}

void ColorPickerShape::_draw_vertical_gradient(Control *in_strip, const Color &in_top, const Color &in_middle, const Color &in_bottom) {
	const Vector2 size = in_strip->get_size();
	// Down the right edge, then back up the left one.
	in_strip->draw_polygon(
			{ Vector2(size.x, 0), Vector2(size.x, size.y * 0.5), size, Vector2(0, size.y), Vector2(0, size.y * 0.5), Vector2() },
			{ in_top, in_middle, in_bottom, in_bottom, in_middle, in_top });
}

void ColorPickerShape::_draw_strip_marker(Control *in_strip, float in_fraction, const Color &in_color) {
	const Vector2 size = in_strip->get_size();
	const int y = size.y * in_fraction;
	in_strip->draw_line(Vector2(0, y), Vector2(size.x, y), in_color);
}

void ColorPickerShape::_draw_lightness_strip(Control *in_strip) {
	const float hue = picker->ok_hsl_h;
	const float saturation = picker->ok_hsl_s;
	_draw_vertical_gradient(in_strip, Color::from_ok_hsl(hue, saturation, 1), Color::from_ok_hsl(hue, saturation, 0.5), Color::from_ok_hsl(hue, saturation, 0));
	_draw_focus_rect(in_strip);
	_draw_strip_marker(in_strip, 1 - CLAMP(picker->ok_hsl_l, 0, 1), Color::from_ok_hsl(hue, 1, picker->ok_hsl_l).inverted());
}

// Each step is a degree. The side of the rim the hue is on decides whether a
// direction adds or takes away.
float ColorPickerShape::_step_hue_on_rim(const Vector2 &in_step) const {
	const float hue = picker->h;
	const int x_sign = hue > 0 && hue < 0.5 ? -1 : (hue > 0.5 && hue < 1 ? 1 : 0);
	const int y_sign = hue > 0.25 && hue < 0.75 ? -1 : (hue < 0.25 || hue > 0.75 ? 1 : 0);
	// Part degrees are dropped after each axis.
	int degrees = x_sign * in_step.x;
	degrees = degrees + y_sign * in_step.y;
	return Math::wrapf(hue + degrees / 360.0, 0, 1);
}

void ColorPickerShape::initialize_controls() {
	_initialize_controls();
	update_theme();
	is_initialized = true;
}

void ColorPickerShape::update_cursor(const Vector2 &in_step, bool in_is_echo) {
	if (in_step.is_zero_approx()) {
		echo_multiplier = 1.0;
		return;
	}
	// A held direction speeds up.
	echo_multiplier = in_is_echo ? CLAMP(echo_multiplier * 1.1, 1, 25) : 1;
	_update_cursor(in_step * echo_multiplier, in_is_echo);
	_apply_color();
}

void ColorPickerShapeRectangle::_square_input(const Ref<InputEvent> &in_event) {
	_handle_cursor_editing(in_event, square);

	Vector2 position;
	if (!_try_get_drag_position(in_event, position)) {
		return;
	}
	const Vector2 unit = _get_unit_position(square, position);
	picker->s = unit.x;
	picker->v = 1.0 - unit.y;
	_apply_color();
}

void ColorPickerShapeRectangle::_hue_input(const Ref<InputEvent> &in_event) {
	_handle_cursor_editing(in_event, hue_strip);

	Vector2 position;
	if (!_try_get_drag_position(in_event, position)) {
		return;
	}
	picker->h = _get_strip_fraction(hue_strip, position);
	_apply_color();
}

void ColorPickerShapeRectangle::_square_draw() {
	_draw_sv_square(square, Rect2(Vector2(), square->get_size()));
}

void ColorPickerShapeRectangle::_hue_draw() {
	const Vector2 size = hue_strip->get_size();
	// The theme's rainbow is horizontal, so draw it turned on its side.
	hue_strip->draw_texture_rect(picker->theme_cache.color_hue, Rect2(0, 0, -size.y, size.x), false, Color(1, 1, 1), true);
	_draw_focus_rect(hue_strip);
	_draw_strip_marker(hue_strip, picker->h, Color::from_hsv(picker->h, 1, 1).inverted());
}

void ColorPickerShapeRectangle::_initialize_controls() {
	square = heap_new(Control);
	square->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	picker->shape_container->add_child(square);
	_make_interactive(square, member_callable(this, &ColorPickerShapeRectangle::_square_input), member_callable(this, &ColorPickerShapeRectangle::_square_draw));

	hue_strip = _add_strip(member_callable(this, &ColorPickerShapeRectangle::_hue_input), member_callable(this, &ColorPickerShapeRectangle::_hue_draw));

	controls.append(square);
	controls.append(hue_strip);
}

void ColorPickerShapeRectangle::_update_cursor(const Vector2 &in_step, bool in_is_echo) {
	if (square->has_focus()) {
		picker->s = CLAMP(picker->s + in_step.x / 100.0, 0, 1);
		picker->v = CLAMP(picker->v - in_step.y / 100.0, 0, 1);
	} else if (hue_strip->has_focus()) {
		picker->h = CLAMP(picker->h + in_step.y / 360.0, 0, 1);
	}
}

void ColorPickerShapeRectangle::update_theme() {
	const ColorPicker::ThemeCache &theme = picker->theme_cache;
	square->set_custom_minimum_size(Size2(theme.sv_width, theme.sv_height));
	hue_strip->set_custom_minimum_size(Size2(theme.h_width, 0));
}

void ColorPickerShapeRectangle::grab_focus() {
	hue_strip->grab_focus();
}

// The shader paints the square. A clear control on top takes the input and
// draws the cursor.
void ColorPickerShapeOKRectangle::_initialize_controls() {
	square_margin = heap_new(MarginContainer);
	square_margin->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	picker->shape_container->add_child(square_margin);

	Ref<ShaderMaterial> material;
	material.instantiate();
	material->set_shader(_get_shader());

	square = heap_new(Control);
	square_margin->add_child(square);
	square->connect(SCENE_NAME(draw), member_callable(this, &ColorPickerShapeOKRectangle::_square_draw));
	square->set_material(material);

	square_overlay = heap_new(Control);
	square_margin->add_child(square_overlay);
	square_overlay->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	_make_interactive(square_overlay, member_callable(this, &ColorPickerShapeOKRectangle::_overlay_input), member_callable(this, &ColorPickerShapeOKRectangle::_overlay_draw));

	strip = _add_strip(member_callable(this, &ColorPickerShapeOKRectangle::_strip_input), member_callable(this, &ColorPickerShapeOKRectangle::_strip_draw));

	controls.append(square_margin);
	controls.append(square);
	controls.append(square_overlay);
	controls.append(strip);
}

void ColorPickerShapeOKRectangle::update_theme() {
	const ColorPicker::ThemeCache &theme = picker->theme_cache;
	square_margin->set_custom_minimum_size(Size2(theme.sv_width, theme.sv_height));
	strip->set_custom_minimum_size(Size2(theme.h_width, 0));
}

void ColorPickerShapeOKRectangle::grab_focus() {
	square_overlay->grab_focus();
}

void ColorPickerShapeOKRectangle::_update_cursor(const Vector2 &in_step, bool in_is_echo) {
	if (square_overlay->has_focus()) {
		picker->ok_hsl_h = CLAMP(picker->ok_hsl_h + in_step.x / 100.0, 0, 1);
		float &row = _get_row_component();
		row = CLAMP(row - in_step.y / 100.0, 0, 1);
	} else if (strip->has_focus()) {
		float &level = _get_strip_component();
		level = CLAMP(level + in_step.y / 360.0, 0, 1);
	}
}

void ColorPickerShapeOKRectangle::_square_draw() {
	const Ref<ShaderMaterial> material = square->get_material();
	material->set_shader_parameter(_get_shader_parameter(), _get_strip_component());
	square->draw_rect(Rect2(Point2(), square->get_size()), Color(1, 1, 1));
}

void ColorPickerShapeOKRectangle::_overlay_input(const Ref<InputEvent> &in_event) {
	_handle_cursor_editing(in_event, square_overlay);

	Vector2 position;
	if (!_try_get_drag_position(in_event, position)) {
		return;
	}
	const Vector2 unit = _get_unit_position(square_overlay, position);
	picker->ok_hsl_h = unit.x;
	_get_row_component() = 1.0 - unit.y;
	_apply_color();
}

void ColorPickerShapeOKRectangle::_overlay_draw() {
	const Rect2 area(Vector2(), square_overlay->get_size());
	const Vector2 end = area.get_end();
	const Vector2 cursor(
			CLAMP(area.position.x + area.size.x * picker->ok_hsl_h, area.position.x, end.x),
			CLAMP(area.position.y + area.size.y * (1.0 - _get_row_component()), area.position.y, end.y));
	_draw_focus_rect(square_overlay);
	_draw_cursor(square_overlay, cursor);
}

void ColorPickerShapeOKRectangle::_strip_input(const Ref<InputEvent> &in_event) {
	_handle_cursor_editing(in_event, strip);

	Vector2 position;
	if (!_try_get_drag_position(in_event, position)) {
		return;
	}
	_get_strip_component() = 1 - _get_strip_fraction(strip, position);
	_apply_color();
}

void ColorPickerShapeOKRectangle::_strip_draw() {
	_draw_vertical_gradient(strip, _get_strip_color(1), _get_strip_color(0.5), _get_strip_color(0));
	_draw_focus_rect(strip);
	_draw_strip_marker(strip, 1 - CLAMP(_get_strip_component(), 0, 1), Color::from_ok_hsl(picker->ok_hsl_h, 1, picker->ok_hsl_l).inverted());
}

// The square that fits inside the ring.
Rect2 ColorPickerShapeWheel::_get_square_rect() const {
	const Vector2 size = surface->get_size();
	const Vector2 half_side = size * Math::SQRT12 * WHEEL_RADIUS;
	return Rect2(size * 0.5 - half_side, half_side * 2.0);
}

float ColorPickerShapeWheel::_step_hue_on_ring(const Vector2 &in_step) {
	const float target = _step_hue_on_rim(in_step);
	if (find_crossed_edge(in_step, picker->h, target)) {
		reverse_echo = !reverse_echo;
	}
	return target;
}

void ColorPickerShapeWheel::_reset_ring_focus() {
	ring_focused = true;
}

// Down moves the focus to the ring and up moves it to the square.
bool ColorPickerShapeWheel::_try_move_focus(const Ref<InputEvent> &in_event) {
	if (!ring_focused && in_event->is_action_pressed("ui_down", true)) {
		ring_focused = true;
	} else if (ring_focused && in_event->is_action_pressed("ui_up", true)) {
		ring_focused = false;
	} else {
		return false;
	}
	surface->queue_redraw();
	picker->accept_event();
	return true;
}

void ColorPickerShapeWheel::_drag_square(Vector2 in_position, bool in_is_click) {
	const Rect2 square = _get_square_rect();
	in_position -= square.position;
	in_position /= square.size;

	// A click between the ring and the square does nothing.
	if (in_is_click && (in_position.x < 0 || in_position.x > 1 || in_position.y < 0 || in_position.y > 1)) {
		_cancel_drag();
		return;
	}

	in_position = in_position.clampf(0.0, 1.0);
	picker->s = in_position.x;
	picker->v = 1.0 - in_position.y;
	if (ring_focused) {
		cursor_editing = true;
		ring_focused = false;
	}
	_apply_color();
}

void ColorPickerShapeWheel::_surface_input(const Ref<InputEvent> &in_event) {
	_handle_cursor_editing(in_event, surface);
	if (!cursor_editing && _try_move_focus(in_event)) {
		return;
	}

	Vector2 position;
	bool is_click = false;
	if (!_try_get_drag_position(in_event, position, &is_click)) {
		// The button was released.
		if (is_click) {
			dragging_ring = false;
		}
		return;
	}

	const Vector2 center = surface->get_size() * 0.5;
	if (is_click && !dragging_ring) {
		const real_t distance = center.distance_to(position);
		if (distance > center.x) {
			_cancel_drag();
			return;
		}
		if (distance >= center.x * (WHEEL_RADIUS * 2.0f)) {
			dragging_ring = true;
			if (!ring_focused) {
				cursor_editing = true;
				ring_focused = true;
			}
		}
	}

	// A drag that began on the ring keeps turning the hue wherever it goes.
	if (dragging_ring) {
		picker->h = _get_hue_at_angle(center.angle_to_point(position));
		_apply_color();
		return;
	}
	_drag_square(position, is_click);
}

void ColorPickerShapeWheel::_wheel_draw() {
	wheel->draw_rect(Rect2(Point2(), wheel->get_size()), Color(1, 1, 1));
}

void ColorPickerShapeWheel::_surface_draw() {
	_draw_sv_square(surface, _get_square_rect(), !ring_focused);
	if (ring_focused) {
		_draw_focus_circle(surface);
	}

	// The ring cursor sits halfway across the ring.
	float radius = WHEEL_RADIUS * 2.0;
	radius += (1.0 - radius) * 0.5;
	const Vector2 center = surface->get_size() * 0.5;
	const Vector2 cursor = center +
			Vector2(center.x * Math::cos(picker->h * Math::TAU) * radius,
					center.y * Math::sin(picker->h * Math::TAU) * radius);
	_draw_cursor(surface, cursor, false);
}

void ColorPickerShapeWheel::_initialize_controls() {
	Ref<ShaderMaterial> material;
	material.instantiate();
	material->set_shader(wheel_shader);
	material->set_shader_parameter("wheel_radius", WHEEL_RADIUS);

	wheel = heap_new(Control);
	wheel->set_material(material);
	picker->shape_container->add_child(wheel);
	wheel->connect(SCENE_NAME(draw), member_callable(this, &ColorPickerShapeWheel::_wheel_draw));

	surface = heap_new(Control);
	surface->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	wheel->add_child(surface);
	surface->connect(SCENE_NAME(focus_entered), member_callable(this, &ColorPickerShapeWheel::_reset_ring_focus));
	_make_interactive(surface, member_callable(this, &ColorPickerShapeWheel::_surface_input), member_callable(this, &ColorPickerShapeWheel::_surface_draw));

	controls.append(wheel);
	controls.append(surface);
}

void ColorPickerShapeWheel::_update_cursor(const Vector2 &in_step, bool in_is_echo) {
	if (!ring_focused) {
		picker->s = CLAMP(picker->s + in_step.x / 100.0, 0, 1);
		picker->v = CLAMP(picker->v - in_step.y / 100.0, 0, 1);
	} else if (in_is_echo && reverse_echo) {
		picker->h = _step_hue_on_ring(-in_step);
	} else {
		reverse_echo = false;
		picker->h = _step_hue_on_ring(in_step);
	}
}

void ColorPickerShapeWheel::update_theme() {
	const ColorPicker::ThemeCache &theme = picker->theme_cache;
	wheel->set_custom_minimum_size(Size2(theme.sv_width, theme.sv_height));
}

void ColorPickerShapeWheel::grab_focus() {
	surface->grab_focus();
}

// The cursor moves freely inside the disc. At the rim it follows the rim.
void ColorPickerShapeCircle::_move_direction_cursor(const Vector2 &in_step, const Vector2 &in_center, const Vector2 &in_offset) {
	// The OKHSL circle keeps its own hue and saturation, so start from those.
	const Vector2 shown = _get_hue_and_saturation();
	picker->h = shown.x;
	picker->s = shown.y;

	if (direction_cursor == Vector2i()) {
		direction_cursor = in_center + in_offset;
	}

	const Vector2i candidate = direction_cursor + in_step;
	if (picker->s < 1 || in_center.distance_to(candidate) < in_center.distance_to(direction_cursor)) {
		direction_cursor += in_step;
		picker->h = _get_hue_at_angle(in_center.angle_to_point(direction_cursor));
		picker->s = CLAMP(in_center.distance_to(direction_cursor) / in_center.x, 0, 1);
		return;
	}

	const float target = _step_hue_on_rim(in_step);
	const HueEdge *edge = find_crossed_edge(in_step, picker->h, target);
	picker->h = edge ? edge->hue : target;
	direction_cursor = Vector2i();
}

void ColorPickerShapeCircle::_initialize_controls() {
	Ref<ShaderMaterial> material;
	material.instantiate();
	material->set_shader(_get_shader());

	disc = heap_new(Control);
	disc->set_material(material);
	picker->shape_container->add_child(disc);
	disc->connect(SCENE_NAME(draw), member_callable(this, &ColorPickerShapeCircle::_disc_draw));

	overlay = heap_new(Control);
	overlay->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	disc->add_child(overlay);
	_make_interactive(overlay, member_callable(this, &ColorPickerShapeCircle::_overlay_input), member_callable(this, &ColorPickerShapeCircle::_overlay_draw));

	strip = _add_strip(member_callable(this, &ColorPickerShapeCircle::_strip_input), member_callable(this, &ColorPickerShapeCircle::_strip_draw));

	controls.append(disc);
	controls.append(overlay);
	controls.append(strip);
}

void ColorPickerShapeCircle::update_theme() {
	const ColorPicker::ThemeCache &theme = picker->theme_cache;
	disc->set_custom_minimum_size(Size2(theme.sv_width, theme.sv_height));
	strip->set_custom_minimum_size(Size2(theme.h_width, 0));
}

void ColorPickerShapeCircle::grab_focus() {
	overlay->grab_focus();
}

void ColorPickerShapeCircle::_disc_draw() {
	const Ref<ShaderMaterial> material = disc->get_material();
	material->set_shader_parameter(_get_level_parameter(), _get_level());
	disc->draw_rect(Rect2(Point2(), disc->get_size()), Color(1, 1, 1));
}

void ColorPickerShapeCircle::_overlay_input(const Ref<InputEvent> &in_event) {
	_handle_cursor_editing(in_event, overlay);

	Vector2 position;
	bool is_click = false;
	if (!_try_get_drag_position(in_event, position, &is_click)) {
		return;
	}

	const Vector2 center = disc->get_size() * 0.5;
	const real_t distance = center.distance_to(position);
	if (is_click && distance > center.x) {
		_cancel_drag();
		return;
	}

	picker->h = _get_hue_at_angle(center.angle_to_point(position));
	picker->s = CLAMP(distance / center.x, 0, 1);
	picker->ok_hsl_h = picker->h;
	picker->ok_hsl_s = picker->s;
	direction_cursor = Vector2i();
	_apply_color();
}

void ColorPickerShapeCircle::_overlay_draw() {
	_draw_focus_circle(overlay);
	const Vector2 hue_and_saturation = _get_hue_and_saturation();
	_draw_circle_cursor(overlay, hue_and_saturation.x, hue_and_saturation.y);
}

void ColorPickerShapeCircle::_strip_input(const Ref<InputEvent> &in_event) {
	_handle_cursor_editing(in_event, strip);

	Vector2 position;
	if (!_try_get_drag_position(in_event, position)) {
		return;
	}
	_get_level() = 1.0 - _get_strip_fraction(strip, position);
	_apply_color();
}

void ColorPickerShapeCircle::_update_cursor(const Vector2 &in_step, bool in_is_echo) {
	if (overlay->has_focus()) {
		const Vector2 center = overlay->get_size() / 2.0;
		const Vector2 hue_and_saturation = _get_hue_and_saturation();
		const float angle_turns = hue_and_saturation.x;
		const Vector2 offset = center * Vector2(Math::cos(angle_turns * Math::TAU), Math::sin(angle_turns * Math::TAU)) * hue_and_saturation.y;
		_move_direction_cursor(in_step, center, offset);
		_after_direction_step();
	} else if (strip->has_focus()) {
		float &level = _get_level();
		level = CLAMP(level - in_step.y / 100.0, 0, 1);
	}
}

void ColorPickerShapeVHSCircle::_strip_draw() {
	const Vector2 size = strip->get_size();
	// Full value at the top fading to black.
	const Color top = Color::from_hsv(picker->h, picker->s, 1);
	strip->draw_polygon({ Vector2(), Vector2(size.x, 0), size, Vector2(0, size.y) }, { top, top, Color(), Color() });
	_draw_focus_rect(strip);
	_draw_strip_marker(strip, 1 - CLAMP(picker->v, 0, 1), Color::from_hsv(picker->h, 1, picker->v).inverted());
}

void ColorPickerShapeOKHSLCircle::_after_direction_step() {
	picker->ok_hsl_h = picker->h;
	picker->ok_hsl_s = picker->s;
}
