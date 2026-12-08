/**************************************************************************/
/*  test_editor_popup_menu.cpp                                            */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_popup_menu)

#ifdef TOOLS_ENABLED

#include "core/config/engine.h"
#include "core/input/shortcut.h"
#include "core/os/os.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/popup_menu.h"

namespace TestEditorPopupMenu {

// The test runner sets the editor hint for every [Editor] case, so a game is the case that needs setting.
static float menu_width(bool in_in_editor) {
	Engine::get_singleton()->set_editor_hint(in_in_editor);

	Ref<InputEventKey> key;
	key.instantiate();
	key->set_keycode(Key::S);
	key->set_command_or_control_autoremap(true);
	Ref<Shortcut> shortcut;
	shortcut.instantiate();
	shortcut->set_events({ key });

	PopupMenu *menu = heap_new(PopupMenu);
	Stage::get_singleton()->get_root()->add_child(menu);
	menu->add_shortcut(shortcut);
	Stage::get_singleton()->process(0);
	const float width = menu->get_contents_minimum_size().x;
	heap_delete(menu);

	Engine::get_singleton()->set_editor_hint(true);
	return width;
}

TEST_CASE("[Stage][Editor][PopupMenu] Mac key glyphs show in the editor and not in a game") {
	const float editor_width = menu_width(true);
	const float game_width = menu_width(false);

	if (OS::prefer_meta_over_ctrl()) {
		// One glyph is narrower than the word Command.
		CHECK(editor_width < game_width);
	} else {
		CHECK(editor_width == doctest::Approx(game_width));
	}
}

} // namespace TestEditorPopupMenu

#endif // TOOLS_ENABLED
