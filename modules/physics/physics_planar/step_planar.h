/**************************************************************************/
/*  step_planar.h                                                             */

#pragma once

#include "space_planar.h"

#include "core/containers/local_vector.h"

class OrblitStep2D {
	uint64_t _step = 1;

	int iterations = 0;
	real_t delta = 0.0;

	LocalVector<LocalVector<OrblitBody2D *>> body_islands;
	LocalVector<LocalVector<OrblitConstraint2D *>> constraint_islands;
	LocalVector<OrblitConstraint2D *> all_constraints;

	void _populate_island(OrblitBody2D *in_body, LocalVector<OrblitBody2D *> &in_body_island, LocalVector<OrblitConstraint2D *> &in_constraint_island);
	void _setup_constraint(uint32_t in_constraint_index, void *in_userdata = nullptr);
	void _pre_solve_island(LocalVector<OrblitConstraint2D *> &in_constraint_island) const;
	void _solve_island(uint32_t in_island_index, void *in_userdata = nullptr) const;
	void _check_suspend(LocalVector<OrblitBody2D *> &in_body_island) const;

public:
	void step(OrblitSpace2D *in_space, real_t in_delta_arg);
	OrblitStep2D();
	~OrblitStep2D();
};
