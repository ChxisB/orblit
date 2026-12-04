/**************************************************************************/
/*  gi.cpp                                                                */

#include "gi.h"

#ifdef GLES3_ENABLED

#include "core/containers/rid.h"
#include "core/containers/vector.h"
#include "core/math/aabb.h"
#include "core/math/transform_spatial.h"
#include "core/math/vector3i.h"

using namespace GLES3;

/* VOXEL GI API */

RID GI::voxel_gi_allocate() {
	return RID();
}

void GI::voxel_gi_free(RID in_rid) {
}

void GI::voxel_gi_initialize(RID in_rid) {
}

void GI::voxel_gi_allocate_data(RID in_voxel_gi, const Transform3D &in_to_cell_xform, const AABB &in_aabb_arg, const Vector3i &in_octree_size, const Vector<uint8_t> &in_octree_cells, const Vector<uint8_t> &in_data_cells, const Vector<uint8_t> &in_distance_field, const Vector<int> &in_level_counts) {
}

AABB GI::voxel_gi_get_bounds(RID in_voxel_gi) const {
	return AABB();
}

Vector3i GI::voxel_gi_get_octree_size(RID in_voxel_gi) const {
	return Vector3i();
}

Vector<uint8_t> GI::voxel_gi_get_octree_cells(RID in_voxel_gi) const {
	return Vector<uint8_t>();
}

Vector<uint8_t> GI::voxel_gi_get_data_cells(RID in_voxel_gi) const {
	return Vector<uint8_t>();
}

Vector<uint8_t> GI::voxel_gi_get_distance_field(RID in_voxel_gi) const {
	return Vector<uint8_t>();
}

Vector<int> GI::voxel_gi_get_level_counts(RID in_voxel_gi) const {
	return Vector<int>();
}

Transform3D GI::voxel_gi_get_to_cell_xform(RID in_voxel_gi) const {
	return Transform3D();
}

void GI::voxel_gi_set_dynamic_range(RID in_voxel_gi, float in_range_arg) {
}

float GI::voxel_gi_get_dynamic_range(RID in_voxel_gi) const {
	return 0;
}

void GI::voxel_gi_set_propagation(RID in_voxel_gi, float in_range_arg) {
}

float GI::voxel_gi_get_propagation(RID in_voxel_gi) const {
	return 0;
}

void GI::voxel_gi_set_energy(RID in_voxel_gi, float in_range_arg) {
}

float GI::voxel_gi_get_energy(RID in_voxel_gi) const {
	return 0.0;
}

void GI::voxel_gi_set_baked_exposure_normalization(RID in_voxel_gi, float in_baked_exposure) {
}

float GI::voxel_gi_get_baked_exposure_normalization(RID in_voxel_gi) const {
	return 1.0;
}

void GI::voxel_gi_set_bias(RID in_voxel_gi, float in_range_arg) {
}

float GI::voxel_gi_get_bias(RID in_voxel_gi) const {
	return 0.0;
}

void GI::voxel_gi_set_normal_bias(RID in_voxel_gi, float in_range_arg) {
}

float GI::voxel_gi_get_normal_bias(RID in_voxel_gi) const {
	return 0.0;
}

void GI::voxel_gi_set_interior(RID in_voxel_gi, bool in_enable) {
}

bool GI::voxel_gi_is_interior(RID in_voxel_gi) const {
	return false;
}

void GI::voxel_gi_set_use_two_bounces(RID in_voxel_gi, bool in_enable) {
}

bool GI::voxel_gi_is_using_two_bounces(RID in_voxel_gi) const {
	return false;
}

uint32_t GI::voxel_gi_get_version(RID in_voxel_gi) const {
	return 0;
}

void GI::sdfgi_reset() {
}

#endif // GLES3_ENABLED
