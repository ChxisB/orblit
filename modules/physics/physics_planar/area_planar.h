/**************************************************************************/
/*  area_planar.h                                                             */

#pragma once

#include "collision_object_planar.h"

#include "core/containers/hash_set.h"
#include "core/containers/self_list.h"
#include "core/variant/callable.h"

class OrblitSpace2D;
class OrblitBody2D;
class OrblitConstraint2D;

class OrblitArea2D : public OrblitCollisionObject2D {
	PS2DE::AreaSpaceOverrideMode gravity_override_mode = PS2DE::AREA_SPACE_OVERRIDE_DISABLED;
	PS2DE::AreaSpaceOverrideMode linear_damping_override_mode = PS2DE::AREA_SPACE_OVERRIDE_DISABLED;
	PS2DE::AreaSpaceOverrideMode angular_damping_override_mode = PS2DE::AREA_SPACE_OVERRIDE_DISABLED;

	real_t gravity = 9.80665;
	Vector2 gravity_vector = Vector2(0, -1);
	bool gravity_is_point = false;
	real_t gravity_point_unit_distance = 0.0;
	real_t linear_damp = 0.1;
	real_t angular_damp = 1.0;
	int priority = 0;
	bool monitorable = false;

	Callable monitor_callback;

	Callable area_monitor_callback;

	SelfList<OrblitArea2D> monitor_query_list;
	SelfList<OrblitArea2D> moved_list;

	struct BodyKey {
		RID rid;
		ObjectID instance_id;
		uint32_t body_shape = 0;
		uint32_t area_shape = 0;

		static uint32_t hash(const BodyKey &in_key) {
			uint32_t h = hash_one_uint64(in_key.rid.get_id());
			h = hash_murmur3_one_64(in_key.instance_id, h);
			h = hash_murmur3_one_32(in_key.area_shape, h);
			return hash_fmix32(hash_murmur3_one_32(in_key.body_shape, h));
		}

		_FORCE_INLINE_ bool operator==(const BodyKey &in_key) const {
			return rid == in_key.rid && instance_id == in_key.instance_id && body_shape == in_key.body_shape && area_shape == in_key.area_shape;
		}

		_FORCE_INLINE_ BodyKey() {}
		BodyKey(OrblitBody2D *in_body, uint32_t in_body_shape, uint32_t in_area_shape);
		BodyKey(OrblitArea2D *in_body, uint32_t in_body_shape, uint32_t in_area_shape);
	};

	struct BodyState {
		int state = 0;
		_FORCE_INLINE_ void inc() { state++; }
		_FORCE_INLINE_ void dec() { state--; }
	};

	HashMap<BodyKey, BodyState, BodyKey> monitored_bodies;
	HashMap<BodyKey, BodyState, BodyKey> monitored_areas;

	HashSet<OrblitConstraint2D *> constraints;

	virtual void _shapes_changed() override;
	void _queue_monitor_update();
	static void _send_monitor_event(const Callable &in_callback, PS2DE::AreaBodyStatus in_status, const BodyKey &in_key);
	static void _flush_monitor_events(HashMap<BodyKey, BodyState, BodyKey> &in_events, Callable &in_callback);

	void _set_space_override_mode(PS2DE::AreaSpaceOverrideMode &out_mode_arg, PS2DE::AreaSpaceOverrideMode in_new_mode);

public:
	void set_monitor_callback(const Callable &in_callback);
	_FORCE_INLINE_ bool has_monitor_callback() const { return monitor_callback.is_valid(); }

	void set_area_monitor_callback(const Callable &in_callback);
	_FORCE_INLINE_ bool has_area_monitor_callback() const { return area_monitor_callback.is_valid(); }

	_FORCE_INLINE_ void add_body_to_query(OrblitBody2D *in_body, uint32_t in_body_shape, uint32_t in_area_shape);
	_FORCE_INLINE_ void remove_body_from_query(OrblitBody2D *in_body, uint32_t in_body_shape, uint32_t in_area_shape);

	_FORCE_INLINE_ void add_area_to_query(OrblitArea2D *in_area, uint32_t in_area_shape, uint32_t in_self_shape);
	_FORCE_INLINE_ void remove_area_from_query(OrblitArea2D *in_area, uint32_t in_area_shape, uint32_t in_self_shape);

	void set_param(PS2DE::AreaParameter in_param, const Variant &in_value);
	Variant get_param(PS2DE::AreaParameter in_param) const;

	_FORCE_INLINE_ void set_gravity(real_t in_gravity) { gravity = in_gravity; }
	_FORCE_INLINE_ real_t get_gravity() const { return gravity; }

	_FORCE_INLINE_ void set_gravity_vector(const Vector2 &in_gravity) { gravity_vector = in_gravity; }
	_FORCE_INLINE_ Vector2 get_gravity_vector() const { return gravity_vector; }

	_FORCE_INLINE_ void set_gravity_as_point(bool in_enable) { gravity_is_point = in_enable; }
	_FORCE_INLINE_ bool is_gravity_point() const { return gravity_is_point; }

	_FORCE_INLINE_ void set_gravity_point_unit_distance(real_t scale) { gravity_point_unit_distance = scale; }
	_FORCE_INLINE_ real_t get_gravity_point_unit_distance() const { return gravity_point_unit_distance; }

	_FORCE_INLINE_ void set_linear_damp(real_t in_linear_damp) { linear_damp = in_linear_damp; }
	_FORCE_INLINE_ real_t get_linear_damp() const { return linear_damp; }

	_FORCE_INLINE_ void set_angular_damp(real_t in_angular_damp) { angular_damp = in_angular_damp; }
	_FORCE_INLINE_ real_t get_angular_damp() const { return angular_damp; }

	_FORCE_INLINE_ void set_priority(int in_priority) { priority = in_priority; }
	_FORCE_INLINE_ int get_priority() const { return priority; }

	_FORCE_INLINE_ void add_constraint(OrblitConstraint2D *in_constraint) { constraints.insert(in_constraint); }
	_FORCE_INLINE_ void remove_constraint(OrblitConstraint2D *in_constraint) { constraints.erase(in_constraint); }
	_FORCE_INLINE_ const HashSet<OrblitConstraint2D *> &get_constraints() const { return constraints; }
	_FORCE_INLINE_ void clear_constraints() { constraints.clear(); }

	void set_monitorable(bool in_monitorable);
	_FORCE_INLINE_ bool is_monitorable() const { return monitorable; }

	void set_transform(const Transform2D &in_transform);

	void set_space(OrblitSpace2D *in_space) override;

	void call_queries();

	void compute_gravity(const Vector2 &in_position, Vector2 &out_gravity) const;

	OrblitArea2D();
	~OrblitArea2D();
};

void OrblitArea2D::add_body_to_query(OrblitBody2D *in_body, uint32_t in_body_shape, uint32_t in_area_shape) {
	BodyKey bk(in_body, in_body_shape, in_area_shape);
	monitored_bodies[bk].inc();
	if (!monitor_query_list.in_list()) {
		_queue_monitor_update();
	}
}

void OrblitArea2D::remove_body_from_query(OrblitBody2D *in_body, uint32_t in_body_shape, uint32_t in_area_shape) {
	BodyKey bk(in_body, in_body_shape, in_area_shape);
	monitored_bodies[bk].dec();
	if (get_space() && !monitor_query_list.in_list()) {
		_queue_monitor_update();
	}
}

void OrblitArea2D::add_area_to_query(OrblitArea2D *in_area, uint32_t in_area_shape, uint32_t in_self_shape) {
	BodyKey bk(in_area, in_area_shape, in_self_shape);
	monitored_areas[bk].inc();
	if (!monitor_query_list.in_list()) {
		_queue_monitor_update();
	}
}

void OrblitArea2D::remove_area_from_query(OrblitArea2D *in_area, uint32_t in_area_shape, uint32_t in_self_shape) {
	BodyKey bk(in_area, in_area_shape, in_self_shape);
	monitored_areas[bk].dec();
	if (get_space() && !monitor_query_list.in_list()) {
		_queue_monitor_update();
	}
}
