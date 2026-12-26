/**************************************************************************/
/*  test_texture_streaming.h                                              */
/**************************************************************************/

#pragma once

#include "../texture_streaming_fit.h"

#include "tests/test_macros.h"

namespace TestTextureStreaming {

using namespace TextureStreamingFit;

static Candidate make_candidate(uint8_t in_request_mip, uint64_t in_unseen_msec) {
	Candidate candidate;
	candidate.width = 1024;
	candidate.height = 1024;
	candidate.format = Image::FORMAT_RGBA8;
	candidate.range = { 0, 3 };
	candidate.request_mip = in_request_mip;
	candidate.view_mip = in_request_mip;
	candidate.unseen_msec = in_unseen_msec;
	candidate.bytes = get_bytes_at_mip(1024, 1024, Image::FORMAT_RGBA8, 0);
	return candidate;
}

TEST_CASE("[TextureStreaming] A texture's own limits win where the two ranges miss") {
	const LodRange overlap = resolve_lod_range({ 0, 3 }, { 1, 13 });
	CHECK(overlap.min_lod == 1);
	CHECK(overlap.max_lod == 3);

	const LodRange above = resolve_lod_range({ 0, 3 }, { 5, 13 });
	CHECK(above.min_lod == 5);
	CHECK(above.max_lod == 5);

	const LodRange below = resolve_lod_range({ 4, 6 }, { 0, 2 });
	CHECK(below.min_lod == 2);
	CHECK(below.max_lod == 2);
}

TEST_CASE("[TextureStreaming] An unseen texture drops a level at a steady rate") {
	CHECK(decay_mip(1, 4999, 5000, 3) == 1);
	CHECK(decay_mip(1, 5000, 5000, 3) == 2);
	CHECK(decay_mip(1, 60000, 5000, 3) == 3);
	CHECK(decay_mip(1, 60000, 0, 3) == 1);
}

TEST_CASE("[TextureStreaming] A sharp request is held, then drifts coarser") {
	MipSmoother smoother;
	CHECK(smoother.update(1, 1000, 0.001f) == doctest::Approx(1.0f));
	CHECK(smoother.update(5, 1500, 0.001f) == doctest::Approx(1.5f));
	CHECK(smoother.update(0, 1600, 0.001f) == doctest::Approx(0.0f));
}

TEST_CASE("[TextureStreaming] A set under budget is left alone") {
	LocalVector<Candidate> candidates = { make_candidate(0, 0), make_candidate(0, 0) };
	LocalVector<Candidate *> heap;
	fit_to_budget(candidates, get_total_bytes(candidates), heap);
	CHECK(candidates[0].target_mip == 0);
	CHECK(candidates[1].target_mip == 0);

	fit_to_budget(candidates, 0, heap);
	CHECK(candidates[0].target_mip == 0);
}

TEST_CASE("[TextureStreaming] The longest unseen texture shrinks first") {
	LocalVector<Candidate> candidates = { make_candidate(0, 0), make_candidate(0, 1000) };
	LocalVector<Candidate *> heap;
	const uint64_t budget = get_total_bytes(candidates) * 3 / 4;
	fit_to_budget(candidates, budget, heap);
	CHECK(candidates[0].target_mip == 0);
	CHECK(candidates[1].target_mip > 0);
	CHECK(get_total_bytes(candidates) <= budget);
}

TEST_CASE("[TextureStreaming] A texture sharper than asked shrinks before an older one") {
	LocalVector<Candidate> candidates = { make_candidate(2, 0), make_candidate(0, 1000) };
	LocalVector<Candidate *> heap;
	const uint64_t budget = get_total_bytes(candidates) * 3 / 4;
	fit_to_budget(candidates, budget, heap);
	CHECK(candidates[0].target_mip > 0);
	CHECK(candidates[1].target_mip == 0);
	CHECK(get_total_bytes(candidates) <= budget);
}

TEST_CASE("[TextureStreaming] A texture the camera has moved away from shrinks first") {
	LocalVector<Candidate> candidates = { make_candidate(0, 0), make_candidate(0, 0) };
	candidates[1].view_mip = 2;
	LocalVector<Candidate *> heap;
	fit_to_budget(candidates, get_total_bytes(candidates) * 3 / 4, heap);
	CHECK(candidates[0].target_mip == 0);
	CHECK(candidates[1].target_mip > 0);
}

TEST_CASE("[TextureStreaming] One byte over the budget is enough to shrink") {
	LocalVector<Candidate> candidates = { make_candidate(0, 0), make_candidate(0, 0) };
	LocalVector<Candidate *> heap;
	const uint64_t budget = get_total_bytes(candidates) - 1;
	fit_to_budget(candidates, budget, heap);
	CHECK(get_total_bytes(candidates) <= budget);
}

TEST_CASE("[TextureStreaming] Nothing shrinks past its smallest level") {
	LocalVector<Candidate> candidates = { make_candidate(0, 0), make_candidate(0, 0) };
	LocalVector<Candidate *> heap;
	fit_to_budget(candidates, 1, heap);
	CHECK(candidates[0].target_mip == 3);
	CHECK(candidates[1].target_mip == 3);
}

TEST_CASE("[TextureStreaming] Uploads are limited by bytes in each frame") {
	UploadBudget budget;
	CHECK(budget.take(100, 1, 80));
	CHECK_FALSE(budget.take(1, 1, 80));
	CHECK(budget.take(50, 2, 80));
	CHECK(budget.take(30, 2, 80));
	CHECK_FALSE(budget.take(1, 2, 80));
	CHECK(budget.take(1000, 2, 0));
}

TEST_CASE("[TextureStreaming] The automatic budget follows the machine's memory") {
	const int64_t gigabyte = 1024 * 1024 * 1024;
	CHECK(get_automatic_budget_mb(-1) == 512);
	CHECK(get_automatic_budget_mb(gigabyte) == 256);
	CHECK(get_automatic_budget_mb(8 * gigabyte) == 1024);
	CHECK(get_automatic_budget_mb(64 * gigabyte) == 2048);
}

TEST_CASE("[TextureStreaming] Fitting starts from detail already held") {
	const Candidate candidate = make_candidate(2, 0);
	CHECK(pick_start_mip(candidate, 1, 3) == 1);
	CHECK(pick_start_mip(candidate, UINT8_MAX, 1) == 1);
	CHECK(pick_start_mip(candidate, UINT8_MAX, UINT8_MAX) == 2);
	CHECK(pick_start_mip(candidate, 3, 0) == 2);
}

TEST_CASE("[TextureStreaming] A stalled frame loop lifts the upload limit") {
	UploadBudget budget;
	CHECK(budget.take(60, 1, 100));
	CHECK_FALSE(budget.take(60, 1, 100));
	budget.stalled = true;
	CHECK(budget.take(60, 1, 100));
	CHECK(budget.take(60, 2, 100));
	CHECK_FALSE(budget.take(60, 2, 100));
}

TEST_CASE("[TextureStreaming] Only a texture on screen can be a miss") {
	Candidate candidate = make_candidate(1, 0);
	CHECK(is_miss(candidate, 2));
	CHECK_FALSE(is_miss(candidate, 1));
	candidate.unseen_msec = 1000;
	CHECK_FALSE(is_miss(candidate, 2));
}

} // namespace TestTextureStreaming
