/**************************************************************************/
/*  engine_profiler.cpp                                                   */

#include "engine_profiler.h"

#include "core/debugger/engine_debugger.h"
#include "core/object/class_registry.h" // IWYU pragma: keep. `ORBLIT_VIRTUAL_BIND` macro.

void EngineProfiler::register_members() {
	ORBLIT_VIRTUAL_BIND(_toggle, "enable", "options");
	ORBLIT_VIRTUAL_BIND(_add_frame, "data");
	ORBLIT_VIRTUAL_BIND(_tick, "frame_time", "process_time", "physics_time", "physics_frame_time");
}

void EngineProfiler::toggle(bool in_enable, const Array &in_array) {
	ORBLIT_VIRTUAL_CALL(_toggle, in_enable, in_array);
}

void EngineProfiler::add(const Array &in_data_arg) {
	ORBLIT_VIRTUAL_CALL(_add_frame, in_data_arg);
}

void EngineProfiler::tick(double in_frame_time, double in_process_time, double in_physics_time, double in_physics_frame_time) {
	ORBLIT_VIRTUAL_CALL(_tick, in_frame_time, in_process_time, in_physics_time, in_physics_frame_time);
}

Error EngineProfiler::bind(const String &in_name_arg) {
	RETURN_VALUE_IF(is_bound(), ERR_ALREADY_IN_USE);
	EngineDebugger::Profiler prof(
			this,
			[](void *in_user, bool in_enable, const Array &in_opts) {
				static_cast<EngineProfiler *>(in_user)->toggle(in_enable, in_opts);
			},
			[](void *in_user, const Array &in_data_arg) {
				static_cast<EngineProfiler *>(in_user)->add(in_data_arg);
			},
			[](void *in_user, double in_frame_time, double in_process_time, double in_physics_time, double in_physics_frame_time) {
				static_cast<EngineProfiler *>(in_user)->tick(in_frame_time, in_process_time, in_physics_time, in_physics_frame_time);
			});
	registration = in_name_arg;
	EngineDebugger::register_profiler(in_name_arg, prof);
	return OK;
}

Error EngineProfiler::unbind() {
	RETURN_VALUE_IF(!is_bound(), ERR_UNCONFIGURED);
	EngineDebugger::unregister_profiler(registration);
	registration.clear();
	return OK;
}

EngineProfiler::~EngineProfiler() {
	if (is_bound()) {
		unbind();
	}
}
