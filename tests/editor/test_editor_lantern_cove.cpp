/**************************************************************************/
/*  test_editor_lantern_cove.cpp                                          */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_lantern_cove)

#ifdef TOOLS_ENABLED

#include "editor/project_manager/lantern_cove.h"
#include "scene/resources/prefab.h"
#include "scene/stage/entity.h"

namespace TestEditorLanternCove {

static int count_class(const Entity *p_node, const StringName &p_class) {
	int total = p_node->is_class(p_class) ? 1 : 0;
	for (int i = 0; i < p_node->get_child_count(); i++) {
		total += count_class(p_node->get_child(i), p_class);
	}
	return total;
}

static bool all_owned_by(Entity *p_root, const Entity *p_node) {
	for (int i = 0; i < p_node->get_child_count(); i++) {
		const Entity *child = p_node->get_child(i);
		if (child->get_owner() != p_root || !all_owned_by(p_root, child)) {
			return false;
		}
	}
	return true;
}

TEST_CASE("[Editor][LanternCove] The cove holds a lighthouse, huts, a quay, boats and a camera") {
	Entity *cove = LanternCove::build();

	CHECK(cove->get_name() == "LanternCove");
	CHECK(count_class(cove, "WorldEnvironment") == 1);
	CHECK(count_class(cove, "DirectionalLight3D") == 2);
	CHECK(count_class(cove, "Camera3D") == 1);
	CHECK(cove->find_child("Tower", true, false) != nullptr);
	CHECK(cove->find_child("Quay", true, false) != nullptr);
	CHECK(cove->find_child("Cottage", true, false) != nullptr);
	CHECK(cove->find_child("Boat", true, false) != nullptr);
	// The lighthouse lamp and five quay lamps.
	CHECK(count_class(cove, "OmniLight3D") == 6);
	CHECK(count_class(cove, "MeshInstance3D") > 30);

	memdelete(cove);
}

TEST_CASE("[Editor][LanternCove] Every node is owned by the root, so the scene packs") {
	Entity *cove = LanternCove::build();
	CHECK(all_owned_by(cove, cove));

	Ref<Prefab> scene;
	scene.instantiate();
	REQUIRE(scene->pack(cove) == OK);
	memdelete(cove);

	Entity *copy = scene->instantiate(Prefab::GEN_EDIT_STATE_DISABLED);
	REQUIRE(copy != nullptr);
	CHECK(count_class(copy, "OmniLight3D") == 6);
	CHECK(copy->find_child("Lighthouse lamp", true, false) != nullptr);
	memdelete(copy);
}

} // namespace TestEditorLanternCove

#endif // TOOLS_ENABLED
