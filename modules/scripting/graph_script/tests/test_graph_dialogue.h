/**************************************************************************/
/*  test_graph_dialogue.h                                                 */

#pragma once

#include "../dialogue_box.h"
#include "../graph_script_language.h"
#include "../graph_step_catalogue.h"
#include "test_graph_latent.h"

#include "core/input/input_event.h"
#include "scene/resources/prefab.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"

namespace TestGraphDialogue {

using TestGraphLatent::advance;
using TestGraphLatent::enter_stage;
using TestGraphScriptRun::Graph;
using TestGraphScriptRun::OUT_PORT;
using TestGraphScriptRun::RUN;
using TestGraphScriptRun::THEN;
using TestGraphScriptRun::VALUE;

// Port numbers follow the rows in graph_step_kinds.cpp. The choice inputs come after the fixed ones.
constexpr int MESSAGE_STEP = 2;
constexpr int PREFAB_INPUT = 3;
constexpr int FIRST_CHOICE_INPUT = 4;
constexpr int FIRST_CHOICE_OUTPUT = 1;
constexpr const char *PREFAB_SETTING = "graph_script/dialogue/prefab";
constexpr const char *RATE_SETTING = "graph_script/dialogue/characters_per_second";
constexpr const char *SPEAKERS_SETTING = "graph_script/dialogue/speakers";

// What the box offers, as one line.
String shown(const DialogueBox *in_box_arg) {
	return String(",").join(in_box_arg->get_choices());
}

// The box a message put on the stage, or null when none is waiting for an answer.
DialogueBox *find_box() {
	Entity *root = Stage::get_singleton()->get_root();
	for (int i = 0; i < root->get_child_count(); i++) {
		DialogueBox *box = Object::cast_to<DialogueBox>(root->get_child(i));
		if (box && !box->is_queued_for_deletion()) {
			return box;
		}
	}
	return nullptr;
}

// A function "go" that shows a message with in_pins choices. Choice number i, counted from zero,
// sets "picked" to i + 1. The "then" output sets it to 9.
Graph dialogue_graph(int in_pins) {
	Graph graph("go");
	graph.variable("picked", Variant::INT);
	graph.variable("source", Variant::OBJECT);
	graph.add(1, "entry");
	graph.add(MESSAGE_STEP, "dialogue_message");
	CHECK(graph.script->set_step_pins("go", MESSAGE_STEP, in_pins) == OK);
	graph.set(MESSAGE_STEP, "speaker", "\"Ann\"");
	graph.set(MESSAGE_STEP, "text", "\"Hello\"");
	graph.wire(1, THEN, MESSAGE_STEP, RUN);
	for (int i = 0; i < in_pins; i++) {
		graph.add(10 + i, "dialogue_choice");
		graph.set(10 + i, "text", vformat("\"Choice %d\"", i));
		graph.wire(10 + i, OUT_PORT, MESSAGE_STEP, FIRST_CHOICE_INPUT + i);
		graph.add_named(20 + i, "set", "picked");
		graph.set(20 + i, "value", itos(i + 1));
		graph.wire(MESSAGE_STEP, FIRST_CHOICE_OUTPUT + i, 20 + i, RUN);
	}
	graph.add_named(30, "set", "picked");
	graph.set(30, "value", "9");
	graph.wire(MESSAGE_STEP, THEN, 30, RUN);
	return graph;
}

// Packs a one entity prefab, so a test can hand the message a box of its own.
Ref<Prefab> pack_root(Entity *in_root) {
	Ref<Prefab> prefab;
	prefab.instantiate();
	REQUIRE(prefab->pack(in_root) == OK);
	heap_delete(in_root);
	return prefab;
}

// Runs "go" and says whether it reported an error.
bool runs_with_error(Entity *in_entity) {
	ErrorDetector errors;
	MUTE_ERROR_PRINTING;
	in_entity->call("go");
	UNMUTE_ERROR_PRINTING;
	return errors.has_error;
}

TEST_CASE("[Stage][GraphScript] A message with no choices shows a Continue button and follows then") {
	Graph graph = dialogue_graph(0);
	Entity *entity = enter_stage(graph.script);
	entity->call("go");
	DialogueBox *box = find_box();
	REQUIRE(box != nullptr);
	CHECK(box->get_speaker() == "Ann");
	CHECK(box->get_text() == "Hello");
	CHECK(shown(box).is_empty());
	CHECK(entity->get("picked") == Variant(0));

	box->choose(-1);
	CHECK(entity->get("picked") == Variant(9));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] A choice follows its own output") {
	Graph graph = dialogue_graph(3);
	Entity *entity = enter_stage(graph.script);
	entity->call("go");
	DialogueBox *box = find_box();
	REQUIRE(box != nullptr);
	CHECK(shown(box) == "Choice 0,Choice 1,Choice 2");

	box->choose(1);
	CHECK(entity->get("picked") == Variant(2));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] A hidden choice is not shown and the others keep their outputs") {
	Graph graph = dialogue_graph(3);
	graph.set(11, "visible", "false");
	Entity *entity = enter_stage(graph.script);
	entity->call("go");
	DialogueBox *box = find_box();
	REQUIRE(box != nullptr);
	CHECK(shown(box) == "Choice 0,Choice 2");

	box->choose(1);
	CHECK(entity->get("picked") == Variant(3));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] A choice with no wire is not shown") {
	Graph graph = dialogue_graph(2);
	CHECK(graph.script->disconnect_steps("go", 10, OUT_PORT, MESSAGE_STEP, FIRST_CHOICE_INPUT) == OK);
	Entity *entity = enter_stage(graph.script);
	entity->call("go");
	DialogueBox *box = find_box();
	REQUIRE(box != nullptr);
	CHECK(shown(box) == "Choice 1");

	box->choose(0);
	CHECK(entity->get("picked") == Variant(2));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] A message whose choices are all hidden follows then") {
	Graph graph = dialogue_graph(2);
	graph.set(10, "visible", "false");
	graph.set(11, "visible", "false");
	Entity *entity = enter_stage(graph.script);
	entity->call("go");
	DialogueBox *box = find_box();
	REQUIRE(box != nullptr);
	CHECK(shown(box).is_empty());

	box->choose(-1);
	CHECK(entity->get("picked") == Variant(9));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] The box is queued for removal after a choice") {
	Graph graph = dialogue_graph(1);
	Entity *entity = enter_stage(graph.script);
	entity->call("go");
	DialogueBox *box = find_box();
	REQUIRE(box != nullptr);
	const ObjectID id = box->get_instance_id();

	box->choose(0);
	CHECK(box->is_queued_for_deletion());
	CHECK(find_box() == nullptr);
	advance(0.0);
	CHECK(ObjectRegistry::get_instance(id) == nullptr);
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] A packed box on the prefab input is the box that shows") {
	Graph graph = dialogue_graph(1);
	graph.add_named(40, "get", "source");
	graph.wire(40, OUT_PORT, MESSAGE_STEP, PREFAB_INPUT);
	DialogueBox *custom = heap_new(DialogueBox);
	custom->set_name("Custom");

	Entity *entity = enter_stage(graph.script);
	entity->set("source", pack_root(custom));
	entity->call("go");
	DialogueBox *box = find_box();
	REQUIRE(box != nullptr);
	CHECK(box->get_name() == StringName("Custom"));

	box->choose(0);
	CHECK(entity->get("picked") == Variant(1));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] A prefab with no show_message method fails the call") {
	Graph graph = dialogue_graph(1);
	graph.add_named(40, "get", "source");
	graph.wire(40, OUT_PORT, MESSAGE_STEP, PREFAB_INPUT);
	Entity *plain = heap_new(Entity);
	plain->set_name("Plain");

	Entity *entity = enter_stage(graph.script);
	entity->set("source", pack_root(plain));
	CHECK(runs_with_error(entity));
	CHECK(GraphScriptLanguage::get_singleton()->debug_get_error().contains("show_message"));
	CHECK(find_box() == nullptr);
	CHECK(entity->get("picked") == Variant(0));
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] A project setting that names a missing prefab fails the call") {
	Graph graph = dialogue_graph(1);
	ProjectSettings::get_singleton()->set_setting(PREFAB_SETTING, "res://missing_box.oscn");
	Entity *entity = enter_stage(graph.script);
	CHECK(runs_with_error(entity));
	CHECK(GraphScriptLanguage::get_singleton()->debug_get_error().contains(PREFAB_SETTING));
	CHECK(find_box() == nullptr);
	ProjectSettings::get_singleton()->set_setting(PREFAB_SETTING, "");
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] Fewer pins drop the wires of the pins that go") {
	Graph graph = dialogue_graph(3);
	CHECK(graph.script->set_step_pins("go", MESSAGE_STEP, 1) == OK);
	CHECK(graph.script->set_step_pins("go", MESSAGE_STEP, 3) == OK);
	Entity *entity = enter_stage(graph.script);
	entity->call("go");
	DialogueBox *box = find_box();
	REQUIRE(box != nullptr);
	CHECK(shown(box) == "Choice 0");
	heap_delete(entity);
}

TEST_CASE("[GraphScript] A message holds at most ten choices") {
	Graph graph = dialogue_graph(10);
	CHECK(graph.script->set_step_pins("go", MESSAGE_STEP, 11) == ERR_INVALID_PARAMETER);
	CHECK(graph.script->set_step_pins("go", MESSAGE_STEP, 0) == OK);
}

TEST_CASE("[GraphScript] The catalog offers both dialogue steps with no text") {
	bool has_message = false;
	bool has_choice = false;
	for (const GraphStepEntry &entry : GraphStepCatalogue::find("", GraphWireFilter())) {
		has_message = has_message || (entry.kind == StringName("dialogue_message") && entry.group == "Dialogue");
		has_choice = has_choice || (entry.kind == StringName("dialogue_choice") && entry.group == "Dialogue");
	}
	CHECK(has_message);
	CHECK(has_choice);
}

// A box on the stage that types ten characters a second, so each character takes a tenth.
DialogueBox *typing_box() {
	DialogueBox *box = heap_new(DialogueBox);
	box->set_characters_per_second(10.0f);
	Stage::get_singleton()->get_root()->add_child(box);
	return box;
}

// The buttons and labels inside the box, in tree order. The speaker label comes first.
template <typename T>
Vector<T *> inside(const DialogueBox *in_box_arg, const String &in_type_arg) {
	Vector<T *> found;
	for (const Variant &child : in_box_arg->find_children("*", in_type_arg, true, false)) {
		found.push_back(Object::cast_to<T>(child));
	}
	return found;
}

// Restores a project setting when a test ends, so a failed check cannot leak it into the next test.
class ScopedSetting {
	const char *name;
	Variant before;

public:
	ScopedSetting(const char *in_name_arg, const Variant &in_value) :
			name(in_name_arg), before(ProjectSettings::get_singleton()->get_setting(in_name_arg)) {
		ProjectSettings::get_singleton()->set_setting(in_name_arg, in_value);
	}
	~ScopedSetting() { ProjectSettings::get_singleton()->set_setting(name, before); }
};

void press_accept() {
	Ref<InputEventAction> accept;
	accept.instantiate();
	accept->set_action("ui_accept");
	accept->set_pressed(true);
	Stage::get_singleton()->get_root()->push_input(accept);
}

Ref<InputEventMouseButton> left_click() {
	Ref<InputEventMouseButton> click;
	click.instantiate();
	click->set_button_index(MouseButton::LEFT);
	click->set_pressed(true);
	return click;
}

TEST_CASE("[Stage][DialogueBox] A box with no rate shows the whole line at once") {
	DialogueBox *box = heap_new(DialogueBox);
	Stage::get_singleton()->get_root()->add_child(box);
	box->show_message("Ann", "Hello", PackedStringArray());
	CHECK_FALSE(box->is_typing());
	CHECK(box->get_revealed_characters() == 5);
	heap_delete(box);
}

TEST_CASE("[Stage][DialogueBox] A line types at the rate and says when it is done") {
	DialogueBox *box = typing_box();
	SIGNAL_WATCH(box, CACHED_NAME("finished_typing"));
	box->show_message("Ann", "Hello", PackedStringArray());
	CHECK(box->is_typing());
	CHECK(box->get_revealed_characters() == 0);

	advance(0.25);
	CHECK(box->get_revealed_characters() == 2);
	Array no_args = { {} };
	SIGNAL_CHECK_FALSE(CACHED_NAME("finished_typing"));

	advance(0.35);
	CHECK_FALSE(box->is_typing());
	CHECK(box->get_revealed_characters() == 5);
	SIGNAL_CHECK(CACHED_NAME("finished_typing"), no_args);
	SIGNAL_UNWATCH(box, CACHED_NAME("finished_typing"));
	heap_delete(box);
}

TEST_CASE("[Stage][DialogueBox] A sentence end followed by a space pauses the typing") {
	DialogueBox *box = typing_box();
	box->show_message("", "Hi. Yo", PackedStringArray());
	// Three characters take 0.3 seconds, and the pause after the full stop holds the space back.
	advance(0.5);
	CHECK(box->get_revealed_characters() == 3);
	heap_delete(box);
}

TEST_CASE("[Stage][DialogueBox] A full stop inside a word does not pause") {
	DialogueBox *box = typing_box();
	box->show_message("", "3.5 ok", PackedStringArray());
	advance(0.45);
	CHECK(box->get_revealed_characters() == 4);
	heap_delete(box);
}

TEST_CASE("[Stage][DialogueBox] The choices wait until the line is typed") {
	DialogueBox *box = typing_box();
	box->show_message("", "Hello", { "Yes", "No" });
	const Vector<Button *> buttons = inside<Button>(box, "Button");
	REQUIRE(buttons.size() == 2);
	CHECK_FALSE(buttons[0]->is_visible_in_stage());

	advance(1.0);
	CHECK(buttons[0]->is_visible_in_stage());
	heap_delete(box);
}

TEST_CASE("[Stage][DialogueBox] Skip ends the typing, shows the line and says so once") {
	DialogueBox *box = typing_box();
	SIGNAL_WATCH(box, CACHED_NAME("finished_typing"));
	box->show_message("", "Hello there", { "Yes" });
	box->skip();
	CHECK_FALSE(box->is_typing());
	CHECK(box->get_revealed_characters() == 11);
	CHECK(inside<Button>(box, "Button")[0]->is_visible_in_stage());

	box->skip();
	Array no_args = { {} };
	SIGNAL_CHECK(CACHED_NAME("finished_typing"), no_args);
	SIGNAL_UNWATCH(box, CACHED_NAME("finished_typing"));
	heap_delete(box);
}

TEST_CASE("[Stage][DialogueBox] Advance skips while typing, then continues when nothing is on offer") {
	DialogueBox *box = typing_box();
	SIGNAL_WATCH(box, CACHED_NAME("finished"));
	box->show_message("", "Hello", PackedStringArray());

	box->advance();
	CHECK_FALSE(box->is_typing());
	SIGNAL_CHECK_FALSE(CACHED_NAME("finished"));

	box->advance();
	Array continued = { { -1 } };
	SIGNAL_CHECK(CACHED_NAME("finished"), continued);
	SIGNAL_UNWATCH(box, CACHED_NAME("finished"));
	heap_delete(box);
}

TEST_CASE("[Stage][DialogueBox] Advance leaves the choice to the player when one is on offer") {
	DialogueBox *box = typing_box();
	SIGNAL_WATCH(box, CACHED_NAME("finished"));
	box->show_message("", "Hello", { "Yes" });
	box->advance();
	box->advance();
	SIGNAL_CHECK_FALSE(CACHED_NAME("finished"));
	SIGNAL_UNWATCH(box, CACHED_NAME("finished"));
	heap_delete(box);
}

TEST_CASE("[Stage][DialogueBox] A click on the box and the accept action both advance") {
	DialogueBox *box = typing_box();
	box->show_message("", "Hello", PackedStringArray());
	box->gui_input(left_click());
	CHECK_FALSE(box->is_typing());

	box->show_message("", "Hello again", PackedStringArray());
	CHECK(box->is_typing());
	press_accept();
	CHECK_FALSE(box->is_typing());
	heap_delete(box);
}

TEST_CASE("[Stage][DialogueBox] The accept action is left for the game while a choice is on offer") {
	DialogueBox *box = heap_new(DialogueBox);
	Stage::get_singleton()->get_root()->add_child(box);
	box->show_message("", "Hello", { "Yes" });
	press_accept();
	CHECK_FALSE(Stage::get_singleton()->get_root()->is_input_handled());

	box->show_message("", "Hello", PackedStringArray());
	press_accept();
	CHECK(Stage::get_singleton()->get_root()->is_input_handled());
	heap_delete(box);
}

TEST_CASE("[Stage][DialogueBox] The speaker table renames and tints a speaker") {
	DialogueBox *box = heap_new(DialogueBox);
	Stage::get_singleton()->get_root()->add_child(box);
	Dictionary ann;
	ann["name"] = "Ann Lee";
	ann["color"] = Color(1, 0, 0);
	Dictionary speakers;
	speakers["ann"] = ann;
	box->set_speakers(speakers);

	box->show_message("ann", "Hello", PackedStringArray());
	CHECK(box->get_speaker() == "Ann Lee");
	Label *label = inside<Label>(box, "Label")[0];
	CHECK(label->get_theme_color("font_color") == Color(1, 0, 0));

	box->show_message("bob", "Hello", PackedStringArray());
	CHECK(box->get_speaker() == "bob");
	CHECK_FALSE(label->has_theme_color_override("font_color"));
	heap_delete(box);
}

TEST_CASE("[Stage][DialogueBox] A speaker entry with a colour only keeps the id as the name") {
	DialogueBox *box = heap_new(DialogueBox);
	Stage::get_singleton()->get_root()->add_child(box);
	Dictionary entry;
	entry["color"] = Color(0, 1, 0);
	Dictionary speakers;
	speakers["ann"] = entry;
	speakers["bad"] = "not a dictionary";
	Dictionary unnamed;
	unnamed["name"] = "";
	speakers["blank"] = unnamed;
	box->set_speakers(speakers);

	box->show_message("ann", "Hello", PackedStringArray());
	CHECK(box->get_speaker() == "ann");
	box->show_message("bad", "Hello", PackedStringArray());
	CHECK(box->get_speaker() == "bad");
	box->show_message("blank", "Hello", PackedStringArray());
	CHECK(box->get_speaker() == "blank");
	heap_delete(box);
}

TEST_CASE("[Stage][GraphScript] A message step applies the rate and speaker settings to its box") {
	Graph graph = dialogue_graph(0);
	Dictionary entry;
	entry["name"] = "Annabel";
	Dictionary speakers;
	speakers["Ann"] = entry;
	const ScopedSetting rate(RATE_SETTING, 10.0);
	const ScopedSetting names(SPEAKERS_SETTING, speakers);

	Entity *entity = enter_stage(graph.script);
	entity->call("go");
	DialogueBox *box = find_box();
	REQUIRE(box != nullptr);
	CHECK(box->get_speaker() == "Annabel");
	CHECK(box->is_typing());

	box->choose(-1);
	heap_delete(entity);
}

TEST_CASE("[Stage][GraphScript] A prefab box keeps its own rate and speakers") {
	Graph graph = dialogue_graph(0);
	graph.add_named(40, "get", "source");
	graph.wire(40, OUT_PORT, MESSAGE_STEP, PREFAB_INPUT);
	DialogueBox *custom = heap_new(DialogueBox);
	custom->set_characters_per_second(5.0f);
	const ScopedSetting rate(RATE_SETTING, 50.0);

	Entity *entity = enter_stage(graph.script);
	entity->set("source", pack_root(custom));
	entity->call("go");
	DialogueBox *box = find_box();
	REQUIRE(box != nullptr);
	CHECK(box->get_characters_per_second() == 5.0f);

	box->choose(-1);
	heap_delete(entity);
}

} // namespace TestGraphDialogue
