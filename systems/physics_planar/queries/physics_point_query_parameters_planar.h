/**************************************************************************/
/*  physics_point_query_parameters_planar.h                                   */

#pragma once

#include "core/object/ref_counted.h"
#include "systems/physics_planar/physics_system_planar_types.h"

class PhysicsPointQueryParameters2D : public RefCounted {
	ORBLIT_CLASS(PhysicsPointQueryParameters2D, RefCounted);

	PS2DT::PointParameters parameters;

protected:
	static void register_members();

public:
	const PS2DT::PointParameters &get_parameters() const { return parameters; }

	void set_position(const Vector2 &in_position) { parameters.position = in_position; }
	const Vector2 &get_position() const { return parameters.position; }

	void set_canvas_instance_id(ObjectID in_canvas_instance_id) { parameters.canvas_instance_id = in_canvas_instance_id; }
	ObjectID get_canvas_instance_id() const { return parameters.canvas_instance_id; }

	void set_collision_mask(uint32_t in_mask_arg) { parameters.collision_mask = in_mask_arg; }
	uint32_t get_collision_mask() const { return parameters.collision_mask; }

	void set_collide_with_bodies(bool in_enable) { parameters.collide_with_bodies = in_enable; }
	bool is_collide_with_bodies_enabled() const { return parameters.collide_with_bodies; }

	void set_collide_with_areas(bool in_enable) { parameters.collide_with_areas = in_enable; }
	bool is_collide_with_areas_enabled() const { return parameters.collide_with_areas; }

	void set_exclude(const TypedArray<RID> &in_exclude);
	TypedArray<RID> get_exclude() const;
};
