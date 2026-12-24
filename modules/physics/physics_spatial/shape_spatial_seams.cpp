/**************************************************************************/
/*  shape_spatial_seams.cpp                                               */

#include "core/config/project_settings.h"
#include "core/containers/sort_array.h"

#include "modules/physics/physics_spatial/shape_spatial.h"

// Finds the seams of meshes and height maps, the edges inside a flat or hollow surface that no body should catch on.

namespace {

// One edge of one face. Its ends are vertex numbers, ordered so that the same edge of the next face reads the same.
struct SeamEdge {
	uint64_t key = 0; // Hash of both ends. Most comparisons end here and never read a vertex.
	int from = 0;
	int to = 0;
	int slot = 0; // Face number times three, plus the edge number.
};

struct SeamEdgeOrder {
	const Vector3 *vertices = nullptr;

	bool operator()(const SeamEdge &in_a_arg, const SeamEdge &in_b_arg) const {
		if (in_a_arg.key != in_b_arg.key) {
			return in_a_arg.key < in_b_arg.key;
		}
		const Vector3 &a_from = vertices[in_a_arg.from];
		const Vector3 &b_from = vertices[in_b_arg.from];
		if (a_from != b_from) {
			return a_from < b_from;
		}
		return vertices[in_a_arg.to] < vertices[in_b_arg.to];
	}

	bool same_edge(const SeamEdge &in_a_arg, const SeamEdge &in_b_arg) const {
		return in_a_arg.key == in_b_arg.key && vertices[in_a_arg.from] == vertices[in_b_arg.from] && vertices[in_a_arg.to] == vertices[in_b_arg.to];
	}
};

} // namespace

OrblitSeamRule3D OrblitSeamRule3D::from_settings() {
	OrblitSeamRule3D rule;
	rule.enabled = GET_PROJECT_SETTING("physics/spatial/collisions/internal_edge_removal");
	rule.flat_cos = Math::cos(real_t(GET_PROJECT_SETTING("physics/spatial/collisions/active_edge_threshold")));
	return rule;
}

bool OrblitSeamRule3D::is_real_edge(const Vector3 &in_normal_a, const Vector3 &in_normal_b, const Vector3 &in_on_edge, const Vector3 &in_far_b) const {
	constexpr real_t FOLDED_COS = -0.99;
	const real_t cos_angle = in_normal_a.dot(in_normal_b);
	if (cos_angle < FOLDED_COS) {
		return true;
	}
	const bool convex = (in_far_b - in_on_edge).dot(in_normal_a) < 0.0;
	return convex && cos_angle < flat_cos;
}

void OrblitConcavePolygonShape3D::_find_seams() {
	const OrblitSeamRule3D rule = OrblitSeamRule3D::from_settings();
	if (!rule.enabled) {
		return;
	}
	const Vector3 *vertex = vertices.ptr();
	LocalVector<SeamEdge> edges;
	edges.reserve(faces.size() * 3);
	for (int face = 0; face < faces.size(); face++) {
		for (int edge = 0; edge < 3; edge++) {
			SeamEdge found;
			found.from = faces[face].indices[edge];
			found.to = faces[face].indices[(edge + 1) % 3];
			found.slot = face * 3 + edge;
			if (vertex[found.to] < vertex[found.from]) {
				SWAP(found.from, found.to);
			}
			found.key = (uint64_t(vertex[found.from].hash()) << 32) | vertex[found.to].hash();
			edges.push_back(found);
		}
	}

	SortArray<SeamEdge, SeamEdgeOrder> sorter;
	sorter.compare.vertices = vertex;
	sorter.sort(edges.ptr(), edges.size());

	// shortcut: only an edge of exactly two faces can be a seam, and the match is on exact vertex positions, so a
	// mesh that is not welded keeps every edge, weld it in the importer if that shows.
	Face *face_data = faces.ptrw();
	bool found_seam = false;
	uint32_t at = 0;
	while (at < edges.size()) {
		uint32_t end = at + 1;
		while (end < edges.size() && sorter.compare.same_edge(edges[at], edges[end])) {
			end++;
		}
		if (end - at == 2) {
			const SeamEdge &a = edges[at];
			const SeamEdge &b = edges[at + 1];
			const Face &face_a = face_data[a.slot / 3];
			const Face &face_b = face_data[b.slot / 3];
			const Vector3 &far_b = vertex[face_b.indices[(b.slot % 3 + 2) % 3]];
			if (!rule.is_real_edge(face_a.normal, face_b.normal, vertex[a.from], far_b)) {
				face_data[a.slot / 3].active_features &= uint8_t(~(1 << (a.slot % 3)));
				face_data[b.slot / 3].active_features &= uint8_t(~(1 << (b.slot % 3)));
				found_seam = true;
			}
		}
		at = end;
	}

	// Without a seam every corner keeps a real edge.
	if (found_seam) {
		_find_seam_corners();
	}
}

// A corner is a seam when no real edge of any face touches it. One face can see only its own two edges at a corner,
// and the real edge may belong to its neighbor. Corners are matched by hash. A clash only keeps a corner real.
void OrblitConcavePolygonShape3D::_find_seam_corners() {
	const Vector3 *vertex = vertices.ptr();
	Vector<uint32_t> real_corners;
	for (const Face &face : faces) {
		for (int edge = 0; edge < 3; edge++) {
			if (face.active_features & (1 << edge)) {
				real_corners.push_back(vertex[face.indices[edge]].hash());
				real_corners.push_back(vertex[face.indices[(edge + 1) % 3]].hash());
			}
		}
	}
	real_corners.sort();

	Face *face_data = faces.ptrw();
	for (int face = 0; face < faces.size(); face++) {
		for (int corner = 0; corner < 3; corner++) {
			const uint32_t hash = vertex[face_data[face].indices[corner]].hash();
			const int found = real_corners.bsearch(hash, true);
			if (found == real_corners.size() || real_corners[found] != hash) {
				face_data[face].active_features &= uint8_t(~(1 << (3 + corner)));
			}
		}
	}
}

namespace {

constexpr uint8_t FEATURE_EDGE_X = 1 << 0;
constexpr uint8_t FEATURE_EDGE_Z = 1 << 1;
constexpr uint8_t FEATURE_DIAGONAL = 1 << 2;
constexpr uint8_t FEATURE_CORNER = 1 << 3;

struct FeatureSource {
	int dx;
	int dz;
	uint8_t bit;
};

// Where each of the six feature bits of a face comes from: three edges in order, then three corners.
constexpr FeatureSource LOWER_FEATURES[6] = { { 0, 0, FEATURE_EDGE_X }, { 0, 0, FEATURE_DIAGONAL }, { 0, 0, FEATURE_EDGE_Z }, { 0, 0, FEATURE_CORNER }, { 1, 0, FEATURE_CORNER }, { 0, 1, FEATURE_CORNER } };
constexpr FeatureSource UPPER_FEATURES[6] = { { 1, 0, FEATURE_EDGE_Z }, { 0, 1, FEATURE_EDGE_X }, { 0, 0, FEATURE_DIAGONAL }, { 1, 0, FEATURE_CORNER }, { 1, 1, FEATURE_CORNER }, { 0, 1, FEATURE_CORNER } };

// The edges and diagonals that meet at a point, as offsets of the point that stores them.
constexpr FeatureSource POINT_EDGES[6] = { { 0, 0, FEATURE_EDGE_X }, { -1, 0, FEATURE_EDGE_X }, { 0, 0, FEATURE_EDGE_Z }, { 0, -1, FEATURE_EDGE_Z }, { -1, 0, FEATURE_DIAGONAL }, { 0, -1, FEATURE_DIAGONAL } };

} // namespace

// The lower triangle of a cell is p00, p10, p01 and the upper one is p10, p11, p01, as in cull.
OrblitHeightMapShape3D::Triangle OrblitHeightMapShape3D::_get_triangle(int in_x_arg, int in_z, bool in_upper) const {
	Triangle triangle;
	if (in_x_arg < 0 || in_z < 0 || in_x_arg >= width - 1 || in_z >= depth - 1) {
		return triangle;
	}
	constexpr int LOWER[3][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 } };
	constexpr int UPPER[3][2] = { { 1, 0 }, { 1, 1 }, { 0, 1 } };
	const int (*corners)[2] = in_upper ? UPPER : LOWER;
	triangle.valid = true;
	for (int i = 0; i < 3; i++) {
		_get_point(in_x_arg + corners[i][0], in_z + corners[i][1], triangle.vertex[i]);
		triangle.valid = triangle.valid && triangle.vertex[i].is_finite();
	}
	if (triangle.valid) {
		triangle.normal = Plane(triangle.vertex[0], triangle.vertex[1], triangle.vertex[2]).normal;
	}
	return triangle;
}

void OrblitHeightMapShape3D::_fill_row(int in_z, CellRow &out_row_arg) const {
	out_row_arg.lower.resize(width + 1);
	out_row_arg.upper.resize(width + 1);
	for (int x = 0; x < width; x++) {
		out_row_arg.lower[x + 1] = _get_triangle(x, in_z, false);
		out_row_arg.upper[x + 1] = _get_triangle(x, in_z, true);
	}
}

uint8_t OrblitHeightMapShape3D::_get_edge_bits(int in_x_arg, const CellRow &in_row_arg, const CellRow &in_below, const OrblitSeamRule3D &in_rule) const {
	// An edge next to a hole or the rim of the grid is always real.
	const auto is_real_grid_edge = [&in_rule](const Triangle &in_a_arg, const Triangle &in_b_arg, const Vector3 &in_on_edge, const Vector3 &in_far_b) {
		return !in_a_arg.valid || !in_b_arg.valid || in_rule.is_real_edge(in_a_arg.normal, in_b_arg.normal, in_on_edge, in_far_b);
	};
	const Triangle &lower = in_row_arg.lower[in_x_arg + 1];
	const Triangle &upper = in_row_arg.upper[in_x_arg + 1];
	const Triangle &under = in_below.upper[in_x_arg + 1];
	const Triangle &left = in_row_arg.upper[in_x_arg];
	uint8_t bits = 0;
	if (is_real_grid_edge(lower, under, lower.vertex[0], under.vertex[0])) {
		bits |= FEATURE_EDGE_X;
	}
	if (is_real_grid_edge(lower, left, lower.vertex[0], left.vertex[2])) {
		bits |= FEATURE_EDGE_Z;
	}
	if (is_real_grid_edge(lower, upper, lower.vertex[1], upper.vertex[1])) {
		bits |= FEATURE_DIAGONAL;
	}
	return bits;
}

// A point off the grid counts as real, so the rim of the map keeps its corners.
bool OrblitHeightMapShape3D::_has_real_feature(int in_x_arg, int in_z, uint8_t in_bit) const {
	if (in_x_arg < 0 || in_z < 0 || in_x_arg >= width || in_z >= depth) {
		return true;
	}
	return (real_features[in_z * width + in_x_arg] & in_bit) != 0;
}

void OrblitHeightMapShape3D::_find_seams() {
	const OrblitSeamRule3D rule = OrblitSeamRule3D::from_settings();
	real_features.resize(width * depth);
	if (!rule.enabled) {
		real_features.fill(0xFF);
		return;
	}
	uint8_t *bits = real_features.ptrw();
	// Each triangle is built once. The row under the first row is off the grid, so it stays invalid.
	CellRow rows[2];
	rows[1].lower.resize(width + 1);
	rows[1].upper.resize(width + 1);
	for (int z = 0; z < depth; z++) {
		CellRow &row = rows[z % 2];
		_fill_row(z, row);
		for (int x = 0; x < width; x++) {
			bits[z * width + x] = _get_edge_bits(x, row, rows[(z + 1) % 2], rule);
		}
	}
	// A corner is a seam when no real edge touches it.
	for (int z = 0; z < depth; z++) {
		for (int x = 0; x < width; x++) {
			for (const FeatureSource &edge : POINT_EDGES) {
				if (_has_real_feature(x + edge.dx, z + edge.dz, edge.bit)) {
					bits[z * width + x] |= FEATURE_CORNER;
					break;
				}
			}
		}
	}
}

uint8_t OrblitHeightMapShape3D::_get_face_features(int in_x_arg, int in_z, bool in_upper) const {
	const FeatureSource *sources = in_upper ? UPPER_FEATURES : LOWER_FEATURES;
	uint8_t features = 0;
	for (int i = 0; i < 6; i++) {
		const uint8_t stored = real_features[(in_z + sources[i].dz) * width + in_x_arg + sources[i].dx];
		if ((stored & sources[i].bit) != 0) {
			features |= uint8_t(1 << i);
		}
	}
	return features;
}
