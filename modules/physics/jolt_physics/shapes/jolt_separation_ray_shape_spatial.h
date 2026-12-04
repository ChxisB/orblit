/**************************************************************************/
/*  jolt_separation_ray_shape_spatial.h                                        */

#pragma once

#include "jolt_shape_spatial.h"

class JoltSeparationRayShape3D final : public JoltShape3D {
	float length = 0.0f;
	bool slide_on_slope = false;

	virtual JPH::ShapeRefC _build() const override;

public:
	virtual ShapeType get_type() const override { return ShapeType::SHAPE_SEPARATION_RAY; }
	virtual bool is_convex() const override { return true; }
	virtual bool has_back_face_collision() const override { return false; }

	virtual Variant get_data() const override;
	virtual void set_data(const Variant &in_data_arg) override;

	virtual float get_margin() const override { return 0.0f; }
	virtual void set_margin(float in_margin) override {}

	virtual AABB get_aabb() const override;

	String to_string() const;
};
