/**************************************************************************/
/*  mesh_tools.h                                                          */

#pragma once

#include "core/containers/span.h"
#include "core/typedefs.h"

// Index and vertex work on plain arrays, for SurfaceTool and the importers.
namespace MeshTools {

inline constexpr uint32_t UNUSED_VERTEX = UINT32_MAX;

// Fills r_remap with one entry per vertex: its place among the unique vertices, in the order the indices first name them.
// A vertex no index names gets UNUSED_VERTEX. Returns the count of unique vertices.
[[nodiscard]] uint32_t generate_vertex_remap(uint32_t *r_remap, Span<uint32_t> p_indices, Span<uint8_t> p_vertices, uint32_t p_vertex_size);

// Writes each used vertex to its place in r_destination, which may be p_vertices itself.
void remap_vertices(uint8_t *r_destination, Span<uint8_t> p_vertices, uint32_t p_vertex_size, Span<uint32_t> p_remap);

// r_destination may be p_indices itself.
void remap_indices(uint32_t *r_destination, Span<uint32_t> p_indices, Span<uint32_t> p_remap);

// Writes the triangles of p_indices to r_destination in an order that reuses vertices still in the GPU's post transform cache.
// r_destination may be p_indices itself.
void optimize_vertex_cache(uint32_t *r_destination, Span<uint32_t> p_indices, uint32_t p_vertex_count);

// Fills r_remap, p_vertex_count long, with each vertex's place in the order the indices first name it, so the GPU reads vertices in order.
// A vertex no index names gets UNUSED_VERTEX. Returns the count of used vertices.
[[nodiscard]] uint32_t optimize_vertex_fetch_remap(uint32_t *r_remap, Span<uint32_t> p_indices, uint32_t p_vertex_count);

// One vertex as the tangent generator reads it. The normal is unit length.
struct TangentVertex final {
	float position[3];
	float normal[3];
	float uv[2];
};
static_assert(sizeof(TangentVertex) == 8 * sizeof(float), "Vertices are hashed as bytes, so they hold no padding.");

// Writes four floats for each index to r_tangents: the unit tangent, then w, which is 1 or -1.
// The bitangent is cross(normal, tangent) * w, and w is -1 where the UVs mirror the face.
// Corners whose vertices have equal positions, normals and UVs on faces that face the same way in UV space share one tangent,
// the sum of their face tangents weighted by the angle at the corner.
void generate_tangents(float *r_tangents, Span<uint32_t> p_indices, Span<TangentVertex> p_vertices);

// The same for vertices that no index shares. Every three vertices are a triangle, and r_tangents holds four floats for each vertex.
void generate_tangents(float *r_tangents, Span<TangentVertex> p_vertices);

} // namespace MeshTools
