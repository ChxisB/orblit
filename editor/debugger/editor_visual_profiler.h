/**************************************************************************/
/*  editor_visual_profiler.h                                              */

#pragma once

#include "editor/debugger/profiler_graph.h"
#include "scene/ui/box_container.h"
#include "scene/ui/tree.h"

class Button;
class CheckBox;
class ColorRect;
class Font;
class InputEvent;
class OptionButton;
class SpinBox;
class TextureRect;
class Timer;

// The visual profiler tab: CPU and GPU time per render area, frame by frame.
class EditorVisualProfiler : public VBoxContainer {
	ORBLIT_CLASS(EditorVisualProfiler, VBoxContainer);

public:
	struct Metric {
		bool valid = false;

		uint64_t frame_number = 0;

		// A point in the frame. Its times are measured from the frame's start.
		struct Area {
			String name;
			Color color_cache;
			StringName fullpath_cache;
			float cpu_time = 0;
			float gpu_time = 0;
		};

		Vector<Area> areas;
	};

	enum DisplayTimeMode {
		DISPLAY_FRAME_TIME,
		DISPLAY_FRAME_PERCENT,
	};

private:
	// How text and lines on the graph are drawn.
	struct GraphText {
		Ref<Font> font;
		int font_size = 0;
		Color color;
	};

	// The CPU or the GPU side of the graph.
	struct GraphHalf {
		float height = 0; // The time at the top edge.
		int left = 0;
		real_t right = 0;
		int text_right = 0;
	};

	// What filling the tree remembers on the way down.
	struct TreeFill {
		List<TreeItem *> open_groups;
		Vector<TreeItem *> groups;
		TreeItem *selected = nullptr;
		Ref<Texture2D> area_icon;
	};

	Button *activate = nullptr;
	Button *clear_button = nullptr;
	CheckBox *frame_relative = nullptr;
	CheckBox *linked = nullptr;
	OptionButton *display_mode = nullptr;
	SpinBox *cursor_metric_edit = nullptr;
	Tree *variables = nullptr;
	ColorRect *graph_background = nullptr;
	TextureRect *graph = nullptr;

	ProfilerGraph::Canvas graph_image;

	Vector<Metric> frame_metrics; // A ring of the last frames.
	int last_metric = -1;

	StringName selected_area;
	HashMap<StringName, bool> category_folding;

	bool updating_frame = false;
	bool seeking = false;

	float graph_height_cpu = 1.0f;
	float graph_height_gpu = 1.0f;
	float graph_limit = 1000.0f / 60;

	String cpu_name;
	String gpu_name;

	Timer *frame_delay = nullptr;
	Timer *plot_delay = nullptr;

	void _build_toolbar();
	void _build_body();
	CheckBox *_add_graph_option(Control *in_parent, const String &in_text);
	void _update_theme();
	void _update_button_text();

	void _follow_cursor(uint64_t in_newest_frame);
	void _update_frame(bool in_focus_selected = false);
	void _add_area_row(const Metric::Area &in_area, float in_cpu_time, float in_gpu_time, TreeFill &r_fill);
	void _fill_group_row(TreeItem *in_row, const Metric::Area &in_area, float in_cpu_time, float in_gpu_time);
	void _reveal(TreeItem *in_item);
	String _get_time_as_text(float in_time);

	void _activate_pressed();
	void _clear_pressed();
	void _autostart_toggled(bool in_toggled_on);
	void _item_selected();
	void _item_collapsed(TreeItem *in_item);
	void _cursor_metric_changed(double);
	void _combo_changed(int);

	void _update_plot();
	[[nodiscard]] float _get_peak(float Metric::Area::*in_time) const;
	void _paint_half(float Metric::Area::*in_time, float in_peak, int in_left);

	void _graph_tex_draw();
	void _draw_limit(const GraphText &in_text, const GraphHalf &in_half);
	void _draw_text(const GraphText &in_text, const Vector2 &in_position, const String &in_string);
	void _graph_tex_mouse_exit();
	void _graph_tex_input(const Ref<InputEvent> &in_ev);
	[[nodiscard]] int _get_valid_frame_at(int in_x) const;
	void _select_area_at(const Vector2 &in_position, int in_metric);

	int _get_cursor_index() const;

protected:
	void _notification(int in_what);
	static void register_members();

public:
	void set_hardware_info(const String &in_cpu_name, const String &in_gpu_name);
	void add_frame_metric(const Metric &in_metric);
	void set_enabled(bool in_enable);
	void set_profiling(bool in_profiling);
	bool is_profiling();
	bool is_seeking() { return seeking; }
	void disable_seeking();

	void clear();

	EditorVisualProfiler();
};
