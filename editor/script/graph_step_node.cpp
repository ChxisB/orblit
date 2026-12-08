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
Color _fit_to_panel(const Color &p_pale) {
	return EditorThemeManager::is_dark_theme() ? p_pale : p_pale.darkened(0.5);
}

// A flow port is near white. A data port takes a hue from its type, so one type looks the same on every step.
// A row can have a port on one side only, and the other side is an empty dictionary that no slot shows.
Color _get_port_color(const Dictionary &p_port) {
	if (p_port.is_empty()) {
		return Color();
	}
	if (String(p_port["sort"]) == "flow") {
		return _fit_to_panel(Color(0.93, 0.93, 0.93));
	}
	const int type = p_port["type"];
	if (type == Variant::NIL) {
		return _fit_to_panel(Color(0.62, 0.62, 0.66));
	}
	return _fit_to_panel(Color::from_hsv(float(type) / float(Variant::VARIANT_MAX), 0.55, 0.95));
}

// Slot types only have to differ between flow and data. The script refuses a wire that does not fit.
int _get_slot_type(const Dictionary &p_port) {
	if (p_port.is_empty()) {
		return 0;
	}
	return String(p_port["sort"]) == "flow" ? 0 : 1 + int(p_port["type"]);
}

Label *_make_label(const String &p_text) {
	Label *label = memnew(Label);
	label->set_theme_type_variation("LabelNoMargin");
	label->set_text(p_text);
	return label;
}

} // namespace

StringName GraphStepNode::get_node_name(int p_step_id) {
	return StringName(vformat("s%d", p_step_id));
}

int GraphStepNode::get_step_id_of(const StringName &p_node_name) {
	return String(p_node_name).substr(1).to_int();
}

void GraphStepNode::_notification(int p_what) {
	if (p_what != NOTIFICATION_THEME_CHANGED) {
		return;
	}
	bookmark_mark->set_texture(get_editor_theme_icon(SNAME("Favorites")));
	const Color tints[TINT_COUNT] = {
		get_theme_color(SNAME("accent_color"), EditorStringName(Editor)),
		_fit_to_panel(Color::hex(0x8DB8FFFF)),
		_fit_to_panel(Color::hex(0x7FD4C1FF)),
		_fit_to_panel(Color::hex(0xC792EAFF)),
		get_theme_color(SNAME("font_color"), EditorStringName(Editor)),
	};
	// The title is a child of the title bar, so a colour set on it does not set the theme off again.
	for (int i = 0; i < get_titlebar_hbox()->get_child_count(); i++) {
		if (Label *heading = Object::cast_to<Label>(get_titlebar_hbox()->get_child(i))) {
			heading->add_theme_color_override(SNAME("font_color"), tints[tint_index]);
		}
	}
}

void GraphStepNode::set_bookmarked(bool p_bookmarked) {
	bookmark_mark->set_visible(p_bookmarked);
}

bool GraphStepNode::is_bookmarked() const {
	return bookmark_mark->is_visible();
}

void GraphStepNode::_add_port_row(const Dictionary &p_input, const Dictionary &p_output, const Dictionary &p_parameters, bool p_input_wired) {
	HBoxContainer *row = memnew(HBoxContainer);
	if (!p_input.is_empty()) {
		row->add_child(_make_label(p_input["name"]));
		const String parameter = p_input["parameter"];
		// A flow input has no value to fall back on, and a wired input takes the value from its wire.
		if (!parameter.is_empty() && !p_input_wired && String(p_input["sort"]) == "data") {
			_add_value_edit(row, parameter, p_parameters.get(parameter, String()));
		}
	}
	Control *spacer = memnew(Control);
	spacer->set_h_size_flags(SIZE_EXPAND_FILL);
	row->add_child(spacer);
	if (!p_output.is_empty()) {
		row->add_child(_make_label(p_output["name"]));
	}
	add_child(row);
	set_slot(get_child_count(false) - 1,
			!p_input.is_empty(), _get_slot_type(p_input), _get_port_color(p_input),
			!p_output.is_empty(), _get_slot_type(p_output), _get_port_color(p_output));
}

void GraphStepNode::_add_port_rows(const Dictionary &p_step, const HashSet<int> &p_wired_inputs) {
	const Array inputs = p_step["inputs"];
	const Array outputs = p_step["outputs"];
	const Dictionary parameters = p_step["parameters"];
	const int rows = MAX(inputs.size(), outputs.size());
	for (int i = 0; i < rows; i++) {
		const Dictionary input = i < inputs.size() ? Dictionary(inputs[i]) : Dictionary();
		const Dictionary output = i < outputs.size() ? Dictionary(outputs[i]) : Dictionary();
		_add_port_row(input, output, parameters, p_wired_inputs.has(i));
	}
}

void GraphStepNode::_add_parameter_rows(const Dictionary &p_step) {
	const Dictionary parameters = p_step["parameters"];
	HashSet<String> on_ports;
	const Array inputs = p_step["inputs"];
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

void GraphStepNode::_add_parameter_row(const String &p_parameter, const String &p_text) {
	HBoxContainer *row = memnew(HBoxContainer);
	row->add_child(_make_label(p_parameter.capitalize()));
	Control *spacer = memnew(Control);
	spacer->set_h_size_flags(SIZE_EXPAND_FILL);
	row->add_child(spacer);
	_add_value_edit(row, p_parameter, p_text);
	add_child(row);
}

void GraphStepNode::_add_pin_row() {
	if (String(growth["side"]) == "none") {
		return;
	}
	const int count = growth["count"];
	HBoxContainer *row = memnew(HBoxContainer);
	for (const int delta : { -1, 1 }) {
		Button *button = memnew(Button);
		button->set_text(delta < 0 ? "-" : "+");
		button->set_tooltip_text(delta < 0 ? TTR("Take away a pin") : TTR("Add a pin"));
		button->set_disabled(delta < 0 ? count <= int(growth["minimum"]) : count >= int(growth["maximum"]));
		button->connect(SceneStringName(pressed), callable_mp(this, &GraphStepNode::_on_pins_pressed).bind(delta));
		row->add_child(button);
	}
	add_child(row);
}

void GraphStepNode::_add_note_row(const String &p_text, const Color &p_color) {
	Label *note = _make_label(p_text);
	note->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);
	note->set_custom_minimum_size(Size2(180, 0) * EDSCALE);
	note->add_theme_color_override(SNAME("font_color"), p_color);
	add_child(note);
}

// A parameter that holds a name gets a button that lists the names that fit. Typing still works.
void GraphStepNode::_add_value_edit(HBoxContainer *p_row, const String &p_parameter, const String &p_text) {
	LineEdit *edit = memnew(LineEdit);
	edit->set_custom_minimum_size(Size2(96, 0) * EDSCALE);
	edit->set_text(p_text);
	edit->set_meta("parameter", p_parameter);
	edit->set_meta("shown", p_text);
	edit->connect(SceneStringName(text_submitted), callable_mp(this, &GraphStepNode::_commit).bind(edit).unbind(1));
	edit->connect(SceneStringName(focus_exited), callable_mp(this, &GraphStepNode::_commit).bind(edit));
	p_row->add_child(edit);
	if (!named_parameters.has(p_parameter)) {
		return;
	}
	Button *pick = memnew(Button);
	pick->set_text("...");
	pick->set_tooltip_text(TTR("Pick a name"));
	pick->connect(SceneStringName(pressed), callable_mp(this, &GraphStepNode::_on_pick_pressed).bind(pick, p_parameter));
	p_row->add_child(pick);
}

// Enter and leaving the field both commit, so a value is sent once.
void GraphStepNode::_commit(LineEdit *p_edit) {
	const String text = p_edit->get_text();
	if (text == String(p_edit->get_meta("shown"))) {
		return;
	}
	p_edit->set_meta("shown", text);
	calls.on_parameter_edited.call(step_id, p_edit->get_meta("parameter"), text);
}

void GraphStepNode::_on_pins_pressed(int p_delta) {
	calls.on_pins_requested.call(step_id, int(growth["count"]) + p_delta);
}

void GraphStepNode::_on_pick_pressed(Button *p_pick, const String &p_parameter) {
	const Point2i below = p_pick->get_screen_position() + Vector2(0, p_pick->get_size().y);
	calls.on_pick_requested.call(step_id, p_parameter, below);
}

GraphStepNode::GraphStepNode(const Dictionary &p_step, const HashSet<int> &p_wired_inputs, const PackedStringArray &p_warnings, const GraphStepNodeCalls &p_calls) {
	step_id = p_step["id"];
	growth = p_step["growth"];
	named_parameters = p_step.get("names", Dictionary());
	calls = p_calls;

	const String category = p_step["category"];
	int letters = 0;
	for (int i = 0; i < category.length(); i++) {
		letters += category[i];
	}
	tint_index = letters % TINT_COUNT;

	set_name(get_node_name(step_id));
	set_title(GraphStepSearch::get_title(p_step));
	bookmark_mark = memnew(TextureRect);
	bookmark_mark->set_stretch_mode(TextureRect::STRETCH_KEEP_CENTERED);
	bookmark_mark->set_visible(false);
	get_titlebar_hbox()->add_child(bookmark_mark);
	set_position_offset(Vector2(p_step["x"], p_step["y"]));
	set_ignore_invalid_connection_type(true);

	if (!bool(p_step["known"])) {
		_add_note_row(TTR("This build does not know this step."), PROBLEM_COLOR);
	}
	_add_port_rows(p_step, p_wired_inputs);
	_add_parameter_rows(p_step);
	_add_pin_row();
	if (!String(p_step["problem"]).is_empty()) {
		_add_note_row(p_step["problem"], PROBLEM_COLOR);
	}
	for (const String &warning : p_warnings) {
		_add_note_row(warning, WARNING_COLOR);
	}
}
