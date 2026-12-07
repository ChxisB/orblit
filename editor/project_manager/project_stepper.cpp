/**************************************************************************/
/*  project_stepper.cpp                                                   */

#include "project_stepper.h"

#include "editor/themes/editor_scale.h"
#include "scene/ui/button.h"
#include "scene/ui/label.h"
#include "scene/ui/panel.h"

static const int MARKER_SIZE = 26;

ProjectStepper::State ProjectStepper::get_state_of(int in_step_arg, int in_current) {
	if (in_step_arg < in_current) {
		return STATE_DONE;
	}
	return in_step_arg == in_current ? STATE_CURRENT : STATE_TODO;
}

void ProjectStepper::_update() {
	// The tick comes from the editor theme, which a stepper outside the stage does not have yet.
	const Ref<Texture2D> tick = is_inside_stage() ? get_editor_theme_icon(CACHED_NAME("Check")) : Ref<Texture2D>();

	for (int i = 0; i < markers.size(); i++) {
		const State state = get_state(i);

		Button *marker = markers[i];
		marker->set_theme_type_variation(state == STATE_TODO ? "StepMarkerOff" : "StepMarkerOn");
		marker->set_text(state == STATE_DONE ? String() : itos(i + 1));
		marker->set_button_icon(state == STATE_DONE ? tick : Ref<Texture2D>());

		labels[i]->set_theme_type_variation(state == STATE_CURRENT ? "StepLabelCurrent" : "StepLabel");
		if (i < lines.size()) {
			lines[i]->set_theme_type_variation(state == STATE_DONE ? "StepLineDone" : "StepLine");
		}
	}
}

void ProjectStepper::_notification(int in_what) {
	if (in_what == NOTIFICATION_THEME_CHANGED) {
		_update();
	}
}

void ProjectStepper::set_current(int in_current) {
	current = CLAMP(in_current, 0, markers.size() - 1);
	_update();
}

int ProjectStepper::get_current() const {
	return current;
}

ProjectStepper::State ProjectStepper::get_state(int in_step_arg) const {
	return get_state_of(in_step_arg, current);
}

ProjectStepper::ProjectStepper(const PackedStringArray &in_names) {
	RETURN_IF_MSG(in_names.is_empty(), "A stepper needs at least one step.");
	add_theme_constant_override("separation", EDSCALE_RND(10));

	for (int i = 0; i < in_names.size(); i++) {
		Button *marker = heap_new(Button);
		marker->set_custom_minimum_size(Size2(MARKER_SIZE, MARKER_SIZE) * EDSCALE);
		marker->set_icon_alignment(HORIZONTAL_ALIGNMENT_CENTER);
		marker->set_focus_mode(FOCUS_NONE);
		marker->set_mouse_filter(MOUSE_FILTER_IGNORE);
		marker->set_v_size_flags(SIZE_SHRINK_CENTER);
		add_child(marker);
		markers.push_back(marker);

		Label *label = heap_new(Label);
		label->set_text(in_names[i]);
		label->set_v_size_flags(SIZE_SHRINK_CENTER);
		add_child(label);
		labels.push_back(label);

		if (i < in_names.size() - 1) {
			Panel *line = heap_new(Panel);
			line->set_h_size_flags(SIZE_EXPAND_FILL);
			line->set_v_size_flags(SIZE_SHRINK_CENTER);
			line->set_custom_minimum_size(Size2(0, 1) * EDSCALE);
			line->set_mouse_filter(MOUSE_FILTER_IGNORE);
			add_child(line);
			lines.push_back(line);
		}
	}
	_update();
}
