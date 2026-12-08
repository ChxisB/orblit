/**************************************************************************/
/*  test_swarm_query.h                                                    */

#pragma once

#include "../swarm_query.h"

#include "core/os/os.h"
#include "tests/test_macros.h"

namespace TestSwarmQuery {

struct Parts {
	Ref<SwarmWorld> world;
	ComponentId position = INVALID_COMPONENT;
	ComponentId velocity = INVALID_COMPONENT;
	ComponentId frozen = INVALID_COMPONENT;
};

static Parts make_parts() {
	Parts parts;
	parts.world.instantiate();
	parts.position = parts.world->register_schema("Position", { { "value", FIELD_VECTOR3 } });
	parts.velocity = parts.world->register_schema("Velocity", { { "value", FIELD_VECTOR3 } });
	parts.frozen = parts.world->register_schema("Frozen", {});
	return parts;
}

static MoteId make_mote(const Parts &in_parts, const LocalVector<ComponentId> &in_ids) {
	return in_parts.world->create_mote(ComponentSet(in_ids));
}

static uint32_t count_motes(SwarmQuery &in_query) {
	uint32_t total = 0;
	in_query.each([&](const SwarmSpan &in_span) { total += in_span.count; });
	return total;
}

TEST_CASE("[SwarmQuery] With and without pick the right motes") {
	const Parts parts = make_parts();
	make_mote(parts, { parts.position });
	make_mote(parts, { parts.position, parts.velocity });
	make_mote(parts, { parts.position, parts.velocity, parts.frozen });

	SwarmQuery moving(parts.world, { { parts.position, parts.velocity }, { parts.frozen }, {} });
	CHECK(moving.is_valid());
	CHECK(count_motes(moving) == 1);

	SwarmQuery placed(parts.world, { { parts.position }, {}, {} });
	CHECK(count_motes(placed) == 3);

	SwarmQuery loose(parts.world, { { parts.position }, { parts.velocity }, {} });
	CHECK(count_motes(loose) == 1);
}

TEST_CASE("[SwarmQuery] A query with no required component reads every table") {
	const Parts parts = make_parts();
	make_mote(parts, { parts.position });
	make_mote(parts, { parts.velocity });
	make_mote(parts, {});

	SwarmQuery all(parts.world, {});
	CHECK(count_motes(all) == 3);
}

TEST_CASE("[SwarmQuery] An optional component is a null column when the table lacks it") {
	const Parts parts = make_parts();
	make_mote(parts, { parts.position });
	make_mote(parts, { parts.position, parts.velocity });

	SwarmQuery query(parts.world, { { parts.position }, {}, { parts.velocity } });
	CHECK(query.get_column_count() == 2);
	uint32_t with_velocity = 0;
	uint32_t without_velocity = 0;
	query.each([&](const SwarmSpan &in_span) {
		CHECK(in_span.columns[0] != nullptr);
		(in_span.columns[1] ? with_velocity : without_velocity) += in_span.count;
	});
	CHECK(with_velocity == 1);
	CHECK(without_velocity == 1);
}

TEST_CASE("[SwarmQuery] Columns come in the order the caller named them") {
	const Parts parts = make_parts();
	const MoteId mote = make_mote(parts, { parts.position, parts.velocity });
	*parts.world->get_component<Vector3>(mote, parts.position) = Vector3(1, 2, 3);
	*parts.world->get_component<Vector3>(mote, parts.velocity) = Vector3(4, 5, 6);

	SwarmQuery query(parts.world, { { parts.velocity, parts.position }, {}, {} });
	query.each([&](const SwarmSpan &in_span) {
		CHECK(*reinterpret_cast<const Vector3 *>(in_span.columns[0]) == Vector3(4, 5, 6));
		CHECK(*reinterpret_cast<const Vector3 *>(in_span.columns[1]) == Vector3(1, 2, 3));
		CHECK(in_span.motes[0] == mote);
	});
}

TEST_CASE("[SwarmQuery] A write through a span shows in the world") {
	const Parts parts = make_parts();
	const MoteId first = make_mote(parts, { parts.position });
	const MoteId second = make_mote(parts, { parts.position });

	SwarmQuery query(parts.world, { { parts.position }, {}, {} });
	query.each([&](const SwarmSpan &in_span) {
		Vector3 *positions = reinterpret_cast<Vector3 *>(in_span.columns[0]);
		for (uint32_t i = 0; i < in_span.count; i++) {
			positions[i] = Vector3(real_t(i + 1), 0, 0);
		}
	});
	CHECK(parts.world->get_component<Vector3>(first, parts.position)->x == 1);
	CHECK(parts.world->get_component<Vector3>(second, parts.position)->x == 2);
}

TEST_CASE("[SwarmQuery] A tag is a null column and still counts rows") {
	const Parts parts = make_parts();
	make_mote(parts, { parts.frozen });
	make_mote(parts, { parts.frozen });

	SwarmQuery query(parts.world, { { parts.frozen }, {}, {} });
	query.each([&](const SwarmSpan &in_span) {
		CHECK(in_span.count == 2);
		CHECK(in_span.columns[0] == nullptr);
	});
}

TEST_CASE("[SwarmQuery] A query made before a table exists finds it once it does") {
	const Parts parts = make_parts();
	SwarmQuery query(parts.world, { { parts.position, parts.velocity }, {}, {} });
	CHECK(count_motes(query) == 0);
	CHECK(query.get_match_count() == 0);

	make_mote(parts, { parts.position, parts.velocity });
	CHECK(count_motes(query) == 1);
	CHECK(query.get_match_count() == 1);

	// A table that does not match leaves the list alone.
	make_mote(parts, { parts.position });
	CHECK(count_motes(query) == 1);
	CHECK(query.get_match_count() == 1);
}

TEST_CASE("[SwarmQuery] A mote that moves into a matching table is found") {
	const Parts parts = make_parts();
	const MoteId mote = make_mote(parts, { parts.position });
	SwarmQuery query(parts.world, { { parts.position, parts.velocity }, {}, {} });
	CHECK(count_motes(query) == 0);

	CHECK(parts.world->add_component(mote, parts.velocity));
	CHECK(count_motes(query) == 1);
	CHECK(parts.world->remove_component(mote, parts.velocity));
	CHECK(count_motes(query) == 0);
}

TEST_CASE("[SwarmQuery] A pass over no motes calls nothing") {
	const Parts parts = make_parts();
	const MoteId mote = make_mote(parts, { parts.position });
	SwarmQuery query(parts.world, { { parts.position }, {}, {} });
	CHECK(count_motes(query) == 1);

	CHECK(parts.world->destroy_mote(mote));
	uint32_t calls = 0;
	query.each([&](const SwarmSpan &) { calls++; });
	CHECK(calls == 0);
	CHECK(query.get_match_count() == 1);
}

TEST_CASE("[SwarmQuery] Bad terms are refused and match nothing") {
	const Parts parts = make_parts();
	make_mote(parts, { parts.position });
	MUTE_ERROR_PRINTING;

	SwarmQuery twice(parts.world, { { parts.position, parts.position }, {}, {} });
	CHECK_FALSE(twice.is_valid());
	CHECK(count_motes(twice) == 0);

	SwarmQuery both(parts.world, { { parts.position }, { parts.position }, {} });
	CHECK_FALSE(both.is_valid());

	SwarmQuery unknown(parts.world, { { parts.position, 99 }, {}, {} });
	CHECK_FALSE(unknown.is_valid());

	SwarmQuery no_world(Ref<SwarmWorld>(), {});
	CHECK_FALSE(no_world.is_valid());

	LocalVector<ComponentId> many;
	for (uint32_t i = 0; i <= SwarmSpan::MAX_COLUMNS; i++) {
		many.push_back(parts.world->register_schema(vformat("Extra%d", i), {}));
	}
	SwarmQuery too_many(parts.world, { std::move(many), {}, {} });
	CHECK_FALSE(too_many.is_valid());
	UNMUTE_ERROR_PRINTING;
}

// Timings print and nothing is asserted. Run with --test --test-case="*SwarmBench*" --no-skip.
static void bench_pass(uint32_t in_count) {
	const Parts parts = make_parts();
	const ComponentSet set(LocalVector<ComponentId>({ parts.position, parts.velocity }));
	for (uint32_t i = 0; i < in_count; i++) {
		const MoteId mote = parts.world->create_mote(set);
		*parts.world->get_component<Vector3>(mote, parts.velocity) = Vector3(1, 1, 1);
	}
	SwarmQuery query(parts.world, { { parts.position, parts.velocity }, {}, {} });
	constexpr int PASSES = 10;
	const uint64_t start = OS::get_singleton()->get_ticks_usec();
	for (int pass = 0; pass < PASSES; pass++) {
		query.each([](const SwarmSpan &in_span) {
			Vector3 *positions = reinterpret_cast<Vector3 *>(in_span.columns[0]);
			const Vector3 *velocities = reinterpret_cast<const Vector3 *>(in_span.columns[1]);
			for (uint32_t i = 0; i < in_span.count; i++) {
				positions[i] += velocities[i] * real_t(0.016);
			}
		});
	}
	const uint64_t elapsed = OS::get_singleton()->get_ticks_usec() - start;
	print_line(vformat("SwarmBench %d motes: pass %.2f ns a mote", in_count, elapsed * 1000.0 / (double(in_count) * PASSES)));
}

TEST_CASE("[SwarmBench] Pass at 1000 motes" * doctest::skip(true)) {
	bench_pass(1000);
}

TEST_CASE("[SwarmBench] Pass at 100000 motes" * doctest::skip(true)) {
	bench_pass(100000);
}

TEST_CASE("[SwarmBench] Pass at 1000000 motes" * doctest::skip(true)) {
	bench_pass(1000000);
}

} // namespace TestSwarmQuery
