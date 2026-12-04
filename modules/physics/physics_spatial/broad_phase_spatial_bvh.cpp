/**************************************************************************/
/*  broad_phase_spatial_bvh.cpp                                                */

#include "broad_phase_spatial_bvh.h"

#include "collision_object_spatial.h"

OrblitBroadPhase3DBVH::ID OrblitBroadPhase3DBVH::create(OrblitCollisionObject3D *in_object, int in_subindex, const AABB &in_aabb_arg, bool in_static) {
	uint32_t tree_id = in_static ? TREE_STATIC : TREE_DYNAMIC;
	uint32_t tree_collision_mask = in_static ? TREE_FLAG_DYNAMIC : (TREE_FLAG_STATIC | TREE_FLAG_DYNAMIC);
	ID oid = bvh.create(in_object, true, tree_id, tree_collision_mask, in_aabb_arg, in_subindex); // Pair everything, don't care?
	return oid + 1;
}

void OrblitBroadPhase3DBVH::move(ID in_id_arg, const AABB &in_aabb_arg) {
	RETURN_IF(!in_id_arg);
	bvh.move(in_id_arg - 1, in_aabb_arg);
}

void OrblitBroadPhase3DBVH::set_static(ID in_id_arg, bool in_static) {
	RETURN_IF(!in_id_arg);
	uint32_t tree_id = in_static ? TREE_STATIC : TREE_DYNAMIC;
	uint32_t tree_collision_mask = in_static ? TREE_FLAG_DYNAMIC : (TREE_FLAG_STATIC | TREE_FLAG_DYNAMIC);
	bvh.set_tree(in_id_arg - 1, tree_id, tree_collision_mask, false);
}

void OrblitBroadPhase3DBVH::remove(ID in_id_arg) {
	RETURN_IF(!in_id_arg);
	bvh.erase(in_id_arg - 1);
}

OrblitCollisionObject3D *OrblitBroadPhase3DBVH::get_object(ID in_id_arg) const {
	RETURN_VALUE_IF(!in_id_arg, nullptr);
	OrblitCollisionObject3D *it = bvh.get(in_id_arg - 1);
	RETURN_VALUE_IF_NULL(it, nullptr);
	return it;
}

bool OrblitBroadPhase3DBVH::is_static(ID in_id_arg) const {
	RETURN_VALUE_IF(!in_id_arg, false);
	uint32_t tree_id = bvh.get_tree_id(in_id_arg - 1);
	return tree_id == 0;
}

int OrblitBroadPhase3DBVH::get_subindex(ID in_id_arg) const {
	RETURN_VALUE_IF(!in_id_arg, 0);
	return bvh.get_subindex(in_id_arg - 1);
}

int OrblitBroadPhase3DBVH::cull_point(const Vector3 &in_point, OrblitCollisionObject3D **in_results, int in_max_results, int *in_result_indices) {
	return bvh.cull_point(in_point, in_results, in_max_results, nullptr, 0xFFFFFFFF, in_result_indices);
}

int OrblitBroadPhase3DBVH::cull_segment(const Vector3 &in_from, const Vector3 &in_to, OrblitCollisionObject3D **in_results, int in_max_results, int *in_result_indices) {
	return bvh.cull_segment(in_from, in_to, in_results, in_max_results, nullptr, 0xFFFFFFFF, in_result_indices);
}

int OrblitBroadPhase3DBVH::cull_aabb(const AABB &in_aabb_arg, OrblitCollisionObject3D **in_results, int in_max_results, int *in_result_indices) {
	return bvh.cull_aabb(in_aabb_arg, in_results, in_max_results, nullptr, 0xFFFFFFFF, in_result_indices);
}

void *OrblitBroadPhase3DBVH::_pair_callback(void *self, uint32_t in_A, OrblitCollisionObject3D *in_object_A, int subindex_A, uint32_t in_B, OrblitCollisionObject3D *in_object_B, int subindex_B) {
	OrblitBroadPhase3DBVH *bpo = static_cast<OrblitBroadPhase3DBVH *>(self);
	if (!bpo->pair_callback) {
		return nullptr;
	}

	return bpo->pair_callback(in_object_A, subindex_A, in_object_B, subindex_B, bpo->pair_userdata);
}

void OrblitBroadPhase3DBVH::_unpair_callback(void *self, uint32_t in_A, OrblitCollisionObject3D *in_object_A, int subindex_A, uint32_t in_B, OrblitCollisionObject3D *in_object_B, int subindex_B, void *pairdata) {
	OrblitBroadPhase3DBVH *bpo = static_cast<OrblitBroadPhase3DBVH *>(self);
	if (!bpo->unpair_callback) {
		return;
	}

	bpo->unpair_callback(in_object_A, subindex_A, in_object_B, subindex_B, pairdata, bpo->unpair_userdata);
}

void OrblitBroadPhase3DBVH::set_pair_callback(PairCallback in_pair_callback, void *in_userdata) {
	pair_callback = in_pair_callback;
	pair_userdata = in_userdata;
}

void OrblitBroadPhase3DBVH::set_unpair_callback(UnpairCallback in_unpair_callback, void *in_userdata) {
	unpair_callback = in_unpair_callback;
	unpair_userdata = in_userdata;
}

void OrblitBroadPhase3DBVH::update() {
	bvh.update();
}

OrblitBroadPhase3D *OrblitBroadPhase3DBVH::_create() {
	return heap_new(OrblitBroadPhase3DBVH);
}

OrblitBroadPhase3DBVH::OrblitBroadPhase3DBVH() {
	bvh.set_pair_callback(_pair_callback, this);
	bvh.set_unpair_callback(_unpair_callback, this);
}
