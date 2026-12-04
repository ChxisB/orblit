/**************************************************************************/
/*  entity_planar.h                                                           */

#pragma once

#include "scene/stage/canvas_item.h"

class Entity2D : public CanvasItem {
	ORBLIT_CLASS(Entity2D, CanvasItem);

	mutable MTFlag xform_dirty;
	mutable Point2 position;
	mutable real_t rotation = 0.0;
	mutable Size2 scale = Vector2(1, 1);
	mutable real_t skew = 0.0;

	Transform2D transform;

	_FORCE_INLINE_ bool _is_xform_dirty() const { return is_group_processing() ? xform_dirty.mt.is_set() : xform_dirty.st; }
	void _set_xform_dirty(bool in_dirty) const;

	void _update_transform();

	void _update_xform_values() const;

protected:
	void _notification(int in_notification);
	static void register_members();

public:
	static constexpr AncestralClass static_ancestral_class = AncestralClass::NODE_2D;

#ifdef DEBUG_ENABLED
	virtual Dictionary _edit_get_state() const override;
	virtual void _edit_set_state(const Dictionary &in_state_arg) override;

	virtual void _edit_set_position(const Point2 &in_position) override;
	virtual Point2 _edit_get_position() const override;

	virtual void _edit_set_scale(const Size2 &in_scale) override;
	virtual Size2 _edit_get_scale() const override;

	virtual void _edit_set_rotation(real_t in_rotation) override;
	virtual real_t _edit_get_rotation() const override;
	virtual bool _edit_use_rotation() const override;

	virtual void _edit_set_rect(const Rect2 &in_edit_rect) override;
#endif // DEBUG_ENABLED

	virtual void reparent(RequiredParam<Entity> in_parent, bool in_keep_global_transform = true) override;

	void set_position(const Point2 &in_pos_arg);
	void set_rotation(real_t in_radians);
	void set_rotation_degrees(real_t in_degrees);
	void set_skew(real_t in_radians);
	void set_scale(const Size2 &in_scale);

	void rotate(real_t in_radians);
	void move_x(real_t in_delta_arg, bool in_scaled = false);
	void move_y(real_t in_delta_arg, bool in_scaled = false);
	void translate(const Vector2 &in_amount);
	void global_translate(const Vector2 &in_amount);
	void apply_scale(const Size2 &in_amount);

	Point2 get_position() const;
	real_t get_rotation() const;
	real_t get_rotation_degrees() const;
	real_t get_skew() const;
	Size2 get_scale() const;

	Point2 get_global_position() const;
	real_t get_global_rotation() const;
	real_t get_global_rotation_degrees() const;
	real_t get_global_skew() const;
	Size2 get_global_scale() const;

	void set_transform(const Transform2D &in_transform);
	void set_global_transform(const Transform2D &in_transform);
	void set_global_position(const Point2 &in_pos_arg);
	void set_global_rotation(const real_t in_radians);
	void set_global_rotation_degrees(const real_t in_degrees);
	void set_global_skew(const real_t in_radians);
	void set_global_scale(const Size2 &in_scale);

	void look_at(const Vector2 &in_pos_arg);
	real_t get_angle_to(const Vector2 &in_pos_arg) const;

	Point2 to_local(const Point2 &in_global) const;
	Point2 to_global(const Point2 &in_local) const;

	Transform2D get_relative_transform_to_parent(RequiredParam<const Entity> in_parent) const;

	Transform2D get_transform() const override;

	Entity2D();
};
