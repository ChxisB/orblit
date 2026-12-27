/**************************************************************************/
/*  test_editor_tool_shelf.cpp                                            */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_tool_shelf)

#ifdef TOOLS_ENABLED

#include "editor/settings/editor_settings.h"
#include "editor/widgets/editor_tool_shelf.h"
#include "editor/widgets/editor_toolbar_group.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/box_container.h"
#include "scene/ui/check_button.h"
#include "tests/signal_watcher.h"

namespace TestEditorToolShelf {

static const char *SETTING = "test/hidden_tools";

struct Toolbar {
	HBoxContainer *bar = nullptr;
	Button *move = nullptr;
	Button *ruler = nullptr;
	EditorToolShelf *shelf = nullptr;
};

static Button *add_tool(EditorToolShelf *in_shelf, BoxContainer *in_pill, const String &in_id, Key in_key) {
	Button *button = heap_new(Button);
	in_pill->add_child(button);
	button->set_shortcut(ED_SHORTCUT("test/shelf_" + in_id, in_id, in_key));
	in_shelf->add_tool({ in_id, in_id, button, { button } });
	return button;
}

// Two pills, one with the move tool and one with the ruler, and the ruler hidden by default.
static Toolbar make_toolbar() {
	PackedStringArray hidden;
	hidden.push_back("ruler");
	EditorSettings::get_singleton()->set_setting(SETTING, hidden);
	EditorSettings::get_singleton()->set_initial_value(SETTING, hidden, false);

	Toolbar made;
	made.bar = heap_new(HBoxContainer);
	BoxContainer *first = EditorToolbarGroup::create(made.bar);
	BoxContainer *second = EditorToolbarGroup::create(made.bar);
	made.shelf = heap_new(EditorToolShelf(SETTING));
	made.bar->add_child(made.shelf);
	made.shelf->add_section("Tools");
	made.move = add_tool(made.shelf, first, "move", Key::W);
	made.ruler = add_tool(made.shelf, second, "ruler", Key::M);
	Stage::get_singleton()->get_root()->add_child(made.bar);
	made.shelf->apply();
	MessageQueue::get_singleton()->flush();
	return made;
}

static void press_key(Key in_key) {
	Ref<InputEventKey> event = InputEventKey::create_reference(in_key);
	event->set_pressed(true);
	Stage::get_singleton()->get_root()->push_input(event);
	MessageQueue::get_singleton()->flush();
}

static bool is_pill_visible(const Button *in_button) {
	return Object::cast_to<Control>(in_button->get_parent()->get_parent())->is_visible();
}

TEST_CASE("[Stage][Editor] The tool shelf shows the tools its setting does not hide") {
	const Toolbar made = make_toolbar();

	SUBCASE("a hidden tool and its empty pill are out of sight") {
		CHECK(made.move->is_visible());
		CHECK(is_pill_visible(made.move));
		CHECK_FALSE(made.ruler->is_visible());
		CHECK_FALSE(is_pill_visible(made.ruler));
		CHECK(made.shelf->get_shown_count() == 1);
	}

	SUBCASE("a switch shows a tool and keeps the choice") {
		CheckButton *toggle = Object::cast_to<CheckButton>(made.shelf->find_child("ruler", true, false));
		REQUIRE(toggle);
		CHECK_FALSE(toggle->is_pressed());
		toggle->set_pressed(true);
		CHECK(made.ruler->is_visible());
		CHECK(is_pill_visible(made.ruler));
		const PackedStringArray hidden = EditorSettings::get_singleton()->get_setting(SETTING);
		CHECK_FALSE(hidden.has("ruler"));
	}

	SUBCASE("a tool switched off is listed in the setting") {
		made.shelf->set_tool_shown("move", false);
		const PackedStringArray hidden = EditorSettings::get_singleton()->get_setting(SETTING);
		CHECK(hidden.has("move"));
		CHECK_FALSE(made.move->is_visible());
		CHECK(made.shelf->get_shown_count() == 0);
	}

	SUBCASE("reset brings the default back") {
		made.shelf->set_tool_shown("move", false);
		made.shelf->set_tool_shown("ruler", true);
		made.shelf->reset_to_default();
		CHECK(made.move->is_visible());
		CHECK_FALSE(made.ruler->is_visible());
	}

	SUBCASE("a hidden tool still answers its key") {
		SIGNAL_WATCH(made.ruler, "pressed");
		press_key(Key::M);
		SIGNAL_CHECK("pressed", { {} });
		SIGNAL_UNWATCH(made.ruler, "pressed");
	}

	SUBCASE("no key reaches a hidden tool while the toolbar is out of sight") {
		made.bar->hide();
		SIGNAL_WATCH(made.ruler, "pressed");
		press_key(Key::M);
		SIGNAL_CHECK_FALSE("pressed");
		SIGNAL_UNWATCH(made.ruler, "pressed");
	}

	heap_delete(made.bar);
}

} // namespace TestEditorToolShelf

#endif // TOOLS_ENABLED
