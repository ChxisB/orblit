/**************************************************************************/
/*  interactable.h                                                        */

#pragma once

#include "scene/spatial/physics/area_spatial.h"

// Something an Interactor3D can use. It is an area, so a ray or a sphere query finds it through the physics
// broadphase and nothing walks a list of interactables.
class Interactable3D final : public Area3D {
	ORBLIT_CLASS(Interactable3D, Area3D);

	String prompt;
	bool enabled = true;
	float hold_time = 0.0f;
	bool single_use = false;
	float cooldown = 0.0f;
	int rank = 0;
	float max_distance = 0.0f;

	bool used = false;
	float cooldown_left = 0.0f;

protected:
	void _notification(int in_what);
	static void register_members();

public:
	Interactable3D();

	void set_prompt(const String &in_prompt) { prompt = in_prompt; }
	String get_prompt() const { return prompt; }
	void set_enabled(bool in_enabled) { enabled = in_enabled; }
	bool is_enabled() const { return enabled; }
	void set_hold_time(float in_seconds) { hold_time = MAX(in_seconds, 0.0f); }
	float get_hold_time() const { return hold_time; }
	void set_single_use(bool in_single_use) { single_use = in_single_use; }
	bool is_single_use() const { return single_use; }
	void set_cooldown(float in_seconds) { cooldown = MAX(in_seconds, 0.0f); }
	float get_cooldown() const { return cooldown; }
	void set_rank(int in_rank) { rank = in_rank; }
	int get_rank() const { return rank; }
	void set_max_distance(float in_distance) { max_distance = MAX(in_distance, 0.0f); }
	float get_max_distance() const { return max_distance; }

	// False while disabled, spent, or cooling down. An interactor skips what is not available.
	bool is_available() const { return enabled && !used && cooldown_left <= 0.0f; }
	// Makes a spent or cooling interactable available again.
	void reset();

	// The interactor calls these. Each sends the signal of the same name.
	void notify_focused(Object *in_interactor);
	void notify_unfocused(Object *in_interactor);
	void notify_hold_progressed(Object *in_interactor, float in_fraction);
	void notify_hold_cancelled(Object *in_interactor);
	// Sends interacted, then starts the cooldown or spends a single use.
	void use(Object *in_interactor);
	// The step calls this. It is public so a test can run the clock without a stage.
	void advance_cooldown(float in_delta_arg);
};
