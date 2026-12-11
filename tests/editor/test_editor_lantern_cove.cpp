/**************************************************************************/
/*  test_editor_lantern_cove.cpp                                          */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_lantern_cove)

#ifdef TOOLS_ENABLED

#include "editor/project_manager/lantern_cove.h"
#include "editor/project_manager/launcher_art.h"
#include "scene/stage/entity.h"

namespace TestEditorLanternCove {

static int count_class(const Entity *in_node_arg, const StringName &in_class) {
	int total = in_node_arg->is_class(in_class) ? 1 : 0;
	for (int i = 0; i < in_node_arg->get_child_count(); i++) {
		total += count_class(in_node_arg->get_child(i), in_class);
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

	heap_delete(cove);
}

TEST_CASE("[Editor][LanternCove] The launcher art draws the embedded picture and holds no viewport") {
	LauncherArt *art = heap_new(LauncherArt);

	CHECK(art->get_mouse_filter() == Control::MOUSE_FILTER_IGNORE);
	CHECK(art->get_child_count() == 0);

	heap_delete(art);
}

TEST_CASE("[Editor][LanternCove] The launcher picture decodes as a tall picture") {
	const Ref<Image> image = LauncherArt::load_picture();

	CHECK(image->get_width() == 1360);
	CHECK(image->get_height() == 1624);
}

} // namespace TestEditorLanternCove

#endif // TOOLS_ENABLED
