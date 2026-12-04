/**************************************************************************/
/*  world_falloff_pass.h                                                  */

#pragma once

#include "world_pass.h"

// Fades the values to zero toward the edge of the world, which turns noise into an island.
class WorldFalloffPass : public WorldPass {
	ORBLIT_CLASS(WorldFalloffPass, WorldPass);

public:
	enum Shape {
		SHAPE_SQUARE,
		SHAPE_CIRCLE,
	};

private:
	Shape shape = SHAPE_CIRCLE;
	float start = 0.5f;
	float end = 1.0f;

protected:
	static void register_members();

	void run(WorldGrid &p_grid, int) const override;

public:
	void set_shape(Shape p_shape) { shape = p_shape; }
	Shape get_shape() const { return shape; }
	void set_start(float p_start) { start = CLAMP(p_start, 0.0f, 1.0f); }
	float get_start() const { return start; }
	void set_end(float p_end) { end = CLAMP(p_end, 0.0f, 1.0f); }
	float get_end() const { return end; }
};

VARIANT_ENUM_CAST(WorldFalloffPass::Shape)
