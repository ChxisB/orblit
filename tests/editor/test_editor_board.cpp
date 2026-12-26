/**************************************************************************/
/*  test_editor_board.cpp                                                 */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_board)

#ifdef TOOLS_ENABLED

#include "editor/widgets/editor_board.h"
#include "scene/ui/button.h"

namespace TestEditorBoard {

TEST_CASE("[Editor] A two way switch holds one segment down") {
	EditorSegments *segments = heap_new(EditorSegments);
	Button *first = segments->add_segment("Step through");
	Button *second = segments->add_segment("Speed");

	CHECK(segments->get_current() == 0);
	CHECK(first->is_pressed());

	segments->set_current(1);
	CHECK(segments->get_current() == 1);
	CHECK_FALSE(first->is_pressed());
	CHECK(second->is_pressed());

	// A press on the segment already down leaves it down.
	second->set_pressed(true);
	CHECK(segments->get_current() == 1);

	// A panel showing neither view leaves both up.
	segments->set_current(-1);
	CHECK(segments->get_current() == -1);
	CHECK_FALSE(second->is_pressed());

	heap_delete(segments);
}

TEST_CASE("[Editor] An empty state and a card show their words") {
	EditorEmptyState *empty = heap_new(EditorEmptyState("Error", "No problems", "What your game prints shows up here."));
	CHECK(empty->get_title() == "No problems");
	CHECK(empty->get_note() == "What your game prints shows up here.");
	empty->set_title("Play your game");
	CHECK(empty->get_title() == "Play your game");

	EditorCard *card = heap_new(EditorCard("Values right now"));
	CHECK(card->get_title() == "Values right now");

	heap_delete(card);
	heap_delete(empty);
}

} // namespace TestEditorBoard

#endif // TOOLS_ENABLED
