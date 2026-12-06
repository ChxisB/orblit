/**************************************************************************/
/*  test_editor_search_chip.cpp                                           */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_search_chip)

#ifdef TOOLS_ENABLED

#include "editor/settings/editor_settings.h"
#include "editor/widgets/editor_search_chip.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "tests/click_helpers.h"
#include "tests/signal_watcher.h"

namespace TestEditorSearchChip {

TEST_CASE("[Stage][Editor] The Search chip shows the key that opens the palette") {
	const Ref<Shortcut> shortcut = ED_SHORTCUT("test/search_chip", "Search Chip", KeyModifierMask::CMD_OR_CTRL | Key::K);
	EditorSearchChip *chip = heap_new(EditorSearchChip(shortcut));
	Stage::get_singleton()->get_root()->add_child(chip);
	chip->set_position(Point2(20, 20));
	chip->set_size(Size2(140, 30));
	MessageQueue::get_singleton()->flush();

	SUBCASE("the key is the shortcut text") {
		CHECK(chip->get_key_text().ends_with("K"));
	}

	SUBCASE("a rebound shortcut changes the key") {
		const String before = chip->get_key_text();
		Array events;
		Ref<InputEventKey> event;
		event.instantiate();
		event->set_keycode(Key::J);
		events.push_back(event);
		shortcut->set_events(events);
		CHECK(chip->get_key_text() != before);
		CHECK(chip->get_key_text() == "J");
	}

	SUBCASE("a click presses the chip") {
		SIGNAL_WATCH(chip, "pressed");
		TestClicks::click(chip);
		SIGNAL_CHECK("pressed", Array{ Array() });
		SIGNAL_UNWATCH(chip, "pressed");
	}

	heap_delete(chip);
}

} // namespace TestEditorSearchChip

#endif // TOOLS_ENABLED
