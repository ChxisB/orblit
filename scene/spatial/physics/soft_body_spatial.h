/**************************************************************************/
/*  soft_body_spatial.h                                                        */

#pragma once

#include "scene/spatial/mesh_instance_spatial.h"
#include "systems/physics_spatial/physics_system_spatial.h"

class PhysicsBody3D;

class SoftBodyRenderingSystemHandler : public PhysicsSystem3DRenderingSystemHandler {
	friend class SoftBody3D;

	RID mesh;
	int surface = 0;
	Vector<uint8_t> buffer;
	uint32_t stride = 0;
	uint32_t normal_stride = 0;
	uint32_t offset_vertices = 0;
	uint32_t offset_normal = 0;

	uint8_t *write_buffer = nullptr;

private:
	SoftBodyRenderingSystemHandler();
	bool is_ready(RID in_mesh_rid) const { return mesh.is_valid() && mesh == in_mesh_rid; }
	void prepare(RID in_mesh_rid, int in_surface);
	void clear();
	void open();
	void close();
	void commit_changes();

public:
	void set_vertex(int in_vertex_id, const Vector3 &in_vertex) override;
	void set_normal(int in_vertex_id, const Vector3 &in_normal) override;
	void set_aabb(const AABB &in_aabb_arg) override;
};

class SoftBody3D : public MeshInstance3D {
	ORBLIT_CLASS(SoftBody3D, MeshInstance3D);

public:
	enum DisableMode {
		DISABLE_MODE_REMOVE,
		DISABLE_MODE_KEEP_ACTIVE,
	};

	struct PinnedPoint {
		int point_index = -1;
		EntityPath spatial_attachment_path;
		Entity3D *spatial_attachment = nullptr; // Cache
		Vector3 offset;

		PinnedPoint();
		PinnedPoint(const PinnedPoint &obj_tocopy);
		void operator=(const PinnedPoint &obj);
	};

private:
	SoftBodyRenderingSystemHandler *rendering_system_handler = nullptr;

	RID physics_rid;

	DisableMode disable_mode = DISABLE_MODE_REMOVE;

	RID owned_mesh;
	uint32_t collision_mask = 1;
	uint32_t collision_layer = 1;
	EntityPath parent_collision_ignore;
	Vector<PinnedPoint> pinned_points;
	bool simulation_started = false;
	bool pinned_points_cache_dirty = true;

	Ref<ArrayMesh> debug_mesh_cache;
	class MeshInstance3D *debug_mesh = nullptr;

	bool capture_input_on_drag = false;
	bool ray_pickable = true;

	void _update_pickable();

	void _update_physics_system();
	void _draw_soft_mesh();

	void _prepare_physics_system();
	void _become_mesh_owner();

protected:
	bool _set(const StringName &in_name_arg, const Variant &in_value);
	bool _get(const StringName &in_name_arg, Variant &out_ret) const;
	void _get_property_list(List<PropertyInfo> *in_list_arg) const;

	bool _set_property_pinned_points_indices(const Array &in_indices_arg);
	bool _set_property_pinned_points_attachment(int in_item, const String &in_what, const Variant &in_value);
	bool _get_property_pinned_points(int in_item, const String &in_what, Variant &out_ret) const;

	void _notification(int in_what);
	static void register_members();

	PackedStringArray get_configuration_warnings() const override;

public:
	RID get_physics_rid() const { return physics_rid; }

	void set_collision_mask(uint32_t in_mask_arg);
	uint32_t get_collision_mask() const;

	void set_collision_layer(uint32_t in_layer);
	uint32_t get_collision_layer() const;

	void set_collision_layer_value(int in_layer_number, bool in_value);
	bool get_collision_layer_value(int in_layer_number) const;

	void set_collision_mask_value(int in_layer_number, bool in_value);
	bool get_collision_mask_value(int in_layer_number) const;

	void set_disable_mode(DisableMode in_mode);
	DisableMode get_disable_mode() const;

	void set_parent_collision_ignore(const EntityPath &in_parent_collision_ignore);
	const EntityPath &get_parent_collision_ignore() const;
	int get_point_count() const;

	void set_pinned_points_indices(Vector<PinnedPoint> in_pinned_points_indices);
	Vector<PinnedPoint> get_pinned_points_indices();

	void set_simulation_precision(int in_simulation_precision);
	int get_simulation_precision();

	void set_total_mass(real_t in_total_mass);
	real_t get_total_mass();

	void set_linear_stiffness(real_t in_linear_stiffness);
	real_t get_linear_stiffness();

	void set_shrinking_factor(real_t in_shrinking_factor);
	real_t get_shrinking_factor();

	void set_pressure_coefficient(real_t in_pressure_coefficient);
	real_t get_pressure_coefficient();

	void set_damping_coefficient(real_t in_damping_coefficient);
	real_t get_damping_coefficient();

	void set_drag_coefficient(real_t in_drag_coefficient);
	real_t get_drag_coefficient();

	TypedArray<PhysicsBody3D> get_collision_exceptions();
	void add_collision_exception_with(RequiredParam<Entity> in_node_arg);
	void remove_collision_exception_with(RequiredParam<Entity> in_node_arg);

	Vector3 get_point_transform(int in_point_index);

	void pin_point(int in_point_index, bool pin, const EntityPath &in_spatial_attachment_path = EntityPath(), int in_insert_at = -1);
	bool is_point_pinned(int in_point_index) const;

	void _pin_point_deferred(int in_point_index, bool pin, const EntityPath in_spatial_attachment_path);

	void set_ray_pickable(bool in_ray_pickable);
	bool is_ray_pickable() const;

	void apply_impulse(int in_point_index, const Vector3 &in_impulse);
	void apply_force(int in_point_index, const Vector3 &in_force);
	void apply_central_impulse(const Vector3 &in_impulse);
	void apply_central_force(const Vector3 &in_force);

	SoftBody3D();
	~SoftBody3D();

private:
	void _make_cache_dirty();
	void _update_cache_pin_points_datas();

	void _pin_point_on_physics_system(int in_point_index, bool pin);
	void _add_pinned_point(int in_point_index, const EntityPath &in_spatial_attachment_path, int in_insert_at = -1);
	void _reset_points_offsets();

	void _remove_pinned_point(int in_point_index);
	int _get_pinned_point(int in_point_index, PinnedPoint *&out_point) const;
	int _has_pinned_point(int in_point_index) const;
};

DECLARE_VARIANT_ENUM(SoftBody3D::DisableMode);
