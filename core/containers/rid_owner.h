/**************************************************************************/
/*  rid_owner.h                                                           */

#pragma once

#include "core/containers/local_vector.h"
#include "core/containers/safe_refcount.h"
#include "core/os/memory.h"
#include "core/os/mutex.h"
#include "core/string/print_string.h"
#include "core/variant/variant.h"

#include <cstdio>
#include <typeinfo> // IWYU pragma: keep // Used for the type name in the leak report.

#ifdef TSAN_ENABLED
#include <sanitizer/tsan_interface.h>
#endif

// A RID packs two numbers. The upper 32 bits are a validator that is unique to
// one allocation. The lower 32 bits are the index of the slot that holds the
// object. A stale RID points at a reused slot, so its validator no longer matches.
class RID_AllocBase {
	static inline SafeNumeric<uint64_t> next_id{ 1 };

protected:
	// A claimed slot keeps this bit set until its object is built.
	static constexpr uint32_t UNINITIALIZED_BIT = 0x80000000;
	static constexpr uint32_t VALIDATOR_BITS = 0x7FFFFFFF;
	static constexpr uint32_t FREE_SLOT = 0xFFFFFFFF;

	static RID rid_from_id(uint64_t in_id) {
		RID rid;
		rid._id = in_id;
		return rid;
	}

	friend struct VariantUtilityFunctions;

	static uint64_t _gen_id() {
		return next_id.increment();
	}

	// Never VALIDATOR_BITS. With the uninitialized bit set, that reads as FREE_SLOT, so no
	// RID can match a free slot.
	static constexpr uint32_t _validator_from_id(uint64_t in_id) {
		return 1 + uint32_t(in_id % 0x7FFFFFFE);
	}

	static uint32_t index_of(const RID &in_rid) {
		return uint32_t(in_rid.get_id() & 0xFFFFFFFF);
	}

	static uint32_t validator_of(const RID &in_rid) {
		return uint32_t(in_rid.get_id() >> 32);
	}

	// Thread-safe owners let readers skip the lock. The fences pair a reader with
	// the writes the allocator made under the lock. Compiler barriers are enough on
	// strongly ordered CPUs. A weakly ordered CPU needs real fences here, and the
	// "[RID_Owner] Thread safety" test can catch a missing one.
	static _FORCE_INLINE_ void acquire_fence() { std::atomic_signal_fence(std::memory_order_acquire); }
	static _FORCE_INLINE_ void release_fence() { std::atomic_signal_fence(std::memory_order_release); }

public:
	virtual ~RID_AllocBase() = default;
};

// Hands out RIDs for objects of type T and finds the object again from its RID.
// Slots live in fixed size chunks, so an object never moves once built.
template <typename T, bool THREAD_SAFE = false>
class RID_Alloc : public RID_AllocBase {
	struct Slot {
		T data;
		uint32_t validator;
	};

	// Holds the mutex for its lifetime when the owner is thread safe. Otherwise it does nothing.
	class LockGuard {
		[[maybe_unused]] const Mutex &held;

	public:
		explicit LockGuard(const Mutex &in_mutex) :
				held(in_mutex) {
			if constexpr (THREAD_SAFE) {
				held.lock();
			}
		}
		~LockGuard() {
			if constexpr (THREAD_SAFE) {
				held.unlock();
			}
		}
		LockGuard(const LockGuard &) = delete;
		LockGuard &operator=(const LockGuard &) = delete;
	};

	enum class ReleaseResult {
		RELEASED,
		UNKNOWN_INDEX,
		UNINITIALIZED,
		STALE_RID,
	};

	Slot **slot_chunks = nullptr;
	// Entries from live_count on are the indexes of free slots. Entries before it are stale.
	uint32_t **free_index_chunks = nullptr;

	uint32_t slots_per_chunk;
	uint32_t slot_capacity = 0;
	uint32_t live_count = 0;
	// Thread-safe owners size the chunk tables once, so lock-free readers never see them move.
	uint32_t max_chunks = 0;

	const char *description = nullptr;

	mutable Mutex mutex;

	Slot &slot_at(uint32_t in_index) const {
		return slot_chunks[in_index / slots_per_chunk][in_index % slots_per_chunk];
	}

	uint32_t &free_index_at(uint32_t in_position) const {
		return free_index_chunks[in_position / slots_per_chunk][in_position % slots_per_chunk];
	}

	// Readers outside the lock must load and store the capacity as one atomic value.
	uint32_t load_slot_capacity() const {
		if constexpr (THREAD_SAFE) {
			return ((std::atomic<uint32_t> *)&slot_capacity)->load(std::memory_order_relaxed);
		} else {
			return slot_capacity;
		}
	}

	void store_slot_capacity(uint32_t in_capacity) {
		if constexpr (THREAD_SAFE) {
			((std::atomic<uint32_t> *)&slot_capacity)->store(in_capacity, std::memory_order_relaxed);
		} else {
			slot_capacity = in_capacity;
		}
	}

	// ThreadSanitizer cannot see that the lock-free lookups are ordered by the fences above.
	static _FORCE_INLINE_ void annotate_acquire([[maybe_unused]] const void *in_address) {
#ifdef TSAN_ENABLED
		if constexpr (THREAD_SAFE) {
			__tsan_acquire(const_cast<void *>(in_address));
		}
#endif
	}

	static _FORCE_INLINE_ void annotate_release([[maybe_unused]] const void *in_address) {
#ifdef TSAN_ENABLED
		if constexpr (THREAD_SAFE) {
			__tsan_release(const_cast<void *>(in_address));
		}
#endif
	}

	_FORCE_INLINE_ void annotate_lookup_begin([[maybe_unused]] uint32_t in_index) const {
#ifdef TSAN_ENABLED
		if constexpr (THREAD_SAFE) {
			annotate_acquire(&slot_chunks[in_index / slots_per_chunk]);
			annotate_acquire(&slot_at(in_index));
		}
#endif
	}

	_FORCE_INLINE_ void annotate_lookup_end([[maybe_unused]] uint32_t in_index) const {
#ifdef TSAN_ENABLED
		if constexpr (THREAD_SAFE) {
			annotate_release(&slot_chunks[in_index / slots_per_chunk]);
			annotate_release(&slot_at(in_index));
		}
#endif
	}

	// Appends a chunk of free slots. Returns false when a thread-safe owner is full.
	// The caller holds the lock.
	bool add_chunk() {
		const uint32_t chunk_index = slot_capacity / slots_per_chunk;
		if constexpr (THREAD_SAFE) {
			if (chunk_index == max_chunks) {
				return false;
			}
		} else {
			slot_chunks = (Slot **)heap_realloc(slot_chunks, sizeof(Slot *) * (chunk_index + 1));
			free_index_chunks = (uint32_t **)heap_realloc(free_index_chunks, sizeof(uint32_t *) * (chunk_index + 1));
		}

		// The objects are built later, so only the validators are set here.
		Slot *slots = (Slot *)heap_alloc(sizeof(Slot) * slots_per_chunk);
		uint32_t *free_indexes = (uint32_t *)heap_alloc(sizeof(uint32_t) * slots_per_chunk);
		for (uint32_t i = 0; i < slots_per_chunk; i++) {
			slots[i].validator = FREE_SLOT;
			free_indexes[i] = slot_capacity + i;
		}
		slot_chunks[chunk_index] = slots;
		free_index_chunks[chunk_index] = free_indexes;

		store_slot_capacity(slot_capacity + slots_per_chunk);
		return true;
	}

	// Takes a free slot and returns its RID, or an empty RID when the owner is full.
	// The caller holds the lock.
	RID claim_slot() {
		if (live_count == slot_capacity && !add_chunk()) {
			return RID();
		}

		const uint32_t slot_index = free_index_at(live_count);
		const uint32_t validator = _validator_from_id(_gen_id());
		slot_at(slot_index).validator = validator | UNINITIALIZED_BIT;
		live_count++;

		return rid_from_id((uint64_t(validator) << 32) | slot_index);
	}

	// Destroys the object and returns its slot to the free list. The caller holds the lock.
	ReleaseResult release_slot(const RID &in_rid) {
		const uint32_t index = index_of(in_rid);
		if (unlikely(index >= slot_capacity)) {
			return ReleaseResult::UNKNOWN_INDEX;
		}

		Slot &slot = slot_at(index);
		if (unlikely(slot.validator & UNINITIALIZED_BIT)) {
			return ReleaseResult::UNINITIALIZED;
		}
		if (unlikely(slot.validator != validator_of(in_rid))) {
			return ReleaseResult::STALE_RID;
		}

		slot.data.~T();
		slot.validator = FREE_SLOT;

		live_count--;
		free_index_at(live_count) = index;
		return ReleaseResult::RELEASED;
	}

	// Finds the slot a RID points at. Returns nullptr for an empty RID or an index beyond
	// the capacity. The validator is for the caller to check.
	_FORCE_INLINE_ Slot *find_slot(const RID &in_rid) {
		if (in_rid == RID()) {
			return nullptr;
		}

		if constexpr (THREAD_SAFE) {
			acquire_fence();
		}

		const uint32_t index = index_of(in_rid);
		if (unlikely(index >= load_slot_capacity())) {
			return nullptr;
		}

		annotate_lookup_begin(index);
		Slot &slot = slot_at(index);
		annotate_lookup_end(index);
		annotate_acquire(&slot.validator);

		return &slot;
	}

	// Clears the uninitialized bit of a slot made by allocate_rid. Returns the raw memory
	// for the object, or nullptr when the RID is unknown, already initialized or stale.
	T *begin_initialize(const RID &in_rid) {
		Slot *slot = find_slot(in_rid);
		if (slot == nullptr) {
			return nullptr;
		}
		if (unlikely(!(slot->validator & UNINITIALIZED_BIT))) {
			RETURN_VALUE_AFTER_ERROR_MSG(nullptr, "Initializing already initialized RID");
		}
		if (unlikely((slot->validator & VALIDATOR_BITS) != validator_of(in_rid))) {
			RETURN_VALUE_AFTER_ERROR_MSG(nullptr, "Attempting to initialize the wrong RID");
		}

		slot->validator &= VALIDATOR_BITS;
		annotate_release(&slot->validator);
		annotate_acquire(&slot->data);
		return &slot->data;
	}

	void end_initialize(T *in_object) {
		if constexpr (THREAD_SAFE) {
			annotate_release(in_object);
			release_fence();
		}
	}

	String limit_message() const {
		if (description != nullptr) {
			return vformat("Element limit for RID of type '%s' reached.", String(description));
		}
		return "Element limit reached.";
	}

	// Calls the visitor with the RID of every claimed slot, in index order.
	// A slot still waiting for its object keeps the uninitialized bit in the RID it reports.
	template <typename Visitor>
	void for_each_claimed_rid(const Visitor &in_visitor) const {
		LockGuard guard(mutex);
		for (uint32_t i = 0; i < slot_capacity; i++) {
			const uint64_t validator = slot_at(i).validator;
			if (validator != FREE_SLOT) {
				in_visitor(rid_from_id((validator << 32) | i));
			}
		}
	}

	void destroy_leaked_objects() {
		for (uint32_t i = 0; i < slot_capacity; i++) {
			// A free slot also has the uninitialized bit set.
			if (!(slot_at(i).validator & UNINITIALIZED_BIT)) {
				slot_at(i).data.~T();
			}
		}
	}

public:
	RID make_rid() {
		const RID rid = allocate_rid();
		initialize_rid(rid);
		return rid;
	}

	RID make_rid(const T &in_value) {
		const RID rid = allocate_rid();
		initialize_rid(rid, in_value);
		return rid;
	}

	// Reserves a RID without building its object. Call initialize_rid afterwards.
	_FORCE_INLINE_ RID allocate_rid() {
		RID rid;
		{
			LockGuard guard(mutex);
			rid = claim_slot();
		}
		if (unlikely(rid == RID())) {
			RETURN_VALUE_AFTER_ERROR_MSG(RID(), limit_message());
		}
		return rid;
	}

	void initialize_rid(RID in_rid) {
		T *object = begin_initialize(in_rid);
		RETURN_IF_NULL(object);
		heap_new_in_place(object, T);
		end_initialize(object);
	}

	void initialize_rid(RID in_rid, const T &in_value) {
		T *object = begin_initialize(in_rid);
		RETURN_IF_NULL(object);
		heap_new_in_place(object, T(in_value));
		end_initialize(object);
	}

	// Returns nullptr for an unknown or freed RID. Using a RID before initialize_rid is an error.
	_FORCE_INLINE_ T *get_or_null(const RID &in_rid) {
		Slot *slot = find_slot(in_rid);
		if (slot == nullptr) {
			return nullptr;
		}

		if (unlikely(slot->validator != validator_of(in_rid))) {
			const bool waiting_for_object = (slot->validator & UNINITIALIZED_BIT) && slot->validator != FREE_SLOT;
			if (waiting_for_object) {
				RETURN_VALUE_AFTER_ERROR_MSG(nullptr, "Attempting to use an uninitialized RID");
			}
			return nullptr;
		}

		annotate_release(&slot->validator);
		return &slot->data;
	}

	_FORCE_INLINE_ bool owns(const RID &in_rid) const {
		LockGuard guard(mutex);
		const uint32_t index = index_of(in_rid);
		if (unlikely(index >= slot_capacity)) {
			return false;
		}
		return (slot_at(index).validator & VALIDATOR_BITS) == validator_of(in_rid);
	}

	_FORCE_INLINE_ void free(const RID &in_rid) {
		ReleaseResult result;
		{
			LockGuard guard(mutex);
			result = release_slot(in_rid);
		}
		if (likely(result == ReleaseResult::RELEASED)) {
			return;
		}
		if (result == ReleaseResult::UNINITIALIZED) {
			RETURN_AFTER_ERROR_MSG("Attempted to free an uninitialized or invalid RID");
		}
		RETURN_AFTER_ERROR();
	}

	_FORCE_INLINE_ uint32_t get_rid_count() const {
		return live_count;
	}

	LocalVector<RID> get_owned_list() const {
		LocalVector<RID> owned;
		for_each_claimed_rid([&](const RID &in_rid) { owned.push_back(in_rid); });
		return owned;
	}

	// Fast way to walk every object. The buffer needs room for get_rid_count RIDs.
	void fill_owned_buffer(RID *out_rids) const {
		uint32_t next = 0;
		for_each_claimed_rid([&](const RID &in_rid) { out_rids[next++] = in_rid; });
	}

	void set_description(const char *in_description) {
		description = in_description;
	}

	RID_Alloc(uint32_t in_target_chunk_byte_size = 65536, uint32_t in_maximum_number_of_elements = 262144) {
		slots_per_chunk = sizeof(T) > in_target_chunk_byte_size ? 1 : (in_target_chunk_byte_size / sizeof(T));
		if constexpr (THREAD_SAFE) {
			max_chunks = (in_maximum_number_of_elements / slots_per_chunk) + 1;
			slot_chunks = (Slot **)heap_alloc(sizeof(Slot *) * max_chunks);
			free_index_chunks = (uint32_t **)heap_alloc(sizeof(uint32_t *) * max_chunks);
			release_fence();
		}
	}

	~RID_Alloc() {
		if constexpr (THREAD_SAFE) {
			acquire_fence();
		}

		if (live_count) {
			print_error(vformat("ERROR: %d RID allocations of type '%s' were leaked at exit.",
					live_count, description ? description : typeid(T).name()));
			destroy_leaked_objects();
		}

		const uint32_t chunk_count = slot_capacity / slots_per_chunk;
		for (uint32_t i = 0; i < chunk_count; i++) {
			heap_free(slot_chunks[i]);
			heap_free(free_index_chunks[i]);
		}

		if (slot_chunks) {
			heap_free(slot_chunks);
			heap_free(free_index_chunks);
		}
	}
};

// The calls both public owners forward to their allocator.
template <typename Stored, bool THREAD_SAFE>
class RID_OwnerBase {
protected:
	RID_Alloc<Stored, THREAD_SAFE> alloc;

	RID_OwnerBase(uint32_t in_target_chunk_byte_size, uint32_t in_maximum_number_of_elements) :
			alloc(in_target_chunk_byte_size, in_maximum_number_of_elements) {}

public:
	_FORCE_INLINE_ RID allocate_rid() {
		return alloc.allocate_rid();
	}

	_FORCE_INLINE_ bool owns(const RID &in_rid) const {
		return alloc.owns(in_rid);
	}

	_FORCE_INLINE_ void free(const RID &in_rid) {
		alloc.free(in_rid);
	}

	_FORCE_INLINE_ uint32_t get_rid_count() const {
		return alloc.get_rid_count();
	}

	_FORCE_INLINE_ LocalVector<RID> get_owned_list() const {
		return alloc.get_owned_list();
	}

	void fill_owned_buffer(RID *out_rids) const {
		alloc.fill_owned_buffer(out_rids);
	}

	void set_description(const char *in_description) {
		alloc.set_description(in_description);
	}
};

// Owns objects that are created elsewhere. The RID stands for the pointer.
template <typename T, bool THREAD_SAFE = false>
class RID_PtrOwner : public RID_OwnerBase<T *, THREAD_SAFE> {
	using RID_OwnerBase<T *, THREAD_SAFE>::alloc;

public:
	_FORCE_INLINE_ RID make_rid(T *in_ptr) {
		return alloc.make_rid(in_ptr);
	}

	_FORCE_INLINE_ void initialize_rid(RID in_rid, T *in_ptr) {
		alloc.initialize_rid(in_rid, in_ptr);
	}

	_FORCE_INLINE_ T *get_or_null(const RID &in_rid) {
		T **ptr = alloc.get_or_null(in_rid);
		if (unlikely(!ptr)) {
			return nullptr;
		}
		return *ptr;
	}

	_FORCE_INLINE_ void replace(const RID &in_rid, T *in_new_ptr) {
		T **ptr = alloc.get_or_null(in_rid);
		RETURN_IF_NULL(ptr);
		*ptr = in_new_ptr;
	}

	RID_PtrOwner(uint32_t in_target_chunk_byte_size = 65536, uint32_t in_maximum_number_of_elements = 262144) :
			RID_OwnerBase<T *, THREAD_SAFE>(in_target_chunk_byte_size, in_maximum_number_of_elements) {}
};

// Owns the objects it creates. The RID stands for the object.
template <typename T, bool THREAD_SAFE = false>
class RID_Owner : public RID_OwnerBase<T, THREAD_SAFE> {
	using RID_OwnerBase<T, THREAD_SAFE>::alloc;

public:
	_FORCE_INLINE_ RID make_rid() {
		return alloc.make_rid();
	}

	_FORCE_INLINE_ RID make_rid(const T &in_value) {
		return alloc.make_rid(in_value);
	}

	_FORCE_INLINE_ void initialize_rid(RID in_rid) {
		alloc.initialize_rid(in_rid);
	}

	_FORCE_INLINE_ void initialize_rid(RID in_rid, const T &in_value) {
		alloc.initialize_rid(in_rid, in_value);
	}

	_FORCE_INLINE_ T *get_or_null(const RID &in_rid) {
		return alloc.get_or_null(in_rid);
	}

	RID_Owner(uint32_t in_target_chunk_byte_size = 65536, uint32_t in_maximum_number_of_elements = 262144) :
			RID_OwnerBase<T, THREAD_SAFE>(in_target_chunk_byte_size, in_maximum_number_of_elements) {}
};
