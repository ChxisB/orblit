/**************************************************************************/
/*  ground_clipmap.h                                                      */

#pragma once

#include "core/containers/vector.h"
#include "core/math/vector3.h"

// The mesh that draws a Ground3D. It is built once and never changes. A
// vertex holds (i, level, j): the cell index and the level, both as floats.
// The vertex shader turns them into a position that follows the camera, so
// the CPU does no work per frame.
//
// Level k has cells of vertex_spacing * 2^k. Level 0 is a full square of
// CELLS by CELLS cells. Each later level is a ring of the same size with the
// middle left out, where the finer levels are drawn.
class GroundClipmap final {
public:
	// Cells across one level. A multiple of 4, so the hole is whole cells.
	static constexpr int CELLS = 64;
	static constexpr int LEVELS = 8;

	struct Mesh {
		Vector<Vector3> vertices;
		Vector<int> indices;
	};

	static Mesh build();
};
