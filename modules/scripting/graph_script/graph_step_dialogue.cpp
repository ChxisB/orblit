/**************************************************************************/
/*  graph_step_dialogue.cpp                                               */

#include "graph_step_dialogue.h"

#include "dialogue_box.h"
#include "graph_call.h"
#include "graph_step_latent.h"

#include "core/config/project_settings.h"
#include "core/io/resource_loader.h"
#include "scene/resources/prefab.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"

namespace {

// These numbers follow the port lists in graph_step_kinds.cpp.
constexpr int THEN = 0;
constexpr int CHOICE_TEXT = 0;
constexpr int CHOICE_VISIBLE = 1;
constexpr int SPEAKER = 1;
constexpr int TEXT = 2;
constexpr int PREFAB = 3;
constexpr int FIRST_CHOICE_INPUT = 4;
constexpr int FIRST_CHOICE_OUTPUT = 1;
constexpr int CONTINUE = -1;

// What a message offers: the text of each choice, and the pin each one came from.
struct Offer {
	PackedStringArray texts;
	Array pins;
};

String text_of(const Variant &in_value) {
	return in_value.get_type() == Variant::NIL ? String() : String(in_value);
}

// The default box takes its typing rate and speaker names from the project. A prefab sets its own.
Entity *make_default_box() {
	DialogueBox *box = heap_new(DialogueBox);
	box->set_characters_per_second(GET_PROJECT_SETTING(GraphStepDialogue::RATE_SETTING));
	box->set_speakers(GET_PROJECT_SETTING(GraphStepDialogue::SPEAKERS_SETTING));
	return box;
}

// The prefab input, else the prefab the project setting names, else a DialogueBox. Null after the
// call has failed.
Entity *make_box(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	Ref<Prefab> prefab = in_call.input(in_step_arg, PREFAB);
	const String path = GET_PROJECT_SETTING(GraphStepDialogue::PREFAB_SETTING);
	if (prefab.is_null() && !path.is_empty()) {
		const Ref<Resource> loaded = ResourceLoader::exists(path) ? ResourceLoader::load(path) : Ref<Resource>();
		prefab = loaded;
		if (prefab.is_null()) {
			in_call.fail(in_step_arg, vformat("cannot load the prefab '%s' that %s names.", path, GraphStepDialogue::PREFAB_SETTING));
			return nullptr;
		}
	}
	if (prefab.is_null()) {
		return make_default_box();
	}
	if (!prefab->can_instantiate()) {
		in_call.fail(in_step_arg, "needs a prefab that can be instantiated.");
		return nullptr;
	}
	return prefab->instantiate();
}

// A choice with no wire, or one that says it is not visible, is not offered.
bool is_offered(const Variant &in_choice) {
	return in_choice.get_type() == Variant::DICTIONARY && bool(Dictionary(in_choice).get("visible", true));
}

Offer read_offer(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	Offer offer;
	const int count = GraphStepKinds::get_pin_count(*in_step_arg.kind, in_step_arg.parameters);
	for (int pin = 0; pin < count; pin++) {
		const Variant choice = in_call.input(in_step_arg, FIRST_CHOICE_INPUT + pin);
		if (is_offered(choice)) {
			offer.texts.push_back(text_of(Dictionary(choice).get("text", Variant())));
			offer.pins.push_back(pin);
		}
	}
	return offer;
}

// The box answers with the number of the choice it showed. The frame keeps the pin of each
// choice on offer, and the box, so the step can take it off the stage.
int resume_message(GraphCall &in_call, GraphPending &in_frame_arg) {
	in_frame_arg.done = true;
	Entity *box = Object::cast_to<Entity>(ObjectRegistry::get_instance(ObjectID(uint64_t(in_frame_arg.position))));
	if (box && !box->is_queued_for_deletion()) {
		box->queue_destroy();
	}
	const Array heard = in_frame_arg.container;
	const Array pins = in_frame_arg.cursor;
	const int index = heard.is_empty() ? CONTINUE : int(heard[0]);
	return index >= 0 && index < pins.size() ? FIRST_CHOICE_OUTPUT + int(pins[index]) : THEN;
}

} // namespace

namespace GraphStepDialogue {

Variant eval_choice(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	const Variant visible = in_call.input(in_step_arg, CHOICE_VISIBLE);
	Dictionary choice;
	choice["text"] = in_call.input(in_step_arg, CHOICE_TEXT);
	choice["visible"] = visible.get_type() == Variant::NIL || bool(visible);
	return choice;
}

int run_message(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	Stage *stage = Stage::get_singleton();
	if (!stage) {
		in_call.fail(in_step_arg, "needs a stage to show the box on.");
		return GraphFlow::END;
	}
	Entity *box = make_box(in_call, in_step_arg);
	if (!box) {
		return GraphFlow::END;
	}
	if (!box->has_method("show_message") || !box->has_signal("finished")) {
		heap_delete(box);
		in_call.fail(in_step_arg, "the box needs a show_message method and a finished signal.");
		return GraphFlow::END;
	}
	const Offer offer = read_offer(in_call, in_step_arg);
	stage->get_root()->add_child(box);
	box->call("show_message", text_of(in_call.input(in_step_arg, SPEAKER)), text_of(in_call.input(in_step_arg, TEXT)), offer.texts);

	GraphPending frame = GraphStepLatent::make_frame(in_step_arg, resume_message);
	frame.position = int64_t(box->get_instance_id());
	frame.cursor = offer.pins;
	// shortcut: the box stays on the stage when the owner of the script is freed mid-dialogue. Free
	// it from the owner's tree_exiting when a game needs that.
	return GraphStepLatent::suspend(in_call, frame, box, CACHED_NAME("finished"));
}

// One data input per choice pin, after the fixed ones. The choice outputs are the pins themselves.
String derive_message(const Dictionary &in_parameters, GraphDerivedPorts &out_ports) {
	const GraphStepKind *kind = GraphStepKinds::find(CACHED_NAME("dialogue_message"));
	RETURN_VALUE_IF_NULL(kind, "the step kind is missing.");
	const int count = GraphStepKinds::get_pin_count(*kind, in_parameters);
	for (int i = 0; i < count; i++) {
		const String name = vformat("choice%d", i);
		out_ports.inputs.push_back({ name, GraphPortSort::DATA, Variant::DICTIONARY, name, true });
	}
	return String();
}

} // namespace GraphStepDialogue
