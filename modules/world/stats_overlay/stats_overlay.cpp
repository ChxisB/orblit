/**************************************************************************/
/*  stats_overlay.cpp                                                     */

#include "stats_overlay.h"

#include "core/config/engine.h"
#include "core/input/input_map.h"
#include "core/object/class_registry.h"
#include "startup/performance.h"

static constexpr double MS_PER_SECOND = 1000.0;

String StatsOverlay::format(const StatsSample &in_sample, BitField<Section> in_sections) {
	Vector<String> lines;
	if (in_sections.has_flag(SECTION_FRAME)) {
		lines.push_back(vformat("%s FPS  %s ms avg  %s ms worst", String::num(in_sample.fps, 0), String::num(in_sample.average_ms, 1), String::num(in_sample.worst_ms, 1)));
		lines.push_back(vformat("Process %s ms  Physics %s ms", String::num(in_sample.process_ms, 1), String::num(in_sample.physics_ms, 1)));
	}
	if (in_sections.has_flag(SECTION_RENDER)) {
		lines.push_back(vformat("Draw calls %d  Objects %d  Primitives %d", in_sample.draw_calls, in_sample.objects, in_sample.primitives));
		lines.push_back(vformat("Video memory %s", String::humanize_size(in_sample.video_memory)));
	}
	if (in_sections.has_flag(SECTION_MEMORY)) {
		lines.push_back(vformat("Memory %s  Peak %s", String::humanize_size(in_sample.static_memory), String::humanize_size(in_sample.static_peak)));
	}
	if (in_sections.has_flag(SECTION_SCENE)) {
		lines.push_back(vformat("Entities %d  Orphans %d", in_sample.entities, in_sample.orphans));
	}
	if (in_sections.has_flag(SECTION_PHYSICS)) {
		lines.push_back(vformat("Bodies %d  Pairs %d  Islands %d", in_sample.bodies, in_sample.pairs, in_sample.islands));
	}
	return String("\n").join(lines);
}

StatsSample StatsOverlay::_read_sample() const {
	// A section the overlay hides reads no monitor.
	const Performance *performance = Performance::get_singleton();
	StatsSample sample;
	if (sections.has_flag(SECTION_FRAME)) {
		sample.fps = window.get_fps();
		sample.average_ms = window.get_average_ms();
		sample.worst_ms = window.get_worst_ms();
		sample.process_ms = performance->get_monitor(Performance::TIME_PROCESS) * MS_PER_SECOND;
		sample.physics_ms = performance->get_monitor(Performance::TIME_PHYSICS_PROCESS) * MS_PER_SECOND;
	}
	if (sections.has_flag(SECTION_RENDER)) {
		sample.draw_calls = int64_t(performance->get_monitor(Performance::RENDER_TOTAL_DRAW_CALLS_IN_FRAME));
		sample.objects = int64_t(performance->get_monitor(Performance::RENDER_TOTAL_OBJECTS_IN_FRAME));
		sample.primitives = int64_t(performance->get_monitor(Performance::RENDER_TOTAL_PRIMITIVES_IN_FRAME));
		sample.video_memory = uint64_t(performance->get_monitor(Performance::RENDER_VIDEO_MEM_USED));
	}
	if (sections.has_flag(SECTION_MEMORY)) {
		sample.static_memory = uint64_t(performance->get_monitor(Performance::MEMORY_STATIC));
		sample.static_peak = uint64_t(performance->get_monitor(Performance::MEMORY_STATIC_MAX));
	}
	if (sections.has_flag(SECTION_SCENE)) {
		sample.entities = int64_t(performance->get_monitor(Performance::OBJECT_NODE_COUNT));
		sample.orphans = int64_t(performance->get_monitor(Performance::OBJECT_ORPHAN_NODE_COUNT));
	}
	if (sections.has_flag(SECTION_PHYSICS)) {
		sample.bodies = int64_t(performance->get_monitor(Performance::PHYSICS_SPATIAL_ACTIVE_OBJECTS));
		sample.pairs = int64_t(performance->get_monitor(Performance::PHYSICS_SPATIAL_COLLISION_PAIRS));
		sample.islands = int64_t(performance->get_monitor(Performance::PHYSICS_SPATIAL_ISLAND_COUNT));
	}
	return sample;
}

void StatsOverlay::_refresh() {
	set_text(format(_read_sample(), sections));
}

bool StatsOverlay::_is_editor_preview() const {
	return is_inside_stage() && Engine::get_singleton()->is_editor_hint();
}

void StatsOverlay::_sync_processing() {
	// A hidden overlay does no work. The toggle needs input, so it keeps listening while hidden.
	const bool live = !Engine::get_singleton()->is_editor_hint();
	set_frame_enabled(live && is_visible_in_stage());
	set_input_enabled(live && !toggle_action.is_empty());
}

void StatsOverlay::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_ENTER_STAGE: {
			_sync_processing();
			window.reset();
			// The editor does not run frames, so it shows one reading to place the label by.
			if (_is_editor_preview()) {
				_refresh();
			}
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (is_inside_stage()) {
				_sync_processing();
				window.reset();
			}
		} break;

		case NOTIFICATION_FRAME: {
			window.add(get_frame_delta());
			if (window.is_due(refresh_interval)) {
				_refresh();
				window.reset();
			}
		} break;
	}
}

void StatsOverlay::input(const Ref<InputEvent> &in_event) {
	// Asking about a missing action prints an error on every event.
	if (InputMap::get_singleton()->has_action(toggle_action) && in_event->is_action_pressed(toggle_action)) {
		set_visible(!is_visible());
	}
}

void StatsOverlay::set_sections(BitField<Section> in_sections) {
	sections = in_sections;
	if (_is_editor_preview()) {
		_refresh();
	}
}

void StatsOverlay::set_toggle_action(const StringName &in_action_arg) {
	toggle_action = in_action_arg;
	if (is_inside_stage()) {
		_sync_processing();
	}
}

void StatsOverlay::_validate_property(PropertyInfo &in_property) const {
	// The overlay writes its own text, so a saved value would only be overwritten.
	if (in_property.name == "text") {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

void StatsOverlay::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_sections", "sections"), &StatsOverlay::set_sections);
	ClassRegistry::bind_method(D_METHOD("get_sections"), &StatsOverlay::get_sections);
	ClassRegistry::bind_method(D_METHOD("set_refresh_interval", "seconds"), &StatsOverlay::set_refresh_interval);
	ClassRegistry::bind_method(D_METHOD("get_refresh_interval"), &StatsOverlay::get_refresh_interval);
	ClassRegistry::bind_method(D_METHOD("set_toggle_action", "action"), &StatsOverlay::set_toggle_action);
	ClassRegistry::bind_method(D_METHOD("get_toggle_action"), &StatsOverlay::get_toggle_action);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "sections", PROPERTY_HINT_FLAGS, "Frame:1,Render:2,Memory:4,Scene:8,Physics:16"), "set_sections", "get_sections");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "refresh_interval", PROPERTY_HINT_RANGE, "0.05,5,0.05,or_greater,suffix:s"), "set_refresh_interval", "get_refresh_interval");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "toggle_action"), "set_toggle_action", "get_toggle_action");
	ADD_PROPERTY_DEFAULT("sections", int(SECTION_FRAME | SECTION_RENDER | SECTION_MEMORY));
	ADD_PROPERTY_DEFAULT("refresh_interval", 0.5);

	BIND_FLAG_VALUE(SECTION_FRAME);
	BIND_FLAG_VALUE(SECTION_RENDER);
	BIND_FLAG_VALUE(SECTION_MEMORY);
	BIND_FLAG_VALUE(SECTION_SCENE);
	BIND_FLAG_VALUE(SECTION_PHYSICS);
}
