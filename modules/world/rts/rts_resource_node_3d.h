/**************************************************************************/
/*  rts_resource_node_3d.h                                                */

#pragma once

#include "scene/spatial/entity_spatial.h"

namespace RtsGroups {
inline StringName nodes() {
	return CACHED_NAME("orblit_rts_resource_nodes");
}
} // namespace RtsGroups

// A heap of one resource that workers carry away, such as a tree, a mine or a field. It holds a stock and gives it up
// as workers take it. When the stock reaches zero it says so and frees itself, so a game can swap in a stump from the
// signal.
class RtsResourceNode3D final : public Entity3D {
	ORBLIT_CLASS(RtsResourceNode3D, Entity3D);

	StringName resource;
	float amount = 500.0f;
	float radius = 1.0f;

protected:
	static void register_members();

public:
	RtsResourceNode3D();

	// The node whose edge is closest to the point and within the slack of it, or null. Scans the nodes in the stage.
	[[nodiscard]] static RtsResourceNode3D *find_near(const Entity *in_from, const Vector3 &in_point, float in_slack);

	// Takes the amount from the stock, never below zero. Emits depleted once, when the stock reaches zero.
	void remove(float in_amount);
	[[nodiscard]] bool is_depleted() const { return amount <= 0.0f; }

	void set_resource(const StringName &in_resource) { resource = in_resource; }
	StringName get_resource() const { return resource; }
	void set_amount(float in_amount);
	float get_amount() const { return amount; }
	void set_radius(float in_radius) { radius = MAX(in_radius, 0.05f); }
	float get_radius() const { return radius; }
};
