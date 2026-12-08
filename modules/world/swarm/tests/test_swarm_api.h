/**************************************************************************/
/*  test_swarm_api.h                                                      */

#pragma once

#include "../swarm_bulk.h"
#include "../swarm_schedule.h"
#include "../swarm_system.h"
#include "swarm_error_counter.h"
#include "test_swarm_schedule.h"

#include "core/math/transform_spatial.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "tests/test_macros.h"

namespace TestSwarmApi {

using TestSwarmSupport::ErrorCounter;

// A query callback is a plain function, so the test hands it somewhere to leave what it saw.
static Dictionary *sink = nullptr;
static SwarmWorld *world_in_use = nullptr;

static void record(Dictionary in_columns) {
	*sink = in_columns.duplicate(true);
}

static void add_one_to_speed(Dictionary in_columns) {
	Dictionary speed = Dictionary(in_columns["columns"])["Motion"];
	PackedFloat32Array values = speed["speed"];
	float *out = values.ptrw();
	for (int i = 0; i < values.size(); i++) {
		out[i] += 1.0f;
	}
	speed["speed"] = values;
}

static void shorten_speed(Dictionary in_columns) {
	Dictionary speed = Dictionary(in_columns["columns"])["Motion"];
	PackedFloat32Array values = speed["speed"];
	const Error error = values.resize(values.size() - 1);
	CHECK(error == OK);
	speed["speed"] = values;
}

static void swap_speed_for_a_string(Dictionary in_columns) {
	Dictionary speed = Dictionary(in_columns["columns"])["Motion"];
	speed["speed"] = String("fast");
}

static void drop_the_columns(Dictionary in_columns) {
	in_columns.erase("columns");
}

static void make_a_mote(Dictionary) {
	(*sink)["made"] = world_in_use->script_create_mote(PackedStringArray());
}

static PackedStringArray names_of(std::initializer_list<const char *> in_names) {
	PackedStringArray names;
	for (const char *name : in_names) {
		names.push_back(name);
	}
	return names;
}

// A world with a Motion component of one float, and two motes that have it, set to 1 and 2.
struct Scene {
	Ref<SwarmWorld> world;
	int64_t first = 0;
	int64_t second = 0;

	Scene() {
		world.instantiate();
		Dictionary fields;
		fields["speed"] = int(FIELD_FLOAT);
		CHECK(int64_t(world->call("define_component", "Motion", fields)) >= 0);
		first = world->call("create_mote", names_of({ "Motion" }));
		second = world->call("create_mote", names_of({ "Motion" }));
		CHECK(bool(world->call("set_value", first, "Motion", "speed", 1.0f)));
		CHECK(bool(world->call("set_value", second, "Motion", "speed", 2.0f)));
	}

	void run(const Callable &in_callback) {
		world->call("run_query", names_of({ "Motion" }), PackedStringArray(), PackedStringArray(), in_callback);
	}

	float speed_of(int64_t in_mote) {
		return float(world->call("get_value", in_mote, "Motion", "speed"));
	}
};

TEST_CASE("[SwarmApi] The classes are registered for scripts") {
	CHECK(ClassRegistry::class_exists("SwarmWorld"));
	CHECK(ClassRegistry::class_exists("SwarmSystem"));
	CHECK(ClassRegistry::class_exists("SwarmSchedule"));
	CHECK(ClassRegistry::class_exists("SwarmTemplate"));
	CHECK(ClassRegistry::class_exists("SwarmAnchor"));
	CHECK(ClassRegistry::can_instantiate("SwarmWorld"));
	CHECK_FALSE(ClassRegistry::can_instantiate("SwarmSchedule"));
	CHECK(ClassRegistry::is_parent_class("SwarmAnchor", "Entity"));
	CHECK(ClassRegistry::is_parent_class("SwarmTemplate", "Resource"));
	CHECK(ClassRegistry::is_parent_class("SwarmSystem", "RefCounted"));
}

TEST_CASE("[SwarmApi] A script makes a mote and reads and writes its values by name") {
	Scene scene;
	CHECK(scene.first != 0);
	CHECK(scene.first != scene.second);
	CHECK(bool(scene.world->call("is_alive", scene.first)));
	CHECK(bool(scene.world->call("has_component", scene.first, "Motion")));
	CHECK(int(scene.world->call("get_mote_count")) == 2);
	CHECK(scene.speed_of(scene.first) == 1.0f);
	CHECK(scene.speed_of(scene.second) == 2.0f);

	CHECK(bool(scene.world->call("destroy_mote", scene.first)));
	CHECK_FALSE(bool(scene.world->call("is_alive", scene.first)));
	CHECK(int(scene.world->call("get_mote_count")) == 1);
}

TEST_CASE("[SwarmApi] A script adds and removes a component") {
	Scene scene;
	Dictionary fields;
	fields["name"] = int(FIELD_INT);
	CHECK(int64_t(scene.world->call("define_component", "Label", fields)) >= 0);

	CHECK_FALSE(bool(scene.world->call("has_component", scene.first, "Label")));
	CHECK(bool(scene.world->call("add_component", scene.first, "Label")));
	CHECK(bool(scene.world->call("has_component", scene.first, "Label")));
	CHECK(scene.speed_of(scene.first) == 1.0f);
	CHECK(bool(scene.world->call("remove_component", scene.first, "Label")));
	CHECK_FALSE(bool(scene.world->call("has_component", scene.first, "Label")));
}

TEST_CASE("[SwarmApi] A bad call from a script is refused with a message and changes nothing") {
	Scene scene;
	ErrorCounter errors;
	MUTE_ERROR_PRINTING;

	Dictionary bad_type;
	bad_type["x"] = 99;
	CHECK(int64_t(scene.world->call("define_component", "Bad", bad_type)) == -1);
	Dictionary bad_name;
	bad_name[1] = int(FIELD_FLOAT);
	CHECK(int64_t(scene.world->call("define_component", "Bad", bad_name)) == -1);

	CHECK(int64_t(scene.world->call("create_mote", names_of({ "Missing" }))) == 0);
	CHECK_FALSE(bool(scene.world->call("add_component", scene.first, "Missing")));
	CHECK(scene.world->call("get_value", scene.first, "Motion", "missing").get_type() == Variant::NIL);
	CHECK_FALSE(bool(scene.world->call("set_value", scene.first, "Motion", "speed", String("fast"))));
	CHECK_FALSE(bool(scene.world->call("set_value", scene.first, "Missing", "speed", 1.0f)));
	scene.world->call("run_query", names_of({ "Missing" }), PackedStringArray(), PackedStringArray(), Callable());

	UNMUTE_ERROR_PRINTING;
	CHECK(errors.count == 8);
	CHECK(scene.speed_of(scene.first) == 1.0f);
	CHECK(int(scene.world->call("get_mote_count")) == 2);
}

TEST_CASE("[SwarmApi] A made up or stale mote id is refused and never read") {
	Scene scene;
	const int64_t stale = scene.first;
	CHECK(bool(scene.world->call("destroy_mote", stale)));

	ErrorCounter errors;
	MUTE_ERROR_PRINTING;
	CHECK_FALSE(bool(scene.world->call("is_alive", stale)));
	CHECK_FALSE(bool(scene.world->call("is_alive", int64_t(0))));
	CHECK_FALSE(bool(scene.world->call("is_alive", int64_t(0x7fffffff7fffffff))));
	CHECK(scene.world->call("get_value", stale, "Motion", "speed").get_type() == Variant::NIL);
	CHECK_FALSE(bool(scene.world->call("set_value", stale, "Motion", "speed", 9.0f)));
	CHECK_FALSE(bool(scene.world->call("destroy_mote", stale)));
	UNMUTE_ERROR_PRINTING;
	CHECK(scene.speed_of(scene.second) == 2.0f);
}

TEST_CASE("[SwarmApi] A query hands a script one array for each field of every type") {
	Ref<SwarmWorld> world;
	world.instantiate();
	Dictionary fields;
	fields["flag"] = int(FIELD_BOOL);
	fields["count"] = int(FIELD_INT);
	fields["amount"] = int(FIELD_FLOAT);
	fields["uv"] = int(FIELD_VECTOR2);
	fields["pos"] = int(FIELD_VECTOR3);
	fields["tint"] = int(FIELD_COLOR);
	fields["turn"] = int(FIELD_QUATERNION);
	fields["xform"] = int(FIELD_TRANSFORM3D);
	fields["owner"] = int(FIELD_MOTE);
	CHECK(int64_t(world->call("define_component", "All", fields)) >= 0);
	const int64_t a = world->call("create_mote", names_of({ "All" }));
	const int64_t b = world->call("create_mote", names_of({ "All" }));
	CHECK(bool(world->call("set_value", b, "All", "flag", true)));
	CHECK(bool(world->call("set_value", b, "All", "count", int64_t(-7))));
	CHECK(bool(world->call("set_value", b, "All", "amount", 2.5f)));
	CHECK(bool(world->call("set_value", b, "All", "uv", Vector2(1, 2))));
	CHECK(bool(world->call("set_value", b, "All", "pos", Vector3(3, 4, 5))));
	CHECK(bool(world->call("set_value", b, "All", "tint", Color(0.25, 0.5, 0.75, 1))));
	CHECK(bool(world->call("set_value", b, "All", "turn", Quaternion(1, 2, 3, 4))));
	CHECK(bool(world->call("set_value", b, "All", "xform", Transform3D(Basis(), Vector3(9, 8, 7)))));
	CHECK(bool(world->call("set_value", b, "All", "owner", a)));

	Dictionary seen;
	sink = &seen;
	world->call("run_query", names_of({ "All" }), PackedStringArray(), PackedStringArray(), static_callable(&record));
	sink = nullptr;

	CHECK(int(seen["count"]) == 2);
	const PackedInt64Array motes = seen["motes"];
	REQUIRE(motes.size() == 2);
	CHECK(motes[0] == a);
	CHECK(motes[1] == b);
	const Dictionary all = Dictionary(seen["columns"])["All"];
	CHECK(all.size() == 9);

	const PackedByteArray flag = all["flag"];
	REQUIRE(flag.size() == 2);
	CHECK(flag[0] == 0);
	CHECK(flag[1] == 1);
	const PackedInt64Array count = all["count"];
	CHECK(count[1] == -7);
	const PackedFloat32Array amount = all["amount"];
	CHECK(amount[1] == 2.5f);
	const PackedVector2Array uv = all["uv"];
	CHECK(uv[1] == Vector2(1, 2));
	const PackedVector3Array pos = all["pos"];
	CHECK(pos[1] == Vector3(3, 4, 5));
	const PackedColorArray tint = all["tint"];
	CHECK(tint[1] == Color(0.25, 0.5, 0.75, 1));
	const PackedVector4Array turn = all["turn"];
	REQUIRE(turn.size() == 2);
	CHECK(turn[1].x == 1);
	CHECK(turn[1].w == 4);
	const PackedInt64Array owner = all["owner"];
	CHECK(owner[1] == a);

	// A Transform3D is four Vector3 for each mote: the rows of the basis, then the origin.
	const PackedVector3Array xform = all["xform"];
	REQUIRE(xform.size() == 8);
	CHECK(xform[4] == Vector3(1, 0, 0));
	CHECK(xform[7] == Vector3(9, 8, 7));
}

TEST_CASE("[SwarmApi] A script writes values back by changing the arrays it was given") {
	Scene scene;
	scene.run(static_callable(&add_one_to_speed));
	CHECK(scene.speed_of(scene.first) == 2.0f);
	CHECK(scene.speed_of(scene.second) == 3.0f);
}

TEST_CASE("[SwarmApi] An array of the wrong length or type is skipped and the column is kept") {
	Scene scene;
	ErrorCounter errors;
	MUTE_ERROR_PRINTING;
	scene.run(static_callable(&shorten_speed));
	scene.run(static_callable(&swap_speed_for_a_string));
	UNMUTE_ERROR_PRINTING;
	CHECK(errors.count == 2);
	CHECK(scene.speed_of(scene.first) == 1.0f);
	CHECK(scene.speed_of(scene.second) == 2.0f);
}

TEST_CASE("[SwarmApi] A callback that drops what it was given changes nothing and raises no error") {
	Scene scene;
	ErrorCounter errors;
	scene.run(static_callable(&drop_the_columns));
	CHECK(errors.count == 0);
	CHECK(scene.speed_of(scene.first) == 1.0f);
}

TEST_CASE("[SwarmApi] A query skips the table of a tag and of an absent optional component") {
	Scene scene;
	Dictionary tag;
	CHECK(int64_t(scene.world->call("define_component", "Frozen", tag)) >= 0);
	Dictionary other;
	other["value"] = int(FIELD_INT);
	CHECK(int64_t(scene.world->call("define_component", "Other", other)) >= 0);

	Dictionary seen;
	sink = &seen;
	scene.world->call("run_query", names_of({ "Motion" }), PackedStringArray(), names_of({ "Other" }), static_callable(&record));
	sink = nullptr;
	const Dictionary columns = seen["columns"];
	CHECK(columns.has("Motion"));
	CHECK_FALSE(columns.has("Other"));

	CHECK(bool(scene.world->call("add_component", scene.first, "Frozen")));
	sink = &seen;
	scene.world->call("run_query", names_of({ "Frozen" }), PackedStringArray(), PackedStringArray(), static_callable(&record));
	sink = nullptr;
	CHECK(int(seen["count"]) == 1);
	CHECK(Dictionary(seen["columns"]).is_empty());
}

TEST_CASE("[SwarmApi] The world is locked while a query runs, and unlocked after") {
	Scene scene;
	Dictionary seen;
	sink = &seen;
	world_in_use = scene.world.ptr();

	ErrorCounter errors;
	MUTE_ERROR_PRINTING;
	scene.run(static_callable(&make_a_mote));
	UNMUTE_ERROR_PRINTING;
	sink = nullptr;
	world_in_use = nullptr;

	CHECK(errors.count == 1);
	CHECK(int64_t(seen["made"]) == 0);
	CHECK_FALSE(scene.world->is_locked());
	CHECK(int(scene.world->call("get_mote_count")) == 2);
	CHECK(int64_t(scene.world->call("create_mote", names_of({ "Motion" }))) != 0);
}

TEST_CASE("[SwarmApi] The world is locked while a native system runs, and its commands apply after") {
	Scene scene;
	const ComponentId motion = scene.world->find_component("Motion");
	const LocalVector<ComponentId> ids = { motion };
	bool locked_inside = false;
	bool refused = false;
	const Ref<SwarmSchedule> schedule_ref = TestSwarmSchedule::make_schedule(scene.world);
	SwarmSchedule &schedule = *schedule_ref.ptr();
	SwarmSystemDesc desc;
	desc.name = "grow";
	desc.phase = PHASE_UPDATE;
	desc.terms.with.push_back(motion);
	desc.system = TestSwarmSchedule::make_system([&](const SwarmSpan &, double, CommandBuffer &in_commands) {
		locked_inside = scene.world->is_locked();
		refused = !scene.world->create_mote(ComponentSet(ids)).is_valid();
		in_commands.create(ComponentSet(ids));
	});
	CHECK(schedule.add_system(desc));

	ErrorCounter errors;
	MUTE_ERROR_PRINTING;
	schedule.run_phase(PHASE_UPDATE, 0.1);
	UNMUTE_ERROR_PRINTING;

	CHECK(locked_inside);
	CHECK(refused);
	CHECK(errors.count == 1);
	CHECK_FALSE(scene.world->is_locked());
	CHECK(scene.world->get_mote_count() == 3);
}

TEST_CASE("[SwarmApi] A script adds a system to a schedule with options") {
	Scene scene;
	const Ref<SwarmSchedule> schedule = TestSwarmSchedule::make_schedule(scene.world);
	Ref<SwarmSystem> system;
	system.instantiate();
	Dictionary options;
	options["phase"] = int(PHASE_PHYSICS);
	options["with"] = names_of({ "Motion" });
	CHECK(bool(schedule->call("add_system", "a", system, options)));
	Array names;
	names.push_back("Motion");
	Dictionary later;
	later["phase"] = int(PHASE_PHYSICS);
	later["after"] = names_of({ "a" });
	later["optional"] = names;
	CHECK(bool(schedule->call("add_system", "b", system, later)));
	CHECK(bool(schedule->call("add_system", "c", system)));
	CHECK(int(schedule->call("get_system_count")) == 3);

	Dictionary unknown_key;
	unknown_key["speed"] = 1;
	Dictionary phase_too_big;
	phase_too_big["phase"] = int(PHASE_COUNT);
	Dictionary phase_as_text;
	phase_as_text["phase"] = "update";
	Dictionary names_as_number;
	names_as_number["with"] = 5;
	Dictionary unknown_component;
	unknown_component["with"] = names_of({ "Nope" });
	Dictionary after_in_a_later_phase;
	after_in_a_later_phase["after"] = names_of({ "a" });
	Array not_a_name;
	not_a_name.push_back(3);
	Dictionary element_as_number;
	element_as_number["with"] = not_a_name;
	ErrorCounter errors;
	MUTE_ERROR_PRINTING;
	CHECK_FALSE(bool(schedule->call("add_system", "a", system, Dictionary())));
	CHECK_FALSE(bool(schedule->call("add_system", "d", system, unknown_key)));
	CHECK_FALSE(bool(schedule->call("add_system", "d", system, phase_too_big)));
	CHECK_FALSE(bool(schedule->call("add_system", "d", system, phase_as_text)));
	CHECK_FALSE(bool(schedule->call("add_system", "d", system, names_as_number)));
	CHECK_FALSE(bool(schedule->call("add_system", "d", system, unknown_component)));
	CHECK_FALSE(bool(schedule->call("add_system", "d", system, after_in_a_later_phase)));
	CHECK_FALSE(bool(schedule->call("add_system", "d", system, element_as_number)));
	UNMUTE_ERROR_PRINTING;
	CHECK(errors.count == 8);
	CHECK(schedule->get_system_count() == 3);
}

TEST_CASE("[SwarmApi] A system with no _run leaves the values alone") {
	Scene scene;
	const ComponentId motion = scene.world->find_component("Motion");
	Ref<SwarmSystem> system;
	system.instantiate();
	SwarmQueryTerms terms;
	terms.with.push_back(motion);
	SwarmQuery query(scene.world, terms);
	CommandBuffer commands;
	query.each([&](const SwarmSpan &in_span) { system->run(in_span, 0.1, commands); });
	CHECK(scene.speed_of(scene.first) == 1.0f);
	CHECK(scene.speed_of(scene.second) == 2.0f);
}

} // namespace TestSwarmApi
