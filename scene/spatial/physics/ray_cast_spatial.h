/**************************************************************************/
/*  ray_cast_spatial.h                                                         */

#pragma once

#include "scene/resources/material.h"
#include "scene/spatial/entity_spatial.h"

class ArrayMesh;
class CollisionObject3D;

class RayCast3D : public Entity3D {
	ORBLIT_CLASS(RayCast3D, Entity3D);

	bool enabled = true;
	bool collided = false;
	ObjectID against;
	RID against_rid;
	int against_shape = 0;
	Vector3 collision_point;
	Vector3 collision_normal;
	int collision_face_index = -1;

	Vector3 target_position = Vector3(0, -1, 0);
	HashSet<RID> exclude;

	uint32_t collision_mask = 1;
	bool exclude_parent_body = true;

	Ref<Material> debug_material;
	Color debug_shape_custom_color = Color(0.0, 0.0, 0.0);
	int debug_shape_thickness = 2;
	Vector<Vector3> debug_shape_vertices;
	Vector<Vector3> debug_line_vertices;

	void _create_debug_shape();
	void _update_debug_shape();
	void _update_debug_shape_material(bool in_check_collision = false);
	void _update_debug_shape_vertices();
	void _clear_debug_shape();
	void _physics_debug_changed();

	bool collide_with_areas = false;
	bool collide_with_bodies = true;

	bool hit_from_inside = false;
	bool hit_back_faces = true;

	RID debug_instance;
	Ref<ArrayMesh> debug_mesh;

protected:
	virtual void fti_update_systems_xform() override;

	void _notification(int in_what);
	void _update_raycast_state();
	static void register_members();

public:
	void set_collide_with_areas(bool in_enabled);
	bool is_collide_with_areas_enabled() const;

	void set_collide_with_bodies(bool in_enabled);
	bool is_collide_with_bodies_enabled() const;

	void set_hit_from_inside(bool in_enabled);
	bool is_hit_from_inside_enabled() const;

	void set_hit_back_faces(bool in_enabled);
	bool is_hit_back_faces_enabled() const;

	void set_enabled(bool in_enabled);
	bool is_enabled() const;

	void set_target_position(const Vector3 &in_point);
	Vector3 get_target_position() const;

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

	int get_debug_shape_thickness() const;
	void set_debug_shape_thickness(const int in_debug_thickness);

	void force_raycast_update();
	bool is_colliding() const;
	Object *get_collider() const;
	RID get_collider_rid() const;
	int get_collider_shape() const;
	Vector3 get_collision_point() const;
	Vector3 get_collision_normal() const;
	int get_collision_face_index() const;

	void add_exception_rid(const RID &in_rid);
	void add_exception(RequiredParam<const CollisionObject3D> in_node_arg);
	void remove_exception_rid(const RID &in_rid);
	void remove_exception(RequiredParam<const CollisionObject3D> in_node_arg);
	void clear_exceptions();

	RayCast3D();
};
