/**************************************************************************/
/*  test_editor_crumb.cpp                                                 */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_crumb)

#ifdef TOOLS_ENABLED

#include "editor/widgets/editor_crumb.h"

namespace TestEditorCrumb {

TEST_CASE("[Editor][EditorCrumb] The crumb names the project and the open scene") {
	EditorCrumb *crumb = heap_new(EditorCrumb);

	SUBCASE("a project with no scene shows only its name") {
		crumb->set_location("Lantern Cove", String(), false);
		CHECK(crumb->get_text() == "Lantern Cove");
		CHECK_FALSE(crumb->is_unsaved_shown());
	}

	SUBCASE("an open scene follows the name after a slash") {
		crumb->set_location("Lantern Cove", "main.oscn", false);
		CHECK(crumb->get_text() == "Lantern Cove / main.oscn");
		CHECK_FALSE(crumb->is_unsaved_shown());
	}

	SUBCASE("unsaved changes show a dot after the scene") {
		crumb->set_location("Lantern Cove", "main.oscn", true);
		CHECK(crumb->is_unsaved_shown());
	}

	SUBCASE("closing the scene hides the slash and the dot") {
		crumb->set_location("Lantern Cove", "main.oscn", true);
		crumb->set_location("Lantern Cove", String(), false);
		CHECK(crumb->get_text() == "Lantern Cove");
		CHECK_FALSE(crumb->is_unsaved_shown());
	}

	SUBCASE("a long name is cut with an ellipsis so the crumb keeps its width") {
		const String long_name = String("n").repeat(60);
		crumb->set_location(long_name, long_name + ".oscn", false);
		const String cut = String("n").repeat(27) + U"…";
		CHECK(crumb->get_text() == vformat("%s / %s", cut, cut));
	}

	heap_delete(crumb);
}

} // namespace TestEditorCrumb

#endif // TOOLS_ENABLED
