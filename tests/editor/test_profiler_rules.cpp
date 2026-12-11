/**************************************************************************/
/*  test_profiler_rules.cpp                                               */

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_profiler_rules)

#ifdef TOOLS_ENABLED

#include "editor/debugger/profiler_rules.h"

namespace TestProfilerRules {

using Area = ProfilerRules::Area;
using Metric = EditorProfiler::Metric;

static Area profiled_area(const String &in_name, float in_time) {
	Area area;
	area.name = in_name;
	area.cpu_time = in_time;
	area.color_cache = Color(0.5, 0.25, 0, 1);
	return area;
}

static Vector<Area> grouped_areas() {
	Vector<Area> areas = { profiled_area(">Scene", 0), profiled_area("Depth", 1), profiled_area("<Scene", 3), profiled_area("Sky", 4), profiled_area("End", 6) };
	ProfilerRules::set_area_paths(areas);
	return areas;
}

static Metric category_frame(const String &in_signature, float in_total) {
	Metric metric;
	metric.valid = true;
	Metric::Category category;
	category.signature = in_signature;
	category.total_time = in_total;
	metric.categories.push_back(category);
	metric.index_signatures();
	return metric;
}

TEST_CASE("[Editor][Debugger] Profiler areas get the path of their groups") {
	const Vector<Area> areas = grouped_areas();
	CHECK(areas[0].fullpath_cache == StringName(">Scene"));
	CHECK(areas[1].fullpath_cache == StringName(">Scene/Depth"));
	CHECK(areas[2].fullpath_cache == StringName("<Scene"));
	CHECK(areas[3].fullpath_cache == StringName("Sky"));
}

TEST_CASE("[Editor][Debugger] A time on the profiler graph names its area") {
	const Vector<Area> areas = grouped_areas();
	// A span that only a group marker precedes has no name.
	CHECK(ProfilerRules::area_at(areas, &Area::cpu_time, 0.5) == StringName());
	CHECK(ProfilerRules::area_at(areas, &Area::cpu_time, 2) == areas[1].fullpath_cache);
	CHECK(ProfilerRules::area_at(areas, &Area::cpu_time, 3.5) == areas[1].fullpath_cache);
	CHECK(ProfilerRules::area_at(areas, &Area::cpu_time, 5) == areas[3].fullpath_cache);
	CHECK(ProfilerRules::area_at(areas, &Area::cpu_time, 6) == StringName());
}

TEST_CASE("[Editor][Debugger] A frame fills a graph column from the bottom") {
	Vector<Area> areas = { profiled_area("Sky", 0), profiled_area("End", 2) };
	ProfilerRules::set_area_paths(areas);
	Vector<Color> column;
	column.resize(8);
	column.fill(Color(0, 0, 0, 0));
	ProfilerRules::add_frame_spans(column, areas, { &Area::cpu_time, 4, StringName() });
	CHECK(column[3].a == 0);
	CHECK(column[4] == areas[0].color_cache);
	CHECK(column[7] == areas[0].color_cache);

	Vector<Color> selected_column;
	selected_column.resize(8);
	selected_column.fill(Color(0, 0, 0, 0));
	ProfilerRules::add_frame_spans(selected_column, areas, { &Area::cpu_time, 4, areas[0].fullpath_cache });
	CHECK(selected_column[7] == Color(1, 1, 1, 1));

	const ProfilerGraph::Pixel background{ 9, 9, 9, 255 };
	CHECK(ProfilerGraph::averaged(column[0], background).r == 9);
	CHECK(ProfilerGraph::averaged(column[4] + Color(1, 0.25, 0, 1), background).r == 191);
}

TEST_CASE("[Editor][Debugger] Script profiler CSV rows run from the oldest frame") {
	Vector<Metric> history;
	history.push_back(category_frame("late", 2));
	history.push_back(Metric()); // A slot no frame has filled.
	history.push_back(category_frame("early", 1));

	const Vector<Vector<String>> rows = ProfilerRules::script_csv(history, 0);
	REQUIRE(rows.size() == 3);
	CHECK(rows[0] == Vector<String>({ "late", "early" }));
	CHECK(rows[1] == Vector<String>({ "", "1.0" }));
	CHECK(rows[2] == Vector<String>({ "2.0", "" }));
	CHECK(ProfilerRules::script_csv(Vector<Metric>(), 0).is_empty());
}

TEST_CASE("[Editor][Debugger] A line graph column blends the lines that cross") {
	ProfilerGraph::PlotColumn column(4);
	const ProfilerGraph::Pixel background{ 9, 9, 9, 255 };
	column.add_run(2, 0, Color(1, 0, 0));
	column.add_run(1, 1, Color(0, 0, 1));
	column.add_run(3, 3, Color(0, 0, 0));
	CHECK(column.pixel(0, background).r == 255);
	CHECK(column.pixel(1, background).r == 127);
	CHECK(column.pixel(1, background).b == 127);
	CHECK(column.pixel(3, background).r == 9);
	column.clear();
	CHECK(column.pixel(0, background).r == 9);
}

TEST_CASE("[Editor][Debugger] A profiler graph zooms around the point it was given") {
	ProfilerGraph::Zoom zoom;
	CHECK_FALSE(zoom.is_zoomed());
	CHECK(zoom.shown(600) == 600);
	CHECK(zoom.first_shown(600) == 0);

	for (int i = 0; i < 20; i++) {
		zoom.zoom_in(i == 0 ? 500 : 0);
	}
	const int shown = zoom.shown(600);
	CHECK(shown < 600);
	CHECK(zoom.first_shown(600) == MIN(500 - shown / 2, 600 - shown));

	zoom.drag(1000);
	CHECK(zoom.has_whole_frame());
	zoom.move_by_whole_frames(600);
	CHECK_FALSE(zoom.has_whole_frame());
	CHECK(zoom.first_shown(600) == 0);

	for (int i = 0; i < 40; i++) {
		zoom.zoom_out();
	}
	CHECK_FALSE(zoom.is_zoomed());
}

} // namespace TestProfilerRules

#endif // TOOLS_ENABLED
