/**************************************************************************/
/*  jolt_area_spatial.cpp                                                      */

#include "jolt_area_spatial.h"

#include "../misc/jolt_math_funcs.h"
#include "../misc/jolt_type_conversions.h"
#include "../shapes/jolt_shape_spatial.h"
#include "../spaces/jolt_broad_phase_layer.h"
#include "../spaces/jolt_space_spatial.h"
#include "jolt_body_spatial.h"
#include "jolt_group_filter.h"
#include "jolt_soft_body_spatial.h"

JPH::BroadPhaseLayer JoltArea3D::_get_broad_phase_layer() const {
	return monitorable ? JoltBroadPhaseLayer::AREA_DETECTABLE : JoltBroadPhaseLayer::AREA_UNDETECTABLE;
}

JPH::ObjectLayer JoltArea3D::_get_object_layer() const {
	RETURN_VALUE_IF_NULL(space, 0);

	if (jolt_shape == nullptr || jolt_shape->GetType() == JPH::EShapeType::Empty) {
		// No point doing collision checks against a shapeless object.
		return space->map_to_object_layer(_get_broad_phase_layer(), 0, 0);
	}

	return space->map_to_object_layer(_get_broad_phase_layer(), collision_layer, collision_mask);
}

void JoltArea3D::_add_to_space() {
	jolt_shape = build_shapes(true);

	JPH::CollisionGroup::GroupID group_id = 0;
	JPH::CollisionGroup::SubGroupID sub_group_id = 0;
	JoltGroupFilter::encode_object(this, group_id, sub_group_id);

	jolt_settings->mUserData = reinterpret_cast<JPH::uint64>(this);
	jolt_settings->mObjectLayer = _get_object_layer();
	jolt_settings->mCollisionGroup = JPH::CollisionGroup(nullptr, group_id, sub_group_id);
	jolt_settings->mMotionType = _get_motion_type();
	jolt_settings->mIsSensor = true;
	jolt_settings->mCollideKinematicVsNonDynamic = true;
	jolt_settings->mUseManifoldReduction = false;
	jolt_settings->mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
	jolt_settings->mMassPropertiesOverride.mMass = 1.0f;
	jolt_settings->mMassPropertiesOverride.mInertia = JPH::Mat44::sIdentity();

	jolt_settings->SetShape(jolt_shape);

	JPH::Body *new_jolt_body = space->add_object(*this, *jolt_settings, _should_sleep());
	if (new_jolt_body == nullptr) {
		return;
	}

	jolt_body = new_jolt_body;

	delete jolt_settings;
	jolt_settings = nullptr;
}

void JoltArea3D::_enqueue_call_queries() {
	if (space != nullptr) {
		space->enqueue_call_queries(&call_queries_element);
	}
}

void JoltArea3D::_dequeue_call_queries() {
	if (space != nullptr) {
		space->dequeue_call_queries(&call_queries_element);
	}
}

void JoltArea3D::_add_shape_pair(Overlap &in_overlap, const JPH::BodyID &in_body_id, const JPH::SubShapeID &in_other_shape_id, const JPH::SubShapeID &in_self_shape_id) {
	const JoltObject3D *other_object = space->try_get_object(in_body_id);
	RETURN_IF_NULL(other_object);

	in_overlap.rid = other_object->get_rid();
	in_overlap.instance_id = other_object->get_instance_id();

	HashMap<ShapeIDPair, ShapeIndexPair, ShapeIDPair>::Iterator shape_pair = in_overlap.shape_pairs.find(ShapeIDPair(in_other_shape_id, in_self_shape_id));
	if (shape_pair == in_overlap.shape_pairs.end()) {
		int other_shape_index = 0;
		int self_shape_index = find_shape_index(in_self_shape_id);
		if (const JoltShapedObject3D *other_shaped = other_object->as_shaped()) {
			other_shape_index = other_shaped->find_shape_index(in_other_shape_id);
		}

		shape_pair = in_overlap.shape_pairs.insert(ShapeIDPair(in_other_shape_id, in_self_shape_id), ShapeIndexPair(other_shape_index, self_shape_index));
	}

	in_overlap.pending_added.push_back(shape_pair->value);

	_events_changed();
}

bool JoltArea3D::_remove_shape_pair(Overlap &in_overlap, const JPH::SubShapeID &in_other_shape_id, const JPH::SubShapeID &in_self_shape_id) {
	HashMap<ShapeIDPair, ShapeIndexPair, ShapeIDPair>::Iterator shape_pair = in_overlap.shape_pairs.find(ShapeIDPair(in_other_shape_id, in_self_shape_id));
	if (shape_pair == in_overlap.shape_pairs.end()) {
		return false;
	}

	in_overlap.pending_removed.push_back(shape_pair->value);
	in_overlap.shape_pairs.remove(shape_pair);

	_events_changed();

	return true;
}

void JoltArea3D::_flush_events(OverlapsById &in_objects, Callable &in_callback) {
	for (OverlapsById::Iterator E = in_objects.begin(); E;) {
		Overlap &overlap = E->value;

		if (!in_callback.is_null()) {
			for (const ShapeIndexPair &shape_indices : overlap.pending_added) {
				int &ref_count = overlap.ref_counts[shape_indices];
				if (ref_count++ == 0) {
					_report_event(in_callback, PS3DE::AREA_BODY_ADDED, overlap.rid, overlap.instance_id, shape_indices.other, shape_indices.self);
				}
			}

			for (const ShapeIndexPair &shape_indices : overlap.pending_removed) {
				int &ref_count = overlap.ref_counts[shape_indices];
				CONTINUE_IF(ref_count <= 0);
				if (--ref_count == 0) {
					_report_event(in_callback, PS3DE::AREA_BODY_REMOVED, overlap.rid, overlap.instance_id, shape_indices.other, shape_indices.self);
					overlap.ref_counts.erase(shape_indices);
				}
			}
		}

		overlap.pending_removed.clear();
		overlap.pending_added.clear();

		OverlapsById::Iterator next = E;
		++next;

		if (overlap.shape_pairs.is_empty()) {
			in_objects.remove(E);
		}

		E = next;
	}
}

void JoltArea3D::_report_event(Callable &in_callback, PS3DE::AreaBodyStatus in_status, const RID &in_other_rid, ObjectID in_other_instance_id, int in_other_shape_index, int in_self_shape_index) {
	if (unlikely(in_callback.is_null())) {
		return;
	}

	const Variant arg1 = in_status;
	const Variant arg2 = in_other_rid;
	const Variant arg3 = in_other_instance_id;
	const Variant arg4 = in_other_shape_index;
	const Variant arg5 = in_self_shape_index;
	const Variant *args[5] = { &arg1, &arg2, &arg3, &arg4, &arg5 };

	Callable::CallError ce;
	Variant ret;
	in_callback.callp(args, 5, ret, ce);

	if (unlikely(ce.error != Callable::CallError::CALL_OK)) {
		if (ce.error == Callable::CallError::CALL_ERROR_INSTANCE_IS_NULL) {
			// Orblit Physics effectively silences this error by virtue of doing a `Callable::is_valid` check before the call, so we silently ignore this for compatibility.
			// There's no point in trying to call this callback again though, so we clear it.
			in_callback = Callable();
		} else {
			PRINT_ERROR_ONCE(vformat("Failed to call area monitor callback for '%s'. It returned the following error: '%s'.", to_string(), Variant::get_callable_error_text(in_callback, args, 5, ce)));
		}
	}
}

void JoltArea3D::_notify_body_entered(const JPH::BodyID &in_body_id) {
	if (JoltBody3D *body = space->try_get_body(in_body_id)) {
		body->add_area(this);
	} else if (JoltSoftBody3D *soft_body = space->try_get_soft_body(in_body_id)) {
		soft_body->add_area(this);
	}
}

void JoltArea3D::_notify_body_exited(const JPH::BodyID &in_body_id) {
	if (JoltBody3D *body = space->try_get_body(in_body_id)) {
		body->remove_area(this);
	} else if (JoltSoftBody3D *soft_body = space->try_get_soft_body(in_body_id)) {
		soft_body->remove_area(this);
	}
}

void JoltArea3D::_notify_bodies_updated(bool in_priority_changed) {
	if (unlikely(!in_space())) {
		return;
	}

	if (space->get_default_area() == this) {
		space->increment_default_area_changed_count();
	} else {
		for (KeyValue<JPH::BodyID, Overlap> &E : bodies_by_id) {
			if (JoltBody3D *body = space->try_get_body(E.key)) {
				body->update_area(this, in_priority_changed);
			}
		}
	}
}

void JoltArea3D::_remove_all_overlaps() {
	for (KeyValue<JPH::BodyID, Overlap> &E : bodies_by_id) {
		_notify_body_exited(E.key);
	}

	bodies_by_id.clear();
	areas_by_id.clear();
}

void JoltArea3D::_update_sleeping() {
	if (!in_space()) {
		return;
	}

	space->set_is_object_sleeping(jolt_body->GetID(), _should_sleep());
}

void JoltArea3D::_update_group_filter() {
	if (!in_space()) {
		return;
	}

	jolt_body->GetCollisionGroup().SetGroupFilter(JoltGroupFilter::instance);
}

void JoltArea3D::_space_changing() {
	JoltShapedObject3D::_space_changing();

	_remove_all_overlaps();
	_dequeue_call_queries();
}

void JoltArea3D::_space_changed() {
	JoltShapedObject3D::_space_changed();

	_update_group_filter();
}

void JoltArea3D::_events_changed() {
	_enqueue_call_queries();
}

void JoltArea3D::_body_monitoring_changed() {
	_update_sleeping();
}

void JoltArea3D::_area_monitoring_changed() {
	_update_sleeping();
}

void JoltArea3D::_monitorable_changed() {
	_update_object_layer();
}

JoltArea3D::JoltArea3D() :
		JoltShapedObject3D(OBJECT_TYPE_AREA),
		call_queries_element(this) {
}

void JoltArea3D::set_transform(Transform3D in_transform) {
	JOLT_ENSURE_SCALE_NOT_ZERO(in_transform, vformat("An invalid transform was passed to area '%s'.", to_string()));

	Vector3 new_scale;
	JoltMath::decompose(in_transform, new_scale);

	// Ideally we would do an exact comparison here, but due to floating-point precision this would be invalidated very often.
	if (!scale.is_equal_approx(new_scale)) {
		scale = new_scale;
		_shapes_changed();
	}

	if (!in_space()) {
		jolt_settings->mPosition = to_jolt_r(in_transform.origin);
		jolt_settings->mRotation = to_jolt(in_transform.basis);
	} else {
		space->get_body_iface().SetPositionAndRotation(jolt_body->GetID(), to_jolt_r(in_transform.origin), to_jolt(in_transform.basis), JPH::EActivation::DontActivate);
	}
}

Variant JoltArea3D::get_param(PS3DE::AreaParameter in_param) const {
	switch (in_param) {
		case PS3DE::AREA_PARAM_GRAVITY_OVERRIDE_MODE: {
			return get_gravity_mode();
		}
		case PS3DE::AREA_PARAM_GRAVITY: {
			return get_gravity();
		}
		case PS3DE::AREA_PARAM_GRAVITY_VECTOR: {
			return get_gravity_vector();
		}
		case PS3DE::AREA_PARAM_GRAVITY_IS_POINT: {
			return is_point_gravity();
		}
		case PS3DE::AREA_PARAM_GRAVITY_POINT_UNIT_DISTANCE: {
			return get_point_gravity_distance();
		}
		case PS3DE::AREA_PARAM_LINEAR_DAMP_OVERRIDE_MODE: {
			return get_linear_damp_mode();
		}
		case PS3DE::AREA_PARAM_LINEAR_DAMP: {
			return get_linear_damp();
		}
		case PS3DE::AREA_PARAM_ANGULAR_DAMP_OVERRIDE_MODE: {
			return get_angular_damp_mode();
		}
		case PS3DE::AREA_PARAM_ANGULAR_DAMP: {
			return get_angular_damp();
		}
		case PS3DE::AREA_PARAM_PRIORITY: {
			return get_priority();
		}
		case PS3DE::AREA_PARAM_WIND_FORCE_MAGNITUDE: {
			// This parameter is named incorrectly. It's actually a pressure.
			return get_wind_pressure();
		}
		case PS3DE::AREA_PARAM_WIND_SOURCE: {
			return get_wind_source();
		}
		case PS3DE::AREA_PARAM_WIND_DIRECTION: {
			return get_wind_direction();
		}
		case PS3DE::AREA_PARAM_WIND_ATTENUATION_FACTOR: {
			return get_wind_attenuation_factor();
		}
		default: {
			RETURN_VALUE_AFTER_ERROR_MSG(Variant(), vformat("Unhandled area parameter: '%d'. This should not happen. Please report this.", in_param));
		}
	}
}

void JoltArea3D::set_param(PS3DE::AreaParameter in_param, const Variant &in_value) {
	switch (in_param) {
		case PS3DE::AREA_PARAM_GRAVITY_OVERRIDE_MODE: {
			set_gravity_mode((OverrideMode)(int)in_value);
		} break;
		case PS3DE::AREA_PARAM_GRAVITY: {
			set_gravity(in_value);
		} break;
		case PS3DE::AREA_PARAM_GRAVITY_VECTOR: {
			set_gravity_vector(in_value);
		} break;
		case PS3DE::AREA_PARAM_GRAVITY_IS_POINT: {
			set_point_gravity(in_value);
		} break;
		case PS3DE::AREA_PARAM_GRAVITY_POINT_UNIT_DISTANCE: {
			set_point_gravity_distance(in_value);
		} break;
		case PS3DE::AREA_PARAM_LINEAR_DAMP_OVERRIDE_MODE: {
			set_linear_damp_mode((OverrideMode)(int)in_value);
		} break;
		case PS3DE::AREA_PARAM_LINEAR_DAMP: {
			set_linear_damp(in_value);
		} break;
		case PS3DE::AREA_PARAM_ANGULAR_DAMP_OVERRIDE_MODE: {
			set_angular_damp_mode((OverrideMode)(int)in_value);
		} break;
		case PS3DE::AREA_PARAM_ANGULAR_DAMP: {
			set_angular_damp(in_value);
		} break;
		case PS3DE::AREA_PARAM_PRIORITY: {
			set_priority(in_value);
		} break;
		case PS3DE::AREA_PARAM_WIND_FORCE_MAGNITUDE: {
			// This parameter is named incorrectly. It's actually a pressure.
			set_wind_pressure(in_value);
		} break;
		case PS3DE::AREA_PARAM_WIND_SOURCE: {
			set_wind_source(in_value);
		} break;
		case PS3DE::AREA_PARAM_WIND_DIRECTION: {
			set_wind_direction(in_value);
		} break;
		case PS3DE::AREA_PARAM_WIND_ATTENUATION_FACTOR: {
			set_wind_attenuation_factor(in_value);
		} break;
		default: {
			RETURN_AFTER_ERROR_MSG(vformat("Unhandled area parameter: '%d'. This should not happen. Please report this.", in_param));
		} break;
	}
}

void JoltArea3D::set_body_monitor_callback(const Callable &in_callback) {
	if (in_callback == body_monitor_callback) {
		return;
	}

	body_monitor_callback = in_callback;

	_body_monitoring_changed();
}

void JoltArea3D::set_area_monitor_callback(const Callable &in_callback) {
	if (in_callback == area_monitor_callback) {
		return;
	}

	area_monitor_callback = in_callback;

	_area_monitoring_changed();
}

void JoltArea3D::set_monitorable(bool in_monitorable) {
	if (in_monitorable == monitorable) {
		return;
	}

	monitorable = in_monitorable;

	_monitorable_changed();
}

bool JoltArea3D::can_monitor(const JoltBody3D &in_other) const {
	return is_monitoring_bodies() && (collision_mask & in_other.get_collision_layer()) != 0;
}

bool JoltArea3D::can_monitor(const JoltSoftBody3D &in_other) const {
	return is_monitoring_bodies() && (collision_mask & in_other.get_collision_layer()) != 0;
}

bool JoltArea3D::can_monitor(const JoltArea3D &in_other) const {
	return is_monitoring_areas() && in_other.is_monitorable() && (collision_mask & in_other.get_collision_layer()) != 0;
}

bool JoltArea3D::can_interact_with(const JoltBody3D &in_other) const {
	return can_monitor(in_other);
}

bool JoltArea3D::can_interact_with(const JoltSoftBody3D &in_other) const {
	return can_monitor(in_other);
}

bool JoltArea3D::can_interact_with(const JoltArea3D &in_other) const {
	return can_monitor(in_other) || in_other.can_monitor(*this);
}

void JoltArea3D::set_priority(float in_priority) {
	if (in_priority == priority) {
		return;
	}

	priority = in_priority;

	_notify_bodies_updated(true);
}

void JoltArea3D::set_gravity(float in_gravity) {
	if (in_gravity == gravity) {
		return;
	}

	gravity = in_gravity;

	_notify_bodies_updated();
}

void JoltArea3D::set_point_gravity(bool in_enabled) {
	if (in_enabled == point_gravity) {
		return;
	}

	point_gravity = in_enabled;

	_notify_bodies_updated();
}

void JoltArea3D::set_point_gravity_distance(float in_distance) {
	if (in_distance == point_gravity_distance) {
		return;
	}

	point_gravity_distance = in_distance;

	_notify_bodies_updated();
}

void JoltArea3D::set_linear_damp(float in_damp) {
	if (in_damp == linear_damp) {
		return;
	}

	linear_damp = in_damp;

	_notify_bodies_updated();
}

void JoltArea3D::set_angular_damp(float in_damp) {
	if (in_damp == angular_damp) {
		return;
	}

	angular_damp = in_damp;

	_notify_bodies_updated();
}

void JoltArea3D::set_gravity_mode(OverrideMode in_mode) {
	if (in_mode == gravity_mode) {
		return;
	}

	gravity_mode = in_mode;

	_notify_bodies_updated();
}

void JoltArea3D::set_linear_damp_mode(OverrideMode in_mode) {
	if (in_mode == linear_damp_mode) {
		return;
	}

	linear_damp_mode = in_mode;

	_notify_bodies_updated();
}

void JoltArea3D::set_angular_damp_mode(OverrideMode in_mode) {
	if (in_mode == angular_damp_mode) {
		return;
	}

	angular_damp_mode = in_mode;

	_notify_bodies_updated();
}

void JoltArea3D::set_gravity_vector(const Vector3 &in_vector) {
	if (in_vector == gravity_vector) {
		return;
	}

	gravity_vector = in_vector;

	_notify_bodies_updated();
}

Vector3 JoltArea3D::compute_gravity(const Vector3 &in_position) const {
	if (!point_gravity) {
		return gravity_vector * gravity;
	}

	const Vector3 point = get_transform_scaled().xform(gravity_vector);
	const Vector3 to_point = point - in_position;
	const real_t to_point_dist_sq = MAX(to_point.length_squared(), (real_t)CMP_EPSILON);
	const Vector3 to_point_dir = to_point / Math::sqrt(to_point_dist_sq);

	if (point_gravity_distance == 0.0f) {
		return to_point_dir * gravity;
	}

	const float gravity_dist_sq = point_gravity_distance * point_gravity_distance;

	return to_point_dir * (gravity * gravity_dist_sq / to_point_dist_sq);
}

void JoltArea3D::body_shape_entered(const JPH::BodyID &in_body_id, const JPH::SubShapeID &in_other_shape_id, const JPH::SubShapeID &in_self_shape_id) {
	Overlap &overlap = bodies_by_id[in_body_id];

	if (overlap.shape_pairs.is_empty()) {
		_notify_body_entered(in_body_id);
	}

	_add_shape_pair(overlap, in_body_id, in_other_shape_id, in_self_shape_id);
}

bool JoltArea3D::body_shape_exited(const JPH::BodyID &in_body_id, const JPH::SubShapeID &in_other_shape_id, const JPH::SubShapeID &in_self_shape_id) {
	Overlap *overlap = bodies_by_id.getptr(in_body_id);
	if (overlap == nullptr) {
		return false;
	}

	if (!_remove_shape_pair(*overlap, in_other_shape_id, in_self_shape_id)) {
		return false;
	}

	if (overlap->shape_pairs.is_empty()) {
		_notify_body_exited(in_body_id);
	}

	return true;
}

void JoltArea3D::area_shape_entered(const JPH::BodyID &in_body_id, const JPH::SubShapeID &in_other_shape_id, const JPH::SubShapeID &in_self_shape_id) {
	_add_shape_pair(areas_by_id[in_body_id], in_body_id, in_other_shape_id, in_self_shape_id);
}

bool JoltArea3D::area_shape_exited(const JPH::BodyID &in_body_id, const JPH::SubShapeID &in_other_shape_id, const JPH::SubShapeID &in_self_shape_id) {
	Overlap *overlap = areas_by_id.getptr(in_body_id);
	if (overlap == nullptr) {
		return false;
	}

	return _remove_shape_pair(*overlap, in_other_shape_id, in_self_shape_id);
}

bool JoltArea3D::shape_exited(const JPH::BodyID &in_body_id, const JPH::SubShapeID &in_other_shape_id, const JPH::SubShapeID &in_self_shape_id) {
	return body_shape_exited(in_body_id, in_other_shape_id, in_self_shape_id) || area_shape_exited(in_body_id, in_other_shape_id, in_self_shape_id);
}

void JoltArea3D::call_queries() {
	_flush_events(bodies_by_id, body_monitor_callback);
	_flush_events(areas_by_id, area_monitor_callback);
}
