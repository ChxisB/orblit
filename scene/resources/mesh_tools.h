/**************************************************************************/
/*  mesh_tools.h                                                          */

#pragma once

#include "core/containers/span.h"
#include "core/typedefs.h"

#include <memory>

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

enum SimplifyOption : uint32_t {
	// Pieces of the mesh that touch no other piece are removed, smallest first, once their size is the cheapest error left.
	SIMPLIFY_PRUNE = 1 << 0,
	// Short edges collapse before long ones, so the triangles keep a similar size and shape at some cost in fit. The length counts in the error.
	SIMPLIFY_REGULARIZE = 1 << 1,
};

struct SimplifyMesh final {
	Span<uint32_t> indices;
	// Three floats for each vertex.
	const float *positions = nullptr;
	uint32_t vertex_count = 0;
	// attribute_weights.size() floats for each vertex, or null for none, with at most 32 attributes. The error also counts how far a
	// collapse moves each attribute. A weight of 1 prices a change of 1 in an attribute like a move of 3% of the mesh's extent.
	// The price grows with the square of the weight, and a weight of 0 skips the attribute.
	const float *attributes = nullptr;
	Span<float> attribute_weights;
};

struct SimplifyTarget final {
	// The simplifier stops at this many indices or fewer.
	uint32_t index_count = 0;
	// The simplifier stops before a collapse that moves the surface further than this, in units of the mesh's extent.
	float error = 0.0f;
	uint32_t options = 0;
};

// Collapses edges, cheapest first, until the target is met or no collapse is left that the error and the topology allow.
// Vertices at one position count as one, so a seam keeps its shape. A vertex on an open edge or on an edge of more than two
// faces never moves, and nor does a position that holds more than 16 sets of attributes. Triangles that have no area are dropped.
// Writes the triangles that remain to out_indices, which holds in_mesh.indices.size() and may be in_mesh.indices itself, and returns
// their index count. The result names the vertices of the input. Indices that name no vertex, or attributes that are missing,
// are reported and leave the indices as they were. out_error_arg, if not null, gets the error of the dearest collapse made, in units
// of the extent.
[[nodiscard]] uint32_t simplify(uint32_t *out_indices, const SimplifyMesh &in_mesh, const SimplifyTarget &in_target, float *out_error_arg);

// Simplifies one mesh in steps, each coarser than the last. The setup of the first step is paid once, so a chain of levels costs less
// than the same levels made one by one with simplify(). Make one with create_simplifier().
class MeshSimplifier {
public:
	MeshSimplifier() = default;
	// Used only through the pointer that create_simplifier returns, so it is neither copied nor moved.
	MeshSimplifier(const MeshSimplifier &) = delete;
	MeshSimplifier &operator=(const MeshSimplifier &) = delete;
	virtual ~MeshSimplifier() = default;

	// Collapses edges as simplify() does, from where the last call stopped, until in_index_count indices or fewer remain
	// or no collapse is left that the error and the topology allow. A call that names more indices than remain does nothing.
	virtual void simplify_to(uint32_t in_index_count) = 0;
	// Writes the triangles that remain to out_indices, which holds at least that many indices, and returns their count.
	// The mesh never grows, so a buffer as long as the input is always enough. The result names the vertices of the input.
	[[nodiscard]] virtual uint32_t write(uint32_t *out_indices) const = 0;
	// The error of the dearest collapse made so far, counted from the mesh the simplifier began with, in units of the extent.
	[[nodiscard]] virtual float get_error() const = 0;
};

// in_error_arg limits every collapse, as SimplifyTarget::error does. in_mesh is read during this call only. A mesh that simplify() would
// reject is reported, and the simplifier it returns leaves the indices as they were.
[[nodiscard]] std::unique_ptr<MeshSimplifier> create_simplifier(const SimplifyMesh &in_mesh, uint32_t in_options, float in_error_arg);

// The extent that errors are measured in: the longest side of the box around all in_vertex_count vertices, or 1 when the box has no size.
// An absolute error divided by this is a relative one.
[[nodiscard]] float get_simplify_scale(const float *in_positions, uint32_t in_vertex_count);

} // namespace MeshTools
