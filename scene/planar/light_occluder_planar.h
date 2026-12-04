/**************************************************************************/
/*  light_occluder_planar.h                                                   */

#pragma once

#include "scene/planar/entity_planar.h"

class OccluderPolygon2D : public Resource {
	ORBLIT_CLASS(OccluderPolygon2D, Resource);

public:
	enum CullMode {
		CULL_DISABLED,
		CULL_CLOCKWISE,
		CULL_COUNTER_CLOCKWISE
	};

private:
	RID occ_polygon;
	Vector<Vector2> polygon;
	bool closed = true;
	CullMode cull = CULL_DISABLED;

	mutable Rect2 item_rect;
	mutable bool rect_cache_dirty = true;

protected:
	static void register_members();

public:
#ifdef DEBUG_ENABLED
	virtual Rect2 _edit_get_rect() const;
	virtual bool _edit_is_selected_on_click(const Point2 &in_point, double in_tolerance) const;
#endif // DEBUG_ENABLED
	void set_polygon(const Vector<Vector2> &in_polygon);
	Vector<Vector2> get_polygon() const;

	void set_closed(bool in_closed);
	bool is_closed() const;

	void set_cull_mode(CullMode in_mode);
	CullMode get_cull_mode() const;

	virtual RID get_rid() const override;
	OccluderPolygon2D();
	~OccluderPolygon2D();
};

DECLARE_VARIANT_ENUM(OccluderPolygon2D::CullMode);

class LightOccluder2D : public Entity2D {
	ORBLIT_CLASS(LightOccluder2D, Entity2D);

	RID occluder;
	int mask = 1;
	Ref<OccluderPolygon2D> occluder_polygon;
	bool sdf_collision = false;
	void _poly_changed();

	virtual void _physics_interpolated_changed() override;

protected:
	void _notification(int in_what);
	static void register_members();

public:
#ifdef DEBUG_ENABLED
	virtual Rect2 _edit_get_rect() const override;
	virtual bool _edit_is_selected_on_click(const Point2 &in_point, double in_tolerance) const override;
#endif // DEBUG_ENABLED

	void set_occluder_polygon(const Ref<OccluderPolygon2D> &in_polygon);
	Ref<OccluderPolygon2D> get_occluder_polygon() const;

	void set_occluder_light_mask(int in_mask_arg);
	int get_occluder_light_mask() const;

	void set_as_sdf_collision(bool in_enable);
	bool is_set_as_sdf_collision() const;

	PackedStringArray get_configuration_warnings() const override;

	LightOccluder2D();
	~LightOccluder2D();
};
