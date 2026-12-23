/**************************************************************************/
/*  animation_time_field.cpp                                              */

#include "animation_time_field.h"

#include "editor/animation/animation_track_editor.h"
#include "editor/widgets/editor_spin_slider.h"

namespace AnimationTimeField {

real_t get_frame_scale(real_t in_step) {
	return in_step > 0 ? real_t(1.0 / in_step) : in_step;
}

real_t get_seconds(real_t in_field, bool in_use_fps, real_t in_step) {
	if (!in_use_fps) {
		return in_field;
	}
	return in_field / get_frame_scale(in_step);
}

void configure_spinner(EditorSpinSlider &in_spinner, real_t in_seconds, double in_length, real_t in_step, bool in_use_fps) {
	if (!in_use_fps) {
		in_spinner.set_step(SECOND_DECIMAL);
		in_spinner.set_value(in_seconds);
		in_spinner.set_max(in_length);
		return;
	}

	const real_t frames_per_second = get_frame_scale(in_step);
	in_spinner.set_step(FPS_DECIMAL);
	in_spinner.set_value(in_seconds * frames_per_second);
	in_spinner.set_max(in_length * frames_per_second);
}

} //namespace AnimationTimeField
