/**************************************************************************/
/*  profiler_rules.cpp                                                    */

#include "editor/debugger/profiler_rules.h"

namespace ProfilerRules {

namespace {

using Metric = EditorProfiler::Metric;

HashMap<StringName, int> signature_columns(const Vector<Metric> &in_history) {
	HashMap<StringName, int> columns;
	const auto add = [&columns](const StringName &in_signature) {
		if (!columns.has(in_signature)) {
			const int next = columns.size();
			columns.insert(in_signature, next);
		}
	};
	for (const Metric &metric : in_history) {
		if (!metric.valid) {
			continue;
		}
		for (const KeyValue<StringName, Metric::Category *> &category : metric.category_ptrs) {
			add(category.key);
		}
		for (const KeyValue<StringName, Metric::Category::Item *> &item : metric.item_ptrs) {
			add(item.key);
		}
	}
	return columns;
}

// Cells for signatures this frame did not report stay empty.
Vector<String> csv_row(const Metric &in_metric, const HashMap<StringName, int> &in_columns) {
	Vector<String> row;
	row.resize(in_columns.size());
	for (const KeyValue<StringName, Metric::Category *> &category : in_metric.category_ptrs) {
		row.write[in_columns[category.key]] = String::num_real(category.value->total_time);
	}
	for (const KeyValue<StringName, Metric::Category::Item *> &item : in_metric.item_ptrs) {
		row.write[in_columns[item.key]] = String::num_real(item.value->total);
	}
	return row;
}

bool is_group_marker(const String &in_name) {
	return in_name[0] == '<' || in_name[0] == '>';
}

} // namespace

Vector<Vector<String>> script_csv(const Vector<Metric> &in_history, int in_newest) {
	Vector<Vector<String>> rows;
	if (in_history.is_empty()) {
		return rows;
	}
	const HashMap<StringName, int> columns = signature_columns(in_history);
	Vector<String> header;
	header.resize(columns.size());
	for (const KeyValue<StringName, int> &column : columns) {
		header.write[column.value] = column.key;
	}
	rows.push_back(header);

	// The history is a ring, so the oldest frame follows the newest.
	int index = in_newest;
	for (int i = 0; i < in_history.size(); i++) {
		index++;
		if (index >= in_history.size()) {
			index = 0;
		}
		const Metric &metric = in_history[index];
		if (metric.valid) {
			rows.push_back(csv_row(metric, columns));
		}
	}
	return rows;
}

void set_area_paths(Vector<Area> &r_areas) {
	List<String> open_groups;
	Area *areas = r_areas.ptrw();
	for (int i = 0; i < r_areas.size(); i++) {
		const String &name = areas[i].name;
		// ">" opens a group and "<" closes the innermost one.
		if (name[0] == '<') {
			open_groups.pop_back();
		}
		const String path = open_groups.is_empty() ? name : open_groups.back()->get() + name;
		if (name[0] == '>') {
			open_groups.push_back(path + "/");
		}
		areas[i].fullpath_cache = path;
	}
}

void add_frame_spans(Vector<Color> &r_column, const Vector<Area> &in_areas, const SpanStyle &in_style) {
	const int height = r_column.size();
	Color *column = r_column.ptrw();
	int bottom = 0;
	for (int i = 1; i < in_areas.size(); i++) {
		const int top = CLAMP(int(in_areas[i].*in_style.time * height / in_style.peak), 0, height - 1);
		const Area &start = in_areas[i - 1];
		const Color color = in_style.selected == start.fullpath_cache ? Color(1, 1, 1, 1) : start.color_cache;
		for (int row = bottom; row < top; row++) {
			column[height - row - 1] += color;
		}
		bottom = top;
	}
}

StringName area_at(const Vector<Area> &in_areas, float Area::*in_time, float in_value) {
	int named = -1; // The last area so far that is not a group marker.
	for (int i = 0; i < in_areas.size() - 1; i++) {
		if (!is_group_marker(in_areas[i].name)) {
			named = i;
		}
		if (in_areas[i + 1].*in_time > in_value) {
			return named == -1 ? StringName() : in_areas[named].fullpath_cache;
		}
	}
	return StringName();
}

} // namespace ProfilerRules
