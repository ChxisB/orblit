/**************************************************************************/
/*  crew_spatial.h                                                         */

#pragma once

#include "core/object/worker_thread_pool.h"

#include <atomic>

// Runs the parallel parts of a step on helpers that stay awake from the first part to the end of the step.
//
// A pool group wakes sleeping threads and waits on a semaphore, and that costs about 0.04 ms. A step hands out six
// parts or more, so a pile paid a quarter of a millisecond a step just to start them. The crew wakes its helpers
// once, and between parts they spin on one counter. The calling thread runs items too, so a part finishes even
// when no helper ever starts.
class OrblitCrew3D final {
public:
	struct Job {
		void (*run)(void *in_owner, uint32_t in_item) = nullptr;
		void *owner = nullptr;
	};

	template <auto M, typename C>
	[[nodiscard]] static Job job_of(C *in_owner) {
		return { [](void *in_self, uint32_t in_item) { (static_cast<C *>(in_self)->*M)(in_item); }, in_owner };
	}

	// Runs items 0 to in_count - 1 of the job, each once, on this thread and on up to in_helpers others. Items are
	// claimed in order, so an item may wait for a lower one to finish. Returns once every item has run.
	void run(const Job &in_job, uint32_t in_count, uint32_t in_helpers);
	// Sends the helpers back to the pool. The step calls it after its last part.
	void finish();
	// How many helpers a part can ask for.
	[[nodiscard]] uint32_t get_helper_limit() const;
	// Gives the processor to another thread. A build without threads never starts a helper, so it has none to give to.
	static void yield_slice() {
#ifdef THREADS_ENABLED
		Thread::yield();
#endif
	}

private:
	enum {
		SPINS_BEFORE_YIELD = 20000,
	};
	// The state counts up by two per part. Even while a part is open, odd once it closes, and zero sends the helpers
	// home.
	static constexpr uint64_t STOPPED = 0;

	Job job;
	uint32_t item_count = 0;
	uint32_t helper_count = 0;
	uint64_t generation = STOPPED;
	bool awake = false;
	WorkerThreadPool::GroupID group = -1;

	std::atomic<uint64_t> state{ STOPPED };
	std::atomic<uint32_t> next_item{ 0 };
	std::atomic<uint32_t> done_items{ 0 };
	// Helpers that may be reading the current part. A part is only rewritten once this is zero.
	std::atomic<uint32_t> inside{ 0 };

	void _wake();
	void _claim_items();
	void _serve(uint32_t in_helper);
	[[nodiscard]] uint64_t _await_part(uint64_t in_seen) const;
	static void _serve_task(void *in_crew, uint32_t in_helper);
};
