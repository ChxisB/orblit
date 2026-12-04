/**************************************************************************/
/*  area_pair_planar.h                                                        */

#pragma once

#include "area_planar.h"
#include "body_planar.h"
#include "constraint_planar.h"

class OrblitAreaPair2D final : public OrblitConstraint2D {
	OrblitBody2D *body = nullptr;
	OrblitArea2D *area = nullptr;
	int body_shape = 0;
	int area_shape = 0;
	bool colliding = false;
	bool has_space_override = false;
	bool process_collision = false;
	bool body_has_attached_area = false;

public:
	virtual bool setup(real_t in_step_arg) override;
	virtual bool pre_solve(real_t in_step_arg) override;
	virtual void solve(real_t in_step_arg) override;

	OrblitAreaPair2D(OrblitBody2D *in_body, int in_body_shape, OrblitArea2D *in_area, int in_area_shape);
	~OrblitAreaPair2D();
};

class OrblitArea2Pair2D final : public OrblitConstraint2D {
	OrblitArea2D *area_a = nullptr;
	OrblitArea2D *area_b = nullptr;
	int shape_a = 0;
	int shape_b = 0;
	bool colliding_a = false;
	bool colliding_b = false;
	bool process_collision_a = false;
	bool process_collision_b = false;
	bool area_a_monitorable = false;
	bool area_b_monitorable = false;

public:
	virtual bool setup(real_t in_step_arg) override;
	virtual bool pre_solve(real_t in_step_arg) override;
	virtual void solve(real_t in_step_arg) override;

	OrblitArea2Pair2D(OrblitArea2D *in_area_a, int in_shape_a, OrblitArea2D *in_area_b, int in_shape_b);
	~OrblitArea2Pair2D();
};
