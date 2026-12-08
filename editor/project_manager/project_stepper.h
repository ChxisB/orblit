/**************************************************************************/
/*  project_stepper.h                                                     */

#pragma once

#include "scene/ui/box_container.h"

class Button;
class Control;
class Label;

// The row of numbered markers above a dialog with steps. A marker is lit once
// its step is reached and shows a tick once the step is passed.
class ProjectStepper : public HBoxContainer {
	ORBLIT_CLASS(ProjectStepper, HBoxContainer);

public:
	enum State {
		STATE_DONE,
		STATE_CURRENT,
		STATE_TODO,
	};

private:
	int current = 0;
	Vector<Button *> markers;
	Vector<Label *> labels;
	// A line joins a step to the next one, so there is one fewer than steps.
	Vector<Control *> lines;

	void _update();

protected:
	void _notification(int p_what);

public:
	static State get_state_of(int p_step, int p_current);

	void set_current(int p_current);
	int get_current() const;
	State get_state(int p_step) const;

	ProjectStepper(const PackedStringArray &p_names);
};
