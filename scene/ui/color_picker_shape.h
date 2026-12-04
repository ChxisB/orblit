/**************************************************************************/
/*  color_picker_shape.h                                                  */

#pragma once

#include "scene/ui/color_picker.h"

// One way of picking on a surface, such as the square or the wheel.
//
// A shape owns the controls it adds to the picker. Its handlers turn mouse and
// direction input into hue components on the picker, then call _apply_color().
class ColorPickerShape : public Object {
	ORBLIT_CLASS(ColorPickerShape, Object);

	bool is_dragging = false;

	void _emit_color_changed();
	void _begin_drag();
	void _end_drag();
	void _toggle_cursor_editing(const Ref<InputEvent> &in_event, Control *in_control);
	void _move_with_directions(const Ref<InputEvent> &in_event);
	void _shape_focus_entered();
	void _shape_focus_exited();

protected:
	static inline Ref<Shader> wheel_shader;
	static inline Ref<Shader> circle_shader;
	static inline Ref<Shader> circle_ok_color_shader;
	static inline Ref<Shader> rectangle_ok_color_hs_shader;
	static inline Ref<Shader> rectangle_ok_color_hl_shader;

	ColorPicker *const picker;

	virtual void _initialize_controls() = 0;
	// Moves the cursor of the focused control one step in a direction.
	virtual void _update_cursor(const Vector2 &in_step, bool in_is_echo) = 0;

	// Gives a control its input and draw handlers, and lets it take focus.
	void _make_interactive(Control *in_surface, const Callable &in_input, const Callable &in_draw);
	// Adds an interactive control beside the shape, for one component.
	Control *_add_strip(const Callable &in_input, const Callable &in_draw);
	void _connect_focus(Control *in_surface);

	// Takes a left button press or drag, and gives where on the control it is.
	bool _try_get_drag_position(const Ref<InputEvent> &in_event, Vector2 &r_position, bool *r_is_click = nullptr);
	// The same position as a part of the control's size, kept inside it.
	static Vector2 _get_unit_position(const Control *in_control, const Vector2 &in_position);
	// How far down a strip a position is, from 0 to 1.
	static double _get_strip_fraction(const Control *in_strip, const Vector2 &in_position);
	static float _get_hue_at_angle(real_t in_radians);
	void _cancel_drag() { is_dragging = false; }
	// Turns the edited components into the picker's color and shows it.
	void _apply_color();
	void _handle_cursor_editing(const Ref<InputEvent> &in_event, Control *in_control);

	void _draw_focus_rect(Control *in_control, const Rect2 &in_rect = Rect2());
	void _draw_focus_circle(Control *in_control);
	void _draw_sv_square(Control *in_control, const Rect2 &in_square, bool in_draw_focus = true);
	void _draw_cursor(Control *in_control, const Vector2 &in_center, bool in_draw_background = true);
	void _draw_circle_cursor(Control *in_control, float in_hue, float in_saturation);
	// A strip fading through three colors from top to bottom.
	static void _draw_vertical_gradient(Control *in_strip, const Color &in_top, const Color &in_middle, const Color &in_bottom);
	// The line that shows a strip's current value, as a part of its height.
	static void _draw_strip_marker(Control *in_strip, float in_fraction, const Color &in_color);
	void _draw_lightness_strip(Control *in_strip);

	// Where a step along the rim of a circle takes the hue.
	float _step_hue_on_rim(const Vector2 &in_step) const;

public:
	Vector<Control *> controls;
	bool is_initialized = false;
	bool cursor_editing = false;
	float echo_multiplier = 1;

	static void init_shaders();
	static void finish_shaders();
	static bool is_direction_held();
	// The held directions as a step, with each axis -1, 0 or 1.
	static Vector2 get_held_direction();

	virtual String get_name() const = 0;
	virtual Ref<Texture2D> get_icon() const = 0;
	virtual bool is_ok_hsl() const { return false; }

	void initialize_controls();
	virtual void update_theme() = 0;
	void update_cursor(const Vector2 &in_step, bool in_is_echo);
	virtual void grab_focus() = 0;

	ColorPickerShape(ColorPicker *in_picker) :
			picker(in_picker) {}
};

// A saturation and value square with a hue strip.
class ColorPickerShapeRectangle : public ColorPickerShape {
	Control *square = nullptr;
	Control *hue_strip = nullptr;

	void _square_input(const Ref<InputEvent> &in_event);
	void _square_draw();
	void _hue_input(const Ref<InputEvent> &in_event);
	void _hue_draw();

protected:
	virtual void _initialize_controls() override;
	virtual void _update_cursor(const Vector2 &in_step, bool in_is_echo) override;

public:
	virtual String get_name() const override { return ETR("HSV Rectangle"); }
	virtual Ref<Texture2D> get_icon() const override { return picker->theme_cache.shape_rect; }
	virtual void update_theme() override;
	virtual void grab_focus() override;

	ColorPickerShapeRectangle(ColorPicker *in_picker) :
			ColorPickerShape(in_picker) {}
};

// A shader painted OKHSL square with a strip. Hue runs across the square. A
// subclass chooses which of the other two components runs down it, and the
// strip holds the one left over.
class ColorPickerShapeOKRectangle : public ColorPickerShape {
	ORBLIT_CLASS(ColorPickerShapeOKRectangle, ColorPickerShape);

	MarginContainer *square_margin = nullptr;
	Control *square = nullptr;
	Control *square_overlay = nullptr;
	Control *strip = nullptr;

	void _square_draw();
	void _overlay_input(const Ref<InputEvent> &in_event);
	void _overlay_draw();
	void _strip_input(const Ref<InputEvent> &in_event);
	void _strip_draw();

protected:
	virtual float &_get_row_component() const = 0;
	virtual float &_get_strip_component() const = 0;
	virtual Color _get_strip_color(float in_level) const = 0;
	virtual Ref<Shader> _get_shader() const = 0;
	// The shader uniform that takes the strip component.
	virtual StringName _get_shader_parameter() const = 0;

	virtual void _initialize_controls() override;
	virtual void _update_cursor(const Vector2 &in_step, bool in_is_echo) override;

public:
	virtual bool is_ok_hsl() const override { return true; }
	virtual Ref<Texture2D> get_icon() const override { return picker->theme_cache.shape_rect; }
	virtual void update_theme() override;
	virtual void grab_focus() override;

	ColorPickerShapeOKRectangle(ColorPicker *in_picker) :
			ColorPickerShape(in_picker) {}
};

// Hue and saturation on the square, lightness on the strip.
class ColorPickerShapeOKHSRectangle : public ColorPickerShapeOKRectangle {
	ORBLIT_CLASS(ColorPickerShapeOKHSRectangle, ColorPickerShapeOKRectangle);

protected:
	virtual float &_get_row_component() const override { return picker->ok_hsl_s; }
	virtual float &_get_strip_component() const override { return picker->ok_hsl_l; }
	virtual Color _get_strip_color(float in_level) const override { return Color::from_ok_hsl(picker->ok_hsl_h, picker->ok_hsl_s, in_level); }
	virtual Ref<Shader> _get_shader() const override { return rectangle_ok_color_hs_shader; }
	virtual StringName _get_shader_parameter() const override { return CACHED_NAME("ok_hsl_l"); }

public:
	virtual String get_name() const override { return ETR("OK HS Rectangle"); }

	ColorPickerShapeOKHSRectangle(ColorPicker *in_picker) :
			ColorPickerShapeOKRectangle(in_picker) {}
};

// Hue and lightness on the square, saturation on the strip.
class ColorPickerShapeOKHLRectangle : public ColorPickerShapeOKRectangle {
	ORBLIT_CLASS(ColorPickerShapeOKHLRectangle, ColorPickerShapeOKRectangle);

protected:
	virtual float &_get_row_component() const override { return picker->ok_hsl_l; }
	virtual float &_get_strip_component() const override { return picker->ok_hsl_s; }
	virtual Color _get_strip_color(float in_level) const override { return Color::from_ok_hsl(picker->ok_hsl_h, in_level, picker->ok_hsl_l); }
	virtual Ref<Shader> _get_shader() const override { return rectangle_ok_color_hl_shader; }
	virtual StringName _get_shader_parameter() const override { return CACHED_NAME("ok_hsl_s"); }

public:
	virtual String get_name() const override { return ETR("OK HL Rectangle"); }

	ColorPickerShapeOKHLRectangle(ColorPicker *in_picker) :
			ColorPickerShapeOKRectangle(in_picker) {}
};

// A hue ring around a saturation and value square. One control takes the input
// for both, so direction input moves the focus between them by hand.
class ColorPickerShapeWheel : public ColorPickerShape {
	ORBLIT_CLASS(ColorPickerShapeWheel, ColorPickerShape);

	static constexpr float WHEEL_RADIUS = 0.42;

	Control *wheel = nullptr;
	Control *surface = nullptr;

	bool ring_focused = true;
	bool dragging_ring = false;
	// Makes a held direction keep turning the same way past the top, bottom and
	// sides of the ring.
	bool reverse_echo = false;

	Rect2 _get_square_rect() const;
	float _step_hue_on_ring(const Vector2 &in_step);
	void _reset_ring_focus();
	bool _try_move_focus(const Ref<InputEvent> &in_event);
	void _drag_square(Vector2 in_position, bool in_is_click);
	void _surface_input(const Ref<InputEvent> &in_event);
	void _wheel_draw();
	void _surface_draw();

protected:
	virtual void _initialize_controls() override;
	virtual void _update_cursor(const Vector2 &in_step, bool in_is_echo) override;

public:
	virtual String get_name() const override { return ETR("HSV Wheel"); }
	virtual Ref<Texture2D> get_icon() const override { return picker->theme_cache.shape_rect_wheel; }
	virtual void update_theme() override;
	virtual void grab_focus() override;

	ColorPickerShapeWheel(ColorPicker *in_picker) :
			ColorPickerShape(in_picker) {}
};

// A shader painted hue and saturation disc with a strip for the third
// component.
class ColorPickerShapeCircle : public ColorPickerShape {
	ORBLIT_CLASS(ColorPickerShapeCircle, ColorPickerShape);

	Control *disc = nullptr;
	Control *overlay = nullptr;
	// Where direction input last put the cursor, or zero to start over.
	Vector2i direction_cursor;

	void _move_direction_cursor(const Vector2 &in_step, const Vector2 &in_center, const Vector2 &in_offset);
	void _disc_draw();
	void _overlay_input(const Ref<InputEvent> &in_event);
	void _overlay_draw();
	void _strip_input(const Ref<InputEvent> &in_event);

protected:
	Control *strip = nullptr;

	// The component the strip edits.
	virtual float &_get_level() const = 0;
	virtual StringName _get_level_parameter() const = 0;
	virtual Vector2 _get_hue_and_saturation() const = 0;
	// Runs after direction input has written the picker's hue and saturation.
	virtual void _after_direction_step() {}
	virtual void _strip_draw() = 0;
	virtual Ref<Shader> _get_shader() const = 0;

	virtual void _initialize_controls() override;
	virtual void _update_cursor(const Vector2 &in_step, bool in_is_echo) override;

public:
	virtual Ref<Texture2D> get_icon() const override { return picker->theme_cache.shape_circle; }
	virtual void update_theme() override;
	virtual void grab_focus() override;

	ColorPickerShapeCircle(ColorPicker *in_picker) :
			ColorPickerShape(in_picker) {}
};

class ColorPickerShapeVHSCircle : public ColorPickerShapeCircle {
	ORBLIT_CLASS(ColorPickerShapeVHSCircle, ColorPickerShapeCircle);

protected:
	virtual float &_get_level() const override { return picker->v; }
	virtual StringName _get_level_parameter() const override { return CACHED_NAME("v"); }
	virtual Vector2 _get_hue_and_saturation() const override { return Vector2(picker->h, picker->s); }
	virtual void _strip_draw() override;
	virtual Ref<Shader> _get_shader() const override { return circle_shader; }

public:
	virtual String get_name() const override { return ETR("VHS Circle"); }

	ColorPickerShapeVHSCircle(ColorPicker *in_picker) :
			ColorPickerShapeCircle(in_picker) {}
};

class ColorPickerShapeOKHSLCircle : public ColorPickerShapeCircle {
	ORBLIT_CLASS(ColorPickerShapeOKHSLCircle, ColorPickerShapeCircle);

protected:
	virtual float &_get_level() const override { return picker->ok_hsl_l; }
	virtual StringName _get_level_parameter() const override { return CACHED_NAME("ok_hsl_l"); }
	virtual Vector2 _get_hue_and_saturation() const override { return Vector2(picker->ok_hsl_h, picker->ok_hsl_s); }
	virtual void _after_direction_step() override;
	virtual void _strip_draw() override { _draw_lightness_strip(strip); }
	virtual Ref<Shader> _get_shader() const override { return circle_ok_color_shader; }

public:
	virtual String get_name() const override { return ETR("OKHSL Circle"); }
	virtual bool is_ok_hsl() const override { return true; }

	ColorPickerShapeOKHSLCircle(ColorPicker *in_picker) :
			ColorPickerShapeCircle(in_picker) {}
};
