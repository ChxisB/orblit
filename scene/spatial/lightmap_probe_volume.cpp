/**************************************************************************/
/*  lightmap_probe_volume.cpp                                             */

#include "lightmap_probe_volume.h"

#include "core/math/aabb.h"
#include "core/math/delaunay_spatial.h"
#include "core/math/plane.h"

namespace {

const int LIGHTMAP_TETRAHEDRON_FACES[4][3] = { { 0, 1, 2 }, { 0, 2, 3 }, { 0, 1, 3 }, { 1, 2, 3 } };
// Every edge of a triangle fan over four corners, lowest corners first.
const int LIGHTMAP_TETRAHEDRON_EDGES[6][2] = { { 0, 1 }, { 0, 2 }, { 0, 3 }, { 1, 2 }, { 1, 3 }, { 2, 3 } };

class LightmapBSPBuilder {
	struct Simplex {
		int32_t vertices[4] = {};
		int32_t planes[4] = {};
	};

	// A child is a node index, a simplex stored as -(index + 1), or empty.
	struct Node {
		static constexpr int32_t EMPTY_LEAF = INT32_MIN;
		Plane plane;
		int32_t over = EMPTY_LEAF;
		int32_t under = EMPTY_LEAF;
	};

	struct Split {
		LocalVector<int32_t> over;
		LocalVector<int32_t> under;
	};

	struct Choice {
		Plane plane;
		float score = -1.0;
	};

	const LocalVector<Vector3> &points;
	LocalVector<Simplex> simplices;
	// Faces shared between simplices are listed once.
	LocalVector<Plane> planes;
	// The node that last scored each plane, so a node scores a plane once.
	LocalVector<int32_t> planes_tested;
	LocalVector<Node> nodes;

	int32_t _find_or_add_plane(const Plane &in_plane);
	[[nodiscard]] Plane _face_plane(const Simplex &in_simplex, int in_face) const;
	[[nodiscard]] AABB _simplex_bounds(int32_t in_simplex) const;
	[[nodiscard]] int _simplex_side(const Plane &in_plane, uint32_t in_simplex) const;
	[[nodiscard]] bool _is_separating(const Plane &in_plane, int32_t in_first, int32_t in_second) const;
	[[nodiscard]] float _score_plane(const Plane &in_plane, const LocalVector<int32_t> &in_indices) const;
	[[nodiscard]] Choice _choose_face_plane(const LocalVector<int32_t> &in_indices, int32_t in_node);
	[[nodiscard]] bool _find_separating_plane(int32_t in_first, int32_t in_second, Plane &r_plane) const;
	[[nodiscard]] Split _split(const Plane &in_plane, const LocalVector<int32_t> &in_indices) const;
	[[nodiscard]] Split _split_by_axis(const LocalVector<int32_t> &in_indices, Plane &r_plane) const;
	int32_t _add_branch(const LocalVector<int32_t> &in_indices);
	int32_t _add_node(const LocalVector<int32_t> &in_simplex_indices);
	[[nodiscard]] PackedInt32Array _pack_nodes() const;

public:
	LightmapBSPBuilder(const LocalVector<Vector3> &in_points, const Vector<Delaunay3D::OutputSimplex> &in_solved);

	// Builds the tree over every simplex and returns it packed.
	[[nodiscard]] PackedInt32Array build();
};

LightmapBSPBuilder::LightmapBSPBuilder(const LocalVector<Vector3> &in_points, const Vector<Delaunay3D::OutputSimplex> &in_solved) :
		points(in_points) {
	for (const Delaunay3D::OutputSimplex &solved : in_solved) {
		Simplex simplex;
		for (int i = 0; i < 4; i++) {
			simplex.vertices[i] = solved.points[i];
		}
		for (int face = 0; face < 4; face++) {
			simplex.planes[face] = _find_or_add_plane(_face_plane(simplex, face));
		}
		simplices.push_back(simplex);
	}
}

// Index of the plane, counting both facings as one.
int32_t LightmapBSPBuilder::_find_or_add_plane(const Plane &in_plane) {
	for (uint32_t i = 0; i < planes.size(); i++) {
		if (planes[i].is_equal_approx_any_side(in_plane)) {
			return i;
		}
	}
	planes.push_back(in_plane);
	return planes.size() - 1;
}

Plane LightmapBSPBuilder::_face_plane(const Simplex &in_simplex, int in_face) const {
	const int *corners = LIGHTMAP_TETRAHEDRON_FACES[in_face];
	return Plane(points[in_simplex.vertices[corners[0]]], points[in_simplex.vertices[corners[1]]], points[in_simplex.vertices[corners[2]]]);
}

AABB LightmapBSPBuilder::_simplex_bounds(int32_t in_simplex) const {
	const Simplex &simplex = simplices[in_simplex];
	AABB bounds;
	bounds.position = points[simplex.vertices[0]];
	for (int i = 1; i < 4; i++) {
		bounds.expand_to(points[simplex.vertices[i]]);
	}
	return bounds;
}

// 1 when the simplex is over the plane, -1 under, 0 across and -2 on it.
int LightmapBSPBuilder::_simplex_side(const Plane &in_plane, uint32_t in_simplex) const {
	int over = 0;
	int under = 0;
	for (const int32_t vertex : simplices[in_simplex].vertices) {
		const Vector3 point = points[vertex];
		// Found by experiment on scenes up to 1000x1000x100 meters. Any smaller and
		// some simplices seem to cross themselves, since planes lose precision.
		if (in_plane.has_point(point, 1.0 / (1 << 13))) {
			continue;
		}
		if (in_plane.is_point_over(point)) {
			over++;
		} else {
			under++;
		}
	}

	// Flat simplices are discarded earlier, so reaching this points at a fault.
	RETURN_VALUE_IF(under == 0 && over == 0, -2);
	if (under == 0) {
		return 1;
	}
	return over == 0 ? -1 : 0;
}

bool LightmapBSPBuilder::_is_separating(const Plane &in_plane, int32_t in_first, int32_t in_second) const {
	const int first_side = _simplex_side(in_plane, in_first);
	const int second_side = _simplex_side(in_plane, in_second);
	return (first_side == 1 && second_side == -1) || (first_side == -1 && second_side == 1);
}

// How evenly a plane divides the simplices while crossing few of them. Crossed
// simplices go into both subtrees and deepen the tree. 0 is no use and -1 means
// the plane says nothing at all.
float LightmapBSPBuilder::_score_plane(const Plane &in_plane, const LocalVector<int32_t> &in_indices) const {
	int over = 0;
	int under = 0;
	for (const int32_t index : in_indices) {
		const int side = _simplex_side(in_plane, index);
		if (side == -2) {
			continue;
		}
		if (side < 0) {
			under++;
		} else if (side > 0) {
			over++;
		}
	}
	// Most likely a flat simplex and rounding.
	if (under == 0 && over == 0) {
		return -1.0;
	}

	// Which side is which does not matter, so the larger one divides.
	if (under > over) {
		SWAP(under, over);
	}
	const float balance = float(under) / over;
	const float separation = float(over + under) / in_indices.size();
	return balance * separation * separation;
}

// The best of the simplices' own face planes.
LightmapBSPBuilder::Choice LightmapBSPBuilder::_choose_face_plane(const LocalVector<int32_t> &in_indices, int32_t in_node) {
	Choice best;
	for (const int32_t index : in_indices) {
		const Simplex &simplex = simplices[index];
		for (int face = 0; face < 4; face++) {
			int32_t &tested = planes_tested[simplex.planes[face]];
			if (tested == in_node) {
				continue;
			}
			tested = in_node;

			// This face's own plane, not the shared one. Rounding in the shared one
			// can make this very simplex look crossed.
			const Plane plane = _face_plane(simplex, face);
			const float score = _score_plane(plane, in_indices);
			if (score > best.score) {
				best.plane = plane;
				best.score = score;
			}
		}
	}
	return best;
}

// Tries planes through a corner of the first simplex and an edge of the second
// until one puts them on opposite sides.
bool LightmapBSPBuilder::_find_separating_plane(int32_t in_first, int32_t in_second, Plane &r_plane) const {
	const Simplex &first = simplices[in_first];
	const Simplex &second = simplices[in_second];
	for (const int32_t corner : first.vertices) {
		// Only edges before any shared corner are tried.
		int usable = 0;
		while (usable < 4 && second.vertices[usable] != corner) {
			usable++;
		}
		for (const int *edge : LIGHTMAP_TETRAHEDRON_EDGES) {
			if (edge[1] >= usable) {
				continue;
			}
			const Plane plane(points[corner], points[second.vertices[edge[0]]], points[second.vertices[edge[1]]]);
			// Corners in a line make no plane.
			if (plane != Plane() && _is_separating(plane, in_first, in_second)) {
				r_plane = plane;
				return true;
			}
		}
	}
	return false;
}

LightmapBSPBuilder::Split LightmapBSPBuilder::_split(const Plane &in_plane, const LocalVector<int32_t> &in_indices) const {
	Split split;
	for (const int32_t index : in_indices) {
		const int side = _simplex_side(in_plane, index);
		// A simplex lying on the plane belongs to neither side.
		if (side == -2) {
			continue;
		}
		if (side <= 0) {
			split.under.push_back(index);
		}
		if (side >= 0) {
			split.over.push_back(index);
		}
	}
	return split;
}

// Cuts along an axis when no plane separates anything, which means Delaunay
// broke down. Interpolation near the cut is a little worse, but nothing fails.
LightmapBSPBuilder::Split LightmapBSPBuilder::_split_by_axis(const LocalVector<int32_t> &in_indices, Plane &r_plane) const {
	PRINT_WARNING("Inconsistency found in triangulation while building BSP, probe interpolation quality may degrade a bit.");

	// The axis comes from the other simplices and the origin, the position from the first.
	AABB rest;
	for (uint32_t i = 1; i < in_indices.size(); i++) {
		rest.merge_with(_simplex_bounds(in_indices[i]));
	}
	const Vector3::Axis axis = Vector3::Axis(rest.get_longest_axis_index());

	r_plane = Plane();
	r_plane.normal[axis] = 1.0;
	r_plane.d = MIN(_simplex_bounds(in_indices[0]).get_center()[axis], 1e20f);

	Split split;
	// Simplex 0 goes under, even when another one is listed first.
	split.under.push_back(0);
	for (uint32_t i = 1; i < in_indices.size(); i++) {
		split.over.push_back(in_indices[i]);
	}
	return split;
}

int32_t LightmapBSPBuilder::_add_branch(const LocalVector<int32_t> &in_indices) {
	if (in_indices.is_empty()) {
		return Node::EMPTY_LEAF;
	}
	if (in_indices.size() == 1) {
		return -(in_indices[0] + 1);
	}
	return _add_node(in_indices);
}

// Appends the node that divides these simplices, then its subtrees.
int32_t LightmapBSPBuilder::_add_node(const LocalVector<int32_t> &in_simplex_indices) {
	RETURN_VALUE_IF(in_simplex_indices.size() < 2, -1);

	const int32_t node_index = nodes.size();
	nodes.push_back(Node());

	Choice best = _choose_face_plane(in_simplex_indices, node_index);
	// Two or three simplices often have no separating face between them.
	if (best.score == 0 && _find_separating_plane(in_simplex_indices[0], in_simplex_indices[1], best.plane)) {
		best.score = 1.0;
	}

	Split split = _split(best.plane, in_simplex_indices);
	if (best.score < 0.0 || split.over.size() == in_simplex_indices.size() || split.under.size() == in_simplex_indices.size()) {
		split = _split_by_axis(in_simplex_indices, best.plane);
	}

	Node node;
	node.plane = best.plane;
	node.under = _add_branch(split.under);
	node.over = _add_branch(split.over);
	nodes[node_index] = node;
	return node_index;
}

PackedInt32Array LightmapBSPBuilder::_pack_nodes() const {
	PackedInt32Array packed;
	packed.resize(nodes.size() * 6);
	int32_t *ints = packed.ptrw();
	float *floats = reinterpret_cast<float *>(ints);
	for (uint32_t i = 0; i < nodes.size(); i++) {
		const Node &node = nodes[i];
		floats[i * 6 + 0] = node.plane.normal.x;
		floats[i * 6 + 1] = node.plane.normal.y;
		floats[i * 6 + 2] = node.plane.normal.z;
		floats[i * 6 + 3] = node.plane.d;
		ints[i * 6 + 4] = node.over;
		ints[i * 6 + 5] = node.under;
	}
	return packed;
}

PackedInt32Array LightmapBSPBuilder::build() {
	planes_tested.resize(planes.size());
	for (int32_t &node : planes_tested) {
		node = 0x7FFFFFFF;
	}

	LocalVector<int32_t> every_simplex;
	for (uint32_t i = 0; i < simplices.size(); i++) {
		every_simplex.push_back(i);
	}
	_add_node(every_simplex);
	return _pack_nodes();
}

} // namespace

LightmapProbeVolume lightmap_build_probe_volume(const LocalVector<Vector3> &in_probes, const LightmapBakeProgress &in_progress) {
	in_progress.report(0.8, RTR("Generating Probe Volumes"), true);
	const Vector<Delaunay3D::OutputSimplex> solved = Delaunay3D::tetrahedralize(Vector<Vector3>(in_probes));

	LightmapProbeVolume volume;
	for (const Delaunay3D::OutputSimplex &simplex : solved) {
		for (int i = 0; i < 4; i++) {
			volume.tetrahedra.push_back(simplex.points[i]);
		}
	}

	LightmapBSPBuilder builder(in_probes, solved);
	in_progress.report(0.9, RTR("Generating Probe Acceleration Structures"), true);
	volume.bsp_tree = builder.build();
	return volume;
}
