/**************************************************************************/
/*  touch_screen_button.h                                                 */

#pragma once

#include "scene/planar/entity_planar.h"
#include "scene/resources/bit_map.h"
#include "scene/resources/planar/rectangle_shape_planar.h"
#include "scene/resources/texture.h"

class TouchScreenButton : public Entity2D {
	ORBLIT_CLASS(TouchScreenButton, Entity2D);

public:
	enum VisibilityMode {
		VISIBILITY_ALWAYS,
		VISIBILITY_TOUCHSCREEN_ONLY
	};

private:
	Ref<Texture2D> texture_normal;
	Ref<Texture2D> texture_pressed;
	Ref<BitMap> bitmask;
	Ref<Shape2D> shape;
	bool shape_centered = true;
	bool shape_visible = true;

	Ref<RectangleShape2D> unit_rect;

	StringName action;
	bool passby_press = false;
	int finger_pressed = -1;

	VisibilityMode visibility = VISIBILITY_ALWAYS;

	virtual void input(const Ref<InputEvent> &in_event) override;

	bool _is_point_inside(const Point2 &in_point);

	void _press(int in_finger_pressed);
	void _release(bool in_exiting_tree = false);

protected:
	void _notification(int in_what);
	static void register_members();

	void _accessibility_action_click(const Variant &in_data_arg);

public:
#ifdef DEBUG_ENABLED
	virtual Rect2 _edit_get_rect() const override;
	virtual bool _edit_use_rect() const override;
#endif // DEBUG_ENABLED

	void set_texture_normal(const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_texture_normal() const;

	void set_texture_pressed(const Ref<Texture2D> &in_texture_pressed);
	Ref<Texture2D> get_texture_pressed() const;

	void set_bitmask(const Ref<BitMap> &in_bitmask);
	Ref<BitMap> get_bitmask() const;

	void set_shape(const Ref<Shape2D> &in_shape);
	Ref<Shape2D> get_shape() const;

	void set_shape_centered(bool in_shape_centered);
	bool is_shape_centered() const;

	void set_shape_visible(bool in_shape_visible);
	bool is_shape_visible() const;

	void set_action(const String &in_action_arg);
	String get_action() const;

	void set_passby_press(bool in_enable);
	bool is_passby_press_enabled() const;

	void set_visibility_mode(VisibilityMode in_mode);
	VisibilityMode get_visibility_mode() const;

	bool is_pressed() const;

	virtual Rect2 get_anchorable_rect() const override;

	TouchScreenButton();
};

DECLARE_VARIANT_ENUM(TouchScreenButton::VisibilityMode);
