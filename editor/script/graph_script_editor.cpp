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
#include "editor/script/graph_open_scripts.h"
#include "editor/script/graph_palette.h"
#include "editor/script/graph_script_sidebar.h"
#include "editor/script/graph_step_node.h"
#include "editor/script/graph_step_search.h"
#include "editor/script/script_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_quick_open_dialog.h"
#include "editor/widgets/editor_toolbar_group.h"
#include "editor/widgets/tool_dock.h"
#include "scene/resources/style_box_flat.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/flow_container.h" // IWYU pragma: keep. `ToolDock::get_flow` passes one as a `Control`.
#include "scene/ui/graph_edit.h"
#include "scene/ui/item_list.h"
#include "scene/ui/label.h"
#include "scene/ui/separator.h"
#include "scene/ui/split_container.h"
#include "scene/ui/tab_bar.h"
#include "systems/display/display_system.h"

namespace {

// How far a duplicate sits from the steps it copies, in graph units.
constexpr float DUPLICATE_OFFSET = 40;

// The least room between two steps, in graph units.
constexpr float STEP_GAP = 40;

// The free spot nearest a step's own, beside, above or below a step already placed. The spot to the right
// of the step that reaches furthest right is always free, so a spot is always found.
// shortcut: cubic in the number of steps on one spot, fine for hand-built graphs; use a grid if a
// generated graph piles hundreds of steps together.
Point2 _find_free_spot(const Rect2 &p_step, const LocalVector<Rect2> &p_placed) {
	const auto is_free = [&](const Point2 &p_at) {
		// Half a unit short of the gap, so a spot one gap away stays free after it is rounded.
		const Rect2 room = Rect2(p_at, p_step.size).grow(STEP_GAP - 0.5f);
		for (const Rect2 &placed : p_placed) {
			if (room.intersects(placed)) {
				return false;
			}
		}
		return true;
	};
	if (is_free(p_step.position)) {
		return p_step.position;
	}
	Point2 best;
	real_t best_distance = Math::INF;
	for (const Rect2 &placed : p_placed) {
		const Point2 spots[] = {
			Point2(placed.position.x - STEP_GAP - p_step.size.x, p_step.position.y),
			Point2(placed.get_end().x + STEP_GAP, p_step.position.y),
			Point2(p_step.position.x, placed.position.y - STEP_GAP - p_step.size.y),
			Point2(p_step.position.x, placed.get_end().y + STEP_GAP),
		};
		for (const Point2 &spot : spots) {
			const real_t distance = spot.distance_squared_to(p_step.position);
			if (distance < best_distance && is_free(spot)) {
				best = spot;
				best_distance = distance;
			}
		}
	}
	return best;
}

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

// The status takes a line under the toolbar only while it has something to say.
void GraphScriptEditor::_show_status(const String &p_text) {
	status->set_text(p_text);
	status->set_visible(!p_text.is_empty());
}

void GraphScriptEditor::_report(Error p_error) {
	_show_status(p_error == OK ? String() : vformat(TTR("Refused: %s."), error_names[p_error]));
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

// The sidebar does not expand, so the split offset is its width. Every Graph tab reads this one width, so a drag holds when another graph opens.
void GraphScriptEditor::_on_sidebar_dragged(int p_offset) {
	EditorSettings::get_singleton()->set_project_metadata("graph_script", "sidebar_width", int(p_offset / EDSCALE));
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
		_show_status(String());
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
	_fill_function_tabs();
	_fill_problems();
	_update_open_scripts();

	const Array wires = current.get("wires", Array());
	_add_steps(current.get("steps", Array()), wires);
	_add_wires(wires);
	_restore_selection(selected);
	_spread_steps();
	_frame_steps();
	_mark_bookmarks();

	// A refusal stays up until the next edit, and a function that does not compile says why.
	if (status->get_text().is_empty()) {
		_show_status(current.get("error", String()));
	}
}

// A function opens with its top-left step a margin in from the canvas's corner, so no step starts on the edge.
// An empty function frames the origin. It waits for the steps to be drawn and for the canvas to have both sides,
// because a canvas with no height clamps the view to its top.
void GraphScriptEditor::_frame_steps() {
	const Size2 size = graph->get_size();
	if (!frame_pending || rebuild_queued || edited_res.is_null() || size.x <= 0 || size.y <= 0) {
		return;
	}
	Vector2 top_left(Math::INF, Math::INF);
	for (int i = 0; i < graph->get_child_count(); i++) {
		if (const GraphStepNode *node = Object::cast_to<GraphStepNode>(graph->get_child(i))) {
			top_left = top_left.min(node->get_position_offset());
		}
	}
	if (!top_left.is_finite()) {
		top_left = Vector2();
	}
	frame_pending = false;
	const Vector2 view = top_left * graph->get_zoom() - Vector2(40, 40) * EDSCALE;
	// The canvas clamps to the scroll range it had before these steps. The first call takes the new range, so the second lands.
	graph->set_scroll_offset(view);
	graph->set_scroll_offset(view);
}

// Steps that overlap move apart. Steps that are not selected are placed first, in the document's order, so
// a step just dragged or pasted, which is selected, is the one that moves. A place found when the canvas is
// drawn is saved with the next move, so opening a script does not change it.
void GraphScriptEditor::_spread_steps() {
	LocalVector<GraphStepNode *> order;
	for (const bool selected : { false, true }) {
		for (int i = 0; i < graph->get_child_count(); i++) {
			GraphStepNode *node = Object::cast_to<GraphStepNode>(graph->get_child(i));
			if (node && node->is_selected() == selected) {
				order.push_back(node);
			}
		}
	}
	LocalVector<Rect2> placed;
	for (GraphStepNode *node : order) {
		// A node just added has not grown to its content yet.
		const Size2 size = node->get_size().max(node->get_combined_minimum_size());
		const Point2 spot = _find_free_spot(Rect2(node->get_position_offset(), size), placed).round();
		node->set_position_offset(spot);
		placed.push_back(Rect2(spot, size));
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
	frame_pending = true;
	_queue_rebuild();
}

void GraphScriptEditor::_on_parameter_edited(int p_step_id, const String &p_parameter, const String &p_text) {
	_run_function_edit("set_step_parameter", Array{ p_step_id, p_parameter, p_text });
}

void GraphScriptEditor::_on_pins_requested(int p_step_id, int p_count) {
	_run_function_edit("set_step_pins", Array{ p_step_id, p_count });
}

// A path comes from the project's files. Any other name comes from the list the script gives.
void GraphScriptEditor::_on_pick_requested(int p_step_id, const String &p_parameter) {
	const Callable on_picked = callable_mp(this, &GraphScriptEditor::_on_name_picked).bind(p_step_id, p_parameter);
	const Dictionary names = _find_step(p_step_id).get("names", Dictionary());
	if (String(names.get(p_parameter, String())) == "file") {
		EditorNode::get_singleton()->get_quick_open_dialog()->popup_dialog({ "Resource" }, on_picked);
		return;
	}
	name_list->show_names(vformat(TTR("Pick a value for %s"), p_parameter.capitalize()), edited_res->call("get_parameter_names", function, p_step_id, p_parameter), on_picked);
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
	_spread_steps();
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
		for (const KeyValue<Button *, StringName> &tool : tool_icons) {
			tool.key->set_button_icon(get_editor_theme_icon(tool.value));
		}
		Ref<StyleBoxFlat> badge = memnew(StyleBoxFlat);
		badge->set_bg_color(get_theme_color(SNAME("error_color"), EditorStringName(Editor)));
		badge->set_corner_radius_all(6 * EDSCALE);
		badge->set_content_margin_individual(4 * EDSCALE, 0, 4 * EDSCALE, 0);
		problem_count->add_theme_style_override(CoreStringName(normal), badge);
	} else if (p_what == NOTIFICATION_VISIBILITY_CHANGED && is_visible_in_stage()) {
		// Scripts open and close while this tab is hidden.
		_update_open_scripts();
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

// A tool shows only its icon, as in the World view's toolbar. Its name is the tooltip.
Button *GraphScriptEditor::_add_graph_tool(BoxContainer *p_group, const StringName &p_icon, const String &p_name) {
	Button *tool = memnew(Button);
	tool->set_theme_type_variation(SceneStringName(FlatButton));
	tool_icons.insert(tool, p_icon);
	tool->set_tooltip_text(p_name);
	tool->set_accessibility_name(p_name);
	p_group->add_child(tool);
	return tool;
}

// The tools float in pills at the foot of the canvas, like the World view's, so the canvas reaches the top of the tab.
ToolDock *GraphScriptEditor::_make_tool_dock() {
	ToolDock *dock = memnew(ToolDock);
	dock->set_v_size_flags(SIZE_EXPAND_FILL);
	dock->set_content(graph);

	BoxContainer *edit = EditorToolbarGroup::create(dock->get_flow());
	Button *add = _add_graph_tool(edit, SNAME("Add"), TTR("Add step"));
	// Adding is the tool used most, so it keeps its words.
	add->set_text(TTR("Add step"));
	add->connect(SceneStringName(pressed), callable_mp(this, &GraphScriptEditor::_on_add_pressed));
	undo_button = _add_graph_tool(edit, SNAME("UndoRedo"), TTR("Undo"));
	undo_button->set_disabled(true);
	undo_button->connect(SceneStringName(pressed), callable_mp(this, &GraphScriptEditor::_undo));
	redo_button = _add_graph_tool(edit, SNAME("Redo"), TTR("Redo"));
	redo_button->set_disabled(true);
	redo_button->connect(SceneStringName(pressed), callable_mp(this, &GraphScriptEditor::_redo));
	Button *find = _add_graph_tool(edit, SNAME("Search"), TTR("Find"));
	find->set_tooltip_text(TTR("Find a step by name, go to one by number or walk the bookmarks"));
	find->connect(SceneStringName(pressed), callable_mp(find_bar, &GraphFindBar::open));

	BoxContainer *view = EditorToolbarGroup::create(dock->get_flow());
	_add_graph_tool(view, SNAME("ZoomLess"), TTR("Zoom Out"))->connect(SceneStringName(pressed), callable_mp(this, &GraphScriptEditor::_zoom_by).bind(1 / graph->get_zoom_step()));
	_add_graph_tool(view, SNAME("ZoomReset"), TTR("Reset Zoom"))->connect(SceneStringName(pressed), callable_mp(graph, &GraphEdit::set_zoom).bind(1.0));
	_add_graph_tool(view, SNAME("ZoomMore"), TTR("Zoom In"))->connect(SceneStringName(pressed), callable_mp(this, &GraphScriptEditor::_zoom_by).bind(graph->get_zoom_step()));
	Button *grid = _add_graph_tool(view, SNAME("GridToggle"), TTR("Show Grid"));
	grid->set_toggle_mode(true);
	grid->set_pressed(graph->is_showing_grid());
	grid->connect(SceneStringName(toggled), callable_mp(graph, &GraphEdit::set_show_grid));
	Button *snap = _add_graph_tool(view, SNAME("Snap"), TTR("Snap to Grid"));
	snap->set_toggle_mode(true);
	snap->set_pressed(graph->is_snapping_enabled());
	snap->connect(SceneStringName(toggled), callable_mp(graph, &GraphEdit::set_snapping_enabled));
	return dock;
}

// Zooms about the middle of the canvas, as the canvas's own zoom buttons do.
void GraphScriptEditor::_zoom_by(float p_factor) {
	graph->set_zoom_custom(graph->get_zoom() * p_factor, graph->get_size() / 2);
}

VBoxContainer *GraphScriptEditor::_make_rail() {
	VBoxContainer *rail = memnew(VBoxContainer);
	static const char *const icons[RAIL_CLOSED] = { "Script", "MemberMethod", "MemberProperty", "MemberSignal", "StatusWarning" };
	const String names[RAIL_CLOSED] = { TTR("Open Scripts"), TTR("Functions"), TTR("Variables"), TTR("Signals"), TTR("Problems") };
	for (int i = 0; i < RAIL_CLOSED; i++) {
		rail_buttons[i] = _add_graph_tool(rail, icons[i], names[i]);
		rail_buttons[i]->set_toggle_mode(true);
		rail_buttons[i]->connect(SceneStringName(pressed), callable_mp(this, &GraphScriptEditor::_on_rail_pressed).bind(i));
		if (i == RAIL_SCRIPTS) {
			// The other panels are about this script, so a line parts them from the list of files.
			rail->add_child(memnew(HSeparator));
		}
	}
	problem_count = memnew(Label);
	problem_count->set_mouse_filter(MOUSE_FILTER_IGNORE);
	problem_count->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	problem_count->add_theme_font_size_override(SceneStringName(font_size), 10 * EDSCALE);
	problem_count->add_theme_color_override(SceneStringName(font_color), Color(1, 1, 1));
	problem_count->hide();
	rail_buttons[RAIL_PROBLEMS]->add_child(problem_count);
	problem_count->set_anchors_and_offsets_preset(PRESET_TOP_RIGHT);
	problem_count->set_h_grow_direction(GROW_DIRECTION_BEGIN);
	return rail;
}

// A second press on the open panel's icon closes the flyout, so the canvas can take the whole width.
void GraphScriptEditor::_on_rail_pressed(int p_panel) {
	_open_panel(p_panel == open_panel ? RAIL_CLOSED : RailPanel(p_panel));
}

void GraphScriptEditor::_open_panel(RailPanel p_panel) {
	open_panel = p_panel;
	for (int i = 0; i < RAIL_CLOSED; i++) {
		rail_buttons[i]->set_pressed_no_signal(i == p_panel);
	}
	const bool members = p_panel >= RAIL_FUNCTIONS && p_panel <= RAIL_SIGNALS;
	flyout->set_visible(p_panel != RAIL_CLOSED);
	open_scripts->set_visible(p_panel == RAIL_SCRIPTS);
	sidebar->set_visible(members);
	problems->set_visible(p_panel == RAIL_PROBLEMS);
	if (members) {
		sidebar->show_group(GraphScriptSidebar::Group(p_panel - RAIL_FUNCTIONS));
	}
	_update_open_scripts();
}

void GraphScriptEditor::_update_open_scripts() {
	if (open_panel == RAIL_SCRIPTS) {
		open_scripts->update_list(edited_res);
	}
}

void GraphScriptEditor::show_open_scripts() {
	_open_panel(RAIL_SCRIPTS);
}

// A tab for each function, as a code editor has one for each file, so switching needs no panel open.
Control *GraphScriptEditor::_make_function_bar() {
	HBoxContainer *bar = memnew(HBoxContainer);
	function_tabs = memnew(TabBar);
	function_tabs->set_h_size_flags(SIZE_EXPAND_FILL);
	function_tabs->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	function_tabs->set_accessibility_name(TTR("Functions"));
	function_tabs->connect(SNAME("tab_changed"), callable_mp(this, &GraphScriptEditor::_on_function_tab_changed));
	bar->add_child(function_tabs);
	_add_graph_tool(bar, SNAME("Add"), TTR("Add Function"))->connect(SceneStringName(pressed), callable_mp(this, &GraphScriptEditor::_on_add_function));
	return bar;
}

// Every rebuild makes the tabs again. Signals are held, so filling them does not pick a function.
void GraphScriptEditor::_fill_function_tabs() {
	function_tabs->set_block_signals(true);
	function_tabs->clear_tabs();
	const Array functions = document.get("functions", Array());
	for (const Variant &entry : functions) {
		const String name = Dictionary(entry).get("name", String());
		function_tabs->add_tab(name);
		if (name == function) {
			function_tabs->set_current_tab(function_tabs->get_tab_count() - 1);
		}
	}
	function_tabs->set_block_signals(false);
}

void GraphScriptEditor::_on_function_tab_changed(int p_tab) {
	_on_function_picked(function_tabs->get_tab_title(p_tab));
}

// A function added from the tabs opens at once, because it is the one about to be edited.
void GraphScriptEditor::_on_add_function() {
	HashSet<String> taken;
	for (int i = 0; i < function_tabs->get_tab_count(); i++) {
		taken.insert(function_tabs->get_tab_title(i));
	}
	String name = "function";
	for (int number = 2; taken.has(name); number++) {
		name = vformat("function%d", number);
	}
	_run_edit("add_function", Array{ name });
	_on_function_picked(name);
}

// Errors stop a function from compiling, so they come before the warnings.
void GraphScriptEditor::_fill_problems() {
	problems->clear();
	const Array functions = document.get("functions", Array());
	for (const Variant &entry : functions) {
		const Dictionary each = entry;
		const String error = each.get("error", String());
		if (!error.is_empty()) {
			_add_problem(each.get("name", String()), -1, error, SNAME("StatusError"));
		}
	}
	const Array warnings = document.get("warnings", Array());
	for (const Variant &entry : warnings) {
		const Dictionary warning = entry;
		_add_problem(warning.get("function", String()), warning.get("step", -1), warning.get("text", String()), SNAME("StatusWarning"));
	}
	const int count = problems->get_item_count();
	problem_count->set_text(itos(count));
	problem_count->set_visible(count > 0);
}

void GraphScriptEditor::_add_problem(const String &p_function, int p_step, const String &p_text, const StringName &p_icon) {
	const String place = p_step >= 0 ? vformat(TTR("%s, step %d"), p_function, p_step) : p_function;
	const String text = place.is_empty() ? p_text : vformat("%s: %s", place, p_text);
	const int index = problems->add_item(text, get_editor_theme_icon(p_icon));
	problems->set_item_tooltip(index, text);
	problems->set_item_metadata(index, Array{ p_function, p_step });
}

// A problem about the whole script has no function to open.
void GraphScriptEditor::_on_problem_picked(int p_index) {
	const Array place = problems->get_item_metadata(p_index);
	if (String(place[0]).is_empty()) {
		return;
	}
	_on_function_picked(place[0]);
	// Another function is drawn on the next frame, so its step is found after that.
	callable_mp(this, &GraphScriptEditor::_reveal).call_deferred(int(place[1]));
}

GraphScriptEditor::GraphScriptEditor() {
	// The Find button opens the bar, so the bar is made first and takes its place under the canvas.
	GraphFindBar::Handlers find_handlers;
	find_handlers.find = callable_mp(this, &GraphScriptEditor::_on_find);
	find_handlers.go_to = callable_mp(this, &GraphScriptEditor::_on_go_to);
	find_handlers.toggle_bookmark = callable_mp(this, &GraphScriptEditor::_on_toggle_bookmark);
	find_handlers.step_bookmark = callable_mp(this, &GraphScriptEditor::_on_step_bookmark);
	find_bar = memnew(GraphFindBar(find_handlers));

	// A long error wraps on its own line rather than clip beside the buttons.
	status = memnew(Label);
	status->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	status->hide();
	add_child(status);

	// The rail opens one panel beside the canvas, and the canvas takes the rest of the room.
	HBoxContainer *body = memnew(HBoxContainer);
	body->set_v_size_flags(SIZE_EXPAND_FILL);
	add_child(body);
	body->add_child(_make_rail());

	HSplitContainer *split = memnew(HSplitContainer);
	split->set_h_size_flags(SIZE_EXPAND_FILL);
	split->set_split_offset(int(EditorSettings::get_singleton()->get_project_metadata("graph_script", "sidebar_width", 240)) * EDSCALE);
	split->connect(SNAME("dragged"), callable_mp(this, &GraphScriptEditor::_on_sidebar_dragged));
	body->add_child(split);

	flyout = memnew(VBoxContainer);
	// The value columns scroll sideways, so the panel can shrink to its names and give the canvas the room.
	flyout->set_custom_minimum_size(Size2(160, 0) * EDSCALE);
	split->add_child(flyout);
	open_scripts = memnew(GraphOpenScripts);
	open_scripts->set_v_size_flags(SIZE_EXPAND_FILL);
	flyout->add_child(open_scripts);
	sidebar = memnew(GraphScriptSidebar(callable_mp(this, &GraphScriptEditor::_run_edit), callable_mp(this, &GraphScriptEditor::_on_function_picked)));
	sidebar->set_v_size_flags(SIZE_EXPAND_FILL);
	flyout->add_child(sidebar);
	problems = memnew(ItemList);
	problems->set_v_size_flags(SIZE_EXPAND_FILL);
	problems->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	problems->set_accessibility_name(TTR("Problems"));
	problems->connect(SNAME("item_clicked"), callable_mp(this, &GraphScriptEditor::_on_problem_picked).unbind(2));
	problems->connect(SNAME("item_activated"), callable_mp(this, &GraphScriptEditor::_on_problem_picked));
	flyout->add_child(problems);

	graph = memnew(GraphEdit);
	// The canvas never closes up in a narrow tab. The sidebar gives way first, down to its own floor.
	graph->set_custom_minimum_size(Size2(200, 0) * EDSCALE);
	// The pills below hold the zoom and grid tools, so the canvas's own menu does not cover the first step.
	graph->set_show_menu(false);
	graph->set_right_disconnects(true);
	graph->connect(SNAME("connection_request"), callable_mp(this, &GraphScriptEditor::_on_connection_request));
	graph->connect(SNAME("disconnection_request"), callable_mp(this, &GraphScriptEditor::_on_disconnection_request));
	graph->connect(SNAME("connection_to_empty"), callable_mp(this, &GraphScriptEditor::_on_connection_to_empty));
	graph->connect(SNAME("connection_from_empty"), callable_mp(this, &GraphScriptEditor::_on_connection_from_empty));
	graph->connect(SNAME("delete_nodes_request"), callable_mp(this, &GraphScriptEditor::_on_delete_nodes_request));
	graph->connect(SNAME("end_node_move"), callable_mp(this, &GraphScriptEditor::_on_end_node_move));
	graph->connect(SceneStringName(resized), callable_mp(this, &GraphScriptEditor::_frame_steps));
	graph->connect(SNAME("popup_request"), callable_mp(this, &GraphScriptEditor::_on_popup_request));
	graph->connect(SNAME("copy_nodes_request"), callable_mp(this, &GraphScriptEditor::_on_copy_request));
	graph->connect(SNAME("cut_nodes_request"), callable_mp(this, &GraphScriptEditor::_on_cut_request));
	graph->connect(SNAME("paste_nodes_request"), callable_mp(this, &GraphScriptEditor::_on_paste_request));
	graph->connect(SNAME("duplicate_nodes_request"), callable_mp(this, &GraphScriptEditor::_on_duplicate_request));
	VBoxContainer *canvas = memnew(VBoxContainer);
	canvas->set_h_size_flags(SIZE_EXPAND_FILL);
	canvas->add_child(_make_function_bar());
	canvas->add_child(_make_tool_dock());
	split->add_child(canvas);
	_open_panel(open_panel);

	add_child(find_bar);

	palette = memnew(GraphPalette(callable_mp(this, &GraphScriptEditor::_on_palette_picked)));
	add_child(palette);
	name_list = memnew(GraphNameList);
	add_child(name_list);
	ProjectSettings::get_singleton()->connect(SNAME("settings_changed"), callable_mp(this, &GraphScriptEditor::_on_settings_changed));
	set_shortcut_input_enabled(true);
}
