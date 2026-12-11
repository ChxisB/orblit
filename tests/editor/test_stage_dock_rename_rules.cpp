/**************************************************************************/
/*  test_stage_dock_rename_rules.cpp                                      */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_stage_dock_rename_rules)

#ifdef TOOLS_ENABLED

#include "editor/docks/stage_dock_rename_rules.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"

namespace TestStageDockRenameRules {

using namespace StageRenameRules;

// Root has the children A and C. A has the child B.
struct Branches {
	Entity *root = heap_new(Entity);
	Entity *a = heap_new(Entity);
	Entity *b = heap_new(Entity);
	Entity *c = heap_new(Entity);

	Branches() {
		root->set_name("Root");
		a->set_name("A");
		b->set_name("B");
		c->set_name("C");
		root->add_child(a);
		root->add_child(c);
		a->add_child(b);
		Stage::get_singleton()->get_root()->add_child(root);
	}

	~Branches() {
		Stage::get_singleton()->get_root()->remove_child(root);
		heap_delete(root);
	}
};

TEST_CASE("[Stage][Editor] Moving a branch gives every entity of it a path below the new parent") {
	Branches tree;
	RenameMap renames;

	collect_move_renames(tree.a, tree.c, renames);

	REQUIRE(renames.size() == 2);
	CHECK(String(renames[tree.a]) == "/root/Root/C/A");
	CHECK(String(renames[tree.b]) == "/root/Root/C/A/B");
}

TEST_CASE("[Stage][Editor] Moving a branch to nowhere marks all of it as deleted") {
	Branches tree;
	RenameMap renames;

	collect_move_renames(tree.a, nullptr, renames);

	REQUIRE(renames.size() == 2);
	CHECK(renames[tree.a].is_empty());
	CHECK(renames[tree.b].is_empty());
}

TEST_CASE("[Stage][Editor] A new name changes the path of the entity and of everything below it") {
	Branches tree;
	RenameMap renames;

	collect_name_change(tree.a, "Z", renames);

	REQUIRE(renames.size() == 2);
	CHECK(String(renames[tree.a]) == "/root/Root/Z");
	CHECK(String(renames[tree.b]) == "/root/Root/Z/B");
}

TEST_CASE("[Stage][Editor] A stored path follows the entity it points to") {
	Branches tree;
	RenameMap renames;

	SUBCASE("renamed target") {
		collect_name_change(tree.a, "Z", renames);
		EntityPath path("../A/B");
		REQUIRE(update_entity_path(tree.root, tree.c, path, renames));
		CHECK(String(path) == "../Z/B");
	}

	SUBCASE("sub names stay after the path") {
		collect_name_change(tree.b, "Q", renames);
		EntityPath path("B:position:x");
		REQUIRE(update_entity_path(tree.root, tree.a, path, renames));
		CHECK(String(path) == "Q:position:x");
	}

	SUBCASE("deleted target") {
		collect_move_renames(tree.b, nullptr, renames);
		EntityPath path("B");
		REQUIRE(update_entity_path(tree.root, tree.a, path, renames));
		CHECK(path.is_empty());
	}

	SUBCASE("target and owner move together") {
		collect_move_renames(tree.a, tree.c, renames);
		EntityPath path("B");
		REQUIRE(update_entity_path(tree.root, tree.a, path, renames));
		CHECK(String(path) == "B");
	}

	SUBCASE("moved owner keeps pointing at a target that stays") {
		collect_move_renames(tree.a, tree.c, renames);
		EntityPath path("../C");
		REQUIRE(update_entity_path(tree.root, tree.a, path, renames));
		CHECK(String(path) == "..");
	}

	SUBCASE("a path that needs no change") {
		collect_name_change(tree.a, "Z", renames);
		EntityPath path("../C");
		CHECK_FALSE(update_entity_path(tree.root, tree.c, path, renames));
		CHECK(String(path) == "../C");
	}
}

TEST_CASE("[Stage][Editor] A stored path to nowhere is left alone") {
	Branches tree;
	RenameMap renames;
	collect_name_change(tree.a, "Z", renames);

	EntityPath path("Missing");
	MUTE_ERROR_PRINTING;
	const bool changed = update_entity_path(tree.root, tree.c, path, renames);
	UNMUTE_ERROR_PRINTING;

	CHECK_FALSE(changed);
	CHECK(String(path) == "Missing");
}

} // namespace TestStageDockRenameRules

#endif // TOOLS_ENABLED
