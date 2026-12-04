/**************************************************************************/
/*  entity_spatial_gizmo_shapes.cpp                                       */

#include "editor/scene/spatial/entity_spatial_gizmo_shapes.h"

#include "core/math/basis.h"
#include "core/math/math_funcs.h"
#include "editor/scene/spatial/entity_spatial_editor_constants.h"

namespace EntityGizmoShapes {

using namespace Entity3DEditorConstants;

namespace {

const Vector3 FORWARD = Vector3(0, 0, -1);
const Vector3 SIDE_X = Vector3(-1, 0, 0);
const Vector3 SIDE_Y = Vector3(0, -1, 0);
// The profile of an arrow is drawn in the plane that holds FORWARD and this diagonal.
const Vector3 PROFILE_RADIUS = Vector3(-1, -1, 0);

Vector3 profile_point(real_t in_radius, real_t in_height) {
	return PROFILE_RADIUS * in_radius + FORWARD * in_height;
}

void add_quad(Vector<Vector3> &r_triangles, const Vector3 &in_a, const Vector3 &in_b, const Vector3 &in_c, const Vector3 &in_d) {
	r_triangles.push_back(in_a);
	r_triangles.push_back(in_b);
	r_triangles.push_back(in_c);

	r_triangles.push_back(in_a);
	r_triangles.push_back(in_c);
	r_triangles.push_back(in_d);
}

// Turns the profile around the forward axis and joins each pair of neighbors into a strip of quads.
Vector<Vector3> revolve_profile(const Vector<Vector3> &in_profile, int in_sides) {
	Vector<Vector3> triangles;
	const real_t angle_step = Math::TAU / in_sides;
	for (int side = 0; side < in_sides; side++) {
		const Basis from_turn(FORWARD, side * angle_step);
		const Basis to_turn(FORWARD, (side + 1) * angle_step);

		for (int p = 0; p + 1 < in_profile.size(); p++) {
			add_quad(triangles,
					from_turn.xform(in_profile[p]),
					to_turn.xform(in_profile[p]),
					to_turn.xform(in_profile[p + 1]),
					from_turn.xform(in_profile[p + 1]));
		}
	}
	return triangles;
}

} // namespace

Vector<Vector3> move_arrow() {
	Vector<Vector3> profile;
	profile.push_back(profile_point(0.0, 0.0));
	profile.push_back(profile_point(0.01, 0.0));
	profile.push_back(profile_point(0.01, GIZMO_ARROW_OFFSET));
	profile.push_back(profile_point(GIZMO_ARROW_RADIUS, GIZMO_ARROW_OFFSET));
	profile.push_back(profile_point(0.0, GIZMO_ARROW_OFFSET + GIZMO_ARROW_SIZE));
	return revolve_profile(profile, 16);
}

Vector<Vector3> scale_arrow() {
	Vector<Vector3> profile;
	profile.push_back(profile_point(0.0, 0.0));
	profile.push_back(profile_point(0.01, 0.0));
	profile.push_back(profile_point(0.01, GIZMO_SCALE_OFFSET));
	profile.push_back(profile_point(0.5 * GIZMO_SCALE_SIZE, GIZMO_SCALE_OFFSET));
	profile.push_back(profile_point(0.5 * GIZMO_SCALE_SIZE, GIZMO_SCALE_OFFSET + GIZMO_SCALE_SIZE));
	profile.push_back(profile_point(0.0, GIZMO_SCALE_OFFSET + GIZMO_SCALE_SIZE));
	return revolve_profile(profile, 4);
}

Vector<Vector3> plane_handle() {
	const Vector3 diagonal = SIDE_X - SIDE_Y;
	const Basis quarter_turn(FORWARD, Math::PI / 2);

	Vector<Vector3> triangles;
	add_quad(triangles,
			quarter_turn.xform(diagonal * GIZMO_PLANE_DST),
			quarter_turn.xform(diagonal * GIZMO_PLANE_DST + SIDE_X * GIZMO_PLANE_SIZE),
			quarter_turn.xform(diagonal * (GIZMO_PLANE_DST + GIZMO_PLANE_SIZE)),
			quarter_turn.xform(diagonal * GIZMO_PLANE_DST - SIDE_Y * GIZMO_PLANE_SIZE));
	return triangles;
}

IndexedMesh rotation_ring() {
	const int segments = 128;
	const int tube_sides = 3;
	const real_t angle_step = Math::TAU / segments;

	IndexedMesh ring;
	for (int segment = 0; segment < segments; ++segment) {
		const Basis turn = Basis(FORWARD, segment * angle_step);
		const Vector3 center = turn.xform(SIDE_X * GIZMO_CIRCLE_SIZE);

		for (int side = 0; side < tube_sides; ++side) {
			const real_t tube_angle = (Math::TAU * side) / tube_sides;
			const Vector3 outward = FORWARD * Math::cos(tube_angle) + SIDE_X * Math::sin(tube_angle);
			ring.normals.push_back(turn.xform(outward));
			ring.vertices.push_back(center);
		}
	}

	for (int segment = 0; segment < segments; ++segment) {
		const int this_row = segment * tube_sides;
		const int next_row = ((segment + 1) % segments) * tube_sides;

		for (int side = 0; side < tube_sides; ++side) {
			const int next_side = (side + 1) % tube_sides;

			ring.indices.push_back(this_row + next_side);
			ring.indices.push_back(this_row + side);
			ring.indices.push_back(next_row + side);

			ring.indices.push_back(next_row + side);
			ring.indices.push_back(next_row + next_side);
			ring.indices.push_back(this_row + next_side);
		}
	}
	return ring;
}

IndexedMesh trackball_sphere() {
	const int rings = TRACKBALL_SPHERE_RINGS;
	const int sectors = TRACKBALL_SPHERE_SECTORS;
	const real_t radius = GIZMO_CIRCLE_SIZE;

	IndexedMesh sphere;
	for (int ring = 0; ring <= rings; ++ring) {
		const real_t polar = Math::PI * ring / rings;
		for (int sector = 0; sector <= sectors; ++sector) {
			const real_t azimuth = 2.0 * Math::PI * sector / sectors;
			const Vector3 point(
					radius * Math::sin(polar) * Math::cos(azimuth),
					radius * Math::cos(polar),
					radius * Math::sin(polar) * Math::sin(azimuth));
			sphere.normals.push_back(point.normalized());
			sphere.vertices.push_back(point);
		}
	}

	for (int ring = 0; ring < rings; ++ring) {
		for (int sector = 0; sector < sectors; ++sector) {
			const int here = ring * (sectors + 1) + sector;
			const int below = here + sectors + 1;

			sphere.indices.push_back(here);
			sphere.indices.push_back(below);
			sphere.indices.push_back(here + 1);

			sphere.indices.push_back(here + 1);
			sphere.indices.push_back(below);
			sphere.indices.push_back(below + 1);
		}
	}
	return sphere;
}

} // namespace EntityGizmoShapes
