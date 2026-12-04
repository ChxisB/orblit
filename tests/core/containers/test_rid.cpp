/**************************************************************************/
/*  test_rid.cpp                                                          */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_rid)

#include "core/containers/local_vector.h"
#include "core/containers/rid.h"
#include "core/containers/rid_owner.h"
#include "core/os/os.h"
#include "core/os/thread.h"

#ifdef TSAN_ENABLED
#include <sanitizer/tsan_interface.h>
#endif

namespace TestRID {

// Makes the protected validator function of the allocator reachable.
struct ValidatorProbe : RID_AllocBase {
	using RID_AllocBase::_validator_from_id;
};

TEST_CASE("[RID] A default RID is null") {
	const RID rid;
	CHECK(rid.get_id() == 0);
	CHECK(rid.is_null());
	CHECK_FALSE(rid.is_valid());
}

TEST_CASE("[RID] from_uint64 keeps the whole id") {
	CHECK(RID::from_uint64(1).get_id() == 1);
	CHECK(RID::from_uint64(0xFFFFFFFFFFFFFFFF).get_id() == 0xFFFFFFFFFFFFFFFF);
}

TEST_CASE("[RID] Comparisons follow the order of the ids") {
	const uint64_t ids[] = { 0, 1, 2 };
	for (const uint64_t left_id : ids) {
		for (const uint64_t right_id : ids) {
			const RID left = RID::from_uint64(left_id);
			const RID right = RID::from_uint64(right_id);
			const String pair = vformat("ids %d and %d", left_id, right_id);

			CHECK_MESSAGE((left == right) == (left_id == right_id), vformat("== is wrong for %s.", pair));
			CHECK_MESSAGE((left != right) == (left_id != right_id), vformat("!= is wrong for %s.", pair));
			CHECK_MESSAGE((left < right) == (left_id < right_id), vformat("< is wrong for %s.", pair));
			CHECK_MESSAGE((left <= right) == (left_id <= right_id), vformat("<= is wrong for %s.", pair));
			CHECK_MESSAGE((left > right) == (left_id > right_id), vformat("> is wrong for %s.", pair));
			CHECK_MESSAGE((left >= right) == (left_id >= right_id), vformat(">= is wrong for %s.", pair));
		}
	}
}

TEST_CASE("[RID] Only the id 0 is null") {
	for (const uint64_t id : { uint64_t(0), uint64_t(1), uint64_t(0xFFFFFFFFFFFFFFFF) }) {
		const RID rid = RID::from_uint64(id);
		CHECK_MESSAGE(rid.is_valid() == (id != 0), vformat("is_valid is wrong for id %d.", id));
		CHECK_MESSAGE(rid.is_null() == (id == 0), vformat("is_null is wrong for id %d.", id));
	}
}

TEST_CASE("[RID] The local index is the low 32 bits of the id") {
	struct Row {
		uint64_t id;
		uint32_t local_index;
	};
	const Row rows[] = {
		{ 1, 1 },
		{ 4'294'967'295, 4'294'967'295 },
		{ 4'294'967'296, 0 },
		{ 4'294'967'297, 1 },
		{ 0xFFFFFFFF00000005, 5 },
	};

	for (const Row &row : rows) {
		const uint32_t local_index = RID::from_uint64(row.id).get_local_index();
		CHECK_MESSAGE(local_index == row.local_index, vformat("Id %d has local index %d, expected %d.", row.id, local_index, row.local_index));
	}
}

TEST_CASE("[RID_Owner] The validator follows the id") {
	struct Row {
		uint64_t id;
		uint32_t validator;
	};
	// The validator is the id modulo 0x7FFFFFFE, plus one.
	const Row rows[] = {
		{ 0, 1 },
		{ 1, 2 },
		{ 0x7FFFFFFD, 0x7FFFFFFE },
		{ 0x7FFFFFFE, 1 },
		{ 0x7FFFFFFF, 2 },
	};

	for (const Row &row : rows) {
		const uint32_t validator = ValidatorProbe::_validator_from_id(row.id);
		CHECK_MESSAGE(validator == row.validator, vformat("Id %d has validator %d, expected %d.", row.id, validator, row.validator));
	}
}

TEST_CASE("[RID_Owner] A validator never looks like a free slot") {
	for (const uint64_t id : { 1ull, 0x7FFFFFFDull, 0x7FFFFFFEull, 0x7FFFFFFFull, 0xFFFFFFFDull, 0xFFFFFFFFFFFFFFFFull }) {
		const uint32_t validator = ValidatorProbe::_validator_from_id(id);
		CHECK_MESSAGE(validator >= 1, vformat("The validator of id %d is zero.", id));
		// A slot that is not initialized yet stores its validator with the top bit set.
		// All bits set means a free slot.
		CHECK_MESSAGE((validator | 0x80000000) != 0xFFFFFFFF, vformat("The validator of id %d looks like a free slot.", id));
	}
}

#ifdef THREADS_ENABLED

struct CacheLineData {
	char bytes[Thread::CACHE_LINE_BYTES];
};

// Every thread makes a RID that holds bytes only that thread would write. Then it reads the data
// behind the RID of each other thread. The threads move from step to step through a barrier that
// adds no memory ordering of its own. A missing fence in RID_Owner then shows up as wrong bytes,
// and a sanitizer can see a data race. On weakly ordered CPUs the threads must also run on
// different L1 caches for this to find a problem.
class OwnerSharingCheck {
	uint32_t thread_count = 0;
	RID_Owner<CacheLineData, true> owner;
	TightLocalVector<Thread> threads;
	SafeNumeric<uint32_t> next_thread_index;
	// Plain std::atomic, because SafeNumeric cannot use relaxed ordering.
	TightLocalVector<std::atomic<uint64_t>> published_rids;
	std::atomic<uint32_t> barrier_arrivals[2] = {};
	std::atomic<uint32_t> correct_reads = 0;

	static char byte_written_by(uint32_t in_thread_index) {
		return char((in_thread_index & 0xff) ^ (0b11111110 << (in_thread_index % 8)));
	}

	// Waits until every thread has reached `in_step`. Two counters alternate, so a fast thread
	// cannot run into the next step before the slow ones have left the current one.
	void barrier(uint32_t in_step) {
		const uint32_t counter = in_step % 2;
		const uint32_t arrivals_needed = (in_step / 2 + 1) * threads.size();
		barrier_arrivals[counter].fetch_add(1, std::memory_order_relaxed);
		do {
			Thread::yield();
		} while (barrier_arrivals[counter].load(std::memory_order_relaxed) != arrivals_needed);
	}

	// Creates and frees RIDs, so that the owner already holds the chunks the threads will need.
	void allocate_chunks_ahead(uint32_t in_rid_count) {
		LocalVector<RID> rids;
		for (uint32_t i = 0; i < in_rid_count; i++) {
			rids.push_back(owner.make_rid());
		}
		for (uint32_t i = 0; i < rids.size(); i++) {
			owner.free(rids[i]);
		}
	}

	void publish_own_rid(uint32_t in_thread_index) {
		CacheLineData data;
		memset(&data, byte_written_by(in_thread_index), Thread::CACHE_LINE_BYTES);
		const RID rid = owner.make_rid(data);
		published_rids[in_thread_index].store(rid.get_id(), std::memory_order_relaxed);
	}

	bool holds_bytes_of_thread(uint32_t in_other_index) {
		const RID rid = RID::from_uint64(published_rids[in_other_index].load(std::memory_order_relaxed));
		const CacheLineData *data = owner.get_or_null(rid);
#ifdef TSAN_ENABLED
		__tsan_acquire(data); // Not a race in practice.
#endif
		bool all_match = true;
		const char expected = byte_written_by(in_other_index);
		for (uint32_t i = 0; i < Thread::CACHE_LINE_BYTES && all_match; i++) {
			all_match = data->bytes[i] == expected;
		}
#ifdef TSAN_ENABLED
		__tsan_release(data);
#endif
		return all_match;
	}

	void run_thread() {
		const uint32_t own_index = next_thread_index.postincrement();
		barrier(0);

		publish_own_rid(own_index);
		barrier(1);

		uint32_t matches = 0;
		for (uint32_t other = 0; other < threads.size(); other++) {
			if (other != own_index && holds_bytes_of_thread(other)) {
				matches++;
			}
		}
		barrier(2);

		correct_reads.fetch_add(matches, std::memory_order_acq_rel);
	}

	static void thread_entry(void *in_check) {
		static_cast<OwnerSharingCheck *>(in_check)->run_thread();
	}

public:
	// With `in_one_chunk_for_all` the owner makes a single chunk big enough for every thread,
	// otherwise a chunk holds one item.
	OwnerSharingCheck(bool in_one_chunk_for_all, bool in_chunks_ahead) :
			thread_count(OS::get_singleton()->get_processor_count()),
			owner(sizeof(CacheLineData) * (in_one_chunk_for_all ? thread_count : 1)) {
		threads.resize(thread_count);
		published_rids.resize(thread_count);
		if (in_chunks_ahead) {
			allocate_chunks_ahead(in_one_chunk_for_all ? 1 : thread_count);
		}
	}

	~OwnerSharingCheck() {
		for (uint32_t i = 0; i < threads.size(); i++) {
			owner.free(RID::from_uint64(published_rids[i].load(std::memory_order_relaxed)));
		}
	}

	void run() {
		for (uint32_t i = 0; i < threads.size(); i++) {
			threads[i].start(&OwnerSharingCheck::thread_entry, this);
		}
		for (uint32_t i = 0; i < threads.size(); i++) {
			threads[i].wait_to_finish();
		}
	}

	// Each thread reads the data of every other thread.
	uint32_t expected_correct_reads() const {
		return threads.size() * (threads.size() - 1);
	}

	uint32_t get_correct_reads() const {
		return correct_reads.load();
	}
};

TEST_CASE("[RID_Owner] Thread safety") {
	struct Setup {
		const char *name;
		bool one_chunk_for_all;
		bool chunks_ahead;
	};
	const Setup setups[] = {
		{ "all items in one chunk, allocated ahead", true, true },
		{ "all items in one chunk, not allocated ahead", true, false },
		{ "one item per chunk, allocated ahead", false, true },
		{ "one item per chunk, not allocated ahead", false, false },
	};

	for (const Setup &setup : setups) {
		OwnerSharingCheck check(setup.one_chunk_for_all, setup.chunks_ahead);
		check.run();
		CHECK_MESSAGE(check.get_correct_reads() == check.expected_correct_reads(), vformat("Some reads saw wrong data with %s.", setup.name));
	}
}

#endif // THREADS_ENABLED

} // namespace TestRID
