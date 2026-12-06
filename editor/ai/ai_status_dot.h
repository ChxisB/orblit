/**************************************************************************/
/*  ai_status_dot.h                                                       */

#pragma once

#include "scene/ui/control.h"

// What the AI link is doing. The chat waits when a tool needs a yes from the person.
enum class AiLinkState {
	OFF,
	LISTENING,
	CALLING,
	WAITING,
};

// A small round dot whose color is the link state, so the state shows without opening the settings.
class AiStatusDot : public Control {
	ORBLIT_CLASS(AiStatusDot, Control);

	static constexpr int STATE_COUNT = 4;

	AiLinkState state = AiLinkState::OFF;
	Color colors[STATE_COUNT];

protected:
	void _notification(int in_what);

public:
	AiStatusDot() = default;

	void set_state(AiLinkState in_state_arg);
	AiLinkState get_state() const { return state; }
};
