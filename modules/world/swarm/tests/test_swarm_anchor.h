/**************************************************************************/
/*  test_swarm_anchor.h                                                   */

#pragma once

#include "../swarm_anchor.h"
#include "swarm_error_counter.h"
#include "test_swarm_schedule.h"

#include "core/object/message_queue.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/test_macros.h"

namespace TestSwarmAnchor {

using TestSwarmSupport::ErrorCounter;

// The test runner makes a new stage for each case whose name has [Stage], so a case's systems go with it.
static Stage &stage() {
	return *Stage::get_singleton();
}

// Writes "nodes" to a log when its stage processes it, so a test sees where the nodes fall among the phases.
class ProbeEntity final : public Entity {
	ORBLIT_CLASS(ProbeEntity, Entity);

public:
	Vector<String> *log = nullptr;

protected:
	void _notification(int in_what) {
		if ((in_what == NOTIFICATION_FRAME || in_what == NOTIFICATION_STEP) && log) {
			log->push_back("nodes");
		}
	}
	static void register_members() {}
};

// A world with a Position component and a template that gives its motes a position.
struct Shapes {
	Ref<SwarmWorld> world;
	TestSwarmSchedule::Parts parts;
	Ref<SwarmTemplate> tmpl;

	explicit Shapes(const Ref<SwarmWorld> &in_world) :
			world(in_world), parts(TestSwarmSchedule::make_parts(in_world)) {
		tmpl.instantiate();
		Dictionary value;
		value["value"] = Vector3(1, 2, 3);
		Dictionary components;
		components["Position"] = value;
		components["Velocity"] = Dictionary();
		tmpl->set_components(components);
	}

	Vector3 position_of(MoteId in_mote) const { return *world->get_component<Vector3>(in_mote, parts.position); }
};

static Ref<SwarmTemplate> make_template(const Dictionary &in_components) {
	Ref<SwarmTemplate> tmpl;
	tmpl.instantiate();
	tmpl->set_components(in_components);
	return tmpl;
}

TEST_CASE("[Stage][SwarmStage] A stage makes one world and one schedule on first use") {
	const Ref<SwarmWorld> world = stage().get_swarm();
	CHECK(world.is_valid());
	CHECK(stage().get_swarm() == world);
	CHECK(stage().get_swarm_schedule().is_valid());
	CHECK(stage().get_swarm_schedule()->get_world() == world);
}

TEST_CASE("[Stage][SwarmStage] A frame runs the phases around the nodes, and the physics phase in the physics step") {
	Vector<String> log;
	Vector<double> deltas;
	const Ref<SwarmSchedule> schedule = stage().get_swarm_schedule();
	const Shapes shapes(stage().get_swarm());
	CHECK(shapes.world->is_alive(TestSwarmSchedule::make_mote(shapes.parts, { shapes.parts.position })));
	const struct {
		const char *name;
		SwarmPhase phase;
	} systems[] = { { "post", PHASE_POST_UPDATE }, { "physics", PHASE_PHYSICS }, { "update", PHASE_UPDATE }, { "pre", PHASE_PRE_UPDATE } };
	for (const auto &system : systems) {
		const String name = system.name;
		CHECK(TestSwarmSchedule::add(*schedule.ptr(), shapes.parts, system.name, system.phase, TestSwarmSchedule::make_system([&log, &deltas, name](const SwarmSpan &, double in_delta_arg, CommandBuffer &) {
			log.push_back(name);
			deltas.push_back(in_delta_arg);
		})));
	}
	ProbeEntity *probe = heap_new(ProbeEntity);
	probe->log = &log;
	probe->set_frame_enabled(true);
	probe->set_step_enabled(true);
	stage().get_root()->add_child(probe);

	stage().process(0.5);
	CHECK(TestSwarmSchedule::joined(log) == "pre,update,nodes,post");
	log.clear();
	stage().physics_process(0.25);
	CHECK(TestSwarmSchedule::joined(log) == "physics,nodes");
	CHECK(deltas[0] == doctest::Approx(0.5));
	CHECK(deltas[3] == doctest::Approx(0.25));
}

TEST_CASE("[Stage][SwarmStage] A paused stage runs no systems") {
	int runs = 0;
	const Shapes shapes(stage().get_swarm());
	CHECK(shapes.world->is_alive(TestSwarmSchedule::make_mote(shapes.parts, { shapes.parts.position })));
	CHECK(TestSwarmSchedule::add(*stage().get_swarm_schedule().ptr(), shapes.parts, "count", PHASE_UPDATE, TestSwarmSchedule::make_system([&runs](const SwarmSpan &, double, CommandBuffer &) { runs++; })));
	stage().set_pause(true);
	stage().process(0.1);
	CHECK(runs == 0);
	stage().set_pause(false);
	stage().process(0.1);
	CHECK(runs == 1);
}

TEST_CASE("[Stage][SwarmAnchor] An anchor makes its mote from the template on entering and destroys it on leaving") {
	const Shapes shapes(stage().get_swarm());
	SwarmAnchor *anchor = heap_new(SwarmAnchor);
	anchor->set_template(shapes.tmpl);
	CHECK(anchor->get_mote() == 0);
	stage().get_root()->add_child(anchor);

	const MoteId mote = MoteId::from_bits(uint64_t(anchor->get_mote()));
	CHECK(mote.is_valid());
	CHECK(shapes.world->is_alive(mote));
	CHECK(shapes.world->has_component(mote, shapes.parts.velocity));
	CHECK(shapes.position_of(mote) == Vector3(1, 2, 3));
	CHECK(anchor->get_swarm() == shapes.world);
	CHECK(shapes.world->get_mote_count() == 1);

	stage().get_root()->remove_child(anchor);
	CHECK_FALSE(shapes.world->is_alive(mote));
	CHECK(shapes.world->get_mote_count() == 0);
	CHECK(anchor->get_mote() == 0);
	CHECK(anchor->get_swarm().is_null());

	stage().get_root()->add_child(anchor);
	CHECK(anchor->get_mote() != int64_t(mote.get_bits()));
	CHECK(shapes.world->get_mote_count() == 1);
}

// The "mote/..." properties of an anchor, as "name:type:usage" joined by commas.
static String mote_properties(const SwarmAnchor &in_anchor) {
	List<PropertyInfo> list;
	in_anchor.get_property_list(&list);
	Vector<String> found;
	for (const PropertyInfo &info : list) {
		if (info.name.begins_with("mote/")) {
			found.push_back(vformat("%s:%d:%d", info.name, int(info.type), int(info.usage)));
		}
	}
	return TestSwarmSchedule::joined(found);
}

TEST_CASE("[Stage][SwarmAnchor] An anchor lists the fields of its live mote from the schema, and none are saved") {
	Shapes shapes(stage().get_swarm());
	CHECK(shapes.world->register_schema("Marked", {}) != INVALID_COMPONENT);
	CHECK(shapes.world->register_schema("With/slash", { { "value", FIELD_FLOAT } }) != INVALID_COMPONENT);
	Dictionary components = shapes.tmpl->get_components();
	components["Marked"] = Dictionary();
	components["With/slash"] = Dictionary();
	shapes.tmpl->set_components(components);
	SwarmAnchor *anchor = heap_new(SwarmAnchor);
	anchor->set_template(shapes.tmpl);
	CHECK(mote_properties(*anchor) == "");
	stage().get_root()->add_child(anchor);

	const String field = vformat(":%d:%d", int(Variant::VECTOR3), int(PROPERTY_USAGE_EDITOR));
	const String tag = vformat(":%d:%d", int(Variant::BOOL), int(PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_READ_ONLY));
	CHECK(mote_properties(*anchor) == "mote/Position/value" + field + ",mote/Velocity/value" + field + ",mote/Marked" + tag);

	const MoteId mote = MoteId::from_bits(uint64_t(anchor->get_mote()));
	CHECK(shapes.world->remove_component(mote, shapes.parts.velocity));
	CHECK(mote_properties(*anchor) == "mote/Position/value" + field + ",mote/Marked" + tag);

	stage().get_root()->remove_child(anchor);
	CHECK(mote_properties(*anchor) == "");
	heap_delete(anchor);
}

TEST_CASE("[Stage][SwarmAnchor] A mote property reads and writes the value in the world") {
	Shapes shapes(stage().get_swarm());
	CHECK(shapes.world->register_schema("Marked", {}) != INVALID_COMPONENT);
	Dictionary components = shapes.tmpl->get_components();
	components["Marked"] = Dictionary();
	shapes.tmpl->set_components(components);
	SwarmAnchor *anchor = heap_new(SwarmAnchor);
	anchor->set_template(shapes.tmpl);
	stage().get_root()->add_child(anchor);
	const MoteId mote = MoteId::from_bits(uint64_t(anchor->get_mote()));

	CHECK(anchor->get("mote/Position/value") == Variant(Vector3(1, 2, 3)));
	CHECK(anchor->get("mote/Marked") == Variant(true));
	anchor->set("mote/Position/value", Vector3(4, 5, 6));
	CHECK(shapes.position_of(mote) == Vector3(4, 5, 6));

	bool valid = true;
	anchor->set("mote/Marked", false, &valid);
	CHECK_FALSE(valid);
	for (const char *name : { "mote/Position", "mote/Position/missing", "mote/Missing/value", "mote/Marked/value", "mote/" }) {
		valid = true;
		CHECK(anchor->get(name, &valid).get_type() == Variant::NIL);
		CHECK_FALSE(valid);
	}

	CHECK(shapes.world->destroy_mote(mote));
	valid = true;
	CHECK(anchor->get("mote/Position/value", &valid).get_type() == Variant::NIL);
	CHECK_FALSE(valid);
}

TEST_CASE("[Stage][SwarmAnchor] An anchor with no template makes a mote with no components") {
	SwarmAnchor *anchor = heap_new(SwarmAnchor);
	stage().get_root()->add_child(anchor);
	const Ref<SwarmWorld> world = stage().get_swarm();
	const MoteId mote = MoteId::from_bits(uint64_t(anchor->get_mote()));
	CHECK(world->is_alive(mote));
	CHECK(world->get_mote_count() == 1);
}

TEST_CASE("[Stage][SwarmAnchor] A mote a system destroyed leaves no error when the anchor leaves") {
	const Shapes shapes(stage().get_swarm());
	SwarmAnchor *anchor = heap_new(SwarmAnchor);
	anchor->set_template(shapes.tmpl);
	stage().get_root()->add_child(anchor);
	const MoteId mote = MoteId::from_bits(uint64_t(anchor->get_mote()));
	CHECK(shapes.world->destroy_mote(mote));

	ErrorCounter errors;
	stage().get_root()->remove_child(anchor);
	CHECK(errors.count == 0);
	CHECK(anchor->get_mote() == 0);
	heap_delete(anchor);
}

TEST_CASE("[Stage][SwarmAnchor] Finalizing the stage drops the motes of every anchor") {
	const Shapes shapes(stage().get_swarm());
	for (int i = 0; i < 3; i++) {
		SwarmAnchor *anchor = heap_new(SwarmAnchor);
		anchor->set_template(shapes.tmpl);
		stage().get_root()->add_child(anchor);
	}
	CHECK(shapes.world->get_mote_count() == 3);
	ErrorCounter errors;
	stage().finalize();
	CHECK(shapes.world->get_mote_count() == 0);
	CHECK(errors.count == 0);
}

TEST_CASE("[Stage][SwarmAnchor] An anchor that leaves while a system runs loses its mote at the end of the frame") {
	const Shapes shapes(stage().get_swarm());
	SwarmAnchor *anchor = heap_new(SwarmAnchor);
	anchor->set_template(shapes.tmpl);
	stage().get_root()->add_child(anchor);
	const MoteId mote = MoteId::from_bits(uint64_t(anchor->get_mote()));

	ErrorCounter errors;
	{
		const SwarmLock lock(*shapes.world.ptr());
		stage().get_root()->remove_child(anchor);
		CHECK(anchor->get_mote() == 0);
		CHECK(shapes.world->is_alive(mote));
	}
	MessageQueue::get_singleton()->flush();
	CHECK_FALSE(shapes.world->is_alive(mote));
	CHECK(shapes.world->get_mote_count() == 0);
	CHECK(errors.count == 0);
	heap_delete(anchor);
}

TEST_CASE("[Stage][SwarmAnchor] An anchor that enters while a system runs gets its mote at the end of the frame") {
	const Shapes shapes(stage().get_swarm());
	SwarmAnchor *anchor = heap_new(SwarmAnchor);
	anchor->set_template(shapes.tmpl);

	ErrorCounter errors;
	{
		const SwarmLock lock(*shapes.world.ptr());
		stage().get_root()->add_child(anchor);
		CHECK(anchor->get_mote() == 0);
	}
	MessageQueue::get_singleton()->flush();
	CHECK(shapes.world->is_alive(MoteId::from_bits(uint64_t(anchor->get_mote()))));
	CHECK(shapes.world->get_mote_count() == 1);
	CHECK(errors.count == 0);
}

TEST_CASE("[Stage][SwarmAnchor] An anchor that enters and leaves while a system runs makes no mote") {
	const Shapes shapes(stage().get_swarm());
	SwarmAnchor *anchor = heap_new(SwarmAnchor);
	anchor->set_template(shapes.tmpl);
	{
		const SwarmLock lock(*shapes.world.ptr());
		stage().get_root()->add_child(anchor);
		stage().get_root()->remove_child(anchor);
	}
	MessageQueue::get_singleton()->flush();
	CHECK(anchor->get_mote() == 0);
	CHECK(shapes.world->get_mote_count() == 0);
	heap_delete(anchor);
}

TEST_CASE("[Stage][SwarmAnchor] An anchor freed before the end of the frame leaves no mote and no error") {
	const Shapes shapes(stage().get_swarm());
	SwarmAnchor *anchor = heap_new(SwarmAnchor);
	anchor->set_template(shapes.tmpl);
	ErrorCounter errors;
	{
		const SwarmLock lock(*shapes.world.ptr());
		stage().get_root()->add_child(anchor);
		stage().get_root()->remove_child(anchor);
		heap_delete(anchor);
	}
	MessageQueue::get_singleton()->flush();
	CHECK(shapes.world->get_mote_count() == 0);
	CHECK(errors.count == 0);
}

TEST_CASE("[Stage][SwarmAnchor] An anchor with a template the world refuses is in the stage with no mote") {
	const Shapes shapes(stage().get_swarm());
	Dictionary components;
	components["Nope"] = Dictionary();
	SwarmAnchor *anchor = heap_new(SwarmAnchor);
	anchor->set_template(make_template(components));
	ErrorCounter errors;
	MUTE_ERROR_PRINTING;
	stage().get_root()->add_child(anchor);
	UNMUTE_ERROR_PRINTING;
	CHECK(errors.count == 1);
	CHECK(anchor->get_mote() == 0);
	CHECK(shapes.world->get_mote_count() == 0);
	stage().get_root()->remove_child(anchor);
	CHECK(errors.count == 1);
	heap_delete(anchor);
}

TEST_CASE("[SwarmTemplate] A template makes many motes with the same values") {
	Shapes shapes(Ref<SwarmWorld>(heap_new(SwarmWorld)));
	LocalVector<MoteId> motes;
	CHECK(shapes.tmpl->spawn(*shapes.world.ptr(), 1000, motes));
	CHECK(motes.size() == 1000);
	CHECK(shapes.world->get_mote_count() == 1000);
	CHECK(shapes.position_of(motes[0]) == Vector3(1, 2, 3));
	CHECK(shapes.position_of(motes[999]) == Vector3(1, 2, 3));

	CHECK(shapes.tmpl->spawn(*shapes.world.ptr(), 0, motes));
	CHECK(motes.size() == 1000);
}

TEST_CASE("[SwarmTemplate] A template the world refuses makes nothing") {
	Shapes shapes(Ref<SwarmWorld>(heap_new(SwarmWorld)));
	Dictionary unknown_component;
	unknown_component["Nope"] = Dictionary();
	Dictionary unknown_field;
	Dictionary field_values;
	field_values["speed"] = 1.0;
	unknown_field["Position"] = field_values;
	Dictionary wrong_type;
	Dictionary text_value;
	text_value["value"] = "far";
	wrong_type["Position"] = text_value;
	Dictionary values_not_a_dictionary;
	values_not_a_dictionary["Position"] = 5;
	Dictionary name_not_text;
	name_not_text[7] = Dictionary();

	LocalVector<MoteId> motes;
	ErrorCounter errors;
	MUTE_ERROR_PRINTING;
	for (const Dictionary &components : { unknown_component, unknown_field, wrong_type, values_not_a_dictionary, name_not_text }) {
		CHECK_FALSE(make_template(components)->spawn(*shapes.world.ptr(), 3, motes));
	}
	CHECK_FALSE(shapes.tmpl->spawn(*shapes.world.ptr(), SwarmTemplate::MAX_SPAWN + 1, motes));
	{
		const SwarmLock lock(*shapes.world.ptr());
		CHECK_FALSE(shapes.tmpl->spawn(*shapes.world.ptr(), 1, motes));
	}
	UNMUTE_ERROR_PRINTING;
	CHECK(errors.count == 7);
	CHECK(motes.is_empty());
	CHECK(shapes.world->get_mote_count() == 0);
}

TEST_CASE("[SwarmTemplate] A script spawns through the same checks and gets ids back") {
	Shapes shapes(Ref<SwarmWorld>(heap_new(SwarmWorld)));
	const PackedInt64Array ids = shapes.tmpl->call("spawn", shapes.world, 2);
	CHECK(ids.size() == 2);
	CHECK(shapes.position_of(MoteId::from_bits(uint64_t(ids[1]))) == Vector3(1, 2, 3));
	CHECK(PackedInt64Array(shapes.tmpl->call("spawn", shapes.world)).size() == 1);

	ErrorCounter errors;
	MUTE_ERROR_PRINTING;
	CHECK(PackedInt64Array(shapes.tmpl->call("spawn", shapes.world, -1)).is_empty());
	CHECK(PackedInt64Array(shapes.tmpl->call("spawn", shapes.world, int64_t(SwarmTemplate::MAX_SPAWN) + 1)).is_empty());
	CHECK(PackedInt64Array(shapes.tmpl->call("spawn", Variant(), 1)).is_empty());
	UNMUTE_ERROR_PRINTING;
	CHECK(errors.count == 3);
	CHECK(shapes.world->get_mote_count() == 3);
}

} // namespace TestSwarmAnchor
