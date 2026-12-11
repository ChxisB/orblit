/**************************************************************************/
/*  collision_sat_pairs.h                                                 */

#pragma once

#include "collision_sat_search.h"

// One test per pair of convex shapes. Hull is a convex polygon and triangle is a face of a mesh.

void sat_collide_sphere_sphere(const SatPair &in_pair);
void sat_collide_sphere_box(const SatPair &in_pair);
void sat_collide_sphere_capsule(const SatPair &in_pair);
void sat_collide_sphere_cylinder(const SatPair &in_pair);
void sat_collide_sphere_hull(const SatPair &in_pair);
void sat_collide_sphere_triangle(const SatPair &in_pair);
void sat_collide_box_box(const SatPair &in_pair);
void sat_collide_box_capsule(const SatPair &in_pair);
void sat_collide_box_cylinder(const SatPair &in_pair);
void sat_collide_box_hull(const SatPair &in_pair);
void sat_collide_box_triangle(const SatPair &in_pair);
void sat_collide_capsule_capsule(const SatPair &in_pair);
void sat_collide_capsule_cylinder(const SatPair &in_pair);
void sat_collide_capsule_hull(const SatPair &in_pair);
void sat_collide_capsule_triangle(const SatPair &in_pair);
void sat_collide_cylinder_cylinder(const SatPair &in_pair);
void sat_collide_cylinder_hull(const SatPair &in_pair);
void sat_collide_cylinder_triangle(const SatPair &in_pair);
void sat_collide_hull_hull(const SatPair &in_pair);
void sat_collide_hull_triangle(const SatPair &in_pair);
