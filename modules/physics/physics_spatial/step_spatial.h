/**************************************************************************/
/*  step_spatial.h                                                             */

#pragma once

#include "contact_solver_spatial.h"
#include "crew_spatial.h"
#include "space_spatial.h"

#include "core/containers/local_vector.h"

class OrblitStep3D {
	uint64_t _step = 1;

	int iterations = 0;
	real_t delta = 0.0;

	LocalVector<LocalVector<OrblitBody3D *>> body_islands;
	LocalVector<LocalVector<OrblitConstraint3D *>> constraint_islands;
	LocalVector<OrblitConstraint3D *> all_constraints;
	enum : uint8_t {
		SETUP_DROPPED,
		SETUP_KEPT,
		SETUP_PRE_SOLVE,
	};
	// What setup answered for each of all_constraints. The pre-solve pass reads one byte for a pair in place of the
	// whole pair, unless the pair still has work for one thread.
	LocalVector<uint8_t> setup_kept;
	LocalVector<OrblitConstraint3D *> kept_constraints;
	// Union-find over rigid and soft bodies. A node's parent, its body (null for a soft body) and its island.
	LocalVector<uint32_t> island_parent;
	LocalVector<OrblitBody3D *> node_bodies;
	LocalVector<uint32_t> node_islands;
	// The rigid bodies of the active list. They move on all threads.
	LocalVector<OrblitBody3D *> moving_bodies;
	uint32_t setup_begin = 0;
	OrblitContactSolver3D contact_solver;
	OrblitCrew3D crew;

	void _gather_body(OrblitBody3D *in_body);
	void _gather_soft_body(OrblitSoftBody3D *in_soft_body);
	void _gather_constraint(OrblitConstraint3D *in_constraint);
	void _gather_touched_bodies(const OrblitConstraint3D *in_constraint);
	[[nodiscard]] uint32_t _get_constraint_node(const OrblitConstraint3D *in_constraint) const;
	uint32_t _find_root(uint32_t in_node_arg);
	void _link_constraint(const OrblitConstraint3D *in_constraint);
	uint32_t _build_islands();
	void _setup_constraints(uint32_t in_chunk_index);
	// Hands the island's body pairs and joints to the contact solver and keeps the other constraints.
	void _route_island(LocalVector<OrblitConstraint3D *> &out_island);
	void _solve_island(uint32_t in_island_index);
	void _move_bodies(uint32_t in_chunk_index);
	void _integrate_velocities(const SelfList<OrblitBody3D>::List *in_body_list);
	void _check_suspend(const LocalVector<OrblitBody3D *> &in_body_island) const;

public:
	void step(OrblitSpace3D *in_space, real_t in_delta_arg);
	OrblitStep3D();
	~OrblitStep3D();
};
