/**************************************************************************/
/*  crew_spatial.cpp                                                       */

#include "crew_spatial.h"

uint32_t OrblitCrew3D::get_helper_limit() const {
	// The pool has a thread per logical processor. A hyperthread sibling or an efficiency core runs a chunk at about
	// half speed, and each colour waits for its slowest chunk, so half the pool beats all of it. On a 12-core machine
	// with 8 fast cores, 6 helpers stepped a 2000 box pile fastest. 11 were 20% slower.
	return uint32_t(WorkerThreadPool::get_singleton()->get_thread_count() / 2);
}

void OrblitCrew3D::run(const Job &in_job, uint32_t in_count, uint32_t in_helpers) {
	const uint32_t helpers = MIN(in_helpers, get_helper_limit());
	if (helpers == 0 || in_count < 2) {
		for (uint32_t item = 0; item < in_count; item++) {
			in_job.run(in_job.owner, item);
		}
		return;
	}

	_wake();
	job = in_job;
	item_count = in_count;
	helper_count = helpers;
	next_item.store(0, std::memory_order_relaxed);
	done_items.store(0, std::memory_order_relaxed);
	generation += 2;
	state.store(generation, std::memory_order_release);

	_claim_items();
	uint32_t spins = 0;
	while (done_items.load(std::memory_order_acquire) < in_count) {
		if (++spins > SPINS_BEFORE_YIELD) {
			OrblitCrew3D::yield_slice();
		}
	}

	// A helper counts itself inside before it checks the part is still open. Closing first, then waiting for none
	// inside, means no helper still reads this part when the next one is written.
	state.store(generation + 1);
	while (inside.load() != 0) {
		OrblitCrew3D::yield_slice();
	}
}

void OrblitCrew3D::finish() {
	if (!awake) {
		return;
	}
	state.store(STOPPED);
	WorkerThreadPool::get_singleton()->wait_for_group_task_completion(group);
	awake = false;
}

void OrblitCrew3D::_wake() {
	if (awake) {
		return;
	}
	awake = true;
	state.store(generation + 1);
	const uint32_t helpers = get_helper_limit();
	group = WorkerThreadPool::get_singleton()->add_native_group_task(&OrblitCrew3D::_serve_task, this, helpers, helpers, true, CACHED_NAME("Physics3DCrew"));
}

void OrblitCrew3D::_claim_items() {
	while (true) {
		const uint32_t item = next_item.fetch_add(1, std::memory_order_relaxed);
		if (item >= item_count) {
			return;
		}
		job.run(job.owner, item);
		done_items.fetch_add(1, std::memory_order_release);
	}
}

uint64_t OrblitCrew3D::_await_part(uint64_t in_seen) const {
	uint32_t spins = 0;
	while (true) {
		const uint64_t now = state.load(std::memory_order_acquire);
		if (now == STOPPED || (now != in_seen && (now & 1) == 0)) {
			return now;
		}
		if (++spins > SPINS_BEFORE_YIELD) {
			OrblitCrew3D::yield_slice();
		}
	}
}

void OrblitCrew3D::_serve(uint32_t in_helper) {
	uint64_t seen = STOPPED;
	while (true) {
		const uint64_t part = _await_part(seen);
		if (part == STOPPED) {
			return;
		}
		seen = part;
		inside.fetch_add(1);
		if (state.load() == part && in_helper < helper_count) {
			_claim_items();
		}
		inside.fetch_sub(1, std::memory_order_release);
	}
}

void OrblitCrew3D::_serve_task(void *in_crew, uint32_t in_helper) {
	static_cast<OrblitCrew3D *>(in_crew)->_serve(in_helper);
}
