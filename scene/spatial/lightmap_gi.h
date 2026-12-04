/**************************************************************************/
/*  lightmap_gi.h                                                         */

#pragma once

#include "core/containers/local_vector.h"
#include "core/io/resource.h"
#include "scene/spatial/lightmapper.h"
#include "scene/spatial/visual_instance_spatial.h"

class CameraAttributes;
class Light3D;
class Mesh;
class Sky;

class LightmapGIData : public Resource {
	ORBLIT_CLASS(LightmapGIData, Resource);
	RES_BASE_EXTENSION("lmbake")

public:
	enum ShadowmaskMode {
		SHADOWMASK_MODE_NONE,
		SHADOWMASK_MODE_REPLACE,
		SHADOWMASK_MODE_OVERLAY,
		SHADOWMASK_MODE_ONLY,
	};

private:
	// The 'merged' texture atlases actually used by the renderer.
	Ref<TextureLayered> combined_light_texture;
	Ref<TextureLayered> combined_shadowmask_texture;

	// The temporary texture atlas arrays which are used for storage.
	// If a single atlas is too large, it's split and recombined during loading.
	TypedArray<TextureLayered> storage_light_textures;
	TypedArray<TextureLayered> storage_shadowmask_textures;

	bool uses_spherical_harmonics = false;
	bool interior = false;

	bool _uses_packed_directional = false;

	RID lightmap;
	AABB bounds;
	float baked_exposure = 1.0;
	uint32_t lightprobe_hash = 0;

	struct User {
		EntityPath path;
		int32_t sub_instance = 0;
		Rect2 uv_scale;
		int slice_index = 0;
	};

	Vector<User> users;

	void _set_user_data(const Array &in_data_arg);
	Array _get_user_data() const;
	void _set_probe_data(const Dictionary &in_data_arg);
	Dictionary _get_probe_data() const;

	void _reset_lightmap_textures();
	void _reset_shadowmask_textures();

protected:
	static void register_members();

public:
	void add_user(const EntityPath &in_path, const Rect2 &in_uv_scale, int in_slice_index, int32_t in_sub_instance = -1);
	int get_user_count() const;
	EntityPath get_user_path(int in_user) const;
	int32_t get_user_sub_instance(int in_user) const;
	Rect2 get_user_lightmap_uv_scale(int in_user) const;
	int get_user_lightmap_slice_index(int in_user) const;
	void clear_users();

	void set_uses_spherical_harmonics(bool in_enable);
	bool is_using_spherical_harmonics() const;

	void _set_uses_packed_directional(bool in_enable);
	bool _is_using_packed_directional() const;

	void update_shadowmask_mode(ShadowmaskMode in_mode);
	ShadowmaskMode get_shadowmask_mode() const;

	bool is_interior() const;
	float get_baked_exposure() const;

	void set_capture_data(const AABB &in_bounds_arg, bool in_interior, const PackedVector3Array &in_points_arg, const PackedColorArray &in_point_sh, const PackedInt32Array &in_tetrahedra, const PackedInt32Array &in_bsp_tree, float in_baked_exposure, uint32_t in_lightprobe_hash);
	PackedVector3Array get_capture_points() const;
	PackedColorArray get_capture_sh() const;
	PackedInt32Array get_capture_tetrahedra() const;
	PackedInt32Array get_capture_bsp_tree() const;
	uint32_t get_lightprobe_hash() const;

	AABB get_capture_bounds() const;

	void clear();

	void set_lightmap_textures(const TypedArray<TextureLayered> &in_data_arg);
	TypedArray<TextureLayered> get_lightmap_textures() const;

	void set_shadowmask_textures(const TypedArray<TextureLayered> &in_data_arg);
	TypedArray<TextureLayered> get_shadowmask_textures() const;
	void clear_shadowmask_textures();
	bool has_shadowmask_textures();

	void update_specular_intensity(float in_intensity);

	virtual RID get_rid() const override;
	LightmapGIData();
	~LightmapGIData();
};

class LightmapGI : public VisualInstance3D {
	ORBLIT_CLASS(LightmapGI, VisualInstance3D);

public:
	enum BakeQuality {
		BAKE_QUALITY_LOW,
		BAKE_QUALITY_MEDIUM,
		BAKE_QUALITY_HIGH,
		BAKE_QUALITY_ULTRA,
	};

	enum GenerateProbes {
		GENERATE_PROBES_DISABLED,
		GENERATE_PROBES_SUBDIV_4,
		GENERATE_PROBES_SUBDIV_8,
		GENERATE_PROBES_SUBDIV_16,
		GENERATE_PROBES_SUBDIV_32,
	};

	enum BakeError {
		BAKE_ERROR_OK,
		BAKE_ERROR_NO_SCENE_ROOT,
		BAKE_ERROR_FOREIGN_DATA,
		BAKE_ERROR_NO_LIGHTMAPPER,
		BAKE_ERROR_NO_SAVE_PATH,
		BAKE_ERROR_NO_MESHES,
		BAKE_ERROR_MESHES_INVALID,
		BAKE_ERROR_CANT_CREATE_IMAGE,
		BAKE_ERROR_USER_ABORTED,
		BAKE_ERROR_TEXTURE_SIZE_TOO_SMALL,
		BAKE_ERROR_LIGHTMAP_TOO_SMALL,
		BAKE_ERROR_ATLAS_TOO_SMALL,
		BAKE_ERROR_TEXTURE_EXCEEDS_DEVICE_LIMIT,
	};

	enum EnvironmentMode {
		ENVIRONMENT_MODE_DISABLED,
		ENVIRONMENT_MODE_SCENE,
		ENVIRONMENT_MODE_CUSTOM_SKY,
		ENVIRONMENT_MODE_CUSTOM_COLOR,
	};

private:
	BakeQuality bake_quality = BAKE_QUALITY_MEDIUM;
	bool use_denoiser = true;
	float denoiser_strength = 0.1f;
	int denoiser_range = 10;
	int bounces = 3;
	float bounce_indirect_energy = 1.0;
	float bias = 0.0005;
	float texel_scale = 1.0;
	int max_texture_size = 16384;
	bool supersampling_enabled = false;
	float supersampling_factor = 2.0;
	bool interior = false;
	EnvironmentMode environment_mode = ENVIRONMENT_MODE_SCENE;
	Ref<Sky> environment_custom_sky;
	Color environment_custom_color = Color(1, 1, 1);
	float environment_custom_energy = 1.0;
	bool directional = false;
	bool use_texture_for_bounces = true;
	LightmapGIData::ShadowmaskMode shadowmask_mode = LightmapGIData::SHADOWMASK_MODE_NONE;
	GenerateProbes gen_probes = GENERATE_PROBES_SUBDIV_8;
	Ref<CameraAttributes> camera_attributes;
	float specular_intensity = 0.0f;

	Ref<LightmapGIData> light_data;
	Entity *last_owner = nullptr;

	struct LightsFound {
		Transform3D xform;
		Light3D *light = nullptr;
	};

	struct AreaLightAtlasTexture {
		Rect2 texture_rect;
		float max_mipmap;
	};

	struct MeshesFound {
		Transform3D xform;
		EntityPath node_path;
		int32_t subindex = 0;
		Ref<Mesh> mesh;
		float lightmap_scale = 0.0;
		Vector<Ref<Material>> overrides;
	};

	void _find_meshes_and_lights(Entity *in_at_node, Vector<MeshesFound> &meshes, Vector<LightsFound> &lights, Vector<Vector3> &probes);

	void _assign_lightmaps();
	void _clear_lightmaps();

	struct BSPSimplex {
		int vertices[4] = {};
		int planes[4] = {};
	};

	struct BSPNode {
		static const int32_t EMPTY_LEAF = INT32_MIN;
		Plane plane;
		int32_t over = EMPTY_LEAF;
		int32_t under = EMPTY_LEAF;
	};

	int _bsp_get_simplex_side(const LocalVector<Vector3> &in_points_arg, const LocalVector<BSPSimplex> &in_simplices, const Plane &in_plane, uint32_t in_simplex) const;
	int32_t _compute_bsp_tree(const LocalVector<Vector3> &in_points_arg, const LocalVector<Plane> &in_planes, LocalVector<int32_t> &planes_tested, const LocalVector<BSPSimplex> &in_simplices, const LocalVector<int32_t> &in_simplex_indices, LocalVector<BSPNode> &bsp_nodes);

	struct BakeStepUD {
		Lightmapper::BakeStepFunc func;
		void *ud = nullptr;
		float from_percent = 0.0;
		float to_percent = 0.0;
	};

	static bool _lightmap_bake_step_function(float in_completion, const String &in_text, void *ud, bool in_refresh);

	struct GenProbesOctree {
		Vector3i offset;
		uint32_t size = 0;
		GenProbesOctree *children[8] = { nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr };
		~GenProbesOctree() {
			for (int i = 0; i < 8; i++) {
				heap_delete(children[i]);
			}
		}
	};

	void _plot_triangle_into_octree(GenProbesOctree *in_cell, float in_cell_size, const Vector3 *in_triangle);
	void _gen_new_positions_from_octree(const GenProbesOctree *in_cell, float in_cell_size, const Vector<Vector3> &probe_positions, LocalVector<Vector3> &new_probe_positions, HashMap<Vector3i, bool> &positions_used, const AABB &in_bounds_arg);

	BakeError _save_and_reimport_atlas_textures(const Ref<Lightmapper> in_lightmapper, const String &in_base_name, TypedArray<TextureLayered> &out_textures, bool in_is_shadowmask = false) const;
	void _build_area_light_texture_atlas(const Vector<LightmapGI::LightsFound> &lights_found, HashMap<Ref<Texture2D>, AreaLightAtlasTexture> &out_texture_rects, Size2i &out_atlas_size, int &out_mipmaps) const;

protected:
	void _validate_property(PropertyInfo &in_property) const;
	static void register_members();
	void _notification(int in_what);

public:
	void set_light_data(const Ref<LightmapGIData> &in_data_arg);
	Ref<LightmapGIData> get_light_data() const;

	void set_bake_quality(BakeQuality in_quality);
	BakeQuality get_bake_quality() const;

	void set_use_denoiser(bool in_enable);
	bool is_using_denoiser() const;

	void set_denoiser_strength(float in_denoiser_strength);
	float get_denoiser_strength() const;

	void set_denoiser_range(int in_denoiser_range);
	int get_denoiser_range() const;

	void set_directional(bool in_enable);
	bool is_directional() const;

	void set_shadowmask_mode(LightmapGIData::ShadowmaskMode in_mode);
	LightmapGIData::ShadowmaskMode get_shadowmask_mode() const;

	void set_use_texture_for_bounces(bool in_enable);
	bool is_using_texture_for_bounces() const;

	void set_interior(bool in_interior);
	bool is_interior() const;

	void set_environment_mode(EnvironmentMode in_mode);
	EnvironmentMode get_environment_mode() const;

	void set_environment_custom_sky(const Ref<Sky> &in_sky);
	Ref<Sky> get_environment_custom_sky() const;

	void set_environment_custom_color(const Color &in_color);
	Color get_environment_custom_color() const;

	void set_environment_custom_energy(float in_energy);
	float get_environment_custom_energy() const;

	void set_bounces(int in_bounces);
	int get_bounces() const;

	void set_bounce_indirect_energy(float in_indirect_energy);
	float get_bounce_indirect_energy() const;

	void set_bias(float in_bias);
	float get_bias() const;

	void set_texel_scale(float in_multiplier);
	float get_texel_scale() const;

	void set_max_texture_size(int in_size_arg);
	int get_max_texture_size() const;

	void set_supersampling_enabled(bool in_enable);
	bool is_supersampling_enabled() const;

	void set_supersampling_factor(float in_factor);
	float get_supersampling_factor() const;

	void set_generate_probes(GenerateProbes in_generate_probes);
	GenerateProbes get_generate_probes() const;

	void set_camera_attributes(const Ref<CameraAttributes> &in_camera_attributes);
	Ref<CameraAttributes> get_camera_attributes() const;

	float get_specular_intensity() const;
	void set_specular_intensity(float in_strength);

	AABB get_aabb() const override;

	BakeError bake(Entity *in_from_node, String in_image_data_path = "", Lightmapper::BakeStepFunc in_bake_step = nullptr, void *in_bake_userdata = nullptr);

	virtual PackedStringArray get_configuration_warnings() const override;

	LightmapGI();
};

DECLARE_VARIANT_ENUM(LightmapGIData::ShadowmaskMode);
DECLARE_VARIANT_ENUM(LightmapGI::BakeQuality);
DECLARE_VARIANT_ENUM(LightmapGI::GenerateProbes);
DECLARE_VARIANT_ENUM(LightmapGI::BakeError);
DECLARE_VARIANT_ENUM(LightmapGI::EnvironmentMode);
