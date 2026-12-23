/**************************************************************************/
/*  lightmap_bake_geometry.h                                              */

#pragma once

#include "core/io/image.h"
#include "core/variant/typed_array.h"
#include "scene/spatial/lightmap_bake_scene.h"
#include "scene/spatial/lightmapper.h"

// Lightmap resolution of one mesh. It is zero when the scales shrink it to nothing.
[[nodiscard]] Size2i lightmap_bake_size(Size2i in_hint, float in_mesh_scale, float in_texel_scale, double in_density);

// The mesh's materials drawn over its second UV set, one image per bake channel.
[[nodiscard]] TypedArray<Image> lightmap_render_uv2(const LightmapBakeMesh &in_mesh, const Size2i &in_size);

// What the lightmapper needs from one mesh. r_bounds grows to hold its triangles.
[[nodiscard]] Lightmapper::MeshData lightmap_mesh_data(const LightmapBakeMesh &in_mesh, const TypedArray<Image> &in_images, const Size2i &in_size, AABB &r_bounds);
