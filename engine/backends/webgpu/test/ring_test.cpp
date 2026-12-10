/**************************************************************************/
/*  ring_test.cpp                                                         */

#include "engine/backends/webgpu/test/ring_test.h"

#include "engine/backends/webgpu/webgpu_uniform_ring.h"

#include <cstdio>

using namespace WebGPU;

namespace {

int failures = 0;

void check(bool p_ok, const char *p_what) {
	if (!p_ok) {
		failures++;
		printf("FAIL %s\n", p_what);
	}
}

// A freed slot is reused, and its next owner must not look like the last one.
void check_generations() {
	Buffer first = buffer_create(16, BufferUsage::UNIFORM);
	const int first_id = first.get();
	first.reset();
	Buffer second = buffer_create(16, BufferUsage::UNIFORM);
	check((second.get() & 0xfffff) == (first_id & 0xfffff), "a freed slot is reused");
	check(second.get() != first_id, "a reused slot has a new id");
}

void check_ring() {
	UniformRing ring(1000);
	check(ring.get_capacity() == 1024, "the ring capacity rounds up to the alignment");
	const uint32_t data[75] = {};
	check(ring.push(data, 16) == 0, "the first block sits at the start");
	check(ring.push(data, 300) == 256, "a block takes whole alignments");
	check(ring.push(data, 16) == 768, "the next block follows");
	check(ring.get_used() == 1024, "the ring is full");
	check(ring.push(data, 16) == UniformRing::FULL && ring.get_overflow_count() == 1, "a full ring says so and counts it");
	ring.begin_frame();
	check(ring.push(data, 16) == 0, "a new frame starts at the front again");
	ring.flush();
}

} //namespace

int ring_test_run() {
	failures = 0;
	check_generations();
	check_ring();
	return failures;
}
