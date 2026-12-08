/**************************************************************************/
/*  test_editor_lantern_cove.cpp                                          */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_lantern_cove)

#ifdef TOOLS_ENABLED

#include "editor/project_manager/lantern_cove.h"
#include "editor/project_manager/launcher_art.h"
#include "scene/stage/entity.h"
#include "scene/stage/viewport.h"

namespace TestEditorLanternCove {

static int count_class(const Entity *p_node, const StringName &p_class) {
	int total = p_node->is_class(p_class) ? 1 : 0;
	for (int i = 0; i < p_node->get_child_count(); i++) {
		total += count_class(p_node->get_child(i), p_class);
	}
	return total;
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

TEST_CASE("[Editor][LanternCove] The launcher art holds the cove in a viewport that is drawn once") {
	LauncherArt *art = memnew(LauncherArt);

	CHECK(art->get_mouse_filter() == Control::MOUSE_FILTER_IGNORE);
	SubViewport *viewport = Object::cast_to<SubViewport>(art->get_child(0));
	REQUIRE(viewport != nullptr);
	CHECK(viewport->get_update_mode() == SubViewport::UPDATE_DISABLED);
	CHECK(viewport->get_child_count() == 1);
	CHECK(viewport->get_child(0)->get_name() == "LanternCove");

	memdelete(art);
}

} // namespace TestEditorLanternCove

#endif // TOOLS_ENABLED
