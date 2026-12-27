/**************************************************************************/
/*  clipmap_mesh.h                                                        */

#pragma once

#include "core/containers/vector.h"
#include "core/math/vector3.h"

// A grid that is fine near the camera and reaches far, for ground and sea. It is
// built once and never changes. A vertex holds (i, level, j): the cell index and
// the level, both as floats. The vertex shader turns them into a position that
// follows the camera, so the CPU does no work per frame.
//
// Level k has cells of vertex_spacing * 2^k. Level 0 is a full square of
// CELLS by CELLS cells. Each later level is a ring of the same size with the
// middle left out, where the finer levels are drawn.
class ClipmapMesh final {
public:
	// Cells across one level. A multiple of 4, so the hole is whole cells.
	static constexpr int CELLS = 64;
	static constexpr int LEVELS = 8;

	struct Mesh {
		Vector<Vector3> vertices;
		Vector<int> indices;
	};

	static Mesh build();

	// The GLSL that places a vertex. Every shader that draws the mesh includes it.
	static constexpr const char *SHADER_FUNCTIONS = R"GLSL(
// Each level sits on the lattice of twice its cell size, so it only ever
// moves in whole steps. The vertices on the inner edge of a ring also take
// the step of the finer level, which closes the gap between the two.
vec2 clipmap_place(ivec2 index, int level, vec2 camera, float spacing, int cells) {
	float cell = spacing * float(1 << level);
	vec2 center = floor(camera / (2.0 * cell)) * 2.0 * cell;
	vec2 shift = vec2(0.0);
	if (level > 0 && max(abs(index.x), abs(index.y)) == cells / 4) {
		shift = round((floor(camera / cell) * cell - center) / cell);
	}
	return center + (vec2(index) + shift) * cell;
}

// The step to the two neighbors of an odd vertex on the outer edge of a level,
// or zero. Such a vertex has no partner on the coarser ring, so it takes their
// mean and both rings meet.
ivec2 clipmap_seam(ivec2 index, int cells) {
	int edge = cells / 2;
	if (abs(index.x) == edge && (index.y & 1) == 1) {
		return ivec2(0, 1);
	}
	if (abs(index.y) == edge && (index.x & 1) == 1) {
		return ivec2(1, 0);
	}
	return ivec2(0);
}
)GLSL";
};
