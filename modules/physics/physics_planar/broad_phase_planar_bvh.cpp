/**************************************************************************/
/*  broad_phase_planar_bvh.cpp                                                */

#include "broad_phase_planar_bvh.h"

#include "collision_object_planar.h"

OrblitBroadPhase2D::ID OrblitBroadPhase2DBVH::create(OrblitCollisionObject2D *in_object, int in_subindex, const Rect2 &in_aabb_arg, bool in_static) {
	uint32_t tree_id = in_static ? TREE_STATIC : TREE_DYNAMIC;
	uint32_t tree_collision_mask = in_static ? TREE_FLAG_DYNAMIC : (TREE_FLAG_STATIC | TREE_FLAG_DYNAMIC);
	ID oid = bvh.create(in_object, true, tree_id, tree_collision_mask, in_aabb_arg, in_subindex); // Pair everything, don't care?
	return oid + 1;
}

void OrblitBroadPhase2DBVH::move(ID in_id_arg, const Rect2 &in_aabb_arg) {
	RETURN_IF(!in_id_arg);
	bvh.move(in_id_arg - 1, in_aabb_arg);
}

void OrblitBroadPhase2DBVH::set_static(ID in_id_arg, bool in_static) {
	RETURN_IF(!in_id_arg);
	uint32_t tree_id = in_static ? TREE_STATIC : TREE_DYNAMIC;
	uint32_t tree_collision_mask = in_static ? TREE_FLAG_DYNAMIC : (TREE_FLAG_STATIC | TREE_FLAG_DYNAMIC);
	bvh.set_tree(in_id_arg - 1, tree_id, tree_collision_mask, false);
}

void OrblitBroadPhase2DBVH::remove(ID in_id_arg) {
	RETURN_IF(!in_id_arg);
	bvh.erase(in_id_arg - 1);
}

OrblitCollisionObject2D *OrblitBroadPhase2DBVH::get_object(ID in_id_arg) const {
	RETURN_VALUE_IF(!in_id_arg, nullptr);
	OrblitCollisionObject2D *it = bvh.get(in_id_arg - 1);
	RETURN_VALUE_IF_NULL(it, nullptr);
	return it;
}

bool OrblitBroadPhase2DBVH::is_static(ID in_id_arg) const {
	RETURN_VALUE_IF(!in_id_arg, false);
	uint32_t tree_id = bvh.get_tree_id(in_id_arg - 1);
	return tree_id == 0;
}

int OrblitBroadPhase2DBVH::get_subindex(ID in_id_arg) const {
	RETURN_VALUE_IF(!in_id_arg, 0);
	return bvh.get_subindex(in_id_arg - 1);
}

int OrblitBroadPhase2DBVH::cull_segment(const Vector2 &in_from, const Vector2 &in_to, OrblitCollisionObject2D **in_results, int in_max_results, int *in_result_indices) {
	return bvh.cull_segment(in_from, in_to, in_results, in_max_results, nullptr, 0xFFFFFFFF, in_result_indices);
}

int OrblitBroadPhase2DBVH::cull_aabb(const Rect2 &in_aabb_arg, OrblitCollisionObject2D **in_results, int in_max_results, int *in_result_indices) {
	return bvh.cull_aabb(in_aabb_arg, in_results, in_max_results, nullptr, 0xFFFFFFFF, in_result_indices);
}

void *OrblitBroadPhase2DBVH::_pair_callback(void *self, uint32_t in_A, OrblitCollisionObject2D *in_object_A, int subindex_A, uint32_t in_B, OrblitCollisionObject2D *in_object_B, int subindex_B) {
	OrblitBroadPhase2DBVH *bpo = static_cast<OrblitBroadPhase2DBVH *>(self);
	if (!bpo->pair_callback) {
		return nullptr;
	}

	return bpo->pair_callback(in_object_A, subindex_A, in_object_B, subindex_B, bpo->pair_userdata);
}

void OrblitBroadPhase2DBVH::_unpair_callback(void *self, uint32_t in_A, OrblitCollisionObject2D *in_object_A, int subindex_A, uint32_t in_B, OrblitCollisionObject2D *in_object_B, int subindex_B, void *pairdata) {
	OrblitBroadPhase2DBVH *bpo = static_cast<OrblitBroadPhase2DBVH *>(self);
	if (!bpo->unpair_callback) {
		return;
	}

	bpo->unpair_callback(in_object_A, subindex_A, in_object_B, subindex_B, pairdata, bpo->unpair_userdata);
}

void OrblitBroadPhase2DBVH::set_pair_callback(PairCallback in_pair_callback, void *in_userdata) {
	pair_callback = in_pair_callback;
	pair_userdata = in_userdata;
}

void OrblitBroadPhase2DBVH::set_unpair_callback(UnpairCallback in_unpair_callback, void *in_userdata) {
	unpair_callback = in_unpair_callback;
	unpair_userdata = in_userdata;
}

void OrblitBroadPhase2DBVH::update() {
	bvh.update();
}

OrblitBroadPhase2D *OrblitBroadPhase2DBVH::_create() {
	return heap_new(OrblitBroadPhase2DBVH);
}

OrblitBroadPhase2DBVH::OrblitBroadPhase2DBVH() {
	bvh.set_pair_callback(_pair_callback, this);
	bvh.set_unpair_callback(_unpair_callback, this);
}
