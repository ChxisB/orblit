/**************************************************************************/
/*  jolt_contact_listener_spatial.cpp                                          */

#include "jolt_contact_listener_spatial.h"

#include "../jolt_project_settings.h"
#include "../misc/jolt_type_conversions.h"
#include "../objects/jolt_area_spatial.h"
#include "../objects/jolt_body_spatial.h"
#include "../objects/jolt_soft_body_spatial.h"
#include "jolt_space_spatial.h"

#include "core/containers/a_hash_map.h"

#include <Jolt/Physics/Collision/EstimateCollisionResponse.h>
#include <Jolt/Physics/SoftBody/SoftBodyManifold.h>

void JoltContactListener3D::OnContactAdded(const JPH::Body &in_body1, const JPH::Body &in_body2, const JPH::ContactManifold &in_manifold, JPH::ContactSettings &in_settings) {
	_try_override_collision_response(in_body1, in_body2, in_settings);
	_try_apply_surface_velocities(in_body1, in_body2, in_settings);
	_try_add_contacts(in_body1, in_body2, in_manifold, in_settings);
	_try_evaluate_area_overlap(in_body1, in_body2, in_manifold.mSubShapeID1, in_manifold.mSubShapeID2);

#ifdef DEBUG_ENABLED
	_try_add_debug_contacts(in_body1, in_body2, in_manifold);
#endif
}

void JoltContactListener3D::OnContactPersisted(const JPH::Body &in_body1, const JPH::Body &in_body2, const JPH::ContactManifold &in_manifold, JPH::ContactSettings &in_settings) {
	_try_override_collision_response(in_body1, in_body2, in_settings);
	_try_apply_surface_velocities(in_body1, in_body2, in_settings);
	_try_add_contacts(in_body1, in_body2, in_manifold, in_settings);
	_try_evaluate_area_overlap(in_body1, in_body2, in_manifold.mSubShapeID1, in_manifold.mSubShapeID2);

#ifdef DEBUG_ENABLED
	_try_add_debug_contacts(in_body1, in_body2, in_manifold);
#endif
}

void JoltContactListener3D::OnContactRemoved(const JPH::SubShapeIDPair &in_shape_pair) {
	_try_remove_area_overlap(in_shape_pair);
}

JPH::SoftBodyValidateResult JoltContactListener3D::OnSoftBodyContactValidate(const JPH::Body &in_soft_body, const JPH::Body &in_other_body, JPH::SoftBodyContactSettings &in_settings) {
	_try_override_collision_response(in_soft_body, in_other_body, in_settings);
	return JPH::SoftBodyValidateResult::AcceptContact;
}

void JoltContactListener3D::OnSoftBodyContactAdded(const JPH::Body &in_soft_body, const JPH::SoftBodyManifold &in_manifold) {
	for (JPH::uint i = 0; i < in_manifold.GetNumSensorContacts(); i++) {
		if (JPH::Body *other_jolt_body = space->try_get_jolt_body(in_manifold.GetSensorContactBodyID(i))) {
			_try_evaluate_area_overlap(in_soft_body, *other_jolt_body, JPH::SubShapeID(), JPH::SubShapeID());
		}
	}

#ifdef DEBUG_ENABLED
	_try_add_debug_contacts(in_soft_body, in_manifold);
#endif
}

bool JoltContactListener3D::_try_override_collision_response(const JPH::Body &in_jolt_body1, const JPH::Body &in_jolt_body2, JPH::ContactSettings &in_settings) {
	if (in_jolt_body1.IsSensor() || in_jolt_body2.IsSensor()) {
		return false;
	}

	if (!in_jolt_body1.IsDynamic() && !in_jolt_body2.IsDynamic()) {
		return false;
	}

	const JoltBody3D *body1 = reinterpret_cast<JoltBody3D *>(in_jolt_body1.GetUserData());
	const JoltBody3D *body2 = reinterpret_cast<JoltBody3D *>(in_jolt_body2.GetUserData());

	const bool can_collide1 = body1->can_collide_with(*body2);
	const bool can_collide2 = body2->can_collide_with(*body1);

	if (can_collide1 && !can_collide2) {
		in_settings.mInvMassScale2 = 0.0f;
		in_settings.mInvInertiaScale2 = 0.0f;
	} else if (can_collide2 && !can_collide1) {
		in_settings.mInvMassScale1 = 0.0f;
		in_settings.mInvInertiaScale1 = 0.0f;
	}

	return true;
}

bool JoltContactListener3D::_try_override_collision_response(const JPH::Body &in_jolt_soft_body, const JPH::Body &in_jolt_other_body, JPH::SoftBodyContactSettings &in_settings) {
	if (in_jolt_other_body.IsSensor()) {
		return false;
	}

	const JoltSoftBody3D *soft_body = reinterpret_cast<JoltSoftBody3D *>(in_jolt_soft_body.GetUserData());
	const JoltBody3D *other_body = reinterpret_cast<JoltBody3D *>(in_jolt_other_body.GetUserData());

	const bool can_collide1 = soft_body->can_collide_with(*other_body);
	const bool can_collide2 = other_body->can_collide_with(*soft_body);

	if (can_collide1 && !can_collide2) {
		in_settings.mInvMassScale2 = 0.0f;
		in_settings.mInvInertiaScale2 = 0.0f;
	} else if (can_collide2 && !can_collide1) {
		in_settings.mInvMassScale1 = 0.0f;
	}

	return true;
}

bool JoltContactListener3D::_try_apply_surface_velocities(const JPH::Body &in_jolt_body1, const JPH::Body &in_jolt_body2, JPH::ContactSettings &in_settings) {
	if (in_jolt_body1.IsSensor() || in_jolt_body2.IsSensor()) {
		return false;
	}

	const bool supports_surface_velocity1 = !in_jolt_body1.IsDynamic();
	const bool supports_surface_velocity2 = !in_jolt_body2.IsDynamic();

	if (supports_surface_velocity1 == supports_surface_velocity2) {
		return false;
	}

	const JoltBody3D *body1 = reinterpret_cast<JoltBody3D *>(in_jolt_body1.GetUserData());
	const JoltBody3D *body2 = reinterpret_cast<JoltBody3D *>(in_jolt_body2.GetUserData());

	const bool has_surface_velocity1 = supports_surface_velocity1 && (body1->get_linear_surface_velocity() != Vector3() || body1->get_angular_surface_velocity() != Vector3());
	const bool has_surface_velocity2 = supports_surface_velocity2 && (body2->get_linear_surface_velocity() != Vector3() || body2->get_angular_surface_velocity() != Vector3());

	if (has_surface_velocity1 == has_surface_velocity2) {
		return false;
	}

	const JPH::Vec3 linear_velocity1 = to_jolt(body1->get_linear_surface_velocity());
	const JPH::Vec3 angular_velocity1 = to_jolt(body1->get_angular_surface_velocity());

	const JPH::Vec3 linear_velocity2 = to_jolt(body2->get_linear_surface_velocity());
	const JPH::Vec3 angular_velocity2 = to_jolt(body2->get_angular_surface_velocity());

	const JPH::RVec3 com1 = in_jolt_body1.GetCenterOfMassPosition();
	const JPH::RVec3 com2 = in_jolt_body2.GetCenterOfMassPosition();
	const JPH::Vec3 rel_com2 = JPH::Vec3(com2 - com1);

	const JPH::Vec3 angular_linear_velocity2 = rel_com2.Cross(angular_velocity2);
	const JPH::Vec3 total_linear_velocity2 = linear_velocity2 + angular_linear_velocity2;

	in_settings.mRelativeLinearSurfaceVelocity = total_linear_velocity2 - linear_velocity1;
	in_settings.mRelativeAngularSurfaceVelocity = angular_velocity2 - angular_velocity1;

	return true;
}

bool JoltContactListener3D::_try_add_contacts(const JPH::Body &in_jolt_body1, const JPH::Body &in_jolt_body2, const JPH::ContactManifold &in_manifold, JPH::ContactSettings &in_settings) {
	if (in_jolt_body1.IsSensor() || in_jolt_body2.IsSensor()) {
		return false;
	}

	const JoltBody3D *body1 = reinterpret_cast<JoltBody3D *>(in_jolt_body1.GetUserData());
	const JoltBody3D *body2 = reinterpret_cast<JoltBody3D *>(in_jolt_body2.GetUserData());

	if (!body1->reports_contacts() && !body2->reports_contacts()) {
		return false;
	}

	LocalVector<Manifold> &manifolds = _get_thread_locals().manifolds;
	manifolds.resize(manifolds.size() + 1);
	Manifold &manifold = manifolds[manifolds.size() - 1];

	const JPH::uint contact_count = in_manifold.mRelativeContactPointsOn1.size();

	manifold.shape_pair = JPH::SubShapeIDPair(in_jolt_body1.GetID(), in_manifold.mSubShapeID1, in_jolt_body2.GetID(), in_manifold.mSubShapeID2);
	manifold.normal1 = to_orblit(-in_manifold.mWorldSpaceNormal);
	manifold.depth = in_manifold.mPenetrationDepth;

	JPH::CollisionEstimationResult collision;
	JPH::EstimateCollisionResponse(in_jolt_body1, in_jolt_body2, in_manifold, collision, in_settings.mCombinedFriction, in_settings.mCombinedRestitution, JoltProjectSettings::bounce_velocity_threshold, 5);

	const JPH::Vec3 friction_impulse1 = contact_count > 0 ? (collision.mTangent1 * collision.mFrictionImpulse1) / contact_count : JPH::Vec3::sZero();
	const JPH::Vec3 friction_impulse2 = contact_count > 0 ? (collision.mTangent2 * collision.mFrictionImpulse2) / contact_count : JPH::Vec3::sZero();

	manifold.contacts.resize(contact_count);

	for (JPH::uint i = 0; i < contact_count; ++i) {
		const JPH::RVec3 relative_point1 = JPH::RVec3(in_manifold.mRelativeContactPointsOn1[i]);
		const JPH::RVec3 relative_point2 = JPH::RVec3(in_manifold.mRelativeContactPointsOn2[i]);

		const JPH::RVec3 world_point1 = in_manifold.mBaseOffset + relative_point1;
		const JPH::RVec3 world_point2 = in_manifold.mBaseOffset + relative_point2;

		const JPH::Vec3 velocity1 = in_jolt_body1.GetPointVelocity(world_point1);
		const JPH::Vec3 velocity2 = in_jolt_body2.GetPointVelocity(world_point2);

		const JPH::Vec3 contact_impulse = in_manifold.mWorldSpaceNormal * collision.mContactImpulse[i];
		const JPH::Vec3 combined_impulse = contact_impulse + friction_impulse1 + friction_impulse2;

		Contact &contact = manifold.contacts[i];
		contact.point1 = to_orblit(world_point1);
		contact.point2 = to_orblit(world_point2);
		contact.velocity1 = to_orblit(velocity1);
		contact.velocity2 = to_orblit(velocity2);
		contact.impulse1 = to_orblit(-combined_impulse);
	}

	return true;
}

bool JoltContactListener3D::_try_evaluate_area_overlap(const JPH::Body &in_body1, const JPH::Body &in_body2, const JPH::SubShapeID &in_shape_id1, const JPH::SubShapeID &in_shape_id2) {
	if (!in_body1.IsSensor() && !in_body2.IsSensor()) {
		return false;
	}

	const JPH::SubShapeIDPair shape_pair1(in_body1.GetID(), in_shape_id1, in_body2.GetID(), in_shape_id2);
	const JPH::SubShapeIDPair shape_pair2(in_body2.GetID(), in_shape_id2, in_body1.GetID(), in_shape_id1);

	const JoltObject3D *object1 = reinterpret_cast<JoltObject3D *>(in_body1.GetUserData());
	const JoltObject3D *object2 = reinterpret_cast<JoltObject3D *>(in_body2.GetUserData());

	const JoltArea3D *area1 = object1->as_area();
	const JoltArea3D *area2 = object2->as_area();

	const JoltBody3D *body1 = object1->as_body();
	const JoltBody3D *body2 = object2->as_body();

	const JoltSoftBody3D *soft_body1 = object1->as_soft_body();
	const JoltSoftBody3D *soft_body2 = object2->as_soft_body();

	if (area1 != nullptr && area2 != nullptr) {
		_evaluate_area_overlap(*area1, *area2, shape_pair1);
		_evaluate_area_overlap(*area2, *area1, shape_pair2);
	} else if (area1 != nullptr && body2 != nullptr) {
		_evaluate_area_overlap(*area1, *body2, shape_pair1);
	} else if (area2 != nullptr && body1 != nullptr) {
		_evaluate_area_overlap(*area2, *body1, shape_pair2);
	} else if (area1 != nullptr && soft_body2 != nullptr) {
		_evaluate_area_overlap(*area1, *soft_body2, shape_pair1);
	} else if (area2 != nullptr && soft_body1 != nullptr) {
		_evaluate_area_overlap(*area2, *soft_body1, shape_pair2);
	}

	return true;
}

void JoltContactListener3D::_try_remove_area_overlap(const JPH::SubShapeIDPair &in_shape_pair) {
	const JPH::SubShapeIDPair swapped_shape_pair(in_shape_pair.GetBody2ID(), in_shape_pair.GetSubShapeID2(), in_shape_pair.GetBody1ID(), in_shape_pair.GetSubShapeID1());

	if (area_overlaps.has(in_shape_pair)) {
		_get_thread_locals().area_exits.push_back(in_shape_pair);
	}

	if (area_overlaps.has(swapped_shape_pair)) {
		_get_thread_locals().area_exits.push_back(swapped_shape_pair);
	}
}

#ifdef DEBUG_ENABLED

bool JoltContactListener3D::_try_add_debug_contacts(const JPH::Body &in_body1, const JPH::Body &in_body2, const JPH::ContactManifold &in_manifold) {
	if (in_body1.IsSensor() || in_body2.IsSensor()) {
		return false;
	}

	const int64_t max_count = debug_contacts.size();

	if (max_count == 0) {
		return false;
	}

	const int additional_pairs = (int)in_manifold.mRelativeContactPointsOn1.size();
	const int additional_contacts = additional_pairs * 2;

	int current_count = debug_contact_count.load(std::memory_order_relaxed);
	bool exchanged = false;

	do {
		const int new_count = current_count + additional_contacts;

		if (new_count > max_count) {
			return false;
		}

		exchanged = debug_contact_count.compare_exchange_weak(current_count, new_count, std::memory_order_release, std::memory_order_relaxed);
	} while (!exchanged);

	for (int i = 0; i < additional_pairs; ++i) {
		const int pair_index = current_count + i * 2;

		const JPH::RVec3 point_on_1 = in_manifold.GetWorldSpaceContactPointOn1((JPH::uint)i);
		const JPH::RVec3 point_on_2 = in_manifold.GetWorldSpaceContactPointOn2((JPH::uint)i);

		debug_contacts.write[pair_index + 0] = to_orblit(point_on_1);
		debug_contacts.write[pair_index + 1] = to_orblit(point_on_2);
	}

	return true;
}

bool JoltContactListener3D::_try_add_debug_contacts(const JPH::Body &in_soft_body, const JPH::SoftBodyManifold &in_manifold) {
	const int64_t max_count = debug_contacts.size();
	if (max_count == 0) {
		return false;
	}

	int additional_contacts = 0;

	for (const JPH::SoftBodyVertex &vertex : in_manifold.GetVertices()) {
		if (in_manifold.HasContact(vertex)) {
			additional_contacts += 1;
		}
	}

	int current_count = debug_contact_count.load(std::memory_order_relaxed);
	bool exchanged = false;

	do {
		const int new_count = current_count + additional_contacts;

		if (new_count > max_count) {
			return false;
		}

		exchanged = debug_contact_count.compare_exchange_weak(current_count, new_count, std::memory_order_release, std::memory_order_relaxed);
	} while (!exchanged);

	int contact_index = current_count;

	for (const JPH::SoftBodyVertex &vertex : in_manifold.GetVertices()) {
		if (!in_manifold.HasContact(vertex)) {
			continue;
		}

		const JPH::RMat44 body_com_transform = in_soft_body.GetCenterOfMassTransform();
		const JPH::Vec3 local_contact_point = in_manifold.GetLocalContactPoint(vertex);
		const JPH::RVec3 contact_point = body_com_transform * local_contact_point;

		debug_contacts.write[contact_index++] = to_orblit(contact_point);
	}

	return true;
}

#endif

bool JoltContactListener3D::_has_shape_shifted(const JoltShapedObject3D &in_object, const JPH::SubShapeID &in_sub_shape_id) {
	return in_object.get_previous_jolt_shape() != nullptr && in_object.get_jolt_shape()->GetSubShapeUserData(in_sub_shape_id) != in_object.get_previous_jolt_shape()->GetSubShapeUserData(in_sub_shape_id);
}

void JoltContactListener3D::_evaluate_area_overlap(const JoltArea3D &in_area, const JoltArea3D &in_other_area, const JPH::SubShapeIDPair &in_shape_pair) {
	if (in_area.can_monitor(in_other_area)) {
		if (!area_overlaps.has(in_shape_pair)) {
			_get_thread_locals().area_enters.push_back(in_shape_pair);
		} else if (_has_shape_shifted(in_area, in_shape_pair.GetSubShapeID1()) || _has_shape_shifted(in_other_area, in_shape_pair.GetSubShapeID2())) {
			// A shape has taken on the `JPH::SubShapeID` value of another shape, likely because of the other shape having been replaced or moved
			// in some way, so we force the area to refresh its internal mappings by exiting and entering this shape pair.
			ThreadLocals &tl = _get_thread_locals();
			tl.area_exits.push_back(in_shape_pair);
			tl.area_enters.push_back(in_shape_pair);
		}
	} else {
		if (area_overlaps.has(in_shape_pair)) {
			_get_thread_locals().area_exits.push_back(in_shape_pair);
		}
	}
}

void JoltContactListener3D::_evaluate_area_overlap(const JoltArea3D &in_area, const JoltBody3D &in_body, const JPH::SubShapeIDPair &in_shape_pair) {
	if (in_area.can_monitor(in_body)) {
		if (!area_overlaps.has(in_shape_pair)) {
			_get_thread_locals().area_enters.push_back(in_shape_pair);
		} else if (_has_shape_shifted(in_area, in_shape_pair.GetSubShapeID1()) || _has_shape_shifted(in_body, in_shape_pair.GetSubShapeID2())) {
			// A shape has taken on the `JPH::SubShapeID` value of another shape, likely because of the other shape having been replaced or moved
			// in some way, so we force the area to refresh its internal mappings by exiting and entering this shape pair.
			ThreadLocals &tl = _get_thread_locals();
			tl.area_exits.push_back(in_shape_pair);
			tl.area_enters.push_back(in_shape_pair);
		}
	} else {
		if (area_overlaps.has(in_shape_pair)) {
			_get_thread_locals().area_exits.push_back(in_shape_pair);
		}
	}
}

void JoltContactListener3D::_evaluate_area_overlap(const JoltArea3D &in_area, const JoltSoftBody3D &in_body, const JPH::SubShapeIDPair &in_shape_pair) {
	if (in_area.can_monitor(in_body)) {
		_get_thread_locals().area_soft_body_overlaps.push_back(in_shape_pair);
	}
}

void JoltContactListener3D::_flush_contacts() {
	thread_local AHashMap<JPH::SubShapeIDPair, Manifold *, ShapePairHasher> deepest_manifolds;

	for (ThreadLocals &tl : ThreadLocals::instances) {
		for (Manifold &manifold : tl.manifolds) {
			Manifold *&deepest_manifold = deepest_manifolds[manifold.shape_pair];
			if (deepest_manifold == nullptr || manifold.depth > deepest_manifold->depth) {
				deepest_manifold = &manifold;
			}
		}
	}

	for (const KeyValue<JPH::SubShapeIDPair, Manifold *> &E : deepest_manifolds) {
		const JPH::SubShapeIDPair &shape_pair = E.key;
		const Manifold &manifold = *E.value;

		JoltBody3D *body1 = space->try_get_body(shape_pair.GetBody1ID());
		CONTINUE_IF(body1 == nullptr);

		JoltBody3D *body2 = space->try_get_body(shape_pair.GetBody2ID());
		CONTINUE_IF(body2 == nullptr);

		const int shape_index1 = body1->find_shape_index(shape_pair.GetSubShapeID1());
		const int shape_index2 = body2->find_shape_index(shape_pair.GetSubShapeID2());

		for (const Contact &contact : manifold.contacts) {
			body1->add_contact(body2, manifold.depth, shape_index1, shape_index2, manifold.normal1, contact.point1, contact.point2, contact.velocity1, contact.velocity2, contact.impulse1);
			body2->add_contact(body1, manifold.depth, shape_index2, shape_index1, -manifold.normal1, contact.point2, contact.point1, contact.velocity2, contact.velocity1, -contact.impulse1);
		}
	}

	deepest_manifolds.clear();

	for (ThreadLocals &tl : ThreadLocals::instances) {
		tl.manifolds.clear();
	}
}

void JoltContactListener3D::_flush_area_body_events() {
	uint32_t new_overlap_count = area_overlaps.size();
	for (const ThreadLocals &tl : ThreadLocals::instances) {
		new_overlap_count -= tl.area_exits.size();
		new_overlap_count += tl.area_enters.size();
	}

	// Exits must be dispatched before enters, as shape-shifting relies on it.

	for (ThreadLocals &tl : ThreadLocals::instances) {
		for (const JPH::SubShapeIDPair &shape_pair : tl.area_exits) {
			area_overlaps.erase(shape_pair);
			_dispatch_area_exit(shape_pair);
		}

		tl.area_exits.clear();
	}

	area_overlaps.reserve(new_overlap_count);

	for (ThreadLocals &tl : ThreadLocals::instances) {
		for (const JPH::SubShapeIDPair &shape_pair : tl.area_enters) {
			area_overlaps.insert(shape_pair);
			_dispatch_area_enter(shape_pair);
		}

		tl.area_enters.clear();
	}
}

void JoltContactListener3D::_flush_area_soft_body_events() {
	int current_count = area_soft_body_overlaps.size();
	int persisting_count = 0;
	int entered_count = 0;
	for (const ThreadLocals &tl : ThreadLocals::instances) {
		for (const JPH::SubShapeIDPair &shape_pair : tl.area_soft_body_overlaps) {
			if (area_soft_body_overlaps.has(shape_pair)) {
				persisting_count += 1;
			} else {
				area_soft_body_overlaps.insert(shape_pair);
				_dispatch_area_enter(shape_pair);
				entered_count += 1;
			}
		}
	}

	int exited_count = current_count - persisting_count;
	if (exited_count > 0) {
		HashSet<JPH::SubShapeIDPair, ShapePairHasher> new_overlaps;
		new_overlaps.reserve(persisting_count + entered_count);

		for (const ThreadLocals &tl : ThreadLocals::instances) {
			for (const JPH::SubShapeIDPair &shape_pair : tl.area_soft_body_overlaps) {
				new_overlaps.insert(shape_pair);
			}
		}

		for (const JPH::SubShapeIDPair &shape_pair : area_soft_body_overlaps) {
			if (!new_overlaps.has(shape_pair)) {
				_dispatch_area_exit(shape_pair);
			}
		}

		area_soft_body_overlaps = std::move(new_overlaps);
	} else if (unlikely(exited_count < 0)) {
		PRINT_ERROR_ONCE("Duplicate area soft body overlaps found. This should not happen. Please report this.");
	}

	for (ThreadLocals &tl : ThreadLocals::instances) {
		tl.area_soft_body_overlaps.clear();
	}
}

void JoltContactListener3D::_dispatch_area_enter(const JPH::SubShapeIDPair &in_shape_pair) {
	const JPH::BodyID &body_id1 = in_shape_pair.GetBody1ID();
	const JPH::BodyID &body_id2 = in_shape_pair.GetBody2ID();

	JoltObject3D *object1 = space->try_get_object(body_id1);
	JoltObject3D *object2 = space->try_get_object(body_id2);

	if (object1 == nullptr || object2 == nullptr) {
		return;
	}

	JoltArea3D *area1 = object1->as_area();
	JoltArea3D *area2 = object2->as_area();

	const JPH::SubShapeID &sub_shape_id1 = in_shape_pair.GetSubShapeID1();
	const JPH::SubShapeID &sub_shape_id2 = in_shape_pair.GetSubShapeID2();

	if (area1 != nullptr && area2 != nullptr) {
		area1->area_shape_entered(body_id2, sub_shape_id2, sub_shape_id1);
	} else if (area1 != nullptr && area2 == nullptr) {
		area1->body_shape_entered(body_id2, sub_shape_id2, sub_shape_id1);
	} else if (area1 == nullptr && area2 != nullptr) {
		area2->body_shape_entered(body_id1, sub_shape_id1, sub_shape_id2);
	}
}

void JoltContactListener3D::_dispatch_area_exit(const JPH::SubShapeIDPair &in_shape_pair) {
	const JPH::BodyID &body_id1 = in_shape_pair.GetBody1ID();
	const JPH::BodyID &body_id2 = in_shape_pair.GetBody2ID();

	JoltObject3D *object1 = space->try_get_object(body_id1);
	JoltObject3D *object2 = space->try_get_object(body_id2);

	JoltArea3D *area1 = object1 != nullptr ? object1->as_area() : nullptr;
	JoltArea3D *area2 = object2 != nullptr ? object2->as_area() : nullptr;

	const JPH::SubShapeID &sub_shape_id1 = in_shape_pair.GetSubShapeID1();
	const JPH::SubShapeID &sub_shape_id2 = in_shape_pair.GetSubShapeID2();

	if (area1 != nullptr && area2 != nullptr) {
		area1->area_shape_exited(body_id2, sub_shape_id2, sub_shape_id1);
	} else if (area1 != nullptr && object2 != nullptr) {
		area1->body_shape_exited(body_id2, sub_shape_id2, sub_shape_id1);
	} else if (object1 != nullptr && area2 != nullptr) {
		area2->body_shape_exited(body_id1, sub_shape_id1, sub_shape_id2);
	} else if (area1 != nullptr) {
		area1->shape_exited(body_id2, sub_shape_id2, sub_shape_id1);
	} else if (area2 != nullptr) {
		area2->shape_exited(body_id1, sub_shape_id1, sub_shape_id2);
	}
}

void JoltContactListener3D::pre_step() {
#ifdef DEBUG_ENABLED
	debug_contact_count = 0;
#endif
}

void JoltContactListener3D::post_step() {
	const MutexLock lock(ThreadLocals::instances_mutex);

	_flush_contacts();
	_flush_area_soft_body_events();
	_flush_area_body_events();
}
