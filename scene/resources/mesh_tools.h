/**************************************************************************/
/*  mesh_tools.h                                                          */

#pragma once

#include "core/containers/span.h"
#include "core/typedefs.h"

// Index and vertex work on plain arrays, for SurfaceTool and the importers.
namespace MeshTools {

inline constexpr uint32_t UNUSED_VERTEX = UINT32_MAX;

// Fills out_remap with one entry per vertex: its place among the unique vertices, in the order the indices first name them.
// A vertex no index names gets UNUSED_VERTEX. Returns the count of unique vertices.
[[nodiscard]] uint32_t generate_vertex_remap(uint32_t *out_remap, Span<uint32_t> in_indices_arg, Span<uint8_t> in_vertices, uint32_t in_vertex_size);

// Writes each used vertex to its place in out_destination, which may be in_vertices itself.
void remap_vertices(uint8_t *out_destination, Span<uint8_t> in_vertices, uint32_t in_vertex_size, Span<uint32_t> in_remap);

// out_destination may be in_indices_arg itself.
void remap_indices(uint32_t *out_destination, Span<uint32_t> in_indices_arg, Span<uint32_t> in_remap);

// Writes the triangles of in_indices_arg to out_destination in an order that reuses vertices still in the GPU's post transform cache.
// out_destination may be in_indices_arg itself.
void optimize_vertex_cache(uint32_t *out_destination, Span<uint32_t> in_indices_arg, uint32_t in_vertex_count);

// Fills out_remap, in_vertex_count long, with each vertex's place in the order the indices first name it, so the GPU reads vertices in order.
// A vertex no index names gets UNUSED_VERTEX. Returns the count of used vertices.
[[nodiscard]] uint32_t optimize_vertex_fetch_remap(uint32_t *out_remap, Span<uint32_t> in_indices_arg, uint32_t in_vertex_count);

// One vertex as the tangent generator reads it. The normal is unit length.
struct TangentVertex final {
	float position[3];
	float normal[3];
	float uv[2];
};
static_assert(sizeof(TangentVertex) == 8 * sizeof(float), "Vertices are hashed as bytes, so they hold no padding.");

// Writes four floats for each index to out_tangents_arg: the unit tangent, then w, which is 1 or -1.
// The bitangent is cross(normal, tangent) * w, and w is -1 where the UVs mirror the face.
// Corners whose vertices have equal positions, normals and UVs on faces that face the same way in UV space share one tangent,
// the sum of their face tangents weighted by the angle at the corner.
void generate_tangents(float *out_tangents_arg, Span<uint32_t> in_indices_arg, Span<TangentVertex> in_vertices);

// The same for vertices that no index shares. Every three vertices are a triangle, and out_tangents_arg holds four floats for each vertex.
void generate_tangents(float *out_tangents_arg, Span<TangentVertex> in_vertices);

} // namespace MeshTools
