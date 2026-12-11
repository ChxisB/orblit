/**************************************************************************/
/*  lightmap_atlas_export.h                                               */

#pragma once

#include "core/variant/typed_array.h"
#include "scene/spatial/lightmap_gi.h"

// Where and how one set of baked slices is saved.
struct LightmapAtlasExport {
	// Path of the light data, without its extension.
	String base_name;
	bool is_shadowmask = false;
	// Set when the slices were baked above their saved resolution.
	bool downscale = false;
	float supersampling_factor = 1.0;
};

// Saves the slices as layered textures and loads them back into r_textures.
[[nodiscard]] LightmapGI::BakeError lightmap_export_atlas(const Ref<Lightmapper> &in_lightmapper, const LightmapAtlasExport &in_export, TypedArray<TextureLayered> &r_textures);
