/**************************************************************************/
/*  editor_animation_guide.h                                              */

#pragma once

#include "scene/resources/animation.h"
#include "scene/ui/panel_container.h"

class Button;
class Label;
class TextureRect;
class VBoxContainer;

// The card an empty Animation panel shows: the three steps to a first
// animation, with the next one as a button.
class EditorAnimationGuide final : public PanelContainer {
	ORBLIT_CLASS(EditorAnimationGuide, PanelContainer);

public:
	enum Step {
		STEP_PLAYER,
		STEP_ANIMATION,
		STEP_TRACK,
		// The card is gone, but the animation does not move anything yet.
		STEP_POSES,
		STEP_DONE,
	};

private:
	static constexpr int LINE_COUNT = 3;

	Step step = STEP_PLAYER;
	TextureRect *marks[LINE_COUNT] = {};
	Label *lines[LINE_COUNT] = {};
	Button *button = nullptr;
	Label *note = nullptr;

	void _add_line(VBoxContainer *in_list, int in_index, const String &in_text);
	void _update_lines();

protected:
	void _notification(int in_what);

public:
	static Step get_next_step(bool in_has_player, const Ref<Animation> &in_animation);

	void show_step(Step in_step, bool in_has_scene);
	Step get_step() const;
	Button *get_button() const;
	String get_note() const;

	EditorAnimationGuide();
};
