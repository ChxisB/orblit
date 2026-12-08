/**************************************************************************/
/*  graph_script_editor.cpp                                               */

#include "graph_script_editor.h"

#include "core/config/project_settings.h"
#include "core/error/error_list.h"
#include "core/io/json.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/variant/variant_parser.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/script/graph_find_bar.h"
#include "editor/script/graph_name_list.h"
#include "editor/script/graph_palette.h"
#include "editor/script/graph_script_sidebar.h"
#include "editor/script/graph_step_node.h"
#include "editor/script/graph_step_search.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_quick_open_dialog.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/graph_edit.h"
#include "scene/ui/label.h"
#include "scene/ui/split_container.h"
#include "systems/display/display_system.h"

namespace {

// How far a duplicate sits from the steps it copies, in graph units.
constexpr float DUPLICATE_OFFSET = 40;

} // namespace

ScriptEditorBase *GraphScriptEditor::create_editor(const Ref<Resource> &p_resource) {
	// The editor does not link the module, so the script is known by its class name.
	if (p_resource.is_valid() && p_resource->is_class("GraphScript")) {
		return memnew(GraphScriptEditor);
	}
	return nullptr;
}

void GraphScriptEditor::register_shortcuts() {
	ED_SHORTCUT("graph_script_editor/find", TTRC("Find Step..."), KeyModifierMask::CMD_OR_CTRL | Key::F);

	ED_SHORTCUT("graph_script_editor/find_next", TTRC("Find Next Step"), Key::F3);
	ED_SHORTCUT_OVERRIDE("graph_script_editor/find_next", "macos", KeyModifierMask::META | Key::G);

	ED_SHORTCUT("graph_script_editor/find_previous", TTRC("Find Previous Step"), KeyModifierMask::SHIFT | Key::F3);
	ED_SHORTCUT_OVERRIDE("graph_script_editor/find_previous", "macos", KeyModifierMask::META | KeyModifierMask::SHIFT | Key::G);

	ED_SHORTCUT("graph_script_editor/goto_step", TTRC("Go to Step..."), KeyModifierMask::CMD_OR_CTRL | Key::G);
	ED_SHORTCUT_OVERRIDE("graph_script_editor/goto_step", "macos", KeyModifierMask::CMD_OR_CTRL | Key::L);

	ED_SHORTCUT("graph_script_editor/toggle_bookmark", TTRC("Toggle Step Bookmark"), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::ALT | Key::B);

	ED_SHORTCUT("graph_script_editor/next_bookmark", TTRC("Go to Next Step Bookmark"), KeyModifierMask::CMD_OR_CTRL | Key::B);
	ED_SHORTCUT_OVERRIDE("graph_script_editor/next_bookmark", "macos", KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT | KeyModifierMask::ALT | Key::B);

	ED_SHORTCUT("graph_script_editor/previous_bookmark", TTRC("Go to Previous Step Bookmark"), KeyModifierMask::CMD_OR_CTRL | KeyModifierMask::SHIFT | Key::B);
}

void GraphScriptEditor::register_editor() {
	register_shortcuts();
	ScriptEditor::register_create_script_editor_function(create_editor);
}

String GraphScriptEditor::_get_snapshot() const {
	return edited_res->call("get_snapshot");
}

Dictionary GraphScriptEditor::_find_function() const {
	const Array functions = document.get("functions", Array());
	Dictionary first;
	for (const Variant &entry : functions) {
		const Dictionary candidate = entry;
		if (first.is_empty()) {
			first = candidate;
		}
		if (String(candidate.get("name", String())) == function) {
			return candidate;
		}
	}
	return first;
}

Dictionary GraphScriptEditor::_find_step(int p_step_id) const {
	const Array steps = _find_function().get("steps", Array());
	for (const Variant &entry : steps) {
		const Dictionary step = entry;
		if (int(step.get("id", -1)) == p_step_id) {
			return step;
		}
	}
	return Dictionary();
}

// The warnings of the open function that are about one step, by step id.
HashMap<int, PackedStringArray> GraphScriptEditor::_find_step_warnings() const {
	HashMap<int, PackedStringArray> found;
	const Array warnings = document.get("warnings", Array());
	for (const Variant &entry : warnings) {
		const Dictionary warning = entry;
		if (String(warning.get("function", String())) == function && int(warning.get("step", -1)) >= 0) {
			found[int(warning["step"])].push_back(warning["text"]);
		}
	}
	return found;
}

GraphStepNode *GraphScriptEditor::_find_node(int p_step_id) const {
	for (int i = 0; i < graph->get_child_count(); i++) {
		GraphStepNode *node = Object::cast_to<GraphStepNode>(graph->get_child(i));
		if (node && node->get_step_id() == p_step_id) {
			return node;
		}
	}
	return nullptr;
}

Array GraphScriptEditor::_get_steps() const {
	return _find_function().get("steps", Array());
}

Point2 GraphScriptEditor::_get_graph_position(const Point2 &p_local) const {
	return (graph->get_scroll_offset() + p_local) / graph->get_zoom();
}

Vector<int> GraphScriptEditor::_get_selected_ids() const {
	Vector<int> ids;
	for (int i = 0; i < graph->get_child_count(); i++) {
		GraphStepNode *node = Object::cast_to<GraphStepNode>(graph->get_child(i));
		if (node && node->is_selected()) {
			ids.push_back(node->get_step_id());
		}
	}
	return ids;
}

String GraphScriptEditor::_get_selected_payload() const {
	PackedStringArray ids;
	for (const int id : _get_selected_ids()) {
		ids.push_back(itos(id));
	}
	return edited_res->callv("get_payload", Array{ function, "[" + String(",").join(ids) + "]" });
}

Point2 GraphScriptEditor::_get_selection_top_left() const {
	Point2 top_left;
	bool first = true;
	for (int i = 0; i < graph->get_child_count(); i++) {
		GraphStepNode *node = Object::cast_to<GraphStepNode>(graph->get_child(i));
		if (!node || !node->is_selected()) {
			continue;
		}
		top_left = first ? node->get_position_offset() : top_left.min(node->get_position_offset());
		first = false;
	}
	return top_left;
}

void GraphScriptEditor::_report(Error p_error) {
	status->set_text(p_error == OK ? String() : vformat(TTR("Refused: %s."), error_names[p_error]));
}

Error GraphScriptEditor::_call_script(const String &p_method, const Array &p_args) {
	const Error error = Error(int(edited_res->callv(p_method, p_args)));
	_report(error);
	return error;
}

void GraphScriptEditor::_run_edit(const String &p_method, const Array &p_args) {
	const String before = _get_snapshot();
	_call_script(p_method, p_args);
	_record(before);
}

void GraphScriptEditor::_run_function_edit(const String &p_method, const Array &p_args) {
	Array args = { function };
	args.append_array(p_args);
	_run_edit(p_method, args);
}

// A refused edit leaves the script as it was, so only a changed document is worth an undo step.
void GraphScriptEditor::_record(const String &p_before) {
	if (_get_snapshot() == p_before) {
		return;
	}
	undo_stack.push_back(p_before);
	if (undo_stack.size() > MAX_UNDO) {
		undo_stack.remove_at(0);
	}
	redo_stack.clear();
	_update_history_buttons();
}

void GraphScriptEditor::_travel(Vector<String> &r_from, Vector<String> &r_to) {
	if (r_from.is_empty()) {
		return;
	}
	r_to.push_back(_get_snapshot());
	const String target = r_from[r_from.size() - 1];
	r_from.remove_at(r_from.size() - 1);
	_report(Error(int(edited_res->call("restore_snapshot", target))));
	_update_history_buttons();
}

void GraphScriptEditor::_undo() {
	_travel(undo_stack, redo_stack);
}

void GraphScriptEditor::_redo() {
	_travel(redo_stack, undo_stack);
}

void GraphScriptEditor::_update_history_buttons() {
	undo_button->set_disabled(undo_stack.is_empty());
	redo_button->set_disabled(redo_stack.is_empty());
}

void GraphScriptEditor::_on_script_changed() {
	version++;
	_queue_rebuild();
}

// The settings hold the names a graph checks, so the script compiles again and an error a new name fixes goes away.
void GraphScriptEditor::_on_settings_changed() {
	if (edited_res.is_null()) {
		return;
	}
	// A refusal is about an edit and not about the names, so it stays up.
	const bool shows_error = status->get_text() == String(_find_function().get("error", String()));
	edited_res->call("reload", true);
	if (shows_error) {
		status->set_text(String());
	}
	_queue_rebuild();
}

// Several calls make one edit and each one reports a change, so the canvas is drawn once after them.
void GraphScriptEditor::_queue_rebuild() {
	if (rebuild_queued) {
		return;
	}
	rebuild_queued = true;
	callable_mp(this, &GraphScriptEditor::_rebuild).call_deferred();
}

HashSet<int> GraphScriptEditor::_take_nodes_down() {
	HashSet<int> selected;
	for (int i = graph->get_child_count() - 1; i >= 0; i--) {
		GraphStepNode *node = Object::cast_to<GraphStepNode>(graph->get_child(i));
		if (!node) {
			continue;
		}
		if (node->is_selected()) {
			selected.insert(node->get_step_id());
		}
		// A queued free would keep the name, and the new node of the same step needs it.
		graph->remove_child(node);
		memdelete(node);
	}
	graph->clear_connections();
	return selected;
}

void GraphScriptEditor::_add_steps(const Array &p_steps, const Array &p_wires) {
	HashMap<int, HashSet<int>> wired;
	for (const Variant &entry : p_wires) {
		const Dictionary wire = entry;
		wired[int(wire["to_step"])].insert(int(wire["to_port"]));
	}
	HashMap<int, PackedStringArray> warnings = _find_step_warnings();
	const GraphStepNodeCalls calls = {
		callable_mp(this, &GraphScriptEditor::_on_parameter_edited),
		callable_mp(this, &GraphScriptEditor::_on_pins_requested),
		callable_mp(this, &GraphScriptEditor::_on_pick_requested),
	};
	for (const Variant &entry : p_steps) {
		const Dictionary step = entry;
		const int id = step["id"];
		graph->add_child(memnew(GraphStepNode(step, wired[id], warnings[id], calls)));
	}
}

void GraphScriptEditor::_add_wires(const Array &p_wires) {
	for (const Variant &entry : p_wires) {
		const Dictionary wire = entry;
		graph->connect_node(GraphStepNode::get_node_name(wire["from_step"]), wire["from_port"],
				GraphStepNode::get_node_name(wire["to_step"]), wire["to_port"]);
	}
}

void GraphScriptEditor::_restore_selection(const HashSet<int> &p_selected) {
	for (int i = 0; i < graph->get_child_count(); i++) {
		GraphStepNode *node = Object::cast_to<GraphStepNode>(graph->get_child(i));
		if (node && p_selected.has(node->get_step_id())) {
			node->set_selected(true);
		}
	}
}

void GraphScriptEditor::_rebuild() {
	rebuild_queued = false;
	const HashSet<int> selected = _take_nodes_down();
	document = JSON::parse_string(String(edited_res->call("get_document")));
	const Dictionary current = _find_function();
	function = current.get("name", String());
	sidebar->show_document(document, function);

	const Array wires = current.get("wires", Array());
	_add_steps(current.get("steps", Array()), wires);
	_add_wires(wires);
	_restore_selection(selected);
	_mark_bookmarks();

	// A refusal stays up until the next edit, and a function that does not compile says why.
	if (status->get_text().is_empty()) {
		status->set_text(current.get("error", String()));
	}
}

// Selects the step alone and puts it in the middle of the canvas.
void GraphScriptEditor::_reveal(int p_step_id) {
	GraphStepNode *node = _find_node(p_step_id);
	if (!node) {
		return;
	}
	cursor = p_step_id;
	graph->set_selected(node);
	graph->set_scroll_offset((node->get_position_offset() + node->get_size() / 2) * graph->get_zoom() - graph->get_size() / 2);
}

// The marks of steps the function lost go too, because a new step can take the same number.
void GraphScriptEditor::_mark_bookmarks() {
	HashSet<int> &marked = bookmarks[function];
	HashSet<int> kept;
	for (int i = 0; i < graph->get_child_count(); i++) {
		GraphStepNode *node = Object::cast_to<GraphStepNode>(graph->get_child(i));
		if (node && marked.has(node->get_step_id())) {
			node->set_bookmarked(true);
			kept.insert(node->get_step_id());
		}
	}
	marked = kept;
}

void GraphScriptEditor::_on_find(const String &p_text, bool p_forward) {
	const Vector<int> ids = GraphStepSearch::find(_get_steps(), p_text);
	if (ids.is_empty()) {
		find_bar->report(vformat(TTR("No step shows \"%s\"."), p_text.strip_edges()));
		return;
	}
	const int next = GraphStepSearch::get_next(ids, cursor, p_forward);
	_reveal(next);
	find_bar->report(vformat(TTR("Step %d. Match %d of %d."), next, ids.find(next) + 1, ids.size()));
}

void GraphScriptEditor::_on_go_to(const String &p_text) {
	const String number = p_text.strip_edges();
	if (!number.is_valid_int()) {
		find_bar->report(vformat(TTR("\"%s\" is not a step number."), number));
		return;
	}
	if (_find_step(number.to_int()).is_empty()) {
		find_bar->report(vformat(TTR("This function has no step %d."), number.to_int()));
		return;
	}
	_reveal(number.to_int());
	find_bar->report(vformat(TTR("Step %d."), number.to_int()));
}

// A step that is marked already is unmarked, and a mixed selection is all marked.
void GraphScriptEditor::_on_toggle_bookmark() {
	const Vector<int> selected = _get_selected_ids();
	if (selected.is_empty()) {
		find_bar->report(TTR("Select a step to bookmark first."));
		return;
	}
	HashSet<int> &marked = bookmarks[function];
	bool all_marked = true;
	for (const int id : selected) {
		all_marked = all_marked && marked.has(id);
	}
	for (const int id : selected) {
		if (all_marked) {
			marked.erase(id);
		} else {
			marked.insert(id);
		}
	}
	for (const int id : selected) {
		_find_node(id)->set_bookmarked(marked.has(id));
	}
	find_bar->report(vformat(TTR("Bookmarks in this function: %d."), int(marked.size())));
}

void GraphScriptEditor::_on_step_bookmark(bool p_forward) {
	const Vector<int> ids = GraphStepSearch::find_marked(_get_steps(), bookmarks[function]);
	if (ids.is_empty()) {
		find_bar->report(TTR("No bookmarks in this function."));
		return;
	}
	const int next = GraphStepSearch::get_next(ids, cursor, p_forward);
	_reveal(next);
	find_bar->report(vformat(TTR("Bookmark %d of %d."), ids.find(next) + 1, ids.size()));
}

void GraphScriptEditor::_run_find_action(FindAction p_action) {
	// A key with nothing typed yet has nothing to find, so it opens the bar.
	const String text = find_bar->get_find_text();
	switch (p_action) {
		case FIND:
			find_bar->open();
			break;
		case FIND_NEXT:
		case FIND_PREVIOUS:
			if (text.is_empty()) {
				find_bar->open();
			} else {
				_on_find(text, p_action == FIND_NEXT);
			}
			break;
		case GOTO_STEP:
			find_bar->open_goto();
			break;
		case TOGGLE_BOOKMARK:
			_on_toggle_bookmark();
			break;
		case NEXT_BOOKMARK:
		case PREVIOUS_BOOKMARK:
			_on_step_bookmark(p_action == NEXT_BOOKMARK);
			break;
		case FIND_ACTION_COUNT:
			break;
	}
}

void GraphScriptEditor::_on_function_picked(const String &p_function) {
	if (p_function == function) {
		return;
	}
	function = p_function;
	cursor = -1;
	_queue_rebuild();
}

void GraphScriptEditor::_on_parameter_edited(int p_step_id, const String &p_parameter, const String &p_text) {
	_run_function_edit("set_step_parameter", Array{ p_step_id, p_parameter, p_text });
}

void GraphScriptEditor::_on_pins_requested(int p_step_id, int p_count) {
	_run_function_edit("set_step_pins", Array{ p_step_id, p_count });
}

// A path comes from the project's files. Any other name comes from the list the script gives.
void GraphScriptEditor::_on_pick_requested(int p_step_id, const String &p_parameter, const Point2i &p_at) {
	const Callable on_picked = callable_mp(this, &GraphScriptEditor::_on_name_picked).bind(p_step_id, p_parameter);
	const Dictionary names = _find_step(p_step_id).get("names", Dictionary());
	if (String(names.get(p_parameter, String())) == "file") {
		EditorNode::get_singleton()->get_quick_open_dialog()->popup_dialog({ "Resource" }, on_picked);
		return;
	}
	name_list->show_names(edited_res->call("get_parameter_names", function, p_step_id, p_parameter), p_at, on_picked);
}

// A parameter holds the text of a value, so the name goes in quoted.
void GraphScriptEditor::_on_name_picked(const String &p_name, int p_step_id, const String &p_parameter) {
	String text;
	VariantWriter::write_to_string(p_name, text);
	_on_parameter_edited(p_step_id, p_parameter, text);
}

void GraphScriptEditor::_on_connection_request(const StringName &p_from, int p_from_port, const StringName &p_to, int p_to_port) {
	_run_function_edit("connect_steps", Array{ GraphStepNode::get_step_id_of(p_from), p_from_port, GraphStepNode::get_step_id_of(p_to), p_to_port });
}

void GraphScriptEditor::_on_disconnection_request(const StringName &p_from, int p_from_port, const StringName &p_to, int p_to_port) {
	_run_function_edit("disconnect_steps", Array{ GraphStepNode::get_step_id_of(p_from), p_from_port, GraphStepNode::get_step_id_of(p_to), p_to_port });
}

void GraphScriptEditor::_remove_steps(const Vector<int> &p_ids) {
	const String before = _get_snapshot();
	for (const int id : p_ids) {
		_call_script("remove_step", Array{ function, id });
	}
	_record(before);
}

void GraphScriptEditor::_on_delete_nodes_request(const Array &p_nodes) {
	Vector<int> ids;
	for (const Variant &name : p_nodes) {
		ids.push_back(GraphStepNode::get_step_id_of(name));
	}
	_remove_steps(ids);
}

// A drag moves every selected step, and arranging moves them all, so each step that is not where the
// document has it is sent in one edit.
void GraphScriptEditor::_on_end_node_move() {
	const String before = _get_snapshot();
	for (int i = 0; i < graph->get_child_count(); i++) {
		GraphStepNode *node = Object::cast_to<GraphStepNode>(graph->get_child(i));
		if (!node) {
			continue;
		}
		const Dictionary step = _find_step(node->get_step_id());
		const Point2 at = node->get_position_offset().round();
		if (at != Point2(step.get("x", 0.0f), step.get("y", 0.0f))) {
			_call_script("move_step", Array{ function, node->get_step_id(), at.x, at.y });
		}
	}
	_record(before);
}

void GraphScriptEditor::_open_palette(const Point2 &p_local, const PendingStep &p_pending) {
	pending = p_pending;
	pending.position = _get_graph_position(p_local);
	GraphPaletteFilter filter;
	if (pending.step >= 0) {
		const Array ports = _find_step(pending.step).get(pending.from_output ? "outputs" : "inputs", Array());
		const Dictionary port = ports[pending.port];
		filter.side = pending.from_output ? "output" : "input";
		filter.type = port["type"];
		filter.sort = port["sort"];
	}
	palette->show_for(edited_res, filter, Point2i(graph->get_screen_position() + p_local));
}

void GraphScriptEditor::_on_popup_request(const Point2 &p_local) {
	_open_palette(p_local, PendingStep());
}

void GraphScriptEditor::_on_add_pressed() {
	_open_palette(graph->get_size() / 2, PendingStep());
}

void GraphScriptEditor::_on_connection_to_empty(const StringName &p_from, int p_from_port, const Point2 &p_release) {
	PendingStep dragged;
	dragged.step = GraphStepNode::get_step_id_of(p_from);
	dragged.port = p_from_port;
	dragged.from_output = true;
	_open_palette(p_release, dragged);
}

void GraphScriptEditor::_on_connection_from_empty(const StringName &p_to, int p_to_port, const Point2 &p_release) {
	PendingStep dragged;
	dragged.step = GraphStepNode::get_step_id_of(p_to);
	dragged.port = p_to_port;
	_open_palette(p_release, dragged);
}

void GraphScriptEditor::_on_palette_picked(const Dictionary &p_entry) {
	const String before = _get_snapshot();
	const int id = edited_res->call("get_valid_step_id", function);
	if (_call_script("add_step", Array{ function, id, p_entry["kind"] }) != OK) {
		return;
	}
	const Dictionary parameters = p_entry["parameters"];
	for (const Variant &name : parameters.keys()) {
		_call_script("set_step_parameter", Array{ function, id, name, parameters[name] });
	}
	_call_script("move_step", Array{ function, id, Math::round(pending.position.x), Math::round(pending.position.y) });
	_join_added(id, p_entry);
	_record(before);
}

// The first port of the new step that carries the same sort of wire takes the dragged wire.
void GraphScriptEditor::_join_added(int p_step_id, const Dictionary &p_entry) {
	if (pending.step < 0) {
		return;
	}
	const Array dragged_ports = _find_step(pending.step).get(pending.from_output ? "outputs" : "inputs", Array());
	const String sort = Dictionary(dragged_ports[pending.port]).get("sort", String());
	const Array ports = p_entry[pending.from_output ? "inputs" : "outputs"];
	for (int i = 0; i < ports.size(); i++) {
		if (String(Dictionary(ports[i]).get("sort", String())) != sort) {
			continue;
		}
		const Array wire = pending.from_output
				? Array{ function, pending.step, pending.port, p_step_id, i }
				: Array{ function, p_step_id, i, pending.step, pending.port };
		if (_call_script("connect_steps", wire) == OK) {
			return;
		}
	}
}

void GraphScriptEditor::_paste_payload(const String &p_payload, const Point2 &p_at) {
	if (p_payload.is_empty()) {
		return;
	}
	const String before = _get_snapshot();
	// A pasted variable or signal that already exists is reused, as it is the same script in most pastes.
	const Dictionary result = JSON::parse_string(String(edited_res->callv("paste_payload",
			Array{ function, p_payload, Math::round(p_at.x), Math::round(p_at.y), "reuse" })));
	_report(Error(int(result.get("error", int(ERR_INVALID_DATA)))));
	_record(before);
}

void GraphScriptEditor::_on_copy_request() {
	const String payload = _get_selected_payload();
	if (!payload.is_empty()) {
		DisplaySystem::get_singleton()->clipboard_set(payload);
	}
}

void GraphScriptEditor::_on_cut_request() {
	_on_copy_request();
	_remove_steps(_get_selected_ids());
}

void GraphScriptEditor::_on_paste_request() {
	_paste_payload(DisplaySystem::get_singleton()->clipboard_get(), _get_graph_position(graph->get_size() / 2));
}

void GraphScriptEditor::_on_duplicate_request() {
	_paste_payload(_get_selected_payload(), _get_selection_top_left() + Point2(DUPLICATE_OFFSET, DUPLICATE_OFFSET));
}

void GraphScriptEditor::_notification(int p_what) {
	if (p_what == NOTIFICATION_THEME_CHANGED) {
		status->add_theme_color_override(SNAME("font_color"), get_theme_color(SNAME("error_color"), EditorStringName(Editor)));
	}
}

void GraphScriptEditor::shortcut_input(const Ref<InputEvent> &p_event) {
	if (!is_visible_in_stage() || !p_event->is_pressed() || p_event->is_echo()) {
		return;
	}
	const Control *focus_owner = get_viewport()->gui_get_focus_owner();
	if (!focus_owner || !(this == focus_owner || is_ancestor_of(focus_owner))) {
		return;
	}
	static const char *const names[FIND_ACTION_COUNT] = {
		"graph_script_editor/find",
		"graph_script_editor/find_next",
		"graph_script_editor/find_previous",
		"graph_script_editor/goto_step",
		"graph_script_editor/toggle_bookmark",
		"graph_script_editor/next_bookmark",
		"graph_script_editor/previous_bookmark",
	};
	for (int i = 0; i < FIND_ACTION_COUNT; i++) {
		if (ED_IS_SHORTCUT(names[i], p_event)) {
			_run_find_action(FindAction(i));
			accept_event();
			return;
		}
	}
}

void GraphScriptEditor::ensure_focus() {
	graph->grab_focus();
}

void GraphScriptEditor::set_edited_resource(const Ref<Resource> &p_res) {
	ERR_FAIL_COND(p_res.is_null());
	edited_res = p_res;
	edited_res->connect_changed(callable_mp(this, &GraphScriptEditor::_on_script_changed));
	// The icons of the sidebar come from the editor theme, which only a node in the tree has.
	_queue_rebuild();
}

// A graph has no source text to copy, so the file is read again and the script takes its state.
// The undo list keeps the state from before, so a reload can be taken back.
void GraphScriptEditor::reload_from_file() {
	const Ref<Resource> disk = ResourceLoader::load(edited_res->get_path(), edited_res->get_class(), ResourceFormatLoader::CACHE_MODE_IGNORE);
	ERR_FAIL_COND(disk.is_null());
	const String before = _get_snapshot();
	_report(Error(int(edited_res->call("restore_snapshot", disk->call("get_snapshot")))));
	_record(before);
	tag_saved_version();
}

void GraphScriptEditor::tag_saved_version() {
	ScriptEditorBase::tag_saved_version();
	saved_version = version;
}

GraphScriptEditor::GraphScriptEditor() {
	// The Find button opens the bar, so the bar is made first and takes its place under the canvas.
	GraphFindBar::Handlers find_handlers;
	find_handlers.find = callable_mp(this, &GraphScriptEditor::_on_find);
	find_handlers.go_to = callable_mp(this, &GraphScriptEditor::_on_go_to);
	find_handlers.toggle_bookmark = callable_mp(this, &GraphScriptEditor::_on_toggle_bookmark);
	find_handlers.step_bookmark = callable_mp(this, &GraphScriptEditor::_on_step_bookmark);
	find_bar = memnew(GraphFindBar(find_handlers));

	HBoxContainer *bar = memnew(HBoxContainer);
	add_child(bar);

	Button *add = memnew(Button);
	add->set_text(TTR("Add step"));
	add->connect(SceneStringName(pressed), callable_mp(this, &GraphScriptEditor::_on_add_pressed));
	bar->add_child(add);

	undo_button = memnew(Button);
	undo_button->set_text(TTR("Undo"));
	undo_button->set_disabled(true);
	undo_button->connect(SceneStringName(pressed), callable_mp(this, &GraphScriptEditor::_undo));
	bar->add_child(undo_button);

	redo_button = memnew(Button);
	redo_button->set_text(TTR("Redo"));
	redo_button->set_disabled(true);
	redo_button->connect(SceneStringName(pressed), callable_mp(this, &GraphScriptEditor::_redo));
	bar->add_child(redo_button);

	Button *find = memnew(Button);
	find->set_text(TTR("Find"));
	find->set_tooltip_text(TTR("Find a step by name, go to one by number or walk the bookmarks"));
	find->connect(SceneStringName(pressed), callable_mp(find_bar, &GraphFindBar::open));
	bar->add_child(find);

	status = memnew(Label);
	status->set_h_size_flags(SIZE_EXPAND_FILL);
	status->set_clip_text(true);
	bar->add_child(status);

	HSplitContainer *split = memnew(HSplitContainer);
	split->set_v_size_flags(SIZE_EXPAND_FILL);
	add_child(split);

	sidebar = memnew(GraphScriptSidebar(callable_mp(this, &GraphScriptEditor::_run_edit), callable_mp(this, &GraphScriptEditor::_on_function_picked)));
	sidebar->set_custom_minimum_size(Size2(300, 0) * EDSCALE);
	split->add_child(sidebar);

	graph = memnew(GraphEdit);
	graph->set_h_size_flags(SIZE_EXPAND_FILL);
	graph->set_right_disconnects(true);
	graph->connect(SNAME("connection_request"), callable_mp(this, &GraphScriptEditor::_on_connection_request));
	graph->connect(SNAME("disconnection_request"), callable_mp(this, &GraphScriptEditor::_on_disconnection_request));
	graph->connect(SNAME("connection_to_empty"), callable_mp(this, &GraphScriptEditor::_on_connection_to_empty));
	graph->connect(SNAME("connection_from_empty"), callable_mp(this, &GraphScriptEditor::_on_connection_from_empty));
	graph->connect(SNAME("delete_nodes_request"), callable_mp(this, &GraphScriptEditor::_on_delete_nodes_request));
	graph->connect(SNAME("end_node_move"), callable_mp(this, &GraphScriptEditor::_on_end_node_move));
	graph->connect(SNAME("popup_request"), callable_mp(this, &GraphScriptEditor::_on_popup_request));
	graph->connect(SNAME("copy_nodes_request"), callable_mp(this, &GraphScriptEditor::_on_copy_request));
	graph->connect(SNAME("cut_nodes_request"), callable_mp(this, &GraphScriptEditor::_on_cut_request));
	graph->connect(SNAME("paste_nodes_request"), callable_mp(this, &GraphScriptEditor::_on_paste_request));
	graph->connect(SNAME("duplicate_nodes_request"), callable_mp(this, &GraphScriptEditor::_on_duplicate_request));
	split->add_child(graph);

	add_child(find_bar);

	palette = memnew(GraphPalette(callable_mp(this, &GraphScriptEditor::_on_palette_picked)));
	add_child(palette);
	name_list = memnew(GraphNameList);
	add_child(name_list);
	ProjectSettings::get_singleton()->connect(SNAME("settings_changed"), callable_mp(this, &GraphScriptEditor::_on_settings_changed));
	set_shortcut_input_enabled(true);
}
