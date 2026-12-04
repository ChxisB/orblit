/**************************************************************************/
/*  safe_refcount.h                                                       */

#pragma once

#include "core/typedefs.h"

#ifdef DEV_ENABLED
#include "core/error/error_macros.h"
#endif

#include <atomic>
#include <type_traits> // IWYU pragma: keep // Used in macro.

// Design goals for these classes:
// - No automatic conversions or arithmetic operators,
//   to keep explicit the use of atomics everywhere.
// - The first initialization is performed without
//   release semantics to avoid static initialization
//   race conditions. This trades for theoretical
//   initial synchronization issues, but it's the same
//   trade the stdlib made, and should occur only
//   in "fairly contrived scenarios" (compare LWG 846
//   and LWG 1478 via open-std.org).

// These are used in very specific areas of the engine where it's critical that these guarantees are held
#define SAFE_NUMERIC_TYPE_PUN_GUARANTEES(m_type) \
	static_assert(sizeof(SafeNumeric<m_type>) == sizeof(m_type)); \
	static_assert(alignof(SafeNumeric<m_type>) == alignof(m_type)); \
	static_assert(std::is_trivially_destructible_v<std::atomic<m_type>>);
#define SAFE_FLAG_TYPE_PUN_GUARANTEES \
	static_assert(sizeof(SafeFlag) == sizeof(bool)); \
	static_assert(alignof(SafeFlag) == alignof(bool));

template <typename T>
class SafeNumeric {
	std::atomic<T> value;

	static_assert(std::atomic<T>::is_always_lock_free);

public:
	_ALWAYS_INLINE_ void set(T in_value) {
		value.store(in_value, std::memory_order_release);
	}

	_ALWAYS_INLINE_ T get() const {
		return value.load(std::memory_order_acquire);
	}

	_ALWAYS_INLINE_ T increment() {
		return value.fetch_add(1, std::memory_order_acq_rel) + 1;
	}

	// Returns the original value instead of the new one
	_ALWAYS_INLINE_ T postincrement() {
		return value.fetch_add(1, std::memory_order_acq_rel);
	}

	_ALWAYS_INLINE_ T decrement() {
		return value.fetch_sub(1, std::memory_order_acq_rel) - 1;
	}

	// Returns the original value instead of the new one
	_ALWAYS_INLINE_ T postdecrement() {
		return value.fetch_sub(1, std::memory_order_acq_rel);
	}

	_ALWAYS_INLINE_ T add(T in_value) {
		return value.fetch_add(in_value, std::memory_order_acq_rel) + in_value;
	}

	// Returns the original value instead of the new one
	_ALWAYS_INLINE_ T postadd(T in_value) {
		return value.fetch_add(in_value, std::memory_order_acq_rel);
	}

	_ALWAYS_INLINE_ T sub(T in_value) {
		return value.fetch_sub(in_value, std::memory_order_acq_rel) - in_value;
	}

	_ALWAYS_INLINE_ T bit_or(T in_value) {
		return value.fetch_or(in_value, std::memory_order_acq_rel);
	}
	_ALWAYS_INLINE_ T bit_and(T in_value) {
		return value.fetch_and(in_value, std::memory_order_acq_rel);
	}

	_ALWAYS_INLINE_ T bit_xor(T in_value) {
		return value.fetch_xor(in_value, std::memory_order_acq_rel);
	}

	// Returns the original value instead of the new one
	_ALWAYS_INLINE_ T postsub(T in_value) {
		return value.fetch_sub(in_value, std::memory_order_acq_rel);
	}

	_ALWAYS_INLINE_ T exchange_if_greater(T in_value) {
		T tmp = value.load(std::memory_order_acquire);
		while (true) {
			if (tmp >= in_value) {
				return tmp; // already greater, or equal
			}

			if (value.compare_exchange_weak(tmp, in_value, std::memory_order_acq_rel)) {
				return in_value;
			}
		}
	}

	_ALWAYS_INLINE_ T conditional_increment() {
		T c = value.load(std::memory_order_acquire);
		while (true) {
			if (c == 0) {
				return 0;
			}
			if (value.compare_exchange_weak(c, c + 1, std::memory_order_acq_rel)) {
				return c + 1;
			}
		}
	}

	_ALWAYS_INLINE_ explicit constexpr SafeNumeric(T in_value = static_cast<T>(0)) :
			value(in_value) {}
};

class SafeFlag {
	std::atomic_bool flag;

	static_assert(std::atomic_bool::is_always_lock_free);

public:
	_ALWAYS_INLINE_ bool is_set() const {
		return flag.load(std::memory_order_acquire);
	}

	_ALWAYS_INLINE_ void set() {
		flag.store(true, std::memory_order_release);
	}

	_ALWAYS_INLINE_ bool set_if_clear() {
		return !flag.exchange(true, std::memory_order_acq_rel);
	}

	_ALWAYS_INLINE_ void clear() {
		flag.store(false, std::memory_order_release);
	}

	_ALWAYS_INLINE_ bool clear_if_set() {
		return flag.exchange(false, std::memory_order_acq_rel);
	}

	_ALWAYS_INLINE_ void set_to(bool in_value) {
		flag.store(in_value, std::memory_order_release);
	}

	_ALWAYS_INLINE_ explicit constexpr SafeFlag(bool in_value = false) :
			flag(in_value) {}
};

class SafeRefCount {
	SafeNumeric<uint32_t> count;

#ifdef DEV_ENABLED
	_ALWAYS_INLINE_ void _check_unref_safety() {
		// This won't catch every misuse, but it's better than nothing.
		CRASH_IF_MSG(count.get() == 0,
				"Trying to unreference a SafeRefCount which is already zero is wrong and a symptom of it being misused.\n"
				"Upon a SafeRefCount reaching zero any object whose lifetime is tied to it, as well as the ref count itself, must be destroyed.\n"
				"Moreover, to guarantee that, no multiple threads should be racing to do the final unreferencing to zero.");
	}
#endif

public:
	_ALWAYS_INLINE_ bool ref() { // true on success
		return count.conditional_increment() != 0;
	}

	_ALWAYS_INLINE_ uint32_t refval() { // none-zero on success
		return count.conditional_increment();
	}

	_ALWAYS_INLINE_ bool unref() { // true if must be disposed of
#ifdef DEV_ENABLED
		_check_unref_safety();
#endif
		return count.decrement() == 0;
	}

	_ALWAYS_INLINE_ uint32_t unrefval() { // 0 if must be disposed of
#ifdef DEV_ENABLED
		_check_unref_safety();
#endif
		return count.decrement();
	}

	_ALWAYS_INLINE_ uint32_t get() const {
		return count.get();
	}

	_ALWAYS_INLINE_ void init(uint32_t in_value = 1) {
		count.set(in_value);
	}
};
