/**************************************************************************/
/*  graph_script_editor.cpp                                               */

#include "graph_script_editor.h"

#include "core/error/error_list.h"
#include "core/io/json.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "editor/editor_string_names.h"
#include "editor/script/graph_palette.h"
#include "editor/script/graph_script_sidebar.h"
#include "editor/script/graph_step_node.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/themes/editor_scale.h"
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

void GraphScriptEditor::register_editor() {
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
	for (const Variant &entry : in_steps) {
		const Dictionary step = entry;
		graph->add_child(heap_new(GraphStepNode(step, wired[int(step["id"])],
				member_callable(this, &GraphScriptEditor::_on_parameter_edited),
				member_callable(this, &GraphScriptEditor::_on_pins_requested))));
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

	// A refusal stays up until the next edit, and a function that does not compile says why.
	if (status->get_text().is_empty()) {
		status->set_text(current.get("error", String()));
	}
}

void GraphScriptEditor::_on_function_picked(const String &in_function) {
	if (in_function == function) {
		return;
	}
	function = in_function;
	_queue_rebuild();
}

void GraphScriptEditor::_on_parameter_edited(int in_step_id, const String &in_parameter, const String &in_text) {
	_run_function_edit("set_step_parameter", Array{ in_step_id, in_parameter, in_text });
}

void GraphScriptEditor::_on_pins_requested(int in_step_id, int in_count) {
	_run_function_edit("set_step_pins", Array{ in_step_id, in_count });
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

	palette = heap_new(GraphPalette(member_callable(this, &GraphScriptEditor::_on_palette_picked)));
	add_child(palette);
}
