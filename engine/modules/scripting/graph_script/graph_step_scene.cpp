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
String require_text(const GraphCompiledStep &p_step, const char *p_parameter) {
	const Variant text = p_step.parameters.get(p_parameter, Variant());
	return text.get_type() == Variant::NIL || String(text).is_empty() ? vformat("the step needs a '%s' parameter.", p_parameter) : String();
}

// Says the name is unknown, and names the closest known one so a typo shows its fix.
String unknown_name(const char *p_what, const String &p_name, const PackedStringArray &p_names) {
	const String problem = vformat("there is no %s named '%s'.", p_what, p_name);
	const String closest = GraphNames::find_closest(p_name, p_names);
	return closest.is_empty() ? problem : problem + vformat(" Did you mean '%s'?", closest);
}

struct ActionState {
	const char *name;
	bool (Input::*probe)(const StringName &p_action, bool p_exact) const;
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
int find_action_state(const String &p_state) {
	int index = 0;
	for (const ActionState &candidate : ACTION_STATES) {
		if (p_state == candidate.name) {
			return index;
		}
		index++;
	}
	return -1;
}

} // namespace

namespace GraphStepScene {

Variant eval_self(GraphCall &p_call, const GraphCompiledStep &p_step) {
	return p_call.get_owner();
}

Variant eval_stage(GraphCall &p_call, const GraphCompiledStep &p_step) {
	return Stage::get_singleton();
}

Variant eval_singleton(GraphCall &p_call, const GraphCompiledStep &p_step) {
	return Engine::get_singleton()->get_singleton_object(p_step.parameters["name"]);
}

Variant eval_autoload(GraphCall &p_call, const GraphCompiledStep &p_step) {
	const String name = p_step.parameters["name"];
	Stage *stage = Stage::get_singleton();
	Entity *found = stage ? stage->get_root()->get_entity_or_null(EntityPath(name)) : nullptr;
	if (!found) {
		p_call.fail(p_step, vformat("there is no autoload named '%s' under the stage root.", name));
	}
	return found;
}

Variant eval_entity_at_path(GraphCall &p_call, const GraphCompiledStep &p_step) {
	const String path = p_call.input(p_step, PATH);
	const Entity *owner = Object::cast_to<Entity>(p_call.get_owner());
	Entity *found = owner ? owner->get_entity_or_null(EntityPath(path)) : nullptr;
	if (!found) {
		p_call.fail(p_step, vformat("there is no entity at the path '%s'.", path));
	}
	return found;
}

Variant eval_input_action(GraphCall &p_call, const GraphCompiledStep &p_step) {
	const StringName action = p_step.parameters["action"];
	if (!InputMap::get_singleton()->has_action(action)) {
		p_call.fail(p_step, vformat("there is no input action named '%s'.", action));
		return false;
	}
	const ActionState &state = ACTION_STATES[p_step.operation];
	return (Input::get_singleton()->*state.probe)(action, false) != state.negate;
}

Variant eval_in_group(GraphCall &p_call, const GraphCompiledStep &p_step) {
	const Entity *entity = Object::cast_to<Entity>(p_call.input(p_step, ENTITY).get_validated_object());
	if (!entity) {
		p_call.fail(p_step, "the entity input holds no entity.");
		return false;
	}
	return entity->is_in_group(p_step.parameters["group"]);
}

Variant eval_entities_in_group(GraphCall &p_call, const GraphCompiledStep &p_step) {
	Array found;
	Stage *stage = Stage::get_singleton();
	if (!stage) {
		return found;
	}
	for (Entity *entity : stage->get_entities_in_group(p_step.parameters["group"])) {
		found.push_back(entity);
	}
	return found;
}

int run_instantiate_prefab(GraphCall &p_call, const GraphCompiledStep &p_step) {
	const Ref<Prefab> prefab = p_call.input(p_step, PREFAB);
	if (prefab.is_null() || !prefab->can_instantiate()) {
		p_call.fail(p_step, "needs a prefab that can be instantiated.");
		return GraphFlow::END;
	}
	p_call.store(p_step, MADE, prefab->instantiate());
	return THEN;
}

int run_print(GraphCall &p_call, const GraphCompiledStep &p_step) {
	print_line(String(p_call.input(p_step, MESSAGE)));
	return THEN;
}

String resolve_singleton(GraphCompiledStep &p_step, const Vector<StringName> &p_variables) {
	const String problem = require_text(p_step, "name");
	if (!problem.is_empty()) {
		return problem;
	}
	const String name = p_step.parameters["name"];
	return Engine::get_singleton()->has_singleton(name) ? String() : vformat("there is no singleton named '%s'.", name);
}

String resolve_autoload(GraphCompiledStep &p_step, const Vector<StringName> &p_variables) {
	const String problem = require_text(p_step, "name");
	if (!problem.is_empty()) {
		return problem;
	}
	const String name = p_step.parameters["name"];
	if (ProjectSettings::get_singleton()->has_autoload(name)) {
		return String();
	}
	return unknown_name("autoload", name, GraphNames::get_names(GraphNameSource::AUTOLOAD, StringName()));
}

String resolve_preload(GraphCompiledStep &p_step, const Vector<StringName> &p_variables) {
	const String problem = require_text(p_step, "path");
	if (!problem.is_empty()) {
		return problem;
	}
	const String path = p_step.parameters["path"];
	const Ref<Resource> resource = ResourceLoader::exists(path) ? ResourceLoader::load(path) : Ref<Resource>();
	if (resource.is_null()) {
		return vformat("cannot load the resource '%s'.", path);
	}
	p_step.values.push_back(resource);
	return String();
}

String resolve_resource_path(GraphCompiledStep &p_step, const Vector<StringName> &p_variables) {
	const String problem = require_text(p_step, "path");
	if (problem.is_empty()) {
		p_step.values.push_back(p_step.parameters["path"]);
	}
	return problem;
}

String resolve_input_action(GraphCompiledStep &p_step, const Vector<StringName> &p_variables) {
	const String problem = require_text(p_step, "action");
	if (!problem.is_empty()) {
		return problem;
	}
	const String state = p_step.parameters.get("state", "pressed");
	p_step.operation = find_action_state(state);
	if (p_step.operation < 0) {
		return vformat("the state '%s' is not known. Use pressed, released, just_pressed or just_released.", state);
	}
	const String action = p_step.parameters["action"];
	// A game can add actions to the InputMap while it runs, so those count too.
	if (ProjectSettings::get_singleton()->has_setting("input/" + action) || InputMap::get_singleton()->has_action(action)) {
		return String();
	}
	return unknown_name("input action", action, GraphNames::get_names(GraphNameSource::INPUT_ACTION, StringName()));
}

// A group need not be global, so any name passes here and the warnings point out a likely typo.
String resolve_group(GraphCompiledStep &p_step, const Vector<StringName> &p_variables) {
	return require_text(p_step, "group");
}

} // namespace GraphStepScene
