/**************************************************************************/
/*  triangle_mesh.h                                                       */

#pragma once

#include "core/math/face3.h"
#include "core/object/ref_counted.h"

class TriangleMesh : public RefCounted {
	ORBLIT_CLASS(TriangleMesh, RefCounted);

public:
	struct Triangle {
		Vector3 normal;
		int indices[3];
		int32_t surface_index = 0;
	};

	struct BVH {
		AABB aabb;
		Vector3 center; //used for sorting
		int left = -1;
		int right = -1;
		int32_t face_index = -1;
	};

protected:
	static void register_members();

private:
	Vector<Triangle> triangles;
	Vector<Vector3> vertices;

	struct BVHCmpX {
		bool operator()(const BVH *in_left_arg, const BVH *in_right_arg) const {
			return in_left_arg->center.x < in_right_arg->center.x;
		}
	};

	struct BVHCmpY {
		bool operator()(const BVH *in_left_arg, const BVH *in_right_arg) const {
			return in_left_arg->center.y < in_right_arg->center.y;
		}
	};
	struct BVHCmpZ {
		bool operator()(const BVH *in_left_arg, const BVH *in_right_arg) const {
			return in_left_arg->center.z < in_right_arg->center.z;
		}
	};

	int _create_bvh(BVH *in_bvh, BVH **in_bb, int in_from, int in_size_arg, int in_depth, int &out_max_depth, int &out_max_alloc);

	Vector<BVH> bvh;
	int max_depth = 0;
	bool valid = false;

public:
	bool is_valid() const;
	bool intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_point, Vector3 &out_normal, int32_t *out_surf_index = nullptr, int32_t *out_face_index = nullptr) const;
	bool intersect_ray(const Vector3 &in_begin, const Vector3 &in_dir_arg, Vector3 &out_point, Vector3 &out_normal, int32_t *out_surf_index = nullptr, int32_t *out_face_index = nullptr) const;
	bool inside_convex_shape(const Plane *in_planes, int in_plane_count, const Vector3 *in_points_arg, int in_point_count, Vector3 in_scale = Vector3(1, 1, 1)) const;
	Vector<Face3> get_faces() const;
	AABB get_aabb() const;

	const Vector<Triangle> &get_triangles() const { return triangles; }
	const Vector<Vector3> &get_vertices() const { return vertices; }
	const Vector<BVH> &get_bvh() const { return bvh; }
	void get_indices(Vector<int> *out_triangles_indices) const;

	void create(const Vector<Vector3> &in_faces, const Vector<int32_t> &in_surface_indices = Vector<int32_t>());

	// Wrapped functions for compatibility with method bindings
	// and user exposed script api that can't use more native types.
	bool create_from_faces(const Vector<Vector3> &in_faces);
	Dictionary intersect_segment_scriptwrap(const Vector3 &in_begin, const Vector3 &in_end_arg) const;
	Dictionary intersect_ray_scriptwrap(const Vector3 &in_begin, const Vector3 &in_dir_arg) const;
	Vector<Vector3> get_faces_scriptwrap() const;

	TriangleMesh();
};
