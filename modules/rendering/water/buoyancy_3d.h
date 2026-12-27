/**************************************************************************/
/*  buoyancy_3d.h                                                         */

#pragma once

#ifndef PHYSICS_SPATIAL_DISABLED

#include "scene/spatial/entity_spatial.h"

class PhysicsDirectBodyState3D;
class RigidBody3D;

// Floats the rigid body it sits under. Four points at the corners of a box read the water. The
// water pushes each one up by how deep it sits and drags it along with the flow, so a body
// bobs, tips with the waves and drifts down a river. Dropping in makes one splash for the whole
// hull, and moving leaves a wake.
class Buoyancy3D final : public Entity3D {
	ORBLIT_CLASS(Buoyancy3D, Entity3D);

	static constexpr int POINTS = 4;

	Vector3 size = Vector3(1.0f, 0.5f, 1.0f);
	float buoyancy = 2.0f;
	float drag = 3.0f;
	// Whether any point was under water a step ago.
	bool wet = false;

	// One step of one body: what the points need, and what they find.
	struct Dip {
		RigidBody3D &body;
		PhysicsDirectBodyState3D &state;
		float tall = 0.0f;
		float delta = 0.0f;
		// Points that touch the water, and the sum of its levels and of their speeds past it.
		int touching = 0;
		float levels = 0.0f;
		Vector3 past_water = Vector3(0, 0, 0);
		// Whether a point is under, and the fastest that one of those is falling.
		bool under = false;
		float fall = 0.0f;
	};

	void float_body(RigidBody3D &io_body);
	void float_point(const Vector3 &in_point, Dip &io_dip) const;
	// Splashes and wakes the water the body is in.
	void stir(const Dip &in_dip);

protected:
	static void register_members();
	void _notification(int in_what);

public:
	void set_size(const Vector3 &in_size);
	Vector3 get_size() const { return size; }
	void set_buoyancy(float in_times_weight);
	float get_buoyancy() const { return buoyancy; }
	void set_drag(float in_per_second);
	float get_drag() const { return drag; }

	virtual PackedStringArray get_configuration_warnings() const override;
};

#endif // PHYSICS_SPATIAL_DISABLED
