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

ScriptEditorBase *GraphScriptEditor::create_editor(const Ref<Resource> &in_resource) {
	// The editor does not link the module, so the script is known by its class name.
	if (in_resource.is_valid() && in_resource->is_class("GraphScript")) {
		return heap_new(GraphScriptEditor);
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

Dictionary GraphScriptEditor::_find_step(int in_step_id) const {
	const Array steps = _find_function().get("steps", Array());
	for (const Variant &entry : steps) {
		const Dictionary step = entry;
		if (int(step.get("id", -1)) == in_step_id) {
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

GraphStepNode *GraphScriptEditor::_find_node(int in_step_id) const {
	for (int i = 0; i < graph->get_child_count(); i++) {
		GraphStepNode *node = Object::cast_to<GraphStepNode>(graph->get_child(i));
		if (node && node->get_step_id() == in_step_id) {
			return node;
		}
	}
	return nullptr;
}

Array GraphScriptEditor::_get_steps() const {
	return _find_function().get("steps", Array());
}

Point2 GraphScriptEditor::_get_graph_position(const Point2 &in_local) const {
	return (graph->get_scroll_offset() + in_local) / graph->get_zoom();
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

void GraphScriptEditor::_report(Error in_error_arg) {
	status->set_text(in_error_arg == OK ? String() : vformat(TTR("Refused: %s."), error_names[in_error_arg]));
}

Error GraphScriptEditor::_call_script(const String &in_method, const Array &in_args) {
	const Error error = Error(int(edited_res->callv(in_method, in_args)));
	_report(error);
	return error;
}

void GraphScriptEditor::_run_edit(const String &in_method, const Array &in_args) {
	const String before = _get_snapshot();
	_call_script(in_method, in_args);
	_record(before);
}

void GraphScriptEditor::_run_function_edit(const String &in_method, const Array &in_args) {
	Array args = { function };
	args.append_array(in_args);
	_run_edit(in_method, args);
}

// A refused edit leaves the script as it was, so only a changed document is worth an undo step.
void GraphScriptEditor::_record(const String &in_before) {
	if (_get_snapshot() == in_before) {
		return;
	}
	undo_stack.push_back(in_before);
	if (undo_stack.size() > MAX_UNDO) {
		undo_stack.remove_at(0);
	}
	redo_stack.clear();
	_update_history_buttons();
}

void GraphScriptEditor::_travel(Vector<String> &out_from, Vector<String> &out_to) {
	if (out_from.is_empty()) {
		return;
	}
	out_to.push_back(_get_snapshot());
	const String target = out_from[out_from.size() - 1];
	out_from.remove_at(out_from.size() - 1);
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
	member_callable(this, &GraphScriptEditor::_rebuild).call_deferred();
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
		heap_delete(node);
	}
	graph->clear_connections();
	return selected;
}

void GraphScriptEditor::_add_steps(const Array &in_steps, const Array &in_wires) {
	HashMap<int, HashSet<int>> wired;
	for (const Variant &entry : in_wires) {
		const Dictionary wire = entry;
		wired[int(wire["to_step"])].insert(int(wire["to_port"]));
	}
	HashMap<int, PackedStringArray> warnings = _find_step_warnings();
	const GraphStepNodeCalls calls = {
		member_callable(this, &GraphScriptEditor::_on_parameter_edited),
		member_callable(this, &GraphScriptEditor::_on_pins_requested),
		member_callable(this, &GraphScriptEditor::_on_pick_requested),
	};
	for (const Variant &entry : in_steps) {
		const Dictionary step = entry;
		const int id = step["id"];
		graph->add_child(heap_new(GraphStepNode(step, wired[id], warnings[id], calls)));
	}
}

void GraphScriptEditor::_add_wires(const Array &in_wires) {
	for (const Variant &entry : in_wires) {
		const Dictionary wire = entry;
		graph->connect_node(GraphStepNode::get_node_name(wire["from_step"]), wire["from_port"],
				GraphStepNode::get_node_name(wire["to_step"]), wire["to_port"]);
	}
}

void GraphScriptEditor::_restore_selection(const HashSet<int> &in_selected) {
	for (int i = 0; i < graph->get_child_count(); i++) {
		GraphStepNode *node = Object::cast_to<GraphStepNode>(graph->get_child(i));
		if (node && in_selected.has(node->get_step_id())) {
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
void GraphScriptEditor::_reveal(int in_step_id) {
	GraphStepNode *node = _find_node(in_step_id);
	if (!node) {
		return;
	}
	cursor = in_step_id;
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

void GraphScriptEditor::_on_find(const String &in_text, bool in_forward) {
	const Vector<int> ids = GraphStepSearch::find(_get_steps(), in_text);
	if (ids.is_empty()) {
		find_bar->report(vformat(TTR("No step shows \"%s\"."), in_text.strip_edges()));
		return;
	}
	const int next = GraphStepSearch::get_next(ids, cursor, in_forward);
	_reveal(next);
	find_bar->report(vformat(TTR("Step %d. Match %d of %d."), next, ids.find(next) + 1, ids.size()));
}

void GraphScriptEditor::_on_go_to(const String &in_text) {
	const String number = in_text.strip_edges();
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

void GraphScriptEditor::_on_step_bookmark(bool in_forward) {
	const Vector<int> ids = GraphStepSearch::find_marked(_get_steps(), bookmarks[function]);
	if (ids.is_empty()) {
		find_bar->report(TTR("No bookmarks in this function."));
		return;
	}
	const int next = GraphStepSearch::get_next(ids, cursor, in_forward);
	_reveal(next);
	find_bar->report(vformat(TTR("Bookmark %d of %d."), ids.find(next) + 1, ids.size()));
}

void GraphScriptEditor::_run_find_action(FindAction in_action_arg) {
	// A key with nothing typed yet has nothing to find, so it opens the bar.
	const String text = find_bar->get_find_text();
	switch (in_action_arg) {
		case FIND:
			find_bar->open();
			break;
		case FIND_NEXT:
		case FIND_PREVIOUS:
			if (text.is_empty()) {
				find_bar->open();
			} else {
				_on_find(text, in_action_arg == FIND_NEXT);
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
			_on_step_bookmark(in_action_arg == NEXT_BOOKMARK);
			break;
		case FIND_ACTION_COUNT:
			break;
	}
}

void GraphScriptEditor::_on_function_picked(const String &in_function) {
	if (in_function == function) {
		return;
	}
	function = in_function;
	cursor = -1;
	_queue_rebuild();
}

void GraphScriptEditor::_on_parameter_edited(int in_step_id, const String &in_parameter, const String &in_text) {
	_run_function_edit("set_step_parameter", Array{ in_step_id, in_parameter, in_text });
}

void GraphScriptEditor::_on_pins_requested(int in_step_id, int in_count) {
	_run_function_edit("set_step_pins", Array{ in_step_id, in_count });
}

// A path comes from the project's files. Any other name comes from the list the script gives.
void GraphScriptEditor::_on_pick_requested(int in_step_id, const String &in_parameter, const Point2i &in_at) {
	const Callable on_picked = member_callable(this, &GraphScriptEditor::_on_name_picked).bind(in_step_id, in_parameter);
	const Dictionary names = _find_step(in_step_id).get("names", Dictionary());
	if (String(names.get(in_parameter, String())) == "file") {
		EditorNode::get_singleton()->get_quick_open_dialog()->popup_dialog({ "Resource" }, on_picked);
		return;
	}
	name_list->show_names(edited_res->call("get_parameter_names", function, in_step_id, in_parameter), in_at, on_picked);
}

// A parameter holds the text of a value, so the name goes in quoted.
void GraphScriptEditor::_on_name_picked(const String &in_name_arg, int in_step_id, const String &in_parameter) {
	String text;
	VariantWriter::write_to_string(in_name_arg, text);
	_on_parameter_edited(in_step_id, in_parameter, text);
}

void GraphScriptEditor::_on_connection_request(const StringName &in_from, int in_from_port, const StringName &in_to, int in_to_port) {
	_run_function_edit("connect_steps", Array{ GraphStepNode::get_step_id_of(in_from), in_from_port, GraphStepNode::get_step_id_of(in_to), in_to_port });
}

void GraphScriptEditor::_on_disconnection_request(const StringName &in_from, int in_from_port, const StringName &in_to, int in_to_port) {
	_run_function_edit("disconnect_steps", Array{ GraphStepNode::get_step_id_of(in_from), in_from_port, GraphStepNode::get_step_id_of(in_to), in_to_port });
}

void GraphScriptEditor::_remove_steps(const Vector<int> &in_ids) {
	const String before = _get_snapshot();
	for (const int id : in_ids) {
		_call_script("remove_step", Array{ function, id });
	}
	_record(before);
}

void GraphScriptEditor::_on_delete_nodes_request(const Array &in_nodes) {
	Vector<int> ids;
	for (const Variant &name : in_nodes) {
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

void GraphScriptEditor::_open_palette(const Point2 &in_local, const PendingStep &in_pending) {
	pending = in_pending;
	pending.position = _get_graph_position(in_local);
	GraphPaletteFilter filter;
	if (pending.step >= 0) {
		const Array ports = _find_step(pending.step).get(pending.from_output ? "outputs" : "inputs", Array());
		const Dictionary port = ports[pending.port];
		filter.side = pending.from_output ? "output" : "input";
		filter.type = port["type"];
		filter.sort = port["sort"];
	}
	palette->show_for(edited_res, filter, Point2i(graph->get_screen_position() + in_local));
}

void GraphScriptEditor::_on_popup_request(const Point2 &in_local) {
	_open_palette(in_local, PendingStep());
}

void GraphScriptEditor::_on_add_pressed() {
	_open_palette(graph->get_size() / 2, PendingStep());
}

void GraphScriptEditor::_on_connection_to_empty(const StringName &in_from, int in_from_port, const Point2 &in_release) {
	PendingStep dragged;
	dragged.step = GraphStepNode::get_step_id_of(in_from);
	dragged.port = in_from_port;
	dragged.from_output = true;
	_open_palette(in_release, dragged);
}

void GraphScriptEditor::_on_connection_from_empty(const StringName &in_to, int in_to_port, const Point2 &in_release) {
	PendingStep dragged;
	dragged.step = GraphStepNode::get_step_id_of(in_to);
	dragged.port = in_to_port;
	_open_palette(in_release, dragged);
}

void GraphScriptEditor::_on_palette_picked(const Dictionary &in_entry) {
	const String before = _get_snapshot();
	const int id = edited_res->call("get_valid_step_id", function);
	if (_call_script("add_step", Array{ function, id, in_entry["kind"] }) != OK) {
		return;
	}
	const Dictionary parameters = in_entry["parameters"];
	for (const Variant &name : parameters.keys()) {
		_call_script("set_step_parameter", Array{ function, id, name, parameters[name] });
	}
	_call_script("move_step", Array{ function, id, Math::round(pending.position.x), Math::round(pending.position.y) });
	_join_added(id, in_entry);
	_record(before);
}

// The first port of the new step that carries the same sort of wire takes the dragged wire.
void GraphScriptEditor::_join_added(int in_step_id, const Dictionary &in_entry) {
	if (pending.step < 0) {
		return;
	}
	const Array dragged_ports = _find_step(pending.step).get(pending.from_output ? "outputs" : "inputs", Array());
	const String sort = Dictionary(dragged_ports[pending.port]).get("sort", String());
	const Array ports = in_entry[pending.from_output ? "inputs" : "outputs"];
	for (int i = 0; i < ports.size(); i++) {
		if (String(Dictionary(ports[i]).get("sort", String())) != sort) {
			continue;
		}
		const Array wire = pending.from_output
				? Array{ function, pending.step, pending.port, in_step_id, i }
				: Array{ function, in_step_id, i, pending.step, pending.port };
		if (_call_script("connect_steps", wire) == OK) {
			return;
		}
	}
}

void GraphScriptEditor::_paste_payload(const String &in_payload, const Point2 &in_at) {
	if (in_payload.is_empty()) {
		return;
	}
	const String before = _get_snapshot();
	// A pasted variable or signal that already exists is reused, as it is the same script in most pastes.
	const Dictionary result = JSON::parse_string(String(edited_res->callv("paste_payload",
			Array{ function, in_payload, Math::round(in_at.x), Math::round(in_at.y), "reuse" })));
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

void GraphScriptEditor::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		status->add_theme_color_override(CACHED_NAME("font_color"), get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor)));
	}
}

void GraphScriptEditor::shortcut_input(const Ref<InputEvent> &in_event) {
	if (!is_visible_in_stage() || !in_event->is_pressed() || in_event->is_echo()) {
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
		if (ED_IS_SHORTCUT(names[i], in_event)) {
			_run_find_action(FindAction(i));
			accept_event();
			return;
		}
	}
}

void GraphScriptEditor::ensure_focus() {
	graph->grab_focus();
}

void GraphScriptEditor::set_edited_resource(const Ref<Resource> &in_res) {
	RETURN_IF(in_res.is_null());
	edited_res = in_res;
	edited_res->connect_changed(member_callable(this, &GraphScriptEditor::_on_script_changed));
	// The icons of the sidebar come from the editor theme, which only a node in the tree has.
	_queue_rebuild();
}

// A graph has no source text to copy, so the file is read again and the script takes its state.
// The undo list keeps the state from before, so a reload can be taken back.
void GraphScriptEditor::reload_from_file() {
	const Ref<Resource> disk = ResourceLoader::load(edited_res->get_path(), edited_res->get_class(), ResourceFormatLoader::CACHE_MODE_IGNORE);
	RETURN_IF(disk.is_null());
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
	find_handlers.find = member_callable(this, &GraphScriptEditor::_on_find);
	find_handlers.go_to = member_callable(this, &GraphScriptEditor::_on_go_to);
	find_handlers.toggle_bookmark = member_callable(this, &GraphScriptEditor::_on_toggle_bookmark);
	find_handlers.step_bookmark = member_callable(this, &GraphScriptEditor::_on_step_bookmark);
	find_bar = heap_new(GraphFindBar(find_handlers));

	HBoxContainer *bar = heap_new(HBoxContainer);
	add_child(bar);

	Button *add = heap_new(Button);
	add->set_text(TTR("Add step"));
	add->connect(SCENE_NAME(pressed), member_callable(this, &GraphScriptEditor::_on_add_pressed));
	bar->add_child(add);

	undo_button = heap_new(Button);
	undo_button->set_text(TTR("Undo"));
	undo_button->set_disabled(true);
	undo_button->connect(SCENE_NAME(pressed), member_callable(this, &GraphScriptEditor::_undo));
	bar->add_child(undo_button);

	redo_button = heap_new(Button);
	redo_button->set_text(TTR("Redo"));
	redo_button->set_disabled(true);
	redo_button->connect(SCENE_NAME(pressed), member_callable(this, &GraphScriptEditor::_redo));
	bar->add_child(redo_button);

	Button *find = heap_new(Button);
	find->set_text(TTR("Find"));
	find->set_tooltip_text(TTR("Find a step by name, go to one by number or walk the bookmarks"));
	find->connect(SCENE_NAME(pressed), member_callable(find_bar, &GraphFindBar::open));
	bar->add_child(find);

	status = heap_new(Label);
	status->set_h_size_flags(SIZE_EXPAND_FILL);
	status->set_clip_text(true);
	bar->add_child(status);

	HSplitContainer *split = heap_new(HSplitContainer);
	split->set_v_size_flags(SIZE_EXPAND_FILL);
	add_child(split);

	sidebar = heap_new(GraphScriptSidebar(member_callable(this, &GraphScriptEditor::_run_edit), member_callable(this, &GraphScriptEditor::_on_function_picked)));
	sidebar->set_custom_minimum_size(Size2(300, 0) * EDSCALE);
	split->add_child(sidebar);

	graph = heap_new(GraphEdit);
	graph->set_h_size_flags(SIZE_EXPAND_FILL);
	graph->set_right_disconnects(true);
	graph->connect(CACHED_NAME("connection_request"), member_callable(this, &GraphScriptEditor::_on_connection_request));
	graph->connect(CACHED_NAME("disconnection_request"), member_callable(this, &GraphScriptEditor::_on_disconnection_request));
	graph->connect(CACHED_NAME("connection_to_empty"), member_callable(this, &GraphScriptEditor::_on_connection_to_empty));
	graph->connect(CACHED_NAME("connection_from_empty"), member_callable(this, &GraphScriptEditor::_on_connection_from_empty));
	graph->connect(CACHED_NAME("delete_nodes_request"), member_callable(this, &GraphScriptEditor::_on_delete_nodes_request));
	graph->connect(CACHED_NAME("end_node_move"), member_callable(this, &GraphScriptEditor::_on_end_node_move));
	graph->connect(CACHED_NAME("popup_request"), member_callable(this, &GraphScriptEditor::_on_popup_request));
	graph->connect(CACHED_NAME("copy_nodes_request"), member_callable(this, &GraphScriptEditor::_on_copy_request));
	graph->connect(CACHED_NAME("cut_nodes_request"), member_callable(this, &GraphScriptEditor::_on_cut_request));
	graph->connect(CACHED_NAME("paste_nodes_request"), member_callable(this, &GraphScriptEditor::_on_paste_request));
	graph->connect(CACHED_NAME("duplicate_nodes_request"), member_callable(this, &GraphScriptEditor::_on_duplicate_request));
	split->add_child(graph);

	add_child(find_bar);

	palette = heap_new(GraphPalette(member_callable(this, &GraphScriptEditor::_on_palette_picked)));
	add_child(palette);
	name_list = heap_new(GraphNameList);
	add_child(name_list);
	ProjectSettings::get_singleton()->connect(CACHED_NAME("settings_changed"), member_callable(this, &GraphScriptEditor::_on_settings_changed));
	set_shortcut_input_enabled(true);
}
