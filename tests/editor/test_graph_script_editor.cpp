/**************************************************************************/
/*  test_graph_script_editor.cpp                                          */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_graph_script_editor)

#ifdef TOOLS_ENABLED

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/json.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/class_registry.h"
#include "editor/script/graph_find_bar.h"
#include "editor/script/graph_name_list.h"
#include "editor/script/graph_open_scripts.h"
#include "editor/script/graph_palette.h"
#include "editor/script/graph_script_editor.h"
#include "editor/script/graph_script_sidebar.h"
#include "editor/script/graph_step_node.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/scene_string_names.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/graph_edit.h"
#include "scene/ui/item_list.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/split_container.h"
#include "scene/ui/tab_bar.h"
#include "scene/ui/tree.h"
#include "tests/click_helpers.h"
#include "tests/test_utils.h"

namespace TestGraphScriptEditor {

// The editor does not link the graph script module, so a build without it has nothing to open.
static Ref<Resource> make_script() {
	if (!ClassRegistry::can_instantiate("GraphScript")) {
		return Ref<Resource>();
	}
	return Ref<Resource>(Object::cast_to<Resource>(ClassRegistry::instantiate("GraphScript")));
}

TEST_CASE("[Editor][GraphScript] A tab takes the file again when something else changed it on disk") {
	Ref<Resource> written = make_script();
	if (written.is_null()) {
		MESSAGE("The graph script module is not built, so this check does nothing.");
		return;
	}
	const String scratch = TestUtils::get_temp_path("graph_reload");
	DirAccess::make_dir_recursive_absolute(scratch);
	const String old_resource_path = TestProjectSettingsInternalsAccessor::resource_path();
	TestProjectSettingsInternalsAccessor::resource_path() = scratch;
	const String path = "res://reload.ograph";

	REQUIRE(int(written->call("add_function", "run")) == OK);
	REQUIRE(ResourceSaver::save(written, path) == OK);
	// The tab and a tool share this copy, because the loader hands out one per path.
	const Ref<Resource> open = ResourceLoader::load(path);
	REQUIRE(open.is_valid());
	GraphScriptEditor *tab = heap_new(GraphScriptEditor);
	tab->set_edited_resource(open);

	SUBCASE("a function added on disk shows in the open copy and the tab is not left unsaved") {
		REQUIRE(int(written->call("add_function", "stop")) == OK);
		REQUIRE(ResourceSaver::save(written, path) == OK);
		REQUIRE(String(open->call("get_snapshot")) != String(written->call("get_snapshot")));

		tab->reload_from_file();

		CHECK(String(open->call("get_snapshot")) == String(written->call("get_snapshot")));
		CHECK_FALSE(tab->is_unsaved());
	}

	SUBCASE("a tab with edits not saved is left saved once it takes the file") {
		REQUIRE(int(open->call("add_function", "mine")) == OK);
		tab->reload_from_file();

		CHECK(String(open->call("get_snapshot")) == String(written->call("get_snapshot")));
		CHECK_FALSE(tab->is_unsaved());
	}

	heap_delete(tab);
	TestProjectSettingsInternalsAccessor::resource_path() = old_resource_path;
}

TEST_CASE("[Stage][Editor][GraphScript] Clicks on Add step, Undo and Redo change the open graph") {
	Ref<Resource> written = make_script();
	if (written.is_null()) {
		MESSAGE("The graph script module is not built, so this check does nothing.");
		return;
	}
	const String scratch = TestUtils::get_temp_path("graph_clicks");
	DirAccess::make_dir_recursive_absolute(scratch);
	const String old_resource_path = TestProjectSettingsInternalsAccessor::resource_path();
	TestProjectSettingsInternalsAccessor::resource_path() = scratch;
	const String path = "res://clicks.ograph";

	REQUIRE(int(written->call("add_function", "run")) == OK);
	REQUIRE(ResourceSaver::save(written, path) == OK);
	const Ref<Resource> open = ResourceLoader::load(path);
	REQUIRE(open.is_valid());
	GraphScriptEditor *tab = heap_new(GraphScriptEditor);
	tab->set_edited_resource(open);
	Stage::get_singleton()->get_root()->add_child(tab);
	tab->set_size(Size2(900, 600));
	MessageQueue::get_singleton()->flush();

	Button *add = TestClicks::find_button(tab, "Add step");
	Button *undo = TestClicks::find_button(tab, "Undo");
	Button *redo = TestClicks::find_button(tab, "Redo");
	REQUIRE(add != nullptr);
	REQUIRE(undo != nullptr);
	REQUIRE(redo != nullptr);
	CHECK(undo->is_disabled());
	CHECK(redo->is_disabled());
	const String before = open->call("get_snapshot");

	TestClicks::click(add);
	GraphPalette *palette = TestClicks::find_first<GraphPalette>(tab);
	REQUIRE(palette != nullptr);
	CHECK(palette->is_visible());

	// Enter in the search box takes the entry that is selected first.
	LineEdit *search = TestClicks::find_first<LineEdit>(palette);
	REQUIRE(search != nullptr);
	search->emit_signal(SCENE_NAME(text_submitted), String());
	MessageQueue::get_singleton()->flush();
	const String after = open->call("get_snapshot");
	CHECK(after != before);
	CHECK_FALSE(undo->is_disabled());

	TestClicks::click(undo);
	CHECK(String(open->call("get_snapshot")) == before);
	CHECK_FALSE(redo->is_disabled());

	TestClicks::click(redo);
	CHECK(String(open->call("get_snapshot")) == after);

	// The zoom and grid tools sit in the pills, so the canvas's own menu stays hidden.
	GraphEdit *graph = TestClicks::find_first<GraphEdit>(tab);
	REQUIRE(graph != nullptr);
	CHECK_FALSE(graph->is_showing_menu());
	TestClicks::click(TestClicks::find_button(tab, "Zoom In"));
	CHECK(graph->get_zoom() > 1.0f);
	TestClicks::click(TestClicks::find_button(tab, "Reset Zoom"));
	CHECK(graph->get_zoom() == doctest::Approx(1.0f));
	TestClicks::click(TestClicks::find_button(tab, "Show Grid"));
	CHECK_FALSE(graph->is_showing_grid());

	heap_delete(tab);
	TestProjectSettingsInternalsAccessor::resource_path() = old_resource_path;
}

static GraphStepNode *find_node(const Entity *in_from, int in_id_arg) {
	return TestClicks::find_where<GraphStepNode>(in_from, [in_id_arg](const GraphStepNode *in_node_arg) { return in_node_arg->get_step_id() == in_id_arg; });
}

// The canvas and the sidebar each have a list, and only the one in use is open.
static GraphNameList *find_open_list(const Entity *in_from) {
	return TestClicks::find_where<GraphNameList>(in_from, [](const GraphNameList *in_list_arg) { return in_list_arg->is_visible(); });
}

static String find_parameter(const Ref<Resource> &in_script, int in_id_arg, const String &in_parameter) {
	const Dictionary document = JSON::parse_string(String(in_script->call("get_document")));
	const Dictionary function = Array(document["functions"])[0];
	for (const Variant &entry : Array(function["steps"])) {
		const Dictionary step = entry;
		if (int(step["id"]) == in_id_arg) {
			return Dictionary(step["parameters"]).get(in_parameter, String());
		}
	}
	return String();
}

static Rect2 get_step_rect(const GraphStepNode *in_node_arg) {
	return Rect2(in_node_arg->get_position_offset(), in_node_arg->get_size().max(in_node_arg->get_combined_minimum_size()));
}

static void check_apart(const Entity *in_tab, const Vector<int> &in_ids) {
	for (int i = 0; i < in_ids.size(); i++) {
		const Rect2 rect = get_step_rect(find_node(in_tab, in_ids[i]));
		REQUIRE(rect.get_area() > 0);
		for (int j = i + 1; j < in_ids.size(); j++) {
			CHECK_FALSE(rect.intersects(get_step_rect(find_node(in_tab, in_ids[j]))));
		}
	}
}

TEST_CASE("[Stage][Editor][GraphScript] A step added to a new script goes in a `_start` function") {
	const Ref<Resource> script = make_script();
	if (script.is_null()) {
		MESSAGE("The graph script module is not built, so this check does nothing.");
		return;
	}
	GraphScriptEditor *tab = heap_new(GraphScriptEditor);
	tab->set_edited_resource(script);
	Stage::get_singleton()->get_root()->add_child(tab);
	tab->set_size(Size2(900, 600));
	MessageQueue::get_singleton()->flush();
	const String before = script->call("get_snapshot");

	Button *add = TestClicks::find_button(tab, "Add step");
	REQUIRE(add != nullptr);
	TestClicks::click(add);
	GraphPalette *palette = TestClicks::find_first<GraphPalette>(tab);
	REQUIRE(palette != nullptr);
	LineEdit *search = TestClicks::find_first<LineEdit>(palette);
	REQUIRE(search != nullptr);
	search->emit_signal(SCENE_NAME(text_submitted), String());
	MessageQueue::get_singleton()->flush();

	const Dictionary document = JSON::parse_string(String(script->call("get_document")));
	const Array functions = document["functions"];
	REQUIRE(functions.size() == 1);
	const Dictionary first = functions[0];
	CHECK(String(first["name"]) == "_start");
	// A name the engine does not call would leave the step dead.
	List<MethodInfo> virtuals;
	ClassRegistry::get_virtual_methods("Entity", &virtuals);
	bool is_called_by_engine = false;
	for (const MethodInfo &method : virtuals) {
		is_called_by_engine = is_called_by_engine || method.name == String(first["name"]);
	}
	CHECK(is_called_by_engine);
	CHECK(Array(first["steps"]).size() == 1);

	// The function and its step are one edit.
	Button *undo = TestClicks::find_button(tab, "Undo");
	REQUIRE(undo != nullptr);
	TestClicks::click(undo);
	MessageQueue::get_singleton()->flush();
	CHECK(String(script->call("get_snapshot")) == before);

	heap_delete(tab);
}

TEST_CASE("[Stage][Editor][GraphScript] Steps open in from the edge, never sit on one another, and a step dropped on another moves beside it") {
	Ref<Resource> script = make_script();
	if (script.is_null()) {
		MESSAGE("The graph script module is not built, so this check does nothing.");
		return;
	}
	REQUIRE(int(script->call("add_function", "run")) == OK);
	REQUIRE(int(script->call("add_step", "run", 1, "entry")) == OK);
	REQUIRE(int(script->call("add_step", "run", 2, "input_action")) == OK);
	REQUIRE(int(script->call("add_step", "run", 3, "entities_in_group")) == OK);
	const String opened = script->call("get_snapshot");
	GraphScriptEditor *tab = heap_new(GraphScriptEditor);
	tab->set_edited_resource(script);
	Stage::get_singleton()->get_root()->add_child(tab);
	tab->set_size(Size2(900, 600));
	MessageQueue::get_singleton()->flush();
	CHECK(find_node(tab, 1)->get_position_offset() == Point2());
	// The corner of all the steps shows a margin in from the canvas's corner.
	const Vector2 corner = find_node(tab, 1)->get_position().min(find_node(tab, 2)->get_position()).min(find_node(tab, 3)->get_position());
	CHECK(corner.is_equal_approx(Vector2(40, 40) * EDSCALE));
	check_apart(tab, { 1, 2, 3 });
	CHECK(String(script->call("get_snapshot")) == opened);

	GraphStepNode *dropped = find_node(tab, 3);
	dropped->set_selected(true);
	dropped->set_position_offset(Point2(10, 10));
	TestClicks::find_first<GraphEdit>(tab)->emit_signal(CACHED_NAME("end_node_move"));
	MessageQueue::get_singleton()->flush();
	CHECK(find_node(tab, 1)->get_position_offset() == Point2());
	check_apart(tab, { 1, 2, 3 });
	const Dictionary document = JSON::parse_string(String(script->call("get_document")));
	const Dictionary step = Array(Dictionary(Array(document["functions"])[0])["steps"])[2];
	CHECK(Point2(step["x"], step["y"]) == find_node(tab, 3)->get_position_offset());

	heap_delete(tab);
}

TEST_CASE("[Stage][Editor][GraphScript] A name picked from a step's list sets the parameter as one undo") {
	Ref<Resource> script = make_script();
	if (script.is_null()) {
		MESSAGE("The graph script module is not built, so this check does nothing.");
		return;
	}
	ProjectSettings::get_singleton()->set_setting("input/graph_pick_jump", Dictionary());
	REQUIRE(int(script->call("add_function", "run")) == OK);
	REQUIRE(int(script->call("add_step", "run", 2, "input_action")) == OK);
	REQUIRE(int(script->call("set_step_parameter", "run", 2, "action", "\"\"")) == OK);
	GraphScriptEditor *tab = heap_new(GraphScriptEditor);
	tab->set_edited_resource(script);
	Stage::get_singleton()->get_root()->add_child(tab);
	tab->set_size(Size2(900, 600));
	MessageQueue::get_singleton()->flush();
	const String before = script->call("get_snapshot");

	GraphStepNode *node = find_node(tab, 2);
	REQUIRE(node != nullptr);
	Button *pick = TestClicks::find_where<Button>(node, [](const Button *in_button) { return in_button->get_tooltip_text() == "Pick a name"; });
	REQUIRE(pick != nullptr);
	pick->emit_signal(SCENE_NAME(pressed));
	GraphNameList *list = find_open_list(tab);
	REQUIRE(list != nullptr);
	CHECK(TestClicks::find_first<ItemList>(list)->get_item_count() > 0);

	LineEdit *search = TestClicks::find_first<LineEdit>(list);
	REQUIRE(search != nullptr);
	search->set_text("graph_pick");
	search->emit_signal(SCENE_NAME(text_changed), search->get_text());
	search->emit_signal(SCENE_NAME(text_submitted), search->get_text());
	MessageQueue::get_singleton()->flush();
	CHECK(find_parameter(script, 2, "action") == "\"graph_pick_jump\"");
	CHECK_FALSE(list->is_visible());

	TestClicks::click(TestClicks::find_button(tab, "Undo"));
	CHECK(String(script->call("get_snapshot")) == before);

	heap_delete(tab);
	ProjectSettings::get_singleton()->set_setting("input/graph_pick_jump", Variant());
}

// The keys differ by platform, so the event is the one the shortcut has.
static void press(const String &in_shortcut) {
	const Ref<InputEventKey> key = ED_GET_SHORTCUT(in_shortcut)->get_events()[0];
	REQUIRE(key.is_valid());
	SEND_GUI_KEY_EVENT(key->get_keycode_with_modifiers());
}

static LineEdit *find_box(const GraphFindBar *in_bar, const String &in_placeholder) {
	return TestClicks::find_where<LineEdit>(in_bar, [&in_placeholder](const LineEdit *in_edit) { return in_edit->get_placeholder() == in_placeholder; });
}

// A function with a print at 10, a branch at 11 and a print far to the right at 12.
static Ref<Resource> make_found_script() {
	Ref<Resource> script = make_script();
	if (script.is_null()) {
		return script;
	}
	REQUIRE(int(script->call("add_function", "run")) == OK);
	const char *const kinds[] = { "print", "branch", "print" };
	const float xs[] = { 0, 300, 3000 };
	for (int i = 0; i < 3; i++) {
		REQUIRE(int(script->call("add_step", "run", 10 + i, kinds[i])) == OK);
		REQUIRE(int(script->call("move_step", "run", 10 + i, xs[i], 40.0f)) == OK);
	}
	return script;
}

TEST_CASE("[Stage][Editor][GraphScript] The find bar finds a step by name, goes to one by number and says when there is none") {
	Ref<Resource> script = make_found_script();
	if (script.is_null()) {
		MESSAGE("The graph script module is not built, so this check does nothing.");
		return;
	}
	GraphScriptEditor *tab = heap_new(GraphScriptEditor);
	tab->set_edited_resource(script);
	Stage::get_singleton()->get_root()->add_child(tab);
	tab->set_size(Size2(1500, 700));
	MessageQueue::get_singleton()->flush();

	GraphFindBar *bar = TestClicks::find_first<GraphFindBar>(tab);
	REQUIRE(bar != nullptr);
	LineEdit *find_text = find_box(bar, "Find a step");
	LineEdit *goto_text = find_box(bar, "Step number");
	REQUIRE(find_text != nullptr);
	REQUIRE(goto_text != nullptr);
	CHECK_FALSE(bar->is_visible());

	TestClicks::click(TestClicks::find_button(tab, "Find"));
	MessageQueue::get_singleton()->flush();
	CHECK(bar->is_visible());
	CHECK(find_text->has_focus());

	SUBCASE("Next and Previous walk the matches in reading order and wrap round") {
		find_text->set_text("print");
		Button *next = TestClicks::find_button(bar, "Next");
		Button *previous = TestClicks::find_button(bar, "Previous");
		REQUIRE(next != nullptr);
		REQUIRE(previous != nullptr);

		TestClicks::click(next);
		CHECK(bar->get_status() == "Step 10. Match 1 of 2.");
		CHECK(find_node(tab, 10)->is_selected());

		TestClicks::click(next);
		CHECK(bar->get_status() == "Step 12. Match 2 of 2.");
		CHECK(find_node(tab, 12)->is_selected());
		CHECK_FALSE(find_node(tab, 10)->is_selected());

		TestClicks::click(next);
		CHECK(find_node(tab, 10)->is_selected());

		TestClicks::click(previous);
		CHECK(find_node(tab, 12)->is_selected());
	}

	SUBCASE("a step far off the canvas is scrolled into view") {
		GraphEdit *graph = TestClicks::find_first<GraphEdit>(tab);
		REQUIRE(graph != nullptr);
		find_text->set_text("12");
		TestClicks::click(TestClicks::find_button(bar, "Next"));
		MessageQueue::get_singleton()->flush();

		CHECK(graph->get_global_rect().has_point(find_node(tab, 12)->get_global_rect().get_center()));
	}

	SUBCASE("text that no step shows says so and keeps the selection") {
		find_text->set_text("print");
		TestClicks::click(TestClicks::find_button(bar, "Next"));
		find_text->set_text("zebra");
		TestClicks::click(TestClicks::find_button(bar, "Next"));

		CHECK(bar->get_status() == "No step shows \"zebra\".");
		CHECK(find_node(tab, 10)->is_selected());
	}

	SUBCASE("a step number goes to that step, and a number that is not a step is refused") {
		Button *go = TestClicks::find_button(bar, "Go to");
		REQUIRE(go != nullptr);

		goto_text->set_text("11");
		TestClicks::click(go);
		CHECK(bar->get_status() == "Step 11.");
		CHECK(find_node(tab, 11)->is_selected());

		goto_text->set_text("99");
		TestClicks::click(go);
		CHECK(bar->get_status() == "This function has no step 99.");
		CHECK(find_node(tab, 11)->is_selected());

		goto_text->set_text("print");
		TestClicks::click(go);
		CHECK(bar->get_status() == "\"print\" is not a step number.");
	}

	heap_delete(tab);
}

TEST_CASE("[Stage][Editor][GraphScript] Bookmarks mark steps, keep their mark through an edit and lose it with the step") {
	Ref<Resource> script = make_found_script();
	if (script.is_null()) {
		MESSAGE("The graph script module is not built, so this check does nothing.");
		return;
	}
	GraphScriptEditor *tab = heap_new(GraphScriptEditor);
	tab->set_edited_resource(script);
	Stage::get_singleton()->get_root()->add_child(tab);
	tab->set_size(Size2(1500, 700));
	MessageQueue::get_singleton()->flush();
	GraphFindBar *bar = TestClicks::find_first<GraphFindBar>(tab);
	REQUIRE(bar != nullptr);
	LineEdit *goto_text = find_box(bar, "Step number");
	REQUIRE(goto_text != nullptr);
	TestClicks::click(TestClicks::find_button(tab, "Find"));
	MessageQueue::get_singleton()->flush();

	Button *mark = TestClicks::find_button(bar, "Bookmark");
	Button *next = TestClicks::find_button(bar, "Next bookmark");
	Button *previous = TestClicks::find_button(bar, "Previous bookmark");
	Button *go = TestClicks::find_button(bar, "Go to");
	REQUIRE(mark != nullptr);
	REQUIRE(next != nullptr);
	REQUIRE(previous != nullptr);
	REQUIRE(go != nullptr);

	TestClicks::click(mark);
	CHECK(bar->get_status() == "Select a step to bookmark first.");
	TestClicks::click(next);
	CHECK(bar->get_status() == "No bookmarks in this function.");

	for (const char *number : { "10", "12" }) {
		goto_text->set_text(number);
		TestClicks::click(go);
		TestClicks::click(mark);
	}
	CHECK(bar->get_status() == "Bookmarks in this function: 2.");
	CHECK(find_node(tab, 10)->is_bookmarked());
	CHECK(find_node(tab, 12)->is_bookmarked());
	CHECK_FALSE(find_node(tab, 11)->is_bookmarked());

	SUBCASE("Next and Previous go from bookmark to bookmark and wrap round") {
		TestClicks::click(next);
		CHECK(bar->get_status() == "Bookmark 1 of 2.");
		CHECK(find_node(tab, 10)->is_selected());

		TestClicks::click(previous);
		CHECK(bar->get_status() == "Bookmark 2 of 2.");
		CHECK(find_node(tab, 12)->is_selected());
	}

	SUBCASE("a second press on a marked step takes the mark off") {
		TestClicks::click(mark);
		CHECK_FALSE(find_node(tab, 12)->is_bookmarked());
		CHECK(find_node(tab, 10)->is_bookmarked());
	}

	SUBCASE("the mark stays when the step is moved and goes when the step is removed") {
		REQUIRE(int(script->call("move_step", "run", 10, 20.0f, 20.0f)) == OK);
		MessageQueue::get_singleton()->flush();
		CHECK(find_node(tab, 10)->is_bookmarked());

		REQUIRE(int(script->call("remove_step", "run", 10)) == OK);
		MessageQueue::get_singleton()->flush();
		TestClicks::click(next);
		CHECK(bar->get_status() == "Bookmark 1 of 1.");
		CHECK(find_node(tab, 12)->is_selected());
	}

	heap_delete(tab);
}

TEST_CASE("[Stage][Editor][GraphScript] The step a game is paused at is marked, in its own function only, until it runs again") {
	Ref<Resource> script = make_found_script();
	if (script.is_null()) {
		MESSAGE("The graph script module is not built, so this check does nothing.");
		return;
	}
	REQUIRE(int(script->call("add_function", "other")) == OK);
	REQUIRE(int(script->call("add_step", "other", 10, "branch")) == OK);
	GraphScriptEditor *tab = heap_new(GraphScriptEditor);
	tab->set_edited_resource(script);
	Stage::get_singleton()->get_root()->add_child(tab);
	tab->set_size(Size2(1500, 700));
	MessageQueue::get_singleton()->flush();

	tab->set_paused_step("run", 10);
	MessageQueue::get_singleton()->flush();
	CHECK(find_node(tab, 10)->is_paused());
	CHECK_FALSE(find_node(tab, 11)->is_paused());

	SUBCASE("the same number in another function is not marked, and the mark is back on return") {
		tab->show_step("other", 10);
		MessageQueue::get_singleton()->flush();
		CHECK_FALSE(find_node(tab, 10)->is_paused());

		tab->show_step("run", 10);
		MessageQueue::get_singleton()->flush();
		CHECK(find_node(tab, 10)->is_paused());
	}

	SUBCASE("it stays in the middle while the canvas grows") {
		tab->set_size(Size2(2200, 900));
		MessageQueue::get_singleton()->flush();
		const GraphEdit *graph = TestClicks::find_first<GraphEdit>(tab);
		CHECK(find_node(tab, 10)->get_rect().get_center().distance_to(graph->get_size() / 2) < 2);
	}

	SUBCASE("the mark goes when the game runs again") {
		tab->clear_paused_step();
		CHECK_FALSE(find_node(tab, 10)->is_paused());
	}

	heap_delete(tab);
}

TEST_CASE("[Stage][Editor][GraphScript] The keys of the find bar work while the canvas has focus") {
	GraphScriptEditor::register_shortcuts();
	Ref<Resource> script = make_found_script();
	if (script.is_null()) {
		MESSAGE("The graph script module is not built, so this check does nothing.");
		return;
	}
	GraphScriptEditor *tab = heap_new(GraphScriptEditor);
	tab->set_edited_resource(script);
	Stage::get_singleton()->get_root()->add_child(tab);
	tab->set_size(Size2(1500, 700));
	MessageQueue::get_singleton()->flush();
	GraphFindBar *bar = TestClicks::find_first<GraphFindBar>(tab);
	REQUIRE(bar != nullptr);
	LineEdit *find_text = find_box(bar, "Find a step");
	LineEdit *goto_text = find_box(bar, "Step number");
	REQUIRE(find_text != nullptr);
	REQUIRE(goto_text != nullptr);

	SUBCASE("a key with the focus outside the editor does nothing") {
		press("graph_script_editor/find");
		CHECK_FALSE(bar->is_visible());
	}

	tab->ensure_focus();

	SUBCASE("find opens the bar at the find box, and Escape closes it") {
		press("graph_script_editor/find");
		CHECK(bar->is_visible());
		CHECK(find_text->has_focus());

		SEND_GUI_KEY_EVENT(Key::ESCAPE);
		CHECK_FALSE(bar->is_visible());
	}

	SUBCASE("go to opens the bar at the step number box") {
		press("graph_script_editor/goto_step");
		CHECK(bar->is_visible());
		CHECK(goto_text->has_focus());
	}

	SUBCASE("find next opens the bar when nothing is typed, then walks the matches, and the shift key goes back") {
		press("graph_script_editor/find_next");
		CHECK(bar->is_visible());
		CHECK(find_text->has_focus());

		find_text->set_text("print");
		tab->ensure_focus();
		press("graph_script_editor/find_next");
		CHECK(bar->get_status() == "Step 10. Match 1 of 2.");

		press("graph_script_editor/find_previous");
		CHECK(bar->get_status() == "Step 12. Match 2 of 2.");
	}

	SUBCASE("the bookmark key marks the selected step") {
		find_node(tab, 11)->set_selected(true);
		press("graph_script_editor/toggle_bookmark");
		CHECK(find_node(tab, 11)->is_bookmarked());
	}

	heap_delete(tab);
}

static Label *find_label_with(const Entity *in_from, const String &in_text) {
	return TestClicks::find_where<Label>(in_from, [&in_text](const Label *in_label) { return in_label->get_text().contains(in_text); });
}

TEST_CASE("[Stage][Editor][GraphScript] A step shows its warning, and a settings change clears a name that is fixed but keeps a refusal") {
	Ref<Resource> script = make_script();
	if (script.is_null()) {
		MESSAGE("The graph script module is not built, so this check does nothing.");
		return;
	}
	// Only a function that compiles is checked for warnings, so it has a start step.
	REQUIRE(int(script->call("add_function", "run")) == OK);
	REQUIRE(int(script->call("add_step", "run", 1, "entry")) == OK);
	REQUIRE(int(script->call("add_step", "run", 2, "entities_in_group")) == OK);
	REQUIRE(int(script->call("set_step_parameter", "run", 2, "group", "\"graph_warn_enemies\"")) == OK);
	GraphScriptEditor *tab = heap_new(GraphScriptEditor);
	tab->set_edited_resource(script);
	Stage::get_singleton()->get_root()->add_child(tab);
	tab->set_size(Size2(900, 600));
	MessageQueue::get_singleton()->flush();
	CHECK(find_label_with(find_node(tab, 2), "is not a global group") != nullptr);

	ProjectSettings::get_singleton()->set_setting("global_group/graph_warn_enemies", "");
	MessageQueue::get_singleton()->flush();
	CHECK(find_label_with(find_node(tab, 2), "is not a global group") == nullptr);

	REQUIRE(int(script->call("add_step", "run", 3, "input_action")) == OK);
	REQUIRE(int(script->call("set_step_parameter", "run", 3, "action", "\"graph_warn_jump\"")) == OK);
	MessageQueue::get_singleton()->flush();
	CHECK(find_label_with(find_node(tab, 3), "does not declare") != nullptr);

	// Text that does not parse is refused, and the status says so.
	LineEdit *action = TestClicks::find_where<LineEdit>(find_node(tab, 3), [](const LineEdit *in_edit) { return String(in_edit->get_meta("parameter", String())) == "action"; });
	REQUIRE(action != nullptr);
	action->set_text("\"graph_warn_");
	action->emit_signal(SCENE_NAME(text_submitted), action->get_text());
	CHECK(find_label_with(tab, "Refused:") != nullptr);

	ProjectSettings::get_singleton()->set_setting("input/graph_warn_jump", Dictionary());
	MessageQueue::get_singleton()->flush();
	CHECK(find_label_with(find_node(tab, 3), "does not declare") == nullptr);
	CHECK(find_label_with(tab, "Refused:") != nullptr);

	heap_delete(tab);
	ProjectSettings::get_singleton()->set_setting("global_group/graph_warn_enemies", Variant());
	ProjectSettings::get_singleton()->set_setting("input/graph_warn_jump", Variant());
}

static TreeItem *find_variable_item(const Tree *in_tree_arg, const String &in_name_arg) {
	for (TreeItem *group = in_tree_arg->get_root()->get_first_child(); group; group = group->get_next()) {
		for (TreeItem *item = group->get_first_child(); item; item = item->get_next()) {
			if (item->get_text(0) == in_name_arg) {
				return item;
			}
		}
	}
	return nullptr;
}

static int find_column_with_tooltip(const TreeItem *in_item, const String &in_tooltip) {
	for (int column = 0; column < in_item->get_tree()->get_columns(); column++) {
		if (in_item->get_tooltip_text(column) == in_tooltip) {
			return column;
		}
	}
	return -1;
}

// The class cell sits on a row that folds out below its variable.
static TreeItem *find_class_row(const TreeItem *in_variable, int &out_column) {
	for (TreeItem *row = in_variable->get_first_child(); row; row = row->get_next()) {
		out_column = find_column_with_tooltip(row, "Pick a class");
		if (out_column >= 0) {
			return row;
		}
	}
	return nullptr;
}

// The sidebar shows the group of the rail icon clicked last.
static void open_panel(const GraphScriptEditor *in_tab, const String &in_name_arg) {
	Button *icon = TestClicks::find_button(in_tab, in_name_arg);
	REQUIRE(icon != nullptr);
	TestClicks::click(icon);
	MessageQueue::get_singleton()->flush();
}

TEST_CASE("[Stage][Editor][GraphScript] An Object variable picks an entity class in the sidebar, and the class can be cleared") {
	Ref<Resource> script = make_script();
	if (script.is_null()) {
		MESSAGE("The graph script module is not built, so this check does nothing.");
		return;
	}
	REQUIRE(int(script->call("add_variable", "target", int(Variant::OBJECT))) == OK);
	REQUIRE(int(script->call("add_variable", "count", int(Variant::INT))) == OK);
	GraphScriptEditor *tab = heap_new(GraphScriptEditor);
	tab->set_edited_resource(script);
	Stage::get_singleton()->get_root()->add_child(tab);
	tab->set_size(Size2(900, 600));
	MessageQueue::get_singleton()->flush();
	open_panel(tab, "Variables");
	Tree *tree = TestClicks::find_first<Tree>(TestClicks::find_first<GraphScriptSidebar>(tab));
	REQUIRE(tree != nullptr);
	TreeItem *count = find_variable_item(tree, "count");
	REQUIRE(count != nullptr);
	int column = -1;
	CHECK(find_class_row(count, column) == nullptr);

	TreeItem *target = find_variable_item(tree, "target");
	REQUIRE(target != nullptr);
	target->set_collapsed(false);
	TreeItem *class_row = find_class_row(target, column);
	REQUIRE(class_row != nullptr);
	class_row->select(column);
	tree->edit_selected(true);
	GraphNameList *list = find_open_list(tab);
	REQUIRE(list != nullptr);
	ItemList *names = TestClicks::find_first<ItemList>(list);
	int picked = -1;
	for (int i = 0; i < names->get_item_count(); i++) {
		picked = names->get_item_text(i) == "Entity3D" ? i : picked;
	}
	REQUIRE(picked >= 0);
	names->select(picked);
	names->emit_signal(CACHED_NAME("item_activated"), picked);
	MessageQueue::get_singleton()->flush();
	Dictionary variable = Array(script->call("get_variables"))[0];
	CHECK(int(variable.get("hint", 0)) == PROPERTY_HINT_ENTITY_TYPE);
	CHECK(variable.get("hint_string", String()) == "Entity3D");

	target = find_variable_item(tree, "target");
	REQUIRE(target != nullptr);
	class_row = find_class_row(target, column);
	REQUIRE(class_row != nullptr);
	CHECK(class_row->get_text(column) == "Entity3D");
	REQUIRE(class_row->get_button_count(column) == 1);
	tree->emit_signal(CACHED_NAME("button_clicked"), class_row, column, class_row->get_button_id(column, 0), int(MouseButton::LEFT));
	MessageQueue::get_singleton()->flush();
	variable = Array(script->call("get_variables"))[0];
	CHECK_FALSE(variable.has("hint"));

	heap_delete(tab);
}

TEST_CASE("[Stage][Editor][GraphScript] A variable's type is searched for and picked in a window") {
	Ref<Resource> script = make_script();
	if (script.is_null()) {
		MESSAGE("The graph script module is not built, so this check does nothing.");
		return;
	}
	REQUIRE(int(script->call("add_variable", "speed", int(Variant::INT))) == OK);
	GraphScriptEditor *tab = heap_new(GraphScriptEditor);
	tab->set_edited_resource(script);
	Stage::get_singleton()->get_root()->add_child(tab);
	tab->set_size(Size2(900, 600));
	MessageQueue::get_singleton()->flush();
	open_panel(tab, "Variables");
	Tree *tree = TestClicks::find_first<Tree>(TestClicks::find_first<GraphScriptSidebar>(tab));
	REQUIRE(tree != nullptr);
	TreeItem *speed = find_variable_item(tree, "speed");
	REQUIRE(speed != nullptr);
	const int column = find_column_with_tooltip(speed, "Type: int. Click to change it.");
	REQUIRE(column >= 0);

	speed->select(column);
	tree->edit_selected(true);
	GraphNameList *list = find_open_list(tab);
	REQUIRE(list != nullptr);
	CHECK(list->get_title() == "Pick a type");
	LineEdit *search = TestClicks::find_first<LineEdit>(list);
	ItemList *names = TestClicks::find_first<ItemList>(list);
	// The list opens on the type in use.
	REQUIRE(names->get_selected_items().size() == 1);
	CHECK(names->get_item_text(names->get_selected_items()[0]) == "int");
	search->set_text("float");
	search->emit_signal(SCENE_NAME(text_changed), search->get_text());
	REQUIRE(names->get_item_count() > 0);
	CHECK(names->get_item_text(0) == "float");
	list->get_ok_button()->emit_signal(SCENE_NAME(pressed));
	MessageQueue::get_singleton()->flush();
	CHECK_FALSE(list->is_visible());
	const Dictionary variable = Array(script->call("get_variables"))[0];
	CHECK(int(variable["type"]) == Variant::FLOAT);
	speed = find_variable_item(tree, "speed");
	REQUIRE(speed != nullptr);
	CHECK(speed->get_tooltip_text(column) == "Type: float. Click to change it.");

	heap_delete(tab);
}

// Checks that every button in the tree draws inside it, and counts them.
static int count_buttons_inside(const Tree *in_tree_arg) {
	const Rect2 inside = Rect2(Point2(), in_tree_arg->get_size());
	int buttons = 0;
	for (TreeItem *item = in_tree_arg->get_root()->get_next_visible(); item; item = item->get_next_visible()) {
		for (int column = 0; column < in_tree_arg->get_columns(); column++) {
			for (int button = 0; button < item->get_button_count(column); button++) {
				CHECK(inside.encloses(in_tree_arg->get_item_rect(item, column, button)));
				buttons++;
			}
		}
	}
	return buttons;
}

TEST_CASE("[Stage][Editor][GraphScript] The sidebar drags narrower than 300 and the next tab opens at the dragged width") {
	GraphScriptEditor *tab = heap_new(GraphScriptEditor);
	// One member of each kind, so the check below covers every row's buttons.
	Ref<Resource> script = make_script();
	if (script.is_valid()) {
		REQUIRE(int(script->call("add_function", "a_long_function_name")) == OK);
		REQUIRE(int(script->call("add_variable", "a_long_variable_name", int(Variant::FLOAT))) == OK);
		REQUIRE(int(script->call("add_signal", "a_long_signal_name")) == OK);
		tab->set_edited_resource(script);
	}
	Stage::get_singleton()->get_root()->add_child(tab);
	tab->set_size(Size2(900, 600));
	MessageQueue::get_singleton()->flush();
	open_panel(tab, "Functions");

	const GraphScriptSidebar *sidebar = TestClicks::find_first<GraphScriptSidebar>(tab);
	const HSplitContainer *split = TestClicks::find_first<HSplitContainer>(tab);
	REQUIRE(sidebar != nullptr);
	REQUIRE(split != nullptr);
	// The dragger is an internal child, placed after the panel and the canvas.
	const SplitContainerDragger *dragger = Object::cast_to<SplitContainerDragger>(split->get_child(2, true));
	REQUIRE(dragger != nullptr);
	CHECK(sidebar->get_size().x == doctest::Approx(240 * EDSCALE));

	const Point2 grab = dragger->get_global_rect().get_center();
	SEND_GUI_MOUSE_BUTTON_EVENT(grab, MouseButton::LEFT, MouseButtonMask::LEFT, Key::NONE);
	SEND_GUI_MOUSE_MOTION_EVENT(Point2(5, grab.y), MouseButtonMask::LEFT, Key::NONE);
	SEND_GUI_MOUSE_BUTTON_RELEASED_EVENT(Point2(5, grab.y), MouseButton::LEFT, MouseButtonMask::NONE, Key::NONE);
	MessageQueue::get_singleton()->flush();
	CHECK(sidebar->get_size().x == doctest::Approx(160 * EDSCALE));
	// At the narrowest width every button of every group still shows inside the tree.
	const Tree *tree = TestClicks::find_first<Tree>(sidebar);
	int buttons = 0;
	for (const char *group : { "Functions", "Variables", "Signals" }) {
		open_panel(tab, group);
		buttons += count_buttons_inside(tree);
	}
	CHECK(buttons >= 3);

	GraphScriptEditor *next = heap_new(GraphScriptEditor);
	Stage::get_singleton()->get_root()->add_child(next);
	next->set_size(Size2(900, 600));
	MessageQueue::get_singleton()->flush();
	open_panel(next, "Functions");
	CHECK(TestClicks::find_first<GraphScriptSidebar>(next)->get_size().x == doctest::Approx(160 * EDSCALE));

	heap_delete(next);
	heap_delete(tab);
}

TEST_CASE("[Stage][Editor][GraphScript] The sidebar filters its rows, the eye shows a variable in the Inspector, and an open variable stays open") {
	Ref<Resource> script = make_script();
	if (script.is_null()) {
		MESSAGE("The graph script module is not built, so this check does nothing.");
		return;
	}
	REQUIRE(int(script->call("add_variable", "speed", int(Variant::FLOAT))) == OK);
	REQUIRE(int(script->call("add_variable", "health", int(Variant::INT))) == OK);
	GraphScriptEditor *tab = heap_new(GraphScriptEditor);
	tab->set_edited_resource(script);
	Stage::get_singleton()->get_root()->add_child(tab);
	tab->set_size(Size2(900, 600));
	MessageQueue::get_singleton()->flush();
	open_panel(tab, "Variables");
	const GraphScriptSidebar *sidebar = TestClicks::find_first<GraphScriptSidebar>(tab);
	Tree *tree = TestClicks::find_first<Tree>(sidebar);
	REQUIRE(tree != nullptr);

	TreeItem *speed = find_variable_item(tree, "speed");
	REQUIRE(speed != nullptr);
	CHECK(speed->is_collapsed());
	speed->set_collapsed(false);
	// The eye is the first of the buttons at the right edge.
	const int buttons = tree->get_columns() - 1;
	CHECK(speed->get_button_tooltip_text(buttons, 0) == "Hidden from the Inspector");
	tree->emit_signal(CACHED_NAME("button_clicked"), speed, buttons, speed->get_button_id(buttons, 0), int(MouseButton::LEFT));
	MessageQueue::get_singleton()->flush();
	CHECK(bool(Dictionary(Array(script->call("get_variables"))[0])["exported"]));
	speed = find_variable_item(tree, "speed");
	REQUIRE(speed != nullptr);
	CHECK(speed->get_button_tooltip_text(buttons, 0) == "Shown in the Inspector");
	CHECK_FALSE(speed->is_collapsed());

	LineEdit *filter = TestClicks::find_first<LineEdit>(sidebar);
	REQUIRE(filter != nullptr);
	filter->set_text("HEA");
	filter->emit_signal(SCENE_NAME(text_changed), filter->get_text());
	CHECK(find_variable_item(tree, "speed") == nullptr);
	CHECK(find_variable_item(tree, "health") != nullptr);

	heap_delete(tab);
}

TEST_CASE("[Stage][Editor][GraphScript] The rail opens one panel at a time and a second click closes it") {
	Ref<Resource> script = make_script();
	if (script.is_null()) {
		MESSAGE("The graph script module is not built, so this check does nothing.");
		return;
	}
	REQUIRE(int(script->call("add_variable", "speed", int(Variant::INT))) == OK);
	GraphScriptEditor *tab = heap_new(GraphScriptEditor);
	tab->set_edited_resource(script);
	Stage::get_singleton()->get_root()->add_child(tab);
	tab->set_size(Size2(900, 600));
	MessageQueue::get_singleton()->flush();
	const GraphOpenScripts *scripts = TestClicks::find_first<GraphOpenScripts>(tab);
	const GraphScriptSidebar *sidebar = TestClicks::find_first<GraphScriptSidebar>(tab);
	const Tree *tree = TestClicks::find_first<Tree>(sidebar);
	REQUIRE(scripts != nullptr);
	REQUIRE(tree != nullptr);
	// A graph opens over the whole window with the list of open scripts showing.
	CHECK(tab->takes_whole_window());
	CHECK(scripts->is_visible_in_stage());
	CHECK_FALSE(sidebar->is_visible_in_stage());
	CHECK(TestClicks::find_button(tab, "Open Scripts")->is_pressed());

	open_panel(tab, "Variables");
	CHECK(sidebar->is_visible_in_stage());
	CHECK_FALSE(scripts->is_visible_in_stage());
	CHECK(find_variable_item(tree, "speed") != nullptr);
	CHECK(TestClicks::find_button(tab, "Variables")->is_pressed());
	CHECK_FALSE(TestClicks::find_button(tab, "Open Scripts")->is_pressed());

	open_panel(tab, "Functions");
	CHECK(find_variable_item(tree, "speed") == nullptr);
	open_panel(tab, "Functions");
	CHECK_FALSE(sidebar->is_visible_in_stage());
	CHECK_FALSE(TestClicks::find_button(tab, "Functions")->is_pressed());

	tab->show_open_scripts();
	CHECK(scripts->is_visible_in_stage());
	tab->set_whole_window(false);
	CHECK_FALSE(tab->takes_whole_window());

	heap_delete(tab);
}

TEST_CASE("[Stage][Editor][GraphScript] A function tab opens its function and the add button opens a new one") {
	Ref<Resource> script = make_script();
	if (script.is_null()) {
		MESSAGE("The graph script module is not built, so this check does nothing.");
		return;
	}
	REQUIRE(int(script->call("add_function", "run")) == OK);
	REQUIRE(int(script->call("add_function", "stop")) == OK);
	REQUIRE(int(script->call("add_step", "stop", 1, "entry")) == OK);
	GraphScriptEditor *tab = heap_new(GraphScriptEditor);
	tab->set_edited_resource(script);
	Stage::get_singleton()->get_root()->add_child(tab);
	tab->set_size(Size2(900, 600));
	MessageQueue::get_singleton()->flush();
	TabBar *tabs = TestClicks::find_first<TabBar>(tab);
	REQUIRE(tabs != nullptr);
	REQUIRE(tabs->get_tab_count() == 2);
	CHECK(tabs->get_tab_title(0) == "run");
	CHECK(tabs->get_current_tab() == 0);
	CHECK(find_node(tab, 1) == nullptr);

	tabs->set_current_tab(1);
	MessageQueue::get_singleton()->flush();
	CHECK(find_node(tab, 1) != nullptr);
	CHECK(tabs->get_current_tab() == 1);

	TestClicks::click(TestClicks::find_button(tab, "Add Function"));
	MessageQueue::get_singleton()->flush();
	REQUIRE(tabs->get_tab_count() == 3);
	CHECK(tabs->get_tab_title(tabs->get_current_tab()) == "function");
	CHECK(find_node(tab, 1) == nullptr);
	TestClicks::click(TestClicks::find_button(tab, "Add Function"));
	MessageQueue::get_singleton()->flush();
	CHECK(tabs->get_tab_title(tabs->get_current_tab()) == "function2");

	heap_delete(tab);
}

TEST_CASE("[Stage][Editor][GraphScript] Problems lists errors and warnings with a count and a click opens the step") {
	Ref<Resource> script = make_script();
	if (script.is_null()) {
		MESSAGE("The graph script module is not built, so this check does nothing.");
		return;
	}
	REQUIRE(int(script->call("add_function", "run")) == OK);
	REQUIRE(int(script->call("add_step", "run", 1, "entry")) == OK);
	REQUIRE(int(script->call("add_step", "run", 2, "entities_in_group")) == OK);
	REQUIRE(int(script->call("set_step_parameter", "run", 2, "group", "\"graph_problem_enemies\"")) == OK);
	// A Set step that names no variable does not compile.
	REQUIRE(int(script->call("add_function", "broken")) == OK);
	REQUIRE(int(script->call("add_step", "broken", 1, "entry")) == OK);
	REQUIRE(int(script->call("add_step", "broken", 2, "set")) == OK);
	REQUIRE(int(script->call("connect_steps", "broken", 1, 0, 2, 0)) == OK);
	GraphScriptEditor *tab = heap_new(GraphScriptEditor);
	tab->set_edited_resource(script);
	Stage::get_singleton()->get_root()->add_child(tab);
	tab->set_size(Size2(900, 600));
	MessageQueue::get_singleton()->flush();
	const Label *count = TestClicks::find_first<Label>(TestClicks::find_button(tab, "Problems"));
	REQUIRE(count != nullptr);
	CHECK(count->is_visible());
	CHECK(count->get_text() == "2");

	open_panel(tab, "Problems");
	ItemList *problems = TestClicks::find_where<ItemList>(tab, [](const ItemList *in_list_arg) { return in_list_arg->get_accessibility_name() == "Problems"; });
	REQUIRE(problems != nullptr);
	CHECK(problems->is_visible_in_stage());
	REQUIRE(problems->get_item_count() == 2);
	CHECK(problems->get_item_text(0).begins_with("broken: "));
	CHECK(problems->get_item_text(1).begins_with("run, step 2: "));

	const TabBar *tabs = TestClicks::find_first<TabBar>(tab);
	problems->emit_signal(CACHED_NAME("item_clicked"), 0, Vector2(), int(MouseButton::LEFT));
	MessageQueue::get_singleton()->flush();
	CHECK(tabs->get_tab_title(tabs->get_current_tab()) == "broken");
	problems->emit_signal(CACHED_NAME("item_clicked"), 1, Vector2(), int(MouseButton::LEFT));
	MessageQueue::get_singleton()->flush();
	CHECK(tabs->get_tab_title(tabs->get_current_tab()) == "run");
	REQUIRE(find_node(tab, 2) != nullptr);
	CHECK(find_node(tab, 2)->is_selected());

	heap_delete(tab);
}

TEST_CASE("[Stage][Editor][GraphScript] Showing a step opens its function and selects it") {
	const Ref<Resource> script = make_script();
	if (script.is_null()) {
		MESSAGE("The graph script module is not built, so this check does nothing.");
		return;
	}
	REQUIRE(int(script->call("add_function", "run")) == OK);
	REQUIRE(int(script->call("add_function", "stop")) == OK);
	REQUIRE(int(script->call("add_step", "stop", 1, "entry")) == OK);
	REQUIRE(int(script->call("add_step", "stop", 2, "input_action")) == OK);
	GraphScriptEditor *tab = heap_new(GraphScriptEditor);
	tab->set_edited_resource(script);
	Stage::get_singleton()->get_root()->add_child(tab);
	tab->set_size(Size2(900, 600));
	MessageQueue::get_singleton()->flush();

	tab->show_step("stop", 2);
	MessageQueue::get_singleton()->flush();

	const TabBar *tabs = TestClicks::find_first<TabBar>(tab);
	CHECK(tabs->get_tab_title(tabs->get_current_tab()) == "stop");
	REQUIRE(find_node(tab, 2) != nullptr);
	CHECK(find_node(tab, 2)->is_selected());

	heap_delete(tab);
}

} // namespace TestGraphScriptEditor

#endif // TOOLS_ENABLED
