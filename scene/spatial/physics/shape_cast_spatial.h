/**************************************************************************/
/*  shape_cast_spatial.h                                                       */

#pragma once

#include "scene/resources/material.h"
#include "scene/resources/spatial/shape_spatial.h"
#include "scene/spatial/entity_spatial.h"
#include "systems/physics_spatial/physics_system_spatial_types.h"

class CollisionObject3D;

class ShapeCast3D : public Entity3D {
	ORBLIT_CLASS(ShapeCast3D, Entity3D);

	bool enabled = true;

	Ref<Shape3D> shape;
	RID shape_rid;
	Vector3 target_position = Vector3(0, -1, 0);

	HashSet<RID> exclude;
	real_t margin = 0.0;
	uint32_t collision_mask = 1;
	bool exclude_parent_body = true;
	bool collide_with_areas = false;
	bool collide_with_bodies = true;

	Ref<Material> debug_material;
	Color debug_shape_custom_color = Color(0.0, 0.0, 0.0);
	Vector<Vector3> debug_shape_vertices;
	Vector<Vector3> debug_line_vertices;

	void _create_debug_shape();
	void _update_debug_shape();
	void _update_debug_shape_material(bool in_check_collision = false);
	void _update_debug_shape_vertices();
	void _clear_debug_shape();
	void _physics_debug_changed();

	// Result
	int max_results = 32;
	Vector<PS3DT::ShapeRestInfo> result;
	bool collided = false;
	real_t collision_safe_fraction = 1.0;
	real_t collision_unsafe_fraction = 1.0;

	RID debug_instance;
	Ref<ArrayMesh> debug_mesh;

protected:
	virtual void fti_update_systems_xform() override;

	void _notification(int in_what);
	void _update_shapecast_state();
	void _shape_changed();
	static void register_members();

public:
	void set_collide_with_areas(bool in_clip);
	bool is_collide_with_areas_enabled() const;

	void set_collide_with_bodies(bool in_clip);
	bool is_collide_with_bodies_enabled() const;

	void set_enabled(bool in_enabled);
	bool is_enabled() const;

	void set_shape(const Ref<Shape3D> &in_shape);
	Ref<Shape3D> get_shape() const;

	void set_target_position(const Vector3 &in_point);
	Vector3 get_target_position() const;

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

	const Color &get_debug_shape_custom_color() const;
	void set_debug_shape_custom_color(const Color &in_color);

	const Vector<Vector3> &get_debug_shape_vertices() const;
	const Vector<Vector3> &get_debug_line_vertices() const;

	Ref<StandardMaterial3D> get_debug_material();

	Array get_collision_result() const;
	int get_collision_count() const;
	Object *get_collider(int in_idx_arg) const;
	RID get_collider_rid(int in_idx_arg) const;
	int get_collider_shape(int in_idx_arg) const;
	Vector3 get_collision_point(int in_idx_arg) const;
	Vector3 get_collision_normal(int in_idx_arg) const;

	real_t get_closest_collision_safe_fraction() const;
	real_t get_closest_collision_unsafe_fraction() const;

	void force_shapecast_update();
	bool is_colliding() const;

	void add_exception_rid(const RID &in_rid);
	void add_exception(RequiredParam<const CollisionObject3D> in_node_arg);
	void remove_exception_rid(const RID &in_rid);
	void remove_exception(RequiredParam<const CollisionObject3D> in_node_arg);
	void clear_exceptions();

	virtual PackedStringArray get_configuration_warnings() const override;

	ShapeCast3D();
};
