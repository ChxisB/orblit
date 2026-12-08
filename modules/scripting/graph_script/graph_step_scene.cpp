/**************************************************************************/
/*  graph_step_scene.cpp                                                  */

#include "graph_step_scene.h"

#include "graph_call.h"
#include "graph_names.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/input/input.h"
#include "core/input/input_map.h"
#include "core/io/resource_loader.h"
#include "core/string/entity_path.h"
#include "core/string/print_string.h"
#include "scene/resources/prefab.h"
#include "scene/stage/entity.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"

namespace {

// These numbers follow the port lists in graph_step_kinds.cpp.
constexpr int THEN = 0;
constexpr int PATH = 0;
constexpr int PREFAB = 1;
constexpr int MADE = 1;
constexpr int MESSAGE = 1;
constexpr int ENTITY = 0;

// Asks for a text parameter and says so when it is missing or empty.
String require_text(const GraphCompiledStep &in_step_arg, const char *in_parameter) {
	const Variant text = in_step_arg.parameters.get(in_parameter, Variant());
	return text.get_type() == Variant::NIL || String(text).is_empty() ? vformat("the step needs a '%s' parameter.", in_parameter) : String();
}

// Says the name is unknown, and names the closest known one so a typo shows its fix.
String unknown_name(const char *in_what, const String &in_name_arg, const PackedStringArray &in_names) {
	const String problem = vformat("there is no %s named '%s'.", in_what, in_name_arg);
	const String closest = GraphNames::find_closest(in_name_arg, in_names);
	return closest.is_empty() ? problem : problem + vformat(" Did you mean '%s'?", closest);
}

struct ActionState {
	const char *name;
	bool (Input::*probe)(const StringName &in_action_arg, bool in_exact) const;
	// Reads the opposite of what the probe says.
	bool negate;
};

// A list of cases is data.
constexpr ActionState ACTION_STATES[] = {
	{ "pressed", &Input::is_action_pressed, false },
	{ "released", &Input::is_action_pressed, true },
	{ "just_pressed", &Input::is_action_just_pressed, false },
	{ "just_released", &Input::is_action_just_released, false },
};

// Gives the place of a state in ACTION_STATES, or -1 when there is none.
int find_action_state(const String &in_state_arg) {
	int index = 0;
	for (const ActionState &candidate : ACTION_STATES) {
		if (in_state_arg == candidate.name) {
			return index;
		}
		index++;
	}
	return -1;
}

} // namespace

namespace GraphStepScene {

Variant eval_self(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	return in_call.get_owner();
}

Variant eval_stage(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	return Stage::get_singleton();
}

Variant eval_singleton(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	return Engine::get_singleton()->get_singleton_object(in_step_arg.parameters["name"]);
}

Variant eval_autoload(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	const String name = in_step_arg.parameters["name"];
	Stage *stage = Stage::get_singleton();
	Entity *found = stage ? stage->get_root()->get_entity_or_null(EntityPath(name)) : nullptr;
	if (!found) {
		in_call.fail(in_step_arg, vformat("there is no autoload named '%s' under the stage root.", name));
	}
	return found;
}

Variant eval_entity_at_path(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	const String path = in_call.input(in_step_arg, PATH);
	const Entity *owner = Object::cast_to<Entity>(in_call.get_owner());
	Entity *found = owner ? owner->get_entity_or_null(EntityPath(path)) : nullptr;
	if (!found) {
		in_call.fail(in_step_arg, vformat("there is no entity at the path '%s'.", path));
	}
	return found;
}

Variant eval_input_action(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	const StringName action = in_step_arg.parameters["action"];
	if (!InputMap::get_singleton()->has_action(action)) {
		in_call.fail(in_step_arg, vformat("there is no input action named '%s'.", action));
		return false;
	}
	const ActionState &state = ACTION_STATES[in_step_arg.operation];
	return (Input::get_singleton()->*state.probe)(action, false) != state.negate;
}

Variant eval_in_group(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	const Entity *entity = Object::cast_to<Entity>(in_call.input(in_step_arg, ENTITY).get_validated_object());
	if (!entity) {
		in_call.fail(in_step_arg, "the entity input holds no entity.");
		return false;
	}
	return entity->is_in_group(in_step_arg.parameters["group"]);
}

Variant eval_entities_in_group(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	Array found;
	Stage *stage = Stage::get_singleton();
	if (!stage) {
		return found;
	}
	for (Entity *entity : stage->get_entities_in_group(in_step_arg.parameters["group"])) {
		found.push_back(entity);
	}
	return found;
}

int run_instantiate_prefab(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	const Ref<Prefab> prefab = in_call.input(in_step_arg, PREFAB);
	if (prefab.is_null() || !prefab->can_instantiate()) {
		in_call.fail(in_step_arg, "needs a prefab that can be instantiated.");
		return GraphFlow::END;
	}
	in_call.store(in_step_arg, MADE, prefab->instantiate());
	return THEN;
}

int run_print(GraphCall &in_call, const GraphCompiledStep &in_step_arg) {
	print_line(String(in_call.input(in_step_arg, MESSAGE)));
	return THEN;
}

String resolve_singleton(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables) {
	const String problem = require_text(in_step_arg, "name");
	if (!problem.is_empty()) {
		return problem;
	}
	const String name = in_step_arg.parameters["name"];
	return Engine::get_singleton()->has_singleton(name) ? String() : vformat("there is no singleton named '%s'.", name);
}

String resolve_autoload(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables) {
	const String problem = require_text(in_step_arg, "name");
	if (!problem.is_empty()) {
		return problem;
	}
	const String name = in_step_arg.parameters["name"];
	if (ProjectSettings::get_singleton()->has_autoload(name)) {
		return String();
	}
	return unknown_name("autoload", name, GraphNames::get_names(GraphNameSource::AUTOLOAD, StringName()));
}

String resolve_preload(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables) {
	const String problem = require_text(in_step_arg, "path");
	if (!problem.is_empty()) {
		return problem;
	}
	const String path = in_step_arg.parameters["path"];
	const Ref<Resource> resource = ResourceLoader::exists(path) ? ResourceLoader::load(path) : Ref<Resource>();
	if (resource.is_null()) {
		return vformat("cannot load the resource '%s'.", path);
	}
	in_step_arg.values.push_back(resource);
	return String();
}

String resolve_resource_path(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables) {
	const String problem = require_text(in_step_arg, "path");
	if (problem.is_empty()) {
		in_step_arg.values.push_back(in_step_arg.parameters["path"]);
	}
	return problem;
}

String resolve_input_action(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables) {
	const String problem = require_text(in_step_arg, "action");
	if (!problem.is_empty()) {
		return problem;
	}
	const String state = in_step_arg.parameters.get("state", "pressed");
	in_step_arg.operation = find_action_state(state);
	if (in_step_arg.operation < 0) {
		return vformat("the state '%s' is not known. Use pressed, released, just_pressed or just_released.", state);
	}
	const String action = in_step_arg.parameters["action"];
	// A game can add actions to the InputMap while it runs, so those count too.
	if (ProjectSettings::get_singleton()->has_setting("input/" + action) || InputMap::get_singleton()->has_action(action)) {
		return String();
	}
	return unknown_name("input action", action, GraphNames::get_names(GraphNameSource::INPUT_ACTION, StringName()));
}

// A group need not be global, so any name passes here and the warnings point out a likely typo.
String resolve_group(GraphCompiledStep &in_step_arg, const Vector<StringName> &in_variables) {
	return require_text(in_step_arg, "group");
}

} // namespace GraphStepScene
