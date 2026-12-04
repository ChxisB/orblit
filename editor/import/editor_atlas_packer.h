/**************************************************************************/
/*  editor_atlas_packer.h                                                 */

#pragma once

#include "core/containers/vector.h"
#include "core/math/vector2.h"
#include "core/math/vector2i.h"

class EditorAtlasPacker {
public:
	struct Chart {
		Vector<Vector2> vertices;
		struct Face {
			int vertex[3] = { 0 };
		};
		Vector<Face> faces;
		bool can_transpose = false;

		Vector2 final_offset;
		bool transposed = false;
	};

	// Places the charts in an atlas and reports its size. Cells of in_cell_resolution
	// pixels set how finely they interlock. Five parameters, as its callers expect.
	static void chart_pack(Vector<Chart> &io_charts, int &r_width, int &r_height, int in_atlas_max_size = 2048, int in_cell_resolution = 4);
};
