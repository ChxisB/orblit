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
	void _notification(int p_what);
	static void register_members();

public:
	Interactable3D();

	void set_prompt(const String &p_prompt) { prompt = p_prompt; }
	String get_prompt() const { return prompt; }
	void set_enabled(bool p_enabled) { enabled = p_enabled; }
	bool is_enabled() const { return enabled; }
	void set_hold_time(float p_seconds) { hold_time = MAX(p_seconds, 0.0f); }
	float get_hold_time() const { return hold_time; }
	void set_single_use(bool p_single_use) { single_use = p_single_use; }
	bool is_single_use() const { return single_use; }
	void set_cooldown(float p_seconds) { cooldown = MAX(p_seconds, 0.0f); }
	float get_cooldown() const { return cooldown; }
	void set_rank(int p_rank) { rank = p_rank; }
	int get_rank() const { return rank; }
	void set_max_distance(float p_distance) { max_distance = MAX(p_distance, 0.0f); }
	float get_max_distance() const { return max_distance; }

	// False while disabled, spent, or cooling down. An interactor skips what is not available.
	bool is_available() const { return enabled && !used && cooldown_left <= 0.0f; }
	// Makes a spent or cooling interactable available again.
	void reset();

	// The interactor calls these. Each sends the signal of the same name.
	void notify_focused(Object *p_interactor);
	void notify_unfocused(Object *p_interactor);
	void notify_hold_progressed(Object *p_interactor, float p_fraction);
	void notify_hold_cancelled(Object *p_interactor);
	// Sends interacted, then starts the cooldown or spends a single use.
	void use(Object *p_interactor);
	// The step calls this. It is public so a test can run the clock without a stage.
	void advance_cooldown(float p_delta);
};
