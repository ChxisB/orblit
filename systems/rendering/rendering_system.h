/**************************************************************************/
/*  rendering_system.h                                                    */

#pragma once

#include "core/containers/rid.h"
#include "core/io/image.h"
#include "core/variant/typed_array.h"
#include "core/variant/variant.h"
#include "systems/display/display_system_enums.h"
#include "systems/rendering/rendering_system_enums.h"
#include "systems/rendering/rendering_system_types.h"
#ifdef RD_ENABLED
#include "systems/rendering/rendering_device_enums.h"
#endif

namespace Geometry3D {
struct MeshData;
}

// Helper macros for code outside of the rendering server, but that is
// called by the rendering server.
#ifdef DEBUG_ENABLED
#define ERR_NOT_ON_RENDER_THREAD \
	RenderingSystem *rendering_system = RenderingSystem::get_singleton(); \
	RETURN_IF_NULL(rendering_system); \
	RETURN_IF(!rendering_system->is_on_render_thread());
#define ERR_NOT_ON_RENDER_THREAD_V(m_ret) \
	RenderingSystem *rendering_system = RenderingSystem::get_singleton(); \
	RETURN_VALUE_IF_NULL(rendering_system, m_ret); \
	RETURN_VALUE_IF(!rendering_system->is_on_render_thread(), m_ret);
#else
#define ERR_NOT_ON_RENDER_THREAD
#define ERR_NOT_ON_RENDER_THREAD_V(m_ret)
#endif

class RenderingDevice;

class RenderingSystem : public Object {
	ORBLIT_CLASS(RenderingSystem, Object);

	static RenderingSystem *singleton;

	int mm_policy = 0;
	bool render_loop_enabled = true;

	Array _get_array_from_surface(uint64_t in_format_arg, Vector<uint8_t> in_vertex_data, Vector<uint8_t> in_attrib_data, Vector<uint8_t> in_skin_data, int in_vertex_len, Vector<uint8_t> in_index_data, int in_index_len, const AABB &in_aabb_arg, const Vector4 &in_uv_scale) const;

	const Vector2 SMALL_VEC2 = Vector2(CMP_EPSILON, CMP_EPSILON);
	const Vector3 SMALL_VEC3 = Vector3(CMP_EPSILON, CMP_EPSILON, CMP_EPSILON);

	virtual TypedArray<StringName> _global_shader_parameter_get_list() const;

protected:
	RID _make_test_cube();
	void _free_internal_rids();
	RID test_texture;
	RID white_texture;
	RID test_material;

	Error _surface_set_data(Array in_arrays, uint64_t in_format_arg, uint32_t *in_offsets, uint32_t in_vertex_stride, uint32_t in_normal_stride, uint32_t in_attrib_stride, uint32_t in_skin_stride, Vector<uint8_t> &out_vertex_array, Vector<uint8_t> &out_attrib_array, Vector<uint8_t> &out_skin_array, int in_vertex_array_len, Vector<uint8_t> &out_index_array, int in_index_array_len, AABB &out_aabb, Vector<AABB> &out_bone_aabb, Vector4 &out_uv_scale);

	static RenderingSystem *(*create_func)();
	static void register_members();

public:
	static RenderingSystem *get_singleton();
	static RenderingSystem *create();

	/* TEXTURE API */

	virtual RID texture_2d_create(const Ref<Image> &in_image_arg) = 0;
	virtual RID texture_2d_layered_create(const Vector<Ref<Image>> &in_layers, RenderingSystemEnums::TextureLayeredType in_layered_type) = 0;
	virtual RID texture_3d_create(Image::Format, int in_width_arg, int in_height_arg, int in_depth, bool in_mipmaps, const Vector<Ref<Image>> &in_data_arg) = 0; //all slices, then all the mipmaps, must be coherent
	virtual RID texture_external_create(int in_width_arg, int in_height_arg, uint64_t in_external_buffer = 0) = 0;
	virtual RID texture_proxy_create(RID in_base) = 0;
	virtual RID texture_drawable_create(int in_width_arg, int in_height_arg, RenderingSystemEnums::TextureDrawableFormat in_format_arg, const Color &in_color = Color(1, 1, 1, 1), bool in_with_mipmaps = false) = 0;

	virtual RID texture_create_from_native_handle(RenderingSystemEnums::TextureType in_type_arg, Image::Format in_format_arg, uint64_t in_native_handle, int in_width_arg, int in_height_arg, int in_depth, int in_layers = 1, RenderingSystemEnums::TextureLayeredType in_layered_type = RenderingSystemEnums::TEXTURE_LAYERED_2D_ARRAY) = 0;

	virtual void texture_2d_update(RID in_texture, const Ref<Image> &in_image_arg, int in_layer = 0) = 0;
	virtual void texture_3d_update(RID in_texture, const Vector<Ref<Image>> &in_data_arg) = 0;
	virtual void texture_external_update(RID in_texture, int in_width_arg, int in_height_arg, uint64_t in_external_buffer = 0) = 0;
	virtual void texture_proxy_update(RID in_texture, RID in_proxy_to) = 0;

	virtual void texture_drawable_blit_rect(const TypedArray<RID> &in_textures, const Rect2i &in_rect_arg, RID in_material, const Color &in_modulate, const TypedArray<RID> &in_source_textures, int in_to_mipmap = 0) = 0;

	// These two APIs can be used together or in combination with the others.
	virtual RID texture_2d_placeholder_create() = 0;
	virtual RID texture_2d_layered_placeholder_create(RenderingSystemEnums::TextureLayeredType in_layered_type) = 0;
	virtual RID texture_3d_placeholder_create() = 0;

	virtual Ref<Image> texture_2d_get(RID in_texture) const = 0;
	virtual Ref<Image> texture_2d_layer_get(RID in_texture, int in_layer) const = 0;
	virtual Vector<Ref<Image>> texture_3d_get(RID in_texture) const = 0;

	virtual void texture_replace(RID in_texture, RID in_by_texture) = 0;
	virtual void texture_replace_compatible(RID in_texture, RID in_by_texture) = 0;
	virtual void texture_set_size_override(RID in_texture, int in_width_arg, int in_height_arg) = 0;

	virtual void texture_set_path(RID in_texture, const String &in_path) = 0;
	virtual String texture_get_path(RID in_texture) const = 0;

	virtual void texture_drawable_generate_mipmaps(RID in_texture) = 0; // Update mipmaps if modified
	virtual RID texture_drawable_get_default_material() const = 0; // To use with simplified functions in DrawableTexture2D

	virtual Image::Format texture_get_format(RID in_texture) const = 0;

	virtual void texture_set_detect_3d_callback(RID in_texture, RenderingSystemTypes::TextureDetectCallback in_callback, void *in_userdata) = 0;
	virtual void texture_set_detect_normal_callback(RID in_texture, RenderingSystemTypes::TextureDetectCallback in_callback, void *in_userdata) = 0;
	virtual void texture_set_detect_roughness_callback(RID in_texture, RenderingSystemTypes::TextureDetectRoughnessCallback in_callback, void *in_userdata) = 0;

	virtual void texture_debug_usage(List<RenderingSystemTypes::TextureInfo> *out_info_arg) = 0;

	virtual void texture_2d_attach_streaming_state(RID in_texture, RID in_streaming_state) = 0;

	Array _texture_debug_usage_bind();

	virtual void texture_set_force_redraw_if_visible(RID in_texture, bool in_enable) = 0;

	virtual RID texture_rd_create(const RID &in_rd_texture, const RenderingSystemEnums::TextureLayeredType in_layer_type = RenderingSystemEnums::TEXTURE_LAYERED_2D_ARRAY) = 0;
	virtual RID texture_get_rd_texture(RID in_texture, bool in_srgb = false) const = 0;
	virtual uint64_t texture_get_native_handle(RID in_texture, bool in_srgb = false) const = 0;

	/* SHADER API */

	virtual RID shader_create() = 0;
	virtual RID shader_create_from_code(const String &in_code_arg, const String &in_path_hint = String()) = 0;

	virtual void shader_set_code(RID in_shader, const String &in_code_arg) = 0;
	virtual void shader_set_path_hint(RID in_shader, const String &in_path) = 0;
	virtual String shader_get_code(RID in_shader) const = 0;
	virtual void get_shader_parameter_list(RID in_shader, List<PropertyInfo> *in_param_list) const = 0;
	virtual Variant shader_get_parameter_default(RID in_shader, const StringName &in_param) const = 0;

	virtual void shader_set_default_texture_parameter(RID in_shader, const StringName &in_name_arg, RID in_texture, int in_index = 0) = 0;
	virtual RID shader_get_default_texture_parameter(RID in_shader, const StringName &in_name_arg, int in_index = 0) const = 0;

	virtual RenderingSystemTypes::ShaderNativeSourceCode shader_get_native_source_code(RID in_shader) const = 0;

	/* COMMON MATERIAL API */

	virtual RID material_create() = 0;
	virtual RID material_create_from_shader(RID in_next_pass, int in_render_priority, RID in_shader) = 0;

	virtual void material_set_shader(RID in_shader_material, RID in_shader) = 0;

	virtual void material_set_param(RID in_material, const StringName &in_param, const Variant &in_value) = 0;
	virtual Variant material_get_param(RID in_material, const StringName &in_param) const = 0;

	virtual void material_set_render_priority(RID in_material, int priority) = 0;

	virtual void material_set_next_pass(RID in_material, RID in_next_material) = 0;

	virtual void material_set_use_debanding(bool in_enable) = 0;

	/* MESH API */

	virtual RID mesh_create_from_surfaces(const Vector<RenderingSystemTypes::SurfaceData> &in_surfaces, int in_blend_shape_count = 0) = 0;
	virtual RID mesh_create() = 0;

	virtual void mesh_set_blend_shape_count(RID in_mesh, int in_blend_shape_count) = 0;

	virtual uint32_t mesh_surface_get_format_offset(BitField<RenderingSystemEnums::ArrayFormat> in_format_arg, int in_vertex_len, int in_array_index_arg) const;
	virtual uint32_t mesh_surface_get_format_vertex_stride(BitField<RenderingSystemEnums::ArrayFormat> in_format_arg, int in_vertex_len) const;
	virtual uint32_t mesh_surface_get_format_normal_tangent_stride(BitField<RenderingSystemEnums::ArrayFormat> in_format_arg, int in_vertex_len) const;
	virtual uint32_t mesh_surface_get_format_attribute_stride(BitField<RenderingSystemEnums::ArrayFormat> in_format_arg, int in_vertex_len) const;
	virtual uint32_t mesh_surface_get_format_skin_stride(BitField<RenderingSystemEnums::ArrayFormat> in_format_arg, int in_vertex_len) const;
	virtual uint32_t mesh_surface_get_format_index_stride(BitField<RenderingSystemEnums::ArrayFormat> in_format_arg, int in_vertex_len) const;

	/// Returns stride
	virtual void mesh_surface_make_offsets_from_format(uint64_t in_format_arg, int in_vertex_len, int in_index_len, uint32_t *out_offsets_arg, uint32_t &out_vertex_element_size, uint32_t &out_normal_element_size, uint32_t &out_attrib_element_size, uint32_t &out_skin_element_size) const;
	virtual Error mesh_create_surface_data_from_arrays(RenderingSystemTypes::SurfaceData *out_surface_data, RenderingSystemEnums::PrimitiveType in_primitive, const Array &in_arrays, const Array &in_blend_shapes = Array(), const Dictionary &in_lods = Dictionary(), uint64_t in_compress_format = 0);
	Array mesh_create_arrays_from_surface_data(const RenderingSystemTypes::SurfaceData &in_data_arg) const;
	Array mesh_surface_get_arrays(RID in_mesh, int in_surface) const;
	TypedArray<Array> mesh_surface_get_blend_shape_arrays(RID in_mesh, int in_surface) const;
	Dictionary mesh_surface_get_lods(RID in_mesh, int in_surface) const;

	virtual void mesh_add_surface_from_arrays(RID in_mesh, RenderingSystemEnums::PrimitiveType in_primitive, const Array &in_arrays, const Array &in_blend_shapes = Array(), const Dictionary &in_lods = Dictionary(), BitField<RenderingSystemEnums::ArrayFormat> in_compress_format = 0);
	virtual void mesh_add_surface(RID in_mesh, const RenderingSystemTypes::SurfaceData &in_surface) = 0;

	virtual int mesh_get_blend_shape_count(RID in_mesh) const = 0;

	virtual void mesh_set_blend_shape_mode(RID in_mesh, RenderingSystemEnums::BlendShapeMode in_mode) = 0;
	virtual RenderingSystemEnums::BlendShapeMode mesh_get_blend_shape_mode(RID in_mesh) const = 0;

	virtual void mesh_surface_update_vertex_region(RID in_mesh, int in_surface, int in_offset_arg, const Vector<uint8_t> &in_data_arg) = 0;
	virtual void mesh_surface_update_attribute_region(RID in_mesh, int in_surface, int in_offset_arg, const Vector<uint8_t> &in_data_arg) = 0;
	virtual void mesh_surface_update_skin_region(RID in_mesh, int in_surface, int in_offset_arg, const Vector<uint8_t> &in_data_arg) = 0;
	virtual void mesh_surface_update_index_region(RID in_mesh, int in_surface, int in_offset_arg, const Vector<uint8_t> &in_data_arg) = 0;

	virtual void mesh_surface_set_material(RID in_mesh, int in_surface, RID in_material) = 0;
	virtual RID mesh_surface_get_material(RID in_mesh, int in_surface) const = 0;

	virtual RenderingSystemTypes::SurfaceData mesh_get_surface(RID in_mesh, int in_surface) const = 0;

	virtual int mesh_get_surface_count(RID in_mesh) const = 0;

	virtual void mesh_set_custom_aabb(RID in_mesh, const AABB &in_aabb_arg) = 0;
	virtual AABB mesh_get_custom_aabb(RID in_mesh) const = 0;

	virtual void mesh_set_path(RID in_mesh, const String &in_path) = 0;
	virtual String mesh_get_path(RID in_mesh) const = 0;

	virtual void mesh_set_shadow_mesh(RID in_mesh, RID in_shadow_mesh) = 0;

	virtual void mesh_surface_remove(RID in_mesh, int in_surface) = 0;
	virtual void mesh_clear(RID in_mesh) = 0;

	virtual RID mesh_surface_get_vertex_buffer_rd_rid(RID in_mesh, int in_surface) const = 0;
	virtual RID mesh_surface_get_attribute_buffer_rd_rid(RID in_mesh, int in_surface) const = 0;
	virtual RID mesh_surface_get_skin_buffer_rd_rid(RID in_mesh, int in_surface) const = 0;
	virtual RID mesh_surface_get_index_buffer_rd_rid(RID in_mesh, int in_surface) const = 0;

	virtual void mesh_debug_usage(List<RenderingSystemTypes::MeshInfo> *out_info_arg) = 0;

	/* MULTIMESH API */

	virtual RID multimesh_create() = 0;

protected:
public:
	virtual void multimesh_allocate_data(RID in_multimesh, int in_instances, RenderingSystemEnums::MultimeshTransformFormat in_transform_format, bool in_use_colors = false, bool in_use_custom_data = false, bool in_use_indirect = false) = 0;
	virtual int multimesh_get_instance_count(RID in_multimesh) const = 0;

	virtual void multimesh_set_mesh(RID in_multimesh, RID in_mesh) = 0;
	virtual void multimesh_instance_set_transform(RID in_multimesh, int in_index, const Transform3D &in_transform) = 0;
	virtual void multimesh_instance_set_transform_2d(RID in_multimesh, int in_index, const Transform2D &in_transform) = 0;
	virtual void multimesh_instance_set_color(RID in_multimesh, int in_index, const Color &in_color) = 0;
	virtual void multimesh_instance_set_custom_data(RID in_multimesh, int in_index, const Color &in_color) = 0;

	virtual RID multimesh_get_mesh(RID in_multimesh) const = 0;
	virtual AABB multimesh_get_aabb(RID in_multimesh) const = 0;

	virtual void multimesh_set_custom_aabb(RID in_mesh, const AABB &in_aabb_arg) = 0;
	virtual AABB multimesh_get_custom_aabb(RID in_mesh) const = 0;

	virtual Transform3D multimesh_instance_get_transform(RID in_multimesh, int in_index) const = 0;
	virtual Transform2D multimesh_instance_get_transform_2d(RID in_multimesh, int in_index) const = 0;
	virtual Color multimesh_instance_get_color(RID in_multimesh, int in_index) const = 0;
	virtual Color multimesh_instance_get_custom_data(RID in_multimesh, int in_index) const = 0;

	virtual void multimesh_set_buffer(RID in_multimesh, const Vector<float> &in_buffer_arg) = 0;
	virtual RID multimesh_get_command_buffer_rd_rid(RID in_multimesh) const = 0;
	virtual RID multimesh_get_buffer_rd_rid(RID in_multimesh) const = 0;
	virtual Vector<float> multimesh_get_buffer(RID in_multimesh) const = 0;

	// Interpolation.
	virtual void multimesh_set_buffer_interpolated(RID in_multimesh, const Vector<float> &in_buffer_curr, const Vector<float> &in_buffer_prev) = 0;
	virtual void multimesh_set_physics_interpolated(RID in_multimesh, bool in_interpolated) = 0;
	virtual void multimesh_set_physics_interpolation_quality(RID in_multimesh, RenderingSystemEnums::MultimeshPhysicsInterpolationQuality in_quality) = 0;
	virtual void multimesh_instance_reset_physics_interpolation(RID in_multimesh, int in_index) = 0;
	virtual void multimesh_instances_reset_physics_interpolation(RID in_multimesh) = 0;

	virtual void multimesh_set_visible_instances(RID in_multimesh, int in_visible) = 0;
	virtual int multimesh_get_visible_instances(RID in_multimesh) const = 0;

	/* SKELETON API */

	virtual RID skeleton_create() = 0;
	virtual void skeleton_allocate_data(RID in_skeleton, int in_bones, bool in_2d_skeleton = false) = 0;
	virtual int skeleton_get_bone_count(RID in_skeleton) const = 0;
	virtual void skeleton_bone_set_transform(RID in_skeleton, int in_bone, const Transform3D &in_transform) = 0;
	virtual Transform3D skeleton_bone_get_transform(RID in_skeleton, int in_bone) const = 0;
	virtual void skeleton_bone_set_transform_2d(RID in_skeleton, int in_bone, const Transform2D &in_transform) = 0;
	virtual Transform2D skeleton_bone_get_transform_2d(RID in_skeleton, int in_bone) const = 0;
	virtual void skeleton_set_base_transform_2d(RID in_skeleton, const Transform2D &in_base_transform) = 0;

	/* LIGHT API */

	virtual RID directional_light_create() = 0;
	virtual RID omni_light_create() = 0;
	virtual RID spot_light_create() = 0;
	virtual RID area_light_create() = 0;

	virtual void light_set_color(RID in_light, const Color &in_color) = 0;
	virtual void light_set_param(RID in_light, RenderingSystemEnums::LightParam in_param, float in_value) = 0;
	virtual void light_set_shadow(RID in_light, bool in_enabled) = 0;
	virtual void light_set_projector(RID in_light, RID in_texture) = 0;
	virtual void light_set_negative(RID in_light, bool in_enable) = 0;
	virtual void light_set_cull_mask(RID in_light, uint32_t in_mask_arg) = 0;
	virtual void light_set_distance_fade(RID in_light, bool in_enabled, float in_begin, float in_shadow, float in_length_arg) = 0;
	virtual void light_set_reverse_cull_face_mode(RID in_light, bool in_enabled) = 0;
	virtual void light_set_shadow_caster_mask(RID in_light, uint32_t in_caster_mask) = 0;
	virtual void light_set_allow_contact_shadows(RID in_light, bool in_enable) = 0;

	virtual void light_set_bake_mode(RID in_light, RenderingSystemEnums::LightBakeMode in_bake_mode) = 0;
	virtual void light_set_max_sdfgi_cascade(RID in_light, uint32_t in_cascade) = 0;

	// Omni light

	virtual void light_omni_set_shadow_mode(RID in_light, RenderingSystemEnums::LightOmniShadowMode in_mode) = 0;

	// Directional light

	virtual void light_directional_set_shadow_mode(RID in_light, RenderingSystemEnums::LightDirectionalShadowMode in_mode) = 0;
	virtual void light_directional_set_blend_splits(RID in_light, bool in_enable) = 0;
	virtual void light_directional_set_sky_mode(RID in_light, RenderingSystemEnums::LightDirectionalSkyMode in_mode) = 0;

	virtual void light_area_set_size(RID in_light, const Vector2 &in_size_arg) = 0;
	virtual void light_area_set_normalize_energy(RID in_light, bool in_enabled) = 0;
	virtual void light_area_set_texture(RID in_light, RID texture) = 0;

	// Shadow atlas

	virtual RID shadow_atlas_create() = 0;
	virtual void shadow_atlas_set_size(RID in_atlas, int in_size_arg, bool in_use_16_bits = true) = 0;
	virtual void shadow_atlas_set_quadrant_subdivision(RID in_atlas, int in_quadrant, int in_subdivision) = 0;

	virtual void directional_shadow_atlas_set_size(int in_size_arg, bool in_16_bits = true) = 0;

	virtual void positional_soft_shadow_filter_set_quality(RenderingSystemEnums::ShadowQuality in_quality) = 0;
	virtual void directional_soft_shadow_filter_set_quality(RenderingSystemEnums::ShadowQuality in_quality) = 0;

	virtual void light_projectors_set_filter(RenderingSystemEnums::LightProjectorFilter in_filter) = 0;

	/* REFLECTION PROBE API */

	virtual RID reflection_probe_create() = 0;

	virtual void reflection_probe_set_update_mode(RID in_probe, RenderingSystemEnums::ReflectionProbeUpdateMode in_mode) = 0;
	virtual void reflection_probe_set_intensity(RID in_probe, float in_intensity) = 0;
	virtual void reflection_probe_set_blend_distance(RID in_probe, float in_blend_distance) = 0;

	virtual void reflection_probe_set_ambient_mode(RID in_probe, RenderingSystemEnums::ReflectionProbeAmbientMode in_mode) = 0;
	virtual void reflection_probe_set_ambient_color(RID in_probe, const Color &in_color) = 0;
	virtual void reflection_probe_set_ambient_energy(RID in_probe, float in_energy) = 0;
	virtual void reflection_probe_set_max_distance(RID in_probe, float in_distance) = 0;
	virtual void reflection_probe_set_size(RID in_probe, const Vector3 &in_size_arg) = 0;
	virtual void reflection_probe_set_origin_offset(RID in_probe, const Vector3 &in_offset_arg) = 0;
	virtual void reflection_probe_set_as_interior(RID in_probe, bool in_enable) = 0;
	virtual void reflection_probe_set_enable_box_projection(RID in_probe, bool in_enable) = 0;
	virtual void reflection_probe_set_enable_shadows(RID in_probe, bool in_enable) = 0;
	virtual void reflection_probe_set_cull_mask(RID in_probe, uint32_t in_layers) = 0;
	virtual void reflection_probe_set_reflection_mask(RID in_probe, uint32_t in_layers) = 0;
	virtual void reflection_probe_set_mesh_lod_threshold(RID in_probe, float in_pixels) = 0;

	/* DECAL API */

	virtual RID decal_create() = 0;
	virtual void decal_set_size(RID in_decal, const Vector3 &in_size_arg) = 0;
	virtual void decal_set_texture(RID in_decal, RenderingSystemEnums::DecalTexture in_type_arg, RID in_texture) = 0;
	virtual void decal_set_emission_energy(RID in_decal, float in_energy) = 0;
	virtual void decal_set_albedo_mix(RID in_decal, float in_mix) = 0;
	virtual void decal_set_modulate(RID in_decal, const Color &in_modulate) = 0;
	virtual void decal_set_cull_mask(RID in_decal, uint32_t in_layers) = 0;
	virtual void decal_set_distance_fade(RID in_decal, bool in_enabled, float in_begin, float in_length_arg) = 0;
	virtual void decal_set_fade(RID in_decal, float in_above, float in_below) = 0;
	virtual void decal_set_normal_fade(RID in_decal, float in_fade) = 0;

	virtual void decals_set_filter(RenderingSystemEnums::DecalFilter in_quality) = 0;

	/* VOXEL GI API */

	virtual RID voxel_gi_create() = 0;

	virtual void voxel_gi_allocate_data(RID in_voxel_gi, const Transform3D &in_to_cell_xform, const AABB &in_aabb_arg, const Vector3i &in_octree_size, const Vector<uint8_t> &in_octree_cells, const Vector<uint8_t> &in_data_cells, const Vector<uint8_t> &in_distance_field, const Vector<int> &in_level_counts) = 0;

	virtual AABB voxel_gi_get_bounds(RID in_voxel_gi) const = 0;
	virtual Vector3i voxel_gi_get_octree_size(RID in_voxel_gi) const = 0;
	virtual Vector<uint8_t> voxel_gi_get_octree_cells(RID in_voxel_gi) const = 0;
	virtual Vector<uint8_t> voxel_gi_get_data_cells(RID in_voxel_gi) const = 0;
	virtual Vector<uint8_t> voxel_gi_get_distance_field(RID in_voxel_gi) const = 0;
	virtual Vector<int> voxel_gi_get_level_counts(RID in_voxel_gi) const = 0;
	virtual Transform3D voxel_gi_get_to_cell_xform(RID in_voxel_gi) const = 0;

	virtual void voxel_gi_set_dynamic_range(RID in_voxel_gi, float in_range_arg) = 0;
	virtual void voxel_gi_set_propagation(RID in_voxel_gi, float in_range_arg) = 0;
	virtual void voxel_gi_set_energy(RID in_voxel_gi, float in_energy) = 0;
	virtual void voxel_gi_set_baked_exposure_normalization(RID in_voxel_gi, float in_baked_exposure) = 0;
	virtual void voxel_gi_set_bias(RID in_voxel_gi, float in_bias) = 0;
	virtual void voxel_gi_set_normal_bias(RID in_voxel_gi, float in_range_arg) = 0;
	virtual void voxel_gi_set_interior(RID in_voxel_gi, bool in_enable) = 0;
	virtual void voxel_gi_set_use_two_bounces(RID in_voxel_gi, bool in_enable) = 0;

	virtual void voxel_gi_set_quality(RenderingSystemEnums::VoxelGIQuality) = 0;

	virtual void sdfgi_reset() = 0;

	/* LIGHTMAP API */

	virtual RID lightmap_create() = 0;

	virtual void lightmap_set_textures(RID in_lightmap, RID in_light, bool in_uses_spherical_haromics) = 0;
	virtual void lightmap_set_probe_bounds(RID in_lightmap, const AABB &in_bounds_arg) = 0;
	virtual void lightmap_set_probe_interior(RID in_lightmap, bool in_interior) = 0;
	virtual void lightmap_set_probe_capture_data(RID in_lightmap, const PackedVector3Array &in_points_arg, const PackedColorArray &in_point_sh, const PackedInt32Array &in_tetrahedra, const PackedInt32Array &in_bsp_tree) = 0;
	virtual void lightmap_set_baked_exposure_normalization(RID in_lightmap, float in_exposure) = 0;
	virtual PackedVector3Array lightmap_get_probe_capture_points(RID in_lightmap) const = 0;
	virtual PackedColorArray lightmap_get_probe_capture_sh(RID in_lightmap) const = 0;
	virtual PackedInt32Array lightmap_get_probe_capture_tetrahedra(RID in_lightmap) const = 0;
	virtual PackedInt32Array lightmap_get_probe_capture_bsp_tree(RID in_lightmap) const = 0;

	virtual void lightmap_set_probe_capture_update_speed(float in_speed) = 0;
	virtual void lightmaps_set_bicubic_filter(bool in_enable) = 0;

	virtual void lightmap_set_shadowmask_textures(RID in_lightmap, RID in_shadow) = 0;
	virtual RenderingSystemEnums::ShadowmaskMode lightmap_get_shadowmask_mode(RID in_lightmap) = 0;
	virtual void lightmap_set_shadowmask_mode(RID in_lightmap, RenderingSystemEnums::ShadowmaskMode in_mode) = 0;
	virtual float lightmap_get_specular_intensity(RID in_lightmap) = 0;
	virtual void lightmap_set_specular_intensity(RID in_lightmap, float in_intensity) = 0;

	/* PARTICLES API */

	virtual RID particles_create() = 0;
	virtual void particles_set_mode(RID in_particles, RenderingSystemEnums::ParticlesMode in_mode) = 0;

	virtual void particles_set_emitting(RID in_particles, bool in_enable) = 0;
	virtual bool particles_get_emitting(RID in_particles) = 0;
	virtual void particles_set_amount(RID in_particles, int in_amount) = 0;
	virtual void particles_set_amount_ratio(RID in_particles, float in_amount_ratio) = 0;
	virtual void particles_set_lifetime(RID in_particles, double in_lifetime) = 0;
	virtual void particles_set_one_shot(RID in_particles, bool in_one_shot) = 0;
	virtual void particles_set_pre_process_time(RID in_particles, double in_time) = 0;
	virtual void particles_request_process_time(RID in_particles, real_t in_request_process_time, real_t in_request_process_time_residual = 0.0) = 0;
	virtual void particles_set_explosiveness_ratio(RID in_particles, float in_ratio) = 0;
	virtual void particles_set_randomness_ratio(RID in_particles, float in_ratio) = 0;
	virtual void particles_set_custom_aabb(RID in_particles, const AABB &in_aabb_arg) = 0;
	virtual void particles_set_speed_scale(RID in_particles, double in_scale) = 0;
	virtual void particles_set_use_local_coordinates(RID in_particles, bool in_enable) = 0;
	virtual void particles_set_process_material(RID in_particles, RID in_material) = 0;
	virtual void particles_set_fixed_fps(RID in_particles, int in_fps) = 0;
	virtual void particles_set_interpolate(RID in_particles, bool in_enable) = 0;
	virtual void particles_set_fractional_delta(RID in_particles, bool in_enable) = 0;
	virtual void particles_set_collision_base_size(RID in_particles, float in_size_arg) = 0;
	virtual void particles_set_seed(RID in_particles, uint32_t in_seed) = 0;

	virtual void particles_set_transform_align(RID in_particles, RenderingSystemEnums::ParticlesTransformAlign in_transform_align) = 0;
	virtual void particles_set_transform_align_channel_filter(RID in_particles, RenderingSystemEnums::ParticlesTransformAlignCustomSrc in_transform_align_channel_filter) = 0;
	virtual void particles_set_transform_align_axis(RID in_particles, RenderingSystemEnums::ParticlesTransformAlignAxis in_rotation_axis) = 0;

	virtual void particles_set_trails(RID in_particles, bool in_enable, float in_length_sec) = 0;
	virtual void particles_set_trail_bind_poses(RID in_particles, const Vector<Transform3D> &in_bind_poses) = 0;

	virtual bool particles_is_inactive(RID in_particles) = 0;
	virtual void particles_request_process(RID in_particles) = 0;
	virtual void particles_restart(RID in_particles) = 0;

	virtual void particles_set_subemitter(RID in_particles, RID in_subemitter_particles) = 0;

	virtual void particles_emit(RID in_particles, const Transform3D &in_transform, const Vector3 &in_velocity, const Color &in_color, const Color &in_custom, uint32_t in_emit_flags) = 0;

	virtual void particles_set_draw_order(RID in_particles, RenderingSystemEnums::ParticlesDrawOrder in_order_arg) = 0;

	virtual void particles_set_draw_passes(RID in_particles, int in_count) = 0;
	virtual void particles_set_draw_pass_mesh(RID in_particles, int in_pass, RID in_mesh) = 0;

	virtual AABB particles_get_current_aabb(RID in_particles) = 0;

	virtual void particles_set_emission_transform(RID in_particles, const Transform3D &in_transform) = 0; // This is only used for 2D, in 3D it's automatic.
	virtual void particles_set_emitter_velocity(RID in_particles, const Vector3 &in_velocity) = 0;
	virtual void particles_set_interp_to_end(RID in_particles, float in_interp) = 0;

	/* PARTICLES COLLISION API */

	virtual RID particles_collision_create() = 0;

	virtual void particles_collision_set_collision_type(RID in_particles_collision, RenderingSystemEnums::ParticlesCollisionType in_type_arg) = 0;
	virtual void particles_collision_set_cull_mask(RID in_particles_collision, uint32_t in_cull_mask) = 0;
	virtual void particles_collision_set_sphere_radius(RID in_particles_collision, real_t in_radius) = 0; // For spheres.
	virtual void particles_collision_set_box_extents(RID in_particles_collision, const Vector3 &in_extents) = 0; // For non-spheres.
	virtual void particles_collision_set_attractor_strength(RID in_particles_collision, real_t in_strength) = 0;
	virtual void particles_collision_set_attractor_directionality(RID in_particles_collision, real_t in_directionality) = 0;
	virtual void particles_collision_set_attractor_attenuation(RID in_particles_collision, real_t in_curve) = 0;
	virtual void particles_collision_set_field_texture(RID in_particles_collision, RID in_texture) = 0; // For SDF and vector field, heightfield is dynamic.

	virtual void particles_collision_height_field_update(RID in_particles_collision) = 0; // For SDF and vector field.

	virtual void particles_collision_set_height_field_resolution(RID in_particles_collision, RenderingSystemEnums::ParticlesCollisionHeightfieldResolution in_resolution) = 0; // For SDF and vector field.
	virtual void particles_collision_set_height_field_mask(RID in_particles_collision, uint32_t in_heightfield_mask) = 0;

	/* FOG VOLUME API */

	virtual RID fog_volume_create() = 0;

	virtual void fog_volume_set_shape(RID in_fog_volume, RenderingSystemEnums::FogVolumeShape in_shape) = 0;
	virtual void fog_volume_set_size(RID in_fog_volume, const Vector3 &in_size_arg) = 0;
	virtual void fog_volume_set_material(RID in_fog_volume, RID in_material) = 0;

	/* VISIBILITY NOTIFIER API */

	virtual RID visibility_notifier_create() = 0;
	virtual void visibility_notifier_set_aabb(RID in_notifier, const AABB &in_aabb_arg) = 0;
	virtual void visibility_notifier_set_callbacks(RID in_notifier, const Callable &in_enter_callbable, const Callable &in_exit_callable) = 0;

	/* OCCLUDER API */

	virtual RID occluder_create() = 0;
	virtual void occluder_set_mesh(RID in_occluder, const PackedVector3Array &in_vertices, const PackedInt32Array &in_indices_arg) = 0;

	/* CAMERA API */

	virtual RID camera_create() = 0;
	virtual void camera_set_perspective(RID in_camera, float in_fovy_degrees, float in_z_near, float in_z_far) = 0;
	virtual void camera_set_orthogonal(RID in_camera, float in_size_arg, float in_z_near, float in_z_far) = 0;
	virtual void camera_set_frustum(RID in_camera, float in_size_arg, Vector2 in_offset_arg, float in_z_near, float in_z_far) = 0;
	virtual void camera_set_xr_projections(RID in_camera, TypedArray<Projection> in_projections, TypedArray<Transform3D> in_offsets = TypedArray<Transform3D>()) = 0;
	virtual void camera_set_transform(RID in_camera, const Transform3D &in_transform) = 0;
	virtual void camera_set_cull_mask(RID in_camera, uint32_t in_layers) = 0;
	virtual void camera_set_environment(RID in_camera, RID in_env) = 0;
	virtual void camera_set_camera_attributes(RID in_camera, RID in_camera_attributes) = 0;
	virtual void camera_set_compositor(RID in_camera, RID in_compositor) = 0;
	virtual void camera_set_use_vertical_aspect(RID in_camera, bool in_enable) = 0;

	/* VIEWPORT API */

	virtual RID viewport_create() = 0;

#ifndef XR_DISABLED
	virtual void viewport_set_use_xr(RID in_viewport, bool in_use_xr) = 0;
#endif // !XR_DISABLED

	virtual void viewport_set_size(RID in_viewport, int in_width_arg, int in_height_arg, int in_view_count = 1) = 0;
	virtual void viewport_set_active(RID in_viewport, bool in_active) = 0;
	virtual void viewport_set_parent_viewport(RID in_viewport, RID in_parent_viewport) = 0;
	virtual void viewport_set_canvas_cull_mask(RID in_viewport, uint32_t in_canvas_cull_mask) = 0;

	virtual void viewport_attach_to_screen(RID in_viewport, const Rect2 &in_rect_arg = Rect2(), DisplaySystemEnums::WindowID in_screen = DisplaySystemEnums::MAIN_WINDOW_ID) = 0;
	virtual void viewport_set_render_direct_to_screen(RID in_viewport, bool in_enable) = 0;

	virtual void viewport_set_scaling_3d_mode(RID in_viewport, RenderingSystemEnums::ViewportScaling3DMode in_scaling_3d_mode) = 0;
	virtual void viewport_set_scaling_3d_scale(RID in_viewport, float in_scaling_3d_scale) = 0;
	virtual void viewport_set_dynamic_resolution(RID in_viewport, int in_target_fps, float in_min_scale) = 0;
	virtual void viewport_set_fsr_sharpness(RID in_viewport, float in_fsr_sharpness) = 0;
	virtual void viewport_set_texture_mipmap_bias(RID in_viewport, float in_texture_mipmap_bias) = 0;
	virtual void viewport_set_anisotropic_filtering_level(RID in_viewport, RenderingSystemEnums::ViewportAnisotropicFiltering in_anisotropic_filtering_level) = 0;

	virtual void viewport_set_update_mode(RID in_viewport, RenderingSystemEnums::ViewportUpdateMode in_mode) = 0;
	virtual RenderingSystemEnums::ViewportUpdateMode viewport_get_update_mode(RID in_viewport) const = 0;

	virtual void viewport_set_clear_mode(RID in_viewport, RenderingSystemEnums::ViewportClearMode in_clear_mode) = 0;

	virtual RID viewport_get_render_target(RID in_viewport) const = 0;
	virtual RID viewport_get_texture(RID in_viewport) const = 0;

	virtual void viewport_set_environment_mode(RID in_viewport, RenderingSystemEnums::ViewportEnvironmentMode in_mode) = 0;
	virtual void viewport_set_disable_spatial(RID in_viewport, bool in_disable) = 0;
	virtual void viewport_set_disable_planar(RID in_viewport, bool in_disable) = 0;

	virtual void viewport_attach_camera(RID in_viewport, RID in_camera) = 0;
	virtual void viewport_set_scenario(RID in_viewport, RID in_scenario) = 0;
	virtual void viewport_attach_canvas(RID in_viewport, RID in_canvas) = 0;
	virtual void viewport_remove_canvas(RID in_viewport, RID in_canvas) = 0;
	virtual void viewport_set_canvas_transform(RID in_viewport, RID in_canvas, const Transform2D &in_offset_arg) = 0;
	virtual void viewport_set_transparent_background(RID in_viewport, bool in_enabled) = 0;
	virtual void viewport_set_use_hdr_2d(RID in_viewport, bool in_use_hdr) = 0;
	virtual bool viewport_is_using_hdr_2d(RID in_viewport) const = 0;
	virtual void viewport_set_snap_2d_transforms_to_pixel(RID in_viewport, bool in_enabled) = 0;
	virtual void viewport_set_snap_2d_vertices_to_pixel(RID in_viewport, bool in_enabled) = 0;

	virtual void viewport_set_default_canvas_item_texture_filter(RID in_viewport, RenderingSystemEnums::CanvasItemTextureFilter in_filter) = 0;
	virtual void viewport_set_default_canvas_item_texture_repeat(RID in_viewport, RenderingSystemEnums::CanvasItemTextureRepeat in_repeat) = 0;

	virtual void viewport_set_global_canvas_transform(RID in_viewport, const Transform2D &in_transform) = 0;
	virtual void viewport_set_canvas_stacking(RID in_viewport, RID in_canvas, int in_layer, int in_sublayer) = 0;

	virtual void viewport_set_sdf_oversize_and_scale(RID in_viewport, RenderingSystemEnums::ViewportSDFOversize in_oversize, RenderingSystemEnums::ViewportSDFScale in_scale) = 0;

	virtual void viewport_set_positional_shadow_atlas_size(RID in_viewport, int in_size_arg, bool in_16_bits = true) = 0;
	virtual void viewport_set_positional_shadow_atlas_quadrant_subdivision(RID in_viewport, int in_quadrant, int in_subdiv) = 0;

	virtual void viewport_set_msaa_3d(RID in_viewport, RenderingSystemEnums::ViewportMSAA in_msaa) = 0;
	virtual void viewport_set_msaa_2d(RID in_viewport, RenderingSystemEnums::ViewportMSAA in_msaa) = 0;

	virtual void viewport_set_screen_space_aa(RID in_viewport, RenderingSystemEnums::ViewportScreenSpaceAA in_mode) = 0;

	virtual void viewport_set_use_taa(RID in_viewport, bool in_use_taa) = 0;

	virtual void viewport_set_use_debanding(RID in_viewport, bool in_use_debanding) = 0;

	virtual void viewport_set_force_motion_vectors(RID in_viewport, bool in_force_motion_vectors) = 0;

	virtual void viewport_set_mesh_lod_threshold(RID in_viewport, float in_pixels) = 0;

	virtual void viewport_set_use_occlusion_culling(RID in_viewport, bool in_use_occlusion_culling) = 0;
	virtual void viewport_set_occlusion_rays_per_thread(int in_rays_per_thread) = 0;

	virtual void viewport_set_occlusion_culling_build_quality(RenderingSystemEnums::ViewportOcclusionCullingBuildQuality in_quality) = 0;

	virtual int viewport_get_render_info(RID in_viewport, RenderingSystemEnums::ViewportRenderInfoType in_type_arg, RenderingSystemEnums::ViewportRenderInfo in_info) = 0;

	virtual void viewport_set_debug_draw(RID in_viewport, RenderingSystemEnums::ViewportDebugDraw in_draw) = 0;

	virtual void viewport_set_measure_render_time(RID in_viewport, bool in_enable) = 0;
	virtual double viewport_get_measured_render_time_cpu(RID in_viewport) const = 0;
	virtual double viewport_get_measured_render_time_gpu(RID in_viewport) const = 0;

	virtual RID viewport_find_from_screen_attachment(DisplaySystemEnums::WindowID in_id_arg = DisplaySystemEnums::MAIN_WINDOW_ID) const = 0;

	virtual void viewport_set_vrs_mode(RID in_viewport, RenderingSystemEnums::ViewportVRSMode in_mode) = 0;
	virtual void viewport_set_vrs_update_mode(RID in_viewport, RenderingSystemEnums::ViewportVRSUpdateMode in_mode) = 0;
	virtual void viewport_set_vrs_texture(RID in_viewport, RID in_texture) = 0;

	/* SKY API */

	virtual RID sky_create() = 0;
	virtual void sky_set_radiance_size(RID in_sky, int in_radiance_size) = 0;
	virtual void sky_set_mode(RID in_sky, RenderingSystemEnums::SkyMode in_mode) = 0;
	virtual void sky_set_material(RID in_sky, RID in_material) = 0;
	virtual Ref<Image> sky_bake_panorama(RID in_sky, float in_energy, bool in_bake_irradiance, const Size2i &in_size_arg) = 0;

	/* COMPOSITOR EFFECTS API */

	virtual RID compositor_effect_create() = 0;
	virtual void compositor_effect_set_enabled(RID in_effect, bool in_enabled) = 0;
	virtual void compositor_effect_set_callback(RID in_effect, RenderingSystemEnums::CompositorEffectCallbackType in_callback_type, const Callable &in_callback) = 0;
	virtual void compositor_effect_set_flag(RID in_effect, RenderingSystemEnums::CompositorEffectFlags p_flag, bool in_set_arg) = 0;

	/* COMPOSITOR API */

	virtual RID compositor_create() = 0;

	virtual void compositor_set_compositor_effects(RID in_compositor, const TypedArray<RID> &in_effects) = 0;

	/* ENVIRONMENT API */

	virtual RID environment_create() = 0;

	virtual void environment_set_background(RID in_env, RenderingSystemEnums::EnvironmentBG in_bg) = 0;
	virtual void environment_set_sky(RID in_env, RID in_sky) = 0;
	virtual void environment_set_sky_custom_fov(RID in_env, float in_scale) = 0;
	virtual void environment_set_sky_orientation(RID in_env, const Basis &in_orientation) = 0;
	virtual void environment_set_bg_color(RID in_env, const Color &in_color) = 0;
	virtual void environment_set_bg_energy(RID in_env, float in_multiplier, float in_exposure_value) = 0;
	virtual void environment_set_canvas_max_layer(RID in_env, int in_max_layer) = 0;
	virtual void environment_set_ambient_light(RID in_env, const Color &in_color, RenderingSystemEnums::EnvironmentAmbientSource in_ambient = RenderingSystemEnums::ENV_AMBIENT_SOURCE_BG, float in_energy = 1.0, float in_sky_contribution = 0.0, RenderingSystemEnums::EnvironmentReflectionSource in_reflection_source = RenderingSystemEnums::ENV_REFLECTION_SOURCE_BG) = 0;
	virtual void environment_set_camera_feed_id(RID in_env, int in_camera_feed_id) = 0;

	virtual void environment_set_glow(RID in_env, bool in_enable, Vector<float> in_levels, float in_intensity, float in_strength, float in_mix, float in_bloom_threshold, RenderingSystemEnums::EnvironmentGlowBlendMode in_blend_mode, float in_hdr_bleed_threshold, float in_hdr_bleed_scale, float in_hdr_luminance_cap, float in_glow_map_strength, RID in_glow_map) = 0;

	virtual void environment_glow_set_use_bicubic_upscale(bool in_enable) = 0;

	virtual void environment_set_tonemap(RID in_env, RenderingSystemEnums::EnvironmentToneMapper in_tone_mapper, float in_exposure, float in_white) = 0;
	virtual void environment_set_tonemap_agx_contrast(RID in_env, float in_agx_contrast) = 0;
	virtual void environment_set_adjustment(RID in_env, bool in_enable, float in_brightness, float in_contrast, float in_saturation, bool in_use_1d_color_correction, RID in_color_correction) = 0;

	virtual void environment_set_ssr(RID in_env, bool in_enable, int in_max_steps, float in_fade_in, float in_fade_out, float in_depth_tolerance) = 0;

	virtual void environment_set_ssr_half_size(bool in_half_size) = 0;

	virtual void environment_set_ssao(RID in_env, bool in_enable, float in_radius, float in_intensity, float in_power, float in_detail, float in_horizon, float in_sharpness, float in_light_affect, float in_ao_channel_affect) = 0;

	virtual void environment_set_ssao_quality(RenderingSystemEnums::EnvironmentSSAOQuality in_quality, bool in_half_size, float in_adaptive_target, int in_blur_passes, float in_fadeout_from, float in_fadeout_to) = 0;

	virtual void environment_set_ssil(RID in_env, bool in_enable, float in_radius, float in_intensity, float in_sharpness, float in_normal_rejection) = 0;

	virtual void environment_set_ssil_quality(RenderingSystemEnums::EnvironmentSSILQuality in_quality, bool in_half_size, float in_adaptive_target, int in_blur_passes, float in_fadeout_from, float in_fadeout_to) = 0;

	virtual void environment_set_sdfgi(RID in_env, bool in_enable, int in_cascades, float in_min_cell_size, RenderingSystemEnums::EnvironmentSDFGIYScale in_y_scale, bool in_use_occlusion, float in_bounce_feedback, bool in_read_sky, float in_energy, float in_normal_bias, float in_probe_bias) = 0;

	virtual void environment_set_sdfgi_ray_count(RenderingSystemEnums::EnvironmentSDFGIRayCount in_ray_count) = 0;

	virtual void environment_set_sdfgi_frames_to_converge(RenderingSystemEnums::EnvironmentSDFGIFramesToConverge in_frames) = 0;

	virtual void environment_set_sdfgi_frames_to_update_light(RenderingSystemEnums::EnvironmentSDFGIFramesToUpdateLight in_update) = 0;

	virtual void environment_set_fog(RID in_env, bool in_enable, const Color &in_light_color, float in_light_energy, float in_sun_scatter, float in_density, float in_height_arg, float in_height_density, float in_aerial_perspective, float in_sky_affect, RenderingSystemEnums::EnvironmentFogMode in_mode = RenderingSystemEnums::EnvironmentFogMode::ENV_FOG_MODE_EXPONENTIAL) = 0;
	virtual void environment_set_fog_depth(RID in_env, float in_curve, float in_begin, float in_end_arg) = 0;

	virtual void environment_set_volumetric_fog(RID in_env, bool in_enable, float in_density, const Color &in_albedo, const Color &in_emission, float in_emission_energy, float in_anisotropy, float in_length_arg, float in_detail_spread, float in_gi_inject, bool in_temporal_reprojection, float in_temporal_reprojection_amount, float in_ambient_inject, float in_sky_affect) = 0;
	virtual void environment_set_volumetric_fog_volume_size(int in_size_arg, int in_depth) = 0;
	virtual void environment_set_volumetric_fog_filter_active(bool in_enable) = 0;

	virtual Ref<Image> environment_bake_panorama(RID in_env, bool in_bake_irradiance, const Size2i &in_size_arg) = 0;

	virtual void screen_space_roughness_limiter_set_active(bool in_enable, float in_amount, float in_limit) = 0;

	virtual void sub_surface_scattering_set_quality(RenderingSystemEnums::SubSurfaceScatteringQuality in_quality) = 0;
	virtual void sub_surface_scattering_set_scale(float in_scale, float in_depth_scale) = 0;

	/* CAMERA ATTRIBUTES API */

	virtual RID camera_attributes_create() = 0;

	virtual void camera_attributes_set_dof_blur_quality(RenderingSystemEnums::DOFBlurQuality in_quality, bool in_use_jitter) = 0;

	virtual void camera_attributes_set_dof_blur_bokeh_shape(RenderingSystemEnums::DOFBokehShape in_shape) = 0;

	virtual void camera_attributes_set_dof_blur(RID in_camera_attributes, bool in_far_enable, float in_far_distance, float in_far_transition, bool in_near_enable, float in_near_distance, float in_near_transition, float in_amount) = 0;
	virtual void camera_attributes_set_exposure(RID in_camera_attributes, float in_multiplier, float in_exposure_normalization) = 0;
	virtual void camera_attributes_set_auto_exposure(RID in_camera_attributes, bool in_enable, float in_min_sensitivity, float in_max_sensitivity, float in_speed, float in_scale) = 0;

	/* SCENARIO API */

	virtual RID scenario_create() = 0;

	virtual void scenario_set_environment(RID in_scenario, RID in_environment) = 0;
	virtual void scenario_set_fallback_environment(RID in_scenario, RID in_environment) = 0;
	virtual void scenario_set_camera_attributes(RID in_scenario, RID in_camera_attributes) = 0;
	virtual void scenario_set_compositor(RID in_scenario, RID in_compositor) = 0;

	/* INSTANCING API */

	virtual RID instance_create2(RID in_base, RID in_scenario);

	virtual RID instance_create() = 0;

	virtual void instance_set_base(RID in_instance, RID in_base) = 0;
	virtual void instance_set_scenario(RID in_instance, RID in_scenario) = 0;
	virtual void instance_set_layer_mask(RID in_instance, uint32_t in_mask_arg) = 0;
	virtual void instance_set_pivot_data(RID in_instance, float in_sorting_offset, bool in_use_aabb_center) = 0;
	virtual void instance_set_transform(RID in_instance, const Transform3D &in_transform) = 0;
	virtual void instance_attach_object_instance_id(RID in_instance, ObjectID in_id_arg) = 0;
	virtual void instance_set_blend_shape_weight(RID in_instance, int in_shape, float in_weight) = 0;
	virtual void instance_set_surface_override_material(RID in_instance, int in_surface, RID in_material) = 0;
	virtual void instance_set_visible(RID in_instance, bool in_visible) = 0;

	virtual void instance_teleport(RID in_instance) = 0;

	virtual void instance_set_custom_aabb(RID in_instance, AABB aabb) = 0;

	virtual void instance_attach_skeleton(RID in_instance, RID in_skeleton) = 0;

	virtual void instance_set_extra_visibility_margin(RID in_instance, real_t in_margin) = 0;
	virtual void instance_set_visibility_parent(RID in_instance, RID in_parent_instance) = 0;

	virtual void instance_set_ignore_culling(RID in_instance, bool in_enabled) = 0;

	// Don't use these in a game!
	virtual Vector<ObjectID> instances_cull_aabb(const AABB &in_aabb_arg, RID in_scenario = RID()) const = 0;
	virtual Vector<ObjectID> instances_cull_ray(const Vector3 &in_from, const Vector3 &in_to, RID in_scenario = RID()) const = 0;
	virtual Vector<ObjectID> instances_cull_convex(const Vector<Plane> &in_convex, RID in_scenario = RID()) const = 0;

	PackedInt64Array _instances_cull_aabb_bind(const AABB &in_aabb_arg, RID in_scenario = RID()) const;
	PackedInt64Array _instances_cull_ray_bind(const Vector3 &in_from, const Vector3 &in_to, RID in_scenario = RID()) const;
	PackedInt64Array _instances_cull_convex_bind(const TypedArray<Plane> &in_convex, RID in_scenario = RID()) const;

	virtual void instance_geometry_set_flag(RID in_instance, RenderingSystemEnums::InstanceFlags in_flags_arg, bool in_enabled) = 0;
	virtual void instance_geometry_set_cast_shadows_setting(RID in_instance, RenderingSystemEnums::ShadowCastingSetting in_shadow_casting_setting) = 0;
	virtual void instance_geometry_set_material_override(RID in_instance, RID in_material) = 0;
	virtual void instance_geometry_set_material_overlay(RID in_instance, RID in_material) = 0;
	virtual void instance_geometry_set_visibility_range(RID in_instance, float in_min, float in_max, float in_min_margin, float in_max_margin, RenderingSystemEnums::VisibilityRangeFadeMode in_fade_mode) = 0;
	virtual void instance_geometry_set_lightmap(RID in_instance, RID in_lightmap, const Rect2 &in_lightmap_uv_scale, int in_lightmap_slice) = 0;
	virtual void instance_geometry_set_lod_bias(RID in_instance, float in_lod_bias) = 0;
	virtual void instance_geometry_set_transparency(RID in_instance, float in_transparency) = 0;

	virtual void instance_geometry_set_shader_parameter(RID in_instance, const StringName &, const Variant &in_value) = 0;
	virtual Variant instance_geometry_get_shader_parameter(RID in_instance, const StringName &) const = 0;
	virtual Variant instance_geometry_get_shader_parameter_default_value(RID in_instance, const StringName &) const = 0;
	virtual void instance_geometry_get_shader_parameter_list(RID in_instance, List<PropertyInfo> *in_parameters) const = 0;

	/* BAKE API */

	virtual TypedArray<Image> bake_render_uv2(RID in_base, const TypedArray<RID> &in_material_overrides, const Size2i &in_image_size) = 0;
	virtual PackedByteArray bake_render_area_light_atlas(const TypedArray<RID> &in_area_light_textures, const TypedArray<Rect2> &in_area_light_atlas_texture_rects, const Size2i &in_size_arg, int in_mipmaps) = 0;

	/* CANVAS API (2D) */

	virtual RID canvas_create() = 0;
	virtual void canvas_set_item_mirroring(RID in_canvas, RID in_item, const Point2 &in_mirroring) = 0;
	virtual void canvas_set_item_repeat(RID in_item, const Point2 &in_repeat_size, int in_repeat_times) = 0;
	virtual void canvas_set_modulate(RID in_canvas, const Color &in_color) = 0;
	virtual void canvas_set_parent(RID in_canvas, RID in_parent, float in_scale) = 0;

	virtual void canvas_set_disable_scale(bool in_disable) = 0;

	/* CANVAS TEXTURE API*/

	virtual RID canvas_texture_create() = 0;
	virtual void canvas_texture_set_channel(RID in_canvas_texture, RenderingSystemEnums::CanvasTextureChannel in_channel, RID in_texture) = 0;
	virtual void canvas_texture_set_shading_parameters(RID in_canvas_texture, const Color &in_base_color, float in_shininess) = 0;

	// Takes effect only for new draw commands.
	virtual void canvas_texture_set_texture_filter(RID in_canvas_texture, RenderingSystemEnums::CanvasItemTextureFilter in_filter) = 0;
	virtual void canvas_texture_set_texture_repeat(RID in_canvas_texture, RenderingSystemEnums::CanvasItemTextureRepeat in_repeat) = 0;

	/* CANVAS ITEM API */

	virtual RID canvas_item_create() = 0;
	virtual void canvas_item_set_parent(RID in_item, RID in_parent) = 0;

	virtual void canvas_item_set_default_texture_filter(RID in_item, RenderingSystemEnums::CanvasItemTextureFilter in_filter) = 0;
	virtual void canvas_item_set_default_texture_repeat(RID in_item, RenderingSystemEnums::CanvasItemTextureRepeat in_repeat) = 0;

	virtual void canvas_item_set_visible(RID in_item, bool in_visible) = 0;
	virtual void canvas_item_set_light_mask(RID in_item, int in_mask_arg) = 0;

	virtual void canvas_item_set_update_when_visible(RID in_item, bool in_update) = 0;

	virtual void canvas_item_set_transform(RID in_item, const Transform2D &in_transform) = 0;
	virtual void canvas_item_set_clip(RID in_item, bool in_clip) = 0;
	virtual void canvas_item_set_distance_field_mode(RID in_item, bool in_enable) = 0;
	virtual void canvas_item_set_custom_rect(RID in_item, bool in_custom_rect, const Rect2 &in_rect_arg = Rect2()) = 0;
	virtual void canvas_item_set_modulate(RID in_item, const Color &in_color) = 0;
	virtual void canvas_item_set_self_modulate(RID in_item, const Color &in_color) = 0;
	virtual void canvas_item_set_visibility_layer(RID in_item, uint32_t in_visibility_layer) = 0;

	virtual void canvas_item_set_draw_behind_parent(RID in_item, bool in_enable) = 0;
	virtual void canvas_item_set_use_identity_transform(RID in_item, bool in_enabled) = 0;

	virtual void canvas_item_add_line(RID in_item, const Point2 &in_from, const Point2 &in_to, const Color &in_color, float in_width_arg = -1.0, bool in_antialiased = false) = 0;
	virtual void canvas_item_add_polyline(RID in_item, const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, float in_width_arg = -1.0, bool in_antialiased = false) = 0;
	virtual void canvas_item_add_multiline(RID in_item, const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, float in_width_arg = -1.0, bool in_antialiased = false) = 0;
	virtual void canvas_item_add_rect(RID in_item, const Rect2 &in_rect_arg, const Color &in_color, bool in_antialiased = false) = 0;
	virtual void canvas_item_add_ellipse(RID in_item, const Point2 &in_pos_arg, float in_major, float in_minor, const Color &in_color, bool in_antialiased = false) = 0;
	virtual void canvas_item_add_circle(RID in_item, const Point2 &in_pos_arg, float in_radius, const Color &in_color, bool in_antialiased = false) = 0;
	virtual void canvas_item_add_texture_rect(RID in_item, const Rect2 &in_rect_arg, RID in_texture, bool in_tile = false, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false) = 0;
	virtual void canvas_item_add_texture_rect_region(RID in_item, const Rect2 &in_rect_arg, RID in_texture, const Rect2 &in_src_rect, const Color &in_modulate = Color(1, 1, 1), bool in_transpose = false, bool in_clip_uv = false) = 0;
	virtual void canvas_item_add_msdf_texture_rect_region(RID in_item, const Rect2 &in_rect_arg, RID in_texture, const Rect2 &in_src_rect, const Color &in_modulate = Color(1, 1, 1), int in_outline_size = 0, float in_px_range = 1.0, float in_scale = 1.0) = 0;
	virtual void canvas_item_add_lcd_texture_rect_region(RID in_item, const Rect2 &in_rect_arg, RID in_texture, const Rect2 &in_src_rect, const Color &in_modulate = Color(1, 1, 1)) = 0;
	virtual void canvas_item_add_nine_patch(RID in_item, const Rect2 &in_rect_arg, const Rect2 &in_source, RID in_texture, const Vector2 &in_topleft, const Vector2 &in_bottomright, RenderingSystemEnums::NinePatchAxisMode in_x_axis_mode = RenderingSystemEnums::NINE_PATCH_STRETCH, RenderingSystemEnums::NinePatchAxisMode in_y_axis_mode = RenderingSystemEnums::NINE_PATCH_STRETCH, bool in_draw_center = true, const Color &in_modulate = Color(1, 1, 1)) = 0;
	virtual void canvas_item_add_primitive(RID in_item, const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, const Vector<Point2> &in_uvs, RID in_texture) = 0;
	virtual void canvas_item_add_polygon(RID in_item, const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, const Vector<Point2> &in_uvs = Vector<Point2>(), RID in_texture = RID()) = 0;
	virtual void canvas_item_add_triangle_array(RID in_item, const Vector<int> &in_indices_arg, const Vector<Point2> &in_points_arg, const Vector<Color> &in_colors, const Vector<Point2> &in_uvs = Vector<Point2>(), const Vector<int> &in_bones = Vector<int>(), const Vector<float> &in_weights = Vector<float>(), RID in_texture = RID(), int in_count = -1) = 0;
	virtual void canvas_item_add_mesh(RID in_item, const RID &in_mesh, const Transform2D &in_transform = Transform2D(), const Color &in_modulate = Color(1, 1, 1), RID in_texture = RID()) = 0;
	virtual void canvas_item_add_multimesh(RID in_item, RID in_mesh, RID in_texture = RID()) = 0;
	virtual void canvas_item_add_particles(RID in_item, RID in_particles, RID in_texture) = 0;
	virtual void canvas_item_add_set_transform(RID in_item, const Transform2D &in_transform) = 0;
	virtual void canvas_item_add_clip_ignore(RID in_item, bool in_ignore) = 0;
	virtual void canvas_item_add_animation_slice(RID in_item, double in_animation_length, double in_slice_begin, double in_slice_end, double in_offset_arg) = 0;

	virtual void canvas_item_set_sort_children_by_y(RID in_item, bool in_enable) = 0;
	virtual void canvas_item_set_z_index(RID in_item, int in_z) = 0;
	virtual void canvas_item_set_z_as_relative_to_parent(RID in_item, bool in_enable) = 0;
	virtual void canvas_item_set_copy_to_backbuffer(RID in_item, bool in_enable, const Rect2 &in_rect_arg) = 0;

	virtual void canvas_item_attach_skeleton(RID in_item, RID in_skeleton) = 0;

	virtual void canvas_item_clear(RID in_item) = 0;
	virtual void canvas_item_set_draw_index(RID in_item, int in_index) = 0;

	virtual void canvas_item_set_material(RID in_item, RID in_material) = 0;

	virtual void canvas_item_set_use_parent_material(RID in_item, bool in_enable) = 0;

	virtual void canvas_item_set_instance_shader_parameter(RID in_item, const StringName &, const Variant &in_value) = 0;
	virtual Variant canvas_item_get_instance_shader_parameter(RID in_item, const StringName &) const = 0;
	virtual Variant canvas_item_get_instance_shader_parameter_default_value(RID in_item, const StringName &) const = 0;
	virtual void canvas_item_get_instance_shader_parameter_list(RID in_item, List<PropertyInfo> *in_parameters) const = 0;

	virtual void canvas_item_set_visibility_notifier(RID in_item, bool in_enable, const Rect2 &in_area, const Callable &in_enter_callbable, const Callable &in_exit_callable) = 0;

	virtual void canvas_item_set_canvas_group_mode(RID in_item, RenderingSystemEnums::CanvasGroupMode in_mode, float in_clear_margin = 5.0, bool in_fit_empty = false, float in_fit_margin = 0.0, bool in_blur_mipmaps = false) = 0;

	virtual void canvas_item_set_debug_redraw(bool in_enabled) = 0;
	virtual bool canvas_item_get_debug_redraw() const = 0;

	virtual void canvas_item_set_interpolated(RID in_item, bool in_interpolated) = 0;
	virtual void canvas_item_reset_physics_interpolation(RID in_item) = 0;
	virtual void canvas_item_transform_physics_interpolation(RID in_item, const Transform2D &in_transform) = 0;

	/* CANVAS LIGHT */

	virtual RID canvas_light_create() = 0;

	virtual void canvas_light_set_mode(RID in_light, RenderingSystemEnums::CanvasLightMode in_mode) = 0;

	virtual void canvas_light_attach_to_canvas(RID in_light, RID in_canvas) = 0;
	virtual void canvas_light_set_enabled(RID in_light, bool in_enabled) = 0;
	virtual void canvas_light_set_transform(RID in_light, const Transform2D &in_transform) = 0;
	virtual void canvas_light_set_color(RID in_light, const Color &in_color) = 0;
	virtual void canvas_light_set_height(RID in_light, float in_height_arg) = 0;
	virtual void canvas_light_set_energy(RID in_light, float in_energy) = 0;
	virtual void canvas_light_set_z_range(RID in_light, int in_min_z, int in_max_z) = 0;
	virtual void canvas_light_set_layer_range(RID in_light, int in_min_layer, int in_max_layer) = 0;
	virtual void canvas_light_set_item_cull_mask(RID in_light, int in_mask_arg) = 0;
	virtual void canvas_light_set_item_shadow_cull_mask(RID in_light, int in_mask_arg) = 0;

	virtual void canvas_light_set_directional_distance(RID in_light, float in_distance) = 0;

	virtual void canvas_light_set_texture_scale(RID in_light, float in_scale) = 0;
	virtual void canvas_light_set_texture(RID in_light, RID in_texture) = 0;
	virtual void canvas_light_set_texture_offset(RID in_light, const Vector2 &in_offset_arg) = 0;

	virtual void canvas_light_set_blend_mode(RID in_light, RenderingSystemEnums::CanvasLightBlendMode in_mode) = 0;

	virtual void canvas_light_set_shadow_enabled(RID in_light, bool in_enabled) = 0;
	virtual void canvas_light_set_shadow_filter(RID in_light, RenderingSystemEnums::CanvasLightShadowFilter in_filter) = 0;
	virtual void canvas_light_set_shadow_color(RID in_light, const Color &in_color) = 0;
	virtual void canvas_light_set_shadow_smooth(RID in_light, float in_smooth) = 0;

	virtual void canvas_light_set_interpolated(RID in_light, bool in_interpolated) = 0;
	virtual void canvas_light_reset_physics_interpolation(RID in_light) = 0;
	virtual void canvas_light_transform_physics_interpolation(RID in_light, const Transform2D &in_transform) = 0;

	/* CANVAS LIGHT OCCLUDER API */

	virtual RID canvas_light_occluder_create() = 0;
	virtual void canvas_light_occluder_attach_to_canvas(RID in_occluder, RID in_canvas) = 0;
	virtual void canvas_light_occluder_set_enabled(RID in_occluder, bool in_enabled) = 0;
	virtual void canvas_light_occluder_set_polygon(RID in_occluder, RID in_polygon) = 0;
	virtual void canvas_light_occluder_set_as_sdf_collision(RID in_occluder, bool in_enable) = 0;
	virtual void canvas_light_occluder_set_transform(RID in_occluder, const Transform2D &in_xform) = 0;
	virtual void canvas_light_occluder_set_light_mask(RID in_occluder, int in_mask_arg) = 0;

	virtual void canvas_light_occluder_set_interpolated(RID in_occluder, bool in_interpolated) = 0;
	virtual void canvas_light_occluder_reset_physics_interpolation(RID in_occluder) = 0;
	virtual void canvas_light_occluder_transform_physics_interpolation(RID in_occluder, const Transform2D &in_transform) = 0;

	/* CANVAS OCCLUDER POLYGON API */

	virtual RID canvas_occluder_polygon_create() = 0;
	virtual void canvas_occluder_polygon_set_shape(RID in_occluder_polygon, const Vector<Vector2> &in_shape, bool in_closed) = 0;

	virtual void canvas_occluder_polygon_set_cull_mode(RID in_occluder_polygon, RenderingSystemEnums::CanvasOccluderPolygonCullMode in_mode) = 0;

	virtual void canvas_set_shadow_texture_size(int in_size_arg) = 0;

	Rect2 debug_canvas_item_get_rect(RID in_item);
	virtual Rect2 _debug_canvas_item_get_rect(RID in_item) = 0;

	/* GLOBAL SHADER PARAMETERS API */

	virtual void global_shader_parameter_add(const StringName &in_name_arg, RenderingSystemEnums::GlobalShaderParameterType in_type_arg, const Variant &in_value) = 0;
	virtual void global_shader_parameter_remove(const StringName &in_name_arg) = 0;
	virtual Vector<StringName> global_shader_parameter_get_list() const = 0;

	virtual void global_shader_parameter_set(const StringName &in_name_arg, const Variant &in_value) = 0;
	virtual void global_shader_parameter_set_override(const StringName &in_name_arg, const Variant &in_value) = 0;

	virtual Variant global_shader_parameter_get(const StringName &in_name_arg) const = 0;
	virtual RenderingSystemEnums::GlobalShaderParameterType global_shader_parameter_get_type(const StringName &in_name_arg) const = 0;

	virtual void global_shader_parameters_load_settings(bool in_load_textures) = 0;
	virtual void global_shader_parameters_clear() = 0;

	static int global_shader_uniform_type_get_shader_datatype(RenderingSystemEnums::GlobalShaderParameterType in_type_arg);

	/* FREE */

	virtual void free_rid(RID in_rid) = 0; // Free RIDs associated with the rendering server.

	/* INTERPOLATION */

	virtual void set_physics_interpolation_enabled(bool in_enabled) = 0;

	/* EVENT QUEUING */

	virtual void request_frame_drawn_callback(const Callable &in_callable) = 0;

	virtual void draw(bool in_swap_buffers = true, double frame_step = 0.0) = 0;
	virtual void sync() = 0;
	virtual bool has_changed() const = 0;
	virtual void init();
	virtual void finish() = 0;
	virtual void tick() = 0;
	virtual void pre_draw(bool in_will_draw) = 0;

	/* STATUS INFORMATION */

	virtual uint64_t get_rendering_info(RenderingSystemEnums::RenderingInfo in_info) = 0;
	virtual String get_video_adapter_name() const = 0;
	virtual String get_video_adapter_vendor() const = 0;
#ifdef RD_ENABLED
	virtual RenderingDeviceEnums::DeviceType get_video_adapter_type() const = 0;
#endif // RD_ENABLED
	virtual String get_video_adapter_api_version() const = 0;

	virtual void set_frame_profiling_enabled(bool in_enable) = 0;
	virtual Vector<RenderingSystemTypes::FrameProfileArea> get_frame_profile() = 0;
	virtual uint64_t get_frame_profile_frame() = 0;

	virtual double get_frame_setup_time_cpu() const = 0;

	virtual void gi_set_use_half_resolution(bool in_enable) = 0;

	/* TESTING */

	virtual RID get_test_cube() = 0;

	virtual RID get_test_texture();
	virtual RID get_white_texture();

	virtual void sdfgi_set_debug_probe_select(const Vector3 &in_position, const Vector3 &in_dir_arg) = 0;

	virtual RID make_sphere_mesh(int in_lats, int in_lons, real_t in_radius);

	virtual void mesh_add_surface_from_mesh_data(RID in_mesh, const Geometry3D::MeshData &in_mesh_data);
	virtual void mesh_add_surface_from_planes(RID in_mesh, const Vector<Plane> &in_planes);

	/* BACKGROUND */

	virtual void set_boot_image_with_stretch(const Ref<Image> &in_image_arg, const Color &in_color, RenderingSystemEnums::SplashStretchMode in_stretch_mode, bool in_use_filter = true) = 0;

	virtual Color get_default_clear_color() = 0;
	virtual void set_default_clear_color(const Color &in_color) = 0;

	/* MISC */

	virtual bool has_os_feature(const String &in_feature) const = 0;

	virtual void set_debug_generate_wireframes(bool in_generate) = 0;

	virtual void call_set_vsync_mode(DisplaySystemEnums::VSyncMode in_mode, DisplaySystemEnums::WindowID in_window_arg) = 0;

	virtual bool is_low_end() const = 0;

	virtual void set_print_gpu_profile(bool in_enable) = 0;

	virtual Size2i get_maximum_viewport_size() const = 0;

#ifdef RD_ENABLED
	RenderingDevice *get_rendering_device() const;
	RenderingDevice *create_local_rendering_device() const;
#endif // RD_ENABLED

	bool is_render_loop_enabled() const;
	void set_render_loop_enabled(bool in_enabled);

	virtual bool is_on_render_thread() = 0;
	virtual void call_on_render_thread(const Callable &in_callable) = 0;

	String get_current_rendering_driver_name() const;
	String get_current_rendering_method() const;

#ifdef TOOLS_ENABLED
	virtual void get_argument_options(const StringName &in_function, int in_idx_arg, List<String> *out_options) const override;
#endif

	RenderingSystem();
	virtual ~RenderingSystem();

#ifdef TOOLS_ENABLED
	typedef void (*SurfaceUpgradeCallback)();
	void set_surface_upgrade_callback(SurfaceUpgradeCallback in_callback);
	void set_warn_on_surface_upgrade(bool in_warn);
#endif

private:
	// Binder helpers
	RID _texture_2d_layered_create(const TypedArray<Image> &in_layers, RenderingSystemEnums::TextureLayeredType in_layered_type);
	RID _texture_3d_create(Image::Format in_format_arg, int in_width_arg, int in_height_arg, int in_depth, bool in_mipmaps, const TypedArray<Image> &in_data_arg);
	void _texture_3d_update(RID in_texture, const TypedArray<Image> &in_data_arg);
	TypedArray<Image> _texture_3d_get(RID in_texture) const;
	TypedArray<Dictionary> _shader_get_shader_parameter_list(RID in_shader) const;
	RID _mesh_create_from_surfaces(const TypedArray<Dictionary> &in_surfaces, int in_blend_shape_count);
	void _mesh_add_surface(RID in_mesh, const Dictionary &in_surface);
	Dictionary _mesh_get_surface(RID in_mesh, int in_idx_arg);
	TypedArray<Dictionary> _instance_geometry_get_shader_parameter_list(RID in_instance) const;
	TypedArray<Dictionary> _canvas_item_get_instance_shader_parameter_list(RID in_item) const;
	TypedArray<Image> _bake_render_uv2(RID in_base, const TypedArray<RID> &in_material_overrides, const Size2i &in_image_size);
	void _particles_set_trail_bind_poses(RID in_particles, const TypedArray<Transform3D> &in_bind_poses);
#ifdef TOOLS_ENABLED
	SurfaceUpgradeCallback surface_upgrade_callback = nullptr;
	bool warn_on_surface_upgrade = true;
#endif
};

// Make variant understand the enums.

VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::TextureType, RenderingSystem::TextureType);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::TextureLayeredType, RenderingSystem::TextureLayeredType);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::CubeMapLayer, RenderingSystem::CubeMapLayer);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::TextureDrawableFormat, RenderingSystem::TextureDrawableFormat);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::PipelineSource, RenderingSystem::PipelineSource);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ShaderMode, RenderingSystem::ShaderMode);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ArrayType, RenderingSystem::ArrayType);
VARIANT_BITFIELD_CAST_EXT(RenderingSystemEnums::ArrayFormat, RenderingSystem::ArrayFormat);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ArrayCustomFormat, RenderingSystem::ArrayCustomFormat);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::PrimitiveType, RenderingSystem::PrimitiveType);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::BlendShapeMode, RenderingSystem::BlendShapeMode);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::MultimeshTransformFormat, RenderingSystem::MultimeshTransformFormat);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::MultimeshPhysicsInterpolationQuality, RenderingSystem::MultimeshPhysicsInterpolationQuality);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::LightType, RenderingSystem::LightType);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::LightParam, RenderingSystem::LightParam);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::LightBakeMode, RenderingSystem::LightBakeMode);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::LightOmniShadowMode, RenderingSystem::LightOmniShadowMode);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::LightDirectionalShadowMode, RenderingSystem::LightDirectionalShadowMode);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::LightDirectionalSkyMode, RenderingSystem::LightDirectionalSkyMode);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::LightProjectorFilter, RenderingSystem::LightProjectorFilter);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ReflectionProbeUpdateMode, RenderingSystem::ReflectionProbeUpdateMode);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ReflectionProbeAmbientMode, RenderingSystem::ReflectionProbeAmbientMode);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::VoxelGIQuality, RenderingSystem::VoxelGIQuality);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::DecalTexture, RenderingSystem::DecalTexture);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::DecalFilter, RenderingSystem::DecalFilter);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ParticlesMode, RenderingSystem::ParticlesMode);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ParticlesTransformAlign, RenderingSystem::ParticlesTransformAlign);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ParticlesTransformAlignCustomSrc, RenderingSystem::ParticlesTransformAlignCustomSrc);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ParticlesTransformAlignAxis, RenderingSystem::ParticlesTransformAlignAxis);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ParticlesDrawOrder, RenderingSystem::ParticlesDrawOrder);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ParticlesEmitFlags, RenderingSystem::ParticlesEmitFlags);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ParticlesCollisionType, RenderingSystem::ParticlesCollisionType);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ParticlesCollisionHeightfieldResolution, RenderingSystem::ParticlesCollisionHeightfieldResolution);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::FogVolumeShape, RenderingSystem::FogVolumeShape);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ViewportScaling3DMode, RenderingSystem::ViewportScaling3DMode);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ViewportUpdateMode, RenderingSystem::ViewportUpdateMode);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ViewportClearMode, RenderingSystem::ViewportClearMode);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ViewportEnvironmentMode, RenderingSystem::ViewportEnvironmentMode);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ViewportMSAA, RenderingSystem::ViewportMSAA);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ViewportAnisotropicFiltering, RenderingSystem::ViewportAnisotropicFiltering);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ViewportScreenSpaceAA, RenderingSystem::ViewportScreenSpaceAA);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ViewportRenderInfo, RenderingSystem::ViewportRenderInfo);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ViewportRenderInfoType, RenderingSystem::ViewportRenderInfoType);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ViewportDebugDraw, RenderingSystem::ViewportDebugDraw);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ViewportOcclusionCullingBuildQuality, RenderingSystem::ViewportOcclusionCullingBuildQuality);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ViewportSDFOversize, RenderingSystem::ViewportSDFOversize);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ViewportSDFScale, RenderingSystem::ViewportSDFScale);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ViewportVRSMode, RenderingSystem::ViewportVRSMode);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ViewportVRSUpdateMode, RenderingSystem::ViewportVRSUpdateMode);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::SkyMode, RenderingSystem::SkyMode);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::CompositorEffectCallbackType, RenderingSystem::CompositorEffectCallbackType);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::CompositorEffectFlags, RenderingSystem::CompositorEffectFlags);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::EnvironmentBG, RenderingSystem::EnvironmentBG);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::EnvironmentAmbientSource, RenderingSystem::EnvironmentAmbientSource);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::EnvironmentReflectionSource, RenderingSystem::EnvironmentReflectionSource);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::EnvironmentGlowBlendMode, RenderingSystem::EnvironmentGlowBlendMode);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::EnvironmentFogMode, RenderingSystem::EnvironmentFogMode);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::EnvironmentToneMapper, RenderingSystem::EnvironmentToneMapper);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::EnvironmentSSAOQuality, RenderingSystem::EnvironmentSSAOQuality);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::EnvironmentSSILQuality, RenderingSystem::EnvironmentSSILQuality);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::EnvironmentSDFGIFramesToConverge, RenderingSystem::EnvironmentSDFGIFramesToConverge);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::EnvironmentSDFGIRayCount, RenderingSystem::EnvironmentSDFGIRayCount);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::EnvironmentSDFGIFramesToUpdateLight, RenderingSystem::EnvironmentSDFGIFramesToUpdateLight);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::EnvironmentSDFGIYScale, RenderingSystem::EnvironmentSDFGIYScale);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::SubSurfaceScatteringQuality, RenderingSystem::SubSurfaceScatteringQuality);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::DOFBlurQuality, RenderingSystem::DOFBlurQuality);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::DOFBokehShape, RenderingSystem::DOFBokehShape);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ShadowQuality, RenderingSystem::ShadowQuality);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::InstanceType, RenderingSystem::InstanceType);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::InstanceFlags, RenderingSystem::InstanceFlags);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::ShadowCastingSetting, RenderingSystem::ShadowCastingSetting);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::VisibilityRangeFadeMode, RenderingSystem::VisibilityRangeFadeMode);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::NinePatchAxisMode, RenderingSystem::NinePatchAxisMode);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::CanvasItemTextureFilter, RenderingSystem::CanvasItemTextureFilter);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::CanvasItemTextureRepeat, RenderingSystem::CanvasItemTextureRepeat);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::CanvasGroupMode, RenderingSystem::CanvasGroupMode);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::CanvasLightMode, RenderingSystem::CanvasLightMode);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::CanvasLightBlendMode, RenderingSystem::CanvasLightBlendMode);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::CanvasLightShadowFilter, RenderingSystem::CanvasLightShadowFilter);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::CanvasOccluderPolygonCullMode, RenderingSystem::CanvasOccluderPolygonCullMode);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::GlobalShaderParameterType, RenderingSystem::GlobalShaderParameterType);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::RenderingInfo, RenderingSystem::RenderingInfo);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::SplashStretchMode, RenderingSystem::SplashStretchMode);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::CanvasTextureChannel, RenderingSystem::CanvasTextureChannel);
VARIANT_ENUM_CAST_EXT(RenderingSystemEnums::BakeChannels, RenderingSystem::BakeChannels);

// Alias to make it easier to use.
#define RS RenderingSystem
