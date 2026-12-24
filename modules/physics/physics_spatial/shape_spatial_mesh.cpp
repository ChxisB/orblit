/**************************************************************************/
/*  shape_spatial_mesh.cpp                                                */

#include "core/containers/sort_array.h"

#include "modules/physics/physics_spatial/shape_spatial.h"
#include "modules/physics/physics_spatial/shape_spatial_queries.h"

// The concave mesh shape. A tree of boxes over the triangles finds the few a query can reach.

namespace {

// A triangle waiting to be placed in the tree.
struct ConcaveLeaf {
	AABB aabb;
	Vector3 center;
	int face_index = 0;
};

struct ConcaveLeafOrder {
	int axis = 0;

	bool operator()(const ConcaveLeaf &in_a, const ConcaveLeaf &in_b) const {
		return in_a.center[axis] < in_b.center[axis];
	}
};

// Writes the tree under one node, parents before children, halving the faces along the longest side of their box.
void write_concave_tree(ConcaveLeaf *in_leaves, int in_count, OrblitConcavePolygonShape3D::BVH *out_nodes, int &io_next) {
	OrblitConcavePolygonShape3D::BVH &node = out_nodes[io_next++];
	node.aabb = in_leaves[0].aabb;
	for (int i = 1; i < in_count; i++) {
		node.aabb.merge_with(in_leaves[i].aabb);
	}
	if (in_count == 1) {
		node.face_index = in_leaves[0].face_index;
		node.left = -1;
		node.right = -1;
		return;
	}

	SortArray<ConcaveLeaf, ConcaveLeafOrder> sorter;
	sorter.compare.axis = node.aabb.get_longest_axis_index();
	sorter.sort(in_leaves, in_count);

	const int half = in_count / 2;
	node.face_index = -1;
	node.left = io_next;
	write_concave_tree(in_leaves, half, out_nodes, io_next);
	node.right = io_next;
	write_concave_tree(in_leaves + half, in_count - half, out_nodes, io_next);
}

void load_concave_face(const OrblitConcavePolygonShape3D &in_mesh, int in_face_index, OrblitFaceShape3D &out_face) {
	const OrblitConcavePolygonShape3D::Face &source = in_mesh.faces.ptr()[in_face_index];
	const Vector3 *points = in_mesh.vertices.ptr();
	out_face.normal = source.normal;
	for (int i = 0; i < 3; i++) {
		out_face.vertex[i] = points[source.indices[i]];
	}
}

// A segment through the mesh, and the first face it has crossed so far.
struct ConcaveRay {
	Vector3 from;
	Vector3 to;
	Vector3 direction;
	OrblitFaceShape3D *face = nullptr;
	Vector3 point{};
	Vector3 normal{};
	int face_index = -1;
	real_t along = 1e20;
	bool found = false;
};

void cast_concave_ray(const OrblitConcavePolygonShape3D &in_mesh, int in_node, ConcaveRay &io_ray) {
	const OrblitConcavePolygonShape3D::BVH &node = in_mesh.bvh.ptr()[in_node];
	if (!node.aabb.intersects_segment(io_ray.from, io_ray.to)) {
		return;
	}
	if (node.face_index < 0) {
		if (node.left >= 0) {
			cast_concave_ray(in_mesh, node.left, io_ray);
		}
		if (node.right >= 0) {
			cast_concave_ray(in_mesh, node.right, io_ray);
		}
		return;
	}

	load_concave_face(in_mesh, node.face_index, *io_ray.face);
	Vector3 point;
	Vector3 normal;
	int face_index = node.face_index;
	if (!io_ray.face->intersect_segment(io_ray.from, io_ray.to, point, normal, face_index, true)) {
		return;
	}
	const real_t along = io_ray.direction.dot(point) - io_ray.direction.dot(io_ray.from);
	// A face the segment starts on does not count.
	if (along > 0 && along < io_ray.along) {
		io_ray.along = along;
		io_ray.point = point;
		io_ray.normal = normal;
		io_ray.face_index = face_index;
		io_ray.found = true;
	}
}

struct ConcaveBoxQuery {
	AABB box;
	OrblitConcaveShape3D::QueryCallback callback = nullptr;
	void *userdata = nullptr;
	OrblitFaceShape3D *face = nullptr;
};

// Hands the callback every face under a node that the box touches. True once the callback has had enough.
bool offer_concave_faces(const OrblitConcavePolygonShape3D &in_mesh, int in_node, const ConcaveBoxQuery &in_query) {
	const OrblitConcavePolygonShape3D::BVH &node = in_mesh.bvh.ptr()[in_node];
	if (!in_query.box.intersects(node.aabb)) {
		return false;
	}
	if (node.face_index >= 0) {
		load_concave_face(in_mesh, node.face_index, *in_query.face);
		in_query.face->active_features = in_mesh.faces.ptr()[node.face_index].active_features;
		return in_query.callback(in_query.userdata, in_query.face);
	}
	return (node.left >= 0 && offer_concave_faces(in_mesh, node.left, in_query)) ||
			(node.right >= 0 && offer_concave_faces(in_mesh, node.right, in_query));
}

} // namespace

Vector<Vector3> OrblitConcavePolygonShape3D::get_faces() const {
	Vector<Vector3> corners;
	corners.resize(faces.size() * 3);
	Vector3 *out = corners.ptrw();
	for (const Face &face : faces) {
		for (const int index : face.indices) {
			*out++ = vertices[index];
		}
	}
	return corners;
}

void OrblitConcavePolygonShape3D::project_range(const Vector3 &in_normal, const Transform3D &in_transform, real_t &out_min, real_t &out_max_arg) const {
	const ShapeSpan span = get_shape_span(vertices.ptr(), vertices.size(), in_transform, in_normal);
	out_min = span.min;
	out_max_arg = span.max;
}

Vector3 OrblitConcavePolygonShape3D::get_support(const Vector3 &in_normal) const {
	const int farthest = find_farthest_point(vertices.ptr(), vertices.size(), in_normal);
	return farthest < 0 ? Vector3() : vertices[farthest];
}

bool OrblitConcavePolygonShape3D::intersect_segment(const Vector3 &in_begin, const Vector3 &in_end_arg, Vector3 &out_result, Vector3 &out_normal, int &out_face_index, bool in_hit_back_faces) const {
	if (faces.is_empty()) {
		return false;
	}
	OrblitFaceShape3D face;
	face.backface_collision = backface_collision && in_hit_back_faces;
	ConcaveRay ray{ in_begin, in_end_arg, (in_end_arg - in_begin).normalized(), &face };
	cast_concave_ray(*this, 0, ray);
	if (ray.found) {
		out_result = ray.point;
		out_normal = ray.normal;
		out_face_index = ray.face_index;
	}
	return ray.found;
}

bool OrblitConcavePolygonShape3D::intersect_point(const Vector3 &in_point) const {
	// A surface has no inside.
	return false;
}

Vector3 OrblitConcavePolygonShape3D::get_closest_point_to(const Vector3 &in_point) const {
	return Vector3();
}

void OrblitConcavePolygonShape3D::cull(const AABB &in_local_aabb, QueryCallback in_callback, void *in_userdata, bool in_invert_backface_collision) const {
	if (faces.is_empty()) {
		return;
	}
	// One face shape is filled in turn for each triangle the callback sees.
	OrblitFaceShape3D face;
	face.backface_collision = backface_collision;
	face.invert_backface_collision = in_invert_backface_collision;
	offer_concave_faces(*this, 0, ConcaveBoxQuery{ in_local_aabb, in_callback, in_userdata, &face });
}

Vector3 OrblitConcavePolygonShape3D::get_moment_of_inertia(real_t in_mass) const {
	// The bounding box stands in for the mesh.
	return get_box_shape_inertia(get_aabb().size * 0.5, in_mass);
}

void OrblitConcavePolygonShape3D::_setup(const Vector<Vector3> &in_faces, bool in_backface_collision) {
	int src_face_count = in_faces.size();
	if (src_face_count == 0) {
		configure(AABB());
		return;
	}
	RETURN_IF(src_face_count % 3);
	src_face_count /= 3;

	faces.resize(src_face_count);
	vertices.resize(src_face_count * 3);
	LocalVector<ConcaveLeaf> leaves;
	leaves.resize(src_face_count);
	const Vector3 *corners = in_faces.ptr();
	Face *face_data = faces.ptrw();
	Vector3 *vertex_data = vertices.ptrw();
	for (int i = 0; i < src_face_count; i++) {
		const Face3 triangle(corners[i * 3 + 0], corners[i * 3 + 1], corners[i * 3 + 2]);
		for (int corner = 0; corner < 3; corner++) {
			face_data[i].indices[corner] = i * 3 + corner;
			vertex_data[i * 3 + corner] = triangle.vertex[corner];
		}
		face_data[i].normal = triangle.get_plane().normal;
		leaves[i].aabb = triangle.get_aabb();
		leaves[i].center = leaves[i].aabb.get_center();
		leaves[i].face_index = i;
	}

	// With one face to a leaf, a tree has one node fewer than twice the faces.
	bvh.resize(src_face_count * 2 - 1);
	int node_count = 0;
	write_concave_tree(leaves.ptr(), src_face_count, bvh.ptrw(), node_count);
	backface_collision = in_backface_collision;
	_find_seams();
	configure(bvh[0].aabb); // A mesh has no margin.
}

void OrblitConcavePolygonShape3D::set_data(const Variant &in_data_arg) {
	Dictionary d = in_data_arg;
	RETURN_IF(!d.has("faces"));
	_setup(d["faces"], d["backface_collision"]);
}

Variant OrblitConcavePolygonShape3D::get_data() const {
	Dictionary d;
	d["faces"] = get_faces();
	d["backface_collision"] = backface_collision;
	return d;
}

OrblitConcavePolygonShape3D::OrblitConcavePolygonShape3D() {
}
