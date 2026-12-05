/**************************************************************************/
/*  interactor.h                                                          */

#pragma once

#include "interactable.h"
#include "interaction_math.h"

#include "scene/resources/spatial/sphere_shape_spatial.h"
#include "scene/spatial/entity_spatial.h"
#include "systems/physics_spatial/physics_system_spatial_types.h"

// Finds the Interactable3D the player can use and lets the player use it. Put it on the camera for a ray, or on
// the player for a nearby scan.
class Interactor3D final : public Entity3D {
	ORBLIT_CLASS(Interactor3D, Entity3D);

public:
	enum ScanKind {
		SCAN_RAY,
		SCAN_NEARBY,
	};

private:
	ScanKind scan_mode = SCAN_RAY;
	StringName action = StringName("interact");
	float reach = 3.0f;
	float view_angle = 120.0f;
	uint32_t mask = UINT32_MAX;
	float scan_rate = 15.0f;

	// An id, not a pointer, so a target freed by the game is seen as gone.
	ObjectID target_id;
	HoldTracker hold;
	float scan_clock = 0.0f;
	bool action_down = false;

	Ref<SphereShape3D> probe;
	// Reused by every scan, so a scan allocates nothing. Only the origin and the end of the ray change.
	PS3DT::RayParameters ray_query;
	PS3DT::ShapeParameters shape_query;
	LocalVector<Interactable3D *> found;
	LocalVector<InteractionCandidate> candidates;

	void _collect_excluded();
	void _find_by_ray(const Vector3 &p_origin, const Vector3 &p_forward);
	void _find_nearby(const Vector3 &p_origin, const Vector3 &p_forward);
	void _add_candidate(Interactable3D *p_interactable, float p_distance, float p_facing);
	void _set_target(Interactable3D *p_target);
	void _apply_hold(Interactable3D *p_target);
	void _fire(Interactable3D *p_target);
	void _poll_action();
	void _advance_hold(float p_delta);

protected:
	void _notification(int p_what);
	static void register_members();

public:
	Interactor3D();

	Interactable3D *get_target() const;
	String get_prompt() const;
	float get_hold_progress() const;

	// Start and end one press of the interact button. A script or a touch button calls these. The action does
	// the same when it is set.
	void press();
	void release();
	// Looks for a target now, without waiting for the next scan.
	void rescan();
	// One step of work: a scan when one is due, the button, then the hold. The step calls this. A test calls it
	// without a stage clock.
	void tick(float p_delta);

	void set_scan_mode(ScanKind p_mode) { scan_mode = p_mode; }
	ScanKind get_scan_mode() const { return scan_mode; }
	void set_action(const StringName &p_action);
	StringName get_action() const { return action; }
	void set_reach(float p_reach);
	float get_reach() const { return reach; }
	void set_view_angle(float p_degrees) { view_angle = CLAMP(p_degrees, 1.0f, 360.0f); }
	float get_view_angle() const { return view_angle; }
	void set_collision_mask(uint32_t p_mask);
	uint32_t get_collision_mask() const { return mask; }
	void set_scan_rate(float p_hertz) { scan_rate = CLAMP(p_hertz, 1.0f, 240.0f); }
	float get_scan_rate() const { return scan_rate; }

	PackedStringArray get_configuration_warnings() const override;
};

VARIANT_ENUM_CAST(Interactor3D::ScanKind);
