/**************************************************************************/
/*  ray_cast_planar.h                                                         */

#pragma once

#include "scene/planar/entity_planar.h"

class CollisionObject2D;

class RayCast2D : public Entity2D {
	ORBLIT_CLASS(RayCast2D, Entity2D);

	bool enabled = true;
	bool collided = false;
	ObjectID against;
	RID against_rid;
	int against_shape = 0;
	Vector2 collision_point;
	Vector2 collision_normal;
	HashSet<RID> exclude;
	uint32_t collision_mask = 1;
	bool exclude_parent_body = true;

	Vector2 target_position = Vector2(0, 50);

	bool collide_with_areas = false;
	bool collide_with_bodies = true;

	bool hit_from_inside = false;

	void _draw_debug_shape();

protected:
	void _notification(int in_what);
	void _update_raycast_state();
	static void register_members();

public:
	void set_collide_with_areas(bool in_clip);
	bool is_collide_with_areas_enabled() const;

	void set_collide_with_bodies(bool in_clip);
	bool is_collide_with_bodies_enabled() const;

	void set_hit_from_inside(bool in_enable);
	bool is_hit_from_inside_enabled() const;

	void set_enabled(bool in_enabled);
	bool is_enabled() const;

	void set_target_position(const Vector2 &in_point);
	Vector2 get_target_position() const;

	void set_collision_mask(uint32_t in_mask_arg);
	uint32_t get_collision_mask() const;

	void set_collision_mask_value(int in_layer_number, bool in_value);
	bool get_collision_mask_value(int in_layer_number) const;

	void set_exclude_parent_body(bool in_exclude_parent_body);
	bool get_exclude_parent_body() const;

	void force_raycast_update();

	bool is_colliding() const;
	Object *get_collider() const;
	RID get_collider_rid() const;
	int get_collider_shape() const;
	Vector2 get_collision_point() const;
	Vector2 get_collision_normal() const;

	void add_exception_rid(const RID &in_rid);
	void add_exception(RequiredParam<const CollisionObject2D> in_node_arg);
	void remove_exception_rid(const RID &in_rid);
	void remove_exception(RequiredParam<const CollisionObject2D> in_node_arg);
	void clear_exceptions();

	RayCast2D();
};
