/**************************************************************************/
/*  test_editor_switcher.cpp                                              */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_editor_switcher)

#ifdef TOOLS_ENABLED

#include "core/io/config_file.h"
#include "editor/editor_main_screen.h"
#include "editor/script/graph_script_editor.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/editor_switcher.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/label.h"
#include "scene/ui/popup.h"
#include "scene/ui/tab_container.h"
#include "tests/click_helpers.h"

namespace TestEditorSwitcher {

using TestClicks::click;
using TestClicks::find_button;

static Label *find_label(const Entity *in_from, const String &in_text) {
	const Label *self = Object::cast_to<Label>(in_from);
	if (self != nullptr && self->get_text() == in_text) {
		return const_cast<Label *>(self);
	}
	for (int i = 0; i < in_from->get_child_count(); i++) {
		Label *found = find_label(in_from->get_child(i), in_text);
		if (found != nullptr) {
			return found;
		}
	}
	return nullptr;
}

TEST_CASE("[Stage][Editor] A key belongs to the view that holds focus") {
	Control *main = heap_new(Control);
	Control *left = heap_new(Control);
	Control *right = heap_new(Control);
	Control *dock = heap_new(Control);
	Control *in_left = heap_new(Control);
	Control *in_right = heap_new(Control);
	for (Control *field : { in_left, in_right, dock }) {
		field->set_focus_mode(Control::FOCUS_ALL);
	}
	Stage::get_singleton()->get_root()->add_child(main);
	Stage::get_singleton()->get_root()->add_child(dock);
	main->add_child(left);
	main->add_child(right);
	left->add_child(in_left);
	right->add_child(in_right);

	SUBCASE("nothing focused leaves the keys with the view") {
		CHECK_FALSE(EditorMainScreen::is_focus_in_other_view(main, left));
		CHECK_FALSE(EditorMainScreen::is_focus_in_other_view(main, right));
	}

	SUBCASE("focus inside the view keeps its keys, and the other view loses them") {
		in_left->grab_focus();
		CHECK_FALSE(EditorMainScreen::is_focus_in_other_view(main, left));
		CHECK(EditorMainScreen::is_focus_in_other_view(main, right));
	}

	SUBCASE("the view itself holding focus counts as inside it") {
		left->set_focus_mode(Control::FOCUS_ALL);
		left->grab_focus();
		CHECK_FALSE(EditorMainScreen::is_focus_in_other_view(main, left));
		CHECK(EditorMainScreen::is_focus_in_other_view(main, right));
	}

	SUBCASE("focus in a dock outside the main screen keeps the keys with both views") {
		dock->grab_focus();
		CHECK_FALSE(EditorMainScreen::is_focus_in_other_view(main, left));
		CHECK_FALSE(EditorMainScreen::is_focus_in_other_view(main, right));
	}

	heap_delete(main);
	heap_delete(dock);
}

TEST_CASE("[Stage][Editor] Clicks in the switcher pick a screen and the Both screen") {
	// EditorNode registers these in the real editor. The switcher reads them to print the key hint.
	ED_SHORTCUT("editor/place_world", "Open World", Key::KEY_1);
	ED_SHORTCUT("editor/place_logic", "Open Logic", Key::KEY_2);
	ED_SHORTCUT("editor/place_game", "Open Game", Key::KEY_3);
	TabContainer *tabs = heap_new(TabContainer);
	Control *flat = heap_new(Control);
	flat->set_name("2D");
	Control *space = heap_new(Control);
	space->set_name("3D");
	for (Control *screen : { flat, space }) {
		screen->set_custom_minimum_size(Size2(100, 50));
		tabs->add_child(screen);
	}
	EditorSwitcher *switcher = heap_new(EditorSwitcher(tabs));
	Stage::get_singleton()->get_root()->add_child(tabs);
	Stage::get_singleton()->get_root()->add_child(switcher);
	switcher->set_position(Point2(0, 300));
	switcher->set_size(Size2(300, 40));
	tabs->set_current_tab(0);
	MessageQueue::get_singleton()->flush();

	PopupPanel *popup = nullptr;
	for (int i = 0; i < switcher->get_child_count(); i++) {
		popup = Object::cast_to<PopupPanel>(switcher->get_child(i));
		if (popup != nullptr) {
			break;
		}
	}
	REQUIRE(popup != nullptr);

	SUBCASE("a click on the header opens the list") {
		click(switcher->get_global_rect().get_center());
		CHECK(popup->is_visible());
		CHECK(find_button(popup, "Both") != nullptr);
	}

	SUBCASE("a click on Both shows the pair, and a click on a segment ends it") {
		click(switcher->get_global_rect().get_center());
		REQUIRE(popup->is_visible());
		Button *both = find_button(popup, "Both");
		REQUIRE(both != nullptr);
		click(popup->get_position() + both->get_global_rect().get_center());
		CHECK(tabs->get_side_tab() == 0);
		CHECK(flat->is_visible());
		CHECK(space->is_visible());
		CHECK(find_label(switcher, U"· Both") != nullptr);

		click(switcher->get_global_rect().get_center());
		REQUIRE(popup->is_visible());
		Button *only_3d = find_button(popup, "3D");
		REQUIRE(only_3d != nullptr);
		click(popup->get_position() + only_3d->get_global_rect().get_center());
		CHECK(tabs->get_side_tab() == -1);
		CHECK(tabs->get_current_tab() == 1);
		CHECK_FALSE(flat->is_visible());
		CHECK(space->is_visible());
	}

	heap_delete(switcher);
	heap_delete(tabs);
}

TEST_CASE("[Stage][Editor] The Both screen and its split are kept with the layout") {
	ED_SHORTCUT("editor/place_world", "Open World", Key::KEY_1);
	ED_SHORTCUT("editor/place_logic", "Open Logic", Key::KEY_2);
	ED_SHORTCUT("editor/place_game", "Open Game", Key::KEY_3);
	TabContainer *tabs = heap_new(TabContainer);
	for (const char *name : { "2D", "3D" }) {
		Control *screen = heap_new(Control);
		screen->set_name(name);
		tabs->add_child(screen);
	}
	EditorSwitcher *switcher = heap_new(EditorSwitcher(tabs));
	Stage::get_singleton()->get_root()->add_child(tabs);
	Stage::get_singleton()->get_root()->add_child(switcher);
	tabs->set_size(Size2(800, 300));
	tabs->set_current_tab(1);
	MessageQueue::get_singleton()->flush();

	Ref<ConfigFile> config;
	config.instantiate();

	SUBCASE("the pair and the split come back") {
		tabs->set_side_tab(0, 8);
		tabs->set_side_ratio(0.3);
		switcher->save_both_to_config(config, "Section");
		tabs->set_side_tab(-1);
		tabs->set_side_ratio(0.5);

		switcher->load_both_from_config(config, "Section");
		CHECK(tabs->get_side_tab() == 0);
		CHECK(tabs->get_side_ratio() == doctest::Approx(0.3));
		CHECK(find_label(switcher, U"· Both") != nullptr);
	}

	SUBCASE("a layout saved without the pair keeps the split and no pair") {
		tabs->set_side_tab(0, 8);
		switcher->save_both_to_config(config, "Section");
		tabs->set_side_tab(-1);
		tabs->set_side_ratio(0.6);
		switcher->save_both_to_config(config, "Section");
		CHECK_FALSE(config->has_section_key("Section", "both_left_screen"));

		tabs->set_side_ratio(0.5);
		switcher->load_both_from_config(config, "Section");
		CHECK(tabs->get_side_tab() == -1);
		CHECK(tabs->get_side_ratio() == doctest::Approx(0.6));
	}

	SUBCASE("a screen that is missing or is the current one does not pair") {
		config->set_value("Section", "both_left_screen", "Script");
		switcher->load_both_from_config(config, "Section");
		CHECK(tabs->get_side_tab() == -1);

		config->set_value("Section", "both_left_screen", "3D");
		switcher->load_both_from_config(config, "Section");
		CHECK(tabs->get_side_tab() == -1);
	}

	heap_delete(switcher);
	heap_delete(tabs);
}

// The script editor owns the open scripts. The test stands in for it.
class FakeLogicModes : public LogicModes {
public:
	Mode mode = MODE_NONE;
	int shown = -1;
	Callable listener;

	virtual Mode get_mode() const override { return mode; }
	virtual void show_mode(Mode in_mode) override {
		shown = in_mode;
		mode = in_mode;
		listener.call();
	}
	virtual void set_mode_listener(const Callable &in_listener) override { listener = in_listener; }
};

TEST_CASE("[Stage][Editor] The Logic row offers Visual and Code") {
	ED_SHORTCUT("editor/place_world", "Open World", Key::KEY_1);
	ED_SHORTCUT("editor/place_logic", "Open Logic", Key::KEY_2);
	ED_SHORTCUT("editor/place_game", "Open Game", Key::KEY_3);
	TabContainer *tabs = heap_new(TabContainer);
	for (const char *name : { "3D", "Script" }) {
		Control *screen = heap_new(Control);
		screen->set_name(name);
		screen->set_custom_minimum_size(Size2(100, 50));
		tabs->add_child(screen);
	}
	FakeLogicModes modes;
	EditorSwitcher *switcher = heap_new(EditorSwitcher(tabs));
	Stage::get_singleton()->get_root()->add_child(tabs);
	Stage::get_singleton()->get_root()->add_child(switcher);
	switcher->set_position(Point2(0, 300));
	switcher->set_size(Size2(300, 40));
	tabs->set_current_tab(0);
	MessageQueue::get_singleton()->flush();

	PopupPanel *popup = nullptr;
	for (int i = 0; i < switcher->get_child_count(); i++) {
		popup = Object::cast_to<PopupPanel>(switcher->get_child(i));
		if (popup != nullptr) {
			break;
		}
	}
	REQUIRE(popup != nullptr);

	SUBCASE("without the script editor the row has no toggle") {
		click(switcher->get_global_rect().get_center());
		REQUIRE(popup->is_visible());
		CHECK(find_button(popup, "Visual") == nullptr);
		CHECK(find_button(popup, "Code") == nullptr);
	}

	SUBCASE("a click on Visual opens the Script screen in that mode, and the segment stays lit") {
		switcher->set_logic_modes(&modes);
		click(switcher->get_global_rect().get_center());
		REQUIRE(popup->is_visible());
		Button *visual = find_button(popup, "Visual");
		REQUIRE(visual != nullptr);
		REQUIRE(find_button(popup, "Code") != nullptr);
		// The current screen is 3D, so neither mode is lit.
		CHECK_FALSE(visual->is_pressed());
		CHECK_FALSE(find_button(popup, "Code")->is_pressed());

		click(popup->get_position() + visual->get_global_rect().get_center());
		CHECK(modes.shown == LogicModes::MODE_VISUAL);
		CHECK(tabs->get_current_tab() == 1);

		click(switcher->get_global_rect().get_center());
		REQUIRE(popup->is_visible());
		CHECK(find_button(popup, "Visual")->is_pressed());
		CHECK_FALSE(find_button(popup, "Code")->is_pressed());
	}

	SUBCASE("the header names the mode while the Logic screen is shown") {
		switcher->set_logic_modes(&modes);
		CHECK(find_label(switcher, U"· Visual") == nullptr);
		CHECK(find_label(switcher, U"· Code") == nullptr);

		// With the Script screen shown and no script open, there is no mode to name.
		tabs->set_current_tab(1);
		MessageQueue::get_singleton()->flush();
		CHECK(find_label(switcher, U"· Visual") == nullptr);
		CHECK(find_label(switcher, U"· Code") == nullptr);

		// The script editor reports a change in the shown script through the listener.
		modes.show_mode(LogicModes::MODE_CODE);
		CHECK(find_label(switcher, U"· Code") != nullptr);
		modes.show_mode(LogicModes::MODE_VISUAL);
		CHECK(find_label(switcher, U"· Visual") != nullptr);

		// Another place never shows a script mode.
		tabs->set_current_tab(0);
		MessageQueue::get_singleton()->flush();
		CHECK(find_label(switcher, U"· Visual") == nullptr);
		CHECK(find_label(switcher, U"· Code") == nullptr);
	}

	heap_delete(switcher);
	heap_delete(tabs);
}

TEST_CASE("[Stage][Editor] A mode shows its area when the screen holds no tab of that mode") {
	GraphScriptEditor *graph = heap_new(GraphScriptEditor);
	Control *help = heap_new(Control);

	SUBCASE("a screen with no tab shows the area of either mode") {
		CHECK(DocumentEditorContainer::wants_mode_area(LogicModes::MODE_VISUAL, nullptr));
		CHECK(DocumentEditorContainer::wants_mode_area(LogicModes::MODE_CODE, nullptr));
	}

	SUBCASE("a graph tab is the screen of Visual and hides the area of Code") {
		CHECK_FALSE(DocumentEditorContainer::wants_mode_area(LogicModes::MODE_VISUAL, graph));
		CHECK(DocumentEditorContainer::wants_mode_area(LogicModes::MODE_CODE, graph));
	}

	SUBCASE("a tab that is no script keeps its place in either mode") {
		CHECK_FALSE(DocumentEditorContainer::wants_mode_area(LogicModes::MODE_VISUAL, help));
		CHECK_FALSE(DocumentEditorContainer::wants_mode_area(LogicModes::MODE_CODE, help));
	}

	heap_delete(help);
	heap_delete(graph);
}

} // namespace TestEditorSwitcher

#endif // TOOLS_ENABLED
