/**************************************************************************/
/*  lightmapper_rendering_device.h                                        */

#pragma once

#include "core/containers/local_vector.h"
#include "scene/spatial/lightmapper.h"

class RenderingDevice;
class RDShaderFile;

class LightmapperRD : public Lightmapper {
	ORBLIT_CLASS(LightmapperRD, Lightmapper)

	struct BakeParameters {
		float world_size[3] = {};
		float bias = 0.0;

		float to_cell_offset[3] = {};
		int32_t grid_size = 0;

		float to_cell_size[3] = {};
		uint32_t light_count = 0;

		float env_transform[12] = {};

		int32_t atlas_size[2] = {};
		float exposure_normalization = 0.0f;
		uint32_t bounces = 0;

		float bounce_indirect_energy = 0.0f;
		uint32_t shadowmask_light_idx = 0;
		uint32_t transparency_rays = 0;
		float supersampling_factor = 0.0f;
	};

	struct MeshInstance {
		MeshData data;
		int slice = 0;
		Vector2i offset;
	};

	struct Light {
		float position[3] = {};
		uint32_t type = LIGHT_TYPE_DIRECTIONAL;
		float direction[3] = {};
		float energy = 0.0;
		float color[3] = {};
		float size = 0.0;
		float range = 0.0;
		float attenuation = 0.0;
		float cos_spot_angle = 0.0;
		float inv_spot_attenuation = 0.0;
		float indirect_energy = 0.0;
		float shadow_blur = 0.0;
		uint32_t static_bake = 0;
		uint32_t pad = 0;
		float area_width[4] = {};
		float area_height[4] = {};
		float area_texture_rect[4] = {};

		bool operator<(const Light &in_light) const {
			return type < in_light.type;
		}
	};

	struct LightMetadata {
		String name;
		uint32_t type = LIGHT_TYPE_DIRECTIONAL;

		bool operator<(const LightMetadata &in_light) const {
			return type < in_light.type;
		}
	};

	struct Vertex {
		float position[3] = {};
		float normal_z = 0.0;
		float uv[2] = {};
		float normal_xy[2] = {};

		bool operator==(const Vertex &in_vtx) const {
			return (position[0] == in_vtx.position[0]) &&
					(position[1] == in_vtx.position[1]) &&
					(position[2] == in_vtx.position[2]) &&
					(uv[0] == in_vtx.uv[0]) &&
					(uv[1] == in_vtx.uv[1]) &&
					(normal_xy[0] == in_vtx.normal_xy[0]) &&
					(normal_xy[1] == in_vtx.normal_xy[1]) &&
					(normal_z == in_vtx.normal_z);
		}
	};

	struct Edge {
		Vector3 a;
		Vector3 b;
		Vector3 na;
		Vector3 nb;
		bool operator==(const Edge &in_seam) const {
			return a == in_seam.a && b == in_seam.b && na == in_seam.na && nb == in_seam.nb;
		}
		Edge() {
		}

		Edge(const Vector3 &in_a_arg, const Vector3 &in_b_arg, const Vector3 &in_na, const Vector3 &in_nb) {
			a = in_a_arg;
			b = in_b_arg;
			na = in_na;
			nb = in_nb;
		}
	};

	struct Probe {
		float position[4] = {};
	};

	Vector<Probe> probe_positions;

	struct EdgeHash {
		_FORCE_INLINE_ static uint32_t hash(const Edge &in_edge) {
			uint32_t h = hash_murmur3_one_float(in_edge.a.x);
			h = hash_murmur3_one_float(in_edge.a.y, h);
			h = hash_murmur3_one_float(in_edge.a.z, h);
			h = hash_murmur3_one_float(in_edge.b.x, h);
			h = hash_murmur3_one_float(in_edge.b.y, h);
			h = hash_murmur3_one_float(in_edge.b.z, h);
			return h;
		}
	};
	struct EdgeUV2 {
		Vector2 a;
		Vector2 b;
		Vector2i indices;
		bool operator==(const EdgeUV2 &in_uv2) const {
			return a == in_uv2.a && b == in_uv2.b;
		}
		bool seam_found = false;
		EdgeUV2(Vector2 in_a_arg, Vector2 in_b_arg, Vector2i in_indices_arg) {
			a = in_a_arg;
			b = in_b_arg;
			indices = in_indices_arg;
		}
		EdgeUV2() {}
	};

	struct Seam {
		Vector2i a;
		Vector2i b;
		uint32_t slice;
		bool operator<(const Seam &in_seam) const {
			return slice < in_seam.slice;
		}
	};

	struct VertexHash {
		_FORCE_INLINE_ static uint32_t hash(const Vertex &in_vtx) {
			uint32_t h = hash_murmur3_one_float(in_vtx.position[0]);
			h = hash_murmur3_one_float(in_vtx.position[1], h);
			h = hash_murmur3_one_float(in_vtx.position[2], h);
			h = hash_murmur3_one_float(in_vtx.uv[0], h);
			h = hash_murmur3_one_float(in_vtx.uv[1], h);
			h = hash_murmur3_one_float(in_vtx.normal_xy[0], h);
			h = hash_murmur3_one_float(in_vtx.normal_xy[1], h);
			h = hash_murmur3_one_float(in_vtx.normal_z, h);
			return hash_fmix32(h);
		}
	};

	struct Triangle {
		uint32_t indices[3] = {};
		uint32_t slice = 0;
		float min_bounds[3] = {};
		uint32_t cull_mode = 0;
		float max_bounds[3] = {};
		float pad1 = 0.0;
		bool operator<(const Triangle &in_triangle) const {
			return slice < in_triangle.slice;
		}
	};

	struct ClusterAABB {
		float min_bounds[3];
		float pad0 = 0.0f;
		float max_bounds[3];
		float pad1 = 0.0f;
	};

	Vector<MeshInstance> mesh_instances;

	Vector<Light> lights;
	Vector<LightMetadata> light_metadata;

	struct AreaLightAtlas {
		int mipmap_count;
		Vector2i size;
		PackedByteArray atlas_data;
	} area_light_atlas;

	struct TriangleSort {
		uint32_t cell_index = 0;
		uint32_t triangle_index = 0;
		AABB triangle_aabb;

		bool operator<(const TriangleSort &in_triangle_sort) const {
			return cell_index < in_triangle_sort.cell_index; //sorting by triangle index in this case makes no sense
		}
	};

	template <int T>
	struct TriangleSortAxis {
		bool operator()(const TriangleSort &in_a_arg, const TriangleSort &in_b_arg) const {
			return in_a_arg.triangle_aabb.get_center()[T] < in_b_arg.triangle_aabb.get_center()[T];
		}
	};

	void _plot_triangle_into_triangle_index_list(int in_size_arg, const Vector3i &in_ofs, const AABB &in_bounds_arg, const Vector3 in_points_arg[3], uint32_t in_triangle_index, LocalVector<TriangleSort> &triangles, uint32_t in_grid_size);
	void _sort_triangle_clusters(uint32_t in_cluster_size, uint32_t in_cluster_index, uint32_t in_index_start, uint32_t in_count, LocalVector<TriangleSort> &in_triangle_sort, LocalVector<ClusterAABB> &in_cluster_aabb);

	struct RasterPushConstant {
		float atlas_size[2] = {};
		float uv_offset[2] = {};
		float to_cell_size[3] = {};
		uint32_t base_triangle = 0;
		float to_cell_offset[3] = {};
		float bias = 0.0;
		int32_t grid_size[3] = {};
		uint32_t pad2 = 0;
	};

	struct RasterSeamsPushConstant {
		uint32_t base_index = 0;
		uint32_t slice = 0;
		float uv_offset[2] = {};
		uint32_t debug = 0;
		float blend = 0.0;
		uint32_t pad[2] = {};
	};

	struct PushConstant {
		uint32_t atlas_slice = 0;
		uint32_t ray_count = 0;
		uint32_t ray_from = 0;
		uint32_t ray_to = 0;
		uint32_t region_ofs[2] = {};
		uint32_t probe_count = 0;
		uint32_t denoiser_range = 0;
	};

	Vector<Ref<Image>> lightmap_textures;
	Vector<Ref<Image>> shadowmask_textures;
	Vector<Color> probe_values;

	struct DilateParams {
		uint32_t radius;
		uint32_t pad[3];
	};

	struct DenoiseParams {
		float spatial_bandwidth;
		float light_bandwidth;
		float albedo_bandwidth;
		float normal_bandwidth;

		int half_search_window;
		float filter_strength;
		uint32_t slice_count;
		uint32_t pad;
	};

	BakeError _blit_meshes_into_atlas(int in_max_texture_size, int in_device_max_texture_size, int in_denoiser_range, Vector<Ref<Image>> &albedo_images, Vector<Ref<Image>> &emission_images, AABB &bounds, Size2i &atlas_size, int &atlas_slices, float in_supersampling_factor, BakeStepFunc in_step_function, void *in_bake_userdata);
	void _create_acceleration_structures(RenderingDevice *rd, Size2i atlas_size, int atlas_slices, AABB &bounds, int grid_size, uint32_t in_cluster_size, Vector<Probe> &probe_positions, GenerateProbes in_generate_probes, Vector<int> &slice_triangle_count, Vector<int> &slice_seam_count, RID &vertex_buffer, RID &triangle_buffer, RID &lights_buffer, RID &out_triangle_indices_buffer, RID &out_cluster_indices_buffer, RID &out_cluster_aabbs_buffer, RID &probe_positions_buffer, RID &grid_texture, RID &seams_buffer, BakeStepFunc in_step_function, void *in_bake_userdata);
	void _raster_geometry(RenderingDevice *rd, Size2i atlas_size, int atlas_slices, int grid_size, AABB bounds, float in_bias, Vector<int> slice_triangle_count, RID position_tex, RID unocclude_tex, RID normal_tex, RID raster_depth_buffer, RID rasterize_shader, RID raster_base_uniform);

	BakeError _dilate(RenderingDevice *rd, Ref<RDShaderFile> &compute_shader, RID &compute_base_uniform_set, PushConstant &push_constant, RID &source_light_tex, RID &dest_light_tex, const Size2i &atlas_size, int atlas_slices);
	BakeError _denoise(RenderingDevice *in_rd, Ref<RDShaderFile> &in_compute_shader, const RID &in_compute_base_uniform_set, PushConstant &in_push_constant, RID in_source_light_tex, RID in_source_normal_tex, RID in_dest_light_tex, RID in_unocclude_tex, float in_denoiser_strength, int in_denoiser_range, const Size2i &in_atlas_size, int in_atlas_slices, bool in_bake_sh, BakeStepFunc in_step_function, void *in_bake_userdata);
	BakeError _pack_l1(RenderingDevice *rd, Ref<RDShaderFile> &compute_shader, RID &compute_base_uniform_set, PushConstant &push_constant, RID &source_light_tex, RID &dest_light_tex, const Size2i &atlas_size, int atlas_slices);

	Error _store_pfm(RenderingDevice *in_rd, RID in_atlas_tex, int in_index, const Size2i &in_atlas_size, const String &in_name_arg, bool in_shadowmask);
	Ref<Image> _read_pfm(const String &in_name_arg, bool in_shadowmask);
	BakeError _denoise_oidn(RenderingDevice *in_rd, RID in_source_light_tex, RID in_source_normal_tex, RID in_dest_light_tex, const Size2i &in_atlas_size, int in_atlas_slices, bool in_bake_sh, bool in_shadowmask, const String &in_exe);

public:
	virtual void add_mesh(const MeshData &in_mesh) override;
	virtual void add_directional_light(const String &in_name_arg, bool in_static, const Vector3 &in_direction, const Color &in_color, float in_energy, float in_indirect_energy, float in_angular_distance, float in_shadow_blur) override;
	virtual void add_omni_light(const String &in_name_arg, bool in_static, const Vector3 &in_position, const Color &in_color, float in_energy, float in_indirect_energy, float in_range_arg, float in_attenuation, float in_size_arg, float in_shadow_blur) override;
	virtual void add_spot_light(const String &in_name_arg, bool in_static, const Vector3 &in_position, const Vector3 &in_direction, const Color &in_color, float in_energy, float in_indirect_energy, float in_range_arg, float in_attenuation, float in_spot_angle, float in_spot_attenuation, float in_size_arg, float in_shadow_blur) override;
	virtual void add_area_light(const String &in_name_arg, bool in_static, const Vector3 &in_position, const Vector3 &in_direction, const Color &in_color, float in_energy, float in_indirect_energy, float in_range_arg, float in_attenuation, const Vector3 &in_area_width, const Vector3 &in_area_height, float in_size_arg, float in_shadow_blur, const Rect2 &in_texture_rect, float in_max_mipmap) override;
	virtual void add_area_light_atlas(const Vector2i &in_size_arg, int in_mipmap_count, const PackedByteArray &in_atlas_data) override;
	virtual void add_probe(const Vector3 &in_position) override;
	virtual BakeError bake(BakeQuality in_quality, bool in_use_denoiser, float in_denoiser_strength, int in_denoiser_range, int in_bounces, float in_bounce_indirect_energy, float in_bias, int in_max_texture_size, bool in_bake_sh, bool in_bake_shadowmask, bool in_texture_for_bounces, GenerateProbes in_generate_probes, const Ref<Image> &in_environment_panorama, const Basis &in_environment_transform, BakeStepFunc in_step_function = nullptr, void *in_bake_userdata = nullptr, float in_exposure_normalization = 1.0, float in_supersampling_factor = 1.0f) override;

	int get_bake_texture_count() const override;
	Ref<Image> get_bake_texture(int in_index) const override;
	int get_shadowmask_texture_count() const override;
	Ref<Image> get_shadowmask_texture(int in_index) const override;
	int get_bake_mesh_count() const override;
	Variant get_bake_mesh_userdata(int in_index) const override;
	Rect2 get_bake_mesh_uv_scale(int in_index) const override;
	int get_bake_mesh_texture_slice(int in_index) const override;
	int get_bake_probe_count() const override;
	Vector3 get_bake_probe_point(int in_probe) const override;
	Vector<Color> get_bake_probe_sh(int in_probe) const override;

	LightmapperRD();
};
