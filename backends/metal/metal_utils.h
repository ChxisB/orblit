/**************************************************************************/
/*  metal_utils.h                                                         */

#pragma once

#include "core/error/error_macros.h"

#include <os/log.h>

#include <cstdint>
#include <functional>
#include <type_traits>

/// Orblit limits the number of dynamic buffers to 8.
///
/// This is a minimum guarantee for Vulkan.
constexpr uint32_t MAX_DYNAMIC_BUFFERS = 8;

// From rendering/rendering_device/vsync/frame_queue_size
static constexpr uint32_t MAX_FRAME_COUNT = 3;

#pragma mark - Boolean flags

namespace flags {

/*! Sets the flags within the value parameter specified by the mask parameter. */
template <typename Tv, typename Tm>
void set(Tv &in_value, Tm in_mask_arg) {
	using T = std::underlying_type_t<Tv>;
	in_value = static_cast<Tv>(static_cast<T>(in_value) | static_cast<T>(in_mask_arg));
}

/*! Clears the flags within the value parameter specified by the mask parameter. */
template <typename Tv, typename Tm>
void clear(Tv &in_value, Tm in_mask_arg) {
	using T = std::underlying_type_t<Tv>;
	in_value = static_cast<Tv>(static_cast<T>(in_value) & ~static_cast<T>(in_mask_arg));
}

/*! Returns whether the specified value has any of the bits specified in mask set to 1. */
template <typename Tv, typename Tm>
static constexpr bool any(Tv in_value, const Tm in_mask_arg) {
	return ((in_value & in_mask_arg) != 0);
}

/*! Returns whether the specified value has all of the bits specified in mask set to 1. */
template <typename Tv, typename Tm>
static constexpr bool all(Tv in_value, const Tm in_mask_arg) {
	return ((in_value & in_mask_arg) == in_mask_arg);
}

} //namespace flags

#pragma mark - Alignment and Offsets

static constexpr bool is_power_of_two(uint64_t in_value) {
	return in_value && ((in_value & (in_value - 1)) == 0);
}

static constexpr uint64_t round_up_to_alignment(uint64_t in_value, uint64_t in_alignment) {
	ASSERT_IN_DEV_BUILD(is_power_of_two(in_alignment));

	if (in_alignment == 0) {
		return in_value;
	}

	uint64_t mask = in_alignment - 1;
	uint64_t aligned_value = (in_value + mask) & ~mask;

	return aligned_value;
}

template <typename F>
class Defer {
public:
	explicit Defer(F &&f) :
			func_(std::forward<F>(f)) {}
	~Defer() { func_(); }

	// Non-copyable (correct RAII semantics)
	Defer(const Defer &) = delete;
	Defer &operator=(const Defer &) = delete;

	// Movable
	Defer(Defer &&) = default;
	Defer &operator=(Defer &&) = default;

private:
	F func_;
};

// C++17 class template argument deduction.
template <typename F>
Defer(F &&) -> Defer<std::decay_t<F>>;

#define CONCAT_INTERNAL(x, y) x##y
#define CONCAT(x, y) CONCAT_INTERNAL(x, y)
#define DEFER const auto &CONCAT(defer__, __LINE__) = Defer

extern os_log_t LOG_DRIVER;
// Used for dynamic tracing.
extern os_log_t LOG_INTERVALS;

_FORCE_INLINE_ static constexpr uint32_t make_msl_version(uint32_t in_major, uint32_t in_minor = 0, uint32_t in_patch_arg = 0) {
	return (in_major * 10000) + (in_minor * 100) + in_patch_arg;
}

_FORCE_INLINE_ static constexpr void parse_msl_version(uint32_t in_version_arg, uint32_t &out_major, uint32_t &out_minor) {
	out_major = in_version_arg / 10000;
	out_minor = (in_version_arg % 10000) / 100;
}

constexpr uint32_t MSL_VERSION_23 = make_msl_version(2, 3);
constexpr uint32_t MSL_VERSION_24 = make_msl_version(2, 4);
constexpr uint32_t MSL_VERSION_30 = make_msl_version(3, 0);
constexpr uint32_t MSL_VERSION_31 = make_msl_version(3, 1);
constexpr uint32_t MSL_VERSION_32 = make_msl_version(3, 2);
constexpr uint32_t MSL_VERSION_40 = make_msl_version(4, 0);

/* MSL Language version table
 *
 * | Version |  macOS  |   iOS   |
 * |---------|---------|---------|
 * |   1.0   |         |   9.0   |
 * |   1.1   |  10.11  |   9.0   |
 * |   1.2   |  10.12  |  10.0   |
 * |   2.0   |  10.13  |  11.0   |
 * |   2.1   |  10.14  |  12.0   |
 * |   2.2   |  10.15  |  13.0   |
 * |   2.3   |  11.0   |  14.0   |
 * |   2.4   |  12.0   |  15.0   |
 * |   3.0   |  13.0   |  16.0   |
 * |   3.1   |  14.0   |  17.0   |
 * |   3.2   |  15.0   |  18.0   |
 * |   4.0   |  26.0   |  26.0   |
 * |---------|---------|---------|
 */
