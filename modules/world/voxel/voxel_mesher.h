/**************************************************************************/
/*  voxel_mesher.h                                                        */

#pragma once

#include "voxel_chunk.h"

#include "core/containers/local_vector.h"
#include "core/math/vector3.h"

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
	};

private:
	static constexpr int P = VoxelChunk::PADDED;
	static constexpr int CELLS = P - 1;

	LocalVector<int32_t> cell_vertex; // Vertex of each cell, or -1.
	Output output;
	const int16_t *grid = nullptr;
	float scale = 1.0f;

	int16_t sample(int p_x, int p_y, int p_z) const { return grid[(p_z * P + p_y) * P + p_x]; }
	static int cell_index(int p_x, int p_y, int p_z) { return (p_z * CELLS + p_y) * CELLS + p_x; }
	void add_cell_vertex(int p_x, int p_y, int p_z);
	void add_corner_quads(int p_x, int p_y, int p_z);

public:
	// `p_voxel_size` is the size of a voxel in the units of the vertices.
	const Output &build(const int16_t *p_padded, float p_voxel_size);
};
