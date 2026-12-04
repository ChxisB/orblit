/**************************************************************************/
/*  delaunay_planar.h                                                         */

#pragma once

#include "core/containers/vector.h"
#include "core/math/rect2.h"

class Delaunay2D {
public:
	struct Triangle {
		int points[3];
		Vector2 circum_center;
		real_t circum_radius_squared;
		Triangle() {}
		Triangle(int in_a_arg, int in_b_arg, int in_c) {
			points[0] = in_a_arg;
			points[1] = in_b_arg;
			points[2] = in_c;
		}
	};

	struct Edge {
		int points[2];
		bool bad = false;
		Edge() {}
		Edge(int in_a_arg, int in_b_arg) {
			// Store indices in a sorted manner to avoid having to check both orientations later.
			if (in_a_arg > in_b_arg) {
				points[0] = in_b_arg;
				points[1] = in_a_arg;
			} else {
				points[0] = in_a_arg;
				points[1] = in_b_arg;
			}
		}
	};

	static Triangle create_triangle(const Vector<Vector2> &in_vertices, int in_a_arg, int in_b_arg, int in_c) {
		Triangle triangle = Triangle(in_a_arg, in_b_arg, in_c);

		// Get the values of the circumcircle and store them inside the triangle object.
		Vector2 a = in_vertices[in_b_arg] - in_vertices[in_a_arg];
		Vector2 b = in_vertices[in_c] - in_vertices[in_a_arg];

		Vector2 O = (b * a.length_squared() - a * b.length_squared()).orthogonal() / (a.cross(b) * 2.0f);

		triangle.circum_radius_squared = O.length_squared();
		triangle.circum_center = O + in_vertices[in_a_arg];

		return triangle;
	}

	static Vector<Triangle> triangulate(const Vector<Vector2> &in_points_arg) {
		Vector<Vector2> points = in_points_arg;
		Vector<Triangle> triangles;

		int point_count = in_points_arg.size();
		if (point_count <= 2) {
			return triangles;
		}

		// Get a bounding rectangle.
		Rect2 rect = Rect2(in_points_arg[0], Size2());
		for (int i = 1; i < point_count; i++) {
			rect.expand_to(in_points_arg[i]);
		}

		real_t delta_max = MAX(rect.size.width, rect.size.height);
		Vector2 center = rect.get_center();

		// Construct a bounding triangle around the rectangle.
		points.push_back(Vector2(center.x - delta_max * 16, center.y - delta_max));
		points.push_back(Vector2(center.x, center.y + delta_max * 16));
		points.push_back(Vector2(center.x + delta_max * 16, center.y - delta_max));

		Triangle bounding_triangle = create_triangle(points, point_count + 0, point_count + 1, point_count + 2);
		triangles.push_back(bounding_triangle);

		for (int i = 0; i < point_count; i++) {
			Vector<Edge> polygon;

			// Save the edges of the triangles whose circumcircles contain the i-th vertex. Delete the triangles themselves.
			for (int j = triangles.size() - 1; j >= 0; j--) {
				if (points[i].distance_squared_to(triangles[j].circum_center) < triangles[j].circum_radius_squared) {
					polygon.push_back(Edge(triangles[j].points[0], triangles[j].points[1]));
					polygon.push_back(Edge(triangles[j].points[1], triangles[j].points[2]));
					polygon.push_back(Edge(triangles[j].points[2], triangles[j].points[0]));

					triangles.remove_at(j);
				}
			}

			// Create a triangle for every unique edge.
			for (int j = 0; j < polygon.size(); j++) {
				if (polygon[j].bad) {
					continue;
				}

				for (int k = j + 1; k < polygon.size(); k++) {
					// Compare the edges.
					if (polygon[k].points[0] == polygon[j].points[0] && polygon[k].points[1] == polygon[j].points[1]) {
						polygon.write[j].bad = true;
						polygon.write[k].bad = true;

						break; // Since no more than two triangles can share an edge, no more than two edges can share vertices.
					}
				}

				// Create triangles out of good edges.
				if (!polygon[j].bad) {
					triangles.push_back(create_triangle(points, polygon[j].points[0], polygon[j].points[1], i));
				}
			}
		}

		// Filter out the triangles containing vertices of the bounding triangle.
		int preserved_count = 0;
		Triangle *triangles_ptrw = triangles.ptrw();
		for (int i = 0; i < triangles.size(); i++) {
			if (!(triangles[i].points[0] >= point_count || triangles[i].points[1] >= point_count || triangles[i].points[2] >= point_count)) {
				triangles_ptrw[preserved_count] = triangles[i];
				preserved_count++;
			}
		}
		triangles.resize(preserved_count);

		return triangles;
	}
};
