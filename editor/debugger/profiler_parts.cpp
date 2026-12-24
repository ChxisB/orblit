/**************************************************************************/
/*  profiler_parts.cpp                                                    */

#include "editor/debugger/profiler_parts.h"

#include "core/string/translation_system.h"
#include "editor/editor_string_names.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/stage/timer.h"
#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/check_box.h"
#include "scene/ui/color_rect.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/label.h"
#include "scene/ui/texture_rect.h"
#include "scene/ui/tree.h"

namespace ProfilerParts {

int history_size_setting() {
	return CLAMP(int(GET_EDITOR_SETTING("debugger/profiler_frame_history_size")), 60, 10000);
}

Color signature_color(const Control &in_theme_owner, const StringName &in_signature) {
	// The name picks the hue. The error color sets how strong and bright it is.
	const Color strength = in_theme_owner.get_theme_color(CACHED_NAME("error_color"), EditorStringName(Editor));
	const double hue = Math::abs(double(in_signature.hash()) / double(0x7FFFFFFF));
	Color color;
	color.set_hsv(hue, strength.get_s(), strength.get_v());
	return color.lerp(in_theme_owner.get_theme_color(CACHED_NAME("base_color"), EditorStringName(Editor)), 0.07);
}

String milliseconds_text(const String &in_digits, const String &in_locale) {
	return TranslationSystem::get_singleton()->format_number(in_digits, in_locale) + " " + TTR("ms");
}

void show_record_state(const Control &in_theme_owner, Button *in_record) {
	const bool recording = in_record->is_pressed();
	in_record->set_button_icon(in_theme_owner.get_editor_theme_icon(recording ? CACHED_NAME("Stop") : CACHED_NAME("Play")));
	in_record->set_text(recording ? TTRC("Stop") : TTRC("Start"));
}

Toolbar add_toolbar(Control *in_parent) {
	Toolbar toolbar;
	toolbar.row = heap_new(HBoxContainer);
	toolbar.row->add_theme_constant_override(CACHED_NAME("separation"), 8 * EDSCALE);
	in_parent->add_child(toolbar.row);

	toolbar.controls = heap_new(FlowContainer);
	toolbar.controls->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	toolbar.controls->add_theme_constant_override(CACHED_NAME("h_separation"), 8 * EDSCALE);
	toolbar.controls->add_theme_constant_override(CACHED_NAME("v_separation"), 2 * EDSCALE);
	toolbar.row->add_child(toolbar.controls);
	return toolbar;
}

Button *add_record_button(Control *in_parent, const Callable &in_pressed) {
	Button *record = heap_new(Button);
	record->set_toggle_mode(true);
	record->set_disabled(true); // Until a game is running.
	record->set_text(TTRC("Start"));
	record->connect(SCENE_NAME(pressed), in_pressed);
	in_parent->add_child(record);
	return record;
}

Button *add_clear_button(Control *in_parent, const Callable &in_pressed) {
	Button *clear = heap_new(Button);
	clear->set_text(TTRC("Clear"));
	clear->set_disabled(true);
	clear->connect(SCENE_NAME(pressed), in_pressed);
	in_parent->add_child(clear);
	return clear;
}

void add_autostart_toggle(Control *in_parent, const String &in_metadata_key, const Callable &in_toggled) {
	CheckBox *autostart = heap_new(CheckBox);
	autostart->set_text(TTRC("Autostart"));
	autostart->set_pressed(EditorSettings::get_singleton()->get_project_metadata("debug_options", in_metadata_key, false));
	autostart->connect(SCENE_NAME(toggled), in_toggled);
	in_parent->add_child(autostart);
}

HBoxContainer *add_captioned(Control *in_parent, const String &in_caption, Control *in_control) {
	HBoxContainer *pair = heap_new(HBoxContainer);
	pair->add_theme_constant_override(CACHED_NAME("separation"), 2 * EDSCALE);
	in_parent->add_child(pair);
	pair->add_child(heap_new(Label(in_caption)));
	in_control->set_accessibility_name(in_caption);
	pair->add_child(in_control);
	return pair;
}

Tree *add_timing_tree(Control *in_parent, int in_width, const TimeColumn &in_first, const TimeColumn &in_second) {
	Tree *tree = heap_new(Tree);
	tree->set_custom_minimum_size(Size2(in_width, 0) * EDSCALE);
	in_parent->add_child(tree);
	tree->set_hide_root(true);
	tree->set_columns(3);
	tree->set_column_titles_visible(true);
	tree->set_column_title(0, TTRC("Name"));
	tree->set_column_expand(0, true);
	tree->set_column_clip_content(0, true);
	tree->set_column_custom_minimum_width(0, 60);
	int column = 1;
	for (const TimeColumn &numbers : { in_first, in_second }) {
		tree->set_column_title(column, numbers.title);
		tree->set_column_expand(column, false);
		tree->set_column_clip_content(column, true);
		tree->set_column_custom_minimum_width(column, numbers.width * EDSCALE);
		column++;
	}
	tree->set_theme_type_variation("TreeSecondary");
	return tree;
}

GraphView add_graph(Control *in_parent) {
	GraphView graph;
	graph.background = heap_new(ColorRect);
	in_parent->add_child(graph.background);

	graph.view = heap_new(TextureRect);
	graph.view->set_custom_minimum_size(Size2(250 * EDSCALE, 0));
	graph.view->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	graph.view->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	graph.view->set_mouse_filter(Control::MOUSE_FILTER_STOP);
	graph.background->add_child(graph.view);
	graph.view->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	return graph;
}

Timer *add_delay_timer(Entity *in_parent, const Callable &in_timeout) {
	Timer *timer = heap_new(Timer);
	timer->set_wait_time(0.1);
	timer->set_one_shot(true);
	in_parent->add_child(timer);
	timer->connect("timeout", in_timeout);
	return timer;
}

void start_if_stopped(Timer *in_timer, double in_wait) {
	if (in_timer->is_stopped()) {
		in_timer->set_wait_time(in_wait);
		in_timer->start();
	}
}

} // namespace ProfilerParts
