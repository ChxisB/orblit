/**************************************************************************/
/*  lightmap_gi_data.h                                                    */

#pragma once

#include "core/io/resource.h"
#include "scene/resources/texture.h"

// Baked lightmap results: the atlases, which nodes use them and the probes that
// light everything else.
class LightmapGIData : public Resource {
	ORBLIT_CLASS(LightmapGIData, Resource);
	RES_BASE_EXTENSION("lmbake")

public:
	enum ShadowmaskMode { SHADOWMASK_MODE_NONE,
		SHADOWMASK_MODE_REPLACE,
		SHADOWMASK_MODE_OVERLAY,
		SHADOWMASK_MODE_ONLY };

	struct CaptureData {
		AABB bounds;
		bool interior = false;
		PackedVector3Array points;
		PackedColorArray sh;
		PackedInt32Array tetrahedra;
		PackedInt32Array bsp_tree;
		float baked_exposure = 1.0;
		uint32_t lightprobe_hash = 0;
	};

private:
	struct User {
		EntityPath path;
		int32_t sub_instance = 0;
		Rect2 uv_scale;
		int slice_index = 0;
	};

	// The atlases as saved, and the one layered texture the renderer samples.
	struct Atlas {
		TypedArray<TextureLayered> parts;
		Ref<TextureLayered> combined;

		RID texture_rid() const { return combined.is_valid() ? combined->get_rid() : RID(); }
	};

	Vector<User> users;

	Atlas light_atlas;
	Atlas shadowmask_atlas;

	RID lightmap;
	bool uses_spherical_harmonics = false;
	bool uses_packed_directional = false;

	AABB bounds;
	bool interior = false;
	float baked_exposure = 1.0;
	uint32_t lightprobe_hash = 0;

	void _set_user_data(const Array &in_data_arg);
	Array _get_user_data() const;

	void _set_probe_data(const Dictionary &in_data_arg);
	Dictionary _get_probe_data() const;

	void _combine_atlas(Atlas &r_atlas, void (LightmapGIData::*in_upload)());
	void _upload_light_textures();
	void _upload_shadowmask_textures();
	void _upload_probes(const CaptureData &in_data);

protected:
	static void register_members();

public:
	void add_user(const EntityPath &in_path, const Rect2 &in_uv_scale, int in_slice_index, int32_t in_sub_instance = -1);
	int get_user_count() const { return users.size(); }
	EntityPath get_user_path(int in_user) const;
	int32_t get_user_sub_instance(int in_user) const;
	Rect2 get_user_lightmap_uv_scale(int in_user) const;
	int get_user_lightmap_slice_index(int in_user) const;
	void clear_users() { users.clear(); }
	void clear() { users.clear(); }

	void set_lightmap_textures(const TypedArray<TextureLayered> &in_data_arg);
	TypedArray<TextureLayered> get_lightmap_textures() const { return light_atlas.parts; }

	void set_shadowmask_textures(const TypedArray<TextureLayered> &in_data_arg);
	TypedArray<TextureLayered> get_shadowmask_textures() const { return shadowmask_atlas.parts; }
	void clear_shadowmask_textures();
	[[nodiscard]] bool has_shadowmask_textures() const { return !shadowmask_atlas.parts.is_empty() && shadowmask_atlas.combined.is_valid(); }

	void set_uses_spherical_harmonics(bool in_enable);
	bool is_using_spherical_harmonics() const { return uses_spherical_harmonics; }

	void _set_uses_packed_directional(bool in_enable) { uses_packed_directional = in_enable; }
	bool _is_using_packed_directional() const { return uses_packed_directional; }

	void update_shadowmask_mode(ShadowmaskMode in_mode);
	ShadowmaskMode get_shadowmask_mode() const;
	void update_specular_intensity(float in_specular_intensity);

	void set_capture_data(const CaptureData &in_data);
	PackedVector3Array get_capture_points() const;
	PackedInt32Array get_capture_tetrahedra() const;
	PackedInt32Array get_capture_bsp_tree() const;
	PackedColorArray get_capture_sh() const;
	AABB get_capture_bounds() const { return bounds; }
	bool is_interior() const { return interior; }
	float get_baked_exposure() const { return baked_exposure; }
	uint32_t get_lightprobe_hash() const { return lightprobe_hash; }

	virtual RID get_rid() const override { return lightmap; }

	LightmapGIData();
	~LightmapGIData();
};

DECLARE_VARIANT_ENUM(LightmapGIData::ShadowmaskMode);
