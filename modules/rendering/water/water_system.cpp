/**************************************************************************/
/*  water_system.cpp                                                      */

#include "water_system.h"

#include "core/math/math_defs.h"
#include "core/math/math_funcs.h"
#include "core/object/class_registry.h"

WaterReading WaterSystem::read_highest(const Vector3 &in_world_point) const {
	WaterReading highest;
	for (const WaterSurface *surface : surfaces) {
		const WaterReading reading = surface->read(in_world_point);
		if (reading.over_water && (!highest.over_water || reading.height > highest.height)) {
			highest = reading;
		}
	}
	return highest;
}

void WaterSystem::add_surface(WaterSurface *in_surface) {
	if (!surfaces.has(in_surface)) {
		surfaces.push_back(in_surface);
	}
}

void WaterSystem::remove_surface(WaterSurface *in_surface) {
	surfaces.erase(in_surface);
}

bool WaterSystem::is_over_water(const Vector3 &in_world_point) const {
	return read_highest(in_world_point).over_water;
}

float WaterSystem::get_height_at(const Vector3 &in_world_point) const {
	const WaterReading reading = read_highest(in_world_point);
	return reading.over_water ? reading.height : float(Math::NaN);
}

Vector3 WaterSystem::get_flow_at(const Vector3 &in_world_point) const {
	return read_highest(in_world_point).flow;
}

WaterSystem::Nearest WaterSystem::nearest_to(const Vector3 &in_world_point) const {
	Nearest nearest;
	float nearest_gap = 0.0f;
	for (WaterSurface *surface : surfaces) {
		const WaterReading reading = surface->read(in_world_point);
		const float gap = Math::abs(reading.height - in_world_point.y);
		if (reading.over_water && (!nearest.surface || gap < nearest_gap)) {
			nearest = { surface, reading };
			nearest_gap = gap;
		}
	}
	return nearest;
}

// A pond on a hill over the sea takes the push, and the sea far under it does not.
void WaterSystem::add_ripple(const Vector3 &in_world_point, float in_radius, float in_depth) {
	if (WaterSurface *surface = nearest_to(in_world_point).surface) {
		surface->add_ripple(in_world_point, in_radius, in_depth);
	}
}

void WaterSystem::register_members() {
	ClassRegistry::bind_method(D_METHOD("get_surface_count"), &WaterSystem::get_surface_count);
	ClassRegistry::bind_method(D_METHOD("is_over_water", "world_point"), &WaterSystem::is_over_water);
	ClassRegistry::bind_method(D_METHOD("get_height_at", "world_point"), &WaterSystem::get_height_at);
	ClassRegistry::bind_method(D_METHOD("get_flow_at", "world_point"), &WaterSystem::get_flow_at);
	ClassRegistry::bind_method(D_METHOD("add_ripple", "world_point", "radius", "depth"), &WaterSystem::add_ripple);
}

WaterSystem::WaterSystem() {
	singleton = this;
}

WaterSystem::~WaterSystem() {
	if (singleton == this) {
		singleton = nullptr;
	}
}
