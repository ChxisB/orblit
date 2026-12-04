/**************************************************************************/
/*  broad_phase_planar.h                                                      */

#pragma once

#include "core/math/rect2.h"

class OrblitCollisionObject2D;

class OrblitBroadPhase2D {
public:
	typedef OrblitBroadPhase2D *(*CreateFunction)();

	static inline CreateFunction create_func = nullptr;

	typedef uint32_t ID;

	typedef void *(*PairCallback)(OrblitCollisionObject2D *A, int in_subindex_A, OrblitCollisionObject2D *B, int in_subindex_B, void *in_userdata);
	typedef void (*UnpairCallback)(OrblitCollisionObject2D *A, int in_subindex_A, OrblitCollisionObject2D *B, int in_subindex_B, void *in_data_arg, void *in_userdata);

	// 0 is an invalid ID
	virtual ID create(OrblitCollisionObject2D *in_object_, int in_subindex = 0, const Rect2 &in_aabb_arg = Rect2(), bool in_static = false) = 0;
	virtual void move(ID in_id_arg, const Rect2 &in_aabb_arg) = 0;
	virtual void set_static(ID in_id_arg, bool in_static) = 0;
	virtual void remove(ID in_id_arg) = 0;

	virtual OrblitCollisionObject2D *get_object(ID in_id_arg) const = 0;
	virtual bool is_static(ID in_id_arg) const = 0;
	virtual int get_subindex(ID in_id_arg) const = 0;

	virtual int cull_segment(const Vector2 &in_from, const Vector2 &in_to, OrblitCollisionObject2D **in_results, int in_max_results, int *in_result_indices = nullptr) = 0;
	virtual int cull_aabb(const Rect2 &in_aabb_arg, OrblitCollisionObject2D **in_results, int in_max_results, int *in_result_indices = nullptr) = 0;

	virtual void set_pair_callback(PairCallback in_pair_callback, void *in_userdata) = 0;
	virtual void set_unpair_callback(UnpairCallback in_unpair_callback, void *in_userdata) = 0;

	virtual void update() = 0;

	virtual ~OrblitBroadPhase2D() {}
};
