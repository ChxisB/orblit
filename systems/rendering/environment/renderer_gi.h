/**************************************************************************/
/*  renderer_gi.h                                                         */

#pragma once

#include <cstdint>

class RID;
struct AABB;
struct Transform3D;
struct Vector3;
struct Vector3i;

template <typename T>
class Vector;

class RendererGI {
public:
	virtual ~RendererGI() {}

	/* VOXEL GI API */

	virtual RID voxel_gi_allocate() = 0;
	virtual void voxel_gi_free(RID in_rid) = 0;
	virtual void voxel_gi_initialize(RID in_rid) = 0;

	virtual void voxel_gi_allocate_data(RID in_voxel_gi, const Transform3D &in_to_cell_xform, const AABB &in_aabb_arg, const Vector3i &in_octree_size, const Vector<uint8_t> &in_octree_cells, const Vector<uint8_t> &in_data_cells, const Vector<uint8_t> &in_distance_field, const Vector<int> &in_level_counts) = 0;

	virtual AABB voxel_gi_get_bounds(RID in_voxel_gi) const = 0;
	virtual Vector3i voxel_gi_get_octree_size(RID in_voxel_gi) const = 0;
	virtual Vector<uint8_t> voxel_gi_get_octree_cells(RID in_voxel_gi) const = 0;
	virtual Vector<uint8_t> voxel_gi_get_data_cells(RID in_voxel_gi) const = 0;
	virtual Vector<uint8_t> voxel_gi_get_distance_field(RID in_voxel_gi) const = 0;

	virtual Vector<int> voxel_gi_get_level_counts(RID in_voxel_gi) const = 0;
	virtual Transform3D voxel_gi_get_to_cell_xform(RID in_voxel_gi) const = 0;

	virtual void voxel_gi_set_dynamic_range(RID in_voxel_gi, float in_range_arg) = 0;
	virtual float voxel_gi_get_dynamic_range(RID in_voxel_gi) const = 0;

	virtual void voxel_gi_set_propagation(RID in_voxel_gi, float in_range_arg) = 0;
	virtual float voxel_gi_get_propagation(RID in_voxel_gi) const = 0;

	virtual void voxel_gi_set_energy(RID in_voxel_gi, float in_energy) = 0;
	virtual float voxel_gi_get_energy(RID in_voxel_gi) const = 0;

	virtual void voxel_gi_set_baked_exposure_normalization(RID in_voxel_gi, float in_baked_exposure) = 0;
	virtual float voxel_gi_get_baked_exposure_normalization(RID in_voxel_gi) const = 0;

	virtual void voxel_gi_set_bias(RID in_voxel_gi, float in_bias) = 0;
	virtual float voxel_gi_get_bias(RID in_voxel_gi) const = 0;

	virtual void voxel_gi_set_normal_bias(RID in_voxel_gi, float in_range_arg) = 0;
	virtual float voxel_gi_get_normal_bias(RID in_voxel_gi) const = 0;

	virtual void voxel_gi_set_interior(RID in_voxel_gi, bool in_enable) = 0;
	virtual bool voxel_gi_is_interior(RID in_voxel_gi) const = 0;

	virtual void voxel_gi_set_use_two_bounces(RID in_voxel_gi, bool in_enable) = 0;
	virtual bool voxel_gi_is_using_two_bounces(RID in_voxel_gi) const = 0;

	virtual uint32_t voxel_gi_get_version(RID in_probe) const = 0;

	virtual void sdfgi_reset() = 0;
};
