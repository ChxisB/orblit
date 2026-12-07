/**************************************************************************/
/*  voxel_mesher.h                                                        */

#pragma once

#include "voxel_chunk.h"
#include "voxel_palette.h"

#include "core/containers/hash_set.h"
#include "core/containers/local_vector.h"
#include "core/math/color.h"
#include "core/math/vector3.h"
#include "core/math/vector3i.h"

// How a mesh looks beyond the shape of the surface. The default is the smooth mesh.
struct VoxelMeshStyle {
	// Gives each triangle its own three vertices and the normal of its face.
	bool flat = false;
	// Moves each vertex by up to half of this many voxels along each axis, from a hash of its
	// global cell. Zero leaves the vertices where the samples put them.
	float jitter = 0.0f;
	// The global cell of the chunk's first cell, in cells of the mesh being built. It makes the
	// jitter of a cell the same in every chunk that holds the cell.
	Vector3i cell_origin;
	// Colors the faces of a flat mesh by height and slope. A smooth mesh has no faces to color,
	// so it ignores the palette.
	const VoxelPalette *palette = nullptr;
};

// Builds the surface of one chunk from its 18 cubed padded samples with surface nets: one vertex
// in each cell the surface crosses, one quad for each grid edge it crosses. A chunk makes the
// quads of the edges that start inside it, and reads one sample beyond each face, so two chunks
// share every vertex position and the seams have no cracks. Normals come from the eight samples
// of the cell, so they need nothing from the next chunk either. Triangles wind clockwise seen
// from outside, as the renderer expects.
// The buffers keep their capacity between builds. A mesher builds one chunk at a time.
class VoxelMesher {
public:
	struct Output {
		LocalVector<Vector3> vertices;
		LocalVector<Vector3> normals;
		LocalVector<int32_t> indices;
		// One color for each vertex, or none when the style has no palette.
		LocalVector<Color> colors;
		// The indices before any skirt, which are the surface itself.
		uint32_t surface_index_count = 0;
	};

private:
	static constexpr int P = VoxelChunk::PADDED;
	static constexpr int CELLS = P - 1;

	LocalVector<int32_t> cell_vertex; // Vertex of each cell, or -1.
	LocalVector<int32_t> skirt_vertex; // Skirt vertex of each vertex, or -1.
	HashSet<uint64_t> edges; // Directed edges of the surface.
	Output output;
	Output flat;
	const int16_t *grid = nullptr;
	float scale = 1.0f;
	VoxelMeshStyle style;

	int16_t sample(int in_x_arg, int in_y_arg, int in_z) const { return grid[(in_z * P + in_y_arg) * P + in_x_arg]; }
	static int cell_index(int in_x_arg, int in_y_arg, int in_z) { return (in_z * CELLS + in_y_arg) * CELLS + in_x_arg; }
	void add_cell_vertex(int in_x_arg, int in_y_arg, int in_z);
	void add_corner_quads(int in_x_arg, int in_y_arg, int in_z);
	static uint64_t edge_key(int32_t in_from, int32_t in_to) { return (uint64_t(uint32_t(in_from)) << 32) | uint32_t(in_to); }
	void add_skirts(float in_depth);
	void add_skirt_vertex(int32_t in_vertex, float in_depth);
	void add_skirt_quad(int32_t in_from, int32_t in_to);

public:
	// `in_voxel_size` is the size of a voxel in the units of the vertices. A skirt depth above zero
	// hangs a wall of that depth from every open edge of the surface, against the normal, which
	// hides the crack where this chunk meets a chunk of another level of detail.
	const Output &build(const int16_t *in_padded, float in_voxel_size, float in_skirt_depth = 0.0f, const VoxelMeshStyle &in_style = VoxelMeshStyle());

	// Unwelds every triangle of `in_source` into three vertices that carry the normal of the
	// face, so the indices run in order. A triangle with no area keeps the normal of its first
	// vertex. The winding and `surface_index_count` stay.
	static void flatten(const Output &in_source, Output &out_flat_arg);

	// Gives every vertex of a flat mesh the palette color of its face. `in_origin_height` is the
	// height of the mesh's local zero. A skirt takes the color of level ground at the height it
	// hangs from, so a wall at a seam does not show as a cliff.
	static void color_faces(Output &out_flat_arg, const VoxelPalette &in_palette, float in_origin_height);

	// The offset of the vertex in a global cell, each axis from -0.5 up to 0.5 voxels. It is a
	// function of the cell alone, so two chunks that hold the cell agree.
	static Vector3 jitter_offset(const Vector3i &in_cell);
};
