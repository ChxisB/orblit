/**************************************************************************/
/*  graph_step_node.cpp                                                   */

#include "graph_step_node.h"

#include "core/object/callable_mp.h"
#include "editor/editor_string_names.h"
#include "editor/script/graph_step_search.h"
#include "editor/themes/editor_scale.h"
#include "editor/themes/editor_theme_manager.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/line_edit.h"
#include "scene/ui/texture_rect.h"

namespace {

// How many title tints a category picks from.
constexpr int TINT_COUNT = 5;

// The theme is not ready before the node is in the tree, so the note colors are fixed.
constexpr Color PROBLEM_COLOR = Color(0.95, 0.42, 0.36);
constexpr Color WARNING_COLOR = Color(0.95, 0.75, 0.32);

// The pale tints and port colors read on a dark panel. A light panel needs them darker.
Color _fit_to_panel(const Color &in_pale) {
	return EditorThemeManager::is_dark_theme() ? in_pale : in_pale.darkened(0.5);
}

// A flow port is near white. A data port takes a hue from its type, so one type looks the same on every step.
// A row can have a port on one side only, and the other side is an empty dictionary that no slot shows.
Color _get_port_color(const Dictionary &in_port_arg) {
	if (in_port_arg.is_empty()) {
		return Color();
	}
	if (String(in_port_arg["sort"]) == "flow") {
		return _fit_to_panel(Color(0.93, 0.93, 0.93));
	}
	const int type = in_port_arg["type"];
	if (type == Variant::NIL) {
		return _fit_to_panel(Color(0.62, 0.62, 0.66));
	}
	return _fit_to_panel(Color::from_hsv(float(type) / float(Variant::VARIANT_MAX), 0.55, 0.95));
}

// Slot types only have to differ between flow and data. The script refuses a wire that does not fit.
int _get_slot_type(const Dictionary &in_port_arg) {
	if (in_port_arg.is_empty()) {
		return 0;
	}
	return String(in_port_arg["sort"]) == "flow" ? 0 : 1 + int(in_port_arg["type"]);
}

Label *_make_label(const String &in_text) {
	Label *label = heap_new(Label);
	label->set_theme_type_variation("LabelNoMargin");
	label->set_text(in_text);
	return label;
}

} // namespace

StringName GraphStepNode::get_node_name(int in_step_id) {
	return StringName(vformat("s%d", in_step_id));
}

int GraphStepNode::get_step_id_of(const StringName &in_node_name) {
	return String(in_node_name).substr(1).to_int();
}

void GraphStepNode::_notification(int in_what) {
	if (in_what != NOTIFICATION_THEME_CHANGED) {
		return;
	}
	bookmark_mark->set_texture(get_editor_theme_icon(CACHED_NAME("Favorites")));
	paused_mark->set_texture(get_editor_theme_icon(CACHED_NAME("TextEditorPlay")));
	const Color tints[TINT_COUNT] = {
		get_theme_color(CACHED_NAME("accent_color"), EditorStringName(Editor)),
		_fit_to_panel(Color::hex(0x8DB8FFFF)),
		_fit_to_panel(Color::hex(0x7FD4C1FF)),
		_fit_to_panel(Color::hex(0xC792EAFF)),
		get_theme_color(CACHED_NAME("font_color"), EditorStringName(Editor)),
	};
	// The title is a child of the title bar, so a colour set on it does not set the theme off again.
	for (int i = 0; i < get_titlebar_hbox()->get_child_count(); i++) {
		if (Label *heading = Object::cast_to<Label>(get_titlebar_hbox()->get_child(i))) {
			heading->add_theme_color_override(CACHED_NAME("font_color"), tints[tint_index]);
		}
	}
}

void GraphStepNode::set_bookmarked(bool in_bookmarked) {
	bookmark_mark->set_visible(in_bookmarked);
}

bool GraphStepNode::is_bookmarked() const {
	return bookmark_mark->is_visible();
}

void GraphStepNode::set_paused(bool in_paused) {
	paused_mark->set_visible(in_paused);
	set_theme_type_variation(in_paused ? CACHED_NAME("GraphStepNodePaused") : CACHED_NAME("GraphStepNode"));
}

bool GraphStepNode::is_paused() const {
	return paused_mark->is_visible();
}

void GraphStepNode::_add_port_row(const Dictionary &in_input, const Dictionary &in_output, const Dictionary &in_parameters, bool in_input_wired) {
	HBoxContainer *row = heap_new(HBoxContainer);
	if (!in_input.is_empty()) {
		row->add_child(_make_label(in_input["name"]));
		const String parameter = in_input["parameter"];
		// A flow input has no value to fall back on, and a wired input takes the value from its wire.
		if (!parameter.is_empty() && !in_input_wired && String(in_input["sort"]) == "data") {
			_add_value_edit(row, parameter, in_parameters.get(parameter, String()));
		}
	}
	Control *spacer = heap_new(Control);
	spacer->set_h_size_flags(SIZE_EXPAND_FILL);
	row->add_child(spacer);
	if (!in_output.is_empty()) {
		row->add_child(_make_label(in_output["name"]));
	}
	add_child(row);
	set_slot(get_child_count(false) - 1,
			!in_input.is_empty(), _get_slot_type(in_input), _get_port_color(in_input),
			!in_output.is_empty(), _get_slot_type(in_output), _get_port_color(in_output));
}

void GraphStepNode::_add_port_rows(const Dictionary &in_step_arg, const HashSet<int> &in_wired_inputs) {
	const Array inputs = in_step_arg["inputs"];
	const Array outputs = in_step_arg["outputs"];
	const Dictionary parameters = in_step_arg["parameters"];
	const int rows = MAX(inputs.size(), outputs.size());
	for (int i = 0; i < rows; i++) {
		const Dictionary input = i < inputs.size() ? Dictionary(inputs[i]) : Dictionary();
		const Dictionary output = i < outputs.size() ? Dictionary(outputs[i]) : Dictionary();
		_add_port_row(input, output, parameters, in_wired_inputs.has(i));
	}
}

void GraphStepNode::_add_parameter_rows(const Dictionary &in_step_arg) {
	const Dictionary parameters = in_step_arg["parameters"];
	HashSet<String> on_ports;
	const Array inputs = in_step_arg["inputs"];
	for (const Variant &input : inputs) {
		on_ports.insert(Dictionary(input).get("parameter", String()));
	}
	// Pins have their own plus and minus.
	on_ports.insert("pins");
	for (const Variant &key : parameters.keys()) {
		if (!on_ports.has(key)) {
			_add_parameter_row(key, parameters[key]);
		}
	}
}

void GraphStepNode::_add_parameter_row(const String &in_parameter, const String &in_text) {
	HBoxContainer *row = heap_new(HBoxContainer);
	row->add_child(_make_label(in_parameter.capitalize()));
	Control *spacer = heap_new(Control);
	spacer->set_h_size_flags(SIZE_EXPAND_FILL);
	row->add_child(spacer);
	_add_value_edit(row, in_parameter, in_text);
	add_child(row);
}

void GraphStepNode::_add_pin_row() {
	if (String(growth["side"]) == "none") {
		return;
	}
	const int count = growth["count"];
	HBoxContainer *row = heap_new(HBoxContainer);
	for (const int delta : { -1, 1 }) {
		Button *button = heap_new(Button);
		button->set_text(delta < 0 ? "-" : "+");
		button->set_tooltip_text(delta < 0 ? TTR("Take away a pin") : TTR("Add a pin"));
		button->set_disabled(delta < 0 ? count <= int(growth["minimum"]) : count >= int(growth["maximum"]));
		button->connect(SCENE_NAME(pressed), member_callable(this, &GraphStepNode::_on_pins_pressed).bind(delta));
		row->add_child(button);
	}
	add_child(row);
}

void GraphStepNode::_add_note_row(const String &in_text, const Color &in_color) {
	Label *note = _make_label(in_text);
	note->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	note->set_custom_minimum_size(Size2(180, 0) * EDSCALE);
	note->add_theme_color_override(CACHED_NAME("font_color"), in_color);
	add_child(note);
}

// A parameter that holds a name gets a button that lists the names that fit. Typing still works.
void GraphStepNode::_add_value_edit(HBoxContainer *in_row_arg, const String &in_parameter, const String &in_text) {
	LineEdit *edit = heap_new(LineEdit);
	edit->set_custom_minimum_size(Size2(96, 0) * EDSCALE);
	edit->set_text(in_text);
	edit->set_meta("parameter", in_parameter);
	edit->set_meta("shown", in_text);
	edit->connect(SCENE_NAME(text_submitted), member_callable(this, &GraphStepNode::_commit).bind(edit).unbind(1));
	edit->connect(SCENE_NAME(focus_exited), member_callable(this, &GraphStepNode::_commit).bind(edit));
	in_row_arg->add_child(edit);
	if (!named_parameters.has(in_parameter)) {
		return;
	}
	Button *pick = heap_new(Button);
	pick->set_text("...");
	pick->set_tooltip_text(TTR("Pick a name"));
	pick->connect(SCENE_NAME(pressed), member_callable(this, &GraphStepNode::_on_pick_pressed).bind(in_parameter));
	in_row_arg->add_child(pick);
}

// Enter and leaving the field both commit, so a value is sent once.
void GraphStepNode::_commit(LineEdit *in_edit) {
	const String text = in_edit->get_text();
	if (text == String(in_edit->get_meta("shown"))) {
		return;
	}
	in_edit->set_meta("shown", text);
	calls.on_parameter_edited.call(step_id, in_edit->get_meta("parameter"), text);
}

void GraphStepNode::_on_pins_pressed(int in_delta_arg) {
	calls.on_pins_requested.call(step_id, int(growth["count"]) + in_delta_arg);
}

void GraphStepNode::_on_pick_pressed(const String &in_parameter) {
	calls.on_pick_requested.call(step_id, in_parameter);
}

GraphStepNode::GraphStepNode(const Dictionary &in_step_arg, const HashSet<int> &in_wired_inputs, const PackedStringArray &in_warnings, const GraphStepNodeCalls &in_calls) {
	step_id = in_step_arg["id"];
	growth = in_step_arg["growth"];
	named_parameters = in_step_arg.get("names", Dictionary());
	calls = in_calls;

	const String category = in_step_arg["category"];
	int letters = 0;
	for (int i = 0; i < category.length(); i++) {
		letters += category[i];
	}
	tint_index = letters % TINT_COUNT;

	set_name(get_node_name(step_id));
	set_theme_type_variation(CACHED_NAME("GraphStepNode"));
	set_title(GraphStepSearch::get_title(in_step_arg));
	bookmark_mark = heap_new(TextureRect);
	bookmark_mark->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
	bookmark_mark->set_visible(false);
	get_titlebar_hbox()->add_child(bookmark_mark);
	paused_mark = heap_new(TextureRect);
	paused_mark->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
	paused_mark->set_tooltip_text(TTR("The game is paused at this step."));
	paused_mark->set_visible(false);
	get_titlebar_hbox()->add_child(paused_mark);
	get_titlebar_hbox()->move_child(paused_mark, 0);
	set_position_offset(Vector2(in_step_arg["x"], in_step_arg["y"]));
	set_ignore_invalid_connection_type(true);

	if (!bool(in_step_arg["known"])) {
		_add_note_row(TTR("This build does not know this step."), PROBLEM_COLOR);
	}
	_add_port_rows(in_step_arg, in_wired_inputs);
	_add_parameter_rows(in_step_arg);
	_add_pin_row();
	if (!String(in_step_arg["problem"]).is_empty()) {
		_add_note_row(in_step_arg["problem"], PROBLEM_COLOR);
	}
	for (const String &warning : in_warnings) {
		_add_note_row(warning, WARNING_COLOR);
	}
}
