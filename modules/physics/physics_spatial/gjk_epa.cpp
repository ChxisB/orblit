/**************************************************************************/
/*  gjk_epa.cpp                                                           */

#include "gjk_epa.h"

/*
Bullet Continuous Collision Detection and Physics Library
Copyright (c) 2003-2008 Erwin Coumans  http://continuousphysics.com/Bullet/

This software is provided 'as-is', without any express or implied warranty.
In no event will the authors be held liable for any damages arising from the
use of this software.
Permission is granted to anyone to use this software for any purpose,
including commercial applications, and to alter it and redistribute it
freely,
subject to the following restrictions:

1. The origin of this software must not be misrepresented; you must not
claim that you wrote the original software. If you use this software in a
product, an acknowledgment in the product documentation would be appreciated
but is not required.
2. Altered source versions must be plainly marked as such, and must not be
misrepresented as being the original software.
3. This notice may not be removed or altered from any source distribution.
*/

/*
GJK-EPA collision solver by Nathanael Presson, 2008
*/

// The solver below follows Bullet's GJK-EPA2 collision solver. This file is an altered version of
// that source. It has been restructured and changed, so it is not the original Bullet code.
//
// Two shapes A and B overlap when the origin lies inside their Minkowski difference A - B, the set
// of all a - b. GJK walks a small simplex (up to a tetrahedron) of points of that set towards the
// origin. If the simplex reaches the origin the shapes overlap. Otherwise its closest point to the
// origin gives the distance. For overlapping shapes, EPA grows the simplex into a convex hull of
// the difference. The hull face closest to the origin gives the penetration depth and direction.

namespace gjk_epa_parts {

constexpr int kGjkMaxIterations = 128;
// How close the simplex must come to the best possible distance before the search stops.
constexpr real_t kGjkAccuracy = 0.0001;
// A closest point nearer to the origin than this counts as touching it.
constexpr real_t kGjkMinDistance = 0.0001;
// A new support point within this squared distance of a recent one means no progress.
constexpr real_t kGjkDuplicateEpsilon = 0.0001;

constexpr int kEpaMaxVertices = 128;
constexpr int kEpaMaxFaces = kEpaMaxVertices * 2;
constexpr int kEpaMaxIterations = 255;
// The hull stops growing when a new support point improves on the best face by less than this.
constexpr real_t kEpaAccuracy = 0.00001;
// Tolerance for a new point lying on the plane of a face.
constexpr real_t kEpaPlaneEpsilon = 0.00001;

// Triangle corner that follows corner i, so an edge i runs from corner i to corner kNextCorner[i].
constexpr int kNextCorner[3] = { 1, 2, 0 };
constexpr int kPreviousCorner[3] = { 2, 0, 1 };

// One of the two shapes with the pose and margin it is tested with.
struct ShapeSide {
	const OrblitShape3D *shape;
	Transform3D transform;
	real_t margin;
};

// The set of all a - b for a in shape A and b in shape B, known only through its support function.
class MinkowskiDifference {
public:
	MinkowskiDifference(const ShapeSide &in_side_a, const ShapeSide &in_side_b) :
			side_a(in_side_a),
			side_b(in_side_b),
			uses_margin(in_side_a.margin > 0.0 || in_side_b.margin > 0.0) {}

	// Farthest point of shape A in a world space direction.
	_FORCE_INLINE_ Vector3 support_a(const Vector3 &in_direction) const {
		return support_of(side_a, in_direction);
	}

	_FORCE_INLINE_ Vector3 support_b(const Vector3 &in_direction) const {
		return support_of(side_b, in_direction);
	}

	// Farthest point of A - B in a direction. It is the farthest point of A that way minus the
	// farthest point of B the other way.
	_FORCE_INLINE_ Vector3 support(const Vector3 &in_direction) const {
		return support_a(in_direction) - support_b(-in_direction);
	}

private:
	_FORCE_INLINE_ Vector3 support_of(const ShapeSide &in_side, const Vector3 &in_world_direction) const {
		const Vector3 local_direction = in_side.transform.basis.xform_inv(in_world_direction);
		const Vector3 local_point = uses_margin ? padded_support(in_side, local_direction) : plain_support(in_side, local_direction);
		return in_side.transform.xform(local_point);
	}

	static Vector3 plain_support(const ShapeSide &in_side, const Vector3 &in_local_direction) {
		return in_side.shape->get_support(in_local_direction.normalized());
	}

	// The margin pushes the surface out along the search direction. A zero direction would give no
	// push, so it is replaced by a fixed one.
	static Vector3 padded_support(const ShapeSide &in_side, const Vector3 &in_local_direction) {
		Vector3 direction = in_local_direction;
		if (direction.length_squared() < CMP_EPSILON2) {
			direction = Vector3(-1.0, -1.0, -1.0);
		}
		direction.normalize();

		return in_side.shape->get_support(direction) + in_side.margin * direction;
	}

	ShapeSide side_a;
	ShapeSide side_b;
	// Both sides use the padded support when either has a margin, so the two stay consistent.
	bool uses_margin;
};

// A point of the Minkowski difference together with the unit direction that found it.
struct SupportPoint {
	Vector3 direction;
	Vector3 point;
};

// Up to four support points. The weights give the closest point to the origin as a blend of the
// points, so the same blend of the shapes' own support points gives the witness points.
struct Simplex {
	SupportPoint *points[4] = {};
	real_t weights[4] = {};
	int rank = 0; // Number of points in use.
};

// Volume of the box spanned by three vectors, with the sign of their handedness.
inline real_t signed_volume(const Vector3 &a, const Vector3 &b, const Vector3 &c) {
	return a.y * b.z * c.x + a.z * b.x * c.y - a.x * b.z * c.y - a.y * b.x * c.z + a.x * b.y * c.z - a.z * b.y * c.x;
}

// The closest point to the origin on a simplex, as a blend of its points.
struct OriginProjection {
	real_t squared_distance = -1; // Negative when the simplex is degenerate.
	int vertex_mask = 0; // Bit i is set when point i is part of the closest feature.
	real_t weights[4] = {};

	bool is_valid() const { return squared_distance >= 0; }
};

OriginProjection project_origin_on_segment(const Vector3 &a, const Vector3 &b) {
	OriginProjection projection;
	const Vector3 edge = b - a;
	const real_t edge_length_squared = edge.length_squared();
	if (edge_length_squared > 0) {
		const real_t t = -vec3_dot(a, edge) / edge_length_squared;
		if (t >= 1) {
			projection.weights[0] = 0;
			projection.weights[1] = 1;
			projection.vertex_mask = 2;
			projection.squared_distance = b.length_squared();
		} else if (t <= 0) {
			projection.weights[0] = 1;
			projection.weights[1] = 0;
			projection.vertex_mask = 1;
			projection.squared_distance = a.length_squared();
		} else {
			projection.weights[1] = t;
			projection.weights[0] = 1 - t;
			projection.vertex_mask = 3;
			projection.squared_distance = (a + edge * t).length_squared();
		}
	}
	return projection;
}

OriginProjection project_origin_on_triangle(const Vector3 &a, const Vector3 &b, const Vector3 &c) {
	OriginProjection projection;
	const Vector3 *corners[3] = { &a, &b, &c };
	const Vector3 edges[3] = { a - b, b - c, c - a };
	const Vector3 normal = vec3_cross(edges[0], edges[1]);
	const real_t normal_length_squared = normal.length_squared();
	if (!(normal_length_squared > 0)) {
		return projection;
	}

	// An edge matters when the origin lies on its outer side. The origin is then closest to that
	// edge or to one of its end points.
	real_t nearest = -1;
	for (int i = 0; i < 3; i++) {
		if (!(vec3_dot(*corners[i], vec3_cross(edges[i], normal)) > 0)) {
			continue;
		}
		const int j = kNextCorner[i];
		const OriginProjection on_edge = project_origin_on_segment(*corners[i], *corners[j]);
		if ((nearest < 0) || (on_edge.squared_distance < nearest)) {
			nearest = on_edge.squared_distance;
			projection.vertex_mask = ((on_edge.vertex_mask & 1) ? 1 << i : 0) + ((on_edge.vertex_mask & 2) ? 1 << j : 0);
			projection.weights[i] = on_edge.weights[0];
			projection.weights[j] = on_edge.weights[1];
			projection.weights[kNextCorner[j]] = 0;
		}
	}

	if (nearest < 0) {
		// The origin is above the face, so its closest point is the foot of the perpendicular. The
		// weights are the areas of the three sub triangles it makes, divided by the face area.
		const real_t distance_along_normal = vec3_dot(a, normal);
		const real_t area_scale = Math::sqrt(normal_length_squared);
		const Vector3 foot = normal * (distance_along_normal / normal_length_squared);
		nearest = foot.length_squared();
		projection.vertex_mask = 7;
		projection.weights[0] = (vec3_cross(edges[1], b - foot)).length() / area_scale;
		projection.weights[1] = (vec3_cross(edges[2], c - foot)).length() / area_scale;
		projection.weights[2] = 1 - (projection.weights[0] + projection.weights[1]);
	}
	projection.squared_distance = nearest;
	return projection;
}

OriginProjection project_origin_on_tetrahedron(const Vector3 &a, const Vector3 &b, const Vector3 &c, const Vector3 &d) {
	OriginProjection projection;
	const Vector3 *corners[4] = { &a, &b, &c, &d };
	const Vector3 spokes[3] = { a - d, b - d, c - d };
	const real_t volume = signed_volume(spokes[0], spokes[1], spokes[2]);
	const bool origin_can_be_outside = (volume * vec3_dot(a, vec3_cross(b - c, a - b))) <= 0;
	if (!(origin_can_be_outside && (Math::abs(volume) > 0))) {
		return projection;
	}

	// The origin is outside a face when it is on the far side of that face's plane from the fourth
	// point. Each outside face is projected on, and the nearest result wins.
	real_t nearest = -1;
	for (int i = 0; i < 3; i++) {
		const int j = kNextCorner[i];
		const real_t side = volume * vec3_dot(d, vec3_cross(spokes[i], spokes[j]));
		if (!(side > 0)) {
			continue;
		}
		const OriginProjection on_face = project_origin_on_triangle(*corners[i], *corners[j], d);
		if ((nearest < 0) || (on_face.squared_distance < nearest)) {
			nearest = on_face.squared_distance;
			projection.vertex_mask = ((on_face.vertex_mask & 1) ? 1 << i : 0) + ((on_face.vertex_mask & 2) ? 1 << j : 0) + ((on_face.vertex_mask & 4) ? 8 : 0);
			projection.weights[i] = on_face.weights[0];
			projection.weights[j] = on_face.weights[1];
			projection.weights[kNextCorner[j]] = 0;
			projection.weights[3] = on_face.weights[2];
		}
	}

	if (nearest < 0) {
		// The origin is inside the tetrahedron. The weights are volume ratios.
		nearest = 0;
		projection.vertex_mask = 15;
		projection.weights[0] = signed_volume(c, b, d) / volume;
		projection.weights[1] = signed_volume(a, c, d) / volume;
		projection.weights[2] = signed_volume(b, a, d) / volume;
		projection.weights[3] = 1 - (projection.weights[0] + projection.weights[1] + projection.weights[2]);
	}
	projection.squared_distance = nearest;
	return projection;
}

OriginProjection project_origin_on_simplex(const Simplex &in_simplex) {
	const SupportPoint *const *p = in_simplex.points;
	switch (in_simplex.rank) {
		case 2:
			return project_origin_on_segment(p[0]->point, p[1]->point);
		case 3:
			return project_origin_on_triangle(p[0]->point, p[1]->point, p[2]->point);
		case 4:
			return project_origin_on_tetrahedron(p[0]->point, p[1]->point, p[2]->point, p[3]->point);
		default:
			return OriginProjection();
	}
}

// Walks a simplex through the Minkowski difference towards the origin.
//
// A solver is used once: construct it, call solve(), then read final_simplex().
class GjkSolver {
public:
	enum class Outcome {
		Separated, // The closest feature of the final simplex gives the distance between the shapes.
		Overlapping, // The simplex reached the origin.
		Failed, // The iteration limit was reached.
	};

	explicit GjkSolver(const MinkowskiDifference &in_difference) :
			difference(in_difference) {
		for (int i = 0; i < 4; i++) {
			free_vertices[i] = &vertex_store[i];
		}
	}

	// in_guess is the vector the search starts from. A better guess saves iterations.
	Outcome solve(const Vector3 &in_guess) {
		Vector3 closest = seed(in_guess);
		// A new vertex that matches one of the last four means the search has stalled.
		Vector3 recent[4] = { closest, closest, closest, closest };
		int newest = 0;
		// The best lower bound found so far on the distance from the origin to the difference.
		real_t lower_bound = 0;
		int iterations = 0;
		Outcome outcome = Outcome::Separated;

		while (outcome == Outcome::Separated) {
			const real_t distance = closest.length();
			if (distance < kGjkMinDistance) {
				outcome = Outcome::Overlapping;
				break;
			}

			Simplex &simplex = simplices[current];
			push_vertex(simplex, -closest);
			const Vector3 &added = simplex.points[simplex.rank - 1]->point;
			if (matches_any(recent, added)) {
				pop_vertex(simplex);
				break;
			}
			newest = (newest + 1) & 3;
			recent[newest] = added;

			const real_t candidate_bound = vec3_dot(closest, added) / distance;
			lower_bound = MAX(candidate_bound, lower_bound);
			if (((distance - lower_bound) - (kGjkAccuracy * distance)) <= 0) {
				pop_vertex(simplex);
				break;
			}

			const OriginProjection projection = project_origin_on_simplex(simplex);
			if (!projection.is_valid()) {
				pop_vertex(simplex);
				break;
			}
			closest = keep_closest_feature(projection);
			if (projection.vertex_mask == 15) {
				outcome = Outcome::Overlapping;
			}
			if (++iterations >= kGjkMaxIterations) {
				outcome = Outcome::Failed;
			}
		}
		return outcome;
	}

	// The simplex the search ended on.
	Simplex &final_simplex() { return simplices[current]; }

	// Tries to grow the final simplex into a tetrahedron that contains the origin, which EPA needs
	// as its starting hull. The simplex is left unchanged when that fails.
	bool enclose_origin() {
		Simplex &simplex = simplices[current];
		switch (simplex.rank) {
			case 1:
				for (int axis = 0; axis < 3; axis++) {
					if (try_extend(unit_axis(axis))) {
						return true;
					}
				}
				return false;
			case 2: {
				const Vector3 edge = simplex.points[1]->point - simplex.points[0]->point;
				for (int axis = 0; axis < 3; axis++) {
					const Vector3 sideways = vec3_cross(edge, unit_axis(axis));
					if (sideways.length_squared() > 0 && try_extend(sideways)) {
						return true;
					}
				}
				return false;
			}
			case 3: {
				const Vector3 normal = vec3_cross(simplex.points[1]->point - simplex.points[0]->point, simplex.points[2]->point - simplex.points[0]->point);
				return normal.length_squared() > 0 && try_extend(normal);
			}
			case 4: {
				const Vector3 &last = simplex.points[3]->point;
				return Math::abs(signed_volume(simplex.points[0]->point - last, simplex.points[1]->point - last, simplex.points[2]->point - last)) > 0;
			}
			default:
				return false;
		}
	}

	void find_support(const Vector3 &in_direction, SupportPoint &out_point) const {
		out_point.direction = in_direction / in_direction.length();
		out_point.point = difference.support(out_point.direction);
	}

private:
	// Puts the first vertex in the first simplex, looking against the guess. Returns that vertex.
	Vector3 seed(const Vector3 &in_guess) {
		Simplex &start = simplices[0];
		const real_t guess_length_squared = in_guess.length_squared();
		push_vertex(start, guess_length_squared > 0 ? -in_guess : Vector3(1, 0, 0));
		start.weights[0] = 1;
		return start.points[0]->point;
	}

	static Vector3 unit_axis(int in_axis) {
		Vector3 axis(0, 0, 0);
		axis[in_axis] = 1;
		return axis;
	}

	static bool matches_any(const Vector3 (&in_recent)[4], const Vector3 &in_point) {
		for (int i = 0; i < 4; i++) {
			if ((in_point - in_recent[i]).length_squared() < kGjkDuplicateEpsilon) {
				return true;
			}
		}
		return false;
	}

	void push_vertex(Simplex &io_simplex, const Vector3 &in_direction) {
		io_simplex.weights[io_simplex.rank] = 0;
		io_simplex.points[io_simplex.rank] = free_vertices[--free_count];
		find_support(in_direction, *io_simplex.points[io_simplex.rank]);
		io_simplex.rank++;
	}

	void pop_vertex(Simplex &io_simplex) {
		free_vertices[free_count++] = io_simplex.points[--io_simplex.rank];
	}

	// Adds a vertex along in_direction, or against it, so that the simplex encloses the origin.
	// The simplex goes back to how it was when neither works.
	bool try_extend(const Vector3 &in_direction) {
		Simplex &simplex = simplices[current];
		push_vertex(simplex, in_direction);
		if (enclose_origin()) {
			return true;
		}
		pop_vertex(simplex);
		push_vertex(simplex, -in_direction);
		if (enclose_origin()) {
			return true;
		}
		pop_vertex(simplex);
		return false;
	}

	// Moves to the other simplex of the pair and fills it with the points of the closest feature.
	// The other points go back to the pool. Returns the closest point of the new simplex.
	Vector3 keep_closest_feature(const OriginProjection &in_projection) {
		Simplex &from = simplices[current];
		current = 1 - current;
		Simplex &to = simplices[current];
		to.rank = 0;
		Vector3 closest(0, 0, 0);
		for (int i = 0; i < from.rank; i++) {
			if (in_projection.vertex_mask & (1 << i)) {
				to.points[to.rank] = from.points[i];
				to.weights[to.rank++] = in_projection.weights[i];
				closest += from.points[i]->point * in_projection.weights[i];
			} else {
				free_vertices[free_count++] = from.points[i];
			}
		}
		return closest;
	}

	const MinkowskiDifference &difference;
	// The search alternates between two simplices, reducing one into the other.
	Simplex simplices[2];
	int current = 0;
	// Every simplex point comes from this fixed pool, which holds one more than a simplex needs.
	SupportPoint vertex_store[4];
	SupportPoint *free_vertices[4] = {};
	int free_count = 4;
};

// A triangle of the EPA hull. The hull is a closed convex surface around the origin.
//
// Edge i of a face runs from corner i to the next corner. neighbors[i] is the face across that
// edge and neighbor_edges[i] says which of its edges it is. A face sits in either the hull list or
// the stock of unused faces. Only normal, plane_distance and pass are set on construction. The
// others are always filled in when a face leaves the stock.
struct HullFace {
	Vector3 normal; // Unit length, pointing away from the hull's inside.
	real_t plane_distance = 0.0f; // From the origin to the face, along the normal.
	SupportPoint *corners[3];
	HullFace *neighbors[3];
	HullFace *list_links[2]; // The previous and next face of the list this face is in.
	uint8_t neighbor_edges[3];
	uint8_t pass = 0; // The expansion step that last visited this face.
};

// A doubly linked list of faces. New faces go to the front, which fixes the order findbest scans.
struct FaceList {
	HullFace *head = nullptr;
	int count = 0;

	void push_front(HullFace *io_face) {
		io_face->list_links[0] = nullptr;
		io_face->list_links[1] = head;
		if (head) {
			head->list_links[0] = io_face;
		}
		head = io_face;
		++count;
	}

	void erase(HullFace *io_face) {
		if (io_face->list_links[1]) {
			io_face->list_links[1]->list_links[0] = io_face->list_links[0];
		}
		if (io_face->list_links[0]) {
			io_face->list_links[0]->list_links[1] = io_face->list_links[1];
		}
		if (io_face == head) {
			head = io_face->list_links[1];
		}
		--count;
	}
};

// Grows a hull around the origin inside the Minkowski difference, starting from the tetrahedron
// that GJK found. The hull face nearest to the origin is the penetration. Use once.
class EpaSolver {
public:
	// The unit direction the second shape must move to separate, and how far.
	Vector3 normal = Vector3(0, 0, 0);
	real_t depth = 0.0f;
	// The deepest point of shape A as a blend of support points, see Simplex.
	Simplex contact;

	EpaSolver() {
		// Pushing back to front leaves face_store[0] at the head of the stock.
		for (int i = kEpaMaxFaces - 1; i >= 0; i--) {
			stock.push_front(&face_store[i]);
		}
	}

	// in_guess is the vector the GJK search started from. When no hull can be built, the contact
	// normal is the opposite of it.
	void solve(GjkSolver &io_gjk, const Vector3 &in_guess) {
		Simplex &simplex = io_gjk.final_simplex();
		if (simplex.rank > 1 && io_gjk.enclose_origin() && build_tetrahedron(simplex)) {
			grow_hull(io_gjk);
			return;
		}

		// No hull to measure. Report a touching contact along the guess.
		normal = -in_guess;
		const real_t length = normal.length();
		if (length > 0) {
			normal = normal / length;
		} else {
			normal = Vector3(1, 0, 0);
		}
		depth = 0;
		contact.rank = 1;
		contact.points[0] = simplex.points[0];
		contact.weights[0] = 1;
	}

private:
	// The faces made by one expansion step, in a chain around the hole they close.
	struct Horizon {
		HullFace *first = nullptr;
		HullFace *last = nullptr;
		int count = 0;
	};

	static void link_faces(HullFace *io_a, int in_edge_a, HullFace *io_b, int in_edge_b) {
		io_a->neighbor_edges[in_edge_a] = (uint8_t)in_edge_b;
		io_a->neighbors[in_edge_a] = io_b;
		io_b->neighbor_edges[in_edge_b] = (uint8_t)in_edge_a;
		io_b->neighbors[in_edge_b] = io_a;
	}

	// Distance from the origin to edge a->b, when the origin lies outside that edge within the
	// plane of the face. Returns false when it lies inside, where the face plane is closer.
	static bool distance_to_outer_edge(const Vector3 &in_face_normal, const SupportPoint &in_a, const SupportPoint &in_b, real_t &out_distance) {
		const Vector3 edge = in_b.point - in_a.point;
		// Points out of the face within its plane. Only its sign is needed, so it is not normalized.
		const Vector3 outward = vec3_cross(edge, in_face_normal);
		if (!(vec3_dot(in_a.point, outward) < 0)) {
			return false;
		}

		const real_t edge_length_squared = edge.length_squared();
		const real_t a_along_edge = vec3_dot(in_a.point, edge);
		const real_t b_along_edge = vec3_dot(in_b.point, edge);
		if (a_along_edge > 0) {
			out_distance = in_a.point.length();
		} else if (b_along_edge < 0) {
			out_distance = in_b.point.length();
		} else {
			const real_t a_dot_b = vec3_dot(in_a.point, in_b.point);
			out_distance = Math::sqrt(MAX((in_a.point.length_squared() * in_b.point.length_squared() - a_dot_b * a_dot_b) / edge_length_squared, 0.0));
		}
		return true;
	}

	void discard_face(HullFace *io_face) {
		hull.erase(io_face);
		stock.push_front(io_face);
	}

	// Takes a face from the stock and sets it to the triangle a, b, c. Returns null when the
	// triangle has no area or the stock is empty.
	HullFace *make_face(SupportPoint *io_a, SupportPoint *io_b, SupportPoint *io_c) {
		HullFace *face = stock.head;
		if (!face) {
			return nullptr;
		}
		stock.erase(face);
		hull.push_front(face);
		face->pass = 0;
		face->corners[0] = io_a;
		face->corners[1] = io_b;
		face->corners[2] = io_c;
		face->normal = vec3_cross(io_b->point - io_a->point, io_c->point - io_a->point);
		const real_t length = face->normal.length();
		const bool has_area = length > kEpaAccuracy;
		if (!has_area) {
			discard_face(face);
			return nullptr;
		}

		// The face distance is measured to the triangle, so it is the distance to an edge when the
		// origin projects outside the triangle.
		const bool nearest_is_edge = distance_to_outer_edge(face->normal, *io_a, *io_b, face->plane_distance) || distance_to_outer_edge(face->normal, *io_b, *io_c, face->plane_distance) || distance_to_outer_edge(face->normal, *io_c, *io_a, face->plane_distance);
		if (!nearest_is_edge) {
			face->plane_distance = vec3_dot(io_a->point, face->normal) / length;
		}
		face->normal /= length;
		return face;
	}

	// Like make_face, but refuses a face that would turn the hull inside out, which is one whose
	// plane has the origin in front of it.
	HullFace *make_convex_face(SupportPoint *io_a, SupportPoint *io_b, SupportPoint *io_c) {
		HullFace *face = make_face(io_a, io_b, io_c);
		if (face && !(face->plane_distance >= -kEpaPlaneEpsilon)) {
			discard_face(face);
			return nullptr;
		}
		return face;
	}

	// Turns a simplex that encloses the origin into four linked faces. Returns false when one of
	// the faces has no area.
	bool build_tetrahedron(Simplex &io_simplex) {
		SupportPoint **p = io_simplex.points;
		// A negative volume means the corners are ordered clockwise, which would point every
		// normal inwards.
		if (signed_volume(p[0]->point - p[3]->point, p[1]->point - p[3]->point, p[2]->point - p[3]->point) < 0) {
			SWAP(p[0], p[1]);
			SWAP(io_simplex.weights[0], io_simplex.weights[1]);
		}

		HullFace *faces[] = { make_face(p[0], p[1], p[2]), make_face(p[1], p[0], p[3]), make_face(p[2], p[1], p[3]), make_face(p[0], p[2], p[3]) };
		if (hull.count != 4) {
			return false;
		}
		link_faces(faces[0], 0, faces[1], 0);
		link_faces(faces[0], 1, faces[2], 0);
		link_faces(faces[0], 2, faces[3], 0);
		link_faces(faces[1], 1, faces[3], 2);
		link_faces(faces[1], 2, faces[2], 1);
		link_faces(faces[2], 2, faces[3], 1);
		return true;
	}

	HullFace *find_nearest_face() const {
		HullFace *nearest = hull.head;
		real_t nearest_squared = nearest->plane_distance * nearest->plane_distance;
		for (HullFace *face = nearest->list_links[1]; face; face = face->list_links[1]) {
			const real_t squared = face->plane_distance * face->plane_distance;
			if (squared < nearest_squared) {
				nearest = face;
				nearest_squared = squared;
			}
		}
		return nearest;
	}

	// Removes the faces that can see in_apex, starting from the neighbor across one edge of a
	// removed face, and closes the hole with new faces that meet at in_apex. Returns false when the
	// hull turns out not to be a valid convex surface.
	bool carve_visible_faces(int in_pass, SupportPoint *io_apex, HullFace *io_face, int in_edge, Horizon &io_horizon) {
		if (io_face->pass == in_pass) {
			return false;
		}
		// Corners and edges share one numbering: edge i runs from corner i to corner i + 1.
		const int next = kNextCorner[in_edge];
		if ((vec3_dot(io_face->normal, io_apex->point) - io_face->plane_distance) < -kEpaPlaneEpsilon) {
			// The apex is behind this face, so the face stays. A new face joins its edge to the apex.
			HullFace *cap = make_convex_face(io_face->corners[next], io_face->corners[in_edge], io_apex);
			if (!cap) {
				return false;
			}
			link_faces(cap, 0, io_face, in_edge);
			if (io_horizon.last) {
				link_faces(io_horizon.last, 1, cap, 2);
			} else {
				io_horizon.first = cap;
			}
			io_horizon.last = cap;
			++io_horizon.count;
			return true;
		}

		const int previous = kPreviousCorner[in_edge];
		io_face->pass = (uint8_t)in_pass;
		if (carve_visible_faces(in_pass, io_apex, io_face->neighbors[next], io_face->neighbor_edges[next], io_horizon) && carve_visible_faces(in_pass, io_apex, io_face->neighbors[previous], io_face->neighbor_edges[previous], io_horizon)) {
			discard_face(io_face);
			return true;
		}
		return false;
	}

	// Repeatedly pushes the face nearest to the origin out to the difference's boundary until the
	// face is on the boundary, then reads the penetration from that face.
	void grow_hull(GjkSolver &io_gjk) {
		HullFace *nearest = find_nearest_face();
		int pass = 0;
		for (int iterations = 0; iterations < kEpaMaxIterations; ++iterations) {
			if (vertices_used >= kEpaMaxVertices) {
				break;
			}
			SupportPoint *apex = &vertex_store[vertices_used++];
			nearest->pass = (uint8_t)(++pass);
			io_gjk.find_support(nearest->normal, *apex);
			const real_t overshoot = vec3_dot(nearest->normal, apex->point) - nearest->plane_distance;
			const bool face_is_on_boundary = !(overshoot > kEpaAccuracy);
			if (face_is_on_boundary) {
				break;
			}

			Horizon horizon;
			bool valid = true;
			for (int edge = 0; edge < 3 && valid; ++edge) {
				valid = carve_visible_faces(pass, apex, nearest->neighbors[edge], nearest->neighbor_edges[edge], horizon);
			}
			if (!(valid && horizon.count >= 3)) {
				break;
			}
			link_faces(horizon.last, 1, horizon.first, 2);
			discard_face(nearest);
			nearest = find_nearest_face();
		}
		read_contact(*nearest);
	}

	// Takes the contact from the face: its normal and distance, and the point where the origin
	// projects onto it, as weights from the areas of the three sub triangles.
	void read_contact(const HullFace &in_face) {
		const Vector3 foot = in_face.normal * in_face.plane_distance;
		normal = in_face.normal;
		depth = in_face.plane_distance;
		contact.rank = 3;
		for (int i = 0; i < 3; i++) {
			contact.points[i] = in_face.corners[i];
		}
		contact.weights[0] = vec3_cross(in_face.corners[1]->point - foot, in_face.corners[2]->point - foot).length();
		contact.weights[1] = vec3_cross(in_face.corners[2]->point - foot, in_face.corners[0]->point - foot).length();
		contact.weights[2] = vec3_cross(in_face.corners[0]->point - foot, in_face.corners[1]->point - foot).length();
		const real_t total = contact.weights[0] + contact.weights[1] + contact.weights[2];
		contact.weights[0] /= total;
		contact.weights[1] /= total;
		contact.weights[2] /= total;
	}

	SupportPoint vertex_store[kEpaMaxVertices];
	HullFace face_store[kEpaMaxFaces];
	int vertices_used = 0;
	FaceList hull;
	FaceList stock;
};

// Closest points of two separated shapes. Returns false when they overlap or GJK fails.
bool find_closest_points(const MinkowskiDifference &in_difference, const Vector3 &in_guess, Vector3 &out_point_a, Vector3 &out_point_b) {
	GjkSolver gjk(in_difference);
	if (gjk.solve(in_guess) != GjkSolver::Outcome::Separated) {
		return false;
	}

	const Simplex &simplex = gjk.final_simplex();
	Vector3 point_a(0, 0, 0);
	Vector3 point_b(0, 0, 0);
	for (int i = 0; i < simplex.rank; i++) {
		const real_t weight = simplex.weights[i];
		point_a += in_difference.support_a(simplex.points[i]->direction) * weight;
		point_b += in_difference.support_b(-simplex.points[i]->direction) * weight;
	}
	out_point_a = point_a;
	out_point_b = point_b;
	return true;
}

// Deepest points of two overlapping shapes. Returns false when they do not overlap.
bool find_penetration_points(const MinkowskiDifference &in_difference, const Vector3 &in_guess, Vector3 &out_point_a, Vector3 &out_point_b) {
	const Vector3 start = -in_guess;
	GjkSolver gjk(in_difference);
	if (gjk.solve(start) != GjkSolver::Outcome::Overlapping) {
		return false;
	}

	EpaSolver epa;
	epa.solve(gjk, start);
	Vector3 point_a(0, 0, 0);
	for (int i = 0; i < epa.contact.rank; i++) {
		point_a += in_difference.support_a(epa.contact.points[i]->direction) * epa.contact.weights[i];
	}
	out_point_a = point_a;
	out_point_b = point_a - epa.normal * epa.depth;
	return true;
}

} // namespace gjk_epa_parts

bool gjk_epa_calculate_distance(const OrblitShape3D *in_shape_A, const Transform3D &in_transform_A, const OrblitShape3D *in_shape_B, const Transform3D &in_transform_B, Vector3 &out_result_A, Vector3 &out_result_B) {
	const gjk_epa_parts::MinkowskiDifference difference({ in_shape_A, in_transform_A, 0.0 }, { in_shape_B, in_transform_B, 0.0 });
	return gjk_epa_parts::find_closest_points(difference, in_transform_B.origin - in_transform_A.origin, out_result_A, out_result_B);
}

bool gjk_epa_calculate_penetration(const OrblitShape3D *in_shape_A, const Transform3D &in_transform_A, const OrblitShape3D *in_shape_B, const Transform3D &in_transform_B, OrblitCollisionSolver3D::CallbackResult in_result_callback, void *in_userdata, bool in_swap, real_t in_margin_A, real_t in_margin_B) {
	const gjk_epa_parts::MinkowskiDifference difference({ in_shape_A, in_transform_A, in_margin_A }, { in_shape_B, in_transform_B, in_margin_B });
	Vector3 point_A;
	Vector3 point_B;
	if (!gjk_epa_parts::find_penetration_points(difference, in_transform_B.origin - in_transform_A.origin, point_A, point_B)) {
		return false;
	}

	if (in_result_callback) {
		// The callback gets the deeper point of the first shape it is given first, so a swap flips
		// both the points and the normal.
		if (in_swap) {
			const Vector3 normal = (point_B - point_A).normalized();
			in_result_callback(point_B, 0, point_A, 0, normal, in_userdata);
		} else {
			const Vector3 normal = (point_A - point_B).normalized();
			in_result_callback(point_A, 0, point_B, 0, normal, in_userdata);
		}
	}
	return true;
}
