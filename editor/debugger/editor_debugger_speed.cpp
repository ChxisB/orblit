/**************************************************************************/
/*  editor_debugger_speed.cpp                                             */
/**************************************************************************/

#include "editor/debugger/editor_debugger_speed.h"

#include "editor/editor_string_names.h"
#include "editor/themes/editor_scale.h"
#include "editor/widgets/editor_board.h"
#include "scene/ui/box_container.h"
#include "scene/ui/grid_container.h"
#include "scene/ui/label.h"
#include "scene/ui/progress_bar.h"
#include "startup/performance.h"

// One frame at sixty a second, in milliseconds.
static constexpr double SMOOTH_FRAME_MS = 16.7;
static constexpr int GAP = 8;

namespace {

struct FrameTime {
	Performance::Monitor monitor;
	const char *name;
};

// What the game reports about where its time goes. It does not split drawing from scripts.
const FrameTime FRAME_TIMES[EditorDebuggerSpeed::PARTS] = {
	{ Performance::TIME_PROCESS, TTRC("Scripts and drawing") },
	{ Performance::TIME_PHYSICS_PROCESS, TTRC("Physics") },
	{ Performance::TIME_NAVIGATION_PROCESS, TTRC("Navigation") },
};

Label *add_label(Control *in_parent, const String &in_text, const StringName &in_variation) {
	Label *label = heap_new(Label(in_text));
	label->set_theme_type_variation(in_variation);
	in_parent->add_child(label);
	return label;
}

} // namespace

SpeedVerdict speed_verdict(double in_fps) {
	if (in_fps >= 55) {
		return SpeedVerdict::SMOOTH;
	}
	return in_fps >= 30 ? SpeedVerdict::COULD_BE_SMOOTHER : SpeedVerdict::SLOW;
}

void EditorDebuggerSpeed::show_frame(const Vector<float> &in_monitors) {
	if (in_monitors.size() <= Performance::TIME_NAVIGATION_PROCESS) {
		return;
	}
	frames_per_second = in_monitors[Performance::TIME_FPS];
	rate->set_text(itos(Math::round(frames_per_second)));
	_paint_verdict();

	double times[PARTS];
	double scale = SMOOTH_FRAME_MS;
	for (int i = 0; i < PARTS; i++) {
		times[i] = in_monitors[FRAME_TIMES[i].monitor] * 1000.0;
		scale = MAX(scale, times[i]);
	}
	for (int i = 0; i < PARTS; i++) {
		parts[i].bar->set_max(scale);
		parts[i].bar->set_value(times[i]);
		parts[i].time->set_text(String::num(times[i], 1).pad_decimals(1) + " ms");
	}
	empty->hide();
	board->show();
}

void EditorDebuggerSpeed::reset() {
	board->hide();
	empty->show();
}

void EditorDebuggerSpeed::_paint_verdict() {
	static const char *const WORDS[] = { TTRC("Smooth"), TTRC("Could be smoother"), TTRC("Slow") };
	static const char *const COLORS[] = { "success_color", "warning_color", "error_color" };
	const int index = int(speed_verdict(frames_per_second));
	verdict->set_text(WORDS[index]);
	verdict->add_theme_color_override(CACHED_NAME("font_color"), get_theme_color(COLORS[index], EditorStringName(Editor)));
}

void EditorDebuggerSpeed::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		_paint_verdict();
	}
}

void EditorDebuggerSpeed::_build_rate(Control *in_parent) {
	PanelContainer *card = heap_new(PanelContainer);
	card->set_theme_type_variation("BoardCard");
	card->set_custom_minimum_size(Size2(200, 0) * EDSCALE);
	in_parent->add_child(card);

	VBoxContainer *column = heap_new(VBoxContainer);
	column->set_alignment(BoxContainer::ALIGNMENT_CENTER);
	card->add_child(column);
	rate = add_label(column, "0", "BoardFigure");
	Label *unit = add_label(column, TTRC("frames a second"), "BoardNote");
	verdict = add_label(column, String(), "BoardCardTitle");
	for (Label *label : { rate, unit, verdict }) {
		label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_CENTER);
	}
}

void EditorDebuggerSpeed::_build_parts(Control *in_parent) {
	EditorCard *card = heap_new(EditorCard(TTRC("Where each frame's time goes")));
	card->set_h_size_flags(SIZE_EXPAND_FILL);
	in_parent->add_child(card);
	add_label(card->get_body(), TTRC("The slowest frame in the last second. A smooth game stays under 16.7 ms."), "BoardNote")->set_autowrap_mode(TextSystem::AUTOWRAP_WORD_SMART);

	GridContainer *rows = heap_new(GridContainer);
	rows->set_columns(3);
	rows->add_theme_constant_override("h_separation", GAP * 2 * EDSCALE);
	rows->add_theme_constant_override("v_separation", GAP * EDSCALE);
	card->get_body()->add_child(rows);
	for (int i = 0; i < PARTS; i++) {
		add_label(rows, FRAME_TIMES[i].name, "BoardNote");
		ProgressBar *bar = heap_new(ProgressBar);
		bar->set_show_percentage(false);
		bar->set_step(0);
		bar->set_custom_minimum_size(Size2(0, GAP) * EDSCALE);
		bar->set_h_size_flags(SIZE_EXPAND_FILL);
		bar->set_v_size_flags(SIZE_SHRINK_CENTER);
		bar->set_accessibility_name(FRAME_TIMES[i].name);
		rows->add_child(bar);
		parts[i] = { bar, add_label(rows, String(), "BoardNote") };
	}
}

EditorDebuggerSpeed::EditorDebuggerSpeed() {
	empty = heap_new(EditorEmptyState("Time", TTRC("Play your game to see how fast it runs"), TTRC("You get its frames a second and where each frame's time goes.")));
	add_child(empty);

	HBoxContainer *row = heap_new(HBoxContainer);
	board = row;
	row->add_theme_constant_override("separation", GAP * EDSCALE);
	add_child(row);
	_build_rate(row);
	_build_parts(row);
	reset();
}
