/**************************************************************************/
/*  document_editor_container_debug.cpp                                   */

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/editor_language.h"
#include "editor/debugger/editor_debugger_node.h"
#include "editor/debugger/script_editor_debugger.h"
#include "editor/editor_node.h"
#include "editor/log_digest.h"
#include "editor/script/graph_script_editor.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/script/text_editor.h"
#include "editor/settings/editor_settings.h"
#include "editor/widgets/code_editor.h"
#include "scene/ui/tab_container.h"

namespace {

// Only scripts with source or a file on disk can show breakpoints or a running line.
Ref<Script> debuggable_script(const Ref<RefCounted> &in_object) {
	Ref<Script> script = Object::cast_to<Script>(*in_object);
	if (script.is_null()) {
		return script;
	}
	const bool has_origin = script->has_source_code() || script->get_path().is_resource_file();
	return has_origin ? script : Ref<Script>();
}

// The signal carries a script and a number. Only the stack frame names the function of that step.
String paused_function_name() {
	const ScriptEditorDebugger *debugger = EditorDebuggerNode::get_singleton()->get_current_debugger();
	return problem_function(debugger->get_stack_script_file());
}

// A graph keeps one mark, and any change means the old one is stale.
void move_paused_step(GraphScriptEditor *in_graph, const Ref<Script> &in_script, int in_line, bool in_set_arg) {
	in_graph->clear_paused_step();
	if (in_set_arg && in_graph->get_edited_resource()->get_path() == in_script->get_path()) {
		// A line is one less than the step number.
		in_graph->set_paused_step(paused_function_name(), in_line + 1);
	}
}

} // namespace

String DocumentEditorContainer::_get_debug_tooltip(const String &in_text, Entity *in_se) {
	if (GET_EDITOR_SETTING("text_editor/behavior/documentation/enable_tooltips")) {
		return String();
	}

	// The documentation tooltip lives in `ScriptTextEditor::_show_symbol_tooltip()`. This one only shows a debugger value.
	String value = EditorDebuggerNode::get_singleton()->get_var_value(in_text);
	if (value.is_empty()) {
		return value;
	}
	constexpr int MAX_VALUE_LENGTH = 1024;
	if (value.size() > MAX_VALUE_LENGTH) {
		value = value.left(MAX_VALUE_LENGTH) + "... " + TTR("(truncated)");
	}
	return TTR("Current value: ") + value;
}

void DocumentEditorContainer::_resource_created(Ref<Resource> in_res) {
	EditorNode::get_singleton()->push_item(in_res.ptr());
}

void DocumentEditorContainer::_goto_script_line(Ref<RefCounted> in_script, int in_line) {
	if (debuggable_script(in_script).is_null()) {
		return;
	}
	if (edit(in_script, in_line, 0)) {
		EditorNode::get_singleton()->push_item(in_script.ptr());
	}
}

void DocumentEditorContainer::_change_execution(Ref<RefCounted> in_script, int in_line, bool in_set_arg) {
	const Ref<Script> script = debuggable_script(in_script);
	if (script.is_null()) {
		return;
	}
	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		if (GraphScriptEditor *graph = Object::cast_to<GraphScriptEditor>(tab_container->get_tab_control(tab))) {
			move_paused_step(graph, script, in_line, in_set_arg);
			continue;
		}
		TextEditorBase *text_tab = Object::cast_to<TextEditorBase>(tab_container->get_tab_control(tab));
		if (!text_tab) {
			continue;
		}
		const bool same_script = text_tab->get_edited_resource() == in_script || text_tab->get_edited_resource()->get_path() == script->get_path();
		if (!same_script) {
			continue;
		}
		if (in_set_arg) {
			text_tab->set_executing_line(in_line);
		} else {
			text_tab->clear_executing_line();
		}
	}
}

void DocumentEditorContainer::_set_breakpoint(Ref<RefCounted> in_script, int in_line, bool in_enabled) {
	const Ref<Script> script = debuggable_script(in_script);
	if (script.is_null()) {
		return;
	}
	const String script_path = script->get_path();

	// An open tab owns its own breakpoints.
	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		CodeEditorBase *code_tab = Object::cast_to<CodeEditorBase>(tab_container->get_tab_control(tab));
		if (code_tab && code_tab->get_edited_resource()->get_path() == script_path) {
			code_tab->set_breakpoint(in_line, in_enabled);
			return;
		}
	}

	// A closed script keeps its lines in the cache file.
	Dictionary cached_state = script_editor_cache->get_value(script_path, "state");
	Array lines;
	if (cached_state.has("breakpoints")) {
		lines = cached_state["breakpoints"];
	}
	const bool already_set = lines.has(in_line);
	if (already_set && !in_enabled) {
		lines.erase(in_line);
	} else if (!already_set && in_enabled) {
		lines.push_back(in_line);
	}
	cached_state["breakpoints"] = lines;
	script_editor_cache->set_value(script_path, "state", cached_state);
	EditorDebuggerNode::get_singleton()->set_breakpoint(script_path, in_line + 1, in_enabled);
}

void DocumentEditorContainer::_clear_breakpoints() {
	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		if (CodeEditorBase *code_tab = Object::cast_to<CodeEditorBase>(tab_container->get_tab_control(tab))) {
			code_tab->clear_breakpoints();
		}
	}

	for (const String &cached_path : script_editor_cache->get_sections()) {
		const Array lines = _get_cached_breakpoints_for_script(cached_path);
		if (lines.is_empty()) {
			continue;
		}
		for (int line : lines) {
			EditorDebuggerNode::get_singleton()->set_breakpoint(cached_path, line + 1, false);
		}
		Dictionary cached_state = script_editor_cache->get_value(cached_path, "state");
		cached_state["breakpoints"] = Array();
		script_editor_cache->set_value(cached_path, "state", cached_state);
	}
}

Array DocumentEditorContainer::_get_cached_breakpoints_for_script(const String &in_path) const {
	// Built-in scripts have no stable path, so nothing was cached for them.
	const bool cached = ResourceLoader::exists(in_path, "Script") && !in_path.begins_with("local://") && script_editor_cache->has_section_key(in_path, "state");
	Array lines;
	if (!cached) {
		return lines;
	}
	Dictionary cached_state = script_editor_cache->get_value(in_path, "state");
	if (cached_state.has("breakpoints")) {
		lines = cached_state["breakpoints"];
	}
	return lines;
}

Vector<String> DocumentEditorContainer::_get_breakpoints() {
	List<String> entries;
	get_breakpoints(&entries);

	Vector<String> as_vector;
	for (const String &entry : entries) {
		as_vector.push_back(entry);
	}
	return as_vector;
}

void DocumentEditorContainer::get_breakpoints(List<String> *in_breakpoints) {
	HashSet<String> open_paths;
	for (int tab = 0; tab < tab_container->get_tab_count(); tab++) {
		CodeEditorBase *code_tab = Object::cast_to<CodeEditorBase>(tab_container->get_tab_control(tab));
		if (!code_tab) {
			continue;
		}
		const Ref<Script> script = code_tab->get_edited_resource();
		if (script.is_null()) {
			continue;
		}

		const String script_path = script->get_path();
		open_paths.insert(script_path);
		if (script_path.is_empty() || script_path.begins_with("local://")) {
			continue;
		}
		for (int32_t line : code_tab->get_breakpoints()) {
			in_breakpoints->push_back(script_path + ":" + itos(line + 1));
		}
	}

	// Scripts that are closed still report the lines saved in the cache.
	for (const String &cached_path : script_editor_cache->get_sections()) {
		if (open_paths.has(cached_path)) {
			continue;
		}
		for (int line : _get_cached_breakpoints_for_script(cached_path)) {
			in_breakpoints->push_back(cached_path + ":" + itos(line + 1));
		}
	}
}

void DocumentEditorContainer::trigger_live_script_reload(const String &in_script_path) {
	if (!script_paths_to_reload.has(in_script_path)) {
		Ref<Script> candidate = ResourceCache::get_ref(in_script_path);
		if (candidate.is_null()) {
			candidate = ResourceLoader::load(in_script_path);
		}
		// A script with errors would break the running game, so it is not sent.
		const bool broken = candidate.is_valid() && !candidate->get_language()->get_editor_language()->validate(candidate->get_source_code(), in_script_path, nullptr, nullptr, nullptr, nullptr);
		if (broken) {
			return;
		}
		script_paths_to_reload.append(in_script_path);
	}
	if (pending_auto_reload || !auto_reload_running_scripts) {
		return;
	}
	member_callable(this, &DocumentEditorContainer::_live_auto_reload_running_scripts).call_deferred();
	pending_auto_reload = true;
}

void DocumentEditorContainer::_live_auto_reload_running_scripts() {
	pending_auto_reload = false;
	EditorDebuggerNode::get_singleton()->reload_scripts(script_paths_to_reload);
	script_paths_to_reload.clear();
}
