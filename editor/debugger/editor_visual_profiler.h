/**************************************************************************/
/*  editor_visual_profiler.h                                              */

#pragma once

#include "scene/ui/box_container.h"
#include "scene/ui/button.h"
#include "scene/ui/check_box.h"
#include "scene/ui/option_button.h"
#include "scene/ui/spin_box.h"
#include "scene/ui/split_container.h"
#include "scene/ui/texture_rect.h"
#include "scene/ui/tree.h"

class ImageTexture;
class ColorRect;

class EditorVisualProfiler : public VBoxContainer {
	ORBLIT_CLASS(EditorVisualProfiler, VBoxContainer);

public:
	struct Metric {
		bool valid = false;

		uint64_t frame_number = 0;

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
	Button *activate = nullptr;
	Button *clear_button = nullptr;

	TextureRect *graph = nullptr;
	Ref<ImageTexture> graph_texture;
	Vector<uint8_t> graph_image;
	ColorRect *graph_background = nullptr;
	Tree *variables = nullptr;
	HSplitContainer *h_split = nullptr;
	CheckBox *frame_relative = nullptr;
	CheckBox *linked = nullptr;

	OptionButton *display_mode = nullptr;

	SpinBox *cursor_metric_edit = nullptr;

	Vector<Metric> frame_metrics;
	int last_metric = -1;

	int hover_metric = -1;

	StringName selected_area;
	HashMap<StringName, bool> category_folding;

	bool updating_frame = false;

	float graph_height_cpu = 1.0f;
	float graph_height_gpu = 1.0f;

	float graph_limit = 1000.0f / 60;

	String cpu_name;
	String gpu_name;

	bool seeking = false;

	Timer *frame_delay = nullptr;
	Timer *plot_delay = nullptr;

	void _update_button_text();

	void _update_frame(bool in_focus_selected = false);

	void _activate_pressed();
	void _clear_pressed();
	void _autostart_toggled(bool in_toggled_on);

	String _get_time_as_text(float in_time);

	//void _make_metric_ptrs(Metric &m);
	void _item_selected();
	void _item_collapsed(TreeItem *in_item);

	void _update_plot();

	void _graph_tex_mouse_exit();

	void _graph_tex_draw();
	void _graph_tex_input(const Ref<InputEvent> &in_ev);

	int _get_cursor_index() const;

	Color _get_color_from_signature(const StringName &in_signature) const;

	void _cursor_metric_changed(double);

	void _combo_changed(int);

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

	Vector<Vector<String>> get_data_as_csv() const;

	EditorVisualProfiler();
};
