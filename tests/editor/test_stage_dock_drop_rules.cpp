/**************************************************************************/
/*  test_stage_dock_drop_rules.cpp                                        */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_stage_dock_drop_rules)

#ifdef TOOLS_ENABLED

#include "editor/docks/stage_dock_drop_rules.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"

namespace TestStageDockDropRules {

using namespace StageDropRules;
// The AI scene tools have a global type of the same name.
using Placement = StageDropRules::Placement;

// Root holds A, B, C and D. Root owns A, B and D. C has no owner, so the tree does not list it.
struct Row {
	Entity *root = heap_new(Entity);
	Entity *a = heap_new(Entity);
	Entity *b = heap_new(Entity);
	Entity *c = heap_new(Entity);
	Entity *d = heap_new(Entity);

	Row() {
		for (Entity *child : { a, b, c, d }) {
			root->add_child(child);
		}
		for (Entity *child : { a, b, d }) {
			child->set_owner(root);
		}
		Stage::get_singleton()->get_root()->add_child(root);
	}

	~Row() {
		Stage::get_singleton()->get_root()->remove_child(root);
		heap_delete(root);
	}
};

TEST_CASE("[Stage][Editor] Only owned entities are listed") {
	Row row;
	CHECK(is_listed(row.a, row.root));
	CHECK_FALSE(is_listed(row.c, row.root));
	CHECK_FALSE(is_listed(row.root, row.root));
}

TEST_CASE("[Stage][Editor] A drop above the root is refused") {
	Row row;
	const Placement placement = place_drop(row.root, -1, row.root);
	CHECK(placement.refused);
	CHECK(placement.parent == nullptr);
	CHECK(placement.position == -1);
}

TEST_CASE("[Stage][Editor] A drop above an entity lands at its index") {
	Row row;
	const Placement placement = place_drop(row.b, -1, row.root);
	CHECK_FALSE(placement.refused);
	CHECK(placement.parent == row.root);
	CHECK(placement.position == 1);
}

TEST_CASE("[Stage][Editor] A drop below skips entities the tree does not list") {
	Row row;
	const Placement placement = place_drop(row.b, 1, row.root);
	CHECK(placement.parent == row.root);
	CHECK(placement.position == 3);
}

TEST_CASE("[Stage][Editor] A drop below the last listed entity appends") {
	Row row;
	const Placement placement = place_drop(row.d, 1, row.root);
	CHECK(placement.parent == row.root);
	CHECK(placement.position == -1);
}

TEST_CASE("[Stage][Editor] A drop below the root stays inside the root") {
	Row row;
	const Placement placement = place_drop(row.root, 1, row.root);
	CHECK(placement.parent == row.root);
	CHECK(placement.position == -1);
}

TEST_CASE("[Stage][Editor] A drop as first child skips unlisted children") {
	Row row;
	row.root->move_child(row.c, 0);
	const Placement placement = place_drop(row.root, 2, row.root);
	CHECK(placement.parent == row.root);
	CHECK(placement.position == 1);
}

TEST_CASE("[Stage][Editor] A drop onto an entity appends to it") {
	Row row;
	const Placement placement = place_drop(row.a, 0, row.root);
	CHECK(placement.parent == row.a);
	CHECK(placement.position == -1);
	CHECK_FALSE(placement.refused);
}

} //namespace TestStageDockDropRules

#endif // TOOLS_ENABLED
