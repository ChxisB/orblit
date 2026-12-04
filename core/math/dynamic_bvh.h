/**************************************************************************/
/*  dynamic_bvh.h                                                         */

#pragma once

#include "core/containers/list.h"
#include "core/containers/local_vector.h"
#include "core/containers/paged_allocator.h"
#include "core/math/aabb.h"
#include "core/typedefs.h"

// Based on bullet Dbvh

/*
Bullet Continuous Collision Detection and Physics Library
Copyright (c) 2003-2013 Erwin Coumans  http://bulletphysics.org

This software is provided 'as-is', without any express or implied warranty.
In no event will the authors be held liable for any damages arising from the use of this software.
Permission is granted to anyone to use this software for any purpose,
including commercial applications, and to alter it and redistribute it freely,
subject to the following restrictions:

1. The origin of this software must not be misrepresented; you must not claim that you wrote the original software. If you use this software in a product, an acknowledgment in the product documentation would be appreciated but is not required.
2. Altered source versions must be plainly marked as such, and must not be misrepresented as being the original software.
3. This notice may not be removed or altered from any source distribution.
*/

///DynamicBVH implementation by Nathanael Presson
// The DynamicBVH class implements a fast dynamic bounding volume tree based on axis aligned bounding boxes (aabb tree).

class DynamicBVH {
	struct Node;

public:
	struct ID {
		Node *node = nullptr;

	public:
		_FORCE_INLINE_ bool is_valid() const { return node != nullptr; }
	};

private:
	struct Volume {
		Vector3 min, max;

		_FORCE_INLINE_ Vector3 get_center() const { return ((min + max) / 2); }
		_FORCE_INLINE_ Vector3 get_length() const { return (max - min); }

		_FORCE_INLINE_ bool contains(const Volume &in_a_arg) const {
			return ((min.x <= in_a_arg.min.x) &&
					(min.y <= in_a_arg.min.y) &&
					(min.z <= in_a_arg.min.z) &&
					(max.x >= in_a_arg.max.x) &&
					(max.y >= in_a_arg.max.y) &&
					(max.z >= in_a_arg.max.z));
		}

		_FORCE_INLINE_ Volume merge(const Volume &in_b_arg) const {
			Volume r;
			for (int i = 0; i < 3; ++i) {
				if (min[i] < in_b_arg.min[i]) {
					r.min[i] = min[i];
				} else {
					r.min[i] = in_b_arg.min[i];
				}
				if (max[i] > in_b_arg.max[i]) {
					r.max[i] = max[i];
				} else {
					r.max[i] = in_b_arg.max[i];
				}
			}
			return r;
		}

		_FORCE_INLINE_ real_t get_size() const {
			const Vector3 edges = get_length();
			return (edges.x * edges.y * edges.z +
					edges.x + edges.y + edges.z);
		}

		_FORCE_INLINE_ bool is_not_equal_to(const Volume &in_b_arg) const {
			return ((min.x != in_b_arg.min.x) ||
					(min.y != in_b_arg.min.y) ||
					(min.z != in_b_arg.min.z) ||
					(max.x != in_b_arg.max.x) ||
					(max.y != in_b_arg.max.y) ||
					(max.z != in_b_arg.max.z));
		}

		_FORCE_INLINE_ real_t get_proximity_to(const Volume &in_b_arg) const {
			const Vector3 d = (min + max) - (in_b_arg.min + in_b_arg.max);
			return (Math::abs(d.x) + Math::abs(d.y) + Math::abs(d.z));
		}

		_FORCE_INLINE_ int select_by_proximity(const Volume &in_a_arg, const Volume &in_b_arg, uint32_t &tiebreaker) const {
			real_t prox_a = get_proximity_to(in_a_arg);
			real_t prox_b = get_proximity_to(in_b_arg);
			if (prox_a == prox_b) {
				tiebreaker *= 1664525U;
				return (tiebreaker % 48271U) & 1;
			}
			return prox_a < prox_b ? 0 : 1;
		}

		//
		_FORCE_INLINE_ bool intersects(const Volume &in_b_arg) const {
			return ((min.x <= in_b_arg.max.x) &&
					(max.x >= in_b_arg.min.x) &&
					(min.y <= in_b_arg.max.y) &&
					(max.y >= in_b_arg.min.y) &&
					(min.z <= in_b_arg.max.z) &&
					(max.z >= in_b_arg.min.z));
		}

		_FORCE_INLINE_ bool intersects_convex(const Plane *in_planes, int in_plane_count, const Vector3 *in_points_arg, int in_point_count) const {
			Vector3 half_extents = (max - min) * 0.5;
			Vector3 ofs = min + half_extents;

			for (int i = 0; i < in_plane_count; i++) {
				const Plane &p = in_planes[i];
				Vector3 point(
						(p.normal.x > 0) ? -half_extents.x : half_extents.x,
						(p.normal.y > 0) ? -half_extents.y : half_extents.y,
						(p.normal.z > 0) ? -half_extents.z : half_extents.z);
				point += ofs;
				if (p.is_point_over(point)) {
					return false;
				}
			}

			// Make sure all points in the shape aren't fully separated from the AABB on
			// each axis.
			int bad_point_counts_positive[3] = { 0 };
			int bad_point_counts_negative[3] = { 0 };

			for (int k = 0; k < 3; k++) {
				for (int i = 0; i < in_point_count; i++) {
					if (in_points_arg[i][k] > ofs[k] + half_extents[k]) {
						bad_point_counts_positive[k]++;
					}
					if (in_points_arg[i][k] < ofs[k] - half_extents[k]) {
						bad_point_counts_negative[k]++;
					}
				}

				if (bad_point_counts_negative[k] == in_point_count) {
					return false;
				}
				if (bad_point_counts_positive[k] == in_point_count) {
					return false;
				}
			}

			return true;
		}
	};

	struct Node {
		Volume volume;
		Node *parent = nullptr;
		union {
			Node *children[2];
			void *data;
		};

		_FORCE_INLINE_ bool is_leaf() const { return children[1] == nullptr; }
		_FORCE_INLINE_ bool is_internal() const { return (!is_leaf()); }

		_FORCE_INLINE_ int get_index_in_parent() const {
			RETURN_VALUE_IF_NULL(parent, 0);
			return (parent->children[1] == this) ? 1 : 0;
		}
		void get_max_depth(int in_depth, int &out_maxdepth) {
			if (is_internal()) {
				children[0]->get_max_depth(in_depth + 1, out_maxdepth);
				children[1]->get_max_depth(in_depth + 1, out_maxdepth);
			} else {
				out_maxdepth = MAX(out_maxdepth, in_depth);
			}
		}

		//
		int count_leaves() const {
			if (is_internal()) {
				return children[0]->count_leaves() + children[1]->count_leaves();
			} else {
				return (1);
			}
		}

		bool is_left_of_axis(const Vector3 &in_org, const Vector3 &in_axis) const {
			return in_axis.dot(volume.get_center() - in_org) <= 0;
		}

		Node() {
			children[0] = nullptr;
			children[1] = nullptr;
		}
	};

	PagedAllocator<Node> node_allocator;
	// Fields
	Node *bvh_root = nullptr;
	int lkhd = -1;
	int total_leaves = 0;
	uint32_t opath = 0;
	uint32_t index = 0;
	uint32_t tiebreaker = 134775813U;

	enum {
		ALLOCA_STACK_SIZE = 128
	};

	_FORCE_INLINE_ void _delete_node(Node *in_node_arg);
	void _recurse_delete_node(Node *in_node_arg);
	_FORCE_INLINE_ Node *_create_node(Node *in_parent, void *in_data_arg);
	_FORCE_INLINE_ DynamicBVH::Node *_create_node_with_volume(Node *in_parent, const Volume &in_volume, void *in_data_arg);
	_FORCE_INLINE_ void _insert_leaf(Node *in_root, Node *in_leaf);
	_FORCE_INLINE_ Node *_remove_leaf(Node *out_leaf);
	void _fetch_leaves(Node *in_root, LocalVector<Node *> &out_leaves, int in_depth = -1);
	static int _split(Node **out_leaves, int in_count, const Vector3 &in_org, const Vector3 &in_axis);
	static Volume _bounds(Node **out_leaves, int in_count);
	void _bottom_up(Node **out_leaves, int in_count);
	Node *_top_down(Node **out_leaves, int in_count, int in_bu_threshold);
	Node *_node_sort(Node *out_node, Node *&out_root);

	_FORCE_INLINE_ void _update(Node *out_leaf, int in_lookahead = -1);

	void _extract_leaves(Node *in_node_arg, List<ID> *out_elements);

	_FORCE_INLINE_ bool _ray_aabb(const Vector3 &in_ray_from, const Vector3 &in_ray_inv_direction, const unsigned int in_ray_sign[3], const Vector3 in_bounds_arg[2], real_t &out_tmin, real_t in_lambda_min, real_t in_lambda_max) {
		real_t tmax, tymin, tymax, tzmin, tzmax;
		out_tmin = (in_bounds_arg[in_ray_sign[0]].x - in_ray_from.x) * in_ray_inv_direction.x;
		tmax = (in_bounds_arg[1 - in_ray_sign[0]].x - in_ray_from.x) * in_ray_inv_direction.x;
		tymin = (in_bounds_arg[in_ray_sign[1]].y - in_ray_from.y) * in_ray_inv_direction.y;
		tymax = (in_bounds_arg[1 - in_ray_sign[1]].y - in_ray_from.y) * in_ray_inv_direction.y;

		if ((out_tmin > tymax) || (tymin > tmax)) {
			return false;
		}

		if (tymin > out_tmin) {
			out_tmin = tymin;
		}

		if (tymax < tmax) {
			tmax = tymax;
		}

		tzmin = (in_bounds_arg[in_ray_sign[2]].z - in_ray_from.z) * in_ray_inv_direction.z;
		tzmax = (in_bounds_arg[1 - in_ray_sign[2]].z - in_ray_from.z) * in_ray_inv_direction.z;

		if ((out_tmin > tzmax) || (tzmin > tmax)) {
			return false;
		}
		if (tzmin > out_tmin) {
			out_tmin = tzmin;
		}
		if (tzmax < tmax) {
			tmax = tzmax;
		}
		return ((out_tmin < in_lambda_max) && (tmax > in_lambda_min));
	}

public:
	// Methods
	void clear();
	bool is_empty() const { return (nullptr == bvh_root); }
	void optimize_bottom_up();
	void optimize_top_down(int in_bu_threshold = 128);
	void optimize_incremental(int in_passes);
	ID insert(const AABB &in_box_arg, void *in_userdata);
	bool update(const ID &in_id_arg, const AABB &in_box_arg);
	void remove(const ID &in_id_arg);
	void get_elements(List<ID> *out_elements);

	int get_leaf_count() const;
	int get_max_depth() const;

	/* Discouraged, but works as a reference on how it must be used */
	struct DefaultQueryResult {
		virtual bool operator()(void *in_data_arg) = 0; //return true whether you want to continue the query
		virtual ~DefaultQueryResult() {}
	};

	template <typename QueryResult>
	_FORCE_INLINE_ void aabb_query(const AABB &in_aabb_arg, QueryResult &out_result);
	template <typename QueryResult>
	_FORCE_INLINE_ void convex_query(const Plane *in_planes, int in_plane_count, const Vector3 *in_points_arg, int in_point_count, QueryResult &out_result);
	template <typename QueryResult>
	_FORCE_INLINE_ void ray_query(const Vector3 &in_from, const Vector3 &in_to, QueryResult &out_result);

	void set_index(uint32_t in_index);
	uint32_t get_index() const;

	~DynamicBVH();
};

template <typename QueryResult>
void DynamicBVH::aabb_query(const AABB &in_box_arg, QueryResult &out_result) {
	if (!bvh_root) {
		return;
	}

	Volume volume;
	volume.min = in_box_arg.position;
	volume.max = in_box_arg.position + in_box_arg.size;

	const Node **alloca_stack = (const Node **)alloca(ALLOCA_STACK_SIZE * sizeof(const Node *));
	const Node **stack = alloca_stack;
	stack[0] = bvh_root;
	int32_t depth = 1;
	int32_t threshold = ALLOCA_STACK_SIZE - 2;

	LocalVector<const Node *> aux_stack; //only used in rare occasions when you run out of alloca memory because tree is too unbalanced. Should correct itself over time.

	do {
		depth--;
		const Node *n = stack[depth];
		if (n->volume.intersects(volume)) {
			if (n->is_internal()) {
				if (depth > threshold) {
					if (aux_stack.is_empty()) {
						aux_stack.resize(ALLOCA_STACK_SIZE * 2);
						memcpy(aux_stack.ptr(), alloca_stack, ALLOCA_STACK_SIZE * sizeof(const Node *));
						alloca_stack = nullptr;
					} else {
						aux_stack.resize(aux_stack.size() * 2);
					}
					stack = aux_stack.ptr();
					threshold = aux_stack.size() - 2;
				}
				stack[depth++] = n->children[0];
				stack[depth++] = n->children[1];
			} else {
				if (out_result(n->data)) {
					return;
				}
			}
		}
	} while (depth > 0);
}

template <typename QueryResult>
void DynamicBVH::convex_query(const Plane *in_planes, int in_plane_count, const Vector3 *in_points_arg, int in_point_count, QueryResult &out_result) {
	if (!bvh_root) {
		return;
	}

	//generate a volume anyway to improve pre-testing
	Volume volume;
	for (int i = 0; i < in_point_count; i++) {
		if (i == 0) {
			volume.min = in_points_arg[0];
			volume.max = in_points_arg[0];
		} else {
			volume.min = volume.min.min(in_points_arg[i]);
			volume.max = volume.max.max(in_points_arg[i]);
		}
	}

	const Node **alloca_stack = (const Node **)alloca(ALLOCA_STACK_SIZE * sizeof(const Node *));
	const Node **stack = alloca_stack;
	stack[0] = bvh_root;
	int32_t depth = 1;
	int32_t threshold = ALLOCA_STACK_SIZE - 2;

	LocalVector<const Node *> aux_stack; //only used in rare occasions when you run out of alloca memory because tree is too unbalanced. Should correct itself over time.

	do {
		depth--;
		const Node *n = stack[depth];
		if (n->volume.intersects(volume) && n->volume.intersects_convex(in_planes, in_plane_count, in_points_arg, in_point_count)) {
			if (n->is_internal()) {
				if (depth > threshold) {
					if (aux_stack.is_empty()) {
						aux_stack.resize(ALLOCA_STACK_SIZE * 2);
						memcpy(aux_stack.ptr(), alloca_stack, ALLOCA_STACK_SIZE * sizeof(const Node *));
						alloca_stack = nullptr;
					} else {
						aux_stack.resize(aux_stack.size() * 2);
					}
					stack = aux_stack.ptr();
					threshold = aux_stack.size() - 2;
				}
				stack[depth++] = n->children[0];
				stack[depth++] = n->children[1];
			} else {
				if (out_result(n->data)) {
					return;
				}
			}
		}
	} while (depth > 0);
}
template <typename QueryResult>
void DynamicBVH::ray_query(const Vector3 &in_from, const Vector3 &in_to, QueryResult &out_result) {
	if (!bvh_root) {
		return;
	}

	Vector3 ray_dir = (in_to - in_from);
	ray_dir.normalize();

	///what about division by zero? --> just set rayDirection[i] to INF/B3_LARGE_FLOAT
	Vector3 inv_dir;
	inv_dir[0] = ray_dir[0] == real_t(0.0) ? real_t(1e20) : real_t(1.0) / ray_dir[0];
	inv_dir[1] = ray_dir[1] == real_t(0.0) ? real_t(1e20) : real_t(1.0) / ray_dir[1];
	inv_dir[2] = ray_dir[2] == real_t(0.0) ? real_t(1e20) : real_t(1.0) / ray_dir[2];
	unsigned int signs[3] = { inv_dir[0] < 0.0, inv_dir[1] < 0.0, inv_dir[2] < 0.0 };

	real_t lambda_max = ray_dir.dot(in_to - in_from);

	Vector3 bounds[2];

	const Node **alloca_stack = (const Node **)alloca(ALLOCA_STACK_SIZE * sizeof(const Node *));
	const Node **stack = alloca_stack;
	stack[0] = bvh_root;
	int32_t depth = 1;
	int32_t threshold = ALLOCA_STACK_SIZE - 2;

	LocalVector<const Node *> aux_stack; //only used in rare occasions when you run out of alloca memory because tree is too unbalanced. Should correct itself over time.

	do {
		depth--;
		const Node *node = stack[depth];
		bounds[0] = node->volume.min;
		bounds[1] = node->volume.max;
		real_t tmin = 1.f, lambda_min = 0.f;
		unsigned int result1 = false;
		result1 = _ray_aabb(in_from, inv_dir, signs, bounds, tmin, lambda_min, lambda_max);
		if (result1) {
			if (node->is_internal()) {
				if (depth > threshold) {
					if (aux_stack.is_empty()) {
						aux_stack.resize(ALLOCA_STACK_SIZE * 2);
						memcpy(aux_stack.ptr(), alloca_stack, ALLOCA_STACK_SIZE * sizeof(const Node *));
						alloca_stack = nullptr;
					} else {
						aux_stack.resize(aux_stack.size() * 2);
					}
					stack = aux_stack.ptr();
					threshold = aux_stack.size() - 2;
				}
				stack[depth++] = node->children[0];
				stack[depth++] = node->children[1];
			} else {
				if (out_result(node->data)) {
					return;
				}
			}
		}
	} while (depth > 0);
}
