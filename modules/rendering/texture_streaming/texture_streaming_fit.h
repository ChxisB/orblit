/**************************************************************************/
/*  texture_streaming_fit.h                                               */
/**************************************************************************/

#pragma once

#include "core/containers/local_vector.h"
#include "core/containers/rid.h"
#include "core/io/image.h"

// The rules that choose a mip level for each streamed texture. Level 0 is full
// resolution and a higher level is smaller. Nothing here touches the GPU.
namespace TextureStreamingFit {

struct LodRange {
	uint8_t min_lod = 0; // The sharpest level allowed.
	uint8_t max_lod = 0; // The smallest level allowed.
};

struct Candidate {
	RID state_rid;
	uint32_t width = 0;
	uint32_t height = 0;
	Image::Format format = Image::FORMAT_MAX;
	LodRange range;
	uint8_t request_mip = 0; // The level to load, held for a while.
	uint8_t view_mip = 0; // What the screen needs now.
	uint8_t target_mip = 0; // What fits.
	uint64_t unseen_msec = 0;
	uint64_t bytes = 0; // The size at target_mip.
};

// Holds the sharpest level seen and lets it drift coarser, so a turning camera
// does not reload the same texture over and over.
struct MipSmoother {
	float smoothed_mip = 15.0f;
	uint64_t last_update_msec = 0;

	float update(uint32_t in_mip, uint64_t in_now_msec, float in_decay_per_msec);
};

// Counts the bytes uploaded in one frame.
struct UploadBudget {
	uint64_t frame = 0;
	uint64_t used_bytes = 0;
	bool stalled = false; // No new frame is coming, so there is no limit.

	// Says whether the upload fits in this frame and counts it if so. The first
	// upload of a frame always fits, so a texture over the limit still loads. A
	// limit of zero means no limit.
	[[nodiscard]] bool take(uint64_t in_bytes, uint64_t in_frame, uint64_t in_limit_bytes);
};

// The size of a texture whose largest mip is `in_mip`.
[[nodiscard]] uint64_t get_bytes_at_mip(uint32_t in_width, uint32_t in_height, Image::Format in_format, uint8_t in_mip);

// The range a texture may use. Its own limits win over the project wide ones
// where the two do not overlap.
[[nodiscard]] LodRange resolve_lod_range(LodRange in_system, LodRange in_texture);

// The level to start fitting from. Detail already loaded is kept, so only the
// budget and decay shrink a texture.
[[nodiscard]] uint8_t pick_start_mip(const Candidate &in_candidate, uint8_t in_fitted_mip, uint8_t in_current_mip);

// A texture nobody asks for drops one level for every `in_msec_per_level`.
[[nodiscard]] uint8_t decay_mip(uint8_t in_mip, uint64_t in_unseen_msec, uint64_t in_msec_per_level, uint8_t in_max_lod);

// The budget used when the project leaves it at zero.
[[nodiscard]] uint32_t get_automatic_budget_mb(int64_t in_physical_bytes);

[[nodiscard]] uint64_t get_total_bytes(const LocalVector<Candidate> &in_candidates);

// Whether the view draws this texture blurrier than it asks for. One that has
// not been on screen for a moment is not drawn, so it never counts.
[[nodiscard]] bool is_miss(const Candidate &in_candidate, uint8_t in_current_mip);

// Raises the target level of the least needed textures until the total is under
// the budget. A budget of zero means no limit.
void fit_to_budget(LocalVector<Candidate> &out_candidates, uint64_t in_budget_bytes, LocalVector<Candidate *> &out_heap);

} // namespace TextureStreamingFit
