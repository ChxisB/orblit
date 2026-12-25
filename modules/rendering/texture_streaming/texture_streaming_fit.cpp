/**************************************************************************/
/*  texture_streaming_fit.cpp                                             */
/**************************************************************************/

#include "texture_streaming_fit.h"

#include "core/containers/sort_array.h"

namespace TextureStreamingFit {

namespace {

// How many levels sharper the target is than the screen needs.
int spare_levels(const Candidate &in_candidate) {
	return int(CLAMP(in_candidate.view_mip, in_candidate.range.min_lod, in_candidate.range.max_lod)) - int(in_candidate.target_mip);
}

// Puts the texture to shrink next on top of the heap. The one with the most
// spare detail goes first, then the longest unseen, then the largest.
struct ShrinkOrder {
	_FORCE_INLINE_ bool operator()(const Candidate *in_a, const Candidate *in_b) const {
		const int a_spare = spare_levels(*in_a);
		const int b_spare = spare_levels(*in_b);
		if (a_spare != b_spare) {
			return a_spare < b_spare;
		}
		if (in_a->unseen_msec != in_b->unseen_msec) {
			return in_a->unseen_msec < in_b->unseen_msec;
		}
		if (in_a->bytes != in_b->bytes) {
			return in_a->bytes < in_b->bytes;
		}
		if (in_a->target_mip != in_b->target_mip) {
			return in_a->target_mip > in_b->target_mip;
		}
		// A fixed order for equal textures, so they do not take turns.
		return in_a < in_b;
	}
};

} // namespace

float MipSmoother::update(uint32_t in_mip, uint64_t in_now_msec, float in_decay_per_msec) {
	if (last_update_msec > 0) {
		smoothed_mip = MIN(15.0f, smoothed_mip + float(in_now_msec - last_update_msec) * in_decay_per_msec);
	}
	smoothed_mip = MIN(float(in_mip), smoothed_mip);
	last_update_msec = in_now_msec;
	return smoothed_mip;
}

bool UploadBudget::take(uint64_t in_bytes, uint64_t in_frame, uint64_t in_limit_bytes) {
	if (in_frame != frame) {
		frame = in_frame;
		used_bytes = 0;
		stalled = false;
	}
	if (!stalled && in_limit_bytes > 0 && used_bytes > 0 && used_bytes + in_bytes > in_limit_bytes) {
		return false;
	}
	used_bytes += in_bytes;
	return true;
}

uint64_t get_bytes_at_mip(uint32_t in_width, uint32_t in_height, Image::Format in_format, uint8_t in_mip) {
	return Image::get_image_data_size(MAX(1u, in_width >> in_mip), MAX(1u, in_height >> in_mip), in_format, true);
}

LodRange resolve_lod_range(LodRange in_system, LodRange in_texture) {
	in_system.min_lod = MIN(in_system.min_lod, in_system.max_lod);
	in_texture.min_lod = MIN(in_texture.min_lod, in_texture.max_lod);

	const LodRange overlap = { MAX(in_system.min_lod, in_texture.min_lod), MIN(in_system.max_lod, in_texture.max_lod) };
	if (overlap.min_lod <= overlap.max_lod) {
		return overlap;
	}

	const uint8_t lod = in_system.min_lod >= in_texture.max_lod ? in_texture.max_lod : in_texture.min_lod;
	return { lod, lod };
}

uint8_t pick_start_mip(const Candidate &in_candidate, uint8_t in_fitted_mip, uint8_t in_current_mip) {
	const uint8_t min_lod = in_candidate.range.min_lod;
	const uint8_t max_lod = in_candidate.range.max_lod;
	const uint8_t wanted = CLAMP(in_candidate.request_mip, min_lod, max_lod);
	// A level outside the range is stale. An unset level is above every range.
	const uint8_t held = in_fitted_mip >= min_lod && in_fitted_mip <= max_lod ? in_fitted_mip : in_current_mip;
	return CLAMP(MIN(wanted, held), min_lod, max_lod);
}

uint8_t decay_mip(uint8_t in_mip, uint64_t in_unseen_msec, uint64_t in_msec_per_level, uint8_t in_max_lod) {
	if (in_msec_per_level == 0) {
		return in_mip;
	}
	return uint8_t(MIN(uint64_t(in_mip) + in_unseen_msec / in_msec_per_level, uint64_t(in_max_lod)));
}

// shortcut: sized from system memory, which is the GPU's memory on unified
// hardware. Ask the driver for device memory when a discrete card needs it.
uint32_t get_automatic_budget_mb(int64_t in_physical_bytes) {
	if (in_physical_bytes <= 0) {
		return 512;
	}
	return uint32_t(CLAMP(in_physical_bytes / 8 / (1024 * 1024), int64_t(256), int64_t(2048)));
}

uint64_t get_total_bytes(const LocalVector<Candidate> &in_candidates) {
	uint64_t total = 0;
	for (const Candidate &candidate : in_candidates) {
		total += candidate.bytes;
	}
	return total;
}

bool is_miss(const Candidate &in_candidate, uint8_t in_current_mip) {
	const uint8_t needed = CLAMP(in_candidate.view_mip, in_candidate.range.min_lod, in_candidate.range.max_lod);
	return in_candidate.unseen_msec < 100 && in_current_mip > needed;
}

void fit_to_budget(LocalVector<Candidate> &out_candidates, uint64_t in_budget_bytes, LocalVector<Candidate *> &out_heap) {
	uint64_t total = get_total_bytes(out_candidates);
	if (in_budget_bytes == 0 || total <= in_budget_bytes) {
		return;
	}

	// Shrink a little past the budget, so the next small change fits without
	// shrinking again.
	const uint64_t goal = in_budget_bytes - in_budget_bytes / 20;

	out_heap.clear();
	for (Candidate &candidate : out_candidates) {
		if (candidate.target_mip < candidate.range.max_lod) {
			out_heap.push_back(&candidate);
		}
	}

	SortArray<Candidate *, ShrinkOrder> sorter;
	sorter.make_heap(0, out_heap.size(), out_heap.ptr());

	int64_t heap_size = out_heap.size();
	while (total > goal && heap_size > 0) {
		sorter.pop_heap(0, heap_size, out_heap.ptr());
		heap_size--;
		Candidate *next = out_heap[heap_size];

		next->target_mip++;
		const uint64_t smaller = get_bytes_at_mip(next->width, next->height, next->format, next->target_mip);
		total -= next->bytes - smaller;
		next->bytes = smaller;

		if (next->target_mip < next->range.max_lod) {
			out_heap[heap_size] = next;
			sorter.push_heap(0, heap_size, 0, next, out_heap.ptr());
			heap_size++;
		}
	}
}

} // namespace TextureStreamingFit
