/**************************************************************************/
/*  box_tree_spatial.h                                                    */

#pragma once

#include "core/containers/local_vector.h"
#include "core/math/vector3.h"

// A binary tree of boxes, as box2d's dynamic tree is. A new leaf goes where it grows the surface area least, and
// rotations keep the tree balanced. A moved leaf grows its ancestors in place, and rebuild later tidies only the
// part those moves loosened. Leaves keep their node index while the tree reshapes around them.
class OrblitBoxTree3D final {
public:
	static constexpr int32_t NONE = -1;

	struct Box {
		Vector3 lo;
		Vector3 hi;

		[[nodiscard]] bool overlaps(const Box &in_other) const {
			return lo.x <= in_other.hi.x && in_other.lo.x <= hi.x && lo.y <= in_other.hi.y && in_other.lo.y <= hi.y && lo.z <= in_other.hi.z && in_other.lo.z <= hi.z;
		}
		[[nodiscard]] bool contains(const Vector3 &in_point) const {
			return lo.x <= in_point.x && in_point.x <= hi.x && lo.y <= in_point.y && in_point.y <= hi.y && lo.z <= in_point.z && in_point.z <= hi.z;
		}
		[[nodiscard]] Box merged(const Box &in_other) const { return { lo.min(in_other.lo), hi.max(in_other.hi) }; }
		// Half the surface area. It ranks places to insert as box2d's perimeter does in 2D.
		[[nodiscard]] real_t half_area() const {
			const Vector3 size = hi - lo;
			return size.x * size.y + size.y * size.z + size.z * size.x;
		}
		bool operator==(const Box &in_other) const { return lo == in_other.lo && hi == in_other.hi; }
	};

	// A segment set up for slab tests, so each box costs multiplies and no divides.
	struct Ray {
		Vector3 from;
		Vector3 inv_delta;

		Ray(const Vector3 &in_from, const Vector3 &in_to);
		// Where the segment enters in_box_arg, as a fraction of its length, or 0 when it starts inside.
		// False when it misses the box or enters past in_limit.
		bool enters(const Box &in_box_arg, real_t in_limit, real_t &out_entry) const;
	};

	int32_t insert(const Box &in_box_arg, uint32_t in_value);
	void remove(int32_t in_leaf);
	// Gives in_leaf a new box and grows its ancestors to hold it. A remove and an insert cost several times more, and
	// a falling pile moves most of its leaves every step.
	void enlarge(int32_t in_leaf, const Box &in_box_arg);
	// Splits the leaves under grown nodes again, at the middle of their centers on the longest axis, as box2d does.
	// Subtrees no leaf grew inside stay as they are.
	void rebuild();
	[[nodiscard]] int32_t get_height() const { return root == NONE ? 0 : nodes[root].height; }

	// Calls in_visit(value) for each leaf whose box passes in_test. A node that fails in_test is not opened.
	template <typename TEST, typename VISIT>
	void walk(const TEST &in_test, const VISIT &in_visit) const {
		if (root == NONE) {
			return;
		}
		int32_t stack[STACK_SIZE];
		int depth = 0;
		stack[depth++] = root;
		while (depth > 0) {
			const Node &node = nodes[stack[--depth]];
			if (!in_test(node.box)) {
				continue;
			}
			if (node.is_leaf()) {
				in_visit(node.value);
				continue;
			}
			stack[depth++] = node.child[0];
			stack[depth++] = node.child[1];
		}
	}

	// Visits the leaves along in_ray nearest box first and never opens a box that begins past the limit.
	// in_visit(value, limit) returns the limit to keep, lower after a nearer hit.
	template <typename VISIT>
	void ray_nearest(const Ray &in_ray, real_t &out_limit, const VISIT &in_visit) const {
		RayStack stack;
		real_t entry;
		if (root == NONE || !in_ray.enters(nodes[root].box, out_limit, entry)) {
			return;
		}
		stack.push(root, entry);
		while (stack.depth > 0) {
			const RayStack::Entry top = stack.entries[--stack.depth];
			if (top.entry > out_limit) {
				continue;
			}
			const Node &node = nodes[top.node];
			if (node.is_leaf()) {
				out_limit = in_visit(node.value, out_limit);
				continue;
			}
			_push_children(in_ray, node, out_limit, stack);
		}
	}

private:
	// Rotations keep the height near 1.44 log2 of the leaf count, so 256 levels is never reached.
	static constexpr int STACK_SIZE = 256;

	struct Node {
		Box box;
		// The next free node while this one is on the free list.
		int32_t parent = NONE;
		int32_t child[2] = { NONE, NONE };
		uint32_t value = 0;
		int32_t height = 0;
		// A leaf below grew this box. The parent of a grown node is grown too, so rebuild finds them all from the root.
		bool grown = false;

		[[nodiscard]] bool is_leaf() const { return child[0] == NONE; }
	};

	// A node rebuild places under new parents: a leaf, or a subtree that nothing grew in.
	struct Piece {
		int32_t node;
		Vector3 center;
	};
	// Past this depth a rebuild splits by count, so leaves packed far tighter than their spread still build shallow.
	static constexpr int SPLIT_DEPTH = 64;

	struct RayStack {
		struct Entry {
			int32_t node;
			real_t entry;
		};
		Entry entries[STACK_SIZE];
		int depth = 0;

		void push(int32_t in_node_arg, real_t in_entry) { entries[depth++] = { in_node_arg, in_entry }; }
	};

	LocalVector<Node> nodes;
	int32_t root = NONE;
	int32_t free_list = NONE;
	// Kept between rebuilds so the memory is reused.
	LocalVector<Piece> pieces;

	int32_t _alloc_node();
	void _free_node(int32_t in_node_arg);
	[[nodiscard]] int32_t _find_sibling(const Box &in_box_arg) const;
	[[nodiscard]] real_t _descend_cost(int32_t in_child, const Box &in_box_arg) const;
	void _replace_child(int32_t in_parent, int32_t in_old, int32_t in_new);
	void _refit_upwards(int32_t in_node_arg);
	int32_t _balance(int32_t in_node_arg);
	int32_t _rotate_up(int32_t in_node_arg, int in_side);
	void _fit(int32_t in_node_arg);
	void _take_pieces();
	int32_t _build(uint32_t in_begin, uint32_t in_end_arg, int in_depth);
	[[nodiscard]] uint32_t _split(uint32_t in_begin, uint32_t in_end_arg);
	void _push_children(const Ray &in_ray, const Node &in_node_arg, real_t in_limit, RayStack &out_stack) const;
};
