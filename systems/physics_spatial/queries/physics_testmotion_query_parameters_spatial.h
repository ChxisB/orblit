/**************************************************************************/
/*  physics_testmotion_query_parameters_spatial.h                              */

#pragma once

#include "core/object/ref_counted.h"
#include "systems/physics_spatial/physics_system_spatial_types.h"

class PhysicsTestMotionParameters3D : public RefCounted {
	ORBLIT_CLASS(PhysicsTestMotionParameters3D, RefCounted);

	PS3DT::MotionParameters parameters;

protected:
	static void register_members();

public:
	const PS3DT::MotionParameters &get_parameters() const { return parameters; }

	const Transform3D &get_from() const { return parameters.from; }
	void set_from(const Transform3D &in_from) { parameters.from = in_from; }

	const Vector3 &get_motion() const { return parameters.motion; }
	void set_motion(const Vector3 &in_motion) { parameters.motion = in_motion; }

	real_t get_margin() const { return parameters.margin; }
	void set_margin(real_t in_margin) { parameters.margin = in_margin; }

	int get_max_collisions() const { return parameters.max_collisions; }
	void set_max_collisions(int in_max_collisions) { parameters.max_collisions = in_max_collisions; }

	bool is_collide_separation_ray_enabled() const { return parameters.collide_separation_ray; }
	void set_collide_separation_ray_enabled(bool in_enabled) { parameters.collide_separation_ray = in_enabled; }

	TypedArray<RID> get_exclude_bodies() const;
	void set_exclude_bodies(const TypedArray<RID> &in_exclude);

	TypedArray<uint64_t> get_exclude_objects() const;
	void set_exclude_objects(const TypedArray<uint64_t> &in_exclude);

	bool is_recovery_as_collision_enabled() const { return parameters.recovery_as_collision; }
	void set_recovery_as_collision_enabled(bool in_enabled) { parameters.recovery_as_collision = in_enabled; }
};
