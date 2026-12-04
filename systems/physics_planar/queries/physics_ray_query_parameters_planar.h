/**************************************************************************/
/*  physics_ray_query_parameters_planar.h                                     */

#pragma once

#include "core/object/ref_counted.h"
#include "systems/physics_planar/physics_system_planar_types.h"

template <typename T>
class TypedArray;

class PhysicsRayQueryParameters2D : public RefCounted {
	ORBLIT_CLASS(PhysicsRayQueryParameters2D, RefCounted);

	PS2DT::RayParameters parameters;

protected:
	static void register_members();

public:
	static Ref<PhysicsRayQueryParameters2D> create(Vector2 in_from, Vector2 in_to, uint32_t in_mask_arg, const TypedArray<RID> &in_exclude);
	const PS2DT::RayParameters &get_parameters() const { return parameters; }

	void set_from(const Vector2 &in_from) { parameters.from = in_from; }
	const Vector2 &get_from() const { return parameters.from; }

	void set_to(const Vector2 &in_to) { parameters.to = in_to; }
	const Vector2 &get_to() const { return parameters.to; }

	void set_collision_mask(uint32_t in_mask_arg) { parameters.collision_mask = in_mask_arg; }
	uint32_t get_collision_mask() const { return parameters.collision_mask; }

	void set_collide_with_bodies(bool in_enable) { parameters.collide_with_bodies = in_enable; }
	bool is_collide_with_bodies_enabled() const { return parameters.collide_with_bodies; }

	void set_collide_with_areas(bool in_enable) { parameters.collide_with_areas = in_enable; }
	bool is_collide_with_areas_enabled() const { return parameters.collide_with_areas; }

	void set_hit_from_inside(bool in_enable) { parameters.hit_from_inside = in_enable; }
	bool is_hit_from_inside_enabled() const { return parameters.hit_from_inside; }

	void set_exclude(const TypedArray<RID> &in_exclude);
	TypedArray<RID> get_exclude() const;
};
