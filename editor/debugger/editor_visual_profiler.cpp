/**************************************************************************/
/*  editor_visual_profiler.cpp                                            */

#include "editor_visual_profiler.h"

#include "core/object/callable_mp.h"
#include "core/string/translation_system.h"
#include "editor/debugger/profiler_parts.h"
#include "editor/debugger/profiler_rules.h"
#include "editor/editor_string_names.h"
#include "editor/run/editor_run_bar.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/stage/timer.h"
#include "scene/ui/check_box.h"
#include "scene/ui/color_rect.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/option_button.h"
#include "scene/ui/spin_box.h"
#include "scene/ui/split_container.h"
#include "scene/ui/texture_rect.h"

namespace {

// The frame budget in milliseconds at the frame rate the user aims for.
float visual_profiler_target_msec() {
	return 1000.0f / CLAMP(int(GET_EDITOR_SETTING("debugger/profiler_target_fps")), 1, 1000);
}

} // namespace

void EditorVisualProfiler::set_hardware_info(const String &in_cpu_name, const String &in_gpu_name) {
	cpu_name = in_cpu_name;
	gpu_name = in_gpu_name;
	queue_redraw();
}

void EditorVisualProfiler::add_frame_metric(const Metric &in_metric) {
	last_metric = last_metric + 1 < frame_metrics.size() ? last_metric + 1 : 0;
	Metric &stored = frame_metrics.write[last_metric];
	stored = in_metric;

	Metric::Area *areas = stored.areas.ptrw();
	for (int i = 0; i < stored.areas.size(); i++) {
		areas[i].color_cache = ProfilerParts::signature_color(*this, areas[i].name);
	}
	ProfilerRules::set_area_paths(stored.areas);

	clear_button->set_disabled(false);
	_follow_cursor(stored.frame_number);

	ProfilerParts::start_if_stopped(frame_delay, 0.1);
	ProfilerParts::start_if_stopped(plot_delay, 0.1);
}

// Widens the frame number box to the new frame and moves to it unless seeking.
void EditorVisualProfiler::_follow_cursor(uint64_t in_newest_frame) {
	updating_frame = true;
	cursor_metric_edit->set_max(in_newest_frame);
	cursor_metric_edit->set_min(MAX(int64_t(in_newest_frame) - frame_metrics.size(), 0));
	if (!seeking) {
		cursor_metric_edit->set_value(in_newest_frame);
	}
	updating_frame = false;
}

void EditorVisualProfiler::clear() {
	frame_metrics.clear();
	frame_metrics.resize(ProfilerParts::history_size_setting());
	last_metric = -1;
	variables->clear();
	category_folding.clear();
	graph_limit = visual_profiler_target_msec();

	updating_frame = true;
	cursor_metric_edit->set_min(0);
	cursor_metric_edit->set_max(0);
	cursor_metric_edit->set_value(0);
	updating_frame = false;
	seeking = false;
}

String EditorVisualProfiler::_get_time_as_text(float in_time) {
	const String &lang = _get_locale();
	const int mode = display_mode->get_selected();
	if (mode == DISPLAY_FRAME_TIME) {
		return ProfilerParts::milliseconds_text(String::num(in_time, 2), lang);
	}
	if (mode == DISPLAY_FRAME_PERCENT) {
		const TranslationSystem *ts = TranslationSystem::get_singleton();
		return ts->format_number(String::num(in_time * 100 / graph_limit, 2), lang) + " " + ts->get_percent_sign(lang);
	}
	return "err";
}

void EditorVisualProfiler::_item_selected() {
	if (updating_frame) {
		return;
	}
	TreeItem *item = variables->get_selected();
	if (!item) {
		return;
	}
	selected_area = item->get_metadata(0);
	_update_plot();
}

void EditorVisualProfiler::_item_collapsed(TreeItem *in_item) {
	const StringName path = in_item->get_metadata(0);
	category_folding[path] = in_item->is_collapsed();
}

float EditorVisualProfiler::_get_peak(float Metric::Area::*in_time) const {
	float peak = 0;
	for (const Metric &metric : frame_metrics) {
		// The last area ends the frame, so its time is the frame's total.
		if (metric.valid && !metric.areas.is_empty()) {
			peak = MAX(peak, metric.areas[metric.areas.size() - 1].*in_time);
		}
	}
	return peak;
}

void EditorVisualProfiler::_paint_half(float Metric::Area::*in_time, float in_peak, int in_left) {
	const int half_width = graph_image.get_width() / 2;
	const ProfilerRules::SpanStyle style{ in_time, in_peak, selected_area };
	Vector<Color> column;
	column.resize(graph_image.get_height());

	for (int x = 0; x < half_width; x++) {
		column.fill(Color(0, 0, 0, 0));
		const int first = x * frame_metrics.size() / half_width;
		const int next = (x + 1) * frame_metrics.size() / half_width;
		// A column narrower than a frame still shows one.
		const int end = MAX(first + 1, MIN(next, int(frame_metrics.size())));
		for (int i = first; i < end; i++) {
			// The oldest frame sits just after the newest one in the ring.
			const Metric &metric = frame_metrics[(last_metric + 1 + i) % frame_metrics.size()];
			ProfilerRules::add_frame_spans(column, metric.areas, style);
		}
		for (int y = 0; y < column.size(); y++) {
			graph_image.set_pixel(in_left + x, y, ProfilerGraph::averaged(column[y], graph_image.get_background()));
		}
	}
}

void EditorVisualProfiler::_update_plot() {
	// The graph has no size yet when the profiler autostarts.
	const int w = graph->get_size().width + 1;
	const int h = graph->get_size().height + 1;
	graph_image.begin(w, h, get_theme_color("dark_color_2", EditorStringName(Editor)));

	float highest_cpu = _get_peak(&Metric::Area::cpu_time);
	float highest_gpu = _get_peak(&Metric::Area::gpu_time);
	if (highest_cpu > 0 || highest_gpu > 0) {
		if (frame_relative->is_pressed()) {
			highest_cpu = MAX(graph_limit, highest_cpu);
			highest_gpu = MAX(graph_limit, highest_gpu);
		}
		if (linked->is_pressed()) {
			highest_cpu = highest_gpu = MAX(highest_cpu, highest_gpu);
		}
		// Room above the tallest frame.
		graph_height_cpu = highest_cpu * 1.2;
		graph_height_gpu = highest_gpu * 1.2;
		_paint_half(&Metric::Area::cpu_time, graph_height_cpu, 0);
		_paint_half(&Metric::Area::gpu_time, graph_height_gpu, w / 2);
	}
	graph_image.show_in(graph);
}

void EditorVisualProfiler::_fill_group_row(TreeItem *in_row, const Metric::Area &in_area, float in_cpu_time, float in_gpu_time) {
	in_row->set_metadata(0, in_area.fullpath_cache);
	in_row->set_text(0, in_area.name.substr(1));
	// The running totals. The areas inside add theirs.
	in_row->set_metadata(1, in_cpu_time);
	in_row->set_metadata(2, in_gpu_time);
	if (category_folding.has(in_area.fullpath_cache)) {
		in_row->set_collapsed(category_folding[in_area.fullpath_cache]);
	}
}

void EditorVisualProfiler::_add_area_row(const Metric::Area &in_area, float in_cpu_time, float in_gpu_time, TreeFill &r_fill) {
	TreeItem *parent = r_fill.open_groups.is_empty() ? variables->get_root() : r_fill.open_groups.back()->get();
	TreeItem *row = variables->create_item(parent);

	for (TreeItem *group : r_fill.open_groups) {
		float total_cpu = group->get_metadata(1);
		float total_gpu = group->get_metadata(2);
		total_cpu += in_cpu_time;
		total_gpu += in_gpu_time;
		group->set_metadata(1, total_cpu);
		group->set_metadata(2, total_gpu);
	}

	row->set_icon(0, r_fill.area_icon);
	row->set_icon_modulate(0, in_area.color_cache);
	row->set_selectable(0, true);
	row->set_metadata(0, in_area.fullpath_cache);
	row->set_text(0, in_area.name);
	row->set_text(1, _get_time_as_text(in_cpu_time));
	row->set_metadata(1, in_area.cpu_time);
	row->set_text(2, _get_time_as_text(in_gpu_time));
	row->set_metadata(2, in_area.gpu_time);

	if (selected_area == in_area.fullpath_cache) {
		row->select(0);
		r_fill.selected = row;
	}
}

// Opens the groups around an item and scrolls to it.
void EditorVisualProfiler::_reveal(TreeItem *in_item) {
	for (TreeItem *node = in_item->get_parent(); node; node = node->get_parent()) {
		node->set_collapsed(false);
	}
	in_item->select(0);
	variables->ensure_cursor_is_visible();
}

void EditorVisualProfiler::_update_frame(bool in_focus_selected) {
	const int cursor_metric = _get_cursor_index();
	RETURN_IF_BAD_INDEX(cursor_metric, frame_metrics.size());

	updating_frame = true;
	variables->clear();
	variables->create_item();
	const Vector<Metric::Area> &areas = frame_metrics[cursor_metric].areas;

	TreeFill fill;
	fill.area_icon = get_editor_theme_icon(CACHED_NAME("TrackColor"));
	// The first and last areas only mark where the frame starts and ends.
	for (int i = 1; i < areas.size() - 1; i++) {
		const Metric::Area &area = areas[i];
		// An area lasts until the next one starts.
		const float cpu_time = areas[i + 1].cpu_time - area.cpu_time;
		const float gpu_time = areas[i + 1].gpu_time - area.gpu_time;
		if (area.name.begins_with("<")) {
			fill.open_groups.pop_back();
		} else if (area.name.begins_with(">")) {
			TreeItem *parent = fill.open_groups.is_empty() ? variables->get_root() : fill.open_groups.back()->get();
			TreeItem *group = variables->create_item(parent);
			_fill_group_row(group, area, cpu_time, gpu_time);
			fill.open_groups.push_back(group);
			fill.groups.push_back(group);
		} else {
			_add_area_row(area, cpu_time, gpu_time, fill);
		}
	}

	for (TreeItem *group : fill.groups) {
		group->set_text(1, _get_time_as_text(group->get_metadata(1)));
		group->set_text(2, _get_time_as_text(group->get_metadata(2)));
	}
	if (in_focus_selected && fill.selected) {
		_reveal(fill.selected);
	}
	updating_frame = false;
}

void EditorVisualProfiler::_update_button_text() {
	ProfilerParts::show_record_state(*this, activate);
}

void EditorVisualProfiler::_activate_pressed() {
	_update_button_text();
	// A new run starts from an empty history.
	if (activate->is_pressed()) {
		_clear_pressed();
		clear_button->set_disabled(false);
	}
	emit_signal(CACHED_NAME("enable_profiling"), activate->is_pressed());
}

void EditorVisualProfiler::_clear_pressed() {
	clear_button->set_disabled(true);
	clear();
	_update_plot();
}

void EditorVisualProfiler::_autostart_toggled(bool in_toggled_on) {
	EditorSettings::get_singleton()->set_project_metadata("debug_options", "autostart_visual_profiler", in_toggled_on);
	EditorRunBar::get_singleton()->update_profiler_autostart_indicator();
}

void EditorVisualProfiler::_update_theme() {
	activate->set_button_icon(get_editor_theme_icon(CACHED_NAME("Play")));
	clear_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Clear")));
	graph_background->set_color(get_theme_color(CACHED_NAME("dark_color_1"), EditorStringName(Editor)));
	if (last_metric > -1) {
		_update_plot();
	}
}

void EditorVisualProfiler::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_TRANSLATION_CHANGED: {
			if (is_ready()) {
				_update_frame();
			}
			[[fallthrough]];
		}
		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED:
		case NOTIFICATION_THEME_CHANGED: {
			_update_theme();
		} break;
	}
}

void EditorVisualProfiler::_draw_text(const GraphText &in_text, const Vector2 &in_position, const String &in_string) {
	graph->draw_string(in_text.font, in_position, in_string, HORIZONTAL_ALIGNMENT_LEFT, -1, in_text.font_size, in_text.color * Color(1, 1, 1, 0.75));
}

// The line across one half that marks the frame budget, with its value.
void EditorVisualProfiler::_draw_limit(const GraphText &in_text, const GraphHalf &in_half) {
	const Size2 size = graph->get_size();
	int height = graph_limit * size.y / in_half.height;
	// The line stays clear of the hardware names at the top.
	height = CLAMP(height, 0, size.y - (in_text.font->get_ascent(in_text.font_size) + 2) * 2);
	const int y = size.y - height - 1;
	graph->draw_line(Vector2(in_half.left, y), Vector2(in_half.right, y), in_text.color * Color(1, 1, 1, 0.5));

	const String limit = String::num(graph_limit, 2) + " ms";
	const real_t width = in_text.font->get_string_size(limit, HORIZONTAL_ALIGNMENT_LEFT, -1, in_text.font_size).x;
	_draw_text(in_text, Vector2(in_half.text_right - width - 2, y - 2), limit);
}

void EditorVisualProfiler::_graph_tex_draw() {
	if (last_metric < 0) {
		return;
	}
	GraphText text;
	text.font = get_theme_font(SCENE_NAME(font), CACHED_NAME("Label"));
	text.font_size = get_theme_font_size(SCENE_NAME(font_size), CACHED_NAME("Label"));
	text.color = get_theme_color(SCENE_NAME(font_color), EditorStringName(Editor));
	const Size2 size = graph->get_size();
	const int half_width = size.x / 2;

	if (seeking) {
		const int max_frames = frame_metrics.size();
		const int64_t first_visible = static_cast<int64_t>(frame_metrics[last_metric].frame_number) - max_frames + 1;
		const int frame = MAX(int(cursor_metric_edit->get_value() - first_visible), 0);
		const int x = frame * half_width / max_frames;
		graph->draw_line(Vector2(x, 0), Vector2(x, size.y), text.color);
		graph->draw_line(Vector2(x + half_width, 0), Vector2(x + half_width, size.y), text.color);
	}
	if (graph_height_cpu > 0) {
		_draw_limit(text, { graph_height_cpu, 0, real_t(half_width), half_width });
	}
	if (graph_height_gpu > 0) {
		_draw_limit(text, { graph_height_gpu, half_width, size.x, half_width * 2 });
	}

	const real_t indent = text.font->get_string_size("X", HORIZONTAL_ALIGNMENT_LEFT, -1, text.font_size).x;
	const real_t baseline = text.font->get_ascent(text.font_size) + 2;
	_draw_text(text, Vector2(indent, baseline), "CPU: " + cpu_name);
	_draw_text(text, Vector2(indent + size.width / 2, baseline), "GPU: " + gpu_name);
}

void EditorVisualProfiler::_graph_tex_mouse_exit() {
	graph->queue_redraw();
}

void EditorVisualProfiler::_cursor_metric_changed(double) {
	if (updating_frame) {
		return;
	}
	graph->queue_redraw();
	_update_frame();
}

// The ring index of the frame drawn at a pixel, or of the next one with data.
// Both halves of the graph show the same frames.
int EditorVisualProfiler::_get_valid_frame_at(int in_x) const {
	const int half_width = graph->get_size().width / 2;
	int column = in_x > half_width ? in_x - half_width : in_x;
	column = column * frame_metrics.size() / half_width;
	column = CLAMP(column, 0, int(frame_metrics.size()) - 1);

	int index = last_metric - (frame_metrics.size() - column - 1);
	while (index < 0) {
		index += frame_metrics.size();
	}
	for (int i = 0; i < frame_metrics.size(); i++) {
		if (frame_metrics[index].valid) {
			return index;
		}
		index = index + 1 < frame_metrics.size() ? index + 1 : 0;
	}
	return -1;
}

void EditorVisualProfiler::_select_area_at(const Vector2 &in_position, int in_metric) {
	const Size2 size = graph->get_size();
	const bool on_cpu = in_position.x < size.width * 0.5;
	const float time = (1.0 - (in_position.y / size.height)) * (on_cpu ? graph_height_cpu : graph_height_gpu);
	const StringName area = ProfilerRules::area_at(frame_metrics[in_metric].areas, on_cpu ? &Metric::Area::cpu_time : &Metric::Area::gpu_time, time);
	if (area != selected_area) {
		selected_area = area;
		_update_frame(true);
		_update_plot();
	}
}

void EditorVisualProfiler::_graph_tex_input(const Ref<InputEvent> &in_ev) {
	if (last_metric < 0) {
		return;
	}
	const Ref<InputEventMouse> mouse = in_ev;
	const Ref<InputEventMouseButton> mb = in_ev;
	const Ref<InputEventMouseMotion> mm = in_ev;
	const bool clicked = mb.is_valid() && mb->get_button_index() == MouseButton::LEFT && mb->is_pressed();
	if (!clicked && mm.is_null()) {
		return;
	}

	// A click or a left drag moves the cursor to the frame under the mouse.
	if (mb.is_valid() || mm->get_button_mask().has_flag(MouseButtonMask::LEFT)) {
		updating_frame = true;
		const int metric = _get_valid_frame_at(mouse->get_position().x);
		if (metric < 0) {
			return;
		}
		cursor_metric_edit->set_value(frame_metrics[metric].frame_number);
		updating_frame = false;
		seeking = true;
		if (!frame_delay->is_frame_enabled()) {
			frame_delay->set_wait_time(0.1);
			frame_delay->start();
		}
		_select_area_at(mouse->get_position(), metric);
	}
	graph->queue_redraw();
}

int EditorVisualProfiler::_get_cursor_index() const {
	if (last_metric < 0 || !frame_metrics[last_metric].valid) {
		return 0;
	}
	const int behind = frame_metrics[last_metric].frame_number - cursor_metric_edit->get_value();
	int index = last_metric - behind;
	while (index < 0) {
		index += frame_metrics.size();
	}
	return index;
}

void EditorVisualProfiler::disable_seeking() {
	seeking = false;
	graph->queue_redraw();
}

void EditorVisualProfiler::_combo_changed(int) {
	_update_frame();
	_update_plot();
}

void EditorVisualProfiler::register_members() {
	ADD_SIGNAL(MethodInfo("enable_profiling", PropertyInfo(Variant::BOOL, "enable")));
}

void EditorVisualProfiler::set_enabled(bool in_enable) {
	activate->set_disabled(!in_enable);
}

void EditorVisualProfiler::set_profiling(bool in_profiling) {
	activate->set_pressed(in_profiling);
	_update_button_text();
	emit_signal(CACHED_NAME("enable_profiling"), activate->is_pressed());
}

bool EditorVisualProfiler::is_profiling() {
	return activate->is_pressed();
}

CheckBox *EditorVisualProfiler::_add_graph_option(Control *in_parent, const String &in_text) {
	CheckBox *option = heap_new(CheckBox(in_text));
	option->set_pressed(true);
	in_parent->add_child(option);
	option->connect(SCENE_NAME(pressed), member_callable(this, &EditorVisualProfiler::_update_plot));
	return option;
}

void EditorVisualProfiler::_build_toolbar() {
	const ProfilerParts::Toolbar toolbar = ProfilerParts::add_toolbar(this);
	activate = ProfilerParts::add_record_button(toolbar.controls, member_callable(this, &EditorVisualProfiler::_activate_pressed));
	clear_button = ProfilerParts::add_clear_button(toolbar.controls, member_callable(this, &EditorVisualProfiler::_clear_pressed));
	ProfilerParts::add_autostart_toggle(toolbar.controls, "autostart_visual_profiler", member_callable(this, &EditorVisualProfiler::_autostart_toggled));

	display_mode = heap_new(OptionButton);
	// In DisplayTimeMode order.
	for (const char *mode : { TTRC("Frame Time (ms)"), TTRC("Frame %") }) {
		display_mode->add_item(mode);
	}
	display_mode->connect(SCENE_NAME(item_selected), member_callable(this, &EditorVisualProfiler::_combo_changed));
	ProfilerParts::add_captioned(toolbar.controls, TTRC("Measure:"), display_mode);

	frame_relative = _add_graph_option(toolbar.controls, TTRC("Fit to Frame"));
	linked = _add_graph_option(toolbar.controls, TTRC("Linked"));

	cursor_metric_edit = heap_new(SpinBox);
	cursor_metric_edit->set_h_size_flags(SIZE_FILL);
	ProfilerParts::add_captioned(toolbar.row, TTRC("Frame #:"), cursor_metric_edit)->set_v_size_flags(SIZE_SHRINK_BEGIN);
	cursor_metric_edit->connect(SCENE_NAME(value_changed), member_callable(this, &EditorVisualProfiler::_cursor_metric_changed));
}

void EditorVisualProfiler::_build_body() {
	HSplitContainer *split = heap_new(HSplitContainer);
	add_child(split);
	split->set_v_size_flags(SIZE_EXPAND_FILL);

	variables = ProfilerParts::add_timing_tree(split, 300, { TTRC("CPU"), 75 }, { TTRC("GPU"), 75 });
	variables->connect("cell_selected", member_callable(this, &EditorVisualProfiler::_item_selected));
	variables->connect("item_collapsed", member_callable(this, &EditorVisualProfiler::_item_collapsed));

	const ProfilerParts::GraphView view = ProfilerParts::add_graph(split);
	graph_background = view.background;
	graph = view.view;
	graph->connect(SCENE_NAME(draw), member_callable(this, &EditorVisualProfiler::_graph_tex_draw));
	graph->connect(SCENE_NAME(gui_input), member_callable(this, &EditorVisualProfiler::_graph_tex_input));
	graph->connect(SCENE_NAME(mouse_exited), member_callable(this, &EditorVisualProfiler::_graph_tex_mouse_exit));
}

EditorVisualProfiler::EditorVisualProfiler() {
	_build_toolbar();
	_build_body();
	frame_metrics.resize(ProfilerParts::history_size_setting());
	graph_limit = visual_profiler_target_msec();
	frame_delay = ProfilerParts::add_delay_timer(this, member_callable(this, &EditorVisualProfiler::_update_frame).bind(false));
	plot_delay = ProfilerParts::add_delay_timer(this, member_callable(this, &EditorVisualProfiler::_update_plot));
}
