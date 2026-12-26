/**************************************************************************/
/*  renderer_geometry_instance.cpp                                        */

#include "systems/rendering/renderer_geometry_instance.h"

void RenderGeometryInstanceBase::set_skeleton(RID in_skeleton) {
	data->skeleton = in_skeleton;

	_mark_dirty();
	data->dirty_dependencies = true;
}

void RenderGeometryInstanceBase::set_material_override(RID in_override) {
	data->material_override = in_override;

	_mark_dirty();
	data->dirty_dependencies = true;
}

void RenderGeometryInstanceBase::set_material_overlay(RID in_overlay) {
	data->material_overlay = in_overlay;

	_mark_dirty();
	data->dirty_dependencies = true;
}

void RenderGeometryInstanceBase::set_surface_materials(const Vector<RID> &in_materials) {
	data->surface_materials = in_materials;

	_mark_dirty();
	data->dirty_dependencies = true;
}

void RenderGeometryInstanceBase::set_mesh_instance(RID in_mesh_instance) {
	mesh_instance = in_mesh_instance;

	_mark_dirty();
}

void RenderGeometryInstanceBase::set_transform(const Transform3D &in_transform, const AABB &in_aabb_arg, const AABB &in_transformed_aabb) {
	transform = in_transform;
	mirror = in_transform.basis.determinant() < 0;
	data->aabb = in_aabb_arg;
	transformed_aabb = in_transformed_aabb;

	Vector3 model_scale_vec = in_transform.basis.get_scale_abs();
	// handle non uniform scale here

	float max_scale = MAX(model_scale_vec.x, MAX(model_scale_vec.y, model_scale_vec.z));
	float min_scale = MIN(model_scale_vec.x, MIN(model_scale_vec.y, model_scale_vec.z));
	non_uniform_scale = max_scale > 0.0 && (min_scale / max_scale) < 0.999;

	lod_model_scale = max_scale;
}

void RenderGeometryInstanceBase::set_pivot_data(float in_sorting_offset, bool in_use_aabb_center) {
	sorting_offset = in_sorting_offset;
	use_aabb_center = in_use_aabb_center;
}

void RenderGeometryInstanceBase::set_lod_bias(float in_lod_bias) {
	lod_bias = in_lod_bias;
}

void RenderGeometryInstanceBase::set_extra_cull_margin(float in_margin) {
	extra_cull_margin = in_margin;
}

void RenderGeometryInstanceBase::set_layer_mask(uint32_t in_layer_mask) {
	layer_mask = in_layer_mask;
}

void RenderGeometryInstanceBase::set_fade_range(bool in_enable_near, float in_near_begin, float in_near_end, bool in_enable_far, float in_far_begin, float in_far_end) {
	fade_near = in_enable_near;
	fade_near_begin = in_near_begin;
	fade_near_end = in_near_end;
	fade_far = in_enable_far;
	fade_far_begin = in_far_begin;
	fade_far_end = in_far_end;
}

void RenderGeometryInstanceBase::set_parent_fade_alpha(float in_alpha) {
	parent_fade_alpha = in_alpha;
}

void RenderGeometryInstanceBase::set_transparency(float in_transparency) {
	force_alpha = CLAMP(1.0 - in_transparency, 0, 1);
}

void RenderGeometryInstanceBase::set_use_baked_light(bool in_enable) {
	data->use_baked_light = in_enable;

	_mark_dirty();
}

void RenderGeometryInstanceBase::set_use_dynamic_gi(bool in_enable) {
	data->use_dynamic_gi = in_enable;

	_mark_dirty();
}

void RenderGeometryInstanceBase::set_instance_shader_uniforms_offset(int32_t in_offset_arg) {
	shader_uniforms_offset = in_offset_arg;

	_mark_dirty();
}

void RenderGeometryInstanceBase::set_cast_double_sided_shadows(bool in_enable) {
	data->cast_double_sided_shadows = in_enable;

	_mark_dirty();
}

void RenderGeometryInstanceBase::reset_motion_vectors() {
}

Transform3D RenderGeometryInstanceBase::get_transform() {
	return transform;
}

AABB RenderGeometryInstanceBase::get_aabb() {
	return data->aabb;
}
