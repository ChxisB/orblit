/**************************************************************************/
/*  test_stage_dock_selection_rules.cpp                                   */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_stage_dock_selection_rules)

#ifdef TOOLS_ENABLED

#include "editor/docks/stage_dock_selection_rules.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"

namespace TestStageDockSelectionRules {

using namespace StageSelectionRules;

// Root holds A, B and C. A holds A1 and B holds B1.
struct Family {
	Entity *root = heap_new(Entity);
	Entity *a = heap_new(Entity);
	Entity *b = heap_new(Entity);
	Entity *c = heap_new(Entity);
	Entity *a1 = heap_new(Entity);
	Entity *b1 = heap_new(Entity);

	Family() {
		root->add_child(a);
		root->add_child(b);
		root->add_child(c);
		a->add_child(a1);
		b->add_child(b1);
		Stage::get_singleton()->get_root()->add_child(root);
	}

	~Family() {
		Stage::get_singleton()->get_root()->remove_child(root);
		heap_delete(root);
	}
};

static List<Entity *> pick(std::initializer_list<Entity *> in_entities) {
	List<Entity *> list;
	for (Entity *entity : in_entities) {
		list.push_back(entity);
	}
	return list;
}

TEST_CASE("[Stage][Editor] The shallowest entity of a selection is the top level") {
	Family family;

	const TopLevel result = find_top_level(pick({ family.a1, family.c }), family.root);
	CHECK(result.top == family.c);
	CHECK(result.single_parent);
}

TEST_CASE("[Stage][Editor] A single entity is its own top level") {
	Family family;

	const TopLevel result = find_top_level(pick({ family.b1 }), family.root);
	CHECK(result.top == family.b1);
	CHECK(result.single_parent);
}

TEST_CASE("[Stage][Editor] At equal depth under one parent the first in tree order wins") {
	Family family;

	CHECK(find_top_level(pick({ family.c, family.a }), family.root).top == family.a);
	CHECK(find_top_level(pick({ family.a, family.c, family.b }), family.root).top == family.a);
}

TEST_CASE("[Stage][Editor] Equal depth under different parents keeps the first and drops the single parent") {
	Family family;

	const TopLevel result = find_top_level(pick({ family.b1, family.a1 }), family.root);
	CHECK(result.top == family.b1);
	CHECK_FALSE(result.single_parent);
}

TEST_CASE("[Stage][Editor] A shallower entity restores the single parent state") {
	Family family;

	const TopLevel result = find_top_level(pick({ family.b1, family.a1, family.c }), family.root);
	CHECK(result.top == family.c);
	CHECK(result.single_parent);
}

TEST_CASE("[Stage][Editor] A selection matches the same entities in any order") {
	Family family;
	HashMap<ObjectID, Object *> selection;
	selection[family.a->get_instance_id()] = family.a;
	selection[family.b->get_instance_id()] = family.b;

	Vector<Entity *> same;
	same.push_back(family.b);
	same.push_back(family.a);
	CHECK(has_same_members(same, selection));

	Vector<Entity *> other;
	other.push_back(family.a);
	other.push_back(family.c);
	CHECK_FALSE(has_same_members(other, selection));

	Vector<Entity *> fewer;
	fewer.push_back(family.a);
	CHECK_FALSE(has_same_members(fewer, selection));
	CHECK_FALSE(has_same_members(Vector<Entity *>(), selection));
}

TEST_CASE("[Stage][Editor] Entities owned by the scene root can be renamed and replaced") {
	Family family;
	for (Entity *entity : { family.a, family.b, family.a1 }) {
		entity->set_owner(family.root);
	}

	const EditRights rights = find_edit_rights(pick({ family.root, family.a, family.a1 }), family.root);
	CHECK(rights.can_rename);
	CHECK(rights.can_replace);
}

TEST_CASE("[Stage][Editor] An instance cannot change type but can be renamed") {
	Family family;
	family.a->set_owner(family.root);
	family.a->set_scene_file_path("res://instance.scn");

	const EditRights rights = find_edit_rights(pick({ family.a }), family.root);
	CHECK(rights.can_rename);
	CHECK_FALSE(rights.can_replace);
}

TEST_CASE("[Stage][Editor] The scene root itself counts as an own entity") {
	Family family;
	family.root->set_scene_file_path("res://root.scn");

	const EditRights rights = find_edit_rights(pick({ family.root }), family.root);
	CHECK(rights.can_rename);
	CHECK(rights.can_replace);
}

TEST_CASE("[Stage][Editor] An entity owned by another entity is foreign") {
	Family family;
	family.a->set_owner(family.root);
	family.a1->set_owner(family.a);

	const EditRights rights = find_edit_rights(pick({ family.a, family.a1 }), family.root);
	CHECK_FALSE(rights.can_rename);
	CHECK_FALSE(rights.can_replace);
}

TEST_CASE("[Stage][Editor] An empty selection keeps every right") {
	Family family;
	const EditRights rights = find_edit_rights(pick({}), family.root);
	CHECK(rights.can_rename);
	CHECK(rights.can_replace);
}

} // namespace TestStageDockSelectionRules

#endif // TOOLS_ENABLED
