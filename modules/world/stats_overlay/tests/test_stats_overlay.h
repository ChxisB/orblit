/**************************************************************************/
/*  test_stats_overlay.h                                                  */

#pragma once

#include "../stats_overlay.h"

#include "core/config/engine.h"
#include "core/input/input_event.h"
#include "core/input/input_map.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "startup/performance.h"
#include "tests/test_macros.h"

namespace TestStatsOverlay {

// Holds an overlay in the stage for one test and frees it at the end. The engine makes its
// Performance in the main setup, which the test binary skips, so each test makes its own. The
// test binary has no rendering server and the render monitors would dereference it, so a test
// asks for them by name.
struct Held {
	Performance *performance = heap_new(Performance);
	StatsOverlay *overlay = heap_new(StatsOverlay);

	explicit Held(BitField<StatsOverlay::Section> in_sections = StatsOverlay::SECTION_FRAME | StatsOverlay::SECTION_MEMORY) {
		overlay->set_sections(in_sections);
		Stage::get_singleton()->get_root()->add_child(overlay);
	}
	~Held() {
		heap_delete(overlay);
		heap_delete(performance);
	}

	static void frame(double in_delta_arg) { Stage::get_singleton()->process(in_delta_arg); }
};

StatsSample _sample() {
	StatsSample sample;
	sample.fps = 60.0;
	sample.average_ms = 16.7;
	sample.worst_ms = 18.2;
	sample.process_ms = 1.2;
	sample.physics_ms = 0.4;
	sample.draw_calls = 120;
	sample.objects = 45;
	sample.primitives = 9000;
	sample.video_memory = 3 * 1024 * 1024;
	sample.static_memory = 5 * 1024 * 1024;
	sample.static_peak = 6 * 1024 * 1024;
	sample.entities = 80;
	sample.orphans = 2;
	sample.bodies = 7;
	sample.pairs = 3;
	sample.islands = 4;
	return sample;
}

Ref<InputEventAction> _press(const StringName &in_action_arg) {
	Ref<InputEventAction> event;
	event.instantiate();
	event->set_action(in_action_arg);
	event->set_pressed(true);
	return event;
}

// The input state outlives an erased action, so every test adds a fresh name.
StringName _fresh_action() {
	static int serial = 0;
	const StringName action = "stats_overlay_test_" + itos(serial++);
	InputMap::get_singleton()->add_action(action);
	return action;
}

TEST_CASE("[FrameWindow] A window reports the rate, average and worst frame") {
	FrameWindow window;
	window.add(0.01);
	window.add(0.02);
	window.add(0.03);

	CHECK(window.get_fps() == doctest::Approx(50.0));
	CHECK(window.get_average_ms() == doctest::Approx(20.0));
	CHECK(window.get_worst_ms() == doctest::Approx(30.0));
}

TEST_CASE("[FrameWindow] An empty window reads zero and is never due") {
	FrameWindow window;

	CHECK(window.get_fps() == 0.0);
	CHECK(window.get_average_ms() == 0.0);
	CHECK(window.get_worst_ms() == 0.0);
	CHECK_FALSE(window.is_due(0.0));
}

TEST_CASE("[FrameWindow] A window is due once the interval has passed and reset clears it") {
	FrameWindow window;
	window.add(0.2);
	CHECK_FALSE(window.is_due(0.5));
	window.add(0.3);
	CHECK(window.is_due(0.5));

	window.reset();
	CHECK_FALSE(window.is_due(0.5));
	CHECK(window.get_worst_ms() == 0.0);
}

TEST_CASE("[FrameWindow] A negative delta counts as a zero length frame") {
	FrameWindow window;
	window.add(-1.0);

	CHECK(window.get_fps() == 0.0);
	CHECK(window.get_worst_ms() == 0.0);
}

TEST_CASE("[StatsOverlay] The frame section prints the rate and the times") {
	const String text = StatsOverlay::format(_sample(), StatsOverlay::SECTION_FRAME);

	CHECK(text == "60 FPS  16.7 ms avg  18.2 ms worst\nProcess 1.2 ms  Physics 0.4 ms");
}

TEST_CASE("[StatsOverlay] The render and memory sections print counts and sizes") {
	const StatsSample sample = _sample();

	CHECK(StatsOverlay::format(sample, StatsOverlay::SECTION_RENDER) == vformat("Draw calls 120  Objects 45  Primitives 9000\nVideo memory %s", String::humanize_size(sample.video_memory)));
	CHECK(StatsOverlay::format(sample, StatsOverlay::SECTION_MEMORY) == vformat("Memory %s  Peak %s", String::humanize_size(sample.static_memory), String::humanize_size(sample.static_peak)));
}

TEST_CASE("[StatsOverlay] The scene and physics sections print their counts") {
	const StatsSample sample = _sample();

	CHECK(StatsOverlay::format(sample, StatsOverlay::SECTION_SCENE) == "Entities 80  Orphans 2");
	CHECK(StatsOverlay::format(sample, StatsOverlay::SECTION_PHYSICS) == "Bodies 7  Pairs 3  Islands 4");
}

TEST_CASE("[StatsOverlay] A section shows only when its flag is set") {
	const StatsSample sample = _sample();
	const struct {
		StatsOverlay::Section section;
		const char *needle;
	} cases[] = {
		{ StatsOverlay::SECTION_FRAME, "FPS" },
		{ StatsOverlay::SECTION_RENDER, "Draw calls" },
		{ StatsOverlay::SECTION_MEMORY, "Peak" },
		{ StatsOverlay::SECTION_SCENE, "Entities" },
		{ StatsOverlay::SECTION_PHYSICS, "Bodies" },
	};
	for (const auto &shown : cases) {
		const String text = StatsOverlay::format(sample, shown.section);
		for (const auto &other : cases) {
			CHECK(text.contains(other.needle) == (other.section == shown.section));
		}
	}
}

TEST_CASE("[StatsOverlay] Sections print in a fixed order and none prints nothing") {
	const StatsSample sample = _sample();
	const int all = StatsOverlay::SECTION_FRAME | StatsOverlay::SECTION_RENDER | StatsOverlay::SECTION_MEMORY | StatsOverlay::SECTION_SCENE | StatsOverlay::SECTION_PHYSICS;
	const String text = StatsOverlay::format(sample, all);

	CHECK(text.split("\n").size() == 7);
	CHECK(text.find("FPS") < text.find("Draw calls"));
	CHECK(text.find("Peak") < text.find("Entities"));
	CHECK(text.find("Entities") < text.find("Bodies"));
	CHECK(StatsOverlay::format(sample, 0).is_empty());
}

TEST_CASE("[Stage][StatsOverlay] The text appears once the refresh interval has passed") {
	Held held;
	held.overlay->set_refresh_interval(0.25);

	Held::frame(0.1);
	Held::frame(0.1);
	CHECK(held.overlay->get_text().is_empty());

	Held::frame(0.1);
	CHECK(held.overlay->get_text().begins_with("10 FPS  100.0 ms avg"));
}

TEST_CASE("[Stage][StatsOverlay] A hidden overlay does no frame work") {
	Held held;
	held.overlay->set_refresh_interval(0.05);
	CHECK(held.overlay->is_frame_enabled());

	held.overlay->hide();
	CHECK_FALSE(held.overlay->is_frame_enabled());
	Held::frame(1.0);
	CHECK(held.overlay->get_text().is_empty());

	held.overlay->show();
	CHECK(held.overlay->is_frame_enabled());
}

TEST_CASE("[Stage][StatsOverlay] A hidden parent stops the overlay too") {
	Control *parent = heap_new(Control);
	StatsOverlay *overlay = heap_new(StatsOverlay);
	parent->add_child(overlay);
	Stage::get_singleton()->get_root()->add_child(parent);
	CHECK(overlay->is_frame_enabled());

	parent->hide();
	CHECK_FALSE(overlay->is_frame_enabled());
	parent->show();
	CHECK(overlay->is_frame_enabled());

	heap_delete(parent);
}

TEST_CASE("[Stage][StatsOverlay] The sections property picks what the text holds") {
	Held held;
	held.overlay->set_refresh_interval(0.05);
	held.overlay->set_sections(StatsOverlay::SECTION_MEMORY);

	Held::frame(0.1);
	CHECK(held.overlay->get_text().begins_with("Memory "));
	CHECK_FALSE(held.overlay->get_text().contains("FPS"));
}

TEST_CASE("[Stage][StatsOverlay] The scene and physics sections read the engine monitors") {
	Held held(StatsOverlay::SECTION_SCENE | StatsOverlay::SECTION_PHYSICS);
	held.overlay->set_refresh_interval(0.05);

	Held::frame(0.1);
	CHECK(held.overlay->get_text().begins_with("Entities "));
	CHECK(held.overlay->get_text().contains("\nBodies "));
}

TEST_CASE("[Stage][StatsOverlay] The toggle action shows and hides the overlay") {
	const StringName action = _fresh_action();
	Held held;
	CHECK_FALSE(held.overlay->is_input_enabled());

	held.overlay->set_toggle_action(action);
	CHECK(held.overlay->is_input_enabled());
	CHECK(held.overlay->is_visible());

	Stage::get_singleton()->get_root()->push_input(_press(action));
	CHECK_FALSE(held.overlay->is_visible());
	Stage::get_singleton()->get_root()->push_input(_press(action));
	CHECK(held.overlay->is_visible());

	held.overlay->set_toggle_action(StringName());
	CHECK_FALSE(held.overlay->is_input_enabled());
	InputMap::get_singleton()->erase_action(action);
}

TEST_CASE("[Stage][StatsOverlay] A toggle action missing from the input map does nothing") {
	Held held;
	held.overlay->set_toggle_action("stats_overlay_missing_action");

	Stage::get_singleton()->get_root()->push_input(_press("stats_overlay_missing_action"));
	CHECK(held.overlay->is_visible());
}

TEST_CASE("[Stage][StatsOverlay] The refresh interval has a floor") {
	StatsOverlay *overlay = heap_new(StatsOverlay);
	overlay->set_refresh_interval(0.0);

	CHECK(overlay->get_refresh_interval() == doctest::Approx(0.05));
	heap_delete(overlay);
}

TEST_CASE("[Stage][StatsOverlay] The text property is hidden and not saved") {
	StatsOverlay *overlay = heap_new(StatsOverlay);
	List<PropertyInfo> properties;
	overlay->get_property_list(&properties);

	bool has_text_in_storage = false;
	for (const PropertyInfo &property : properties) {
		if (property.name == "text" && (property.usage & PROPERTY_USAGE_STORAGE)) {
			has_text_in_storage = true;
		}
	}
	CHECK_FALSE(has_text_in_storage);
	heap_delete(overlay);
}

#ifdef TOOLS_ENABLED
TEST_CASE("[Stage][StatsOverlay] The editor shows one reading and runs no frames") {
	Engine::get_singleton()->set_editor_hint(true);
	{
		Held held;
		CHECK(held.overlay->get_text().begins_with("0 FPS"));
		CHECK_FALSE(held.overlay->is_frame_enabled());
	}
	Engine::get_singleton()->set_editor_hint(false);
}
#endif

} // namespace TestStatsOverlay
