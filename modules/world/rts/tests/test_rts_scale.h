/**************************************************************************/
/*  test_rts_scale.h                                                      */

#pragma once

#include "test_rts_unit.h"

#include "core/math/random_pcg.h"
#include "core/os/os.h"
#include "core/string/print_string.h"

namespace TestRtsScale {

using TestRtsUnit::Rig;

constexpr int TICKS = 3;
// Meters of map side for each unit, so the crowd is as thick at every size.
constexpr float SPACING = 5.0f;
// A size that takes longer than this stops the run, so a slow build still ends.
constexpr uint64_t BUDGET_USEC = 30000000;

struct Sample {
	int count = 0;
	double spawn_us = 0.0;
	double vision_ms = 0.0;
	double step_ms = 0.0;
	double death_us = 0.0;
	double bytes = 0.0;
	uint64_t total_us = 0;
};

static uint64_t now() {
	return OS::get_singleton()->get_ticks_usec();
}

// Lays the units out on a square of even density, half of them on each team.
static void fill(Rig &in_rig, int in_count, LocalVector<RtsUnit3D *> &out_units) {
	const float half = Math::sqrt(float(in_count)) * SPACING * 0.5f;
	in_rig.match->set_map_rect(Rect2(-half - 8.0f, -half - 8.0f, 2.0f * half + 16.0f, 2.0f * half + 16.0f));
	const Ref<RtsUnitDefinition> definition = TestRtsUnit::make_fighter(1e9f, 1.0f);
	RandomPCG random(7);
	for (int i = 0; i < in_count; i++) {
		const Vector3 at(random.random(-half, half), 0.0f, random.random(-half, half));
		out_units.push_back(in_rig.spawn(definition, i % 2, at));
	}
}

static Sample measure(int in_count) {
	Sample sample;
	sample.count = in_count;
	const uint64_t begin = now();
	Rig rig;
	LocalVector<RtsUnit3D *> units;
	const uint64_t memory = OS::get_singleton()->get_static_memory_usage();
	uint64_t mark = now();
	fill(rig, in_count, units);
	sample.spawn_us = double(now() - mark) / in_count;
	sample.bytes = double(OS::get_singleton()->get_static_memory_usage() - memory) / in_count;

	mark = now();
	for (int i = 0; i < TICKS; i++) {
		rig.match->refresh_vision();
	}
	sample.vision_ms = double(now() - mark) / 1000.0 / TICKS;

	mark = now();
	for (int i = 0; i < TICKS; i++) {
		for (RtsUnit3D *unit : units) {
			unit->step_orders(TestRtsUnit::TICK);
		}
	}
	sample.step_ms = double(now() - mark) / 1000.0 / TICKS;

	mark = now();
	for (RtsUnit3D *unit : units) {
		unit->take_damage(1e10f);
	}
	sample.death_us = double(now() - mark) / in_count;
	sample.total_us = now() - begin;
	return sample;
}

// Run it with --no-skip --test-case="*RtsScale*". It prints one row for each crowd size and checks nothing, so it
// stays out of the normal suite. Compare rows of two builds back to back, never against an older table.
TEST_CASE("[Stage][RtsScale] What a crowd costs at each size" * doctest::skip()) {
	print_line("units  spawn us/unit  vision ms  step ms/tick  death us/unit  bytes/unit");
	for (const int count : { 1000, 2000, 4000, 8000, 16000, 32000, 64000, 128000 }) {
		const Sample s = measure(count);
		print_line(vformat("%6d  %13.2f  %9.3f  %12.3f  %13.2f  %10.0f", s.count, s.spawn_us, s.vision_ms, s.step_ms, s.death_us, s.bytes));
		if (s.total_us > BUDGET_USEC) {
			break;
		}
	}
}

} // namespace TestRtsScale
