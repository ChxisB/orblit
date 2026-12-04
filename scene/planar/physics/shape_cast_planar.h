/**************************************************************************/
/*  shape_cast_planar.h                                                       */

#pragma once

#include "scene/planar/entity_planar.h"
#include "scene/resources/planar/shape_planar.h"
#include "systems/physics_planar/physics_system_planar_types.h"

class CollisionObject2D;

class ShapeCast2D : public Entity2D {
	ORBLIT_CLASS(ShapeCast2D, Entity2D);

	bool enabled = true;

	Ref<Shape2D> shape;
	RID shape_rid;
	Vector2 target_position = Vector2(0, 50);

	HashSet<RID> exclude;
	real_t margin = 0.0;
	uint32_t collision_mask = 1;
	bool exclude_parent_body = true;
	bool collide_with_areas = false;
	bool collide_with_bodies = true;

	// Result
	int max_results = 32;
	Vector<PS2DT::ShapeRestInfo> result;
	bool collided = false;
	real_t collision_safe_fraction = 1.0;
	real_t collision_unsafe_fraction = 1.0;

	void _shape_changed();

protected:
	void _notification(int in_what);
	void _update_shapecast_state();
	static void register_members();

public:
	void set_collide_with_areas(bool in_clip);
	bool is_collide_with_areas_enabled() const;

	void set_collide_with_bodies(bool in_clip);
	bool is_collide_with_bodies_enabled() const;

	void set_enabled(bool in_enabled);
	bool is_enabled() const;

	void set_shape(const Ref<Shape2D> &in_shape);
	Ref<Shape2D> get_shape() const;

	void set_target_position(const Vector2 &in_point);
	Vector2 get_target_position() const;

	void set_margin(real_t in_margin);
	real_t get_margin() const;

	void set_max_results(int in_max_results);
	int get_max_results() const;

	void set_collision_mask(uint32_t in_mask_arg);
	uint32_t get_collision_mask() const;

	void set_collision_mask_value(int in_layer_number, bool in_value);
	bool get_collision_mask_value(int in_layer_number) const;

	void set_exclude_parent_body(bool in_exclude_parent_body);
	bool get_exclude_parent_body() const;

	void force_shapecast_update();
	bool is_colliding() const;

	Array get_collision_result() const;
	int get_collision_count() const;
	Object *get_collider(int in_idx_arg) const;
	RID get_collider_rid(int in_idx_arg) const;
	int get_collider_shape(int in_idx_arg) const;
	Vector2 get_collision_point(int in_idx_arg) const;
	Vector2 get_collision_normal(int in_idx_arg) const;

	real_t get_closest_collision_safe_fraction() const;
	real_t get_closest_collision_unsafe_fraction() const;

	void add_exception_rid(const RID &in_rid);
	void add_exception(RequiredParam<const CollisionObject2D> in_node_arg);
	void remove_exception_rid(const RID &in_rid);
	void remove_exception(RequiredParam<const CollisionObject2D> in_node_arg);
	void clear_exceptions();

	PackedStringArray get_configuration_warnings() const override;

	ShapeCast2D();
};
