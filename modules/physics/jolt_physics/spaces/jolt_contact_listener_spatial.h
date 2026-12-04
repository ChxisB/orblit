/**************************************************************************/
/*  jolt_contact_listener_spatial.h                                            */

#pragma once

#include "core/containers/hash_set.h"
#include "core/containers/hashfuncs.h"
#include "core/containers/local_vector.h"
#include "core/containers/self_list.h"
#include "core/os/mutex.h"
#include "core/variant/variant.h"

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/SoftBody/SoftBodyContactListener.h>

class JoltArea3D;
class JoltBody3D;
class JoltShapedObject3D;
class JoltSoftBody3D;
class JoltSpace3D;

class JoltContactListener3D final
		: public JPH::ContactListener,
		  public JPH::SoftBodyContactListener {
	struct BodyIDHasher {
		static uint32_t hash(const JPH::BodyID &in_id_arg) { return hash_fmix32(in_id_arg.GetIndexAndSequenceNumber()); }
	};

	struct ShapePairHasher {
		static uint32_t hash(const JPH::SubShapeIDPair &in_pair) {
			uint32_t hash = hash_murmur3_one_32(in_pair.GetBody1ID().GetIndexAndSequenceNumber());
			hash = hash_murmur3_one_32(in_pair.GetSubShapeID1().GetValue(), hash);
			hash = hash_murmur3_one_32(in_pair.GetBody2ID().GetIndexAndSequenceNumber(), hash);
			hash = hash_murmur3_one_32(in_pair.GetSubShapeID2().GetValue(), hash);
			return hash_fmix32(hash);
		}
	};

	struct Contact {
		Vector3 point1;
		Vector3 point2;
		Vector3 velocity1;
		Vector3 velocity2;
		Vector3 impulse1;
	};

	struct Manifold {
		JPH::SubShapeIDPair shape_pair;
		TightLocalVector<Contact> contacts;
		Vector3 normal1;
		float depth = 0.0f;
	};

	struct ThreadLocals {
		SelfList<ThreadLocals> instances_element;

		LocalVector<Manifold> manifolds;
		LocalVector<JPH::SubShapeIDPair> area_enters;
		LocalVector<JPH::SubShapeIDPair> area_exits;
		LocalVector<JPH::SubShapeIDPair> area_soft_body_overlaps;

		inline static SelfList<ThreadLocals>::List instances;
		inline static BinaryMutex instances_mutex;

		ThreadLocals() : instances_element(this) {
			MutexLock lock(instances_mutex);
			instances.add_last(&instances_element);
		}

		~ThreadLocals() {
			MutexLock lock(instances_mutex);
			instances.remove(&instances_element);
		}
	};

	HashSet<JPH::SubShapeIDPair, ShapePairHasher> area_overlaps;
	HashSet<JPH::SubShapeIDPair, ShapePairHasher> area_soft_body_overlaps;

	JoltSpace3D *space = nullptr;

#ifdef DEBUG_ENABLED
	PackedVector3Array debug_contacts;
	std::atomic_int debug_contact_count = 0;
#endif

	static ThreadLocals &_get_thread_locals() {
		thread_local ThreadLocals tl;
		return tl;
	}

	virtual void OnContactAdded(const JPH::Body &in_body1, const JPH::Body &in_body2, const JPH::ContactManifold &in_manifold, JPH::ContactSettings &in_settings) override;
	virtual void OnContactPersisted(const JPH::Body &in_body1, const JPH::Body &in_body2, const JPH::ContactManifold &in_manifold, JPH::ContactSettings &in_settings) override;
	virtual void OnContactRemoved(const JPH::SubShapeIDPair &in_shape_pair) override;

	virtual JPH::SoftBodyValidateResult OnSoftBodyContactValidate(const JPH::Body &in_soft_body, const JPH::Body &in_other_body, JPH::SoftBodyContactSettings &in_settings) override;
	virtual void OnSoftBodyContactAdded(const JPH::Body &in_soft_body, const JPH::SoftBodyManifold &in_manifold) override;

	bool _try_override_collision_response(const JPH::Body &in_jolt_body1, const JPH::Body &in_jolt_body2, JPH::ContactSettings &in_settings);
	bool _try_override_collision_response(const JPH::Body &in_jolt_soft_body, const JPH::Body &in_jolt_other_body, JPH::SoftBodyContactSettings &in_settings);
	bool _try_apply_surface_velocities(const JPH::Body &in_jolt_body1, const JPH::Body &in_jolt_body2, JPH::ContactSettings &in_settings);
	bool _try_add_contacts(const JPH::Body &in_jolt_body1, const JPH::Body &in_jolt_body2, const JPH::ContactManifold &in_manifold, JPH::ContactSettings &in_settings);
	bool _try_evaluate_area_overlap(const JPH::Body &in_body1, const JPH::Body &in_body2, const JPH::SubShapeID &in_shape_id1, const JPH::SubShapeID &in_shape_id2);
	void _try_remove_area_overlap(const JPH::SubShapeIDPair &in_shape_pair);

#ifdef DEBUG_ENABLED
	bool _try_add_debug_contacts(const JPH::Body &in_body1, const JPH::Body &in_body2, const JPH::ContactManifold &in_manifold);
	bool _try_add_debug_contacts(const JPH::Body &in_soft_body, const JPH::SoftBodyManifold &in_manifold);
#endif

	bool _has_shape_shifted(const JoltShapedObject3D &in_object, const JPH::SubShapeID &in_sub_shape_id);

	void _evaluate_area_overlap(const JoltArea3D &in_area, const JoltArea3D &in_other_area, const JPH::SubShapeIDPair &in_shape_pair);
	void _evaluate_area_overlap(const JoltArea3D &in_area, const JoltBody3D &in_body, const JPH::SubShapeIDPair &in_shape_pair);
	void _evaluate_area_overlap(const JoltArea3D &in_area, const JoltSoftBody3D &in_body, const JPH::SubShapeIDPair &in_shape_pair);

	void _flush_contacts();
	void _flush_area_body_events();
	void _flush_area_soft_body_events();

	void _dispatch_area_enter(const JPH::SubShapeIDPair &in_shape_pair);
	void _dispatch_area_exit(const JPH::SubShapeIDPair &in_shape_pair);

public:
	explicit JoltContactListener3D(JoltSpace3D *in_space) :
			space(in_space) {}

	void pre_step();
	void post_step();

#ifdef DEBUG_ENABLED
	const PackedVector3Array &get_debug_contacts() const { return debug_contacts; }
	int get_debug_contact_count() const { return debug_contact_count.load(std::memory_order_acquire); }
	int get_max_debug_contacts() const { return (int)debug_contacts.size(); }
	void set_max_debug_contacts(int in_count) { debug_contacts.resize(in_count); }
#endif
};
