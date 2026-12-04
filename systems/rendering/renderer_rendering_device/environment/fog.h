/**************************************************************************/
/*  fog.h                                                                 */

#pragma once

#include "core/containers/rid_owner.h"
#include "systems/rendering/environment/renderer_fog.h"
#include "systems/rendering/renderer_rendering_device/environment/gi.h"
#include "systems/rendering/renderer_rendering_device/pipeline_deferred_rendering_device.h"
#include "systems/rendering/renderer_rendering_device/shaders/environment/volumetric_fog.glsl.gen.h"
#include "systems/rendering/renderer_rendering_device/shaders/environment/volumetric_fog_process.glsl.gen.h"
#include "systems/rendering/renderer_rendering_device/storage_rendering_device/render_buffer_custom_data_rendering_device.h"
#include "systems/rendering/storage/utilities.h"

#define RB_SCOPE_FOG CACHED_NAME("Fog")

class ClusterBuilderRD;

namespace RendererRD {

class Fog : public RendererFog {
private:
	static Fog *singleton;

	static int _get_fog_shader_group();
	static int _get_fog_variant();
	static int _get_fog_process_variant(int in_idx_arg);

	/* FOG VOLUMES */

	struct FogVolume {
		RID material;
		Vector3 size = Vector3(2, 2, 2);

		RenderingSystemEnums::FogVolumeShape shape = RenderingSystemEnums::FOG_VOLUME_SHAPE_BOX;

		Dependency dependency;
	};

	mutable RID_Owner<FogVolume, true> fog_volume_owner;

	struct FogVolumeInstance {
		RID volume;
		Transform3D transform;
		bool active = false;
	};

	mutable RID_Owner<FogVolumeInstance> fog_volume_instance_owner;

	const int SAMPLERS_BINDING_FIRST_INDEX = 3;

	/* Volumetric Fog */
	struct VolumetricFogShader {
		enum ShaderGroup {
			SHADER_GROUP_BASE,
			SHADER_GROUP_NO_ATOMICS,
			SHADER_GROUP_VULKAN_MEMORY_MODEL,
			SHADER_GROUP_VULKAN_MEMORY_MODEL_NO_ATOMICS,
		};

		enum FogSet {
			FOG_SET_BASE,
			FOG_SET_UNIFORMS,
			FOG_SET_MATERIAL,
			FOG_SET_MAX,
		};

		struct FogPushConstant {
			float position[3];
			float pad;

			float size[3];
			float pad2;

			int32_t corner[3];
			uint32_t shape;

			float transform[16];
		};

		struct VolumeUBO {
			float fog_frustum_size_begin[2];
			float fog_frustum_size_end[2];

			float fog_frustum_end;
			float z_near;
			float z_far;
			float time;

			int32_t fog_volume_size[3];
			uint32_t directional_light_count;

			uint32_t use_temporal_reprojection;
			uint32_t temporal_frame;
			float detail_spread;
			float temporal_blend;

			float to_prev_view[16];
			float transform[16];
		};

		ShaderCompiler compiler;
		VolumetricFogShaderRD shader;
		RID volume_ubo;

		RID default_shader;
		RID default_material;
		RID default_shader_rd;

		RID base_uniform_set;

		RID params_ubo;

		enum {
			VOLUMETRIC_FOG_PROCESS_SHADER_DENSITY,
			VOLUMETRIC_FOG_PROCESS_SHADER_DENSITY_WITH_SDFGI,
			VOLUMETRIC_FOG_PROCESS_SHADER_FILTER,
			VOLUMETRIC_FOG_PROCESS_SHADER_FOG,
			VOLUMETRIC_FOG_PROCESS_SHADER_COPY,
			VOLUMETRIC_FOG_PROCESS_SHADER_MAX,
		};

		struct ParamsUBO {
			float fog_frustum_size_begin[2];
			float fog_frustum_size_end[2];

			float fog_frustum_end;
			float ambient_inject;
			float z_far;
			uint32_t filter_axis;

			float ambient_color[3];
			float sky_contribution;

			int32_t fog_volume_size[3];
			uint32_t directional_light_count;

			float base_emission[3];
			float base_density;

			float base_scattering[3];
			float phase_g;

			float detail_spread;
			float gi_inject;
			uint32_t max_voxel_gi_instances;
			uint32_t cluster_type_size;

			float screen_size[2];
			uint32_t cluster_shift;
			uint32_t cluster_width;

			uint32_t max_cluster_element_count_div_32;
			uint32_t use_temporal_reprojection;
			uint32_t temporal_frame;
			float temporal_blend;

			float sky_border_size[2];
			float pad[2];

			float cam_rotation[12];
			float to_prev_view[16];
			float radiance_inverse_xform[12];
		};

		VolumetricFogProcessShaderRD process_shader;

		RID process_shader_version;
		PipelineDeferredRD process_pipelines[VOLUMETRIC_FOG_PROCESS_SHADER_MAX];

	} volumetric_fog;

	Vector3i _point_get_position_in_froxel_volume(const Vector3 &in_point, float fog_end, const Vector2 &fog_near_size, const Vector2 &fog_far_size, float volumetric_fog_detail_spread, const Vector3 &fog_size, const Transform3D &in_cam_transform);

	struct FogShaderData : public RendererRD::MaterialStorage::ShaderData {
		bool valid = false;
		RID version;

		PipelineDeferredRD pipeline;
		Vector<ShaderCompiler::GeneratedCode::Texture> texture_uniforms;

		Vector<uint32_t> ubo_offsets;
		uint32_t ubo_size = 0;

		String code;

		bool uses_time = false;

		virtual void set_code(const String &in_Code);
		virtual bool is_animated() const;
		virtual bool casts_shadows() const;
		virtual RenderingSystemTypes::ShaderNativeSourceCode get_native_source_code() const;
		virtual Pair<ShaderRD *, RID> get_native_shader_and_version() const;

		FogShaderData() {}
		virtual ~FogShaderData();
	};

	struct FogMaterialData : public RendererRD::MaterialStorage::MaterialData {
		FogShaderData *shader_data = nullptr;
		RID uniform_set;
		bool uniform_set_updated;

		virtual void set_render_priority(int in_priority) {}
		virtual void set_next_pass(RID in_pass) {}
		virtual bool update_parameters(const HashMap<StringName, Variant> &in_parameters, bool in_uniform_dirty, bool in_textures_dirty);
		virtual ~FogMaterialData();
	};

	RendererRD::MaterialStorage::ShaderData *_create_fog_shader_func();
	static RendererRD::MaterialStorage::ShaderData *_create_fog_shader_funcs();

	RendererRD::MaterialStorage::MaterialData *_create_fog_material_func(FogShaderData *in_shader);
	static RendererRD::MaterialStorage::MaterialData *_create_fog_material_funcs(RendererRD::MaterialStorage::ShaderData *in_shader);

public:
	static Fog *get_singleton() { return singleton; }

	Fog();
	~Fog();

	/* FOG VOLUMES */

	bool owns_fog_volume(RID in_rid) { return fog_volume_owner.owns(in_rid); }

	virtual RID fog_volume_allocate() override;
	virtual void fog_volume_initialize(RID in_rid) override;
	virtual void fog_volume_free(RID in_rid) override;
	Dependency *fog_volume_get_dependency(RID in_fog_volume) const;

	virtual void fog_volume_set_shape(RID in_fog_volume, RenderingSystemEnums::FogVolumeShape in_shape) override;
	virtual void fog_volume_set_size(RID in_fog_volume, const Vector3 &in_size_arg) override;
	virtual void fog_volume_set_material(RID in_fog_volume, RID in_material) override;
	virtual RenderingSystemEnums::FogVolumeShape fog_volume_get_shape(RID in_fog_volume) const override;
	RID fog_volume_get_material(RID in_fog_volume) const;
	virtual AABB fog_volume_get_aabb(RID in_fog_volume) const override;
	Vector3 fog_volume_get_size(RID in_fog_volume) const;

	/* FOG VOLUMES INSTANCE */

	bool owns_fog_volume_instance(RID in_rid) { return fog_volume_instance_owner.owns(in_rid); }

	RID fog_volume_instance_create(RID in_fog_volume);
	void fog_instance_free(RID in_rid);

	void fog_volume_instance_set_transform(RID in_fog_volume_instance, const Transform3D &in_transform) {
		Fog::FogVolumeInstance *fvi = fog_volume_instance_owner.get_or_null(in_fog_volume_instance);
		RETURN_IF_NULL(fvi);
		fvi->transform = in_transform;
	}

	void fog_volume_instance_set_active(RID in_fog_volume_instance, bool in_active) {
		Fog::FogVolumeInstance *fvi = fog_volume_instance_owner.get_or_null(in_fog_volume_instance);
		RETURN_IF_NULL(fvi);
		fvi->active = in_active;
	}

	RID fog_volume_instance_get_volume(RID in_fog_volume_instance) const {
		Fog::FogVolumeInstance *fvi = fog_volume_instance_owner.get_or_null(in_fog_volume_instance);
		RETURN_VALUE_IF_NULL(fvi, RID());
		return fvi->volume;
	}

	Vector3 fog_volume_instance_get_position(RID in_fog_volume_instance) const {
		Fog::FogVolumeInstance *fvi = fog_volume_instance_owner.get_or_null(in_fog_volume_instance);
		RETURN_VALUE_IF_NULL(fvi, Vector3());
		return fvi->transform.get_origin();
	}

	/* Volumetric FOG */
	class VolumetricFog : public RenderBufferCustomDataRD {
		ORBLIT_CLASS(VolumetricFog, RenderBufferCustomDataRD)

	public:
		enum {
			MAX_TEMPORAL_FRAMES = 16
		};

		uint32_t width = 0;
		uint32_t height = 0;
		uint32_t depth = 0;

		float length;
		float spread;

		RID light_density_map;
		RID prev_light_density_map;
		RID fog_map;
		RID density_map;
		RID light_map;
		RID emissive_map;

		RID fog_uniform_set;
		RID copy_uniform_set;

		struct {
			RID process_uniform_set_density;
			RID process_uniform_set;
			RID process_uniform_set2;
		} gi_dependent_sets;

		RID sdfgi_uniform_set;
		RID sky_uniform_set;

		int last_shadow_filter = -1;

		// If the device doesn't support image atomics, use storage buffers instead.
		RenderingDevice::UniformType atomic_type = RenderingDevice::UNIFORM_TYPE_IMAGE;

		virtual void configure(RenderSceneBuffersRD *in_render_buffers) override {}
		virtual void free_data() override {}

		bool sync_gi_dependent_sets_validity(bool in_ensure_freed = false);

		void init(const Vector3i &fog_size, RID in_sky_shader);
		~VolumetricFog();
	};

	void init_fog_shader(uint32_t in_max_directional_lights, int in_roughness_layers, bool in_is_using_radiance_octmap_array);
	void free_fog_shader();

	struct VolumetricFogSettings {
		Vector2i rb_size;
		double time;
		bool is_using_radiance_octmap_array;
		uint32_t max_cluster_elements;
		bool volumetric_fog_filter_active;
		RID shadow_sampler;
		RID voxel_gi_buffer;
		RID shadow_atlas_depth;
		RID omni_light_buffer;
		RID spot_light_buffer;
		RID area_light_buffer;
		RID area_light_atlas;
		RID directional_shadow_depth;
		RID directional_light_buffer;

		// Objects related to our render buffer
		Ref<VolumetricFog> vfog;
		ClusterBuilderRD *cluster_builder;
		GI *gi;
		Ref<GI::SDFGI> sdfgi;
		Ref<GI::RenderBuffersGI> rbgi;
		RID env;
		SkyRD *sky;
	};
	void volumetric_fog_update(const VolumetricFogSettings &in_settings, const Projection &in_cam_projection, const Transform3D &in_cam_transform, const Transform3D &in_prev_cam_inv_transform, RID in_shadow_atlas, int in_directional_light_count, bool in_use_directional_shadows, int in_positional_light_count, int in_voxel_gi_count, const PagedArray<RID> &in_fog_volumes);
};

} // namespace RendererRD
