/**************************************************************************/
/*  editor_performance_profiler.h                                         */

#pragma once

#include "core/containers/hash_map.h"
#include "scene/ui/control.h"
#include "scene/ui/label.h"
#include "scene/ui/split_container.h"
#include "scene/ui/tree.h"
#include "startup/performance.h"

class EditorPerformanceProfiler : public HSplitContainer {
	ORBLIT_CLASS(EditorPerformanceProfiler, HSplitContainer);

private:
	class Monitor {
	public:
		String name;
		String base;
		List<float> history;
		float max = 0.0f;
		TreeItem *item = nullptr;
		Performance::MonitorType type = Performance::MONITOR_TYPE_QUANTITY;
		int frame_index = 0;

		Monitor() {}
		Monitor(const String &in_name_arg, const String &in_base, int in_frame_index, Performance::MonitorType in_type_arg, TreeItem *in_item);
		void reset();
	};

	HashMap<StringName, Monitor> monitors;

	HashMap<StringName, TreeItem *> base_map;
	Tree *monitor_tree = nullptr;
	Control *monitor_draw = nullptr;
	Label *info_message = nullptr;
	StringName marker_key;
	int marker_frame = 0;
	const int MARGIN = 4;
	const int POINT_SEPARATION = 5;
	const int MARKER_MARGIN = 2;

	String _format_label(float in_value, Performance::MonitorType in_type_arg) const;
	void _update_monitor_value(Monitor *in_monitor, float in_value);
	void _monitor_select();
	void _monitor_draw();
	void _build_monitor_tree();
	TreeItem *_get_monitor_base(const StringName &in_base_name);
	TreeItem *_create_monitor_item(const StringName &in_monitor_name, TreeItem *in_base);
	void _marker_input(const Ref<InputEvent> &in_event);

protected:
	void _notification(int in_what);

public:
	void reset();
	void update_monitors(const Vector<StringName> &in_names, const PackedInt32Array &in_types);
	void add_profile_frame(const Vector<float> &in_values_arg);
	List<float> *get_monitor_data(const StringName &in_name_arg);
	EditorPerformanceProfiler();
};
