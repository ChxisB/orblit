/**************************************************************************/
/*  scene_transition.h                                                    */

#pragma once

#include "scene/animation/tween.h"
#include "scene/resources/material.h"
#include "scene/resources/texture.h"
#include "scene/stage/canvas_layer.h"

class ColorRect;

// Hides the screen, loads the next scene on a worker thread, swaps while the screen is hidden and then shows the new scene.
class SceneTransition final : public CanvasLayer {
	ORBLIT_CLASS(SceneTransition, CanvasLayer);

	enum Phase {
		PHASE_IDLE,
		PHASE_COVERING,
		PHASE_LOADING,
		PHASE_SWAPPING,
		PHASE_REVEALING,
	};

	float duration = 0.5f;
	Color color = Color(0, 0, 0);
	Ref<Texture2D> pattern;
	float smoothness = 0.1f;
	bool inverted = false;
	Tween::TransitionType transition = Tween::TRANS_LINEAR;
	Tween::EaseType ease = Tween::EASE_IN_OUT;

	Phase phase = PHASE_IDLE;
	// Seconds into the cover or the reveal.
	float elapsed = 0.0f;
	// How much of the screen is hidden, from 0 to 1.
	float cover = 0.0f;
	float load_progress = 0.0f;
	String target;

	ColorRect *rect = nullptr;
	Ref<ShaderMaterial> material;

	void _begin(Phase in_phase);
	bool _advance(float in_delta_arg, bool in_revealing);
	void _show_cover();
	void _apply_look();
	void _poll_load();
	void _swap();
	void _fail();
	void _finish();

protected:
	void _notification(int in_what);
	static void register_members();

public:
	SceneTransition();

	Error change_scene_to_file(const String &in_path);
	Error reload_current_scene();
	Error preload_scene(const String &in_path);

	// Moves the transition on and shows the result. The frame calls it, and a test can call it with any delta.
	void step(float in_delta_arg);

	[[nodiscard]] bool is_transitioning() const { return phase != PHASE_IDLE; }
	[[nodiscard]] bool is_loading() const { return phase == PHASE_LOADING; }
	[[nodiscard]] float get_cover() const { return cover; }
	[[nodiscard]] float get_load_progress() const { return load_progress; }

	void set_duration(float in_seconds);
	float get_duration() const { return duration; }
	void set_color(const Color &in_color);
	Color get_color() const { return color; }
	void set_pattern(const Ref<Texture2D> &in_pattern);
	Ref<Texture2D> get_pattern() const { return pattern; }
	void set_smoothness(float in_smoothness);
	float get_smoothness() const { return smoothness; }
	void set_inverted(bool in_inverted);
	bool is_inverted() const { return inverted; }
	void set_transition(Tween::TransitionType in_transition) { transition = in_transition; }
	Tween::TransitionType get_transition() const { return transition; }
	void set_ease(Tween::EaseType in_ease) { ease = in_ease; }
	Tween::EaseType get_ease() const { return ease; }
};
