/**************************************************************************/
/*  water_system.h                                                        */

#pragma once

#include "core/containers/local_vector.h"
#include "core/math/vector3.h"
#include "core/object/object.h"

// What a water surface says about one point of the world.
struct WaterReading {
	bool over_water = false;
	float height = 0.0f;
	// How much of the height is ripples. A body floats on the rest, or its own splash would dig
	// a hole under it, to fall into and splash again.
	float ripple = 0.0f;
	Vector3 flow;
};

// The lookup asks each surface this. A surface answers from arrays it already holds, never from
// its mesh, so a query costs no more than the surface has samples.
class WaterSurface {
public:
	virtual WaterReading read(const Vector3 &in_world_point) const = 0;
	// Pushes the surface down in a round patch, so rings spread. Only water that ripples takes it.
	virtual void add_ripple(const Vector3 &in_world_point, float in_radius, float in_depth) {}
	virtual ~WaterSurface() = default;
};

// One place to ask how high the water is and where it pushes. A boat floats on the answer and a
// swimmer drifts with it. Surfaces add themselves on entering the stage and leave on exiting it.
class WaterSystem final : public Object {
	ORBLIT_CLASS(WaterSystem, Object);

	static inline WaterSystem *singleton = nullptr;

	LocalVector<WaterSurface *> surfaces;

	struct Nearest {
		WaterSurface *surface = nullptr;
		WaterReading reading;
	};
	Nearest nearest_to(const Vector3 &in_world_point) const;

protected:
	static void register_members();

public:
	static WaterSystem *get_singleton() { return singleton; }

	void add_surface(WaterSurface *in_surface);
	void remove_surface(WaterSurface *in_surface);
	int get_surface_count() const { return surfaces.size(); }

	// The one read behind the three answers below, for a caller that wants more than one.
	WaterReading read_highest(const Vector3 &in_world_point) const;
	// The water whose height is nearest the point's, so a boat under a raised pond stays out of it.
	WaterReading read_nearest(const Vector3 &in_world_point) const { return nearest_to(in_world_point).reading; }
	bool is_over_water(const Vector3 &in_world_point) const;
	float get_height_at(const Vector3 &in_world_point) const;
	Vector3 get_flow_at(const Vector3 &in_world_point) const;
	// Ripples the water under the point that is nearest to its height.
	void add_ripple(const Vector3 &in_world_point, float in_radius, float in_depth);

	WaterSystem();
	~WaterSystem();
};
