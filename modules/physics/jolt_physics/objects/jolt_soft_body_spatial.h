/**************************************************************************/
/*  jolt_soft_body_spatial.h                                                   */

#pragma once

#include "jolt_object_spatial.h"

#include "systems/physics_spatial/physics_system_spatial_enums.h"

#include <Jolt/Jolt.h>

#include <Jolt/Physics/SoftBody/SoftBodyCreationSettings.h>
#include <Jolt/Physics/SoftBody/SoftBodySharedSettings.h>

class JoltArea3D;
class JoltSpace3D;
class PhysicsSystem3DRenderingSystemHandler;

class JoltSoftBody3D final : public JoltObject3D {
	HashSet<int> pinned_vertices;

	LocalVector<int> mesh_to_physics;
	LocalVector<JoltArea3D *> areas;
	LocalVector<Vector3> normals;
	LocalVector<RID> exceptions;

	RID mesh;

	JPH::SoftBodyCreationSettings *jolt_settings = new JPH::SoftBodyCreationSettings();

	float mass = 1.0f;
	float pressure = 0.0f;
	float linear_damping = 0.01f;
	float stiffness_coefficient = 0.5f;
	float shrinking_factor = 0.0f;

	int simulation_precision = 5;

	virtual JPH::BroadPhaseLayer _get_broad_phase_layer() const override;
	virtual JPH::ObjectLayer _get_object_layer() const override;

	virtual void _space_changing() override;
	virtual void _space_changed() override;

	virtual void _add_to_space() override;

	JPH::SoftBodySharedSettings *_create_shared_settings();

	void _apply_environmental_forces(float in_step_arg);

	void _update_mass();
	void _update_pressure();
	void _update_damping();
	void _update_simulation_precision();
	void _update_group_filter();

	void _try_rebuild();

	void _mesh_changed();
	void _simulation_precision_changed();
	void _mass_changed();
	void _pressure_changed();
	void _damping_changed();
	void _pins_changed();
	void _vertices_changed();
	void _exceptions_changed();
	void _motion_changed();
	void _transform_changed();
	void _areas_changed();

public:
	JoltSoftBody3D();
	virtual ~JoltSoftBody3D() override;

	void add_collision_exception(const RID &in_excepted_body);
	void remove_collision_exception(const RID &in_excepted_body);
	bool has_collision_exception(const RID &in_excepted_body) const;

	const LocalVector<RID> &get_collision_exceptions() const { return exceptions; }

	void add_area(JoltArea3D *in_area);
	void remove_area(JoltArea3D *in_area);

	virtual bool can_interact_with(const JoltBody3D &in_other) const override;
	virtual bool can_interact_with(const JoltSoftBody3D &in_other) const override;
	virtual bool can_interact_with(const JoltArea3D &in_other) const override;

	virtual bool reports_contacts() const override { return false; }

	virtual Vector3 get_velocity_at_position(const Vector3 &in_position) const override;

	virtual void pre_step(float in_step_arg) override;

	void set_mesh(const RID &in_mesh);

	bool is_pickable() const { return pickable; }
	void set_pickable(bool in_enabled) { pickable = in_enabled; }

	bool is_sleeping() const;
	void set_is_sleeping(bool in_enabled);

	bool is_sleep_allowed() const;
	void set_is_sleep_allowed(bool in_enabled);

	void put_to_sleep() { set_is_sleeping(true); }
	void wake_up() { set_is_sleeping(false); }

	int get_simulation_precision() const { return simulation_precision; }
	void set_simulation_precision(int in_precision);

	float get_mass() const { return mass; }
	void set_mass(float in_mass);

	float get_stiffness_coefficient() const;
	void set_stiffness_coefficient(float in_coefficient);

	float get_shrinking_factor() const;
	void set_shrinking_factor(float in_shrinking_factor);

	float get_pressure() const { return pressure; }
	void set_pressure(float in_pressure);

	float get_linear_damping() const { return linear_damping; }
	void set_linear_damping(float in_damping);

	float get_drag() const;
	void set_drag(float in_drag);

	Variant get_state(PS3DE::BodyState in_state_arg) const;
	void set_state(PS3DE::BodyState in_state_arg, const Variant &in_value);

	Transform3D get_transform() const;
	void set_transform(const Transform3D &in_transform);

	AABB get_bounds() const;

	void update_rendering_system(PhysicsSystem3DRenderingSystemHandler *in_rendering_system_handler);

	Vector3 get_vertex_position(int in_index);
	void set_vertex_position(int in_index, const Vector3 &in_position);

	void pin_vertex(int in_index);
	void unpin_vertex(int in_index);

	void unpin_all_vertices();

	bool is_vertex_pinned(int in_index) const;

	void apply_vertex_impulse(int in_index, const Vector3 &in_impulse);
	void apply_vertex_force(int in_index, const Vector3 &in_force);
	void apply_central_impulse(const Vector3 &in_impulse);
	void apply_central_force(const Vector3 &in_force);
};
