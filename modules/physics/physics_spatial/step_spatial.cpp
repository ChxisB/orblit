/**************************************************************************/
/*  step_spatial.cpp                                                           */

#include "step_spatial.h"

#include "body_pair_spatial.h"
#include "constraint_spatial.h"
#include "joint_spatial.h"

#include "core/os/os.h"

#define BODY_ISLAND_COUNT_RESERVE 128
#define BODY_ISLAND_SIZE_RESERVE 512
#define ISLAND_COUNT_RESERVE 128
#define ISLAND_SIZE_RESERVE 512
#define CONSTRAINT_COUNT_RESERVE 1024
// A pair setup takes about a microsecond, so claiming one at a time costs as much as running it.
#define SETUP_CHUNK_SIZE 16
// A body moves in about a tenth of a microsecond.
#define MOVE_CHUNK_SIZE 64

void OrblitStep3D::_gather_body(OrblitBody3D *in_body) {
	// Only rigid bodies become island nodes. Static and kinematic bodies never link two islands.
	if (in_body->get_mode() > PS3DE::BODY_MODE_KINEMATIC) {
		in_body->set_island_step(_step);
		in_body->set_island_node(island_parent.size());
		island_parent.push_back(island_parent.size());
		node_bodies.push_back(in_body);
	}
	for (OrblitConstraint3D *constraint : in_body->get_constraints()) {
		_gather_constraint(constraint);
	}
}

void OrblitStep3D::_gather_soft_body(OrblitSoftBody3D *in_soft_body) {
	in_soft_body->set_island_step(_step);
	in_soft_body->set_island_node(island_parent.size());
	island_parent.push_back(island_parent.size());
	node_bodies.push_back(nullptr);
	for (OrblitConstraint3D *constraint : in_soft_body->get_constraints()) {
		_gather_constraint(constraint);
	}
}

void OrblitStep3D::_gather_constraint(OrblitConstraint3D *in_constraint) {
	if (in_constraint->get_island_step() != _step) {
		in_constraint->set_island_step(_step);
		all_constraints.push_back(in_constraint);
	}
}

// A sleeping body joins the step once a constraint touches it, so a whole touching pile wakes together.
void OrblitStep3D::_gather_touched_bodies(const OrblitConstraint3D *in_constraint) {
	for (int i = 0; i < in_constraint->get_body_count(); i++) {
		OrblitBody3D *body = in_constraint->get_body_ptr()[i];
		if (body->get_mode() > PS3DE::BODY_MODE_KINEMATIC && body->get_island_step() != _step) {
			_gather_body(body);
		}
	}
	for (int i = 0; i < in_constraint->get_soft_body_count(); i++) {
		OrblitSoftBody3D *soft_body = in_constraint->get_soft_body_ptr(i);
		if (soft_body->get_island_step() != _step) {
			_gather_soft_body(soft_body);
		}
	}
}

uint32_t OrblitStep3D::_get_constraint_node(const OrblitConstraint3D *in_constraint) const {
	for (int i = 0; i < in_constraint->get_body_count(); i++) {
		const OrblitBody3D *body = in_constraint->get_body_ptr()[i];
		if (body->get_mode() > PS3DE::BODY_MODE_KINEMATIC) {
			return body->get_island_node();
		}
	}
	if (in_constraint->get_soft_body_count() > 0) {
		return in_constraint->get_soft_body_ptr(0)->get_island_node();
	}
	return UINT32_MAX;
}

uint32_t OrblitStep3D::_find_root(uint32_t in_node_arg) {
	while (island_parent[in_node_arg] != in_node_arg) {
		// Path halving keeps later finds short.
		island_parent[in_node_arg] = island_parent[island_parent[in_node_arg]];
		in_node_arg = island_parent[in_node_arg];
	}
	return in_node_arg;
}

void OrblitStep3D::_link_constraint(const OrblitConstraint3D *in_constraint) {
	const uint32_t first = _get_constraint_node(in_constraint);
	if (first == UINT32_MAX) {
		return;
	}
	const uint32_t root = _find_root(first);
	for (int i = 0; i < in_constraint->get_body_count(); i++) {
		const OrblitBody3D *body = in_constraint->get_body_ptr()[i];
		if (body->get_mode() > PS3DE::BODY_MODE_KINEMATIC) {
			island_parent[_find_root(body->get_island_node())] = root;
		}
	}
	for (int i = 0; i < in_constraint->get_soft_body_count(); i++) {
		island_parent[_find_root(in_constraint->get_soft_body_ptr(i)->get_island_node())] = root;
	}
}

uint32_t OrblitStep3D::_build_islands() {
	for (const OrblitConstraint3D *constraint : kept_constraints) {
		_link_constraint(constraint);
	}

	const uint32_t node_count = island_parent.size();
	node_islands.resize(node_count);
	uint32_t island_count = 0;
	for (uint32_t node = 0; node < node_count; ++node) {
		if (island_parent[node] == node) {
			node_islands[node] = island_count++;
		}
	}
	for (uint32_t node = 0; node < node_count; ++node) {
		node_islands[node] = node_islands[_find_root(node)];
	}

	if (body_islands.size() < island_count) {
		body_islands.resize(island_count);
		constraint_islands.resize(island_count);
	}
	for (uint32_t island = 0; island < island_count; ++island) {
		body_islands[island].clear();
		constraint_islands[island].clear();
	}
	for (uint32_t node = 0; node < node_count; ++node) {
		if (node_bodies[node]) {
			body_islands[node_islands[node]].push_back(node_bodies[node]);
		}
	}
	// A constraint with no rigid or soft body, such as an area pair, has nothing to solve.
	for (OrblitConstraint3D *constraint : kept_constraints) {
		const uint32_t node = _get_constraint_node(constraint);
		if (node != UINT32_MAX) {
			constraint_islands[node_islands[node]].push_back(constraint);
		}
	}
	return island_count;
}

void OrblitStep3D::_setup_constraints(uint32_t in_chunk_index) {
	const uint32_t begin = setup_begin + in_chunk_index * SETUP_CHUNK_SIZE;
	const uint32_t end = MIN(begin + SETUP_CHUNK_SIZE, all_constraints.size());
	for (uint32_t index = begin; index < end; ++index) {
		OrblitConstraint3D *constraint = all_constraints[index];
		if (!constraint->setup(delta)) {
			setup_kept[index] = SETUP_DROPPED;
		} else {
			setup_kept[index] = constraint->is_pre_solve_needed() ? SETUP_PRE_SOLVE : SETUP_KEPT;
		}
	}
}

void OrblitStep3D::_route_island(LocalVector<OrblitConstraint3D *> &out_island) {
	uint32_t kept = 0;
	for (OrblitConstraint3D *constraint : out_island) {
		if (OrblitBodyPair3D *pair = constraint->get_body_pair()) {
			contact_solver.add(pair);
		} else if (OrblitJoint3D *joint = constraint->get_joint()) {
			contact_solver.add_joint(joint, constraint->get_body_ptr()[0], constraint->get_body_ptr()[1], constraint->get_priority());
		} else {
			out_island[kept++] = constraint;
		}
	}
	out_island.resize(kept);
}

void OrblitStep3D::_solve_island(uint32_t in_island_index) {
	LocalVector<OrblitConstraint3D *> &constraint_island = constraint_islands[in_island_index];

	int current_priority = 1;

	uint32_t constraint_count = constraint_island.size();
	while (constraint_count > 0) {
		for (int i = 0; i < iterations; i++) {
			// Go through all iterations.
			for (uint32_t constraint_index = 0; constraint_index < constraint_count; ++constraint_index) {
				constraint_island[constraint_index]->solve(delta);
			}
		}

		// Check priority to keep only higher priority constraints.
		uint32_t priority_constraint_count = 0;
		++current_priority;
		for (uint32_t constraint_index = 0; constraint_index < constraint_count; ++constraint_index) {
			OrblitConstraint3D *constraint = constraint_island[constraint_index];
			if (constraint->get_priority() >= current_priority) {
				// Keep this constraint for the next iteration.
				constraint_island[priority_constraint_count++] = constraint;
			}
		}
		constraint_count = priority_constraint_count;
	}
}

void OrblitStep3D::_move_bodies(uint32_t in_chunk_index) {
	const uint32_t begin = in_chunk_index * MOVE_CHUNK_SIZE;
	const uint32_t end = MIN(begin + MOVE_CHUNK_SIZE, moving_bodies.size());
	for (uint32_t index = begin; index < end; ++index) {
		moving_bodies[index]->integrate_velocities(delta);
	}
}

void OrblitStep3D::_integrate_velocities(const SelfList<OrblitBody3D>::List *in_body_list) {
	moving_bodies.clear();
	const SelfList<OrblitBody3D> *b = in_body_list->first();
	while (b) {
		OrblitBody3D *body = b->self();
		// A kinematic body may leave the list as it moves, so take the next one first.
		b = b->next();
		if (body->get_mode() > PS3DE::BODY_MODE_KINEMATIC) {
			moving_bodies.push_back(body);
		} else {
			body->integrate_velocities(delta);
			body->commit_move();
		}
	}

	const uint32_t chunk_count = (moving_bodies.size() + MOVE_CHUNK_SIZE - 1) / MOVE_CHUNK_SIZE;
	crew.run(OrblitCrew3D::job_of<&OrblitStep3D::_move_bodies>(this), chunk_count, crew.get_helper_limit());
	for (OrblitBody3D *body : moving_bodies) {
		body->commit_move();
	}
}

void OrblitStep3D::_check_suspend(const LocalVector<OrblitBody3D *> &in_body_island) const {
	bool can_sleep = true;

	uint32_t body_count = in_body_island.size();
	for (uint32_t body_index = 0; body_index < body_count; ++body_index) {
		OrblitBody3D *body = in_body_island[body_index];

		if (!body->sleep_test(delta)) {
			can_sleep = false;
		}
	}

	// Put all to sleep or wake up everyone.
	for (uint32_t body_index = 0; body_index < body_count; ++body_index) {
		OrblitBody3D *body = in_body_island[body_index];

		bool active = body->is_active();

		if (active == can_sleep) {
			body->set_active(!can_sleep);
		}
		// A sleeping body is still, so it reads no speed and wakes from rest rather than with the drift it fell asleep with.
		if (can_sleep) {
			body->set_linear_velocity(Vector3());
			body->set_angular_velocity(Vector3());
		}
	}
}

void OrblitStep3D::step(OrblitSpace3D *in_space, real_t in_delta_arg) {
	in_space->lock(); // can't access space during this

	in_space->setup(); //update inertias, etc

	in_space->set_last_step(in_delta_arg);

	iterations = in_space->get_solver_iterations();
	delta = in_delta_arg;

	const SelfList<OrblitBody3D>::List *body_list = &in_space->get_active_body_list();

	const SelfList<OrblitSoftBody3D>::List *soft_body_list = &in_space->get_active_soft_body_list();

	/* INTEGRATE FORCES */

	uint64_t profile_begtime = OS::get_singleton()->get_ticks_usec();
	uint64_t profile_endtime = 0;

	int active_count = 0;

	const SelfList<OrblitBody3D> *b = body_list->first();
	while (b) {
		b->self()->integrate_forces(in_delta_arg);
		b = b->next();
		active_count++;
	}

	/* UPDATE SOFT BODY MOTION */

	const SelfList<OrblitSoftBody3D> *sb = soft_body_list->first();
	while (sb) {
		sb->self()->predict_motion(in_delta_arg);
		sb = sb->next();
		active_count++;
	}

	in_space->set_active_objects(active_count);
	// Update the broadphase to register collision pairs.
	in_space->update(crew);
	{ //profile
		profile_endtime = OS::get_singleton()->get_ticks_usec();
		in_space->set_elapsed_time(OrblitSpace3D::ELAPSED_TIME_INTEGRATE_FORCES, profile_endtime - profile_begtime);
		profile_begtime = profile_endtime;
	}

	/* GATHER CONSTRAINTS OF MOVED AREAS AND ACTIVE BODIES */

	island_parent.clear();
	node_bodies.clear();
	kept_constraints.clear();

	const SelfList<OrblitArea3D>::List &aml = in_space->get_moved_area_list();
	while (aml.first()) {
		for (OrblitConstraint3D *constraint : aml.first()->self()->get_constraints()) {
			_gather_constraint(constraint);
		}
		in_space->area_remove_from_moved_list((SelfList<OrblitArea3D> *)aml.first()); //faster to remove here
	}

	for (b = body_list->first(); b; b = b->next()) {
		_gather_body(b->self());
	}
	for (sb = soft_body_list->first(); sb; sb = sb->next()) {
		_gather_soft_body(sb->self());
	}

	{ //profile
		profile_endtime = OS::get_singleton()->get_ticks_usec();
		in_space->set_elapsed_time(OrblitSpace3D::ELAPSED_TIME_GENERATE_ISLANDS, profile_endtime - profile_begtime);
		profile_begtime = profile_endtime;
	}

	/* SETUP AND PRE-SOLVE CONSTRAINTS, PULLING IN TOUCHED SLEEPING BODIES */

	setup_begin = 0;
	while (setup_begin < all_constraints.size()) {
		const uint32_t wave_end = all_constraints.size();
		const uint32_t setup_chunk_count = (wave_end - setup_begin + SETUP_CHUNK_SIZE - 1) / SETUP_CHUNK_SIZE;
		setup_kept.resize(wave_end);
		crew.run(OrblitCrew3D::job_of<&OrblitStep3D::_setup_constraints>(this), setup_chunk_count, crew.get_helper_limit());

		// Pre-solve runs on one thread, because it reports contacts to the bodies. A joint between two static bodies
		// still answers yes, but it joins no island.
		for (uint32_t index = setup_begin; index < wave_end; ++index) {
			const uint8_t kept = setup_kept[index];
			OrblitConstraint3D *constraint = all_constraints[index];
			if (kept == SETUP_KEPT || (kept == SETUP_PRE_SOLVE && constraint->pre_solve(delta))) {
				kept_constraints.push_back(constraint);
				_gather_touched_bodies(constraint);
			}
		}
		setup_begin = wave_end;
	}

	{ //profile
		profile_endtime = OS::get_singleton()->get_ticks_usec();
		in_space->set_elapsed_time(OrblitSpace3D::ELAPSED_TIME_SETUP_CONSTRAINTS, profile_endtime - profile_begtime);
		profile_begtime = profile_endtime;
	}

	const uint32_t island_count = _build_islands();
	const uint32_t body_island_count = island_count;
	in_space->set_island_count((int)island_count);

	/* SOLVE CONSTRAINT ISLANDS */

	// Body pairs and joints go to the contact solver. It runs first, because it hands back the velocity of every
	// dynamic body in the step, so nothing else may change one while it solves.
	contact_solver.begin(node_bodies);
	bool islands_left = false;
	for (uint32_t island_index = 0; island_index < island_count; ++island_index) {
		_route_island(constraint_islands[island_index]);
		islands_left |= !constraint_islands[island_index].is_empty();
	}
	contact_solver.solve(delta, iterations, in_space->get_solver_springs(), crew);

	// Soft body pairs are all that is left. `_solve_island` reorders the constraint islands, so nothing reads them
	// after this. Handing out a group costs about 0.05 ms, which a pile spends for nothing once the contact solver
	// has taken every island.
	if (islands_left) {
		crew.run(OrblitCrew3D::job_of<&OrblitStep3D::_solve_island>(this), island_count, crew.get_helper_limit());
	}
	{ //profile
		profile_endtime = OS::get_singleton()->get_ticks_usec();
		in_space->set_elapsed_time(OrblitSpace3D::ELAPSED_TIME_SOLVE_CONSTRAINTS, profile_endtime - profile_begtime);
		profile_begtime = profile_endtime;
	}

	/* INTEGRATE VELOCITIES */

	_integrate_velocities(body_list);
	crew.finish();

	/* SLEEP / WAKE UP ISLANDS */

	for (uint32_t island_index = 0; island_index < body_island_count; ++island_index) {
		_check_suspend(body_islands[island_index]);
	}

	/* UPDATE SOFT BODY CONSTRAINTS */

	sb = soft_body_list->first();
	while (sb) {
		sb->self()->solve_constraints(in_delta_arg);
		sb = sb->next();
	}

	{ //profile
		profile_endtime = OS::get_singleton()->get_ticks_usec();
		in_space->set_elapsed_time(OrblitSpace3D::ELAPSED_TIME_INTEGRATE_VELOCITIES, profile_endtime - profile_begtime);
		profile_begtime = profile_endtime;
	}

	all_constraints.clear();

	in_space->unlock();
	_step++;
}

OrblitStep3D::OrblitStep3D() {
	body_islands.reserve(BODY_ISLAND_COUNT_RESERVE);
	constraint_islands.reserve(ISLAND_COUNT_RESERVE);
	all_constraints.reserve(CONSTRAINT_COUNT_RESERVE);
}

OrblitStep3D::~OrblitStep3D() {
}
