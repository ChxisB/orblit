/**************************************************************************/
/*  editor_profiler.cpp                                                   */

#include "editor_profiler.h"

#include "core/object/callable_mp.h"
#include "core/string/translation_system.h"
#include "editor/debugger/profiler_parts.h"
#include "editor/debugger/profiler_rules.h"
#include "editor/editor_string_names.h"
#include "editor/run/editor_run_bar.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/stage/timer.h"
#include "scene/ui/check_button.h"
#include "scene/ui/color_rect.h"
#include "scene/ui/flow_container.h"
#include "scene/ui/option_button.h"
#include "scene/ui/spin_box.h"
#include "scene/ui/split_container.h"
#include "scene/ui/texture_rect.h"

namespace {

// A drag with the middle or right button moves a zoomed graph.
bool is_profiler_pan_drag(const Ref<InputEventMouseMotion> &in_motion) {
	if (in_motion.is_null()) {
		return false;
	}
	const BitField<MouseButtonMask> held = in_motion->get_button_mask();
	return held.has_flag(MouseButtonMask::MIDDLE) || held.has_flag(MouseButtonMask::RIGHT);
}

} // namespace

void EditorProfiler::Metric::index_signatures() {
	Category *own_categories = categories.ptrw();
	for (int i = 0; i < categories.size(); i++) {
		Category &category = own_categories[i];
		category_ptrs[category.signature] = &category;
		Category::Item *own_items = category.items.ptrw();
		for (int j = 0; j < category.items.size(); j++) {
			item_ptrs[own_items[j].signature] = &own_items[j];
		}
	}
}

const EditorProfiler::Metric::Category *EditorProfiler::Metric::find_category(const StringName &in_signature) const {
	const HashMap<StringName, Category *>::ConstIterator found = category_ptrs.find(in_signature);
	return found ? found->value : nullptr;
}

const EditorProfiler::Metric::Category::Item *EditorProfiler::Metric::find_item(const StringName &in_signature) const {
	const HashMap<StringName, Category::Item *>::ConstIterator found = item_ptrs.find(in_signature);
	return found ? found->value : nullptr;
}

// Index 0 is the oldest stored frame.
const EditorProfiler::Metric &EditorProfiler::_get_frame_metric(int index) const {
	return frame_metrics[(frame_metrics.size() + last_metric - (total_metrics - 1) + index) % frame_metrics.size()];
}

void EditorProfiler::add_frame_metric(const Metric &in_metric, bool in_final) {
	last_metric = last_metric + 1 < frame_metrics.size() ? last_metric + 1 : 0;
	total_metrics = MIN(total_metrics + 1, int(frame_metrics.size()));
	frame_metrics.write[last_metric] = in_metric;
	frame_metrics.write[last_metric].index_signatures();

	clear_button->set_disabled(false);
	_follow_cursor(in_metric.frame_number);

	// The last frame of a capture shows at once. A running one redraws slowly.
	ProfilerParts::start_if_stopped(frame_delay, in_final ? 0.1 : 1);
	ProfilerParts::start_if_stopped(plot_delay, 0.1);
}

// Widens the frame number box to the new frame and moves to it unless seeking.
void EditorProfiler::_follow_cursor(int in_newest_frame) {
	updating_frame = true;
	cursor_metric_edit->set_editable(true);
	cursor_metric_edit->set_max(in_newest_frame);
	cursor_metric_edit->set_min(_get_frame_metric(0).frame_number);
	if (!seeking) {
		cursor_metric_edit->set_value(in_newest_frame);
	}
	updating_frame = false;
}

// The graph starts with the frame time lines ticked.
void EditorProfiler::_plot_frame_times() {
	plot_sigs.insert("physics_frame_time");
	plot_sigs.insert("category_frame_time");
}

void EditorProfiler::clear() {
	frame_metrics.clear();
	frame_metrics.resize(ProfilerParts::history_size_setting());
	total_metrics = 0;
	last_metric = -1;
	variables->clear();
	plot_sigs.clear();
	_plot_frame_times();
	display_internal_profiles->set_visible(GET_EDITOR_SETTING("debugger/profile_native_calls"));

	updating_frame = true;
	cursor_metric_edit->set_min(0);
	cursor_metric_edit->set_max(100); // Any range works, as long as it is not empty.
	cursor_metric_edit->set_value(0);
	cursor_metric_edit->set_editable(false);
	updating_frame = false;
	hover_metric = -1;
	seeking = false;

	_update_button_text();
	emit_signal(CACHED_NAME("enable_profiling"), activate->is_pressed());
}

String EditorProfiler::_get_share_as_text(float in_time, float in_whole) const {
	const String &lang = _get_locale();
	const TranslationSystem *ts = TranslationSystem::get_singleton();
	const float whole = in_whole == 0 ? 0.00001 : in_whole;
	return ts->format_number(String::num((in_time / whole) * 100, 1), lang) + ts->get_percent_sign(lang);
}

String EditorProfiler::_get_time_as_text(const Metric &in_metric, float in_time, int in_calls) {
	switch (display_mode->get_selected()) {
		case DISPLAY_FRAME_TIME:
			return ProfilerParts::milliseconds_text(rtos(in_time * 1000).pad_decimals(2), _get_locale());
		case DISPLAY_AVERAGE_TIME: {
			const String average = in_calls == 0 ? String("0.00") : rtos((in_time / in_calls) * 1000).pad_decimals(2);
			return ProfilerParts::milliseconds_text(average, _get_locale());
		}
		case DISPLAY_FRAME_PERCENT:
			return _get_share_as_text(in_time, in_metric.frame_time);
		case DISPLAY_PHYSICS_FRAME_PERCENT:
			return _get_share_as_text(in_time, in_metric.physics_frame_time);
	}
	return "err";
}

void EditorProfiler::_item_edited() {
	if (updating_frame) {
		return;
	}
	TreeItem *item = variables->get_edited();
	if (!item) {
		return;
	}
	const StringName signature = item->get_metadata(0);
	if (item->is_checked(0)) {
		plot_sigs.insert(signature);
	} else {
		plot_sigs.erase(signature);
	}
	_restart_frame_delay();
	_update_plot();
}

void EditorProfiler::_restart_frame_delay() {
	if (!frame_delay->is_frame_enabled()) {
		frame_delay->set_wait_time(0.1);
		frame_delay->start();
	}
}

void EditorProfiler::_item_collapsed(TreeItem *in_item) {
	if (!in_item) {
		return;
	}
	const StringName signature = in_item->get_metadata(0);
	if (in_item->is_collapsed()) {
		collapsed_categories.insert(signature);
	} else {
		collapsed_categories.erase(signature);
	}
}

float EditorProfiler::_get_item_time(const Metric::Category::Item &in_item) const {
	return display_time->get_selected() == DISPLAY_SELF_TIME ? in_item.self : in_item.total;
}

// The tallest value any ticked row reaches over the stored frames.
float EditorProfiler::_get_plot_peak() const {
	float peak = 0;
	for (int i = 0; i < total_metrics; i++) {
		const Metric &metric = _get_frame_metric(i);
		for (const StringName &signature : plot_sigs) {
			if (const Metric::Category *category = metric.find_category(signature)) {
				peak = MAX(category->total_time, peak);
			}
			if (const Metric::Category::Item *item = metric.find_item(signature)) {
				peak = MAX(_get_item_time(*item), peak);
			}
		}
	}
	return peak;
}

// A signature can name a category and an item. The item wins.
float EditorProfiler::_get_plot_value(const Metric &in_metric, const StringName &in_signature) const {
	if (const Metric::Category::Item *item = in_metric.find_item(in_signature)) {
		return _get_item_time(*item);
	}
	const Metric::Category *category = in_metric.find_category(in_signature);
	return category ? category->total_time : 0;
}

void EditorProfiler::_paint_lines(float in_peak) {
	const int w = graph_image.get_width();
	const int h = graph_image.get_height();
	const int shown = graph_zoom.shown(frame_metrics.size());
	const int first = graph_zoom.first_shown(frame_metrics.size());
	const int drawn = CLAMP(total_metrics - first, 0, shown);
	const int pixel_cols = (drawn * w) / shown - 1;

	// Theme colors are looked up once, not once for every pixel column.
	Vector<PlotLine> lines;
	for (const StringName &signature : plot_sigs) {
		lines.push_back({ signature, ProfilerParts::signature_color(*this, signature) });
	}

	ProfilerGraph::PlotColumn column(h);
	for (int x = 0; x < pixel_cols; x++) {
		const Metric &metric = _get_frame_metric((x * shown / w) + first);
		column.clear();
		for (PlotLine &line : lines) {
			const int height = CLAMP(int(_get_plot_value(metric, line.signature) * h / in_peak), 0, h - 1);
			// Joining to the column on the left keeps each line unbroken.
			const int from = line.previous < 0 ? height : line.previous;
			line.previous = height;
			column.add_run(h - from - 1, h - height - 1, line.color);
		}
		for (int y = 0; y < h; y++) {
			graph_image.set_pixel(x, y, column.pixel(y, graph_image.get_background()));
		}
	}
}

void EditorProfiler::_update_plot() {
	// The graph has no size yet when the profiler autostarts.
	const int w = MAX(1, graph->get_size().width);
	const int h = MAX(1, graph->get_size().height);
	graph_image.begin(w, h, get_theme_color(CACHED_NAME("dark_color_2"), EditorStringName(Editor)));
	const float peak = _get_plot_peak();
	if (peak > 0) {
		_paint_lines(peak * 1.2); // Room above the tallest line.
	}
	graph_image.show_in(graph);
}

void EditorProfiler::_show_plot_state(TreeItem *in_row, const StringName &in_signature) {
	if (plot_sigs.has(in_signature)) {
		in_row->set_checked(0, true);
		in_row->set_custom_color(0, ProfilerParts::signature_color(*this, in_signature));
	}
}

void EditorProfiler::_add_item_row(const Metric &in_metric, const Metric::Category::Item &in_item, TreeItem *in_category) {
	TreeItem *row = variables->create_item(in_category);
	row->set_cell_mode(0, TreeItem::CELL_MODE_CHECK);
	row->set_editable(0, true);
	row->set_text(0, in_item.name);
	row->set_auto_translate_mode(0, AUTO_TRANSLATE_MODE_DISABLED);
	row->set_metadata(0, in_item.signature);
	row->set_metadata(1, in_item.script);
	row->set_metadata(2, in_item.line);
	row->set_text_alignment(2, HORIZONTAL_ALIGNMENT_RIGHT);
	row->set_tooltip_text(0, in_item.name + "\n" + in_item.script + ":" + itos(in_item.line));

	float time = _get_item_time(in_item);
	// Hidden internal calls count as the caller's own time.
	if (display_time->get_selected() == DISPLAY_SELF_TIME && !display_internal_profiles->is_pressed()) {
		time += in_item.internal;
	}
	row->set_text(1, _get_time_as_text(in_metric, time, in_item.calls));
	row->set_text(2, itos(in_item.calls));
	_show_plot_state(row, in_item.signature);
}

void EditorProfiler::_add_category_row(const Metric &in_metric, const Metric::Category &in_category, TreeItem *in_root) {
	TreeItem *row = variables->create_item(in_root);
	row->set_cell_mode(0, TreeItem::CELL_MODE_CHECK);
	row->set_editable(0, true);
	row->set_metadata(0, in_category.signature);
	row->set_text(0, String(in_category.name));
	row->set_auto_translate_mode(0, AUTO_TRANSLATE_MODE_DISABLED);
	row->set_text(1, _get_time_as_text(in_metric, in_category.total_time, 1));
	if (collapsed_categories.has(in_category.signature)) {
		row->set_collapsed(true);
	}
	_show_plot_state(row, in_category.signature);

	const bool hide_internal = !display_internal_profiles->is_pressed() && in_category.name == "Script Functions";
	for (const Metric::Category::Item &item : in_category.items) {
		// A function that only ran internal code is internal itself.
		if (hide_internal && item.internal == item.total) {
			continue;
		}
		_add_item_row(in_metric, item, row);
	}
}

void EditorProfiler::_update_frame() {
	const int cursor_metric = cursor_metric_edit->get_value() - _get_frame_metric(0).frame_number;

	updating_frame = true;
	variables->clear();
	TreeItem *root = variables->create_item();
	const Metric &metric = _get_frame_metric(cursor_metric);
	for (const Metric::Category &category : metric.categories) {
		_add_category_row(metric, category, root);
	}
	updating_frame = false;
}

void EditorProfiler::_update_button_text() {
	ProfilerParts::show_record_state(*this, activate);
}

void EditorProfiler::_activate_pressed() {
	_update_button_text();
	if (activate->is_pressed()) {
		_clear_pressed();
	}
	emit_signal(CACHED_NAME("enable_profiling"), activate->is_pressed());
}

void EditorProfiler::_clear_pressed() {
	clear_button->set_disabled(true);
	clear();
	_update_plot();
}

void EditorProfiler::_internal_profiles_pressed() {
	_combo_changed(0);
}

void EditorProfiler::_autostart_toggled(bool in_toggled_on) {
	EditorSettings::get_singleton()->set_project_metadata("debug_options", "autostart_profiler", in_toggled_on);
	EditorRunBar::get_singleton()->update_profiler_autostart_indicator();
}

void EditorProfiler::_update_theme() {
	activate->set_button_icon(get_editor_theme_icon(CACHED_NAME("Play")));
	clear_button->set_button_icon(get_editor_theme_icon(CACHED_NAME("Clear")));
	graph_background->set_color(get_theme_color(CACHED_NAME("dark_color_1"), EditorStringName(Editor)));

	seek_line_color = get_theme_color(SCENE_NAME(font_color), EditorStringName(Editor));
	seek_line_color.a = 0.8;
	seek_line_hover_color = seek_line_color;
	seek_line_hover_color.a = 0.4;

	if (total_metrics > 0) {
		_update_plot();
	}
}

void EditorProfiler::_notification(int in_what) {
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

void EditorProfiler::_graph_tex_draw() {
	if (total_metrics == 0) {
		return;
	}
	const Size2 size = graph->get_size();
	if (seeking) {
		const int stored = cursor_metric_edit->get_value() - _get_frame_metric(0).frame_number;
		const int frame = stored - graph_zoom.first_shown(frame_metrics.size()) + 1;
		int x = (frame * size.width * graph_zoom.scale()) / frame_metrics.size();
		x = CLAMP(x, 0, size.width);
		graph->draw_line(Vector2(x, 0), Vector2(x, size.y), seek_line_color);
	}
	if (hover_metric > -1) {
		const int x = (2 * hover_metric + 1) * size.x / (2 * frame_metrics.size()) + 1;
		graph->draw_line(Vector2(x, 0), Vector2(x, size.y), seek_line_hover_color);
	}
}

void EditorProfiler::_graph_tex_mouse_exit() {
	hover_metric = -1;
	graph->queue_redraw();
}

void EditorProfiler::_cursor_metric_changed(double) {
	if (updating_frame) {
		return;
	}
	graph->queue_redraw();
	_update_frame();
}

// Stops at a stored frame and pauses the game so its values stay readable.
void EditorProfiler::_seek(int in_index) {
	updating_frame = true;
	if (in_index < total_metrics) {
		cursor_metric_edit->set_value(_get_frame_metric(in_index).frame_number);
	}
	updating_frame = false;

	if (activate->is_pressed() && !seeking) {
		emit_signal(CACHED_NAME("break_request"));
	}
	seeking = true;
	_restart_frame_delay();
}

void EditorProfiler::_hover_graph(const Ref<InputEventMouse> &in_mouse, bool in_seek) {
	const int pixel = in_mouse->get_position().x - 1;
	hover_metric = pixel * frame_metrics.size() / graph->get_size().width;

	int index = pixel * frame_metrics.size() / graph->get_size().width;
	index = index / graph_zoom.scale() + graph_zoom.first_shown(frame_metrics.size());
	index = CLAMP(index, 0, frame_metrics.size() - 1);
	if (in_seek) {
		_seek(index);
	}
}

void EditorProfiler::_pan_graph(real_t in_pixels) {
	const int shown = graph_zoom.shown(frame_metrics.size());
	graph_zoom.drag((float)in_pixels * shown / graph->get_size().width);
	if (graph_zoom.has_whole_frame()) {
		graph_zoom.move_by_whole_frames(frame_metrics.size());
		_update_plot();
	}
}

void EditorProfiler::_zoom_graph(MouseButton in_button, const Ref<InputEventMouse> &in_mouse) {
	if (in_button == MouseButton::WHEEL_DOWN) {
		graph_zoom.zoom_out();
		_update_plot();
	} else if (in_button == MouseButton::WHEEL_UP) {
		int center = in_mouse->get_position().x;
		center = center * frame_metrics.size() / graph->get_size().width;
		graph_zoom.zoom_in(center);
		_update_plot();
	}
}

void EditorProfiler::_graph_tex_input(const Ref<InputEvent> &in_ev) {
	if (last_metric < 0) {
		return;
	}
	const Ref<InputEventMouse> mouse = in_ev;
	const Ref<InputEventMouseButton> mb = in_ev;
	const Ref<InputEventMouseMotion> mm = in_ev;
	const MouseButton button = mb.is_valid() ? mb->get_button_index() : MouseButton();
	const bool clicked = mb.is_valid() && button == MouseButton::LEFT && mb->is_pressed();

	// A click or a left drag seeks. Plain motion only moves the hover line.
	if (clicked || mm.is_valid()) {
		_hover_graph(mouse, mb.is_valid() || mm->get_button_mask().has_flag(MouseButtonMask::LEFT));
	}
	if (graph_zoom.is_zoomed() && is_profiler_pan_drag(mm)) {
		_pan_graph(mm->get_relative().x);
	}
	_zoom_graph(button, mouse);
	graph->queue_redraw();
}

void EditorProfiler::disable_seeking() {
	seeking = false;
	graph->queue_redraw();
}

void EditorProfiler::_combo_changed(int) {
	_update_frame();
	_update_plot();
}

void EditorProfiler::register_members() {
	ADD_SIGNAL(MethodInfo("enable_profiling", PropertyInfo(Variant::BOOL, "enable")));
	ADD_SIGNAL(MethodInfo("break_request"));
}

void EditorProfiler::set_enabled(bool in_enable, bool in_clear) {
	activate->set_disabled(!in_enable);
	if (in_clear) {
		clear();
	}
}

void EditorProfiler::set_profiling(bool in_pressed) {
	activate->set_pressed(in_pressed);
	_update_button_text();
	emit_signal(CACHED_NAME("enable_profiling"), activate->is_pressed());
}

bool EditorProfiler::is_profiling() {
	return activate->is_pressed();
}

Vector<Vector<String>> EditorProfiler::get_data_as_csv() const {
	return ProfilerRules::script_csv(frame_metrics, last_metric);
}

void EditorProfiler::_build_toolbar() {
	const ProfilerParts::Toolbar toolbar = ProfilerParts::add_toolbar(this);
	activate = ProfilerParts::add_record_button(toolbar.controls, member_callable(this, &EditorProfiler::_activate_pressed));
	clear_button = ProfilerParts::add_clear_button(toolbar.controls, member_callable(this, &EditorProfiler::_clear_pressed));
	ProfilerParts::add_autostart_toggle(toolbar.controls, "autostart_profiler", member_callable(this, &EditorProfiler::_autostart_toggled));

	display_mode = heap_new(OptionButton);
	// In DisplayMode order.
	for (const char *mode : { TTRC("Frame Time (ms)"), TTRC("Average Time (ms)"), TTRC("Frame %"), TTRC("Physics Frame %") }) {
		display_mode->add_item(mode);
	}
	display_mode->connect(SCENE_NAME(item_selected), member_callable(this, &EditorProfiler::_combo_changed));
	ProfilerParts::add_captioned(toolbar.controls, TTRC("Measure:"), display_mode);

	display_time = heap_new(OptionButton);
	// TRANSLATORS: Profiler option. A function's time includes the functions it calls.
	display_time->add_item(TTRC("Inclusive"));
	// TRANSLATORS: Profiler option. A function's time leaves out the functions it calls.
	display_time->add_item(TTRC("Self"));
	display_time->set_tooltip_text(TTRC("Inclusive: Includes time from other functions called by this function.\nUse this to spot bottlenecks.\n\nSelf: Only count the time spent in the function itself, not in other functions called by that function.\nUse this to find individual functions to optimize."));
	display_time->connect(SCENE_NAME(item_selected), member_callable(this, &EditorProfiler::_combo_changed));
	ProfilerParts::add_captioned(toolbar.controls, TTRC("Time:"), display_time);

	display_internal_profiles = heap_new(CheckButton(TTRC("Display internal functions")));
	display_internal_profiles->set_visible(GET_EDITOR_SETTING("debugger/profile_native_calls"));
	display_internal_profiles->set_pressed(false);
	display_internal_profiles->connect(SCENE_NAME(pressed), member_callable(this, &EditorProfiler::_internal_profiles_pressed));
	toolbar.controls->add_child(display_internal_profiles);

	cursor_metric_edit = heap_new(SpinBox);
	cursor_metric_edit->set_h_size_flags(SIZE_FILL);
	cursor_metric_edit->set_value(0);
	cursor_metric_edit->set_editable(false);
	ProfilerParts::add_captioned(toolbar.row, TTRC("Frame #:"), cursor_metric_edit)->set_v_size_flags(SIZE_SHRINK_BEGIN);
	cursor_metric_edit->connect(SCENE_NAME(value_changed), member_callable(this, &EditorProfiler::_cursor_metric_changed));
}

void EditorProfiler::_build_body() {
	HSplitContainer *split = heap_new(HSplitContainer);
	add_child(split);
	split->set_v_size_flags(SIZE_EXPAND_FILL);

	variables = ProfilerParts::add_timing_tree(split, 320, { TTRC("Time"), 75 }, { TTRC("Calls"), 50 });
	variables->connect("item_edited", member_callable(this, &EditorProfiler::_item_edited));
	variables->connect("item_collapsed", member_callable(this, &EditorProfiler::_item_collapsed));

	const ProfilerParts::GraphView view = ProfilerParts::add_graph(split);
	graph_background = view.background;
	graph = view.view;
	graph->connect(SCENE_NAME(draw), member_callable(this, &EditorProfiler::_graph_tex_draw));
	graph->connect(SCENE_NAME(gui_input), member_callable(this, &EditorProfiler::_graph_tex_input));
	graph->connect(SCENE_NAME(mouse_exited), member_callable(this, &EditorProfiler::_graph_tex_mouse_exit));
}

EditorProfiler::EditorProfiler() {
	_build_toolbar();
	_build_body();
	frame_metrics.resize(ProfilerParts::history_size_setting());
	frame_delay = ProfilerParts::add_delay_timer(this, member_callable(this, &EditorProfiler::_update_frame));
	plot_delay = ProfilerParts::add_delay_timer(this, member_callable(this, &EditorProfiler::_update_plot));
	_plot_frame_times();
}
