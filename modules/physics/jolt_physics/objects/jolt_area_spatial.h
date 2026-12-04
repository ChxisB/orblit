/**************************************************************************/
/*  jolt_area_spatial.h                                                        */

#pragma once

#include "jolt_shaped_object_spatial.h"

#include "systems/physics_spatial/physics_system_spatial_enums.h"

class JoltBody3D;
class JoltSoftBody3D;

class JoltArea3D final : public JoltShapedObject3D {
public:
	typedef PS3DE::AreaSpaceOverrideMode OverrideMode;

private:
	struct BodyIDHasher {
		static uint32_t hash(const JPH::BodyID &in_id_arg) { return hash_fmix32(in_id_arg.GetIndexAndSequenceNumber()); }
	};

	struct ShapeIDPair {
		JPH::SubShapeID other;
		JPH::SubShapeID self;

		ShapeIDPair(JPH::SubShapeID in_other, JPH::SubShapeID in_self) :
				other(in_other), self(in_self) {}

		static uint32_t hash(const ShapeIDPair &in_pair) {
			uint32_t hash = hash_murmur3_one_32(in_pair.other.GetValue());
			hash = hash_murmur3_one_32(in_pair.self.GetValue(), hash);
			return hash_fmix32(hash);
		}

		friend bool operator==(const ShapeIDPair &in_lhs, const ShapeIDPair &in_rhs) {
			return (in_lhs.other == in_rhs.other) && (in_lhs.self == in_rhs.self);
		}
	};

	struct ShapeIndexPair {
		int other = -1;
		int self = -1;

		ShapeIndexPair() = default;

		ShapeIndexPair(int in_other, int in_self) :
				other(in_other), self(in_self) {}

		static uint32_t hash(const ShapeIndexPair &in_pair) {
			uint32_t hash = hash_murmur3_one_32(in_pair.other);
			hash = hash_murmur3_one_32(in_pair.self, hash);
			return hash_fmix32(hash);
		}

		friend bool operator==(const ShapeIndexPair &in_lhs, const ShapeIndexPair &in_rhs) {
			return (in_lhs.other == in_rhs.other) && (in_lhs.self == in_rhs.self);
		}
	};

	struct Overlap {
		HashMap<ShapeIDPair, ShapeIndexPair, ShapeIDPair> shape_pairs;
		HashMap<ShapeIndexPair, int, ShapeIndexPair> ref_counts;
		LocalVector<ShapeIndexPair> pending_added;
		LocalVector<ShapeIndexPair> pending_removed;
		RID rid;
		ObjectID instance_id;
	};

	typedef HashMap<JPH::BodyID, Overlap, BodyIDHasher> OverlapsById;

	SelfList<JoltArea3D> call_queries_element;

	OverlapsById bodies_by_id;
	OverlapsById areas_by_id;

	Vector3 gravity_vector = Vector3(0, -1, 0);
	Vector3 wind_source;
	Vector3 wind_direction;

	Callable body_monitor_callback;
	Callable area_monitor_callback;

	float priority = 0.0f;
	float gravity = 9.8f;
	float point_gravity_distance = 0.0f;
	float linear_damp = 0.1f;
	float angular_damp = 0.1f;
	float wind_pressure = 0.0f;
	float wind_attenuation_factor = 0.0f;

	OverrideMode gravity_mode = PS3DE::AREA_SPACE_OVERRIDE_DISABLED;
	OverrideMode linear_damp_mode = PS3DE::AREA_SPACE_OVERRIDE_DISABLED;
	OverrideMode angular_damp_mode = PS3DE::AREA_SPACE_OVERRIDE_DISABLED;

	bool monitorable = false;
	bool point_gravity = false;

	virtual JPH::BroadPhaseLayer _get_broad_phase_layer() const override;
	virtual JPH::ObjectLayer _get_object_layer() const override;

	virtual JPH::EMotionType _get_motion_type() const override { return JPH::EMotionType::Kinematic; }

	bool _should_sleep() const { return !is_monitoring(); }

	virtual void _add_to_space() override;

	void _enqueue_call_queries();
	void _dequeue_call_queries();

	void _add_shape_pair(Overlap &in_overlap, const JPH::BodyID &in_body_id, const JPH::SubShapeID &in_other_shape_id, const JPH::SubShapeID &in_self_shape_id);
	bool _remove_shape_pair(Overlap &in_overlap, const JPH::SubShapeID &in_other_shape_id, const JPH::SubShapeID &in_self_shape_id);

	void _flush_events(OverlapsById &in_objects, Callable &in_callback);
	void _report_event(Callable &in_callback, PS3DE::AreaBodyStatus in_status, const RID &in_other_rid, ObjectID in_other_instance_id, int in_other_shape_index, int in_self_shape_index);

	void _notify_body_entered(const JPH::BodyID &in_body_id);
	void _notify_body_exited(const JPH::BodyID &in_body_id);
	void _notify_bodies_updated(bool in_priority_changed = false);

	void _remove_all_overlaps();

	void _update_sleeping();
	void _update_group_filter();

	virtual void _space_changing() override;
	virtual void _space_changed() override;
	void _events_changed();
	void _body_monitoring_changed();
	void _area_monitoring_changed();
	void _monitorable_changed();

public:
	JoltArea3D();

	void set_transform(Transform3D in_transform);

	Variant get_param(PS3DE::AreaParameter in_param) const;
	void set_param(PS3DE::AreaParameter in_param, const Variant &in_value);

	bool has_body_monitor_callback() const { return !body_monitor_callback.is_null(); }
	void set_body_monitor_callback(const Callable &in_callback);

	bool has_area_monitor_callback() const { return !area_monitor_callback.is_null(); }
	void set_area_monitor_callback(const Callable &in_callback);

	bool is_monitoring_bodies() const { return has_body_monitor_callback(); }
	bool is_monitoring_areas() const { return has_area_monitor_callback(); }
	bool is_monitoring() const { return is_monitoring_bodies() || is_monitoring_areas(); }

	bool is_monitorable() const { return monitorable; }
	void set_monitorable(bool in_monitorable);

	bool can_monitor(const JoltBody3D &in_other) const;
	bool can_monitor(const JoltSoftBody3D &in_other) const;
	bool can_monitor(const JoltArea3D &in_other) const;

	virtual bool can_interact_with(const JoltBody3D &in_other) const override;
	virtual bool can_interact_with(const JoltSoftBody3D &in_other) const override;
	virtual bool can_interact_with(const JoltArea3D &in_other) const override;

	virtual Vector3 get_velocity_at_position(const Vector3 &in_position) const override { return Vector3(); }

	virtual bool reports_contacts() const override { return false; }

	float get_priority() const { return priority; }
	void set_priority(float in_priority);

	float get_gravity() const { return gravity; }
	void set_gravity(float in_gravity);

	bool is_point_gravity() const { return point_gravity; }
	void set_point_gravity(bool in_enabled);

	float get_point_gravity_distance() const { return point_gravity_distance; }
	void set_point_gravity_distance(float in_distance);

	float get_linear_damp() const { return linear_damp; }
	void set_linear_damp(float in_damp);

	float get_angular_damp() const { return angular_damp; }
	void set_angular_damp(float in_damp);

	OverrideMode get_gravity_mode() const { return gravity_mode; }
	void set_gravity_mode(OverrideMode in_mode);

	OverrideMode get_linear_damp_mode() const { return linear_damp_mode; }
	void set_linear_damp_mode(OverrideMode in_mode);

	OverrideMode get_angular_damp_mode() const { return angular_damp_mode; }
	void set_angular_damp_mode(OverrideMode in_mode);

	Vector3 get_gravity_vector() const { return gravity_vector; }
	void set_gravity_vector(const Vector3 &in_vector);

	float get_wind_pressure() const { return wind_pressure; }
	void set_wind_pressure(float in_wind_pressure) { wind_pressure = in_wind_pressure; }

	float get_wind_attenuation_factor() const { return wind_attenuation_factor; }
	void set_wind_attenuation_factor(float in_wind_attenuation_factor) { wind_attenuation_factor = in_wind_attenuation_factor; }

	const Vector3 &get_wind_source() const { return wind_source; }
	void set_wind_source(const Vector3 &in_wind_source) { wind_source = in_wind_source; }

	const Vector3 &get_wind_direction() const { return wind_direction; }
	void set_wind_direction(const Vector3 &in_wind_direction) { wind_direction = in_wind_direction; }

	Vector3 compute_gravity(const Vector3 &in_position) const;

	void body_shape_entered(const JPH::BodyID &in_body_id, const JPH::SubShapeID &in_other_shape_id, const JPH::SubShapeID &in_self_shape_id);
	bool body_shape_exited(const JPH::BodyID &in_body_id, const JPH::SubShapeID &in_other_shape_id, const JPH::SubShapeID &in_self_shape_id);

	void area_shape_entered(const JPH::BodyID &in_body_id, const JPH::SubShapeID &in_other_shape_id, const JPH::SubShapeID &in_self_shape_id);
	bool area_shape_exited(const JPH::BodyID &in_body_id, const JPH::SubShapeID &in_other_shape_id, const JPH::SubShapeID &in_self_shape_id);

	bool shape_exited(const JPH::BodyID &in_body_id, const JPH::SubShapeID &in_other_shape_id, const JPH::SubShapeID &in_self_shape_id);

	void call_queries();

	virtual bool has_custom_center_of_mass() const override { return false; }
	virtual Vector3 get_center_of_mass_custom() const override { return Vector3(); }

	// Incorporates the value provided by `in_getter` into `in_value` according to the override mode `in_mode`.
	// Returns true if further calls to this function should stop (i.e. value has been replaced entirely).
	template <typename TValue, typename TGetter>
	static bool apply_override(TValue &in_value, PS3DE::AreaSpaceOverrideMode in_mode, TGetter &&in_getter);
};

template <typename TValue, typename TGetter>
inline bool JoltArea3D::apply_override(TValue &in_value, PS3DE::AreaSpaceOverrideMode in_mode, TGetter &&in_getter) {
	switch (in_mode) {
		case PS3DE::AREA_SPACE_OVERRIDE_DISABLED: {
			return false;
		}
		case PS3DE::AREA_SPACE_OVERRIDE_COMBINE: {
			in_value += in_getter();
			return false;
		}
		case PS3DE::AREA_SPACE_OVERRIDE_COMBINE_REPLACE: {
			in_value += in_getter();
			return true;
		}
		case PS3DE::AREA_SPACE_OVERRIDE_REPLACE: {
			in_value = in_getter();
			return true;
		}
		case PS3DE::AREA_SPACE_OVERRIDE_REPLACE_COMBINE: {
			in_value = in_getter();
			return false;
		}
		default: {
			RETURN_VALUE_AFTER_ERROR_MSG(false, vformat("Unhandled override mode: '%d'. This should not happen. Please report this.", in_mode));
		}
	}
}
