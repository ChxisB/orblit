/**************************************************************************/
/*  editor_profiler.h                                                     */

#pragma once

#include "editor/debugger/profiler_graph.h"
#include "scene/ui/box_container.h"
#include "scene/ui/tree.h"

class Button;
class CheckButton;
class ColorRect;
class InputEventMouse;
class OptionButton;
class SpinBox;
class TextureRect;
class Timer;

// The script profiler tab: a tree of timings and a graph of the ticked rows.
class EditorProfiler : public VBoxContainer {
	ORBLIT_CLASS(EditorProfiler, VBoxContainer);

public:
	struct Metric {
		bool valid = false;

		int frame_number = 0;
		float frame_time = 0;
		float process_time = 0;
		float physics_time = 0;
		float physics_frame_time = 0;

		struct Category {
			StringName signature;
			String name;
			float total_time = 0; // The whole category.

			struct Item {
				StringName signature;
				String name;
				String script;
				int line = 0;
				float self = 0;
				float total = 0;
				float internal = 0;
				int calls = 0;
			};

			Vector<Item> items;
		};

		Vector<Category> categories;

		HashMap<StringName, Category *> category_ptrs;
		HashMap<StringName, Category::Item *> item_ptrs;

		// Points the two maps at this metric's own categories and items.
		void index_signatures();
		[[nodiscard]] const Category *find_category(const StringName &in_signature) const;
		[[nodiscard]] const Category::Item *find_item(const StringName &in_signature) const;
	};

	enum DisplayMode {
		DISPLAY_FRAME_TIME,
		DISPLAY_AVERAGE_TIME,
		DISPLAY_FRAME_PERCENT,
		DISPLAY_PHYSICS_FRAME_PERCENT,
	};

	enum DisplayTime {
		DISPLAY_TOTAL_TIME,
		DISPLAY_SELF_TIME,
	};

private:
	struct PlotLine {
		StringName signature;
		Color color;
		int previous = -1; // Height in the column to the left. None at first.
	};

	Color seek_line_color;
	Color seek_line_hover_color;

	Button *activate = nullptr;
	Button *clear_button = nullptr;
	CheckButton *display_internal_profiles = nullptr;
	OptionButton *display_mode = nullptr;
	OptionButton *display_time = nullptr;
	SpinBox *cursor_metric_edit = nullptr;
	Tree *variables = nullptr;
	ColorRect *graph_background = nullptr;
	TextureRect *graph = nullptr;

	ProfilerGraph::Canvas graph_image;
	ProfilerGraph::Zoom graph_zoom;

	HashSet<StringName> plot_sigs;
	HashSet<StringName> collapsed_categories;

	// A ring of the last frames. total_metrics says how many slots are filled.
	Vector<Metric> frame_metrics;
	int total_metrics = 0;
	int last_metric = -1;

	bool updating_frame = false;
	bool seeking = false;
	int hover_metric = -1;

	Timer *frame_delay = nullptr;
	Timer *plot_delay = nullptr;

	void _build_toolbar();
	void _build_body();
	void _update_theme();
	void _update_button_text();
	void _plot_frame_times();

	void _follow_cursor(int in_newest_frame);
	void _update_frame();
	void _add_category_row(const Metric &in_metric, const Metric::Category &in_category, TreeItem *in_root);
	void _add_item_row(const Metric &in_metric, const Metric::Category::Item &in_item, TreeItem *in_category);
	void _show_plot_state(TreeItem *in_row, const StringName &in_signature);
	String _get_time_as_text(const Metric &in_metric, float in_time, int in_calls);
	String _get_share_as_text(float in_time, float in_whole) const;

	void _activate_pressed();
	void _clear_pressed();
	void _autostart_toggled(bool in_toggled_on);
	void _internal_profiles_pressed();
	void _item_edited();
	void _item_collapsed(TreeItem *in_item);
	void _cursor_metric_changed(double);
	void _combo_changed(int);
	void _restart_frame_delay();

	void _update_plot();
	[[nodiscard]] float _get_item_time(const Metric::Category::Item &in_item) const;
	[[nodiscard]] float _get_plot_peak() const;
	[[nodiscard]] float _get_plot_value(const Metric &in_metric, const StringName &in_signature) const;
	void _paint_lines(float in_peak);

	void _graph_tex_draw();
	void _graph_tex_mouse_exit();
	void _graph_tex_input(const Ref<InputEvent> &in_ev);
	void _hover_graph(const Ref<InputEventMouse> &in_mouse, bool in_seek);
	void _seek(int in_index);
	void _pan_graph(real_t in_pixels);
	void _zoom_graph(MouseButton in_button, const Ref<InputEventMouse> &in_mouse);

	const Metric &_get_frame_metric(int index) const;

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void add_frame_metric(const Metric &in_metric, bool in_final = false);
	void set_enabled(bool in_enable, bool in_clear = true);
	void set_profiling(bool in_pressed);
	bool is_profiling();
	bool is_seeking() { return seeking; }
	void disable_seeking();

	void clear();

	Vector<Vector<String>> get_data_as_csv() const;

	EditorProfiler();
};
