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

} // namespace MeshTools
