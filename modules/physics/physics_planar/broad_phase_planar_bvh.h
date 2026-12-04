/**************************************************************************/
/*  broad_phase_planar_bvh.h                                                  */

#pragma once

#include "broad_phase_planar.h"

#include "core/math/bvh.h"
#include "core/math/rect2.h"
#include "core/math/vector2.h"

class OrblitBroadPhase2DBVH : public OrblitBroadPhase2D {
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

	BVH_Manager<OrblitCollisionObject2D, 2, true, 128, UserPairTestFunction<OrblitCollisionObject2D>, UserCullTestFunction<OrblitCollisionObject2D>, Rect2, Vector2> bvh;

	static void *_pair_callback(void *, uint32_t, OrblitCollisionObject2D *, int, uint32_t, OrblitCollisionObject2D *, int);
	static void _unpair_callback(void *, uint32_t, OrblitCollisionObject2D *, int, uint32_t, OrblitCollisionObject2D *, int, void *);

	PairCallback pair_callback = nullptr;
	void *pair_userdata = nullptr;
	UnpairCallback unpair_callback = nullptr;
	void *unpair_userdata = nullptr;

public:
	// 0 is an invalid ID
	virtual ID create(OrblitCollisionObject2D *in_object, int in_subindex = 0, const Rect2 &in_aabb_arg = Rect2(), bool in_static = false) override;
	virtual void move(ID in_id_arg, const Rect2 &in_aabb_arg) override;
	virtual void set_static(ID in_id_arg, bool in_static) override;
	virtual void remove(ID in_id_arg) override;

	virtual OrblitCollisionObject2D *get_object(ID in_id_arg) const override;
	virtual bool is_static(ID in_id_arg) const override;
	virtual int get_subindex(ID in_id_arg) const override;

	virtual int cull_segment(const Vector2 &in_from, const Vector2 &in_to, OrblitCollisionObject2D **in_results, int in_max_results, int *in_result_indices = nullptr) override;
	virtual int cull_aabb(const Rect2 &in_aabb_arg, OrblitCollisionObject2D **in_results, int in_max_results, int *in_result_indices = nullptr) override;

	virtual void set_pair_callback(PairCallback in_pair_callback, void *in_userdata) override;
	virtual void set_unpair_callback(UnpairCallback in_unpair_callback, void *in_userdata) override;

	virtual void update() override;

	static OrblitBroadPhase2D *_create();
	OrblitBroadPhase2DBVH();
};
