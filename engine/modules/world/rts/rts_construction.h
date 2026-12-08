/**************************************************************************/
/*  rts_construction.h                                                    */

#pragma once

#include "core/math/math_funcs.h"

// The rules of raising and mending a structure, with no scene. A builder reads its surroundings into a view, and the
// answer says what to do this step.
namespace RtsConstruction {

enum class Action : uint8_t {
	GO_TO_SITE,
	BUILD,
	REPAIR,
	// Nothing is left for this builder to do on the structure.
	FINISH,
};

struct View {
	// The structure is unfinished and this builder can build.
	bool needs_building = false;
	// The structure is finished and hurt, and this builder can repair.
	bool needs_repair = false;
	bool in_reach = false;
};

[[nodiscard]] inline Action decide(const View &p_view) {
	if (!p_view.needs_building && !p_view.needs_repair) {
		return Action::FINISH;
	}
	if (!p_view.in_reach) {
		return Action::GO_TO_SITE;
	}
	return p_view.needs_building ? Action::BUILD : Action::REPAIR;
}

// The share of a structure that p_work seconds of building raise. A structure that takes no time is raised at once. A
// value that is not a number adds nothing.
// MSVC reports a divide by 0 here after inlining a time it cannot see is positive.
ORBLIT_MSVC_WARNING_PUSH_AND_IGNORE(4723)
[[nodiscard]] inline float get_progress_gain(float p_work, float p_time) {
	if (!Math::is_finite(p_work) || !Math::is_finite(p_time) || p_work <= 0.0f) {
		return 0.0f;
	}
	return p_time > 0.0f ? p_work / p_time : 1.0f;
}
ORBLIT_MSVC_WARNING_POP

} // namespace RtsConstruction
