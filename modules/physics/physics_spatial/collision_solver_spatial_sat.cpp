/**************************************************************************/
/*  collision_solver_spatial_sat.cpp                                      */

#include "collision_solver_spatial_sat.h"

#include "collision_sat_pairs.h"

using SatPairFunction = void (*)(const SatPair &);

// World boundaries and rays are not solids, and a concave mesh is tested one triangle at a time.
static bool _is_sat_shape(const OrblitShape3D &in_shape, PS3DE::ShapeType in_type) {
	return in_type != PS3DE::SHAPE_WORLD_BOUNDARY && in_type != PS3DE::SHAPE_SEPARATION_RAY && !in_shape.is_concave();
}

bool sat_calculate_penetration(const OrblitShape3D *in_shape_A, const Transform3D &in_transform_A, const OrblitShape3D *in_shape_B, const Transform3D &in_transform_B, OrblitCollisionSolver3D::CallbackResult in_result_callback, void *in_userdata, bool in_swap, Vector3 *out_prev_axis, real_t in_margin_a, real_t in_margin_b) {
	const PS3DE::ShapeType type_a = in_shape_A->get_type();
	const PS3DE::ShapeType type_b = in_shape_B->get_type();
	RETURN_VALUE_IF(!_is_sat_shape(*in_shape_A, type_a), false);
	RETURN_VALUE_IF(!_is_sat_shape(*in_shape_B, type_b), false);

	// Rows and columns are sphere, box, capsule, cylinder, hull and triangle, in the order of their shape types.
	static const SatPairFunction pair_tests[6][6] = {
		{ sat_collide_sphere_sphere, sat_collide_sphere_box, sat_collide_sphere_capsule, sat_collide_sphere_cylinder, sat_collide_sphere_hull, sat_collide_sphere_triangle },
		{ nullptr, sat_collide_box_box, sat_collide_box_capsule, sat_collide_box_cylinder, sat_collide_box_hull, sat_collide_box_triangle },
		{ nullptr, nullptr, sat_collide_capsule_capsule, sat_collide_capsule_cylinder, sat_collide_capsule_hull, sat_collide_capsule_triangle },
		{ nullptr, nullptr, nullptr, sat_collide_cylinder_cylinder, sat_collide_cylinder_hull, sat_collide_cylinder_triangle },
		{ nullptr, nullptr, nullptr, nullptr, sat_collide_hull_hull, sat_collide_hull_triangle },
		{ nullptr, nullptr, nullptr, nullptr, nullptr, nullptr },
	};

	SatContactSink sink;
	sink.report = in_result_callback;
	sink.userdata = in_userdata;
	sink.cached_axis = out_prev_axis;
	sink.swapped = in_swap;

	SatPair pair = { in_shape_A, in_shape_B, &in_transform_A, &in_transform_B, in_margin_a, in_margin_b, &sink };
	// The table holds each pair once, with the simpler shape first.
	if (type_a > type_b) {
		pair = { in_shape_B, in_shape_A, &in_transform_B, &in_transform_A, in_margin_b, in_margin_a, &sink };
		sink.swapped = !sink.swapped;
	}

	const SatPairFunction test = pair_tests[MIN(type_a, type_b) - PS3DE::SHAPE_SPHERE][MAX(type_a, type_b) - PS3DE::SHAPE_SPHERE];
	RETURN_VALUE_IF_NULL(test, false);
	test(pair);
	return sink.touching;
}
