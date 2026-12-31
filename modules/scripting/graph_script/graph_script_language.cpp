/**************************************************************************/
/*  graph_script_language.cpp                                             */

#include "graph_script_language.h"

#include "graph_call.h"
#include "graph_debug.h"
#include "graph_script.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/resource.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"

GraphScriptLanguage *GraphScriptLanguage::singleton = nullptr;

namespace {

void limit_values(List<Variant> *out_values, int in_max_subitems, int in_max_depth) {
	for (Variant &value : *out_values) {
		value = GraphDebug::limit(value, in_max_subitems, in_max_depth);
	}
}

} // namespace

GraphScriptLanguage::GraphScriptLanguage() {
	singleton = this;
#ifdef TOOLS_ENABLED
	ProjectSettings::get_singleton()->connect(CACHED_NAME("settings_changed"), member_callable(this, &GraphScriptLanguage::_on_settings_changed));
#endif
}

#ifdef TOOLS_ENABLED
// The settings hold the names a graph checks, so the editor compiles each loaded graph again. A
// running game does not, because a compile drops the calls its graphs wait on.
void GraphScriptLanguage::_on_settings_changed() {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	List<Ref<Resource>> cached;
	ResourceCache::get_cached_resources(&cached);
	for (const Ref<Resource> &resource : cached) {
		const Ref<GraphScript> script = resource;
		if (script.is_valid()) {
			script->reload(true);
		}
	}
}
#endif

GraphScriptLanguage::~GraphScriptLanguage() {
	singleton = nullptr;
}

void GraphScriptLanguage::report_error(const String &in_text) {
	last_error = in_text;
	_err_print_error(FUNCTION_STR, __FILE__, __LINE__, in_text, false, ERR_HANDLER_SCRIPT);
}

int GraphScriptLanguage::debug_get_stack_level_count() const {
	return GraphDebug::get_level_count();
}

// The line is the id of a step, since a graph has no lines.
int GraphScriptLanguage::debug_get_stack_level_line(int in_level) const {
	const GraphCall *call = GraphDebug::get_level(in_level);
	RETURN_VALUE_IF_NULL(call, 0);
	return call->get_shown_step_id();
}

String GraphScriptLanguage::debug_get_stack_level_function(int in_level) const {
	const GraphCall *call = GraphDebug::get_level(in_level);
	RETURN_VALUE_IF_NULL(call, String());
	return call->get_function().name;
}

String GraphScriptLanguage::debug_get_stack_level_source(int in_level) const {
	const GraphCall *call = GraphDebug::get_level(in_level);
	RETURN_VALUE_IF_NULL(call, String());
	return GraphDebug::get_source(*call);
}

// The engine asks when an error is raised, to say where in the project it came from.
Vector<ScriptLanguage::StackInfo> GraphScriptLanguage::debug_get_current_stack_info() {
	Vector<StackInfo> stack;
	for (int level = 0; level < debug_get_stack_level_count(); level++) {
		stack.push_back({ debug_get_stack_level_source(level), debug_get_stack_level_function(level), debug_get_stack_level_line(level) });
	}
	return stack;
}

void GraphScriptLanguage::debug_get_stack_level_locals(int in_level, List<String> *out_locals, List<Variant> *out_values, int in_max_subitems, int in_max_depth) {
	const GraphCall *call = GraphDebug::get_level(in_level);
	RETURN_IF_NULL(call);
	call->list_locals(out_locals, out_values);
	limit_values(out_values, in_max_subitems, in_max_depth);
}

void GraphScriptLanguage::debug_get_stack_level_members(int in_level, List<String> *out_members, List<Variant> *out_values, int in_max_subitems, int in_max_depth) {
	const GraphCall *call = GraphDebug::get_level(in_level);
	RETURN_IF_NULL(call);
	call->get_instance().list_members(out_members, out_values);
	limit_values(out_values, in_max_subitems, in_max_depth);
}

ScriptInstance *GraphScriptLanguage::debug_get_stack_level_instance(int in_level) {
	const GraphCall *call = GraphDebug::get_level(in_level);
	RETURN_VALUE_IF_NULL(call, nullptr);
	return &call->get_instance();
}

void GraphScriptLanguage::reload_scripts(const Array &in_scripts) {
	for (const Variant &script : in_scripts) {
		reload_tool_script(script);
	}
}

// A graph script reloads as a plain resource, so this does not come back here.
void GraphScriptLanguage::reload_tool_script(const Ref<Script> &in_script) {
	if (in_script.is_valid()) {
		in_script->reload_from_file();
	}
}

// Every base type gets the same empty graph, so the create dialog lists one per class it walks.
Vector<ScriptLanguage::ScriptTemplate> GraphScriptLanguage::get_built_in_templates(const StringName &in_object) {
	ScriptTemplate empty;
	empty.inherit = in_object;
	empty.name = "Empty graph";
	empty.description = "A graph script with no functions.";
	Vector<ScriptTemplate> templates;
	templates.push_back(empty);
	return templates;
}

// A graph has no source text, so the template text is not read. The dialog passes a quoted path
// when the base is a script, and a graph script cannot extend one, so it keeps no base type then.
Ref<Script> GraphScriptLanguage::make_template(const String &in_template, const String &in_class_name, const String &in_base_class_name) const {
	Ref<GraphScript> script;
	script.instantiate();
	if (ClassRegistry::class_exists(in_base_class_name)) {
		script->set_base_type(in_base_class_name);
	}
	return script;
}
