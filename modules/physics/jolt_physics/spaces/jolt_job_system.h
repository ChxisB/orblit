/**************************************************************************/
/*  jolt_job_system.h                                                     */

#pragma once

#include "core/containers/hash_map.h"
#include "core/os/spin_lock.h"

#include <Jolt/Jolt.h>

#include <Jolt/Core/FixedSizeFreeList.h>
#include <Jolt/Core/JobSystemWithBarrier.h>

#include <atomic>

class JoltJobSystem final : public JPH::JobSystemWithBarrier {
	class Job : public JPH::JobSystem::Job {
		inline static std::atomic<Job *> completed_head = nullptr;

#ifdef DEBUG_ENABLED
		const char *name = nullptr;
#endif

		int64_t task_id = -1;

		std::atomic<Job *> completed_next = nullptr;

		static void _execute(void *in_user_data);

	public:
		Job(const char *in_name_arg, JPH::ColorArg in_color, JPH::JobSystem *in_job_system, const JPH::JobSystem::JobFunction &in_job_function, JPH::uint32 in_dependency_count);
		Job(const Job &in_other) = delete;
		Job(Job &&in_other) = delete;
		~Job();

		static void push_completed(Job *in_job);
		static Job *pop_completed();

		void queue();

		Job &operator=(const Job &in_other) = delete;
		Job &operator=(Job &&in_other) = delete;
	};

#ifdef DEBUG_ENABLED
	// We use `const void*` here to avoid the cost of hashing the actual string, since the job names
	// are always literals and as such will point to the same address every time.
	inline static HashMap<const void *, uint64_t> timings_by_job;

	// TODO: Check whether the usage of SpinLock is justified or if this should be a mutex instead.
	inline static SpinLock timings_lock;
#endif

	JPH::FixedSizeFreeList<Job> jobs;

	int thread_count = 0;

	virtual int GetMaxConcurrency() const override;

	virtual JPH::JobHandle CreateJob(const char *in_name_arg, JPH::ColorArg in_color, const JPH::JobSystem::JobFunction &in_job_function, JPH::uint32 in_dependency_count = 0) override;
	virtual void QueueJob(JPH::JobSystem::Job *in_job) override;
	virtual void QueueJobs(JPH::JobSystem::Job **in_jobs, JPH::uint in_job_count) override;
	virtual void FreeJob(JPH::JobSystem::Job *in_job) override;

	void _reclaim_jobs();

public:
	JoltJobSystem();

	void pre_step();
	void post_step();

#ifdef DEBUG_ENABLED
	void flush_timings();
#endif
};
