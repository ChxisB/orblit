/**************************************************************************/
/*  editor_debugger_speed.h                                               */
/**************************************************************************/

#pragma once

#include "core/containers/vector.h"
#include "scene/ui/margin_container.h"

class EditorEmptyState;
class Label;
class ProgressBar;

// Whether the running game is smooth, going by its frames a second.
enum class SpeedVerdict {
	SMOOTH,
	COULD_BE_SMOOTHER,
	SLOW,
};

[[nodiscard]] SpeedVerdict speed_verdict(double in_fps);

// The Speed page of the Debugger: frames a second and where each frame's time goes.
class EditorDebuggerSpeed final : public MarginContainer {
	ORBLIT_CLASS(EditorDebuggerSpeed, MarginContainer);

public:
	static constexpr int PARTS = 3;

private:
	struct Part {
		ProgressBar *bar = nullptr;
		Label *time = nullptr;
	};

	EditorEmptyState *empty = nullptr;
	Control *board = nullptr;
	Label *rate = nullptr;
	Label *verdict = nullptr;
	Part parts[PARTS];
	double frames_per_second = 0;

	void _build_rate(Control *in_parent);
	void _build_parts(Control *in_parent);
	void _paint_verdict();

protected:
	void _notification(int in_what);
	static void register_members() {}

public:
	// The monitors of one frame, in the order Performance numbers them. A frame cut short is ignored.
	void show_frame(const Vector<float> &in_monitors);
	// Back to how the page is before the game runs.
	void reset();

	EditorDebuggerSpeed();
};
