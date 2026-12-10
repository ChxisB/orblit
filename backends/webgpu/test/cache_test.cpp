/**************************************************************************/
/*  cache_test.cpp                                                        */

#include "backends/webgpu/test/cache_test.h"

#include "backends/webgpu/webgpu_state_cache.h"

#include <cstdio>

using namespace WebGPU;

namespace {

int failures = 0;

void check(bool in_ok_arg, const char *in_what) {
	if (!in_ok_arg) {
		failures++;
		printf("FAIL %s\n", in_what);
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

struct GroupFixture {
	BindGroupLayout layout;
	std::vector<uint32_t> key;

	GroupFixture() {
		const BindGroupLayoutEntry entry = BindGroupLayoutEntry::buffer(0, ShaderStage::FRAGMENT, BufferBindingType::UNIFORM);
		layout = bind_group_layout_create(&entry, 1);
	}

	const BindGroup &acquire(KeyCache<BindGroup> &out_cache, const Buffer &in_buffer_arg) {
		const BindGroupEntry bind = BindGroupEntry::buffer(0, in_buffer_arg, 0, 16);
		bind_group_key(layout, &bind, 1, key);
		return out_cache.acquire(key, [&]() { return bind_group_create(layout, &bind, 1); });
	}
};

void check_key_cache() {
	GroupFixture fixture;
	KeyCache<BindGroup> cache;
	Buffer a = buffer_create(256, BufferUsage::UNIFORM);
	Buffer b = buffer_create(256, BufferUsage::UNIFORM);
	const int group_a = fixture.acquire(cache, a).get();
	check(fixture.acquire(cache, a).get() == group_a, "the same resources give the same bind group");
	check(fixture.acquire(cache, b).get() != group_a, "other resources give another bind group");
	check(cache.hit_count() == 1 && cache.miss_count() == 2 && cache.size() == 2, "the cache counted one hit and two misses");

	a.reset();
	Buffer c = buffer_create(256, BufferUsage::UNIFORM);
	check(fixture.acquire(cache, c).get() != group_a, "a new buffer in the freed slot does not get the old bind group");
	check(cache.miss_count() == 3, "the new buffer was a miss");

	for (int i = 0; i < 32; i++) {
		cache.begin_frame(2);
		static_cast<void>(fixture.acquire(cache, c));
	}
	check(cache.size() == 1, "entries unused for a while are dropped and the used one stays");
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

int cache_test_run() {
	failures = 0;
	check_generations();
	check_key_cache();
	check_ring();
	return failures;
}
