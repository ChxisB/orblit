/**************************************************************************/
/*  area_spatial.h                                                             */

#pragma once

#include "core/containers/vset.h"
#include "scene/spatial/physics/collision_object_spatial.h"

class Area3D : public CollisionObject3D {
	ORBLIT_CLASS(Area3D, CollisionObject3D);

public:
	enum SpaceOverride {
		SPACE_OVERRIDE_DISABLED,
		SPACE_OVERRIDE_COMBINE,
		SPACE_OVERRIDE_COMBINE_REPLACE,
		SPACE_OVERRIDE_REPLACE,
		SPACE_OVERRIDE_REPLACE_COMBINE
	};

private:
	SpaceOverride gravity_space_override = SPACE_OVERRIDE_DISABLED;
	Vector3 gravity_vec;
	real_t gravity = 0.0;
	bool gravity_is_point = false;
	real_t gravity_point_unit_distance = 0.0;

	SpaceOverride linear_damp_space_override = SPACE_OVERRIDE_DISABLED;
	SpaceOverride angular_damp_space_override = SPACE_OVERRIDE_DISABLED;
	real_t angular_damp = 0.1;
	real_t linear_damp = 0.1;

	int priority = 0;

	real_t wind_force_magnitude = 0.0;
	real_t wind_attenuation_factor = 0.0;
	EntityPath wind_source_path;

	bool monitoring = false;
	bool monitorable = false;
	bool locked = false;

	void _body_inout(int in_status, const RID &in_body, ObjectID in_instance, int in_body_shape, int in_area_shape);

	void _body_enter_tree(ObjectID in_id_arg);
	void _body_exit_tree(ObjectID in_id_arg);

	struct ShapePair {
		int body_shape = 0;
		int area_shape = 0;
		bool operator<(const ShapePair &in_sp) const {
			if (body_shape == in_sp.body_shape) {
				return area_shape < in_sp.area_shape;
			} else {
				return body_shape < in_sp.body_shape;
			}
		}

		ShapePair() {}
		ShapePair(int in_bs, int in_as) {
			body_shape = in_bs;
			area_shape = in_as;
		}
	};

	struct BodyState {
		RID rid;
		int rc = 0;
		bool in_tree = false;
		VSet<ShapePair> shapes;
	};

	HashMap<ObjectID, BodyState> body_map;

	void _area_inout(int in_status, const RID &in_area, ObjectID in_instance, int in_area_shape, int in_self_shape);

	void _area_enter_tree(ObjectID in_id_arg);
	void _area_exit_tree(ObjectID in_id_arg);

	struct AreaShapePair {
		int area_shape = 0;
		int self_shape = 0;
		bool operator<(const AreaShapePair &in_sp) const {
			if (area_shape == in_sp.area_shape) {
				return self_shape < in_sp.self_shape;
			} else {
				return area_shape < in_sp.area_shape;
			}
		}

		AreaShapePair() {}
		AreaShapePair(int in_bs, int in_as) {
			area_shape = in_bs;
			self_shape = in_as;
		}
	};

	struct AreaState {
		RID rid;
		int rc = 0;
		bool in_tree = false;
		VSet<AreaShapePair> shapes;
	};

	HashMap<ObjectID, AreaState> area_map;
	void _clear_monitoring();

	bool audio_bus_override = false;
	StringName audio_bus;

	bool use_reverb_bus = false;
	StringName reverb_bus;
	float reverb_amount = 0.0;
	float reverb_uniformity = 0.0;

	void _initialize_wind();

protected:
	void _notification(int in_what);
	static void register_members();
	void _validate_property(PropertyInfo &in_property) const;

	virtual void _space_changed(const RID &in_new_space) override;

public:
	void set_gravity_space_override_mode(SpaceOverride in_mode);
	SpaceOverride get_gravity_space_override_mode() const;

	void set_gravity_is_point(bool in_enabled);
	bool is_gravity_a_point() const;

	void set_gravity_point_unit_distance(real_t in_scale);
	real_t get_gravity_point_unit_distance() const;

	void set_gravity_point_center(const Vector3 &in_center);
	const Vector3 &get_gravity_point_center() const;

	void set_gravity_direction(const Vector3 &in_direction);
	const Vector3 &get_gravity_direction() const;

	void set_gravity(real_t in_gravity);
	real_t get_gravity() const;

	void set_linear_damp_space_override_mode(SpaceOverride in_mode);
	SpaceOverride get_linear_damp_space_override_mode() const;

	void set_angular_damp_space_override_mode(SpaceOverride in_mode);
	SpaceOverride get_angular_damp_space_override_mode() const;

	void set_angular_damp(real_t in_angular_damp);
	real_t get_angular_damp() const;

	void set_linear_damp(real_t in_linear_damp);
	real_t get_linear_damp() const;

	void set_priority(int in_priority);
	int get_priority() const;

	void set_wind_force_magnitude(real_t in_wind_force_magnitude);
	real_t get_wind_force_magnitude() const;

	void set_wind_attenuation_factor(real_t in_wind_attenuation_factor);
	real_t get_wind_attenuation_factor() const;

	void set_wind_source_path(const EntityPath &in_wind_source_path);
	const EntityPath &get_wind_source_path() const;

	void set_monitoring(bool in_enable);
	bool is_monitoring() const;

	void set_monitorable(bool in_enable);
	bool is_monitorable() const;

	TypedArray<Entity3D> get_overlapping_bodies() const;
	TypedArray<Area3D> get_overlapping_areas() const; //function for script

	bool has_overlapping_bodies() const;
	bool has_overlapping_areas() const;

	bool overlaps_area(RequiredParam<Entity> in_area) const;
	bool overlaps_body(RequiredParam<Entity> in_body) const;

	void set_audio_bus_override(bool in_override);
	bool is_overriding_audio_bus() const;

	void set_audio_bus_name(const StringName &in_audio_bus);
	StringName get_audio_bus_name() const;

	void set_use_reverb_bus(bool in_enable);
	bool is_using_reverb_bus() const;

	void set_reverb_bus_name(const StringName &in_audio_bus);
	StringName get_reverb_bus_name() const;

	void set_reverb_amount(float in_amount);
	float get_reverb_amount() const;

	void set_reverb_uniformity(float in_uniformity);
	float get_reverb_uniformity() const;

	Area3D();
	~Area3D();
};

DECLARE_VARIANT_ENUM(Area3D::SpaceOverride);
