/**************************************************************************/
/*  test_editor_lantern_cove.cpp                                          */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_lantern_cove)

#ifdef TOOLS_ENABLED

#include "editor/project_manager/lantern_cove.h"
#include "scene/resources/prefab.h"
#include "scene/stage/entity.h"

namespace TestEditorLanternCove {

static int count_class(const Entity *in_node_arg, const StringName &in_class) {
	int total = in_node_arg->is_class(in_class) ? 1 : 0;
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		total += count_class(in_node_arg->get_child(i), in_class);
	}
	return total;
}

static bool all_owned_by(Entity *in_root, const Entity *in_node_arg) {
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		const Entity *child = in_node_arg->get_child(i);
		if (child->get_owner() != in_root || !all_owned_by(in_root, child)) {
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

	heap_delete(cove);
}

TEST_CASE("[Editor][LanternCove] Every node is owned by the root, so the scene packs") {
	Entity *cove = LanternCove::build();
	CHECK(all_owned_by(cove, cove));

	Ref<Prefab> scene;
	scene.instantiate();
	REQUIRE(scene->pack(cove) == OK);
	heap_delete(cove);

	Entity *copy = scene->instantiate(Prefab::GEN_EDIT_STATE_DISABLED);
	REQUIRE(copy != nullptr);
	CHECK(count_class(copy, "OmniLight3D") == 6);
	CHECK(copy->find_child("Lighthouse lamp", true, false) != nullptr);
	heap_delete(copy);
}

} // namespace TestEditorLanternCove

#endif // TOOLS_ENABLED
