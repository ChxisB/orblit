/**************************************************************************/
/*  test_swarm_world.h                                                    */

#pragma once

#include "../component_registry.h"
#include "../component_set.h"
#include "../mote_id.h"
#include "../swarm_world.h"

#include "core/os/os.h"
#include "tests/test_macros.h"

namespace TestSwarmWorld {

struct TestBody {
	Vector3 position;
	float mass = 1.0f;
	bool awake = true;
};

static Ref<SwarmWorld> make_world() {
	Ref<SwarmWorld> world;
	world.instantiate();
	return world;
}

static ComponentId add_position(const Ref<SwarmWorld> &in_world) {
	return in_world->register_schema("Position", { { "value", FIELD_VECTOR3 } });
}

static ComponentId add_velocity(const Ref<SwarmWorld> &in_world) {
	return in_world->register_schema("Velocity", { { "value", FIELD_VECTOR3 } });
}

static Vector3 *position_of(const Ref<SwarmWorld> &in_world, MoteId in_mote, ComponentId in_position) {
	return in_world->get_component<Vector3>(in_mote, in_position);
}

TEST_CASE("[SwarmWorld] A mote id keeps its two halves and the zero value is invalid") {
	const MoteId none;
	CHECK_FALSE(none.is_valid());
	CHECK(none.get_bits() == 0);

	const MoteId id(7, 3);
	CHECK(id.is_valid());
	CHECK(id.get_index() == 7);
	CHECK(id.get_generation() == 3);
	CHECK(MoteId::from_bits(id.get_bits()) == id);
	CHECK(id != MoteId(7, 4));
	CHECK_FALSE(MoteId(7, 0).is_valid());
}

TEST_CASE("[SwarmWorld] The generation after the largest one skips zero") {
	CHECK(MoteId::next_generation(1) == 2);
	CHECK(MoteId::next_generation(UINT32_MAX) == 1);
}

TEST_CASE("[SwarmWorld] A component set is sorted, has no repeats and hashes by content") {
	const ComponentSet a(LocalVector<ComponentId>({ 5, 2, 9, 2 }));
	const ComponentSet b(LocalVector<ComponentId>({ 9, 5, 2 }));
	CHECK(a.size() == 3);
	CHECK(a.get(0) == 2);
	CHECK(a.get(2) == 9);
	CHECK(a == b);
	CHECK(a.hash() == b.hash());
	CHECK(a.find(5) == 1);
	CHECK(a.find(4) == -1);
	CHECK(a.with(4).size() == 4);
	CHECK(a.with(5) == a);
	CHECK(a.without(5).size() == 2);
	CHECK(a.without(4) == a);
	CHECK(a.without(2).without(5).without(9) == ComponentSet());
}

TEST_CASE("[SwarmWorld] A schema lays its fields out in order with natural alignment") {
	Ref<SwarmWorld> world = make_world();
	const ComponentId id = world->register_schema("Body", { { "awake", FIELD_BOOL }, { "mass", FIELD_FLOAT }, { "position", FIELD_VECTOR3 }, { "owner", FIELD_MOTE } });
	REQUIRE(id != INVALID_COMPONENT);
	const SwarmComponent &info = world->get_component_info(id);
	CHECK(info.fields.size() == 4);
	CHECK(info.fields[0].offset == 0);
	CHECK(info.fields[1].offset == 4);
	CHECK(info.fields[2].offset % alignof(Vector3) == 0);
	CHECK(info.fields[2].offset >= 8);
	CHECK(info.fields[3].offset % 8 == 0);
	CHECK(info.size % info.align == 0);
	CHECK(info.size >= info.fields[3].offset + 8);
	CHECK(info.defaults.size() == info.size);
	CHECK(world->find_component("Body") == id);
	CHECK(world->find_component("Missing") == INVALID_COMPONENT);
}

TEST_CASE("[SwarmWorld] A vector field is as wide as the build makes it") {
	Ref<SwarmWorld> world = make_world();
	const ComponentId id = world->register_schema("Place", { { "transform", FIELD_TRANSFORM3D }, { "turn", FIELD_QUATERNION } });
	REQUIRE(id != INVALID_COMPONENT);
	const SwarmComponent &info = world->get_component_info(id);
	CHECK(info.size == sizeof(Transform3D) + sizeof(Quaternion));
	CHECK(info.fields[1].offset == sizeof(Transform3D));
}

TEST_CASE("[SwarmWorld] A new component holds the default of each field type") {
	Ref<SwarmWorld> world = make_world();
	const ComponentId id = world->register_schema("Look", { { "turn", FIELD_QUATERNION }, { "place", FIELD_TRANSFORM3D }, { "tint", FIELD_COLOR }, { "count", FIELD_INT }, { "on", FIELD_BOOL }, { "target", FIELD_MOTE } });
	const MoteId mote = world->create_mote(ComponentSet(LocalVector<ComponentId>({ id })));
	const SwarmComponent &info = world->get_component_info(id);
	const uint8_t *data = world->get_component_data(mote, id);
	REQUIRE(data != nullptr);

	Quaternion turn;
	memcpy(&turn, data + info.fields[0].offset, sizeof(Quaternion));
	CHECK(turn == Quaternion());
	Transform3D place;
	memcpy(&place, data + info.fields[1].offset, sizeof(Transform3D));
	CHECK(place == Transform3D());
	Color tint(0.5, 0.5, 0.5, 0.5);
	memcpy(&tint, data + info.fields[2].offset, sizeof(Color));
	CHECK(tint == Color(0, 0, 0, 1));
	int64_t count = 1;
	memcpy(&count, data + info.fields[3].offset, sizeof(int64_t));
	CHECK(count == 0);
	CHECK(data[info.fields[4].offset] == 0);
	uint64_t target = 1;
	memcpy(&target, data + info.fields[5].offset, sizeof(uint64_t));
	CHECK(MoteId::from_bits(target) == MoteId());
}

TEST_CASE("[SwarmWorld] A schema with no fields is a tag with no data") {
	Ref<SwarmWorld> world = make_world();
	const ComponentId tag = world->register_schema("Frozen", {});
	const ComponentId position = add_position(world);
	REQUIRE(tag != INVALID_COMPONENT);
	CHECK(world->get_component_info(tag).is_tag());

	const MoteId mote = world->create_mote(ComponentSet(LocalVector<ComponentId>({ tag, position })));
	CHECK(world->has_component(mote, tag));
	CHECK(world->get_component_data(mote, tag) == nullptr);
	const Archetype &archetype = world->get_archetype(1);
	CHECK(archetype.get_column_stride(archetype.find_column(tag)) == 0);
	CHECK(archetype.get_column_data(archetype.find_column(tag)) == nullptr);
	CHECK(archetype.get_column_data(archetype.find_column(position)) != nullptr);
}

TEST_CASE("[SwarmWorld] A name takes one layout and a bad schema is refused") {
	Ref<SwarmWorld> world = make_world();
	const ComponentId position = add_position(world);
	CHECK(add_position(world) == position);
	CHECK(world->get_component_count() == 1);

	MUTE_ERROR_PRINTING;
	CHECK(world->register_schema("Position", { { "value", FIELD_VECTOR2 } }) == INVALID_COMPONENT);
	CHECK(world->register_schema("", { { "value", FIELD_INT } }) == INVALID_COMPONENT);
	CHECK(world->register_schema("Twice", { { "a", FIELD_INT }, { "a", FIELD_FLOAT } }) == INVALID_COMPONENT);
	CHECK(world->register_schema("Nameless", { { "", FIELD_INT } }) == INVALID_COMPONENT);
	UNMUTE_ERROR_PRINTING;
	CHECK(world->get_component_count() == 1);
}

TEST_CASE("[SwarmWorld] A native struct registers with its own layout") {
	Ref<SwarmWorld> world = make_world();
	const ComponentId id = world->register_native<TestBody>("Body", { { "position", FIELD_VECTOR3, offsetof(TestBody, position) }, { "mass", FIELD_FLOAT, offsetof(TestBody, mass) }, { "awake", FIELD_BOOL, offsetof(TestBody, awake) } });
	REQUIRE(id != INVALID_COMPONENT);
	CHECK(world->get_component_info(id).size == sizeof(TestBody));

	const MoteId mote = world->create_mote(ComponentSet(LocalVector<ComponentId>({ id })));
	TestBody *body = world->get_component<TestBody>(mote, id);
	REQUIRE(body != nullptr);
	CHECK(body->mass == 1.0f);
	CHECK(body->awake);
	body->position = Vector3(1, 2, 3);
	CHECK(world->get_component<TestBody>(mote, id)->position == Vector3(1, 2, 3));
}

TEST_CASE("[SwarmWorld] A native field that leaves the struct or breaks alignment is refused") {
	Ref<SwarmWorld> world = make_world();
	MUTE_ERROR_PRINTING;
	CHECK(world->register_native<TestBody>("Past", { { "position", FIELD_VECTOR3, sizeof(TestBody) } }) == INVALID_COMPONENT);
	CHECK(world->register_native<TestBody>("Odd", { { "mass", FIELD_FLOAT, 2 } }) == INVALID_COMPONENT);
	CHECK(world->register_native<TestBody>("Over", { { "a", FIELD_VECTOR3, 0 }, { "b", FIELD_FLOAT, 4 } }) == INVALID_COMPONENT);
	UNMUTE_ERROR_PRINTING;
	CHECK(world->get_component_count() == 0);
}

TEST_CASE("[SwarmWorld] A mote that was destroyed stays dead and its slot comes back with a new generation") {
	Ref<SwarmWorld> world = make_world();
	const ComponentId position = add_position(world);
	const ComponentSet set(LocalVector<ComponentId>({ position }));

	const MoteId first = world->create_mote(set);
	CHECK(world->is_alive(first));
	CHECK(world->get_mote_count() == 1);
	CHECK(world->destroy_mote(first));
	CHECK_FALSE(world->is_alive(first));
	CHECK(world->get_mote_count() == 0);

	const MoteId second = world->create_mote(set);
	CHECK(second.get_index() == first.get_index());
	CHECK(second.get_generation() != first.get_generation());
	CHECK_FALSE(world->is_alive(first));
	CHECK(world->is_alive(second));

	MUTE_ERROR_PRINTING;
	CHECK_FALSE(world->destroy_mote(first));
	CHECK_FALSE(world->add_component(first, position));
	CHECK(world->get_component_data(first, position) == nullptr);
	UNMUTE_ERROR_PRINTING;
	CHECK_FALSE(world->has_component(first, position));
	CHECK(world->is_alive(second));
}

TEST_CASE("[SwarmWorld] Adding a component keeps the values the mote already had") {
	Ref<SwarmWorld> world = make_world();
	const ComponentId position = add_position(world);
	const ComponentId velocity = add_velocity(world);

	const MoteId mote = world->create_mote(ComponentSet(LocalVector<ComponentId>({ position })));
	*position_of(world, mote, position) = Vector3(4, 5, 6);
	CHECK(world->add_component(mote, velocity));
	CHECK(world->add_component(mote, velocity));

	CHECK(world->has_component(mote, velocity));
	CHECK(*position_of(world, mote, position) == Vector3(4, 5, 6));
	CHECK(*world->get_component<Vector3>(mote, velocity) == Vector3());
}

TEST_CASE("[SwarmWorld] Removing a component drops its data and keeps the rest") {
	Ref<SwarmWorld> world = make_world();
	const ComponentId position = add_position(world);
	const ComponentId velocity = add_velocity(world);

	const MoteId mote = world->create_mote(ComponentSet(LocalVector<ComponentId>({ position, velocity })));
	*position_of(world, mote, position) = Vector3(1, 1, 1);
	CHECK(world->remove_component(mote, velocity));
	CHECK(world->remove_component(mote, velocity));
	CHECK_FALSE(world->has_component(mote, velocity));
	CHECK(*position_of(world, mote, position) == Vector3(1, 1, 1));
}

TEST_CASE("[SwarmWorld] A mote that moves along an edge returns to the table it left") {
	Ref<SwarmWorld> world = make_world();
	const ComponentId position = add_position(world);
	const ComponentId velocity = add_velocity(world);

	const MoteId mote = world->create_mote(ComponentSet(LocalVector<ComponentId>({ position })));
	const uint32_t before = world->get_archetype_count();
	CHECK(world->add_component(mote, velocity));
	CHECK(world->get_archetype_count() == before + 1);
	CHECK(world->remove_component(mote, velocity));
	CHECK(world->get_archetype_count() == before + 1);
	CHECK(world->add_component(mote, velocity));
	CHECK(world->get_archetype_count() == before + 1);
}

TEST_CASE("[SwarmWorld] Destroying a mote fills its row from the last one and keeps every column dense") {
	Ref<SwarmWorld> world = make_world();
	const ComponentId position = add_position(world);
	const ComponentId velocity = add_velocity(world);
	const ComponentSet set(LocalVector<ComponentId>({ position, velocity }));

	LocalVector<MoteId> motes;
	for (int i = 0; i < 5; i++) {
		const MoteId mote = world->create_mote(set);
		*position_of(world, mote, position) = Vector3(i, 0, 0);
		*world->get_component<Vector3>(mote, velocity) = Vector3(0, i, 0);
		motes.push_back(mote);
	}

	CHECK(world->destroy_mote(motes[1]));
	CHECK(world->destroy_mote(motes[4]));
	CHECK(world->get_mote_count() == 3);
	const Archetype &archetype = world->get_archetype(1);
	CHECK(archetype.get_count() == 3);
	for (const int i : { 0, 2, 3 }) {
		CHECK(world->is_alive(motes[i]));
		CHECK(*position_of(world, motes[i], position) == Vector3(i, 0, 0));
		CHECK(*world->get_component<Vector3>(motes[i], velocity) == Vector3(0, i, 0));
	}
	for (uint32_t row = 0; row < archetype.get_count(); row++) {
		CHECK(world->is_alive(archetype.get_motes()[row]));
	}
}

TEST_CASE("[SwarmWorld] A table grows past its first size and keeps every value") {
	Ref<SwarmWorld> world = make_world();
	const ComponentId position = add_position(world);
	const ComponentSet set(LocalVector<ComponentId>({ position }));

	LocalVector<MoteId> motes;
	for (int i = 0; i < 1000; i++) {
		motes.push_back(world->create_mote(set));
		*position_of(world, motes[i], position) = Vector3(i, i, i);
	}
	for (int i = 0; i < 1000; i++) {
		CHECK(*position_of(world, motes[i], position) == Vector3(i, i, i));
	}
}

TEST_CASE("[SwarmWorld] A typed read of the wrong size is refused") {
	Ref<SwarmWorld> world = make_world();
	const ComponentId position = add_position(world);
	const MoteId mote = world->create_mote(ComponentSet(LocalVector<ComponentId>({ position })));
	MUTE_ERROR_PRINTING;
	CHECK(world->get_component<Vector2>(mote, position) == nullptr);
	CHECK(world->get_component<Vector3>(mote, 99) == nullptr);
	UNMUTE_ERROR_PRINTING;
}

// Timings print and nothing is asserted. Run with --test --test-case="*SwarmBench*" --no-skip.
static void bench_world(uint32_t in_count) {
	Ref<SwarmWorld> world = make_world();
	const ComponentId position = add_position(world);
	const ComponentId velocity = add_velocity(world);
	const ComponentSet set(LocalVector<ComponentId>({ position, velocity }));
	LocalVector<MoteId> motes;
	motes.resize(in_count);

	uint64_t start = OS::get_singleton()->get_ticks_usec();
	for (uint32_t i = 0; i < in_count; i++) {
		motes[i] = world->create_mote(set);
	}
	const uint64_t created = OS::get_singleton()->get_ticks_usec();
	Vector3 sum;
	for (uint32_t i = 0; i < in_count; i++) {
		sum += *world->get_component<Vector3>(motes[i], position);
	}
	const uint64_t read = OS::get_singleton()->get_ticks_usec();
	const ComponentId tag = world->register_schema("Mark", {});
	for (uint32_t i = 0; i < in_count; i++) {
		world->add_component(motes[i], tag);
	}
	const uint64_t added = OS::get_singleton()->get_ticks_usec();
	for (uint32_t i = 0; i < in_count; i++) {
		world->destroy_mote(motes[i]);
	}
	const uint64_t destroyed = OS::get_singleton()->get_ticks_usec();
	print_line(vformat("SwarmBench %d motes: create %.1f ns, get %.1f ns, add %.1f ns, destroy %.1f ns (%s)", in_count, (created - start) * 1000.0 / in_count, (read - created) * 1000.0 / in_count, (added - read) * 1000.0 / in_count, (destroyed - added) * 1000.0 / in_count, sum));
}

TEST_CASE("[SwarmBench] Store at 1000 motes" * doctest::skip(true)) {
	bench_world(1000);
}

TEST_CASE("[SwarmBench] Store at 100000 motes" * doctest::skip(true)) {
	bench_world(100000);
}

TEST_CASE("[SwarmBench] Store at 1000000 motes" * doctest::skip(true)) {
	bench_world(1000000);
}

} // namespace TestSwarmWorld
