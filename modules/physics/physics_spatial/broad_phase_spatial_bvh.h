/**************************************************************************/
/*  broad_phase_spatial_bvh.h                                                  */

#pragma once

#include "broad_phase_spatial.h"

#include "core/math/bvh.h"

class OrblitBroadPhase3DBVH : public OrblitBroadPhase3D {
	template <typename T>
	class UserPairTestFunction {
	public:
		static bool user_pair_check(const T *in_a_arg, const T *in_b_arg) {
			// return false if no collision, decided by masks etc
			return in_a_arg->interacts_with(in_b_arg);
		}
	};

	template <typename T>
	class UserCullTestFunction {
	public:
		static bool user_cull_check(const T *in_a_arg, const T *in_b_arg) {
			return true;
		}
	};

	enum Tree {
		TREE_STATIC = 0,
		TREE_DYNAMIC = 1,
	};

	enum TreeFlag {
		TREE_FLAG_STATIC = 1 << TREE_STATIC,
		TREE_FLAG_DYNAMIC = 1 << TREE_DYNAMIC,
	};

	BVH_Manager<OrblitCollisionObject3D, 2, true, 128, UserPairTestFunction<OrblitCollisionObject3D>, UserCullTestFunction<OrblitCollisionObject3D>> bvh;

	static void *_pair_callback(void *, uint32_t, OrblitCollisionObject3D *, int, uint32_t, OrblitCollisionObject3D *, int);
	static void _unpair_callback(void *, uint32_t, OrblitCollisionObject3D *, int, uint32_t, OrblitCollisionObject3D *, int, void *);

	PairCallback pair_callback = nullptr;
	void *pair_userdata = nullptr;
	UnpairCallback unpair_callback = nullptr;
	void *unpair_userdata = nullptr;

public:
	// 0 is an invalid ID
	virtual ID create(OrblitCollisionObject3D *in_object, int in_subindex = 0, const AABB &in_aabb_arg = AABB(), bool in_static = false) override;
	virtual void move(ID in_id_arg, const AABB &in_aabb_arg) override;
	virtual void set_static(ID in_id_arg, bool in_static) override;
	virtual void remove(ID in_id_arg) override;

	virtual OrblitCollisionObject3D *get_object(ID in_id_arg) const override;
	virtual bool is_static(ID in_id_arg) const override;
	virtual int get_subindex(ID in_id_arg) const override;

	virtual int cull_point(const Vector3 &in_point, OrblitCollisionObject3D **in_results, int in_max_results, int *in_result_indices = nullptr) override;
	virtual int cull_segment(const Vector3 &in_from, const Vector3 &in_to, OrblitCollisionObject3D **in_results, int in_max_results, int *in_result_indices = nullptr) override;
	virtual int cull_aabb(const AABB &in_aabb_arg, OrblitCollisionObject3D **in_results, int in_max_results, int *in_result_indices = nullptr) override;

	virtual void set_pair_callback(PairCallback in_pair_callback, void *in_userdata) override;
	virtual void set_unpair_callback(UnpairCallback in_unpair_callback, void *in_userdata) override;

	virtual void update() override;

	static OrblitBroadPhase3D *_create();
	OrblitBroadPhase3DBVH();
};
