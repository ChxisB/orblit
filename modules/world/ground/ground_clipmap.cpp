/**************************************************************************/
/*  ground_clipmap.cpp                                                    */

#include "ground_clipmap.h"

#include "core/containers/local_vector.h"

namespace {

constexpr int HALF = GroundClipmap::CELLS / 2;
constexpr int QUARTER = GroundClipmap::CELLS / 4;
constexpr int SIDE = GroundClipmap::CELLS + 1;

// A cell is in the hole when the finer level draws it.
bool is_hole(int in_level, int in_i, int in_j) {
	return in_level > 0 && in_i >= -QUARTER && in_i < QUARTER && in_j >= -QUARTER && in_j < QUARTER;
}

// Hands out one vertex for each corner of a level, on first use.
class LevelVertices {
	LocalVector<Vector3> &vertices;
	LocalVector<int> ids;
	int level;

public:
	int get_id(int in_i, int in_j) {
		int &id = ids[(in_j + HALF) * SIDE + (in_i + HALF)];
		if (id < 0) {
			id = vertices.size();
			vertices.push_back(Vector3(in_i, level, in_j));
		}
		return id;
	}

	LevelVertices(LocalVector<Vector3> &in_vertices, int in_level) :
			vertices(in_vertices), level(in_level) {
		ids.resize(SIDE * SIDE);
		for (int &id : ids) {
			id = -1;
		}
	}
};

} // namespace

GroundClipmap::Mesh GroundClipmap::build() {
	LocalVector<Vector3> vertices;
	LocalVector<int> indices;
	for (int level = 0; level < LEVELS; level++) {
		LevelVertices corners(vertices, level);
		for (int j = -HALF; j < HALF; j++) {
			for (int i = -HALF; i < HALF; i++) {
				if (is_hole(level, i, j)) {
					continue;
				}
				const int a = corners.get_id(i, j);
				const int b = corners.get_id(i + 1, j);
				const int c = corners.get_id(i, j + 1);
				const int d = corners.get_id(i + 1, j + 1);
				// Clockwise seen from above, the front face. The diagonal runs from b to c.
				indices.push_back(a);
				indices.push_back(b);
				indices.push_back(c);
				indices.push_back(b);
				indices.push_back(d);
				indices.push_back(c);
			}
		}
	}
	Mesh mesh;
	mesh.vertices = Vector<Vector3>(vertices);
	mesh.indices = Vector<int>(indices);
	return mesh;
}
