/**************************************************************************/
/*  ai_guide.cpp                                                          */

#include "ai_guide.h"

#include "engine/editor/ai/ai_catalogue.h"
#include "engine/editor/ai/ai_scene_tools.h"

namespace {

struct Topic {
	const char *name;
	const char *text;
};

// A list of cases is data. The text says what each tool is for and the order to use them in. The tools' own
// descriptions say what each argument means, so this does not repeat them.
const Topic TOPICS[] = {
	{ "workflow", R"guide(Start with `project_info`. It names the open scene, the scenes, the graph scripts and the autoloads.

Then read the scene with `scene_outline`. Open another with `scene_open`, or write a new one with `scene_create`.

Build with `entity_add`, `entity_set`, `entity_move` and `entity_script`. Read an entity back with `entity_get` to see what it holds.

Check graph scripts after a run of edits. `graph_check` names each problem with its function and step.

Save with `scene_save`. Nothing in a scene reaches the disk before it.

Look at the result with `render_scene`. It draws the saved scene in an engine of its own and answers a picture. It plays the scene's scripts for a few frames, so a scene that moves needs more frames.

Tools answer with JSON. A failed call has an `error` code and a `message`. The codes are `no_scene`, `not_found`, `bad_argument`, `unknown_tool`, `refused`, `io` and `internal`. An `internal` error is a fault in the editor, not in the call. The message says what to change.)guide" },

	{ "scenes", R"guide(A scene file ends in `.oscn` and sits under `res://`. One scene is open at a time.

An entity is named by its path from the scene root. The root is a dot. Its child Field is `Field`, and that one's child Lamp is `Field/Lamp`. A path is never a handle, so it stays true after an edit.

For a 3D scene use an `Entity3D` root. Add a `Camera3D` and a light such as `DirectionalLight3D`. Put geometry under it. For a 2D scene use an `Entity2D` root and add a `Camera2D`.

`entity_set` takes a map of property names to values. A vector is an array such as `[1, 2, 3]`. A colour is `[r, g, b, a]` with each part from 0 to 1. A flag is true or false. Nothing is set when one value is wrong.

`entity_get` shows each property with its type. A property with `settable` false cannot be changed with `entity_set`. Resource properties such as a mesh or a texture are among them. Place a scene file that holds one with `entity_instance`.

`entity_instance` places a scene file as a scene of its own, not a copy. Use `entity_duplicate` for a copy.

Connect a signal with `signal_connect`. The connection is saved with the scene.

Several scene edits can go in one `batch` call. It runs them in order and takes all of them back if one fails. File tools and graph tools cannot go in a batch.

Each scene edit is one undo step in the editor, labeled `AI: ` and the tool's name.)guide" },

	{ "graphs", R"guide(A graph script ends in `.ograph` and sits under `res://`. It is the visual form of a script. Each function is a set of steps joined by wires.

`graph_create` writes an empty script. `graph_function` adds a function. A new function has no steps. Add a step of the kind `entry` so the function can run and take arguments.

A function's arguments, locals, returns and description are the parameters of its `entry` step. There is no separate signature. Change them with `graph_step` and the action `set` on that step.

`graph_steps_find` lists the steps a function can have. Give a text to search by label. Say which side of a wire you hold, and the type it carries, to list only steps that fit.

`graph_step` with the action `add` takes a kind from that list. It answers the step with its ports. A port has a name, an index, a sort and a type. A flow port sets the order steps run in. A data port carries a value.

`graph_wire` joins an output port to an input port. A port is its name or its index, as `graph_read` shows them. An input takes one wire.

Step parameters and variable defaults are Variant text such as `2.5` or `Vector2(1, 2)`. Plain text for a parameter that holds text is quoted for you. It may also be given already quoted.

`graph_variable` and `graph_signal` declare the variables and signals of the script.

`graph_read` shows the script. Give a function to read its steps and wires. An edit the engine refuses is `refused` with the engine's code and words, and the script is as it was.

Graph edits stay in memory until `graph_save`, or until an edit sets `save` to true. A graph script has its own undo history. Graph tools cannot go in a batch.)guide" },

	{ "saving", R"guide(`scene_save` writes the open scene. Opening another scene leaves the first one in its own tab with its own undo history. Save each scene you changed.

`graph_save` writes a graph script. A project setting is on the disk when it is set.)guide" },
};

constexpr const char *CLASSES_INTRO = "`entity_add` creates these classes. The same list is the `classes` tool's answer.\n\n";

constexpr const char *CLASSES_TOPIC = "classes";

String _get_classes_text() {
	String text = CLASSES_INTRO;
	for (const String &name : AiSceneTools::get_addable_classes()) {
		text += name + "\n";
	}
	return text;
}

} // namespace

Vector<String> AiGuide::get_topics() {
	Vector<String> names;
	for (const Topic &topic : TOPICS) {
		names.push_back(topic.name);
	}
	names.push_back(CLASSES_TOPIC);
	return names;
}

String AiGuide::get_topic_text(const String &p_topic) {
	if (p_topic == CLASSES_TOPIC) {
		return _get_classes_text();
	}
	for (const Topic &topic : TOPICS) {
		if (p_topic == topic.name) {
			return String::utf8(topic.text);
		}
	}
	return String();
}

AiResult AiGuide::_read(const AiArgs &p_args) {
	Array names;
	for (const String &name : get_topics()) {
		names.push_back(name);
	}
	if (!p_args.has("topic")) {
		Dictionary index;
		index["topics"] = names;
		index["next"] = "Call guide again with a topic to read it.";
		return AiResult::ok(index);
	}
	const String topic = p_args.get_text("topic");
	const String text = get_topic_text(topic);
	if (text.is_empty()) {
		return AiResult::fail("bad_argument", vformat("There is no topic %s. The topics are %s.", topic, String(", ").join(get_topics())));
	}
	Dictionary answer;
	answer["topic"] = topic;
	answer["text"] = text;
	return AiResult::ok(answer);
}

void AiGuide::add_tools(AiCatalogue &p_catalogue) {
	Vector<AiArg> args;
	args.push_back(AiArg::text("topic", "The topic to read. Leave it out to list the topics.").optional());
	p_catalogue.add({ "guide", "Explains how to use these tools to build and change a scene or a graph script. Call it with no topic to list the topics, then read the ones the task needs.", args, AiKind::READ, [](const AiArgs &a) { return _read(a); } });
}
