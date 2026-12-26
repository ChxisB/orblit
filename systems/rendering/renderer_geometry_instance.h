/**************************************************************************/
/*  renderer_geometry_instance.h                                          */

#pragma once

#include "core/containers/rid.h"
#include "core/math/color.h"
#include "core/math/rect2.h"
#include "core/math/transform_spatial.h"
#include "systems/rendering/storage/utilities.h"

// API definition for our RenderGeometryInstance class so we can expose this through NativeExtension in the near future
class RenderGeometryInstance {
public:
	virtual ~RenderGeometryInstance() {}

	virtual void _mark_dirty() = 0;

	virtual void set_skeleton(RID in_skeleton) = 0;
	virtual void set_material_override(RID in_override) = 0;
	virtual void set_material_overlay(RID in_overlay) = 0;
	virtual void set_surface_materials(const Vector<RID> &in_materials) = 0;
	virtual void set_mesh_instance(RID in_mesh_instance) = 0;
	virtual void set_transform(const Transform3D &in_transform, const AABB &in_aabb_arg, const AABB &in_transformed_aabb) = 0;
	virtual void set_pivot_data(float in_sorting_offset, bool in_use_aabb_center) = 0;
	virtual void set_lod_bias(float in_lod_bias) = 0;
	// How far the shader may move vertices past the mesh bounds.
	virtual void set_extra_cull_margin(float in_margin) = 0;
	virtual void set_layer_mask(uint32_t in_layer_mask) = 0;
	virtual void set_fade_range(bool in_enable_near, float in_near_begin, float in_near_end, bool in_enable_far, float in_far_begin, float in_far_end) = 0;
	virtual void set_parent_fade_alpha(float in_alpha) = 0;
	virtual void set_transparency(float in_transparency) = 0;
	virtual void set_use_baked_light(bool in_enable) = 0;
	virtual void set_use_dynamic_gi(bool in_enable) = 0;
	virtual void set_use_lightmap(RID in_lightmap_instance, const Rect2 &in_lightmap_uv_scale, int in_lightmap_slice_index) = 0;
	virtual void set_lightmap_capture(const Color *in_sh9) = 0;
	virtual void set_instance_shader_uniforms_offset(int32_t in_offset_arg) = 0;
	virtual void set_cast_double_sided_shadows(bool in_enable) = 0;

	virtual void reset_motion_vectors() = 0;

	virtual Transform3D get_transform() = 0;
	virtual AABB get_aabb() = 0;

	virtual void clear_light_instances() = 0;
	virtual void pair_light_instance(const RID in_light_instance, RenderingSystemEnums::LightType light_type, uint32_t placement_idx) = 0;
	virtual void pair_reflection_probe_instances(const RID *in_reflection_probe_instances, uint32_t in_reflection_probe_instance_count) = 0;
	virtual void pair_decal_instances(const RID *in_decal_instances, uint32_t in_decal_instance_count) = 0;
	virtual void pair_voxel_gi_instances(const RID *in_voxel_gi_instances, uint32_t in_voxel_gi_instance_count) = 0;

	virtual void set_softshadow_projector_pairing(bool in_softshadow, bool in_projector) = 0;
};

// Base implementation of RenderGeometryInstance shared by internal renderers.
class RenderGeometryInstanceBase : public RenderGeometryInstance {
public:
	// setup
	uint32_t base_flags = 0;
	uint32_t flags_cache = 0;

	// used during rendering
	float depth = 0;

	RID mesh_instance;

	Transform3D transform;
	bool mirror = false;
	AABB transformed_aabb;
	bool non_uniform_scale = false;
	float lod_model_scale = 1.0;
	float lod_bias = 0.0;
	float extra_cull_margin = 0.0;
	float sorting_offset = 0.0;
	bool use_aabb_center = true;

	uint32_t layer_mask = 1;

	bool fade_near = false;
	float fade_near_begin = 0;
	float fade_near_end = 0;
	bool fade_far = false;
	float fade_far_begin = 0;
	float fade_far_end = 0;

	float parent_fade_alpha = 1.0;
	float force_alpha = 1.0;

	int32_t shader_uniforms_offset = -1;

	struct Data {
		//data used less often goes into regular heap
		RID base;
		RenderingSystemEnums::InstanceType base_type;

		RID skeleton;
		Vector<RID> surface_materials;
		RID material_override;
		RID material_overlay;
		AABB aabb;

		bool use_baked_light = false;
		bool use_dynamic_gi = false;
		bool cast_double_sided_shadows = false;
		bool dirty_dependencies = false;

		DependencyTracker dependency_tracker;
	};

	Data *data = nullptr;

	virtual void set_skeleton(RID in_skeleton) override;
	virtual void set_material_override(RID in_override) override;
	virtual void set_material_overlay(RID in_overlay) override;
	virtual void set_surface_materials(const Vector<RID> &in_materials) override;
	virtual void set_mesh_instance(RID in_mesh_instance) override;
	virtual void set_transform(const Transform3D &in_transform, const AABB &in_aabb_arg, const AABB &in_transformed_aabb) override;
	virtual void set_pivot_data(float in_sorting_offset, bool in_use_aabb_center) override;
	virtual void set_lod_bias(float in_lod_bias) override;
	virtual void set_extra_cull_margin(float in_margin) override;
	virtual void set_layer_mask(uint32_t in_layer_mask) override;
	virtual void set_fade_range(bool in_enable_near, float in_near_begin, float in_near_end, bool in_enable_far, float in_far_begin, float in_far_end) override;
	virtual void set_parent_fade_alpha(float in_alpha) override;
	virtual void set_transparency(float in_transparency) override;
	virtual void set_use_baked_light(bool in_enable) override;
	virtual void set_use_dynamic_gi(bool in_enable) override;
	virtual void set_instance_shader_uniforms_offset(int32_t in_offset_arg) override;
	virtual void set_cast_double_sided_shadows(bool in_enable) override;

	virtual void reset_motion_vectors() override;

	virtual Transform3D get_transform() override;
	virtual AABB get_aabb() override;
};
