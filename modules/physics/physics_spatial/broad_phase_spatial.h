/**************************************************************************/
/*  broad_phase_spatial.h                                                      */

#pragma once

#include "core/math/aabb.h"

class OrblitCollisionObject3D;
class OrblitCrew3D;

class OrblitBroadPhase3D {
public:
	typedef OrblitBroadPhase3D *(*CreateFunction)();

	static inline CreateFunction create_func = nullptr;

	typedef uint32_t ID;

	typedef void *(*PairCallback)(OrblitCollisionObject3D *A, int in_subindex_A, OrblitCollisionObject3D *B, int in_subindex_B, void *in_userdata);
	typedef void (*UnpairCallback)(OrblitCollisionObject3D *A, int in_subindex_A, OrblitCollisionObject3D *B, int in_subindex_B, void *in_data_arg, void *in_userdata);

	// Gets each candidate along a segment with the limit so far, a fraction of
	// the segment. Returns the limit to keep, lowered when the candidate was hit nearer.
	typedef real_t (*RayVisitor)(OrblitCollisionObject3D *in_object, int in_subindex, real_t in_limit, void *in_userdata);

	// 0 is an invalid ID
	virtual ID create(OrblitCollisionObject3D *in_object_, int in_subindex = 0, const AABB &in_aabb_arg = AABB(), bool in_static = false) = 0;
	virtual void move(ID in_id_arg, const AABB &in_aabb_arg) = 0;
	virtual void set_static(ID in_id_arg, bool in_static) = 0;
	virtual void remove(ID in_id_arg) = 0;

	virtual OrblitCollisionObject3D *get_object(ID in_id_arg) const = 0;
	virtual bool is_static(ID in_id_arg) const = 0;
	virtual int get_subindex(ID in_id_arg) const = 0;

	virtual int cull_point(const Vector3 &in_point, OrblitCollisionObject3D **in_results, int in_max_results, int *in_result_indices = nullptr) = 0;
	virtual int cull_segment(const Vector3 &in_from, const Vector3 &in_to, OrblitCollisionObject3D **in_results, int in_max_results, int *in_result_indices = nullptr) = 0;
	virtual int cull_aabb(const AABB &in_aabb_arg, OrblitCollisionObject3D **in_results, int in_max_results, int *in_result_indices = nullptr) = 0;
	// Visits candidates nearest box first and stops looking past the limit the visitor returns.
	virtual void ray_nearest(const Vector3 &in_from, const Vector3 &in_to, RayVisitor in_visitor, void *in_userdata) = 0;

	virtual void set_pair_callback(PairCallback in_pair_callback, void *in_userdata) = 0;
	virtual void set_unpair_callback(UnpairCallback in_unpair_callback, void *in_userdata) = 0;

	virtual void update(OrblitCrew3D &in_crew) = 0;

	virtual ~OrblitBroadPhase3D() {}
};
