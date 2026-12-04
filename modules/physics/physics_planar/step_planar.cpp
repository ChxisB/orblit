/**************************************************************************/
/*  step_planar.cpp                                                           */

#include "step_planar.h"

#include "constraint_planar.h"

#include "core/object/worker_thread_pool.h"
#include "core/os/os.h"

#define BODY_ISLAND_COUNT_RESERVE 128
#define BODY_ISLAND_SIZE_RESERVE 512
#define ISLAND_COUNT_RESERVE 128
#define ISLAND_SIZE_RESERVE 512
#define CONSTRAINT_COUNT_RESERVE 1024

void OrblitStep2D::_populate_island(OrblitBody2D *in_body, LocalVector<OrblitBody2D *> &in_body_island, LocalVector<OrblitConstraint2D *> &in_constraint_island) {
	in_body->set_island_step(_step);

	if (in_body->get_mode() > PS2DE::BODY_MODE_KINEMATIC) {
		// Only rigid bodies are tested for activation.
		in_body_island.push_back(in_body);
	}

	for (const Pair<OrblitConstraint2D *, int> &E : in_body->get_constraint_list()) {
		OrblitConstraint2D *constraint = E.first;
		if (constraint->get_island_step() == _step) {
			continue; // Already processed.
		}
		constraint->set_island_step(_step);
		in_constraint_island.push_back(constraint);
		all_constraints.push_back(constraint);

		for (int i = 0; i < constraint->get_body_count(); i++) {
			if (i == E.second) {
				continue;
			}
			OrblitBody2D *other_body = constraint->get_body_ptr()[i];
			if (other_body->get_island_step() == _step) {
				continue; // Already processed.
			}
			if (other_body->get_mode() == PS2DE::BODY_MODE_STATIC) {
				continue; // Static bodies don't connect islands.
			}
			_populate_island(other_body, in_body_island, in_constraint_island);
		}
	}
}

void OrblitStep2D::_setup_constraint(uint32_t in_constraint_index, void *in_userdata) {
	OrblitConstraint2D *constraint = all_constraints[in_constraint_index];
	constraint->setup(delta);
}

void OrblitStep2D::_pre_solve_island(LocalVector<OrblitConstraint2D *> &in_constraint_island) const {
	uint32_t constraint_count = in_constraint_island.size();
	uint32_t valid_constraint_count = 0;
	for (uint32_t constraint_index = 0; constraint_index < constraint_count; ++constraint_index) {
		OrblitConstraint2D *constraint = in_constraint_island[constraint_index];
		if (in_constraint_island[constraint_index]->pre_solve(delta)) {
			// Keep this constraint for solving.
			in_constraint_island[valid_constraint_count++] = constraint;
		}
	}
	in_constraint_island.resize(valid_constraint_count);
}

void OrblitStep2D::_solve_island(uint32_t in_island_index, void *in_userdata) const {
	const LocalVector<OrblitConstraint2D *> &constraint_island = constraint_islands[in_island_index];

	for (int i = 0; i < iterations; i++) {
		uint32_t constraint_count = constraint_island.size();
		for (uint32_t constraint_index = 0; constraint_index < constraint_count; ++constraint_index) {
			constraint_island[constraint_index]->solve(delta);
		}
	}
}

void OrblitStep2D::_check_suspend(LocalVector<OrblitBody2D *> &in_body_island) const {
	bool can_sleep = true;

	uint32_t body_count = in_body_island.size();
	for (uint32_t body_index = 0; body_index < body_count; ++body_index) {
		OrblitBody2D *body = in_body_island[body_index];

		if (!body->sleep_test(delta)) {
			can_sleep = false;
		}
	}

	// Put all to sleep or wake up everyone.
	for (uint32_t body_index = 0; body_index < body_count; ++body_index) {
		OrblitBody2D *body = in_body_island[body_index];

		bool active = body->is_active();

		if (active == can_sleep) {
			body->set_active(!can_sleep);
		}
	}
}

void OrblitStep2D::step(OrblitSpace2D *in_space, real_t in_delta_arg) {
	in_space->lock(); // can't access space during this

	in_space->setup(); //update inertias, etc

	in_space->set_last_step(in_delta_arg);

	iterations = in_space->get_solver_iterations();
	delta = in_delta_arg;

	const SelfList<OrblitBody2D>::List *body_list = &in_space->get_active_body_list();

	/* INTEGRATE FORCES */

	uint64_t profile_begtime = OS::get_singleton()->get_ticks_usec();
	uint64_t profile_endtime = 0;

	int active_count = 0;

	const SelfList<OrblitBody2D> *b = body_list->first();
	while (b) {
		b->self()->integrate_forces(in_delta_arg);
		b = b->next();
		active_count++;
	}

	in_space->set_active_objects(active_count);

	// Update the broadphase to register collision pairs.
	in_space->update();

	{ //profile
		profile_endtime = OS::get_singleton()->get_ticks_usec();
		in_space->set_elapsed_time(OrblitSpace2D::ELAPSED_TIME_INTEGRATE_FORCES, profile_endtime - profile_begtime);
		profile_begtime = profile_endtime;
	}

	/* GENERATE CONSTRAINT ISLANDS FOR MOVING AREAS */

	uint32_t island_count = 0;

	const SelfList<OrblitArea2D>::List &aml = in_space->get_moved_area_list();

	while (aml.first()) {
		for (OrblitConstraint2D *E : aml.first()->self()->get_constraints()) {
			OrblitConstraint2D *constraint = E;
			if (constraint->get_island_step() == _step) {
				continue;
			}
			constraint->set_island_step(_step);

			// Each constraint can be on a separate island for areas as there's no solving phase.
			++island_count;
			if (constraint_islands.size() < island_count) {
				constraint_islands.resize(island_count);
			}
			LocalVector<OrblitConstraint2D *> &constraint_island = constraint_islands[island_count - 1];
			constraint_island.clear();

			all_constraints.push_back(constraint);
			constraint_island.push_back(constraint);
		}
		in_space->area_remove_from_moved_list((SelfList<OrblitArea2D> *)aml.first()); //faster to remove here
	}

	/* GENERATE CONSTRAINT ISLANDS FOR ACTIVE RIGID BODIES */

	b = body_list->first();

	uint32_t body_island_count = 0;

	while (b) {
		OrblitBody2D *body = b->self();

		if (body->get_island_step() != _step) {
			++body_island_count;
			if (body_islands.size() < body_island_count) {
				body_islands.resize(body_island_count);
			}
			LocalVector<OrblitBody2D *> &body_island = body_islands[body_island_count - 1];
			body_island.clear();
			body_island.reserve(BODY_ISLAND_SIZE_RESERVE);

			++island_count;
			if (constraint_islands.size() < island_count) {
				constraint_islands.resize(island_count);
			}
			LocalVector<OrblitConstraint2D *> &constraint_island = constraint_islands[island_count - 1];
			constraint_island.clear();
			constraint_island.reserve(ISLAND_SIZE_RESERVE);

			_populate_island(body, body_island, constraint_island);

			if (body_island.is_empty()) {
				--body_island_count;
			}

			if (constraint_island.is_empty()) {
				--island_count;
			}
		}
		b = b->next();
	}

	in_space->set_island_count((int)island_count);

	{ //profile
		profile_endtime = OS::get_singleton()->get_ticks_usec();
		in_space->set_elapsed_time(OrblitSpace2D::ELAPSED_TIME_GENERATE_ISLANDS, profile_endtime - profile_begtime);
		profile_begtime = profile_endtime;
	}

	/* SETUP CONSTRAINTS / PROCESS COLLISIONS */

	uint32_t total_constraint_count = all_constraints.size();
	WorkerThreadPool::GroupID group_task = WorkerThreadPool::get_singleton()->add_template_group_task(this, &OrblitStep2D::_setup_constraint, nullptr, total_constraint_count, -1, true, CACHED_NAME("Physics2DConstraintSetup"));
	WorkerThreadPool::get_singleton()->wait_for_group_task_completion(group_task);

	{ //profile
		profile_endtime = OS::get_singleton()->get_ticks_usec();
		in_space->set_elapsed_time(OrblitSpace2D::ELAPSED_TIME_SETUP_CONSTRAINTS, profile_endtime - profile_begtime);
		profile_begtime = profile_endtime;
	}

	/* PRE-SOLVE CONSTRAINT ISLANDS */

	// WARNING: This doesn't run on threads, because it involves thread-unsafe processing.
	for (uint32_t island_index = 0; island_index < island_count; ++island_index) {
		_pre_solve_island(constraint_islands[island_index]);
	}

	/* SOLVE CONSTRAINT ISLANDS */

	// WARNING: `_solve_island` modifies the constraint islands for optimization purpose,
	// their content is not reliable after these calls and shouldn't be used anymore.
	group_task = WorkerThreadPool::get_singleton()->add_template_group_task(this, &OrblitStep2D::_solve_island, nullptr, island_count, -1, true, CACHED_NAME("Physics2DConstraintSolveIslands"));
	WorkerThreadPool::get_singleton()->wait_for_group_task_completion(group_task);

	{ //profile
		profile_endtime = OS::get_singleton()->get_ticks_usec();
		in_space->set_elapsed_time(OrblitSpace2D::ELAPSED_TIME_SOLVE_CONSTRAINTS, profile_endtime - profile_begtime);
		profile_begtime = profile_endtime;
	}

	/* INTEGRATE VELOCITIES */

	b = body_list->first();
	while (b) {
		const SelfList<OrblitBody2D> *n = b->next();
		b->self()->integrate_velocities(in_delta_arg);
		b = n; // in case it shuts itself down
	}

	/* SLEEP / WAKE UP ISLANDS */

	for (uint32_t island_index = 0; island_index < body_island_count; ++island_index) {
		_check_suspend(body_islands[island_index]);
	}

	{ //profile
		profile_endtime = OS::get_singleton()->get_ticks_usec();
		in_space->set_elapsed_time(OrblitSpace2D::ELAPSED_TIME_INTEGRATE_VELOCITIES, profile_endtime - profile_begtime);
		//profile_begtime=profile_endtime;
	}

	all_constraints.clear();

	in_space->unlock();
	_step++;
}

OrblitStep2D::OrblitStep2D() {
	body_islands.reserve(BODY_ISLAND_COUNT_RESERVE);
	constraint_islands.reserve(ISLAND_COUNT_RESERVE);
	all_constraints.reserve(CONSTRAINT_COUNT_RESERVE);
}

OrblitStep2D::~OrblitStep2D() {
}
