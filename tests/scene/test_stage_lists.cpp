/**************************************************************************/
/*  test_stage_lists.cpp                                                  */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_stage_lists)

#include "core/containers/local_vector.h"
#include "core/containers/vector.h"
#include "scene/stage/entity.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"

namespace TestStageLists {

constexpr int NOTE = 7001;
constexpr const char *GROUP = "stage_lists_group";

struct Log {
	LocalVector<Entity *> frames;
	LocalVector<Entity *> steps;
	LocalVector<Entity *> notes;
};

class Probe : public Entity {
	ORBLIT_CLASS(Probe, Entity);

protected:
	void _notification(int in_what) {
		if (log == nullptr) {
			return;
		}
		switch (in_what) {
			case NOTIFICATION_FRAME:
				log->frames.push_back(this);
				break;
			case NOTIFICATION_STEP:
				log->steps.push_back(this);
				break;
			case NOTE:
				log->notes.push_back(this);
				if (victim != nullptr) {
					Entity *doomed = victim;
					victim = nullptr;
					heap_delete(doomed);
				}
				break;
		}
	}

public:
	Log *log = nullptr;
	Entity *victim = nullptr;
};

// A parent under the root with probes as children, freed with the rig.
struct Rig {
	Entity *parent = heap_new(Entity);
	Log log;

	Rig() { Stage::get_singleton()->get_root()->add_child(parent); }
	~Rig() { heap_delete(parent); }

	Probe *spawn() {
		Probe *probe = heap_new(Probe);
		probe->log = &log;
		parent->add_child(probe);
		return probe;
	}
};

static LocalVector<Entity *> list_of(std::initializer_list<Entity *> in_items) {
	LocalVector<Entity *> items;
	for (Entity *item : in_items) {
		items.push_back(item);
	}
	return items;
}

static bool is_same(const Vector<Entity *> &in_actual, const LocalVector<Entity *> &in_expected) {
	if (uint32_t(in_actual.size()) != in_expected.size()) {
		return false;
	}
	for (uint32_t i = 0; i < in_expected.size(); i++) {
		if (in_actual[i] != in_expected[i]) {
			return false;
		}
	}
	return true;
}

static bool is_same(const LocalVector<Entity *> &in_actual, const LocalVector<Entity *> &in_expected) {
	if (in_actual.size() != in_expected.size()) {
		return false;
	}
	for (uint32_t i = 0; i < in_expected.size(); i++) {
		if (in_actual[i] != in_expected[i]) {
			return false;
		}
	}
	return true;
}

// The children that run a frame, lowest priority first and in tree order within one priority.
static LocalVector<Entity *> expect_frames(Entity *in_parent) {
	LocalVector<Entity *> expected;
	for (int priority = -5; priority <= 5; priority++) {
		for (int i = 0; i < in_parent->get_child_count(); i++) {
			Entity *child = in_parent->get_child(i);
			if (child->is_frame_enabled() && child->get_run_priority() == priority) {
				expected.push_back(child);
			}
		}
	}
	return expected;
}

static LocalVector<Entity *> get_children(Entity *in_parent) {
	LocalVector<Entity *> children;
	for (int i = 0; i < in_parent->get_child_count(); i++) {
		children.push_back(in_parent->get_child(i));
	}
	return children;
}

TEST_CASE("[Stage][StageLists] Group members come back in tree order") {
	Rig rig;
	Probe *probes[6];
	for (Probe *&probe : probes) {
		probe = rig.spawn();
	}
	for (const int i : { 3, 1, 5, 0, 4, 2 }) {
		probes[i]->add_to_group(GROUP);
	}
	Stage *stage = Stage::get_singleton();
	CHECK_EQ(stage->get_entity_count_in_group(GROUP), 6);
	CHECK(is_same(stage->get_entities_in_group(GROUP), get_children(rig.parent)));
	CHECK_EQ(stage->get_first_entity_in_group(GROUP), probes[0]);

	heap_delete(probes[2]);
	CHECK_EQ(stage->get_entity_count_in_group(GROUP), 5);
	CHECK(is_same(stage->get_entities_in_group(GROUP), get_children(rig.parent)));

	rig.parent->move_child(probes[5], 0);
	CHECK(is_same(stage->get_entities_in_group(GROUP), get_children(rig.parent)));
	CHECK_EQ(stage->get_first_entity_in_group(GROUP), probes[5]);

	Probe *late = rig.spawn();
	late->add_to_group(GROUP);
	CHECK(is_same(stage->get_entities_in_group(GROUP), get_children(rig.parent)));
}

TEST_CASE("[Stage][StageLists] A group call skips the freed and reaches the rest in order") {
	Rig rig;
	Probe *probes[5];
	for (Probe *&probe : probes) {
		probe = rig.spawn();
		probe->add_to_group(GROUP);
	}
	heap_delete(probes[1]);
	heap_delete(probes[3]);
	Stage::get_singleton()->notify_group(GROUP, NOTE);
	CHECK(is_same(rig.log.notes, list_of({ probes[0], probes[2], probes[4] })));
}

TEST_CASE("[Stage][StageLists] A member freed during a group call is skipped") {
	Rig rig;
	Probe *probes[4];
	for (Probe *&probe : probes) {
		probe = rig.spawn();
		probe->add_to_group(GROUP);
	}
	probes[0]->victim = probes[2];
	Stage::get_singleton()->notify_group(GROUP, NOTE);
	CHECK(is_same(rig.log.notes, list_of({ probes[0], probes[1], probes[3] })));
	CHECK_EQ(Stage::get_singleton()->get_entity_count_in_group(GROUP), 3);
}

TEST_CASE("[Stage][StageLists] A group is gone once its last member leaves") {
	Rig rig;
	Probe *probe = rig.spawn();
	probe->add_to_group(GROUP);
	CHECK(Stage::get_singleton()->has_group(GROUP));
	probe->remove_from_group(GROUP);
	CHECK_FALSE(Stage::get_singleton()->has_group(GROUP));
}

TEST_CASE("[Stage][StageLists] Frames run by priority then tree order through joins and leaves") {
	Rig rig;
	const int priorities[8] = { 0, 0, 1, 0, -1, 0, 1, 0 };
	Probe *probes[8];
	for (int i = 0; i < 8; i++) {
		probes[i] = rig.spawn();
		probes[i]->set_run_priority(priorities[i]);
		probes[i]->set_frame_enabled(true);
	}
	Stage *stage = Stage::get_singleton();
	stage->process(0.0);
	CHECK(is_same(rig.log.frames, expect_frames(rig.parent)));

	heap_delete(probes[2]);
	heap_delete(probes[5]);
	probes[0]->set_frame_enabled(false);
	rig.log.frames.clear();
	stage->process(0.0);
	CHECK_EQ(rig.log.frames.size(), 5u);
	CHECK(is_same(rig.log.frames, expect_frames(rig.parent)));

	Probe *late = rig.spawn();
	late->set_frame_enabled(true);
	rig.log.frames.clear();
	stage->process(0.0);
	CHECK(is_same(rig.log.frames, expect_frames(rig.parent)));
}

TEST_CASE("[Stage][StageLists] Moving a processing entity moves its frame") {
	Rig rig;
	Probe *probes[4];
	for (Probe *&probe : probes) {
		probe = rig.spawn();
		probe->set_frame_enabled(true);
	}
	Stage *stage = Stage::get_singleton();
	stage->process(0.0);
	rig.parent->move_child(probes[3], 0);
	rig.log.frames.clear();
	stage->process(0.0);
	CHECK(is_same(rig.log.frames, expect_frames(rig.parent)));
	CHECK_EQ(rig.log.frames[0], probes[3]);
}

TEST_CASE("[Stage][StageLists] An entity that turns frames off and on runs once") {
	Rig rig;
	Probe *probe = rig.spawn();
	probe->set_frame_enabled(true);
	probe->set_frame_enabled(false);
	probe->set_frame_enabled(true);
	Stage::get_singleton()->process(0.0);
	CHECK_EQ(rig.log.frames.size(), 1u);
}

TEST_CASE("[Stage][StageLists] Steps run in physics priority order after leaves") {
	Rig rig;
	Probe *probes[5];
	for (int i = 0; i < 5; i++) {
		probes[i] = rig.spawn();
		probes[i]->set_run_physics_priority(4 - i);
		probes[i]->set_step_enabled(true);
	}
	heap_delete(probes[1]);
	Stage::get_singleton()->physics_process(0.0);
	CHECK(is_same(rig.log.steps, list_of({ probes[4], probes[3], probes[2], probes[0] })));
}

TEST_CASE("[Stage][StageLists] Freeing a whole processing subtree empties the lists") {
	Rig rig;
	for (int i = 0; i < 40; i++) {
		Probe *probe = rig.spawn();
		probe->set_frame_enabled(true);
		probe->set_step_enabled(true);
	}
	while (rig.parent->get_child_count() > 0) {
		heap_delete(rig.parent->get_child(rig.parent->get_child_count() - 1));
	}
	Stage::get_singleton()->process(0.0);
	Stage::get_singleton()->physics_process(0.0);
	CHECK(rig.log.frames.is_empty());
	CHECK(rig.log.steps.is_empty());
}

} // namespace TestStageLists
