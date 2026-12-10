/**************************************************************************/
/*  box_tree_spatial.cpp                                                  */

#include "box_tree_spatial.h"

OrblitBoxTree3D::Ray::Ray(const Vector3 &p_from, const Vector3 &p_to) :
		from(p_from) {
	// A zero component gives an infinite slope, which the slab test handles.
	inv_delta = Vector3(1, 1, 1) / (p_to - p_from);
}

bool OrblitBoxTree3D::Ray::enters(const Box &p_box, real_t p_limit, real_t &r_entry) const {
	real_t t_min = 0;
	real_t t_max = p_limit;
	for (int axis = 0; axis < 3; axis++) {
		// The epsilon keeps a segment that runs along a face from giving 0 times infinity.
		const real_t t_lo = (p_box.lo[axis] - from[axis] - CMP_EPSILON) * inv_delta[axis];
		const real_t t_hi = (p_box.hi[axis] - from[axis] + CMP_EPSILON) * inv_delta[axis];
		t_min = MAX(t_min, MIN(t_lo, t_hi));
		t_max = MIN(t_max, MAX(t_lo, t_hi));
	}
	r_entry = t_min;
	return t_min <= t_max;
}

int32_t OrblitBoxTree3D::insert(const Box &p_box, uint32_t p_value) {
	const int32_t leaf = _alloc_node();
	nodes[leaf].box = p_box;
	nodes[leaf].value = p_value;
	if (root == NONE) {
		root = leaf;
		return leaf;
	}

	const int32_t sibling = _find_sibling(p_box);
	const int32_t above = nodes[sibling].parent;
	const int32_t parent = _alloc_node();
	Node &joined = nodes[parent];
	joined.grown = nodes[sibling].grown;
	joined.parent = above;
	joined.child[0] = sibling;
	joined.child[1] = leaf;
	nodes[sibling].parent = parent;
	nodes[leaf].parent = parent;
	if (above == NONE) {
		root = parent;
	} else {
		_replace_child(above, sibling, parent);
	}
	_refit_upwards(parent);
	CRASH_COND(nodes[root].height >= STACK_SIZE - 1);
	// Inserts and rotations alone leave a loose tree that rays pay for, so the next rebuild splits this path again.
	for (int32_t index = nodes[leaf].parent; index != NONE && !nodes[index].grown; index = nodes[index].parent) {
		nodes[index].grown = true;
	}
	return leaf;
}

void OrblitBoxTree3D::remove(int32_t p_leaf) {
	if (p_leaf == root) {
		root = NONE;
		_free_node(p_leaf);
		return;
	}
	const int32_t parent = nodes[p_leaf].parent;
	const int32_t above = nodes[parent].parent;
	const int32_t sibling = nodes[parent].child[nodes[parent].child[0] == p_leaf ? 1 : 0];
	nodes[sibling].parent = above;
	if (above == NONE) {
		root = sibling;
	} else {
		_replace_child(above, parent, sibling);
	}
	_free_node(parent);
	_free_node(p_leaf);
	_refit_upwards(above);
}

void OrblitBoxTree3D::enlarge(int32_t p_leaf, const Box &p_box) {
	nodes[p_leaf].box = p_box;
	bool growing = true;
	for (int32_t index = nodes[p_leaf].parent; index != NONE; index = nodes[index].parent) {
		Node &node = nodes[index];
		if (growing) {
			const Box merged = node.box.merged(p_box);
			growing = !(merged == node.box);
			node.box = merged;
		} else if (node.grown) {
			// Its ancestors are marked already, and none of them had to grow.
			return;
		}
		node.grown = true;
	}
}

void OrblitBoxTree3D::rebuild() {
	if (root == NONE || !nodes[root].grown) {
		return;
	}
	_take_pieces();
	root = _build(0, pieces.size(), 0);
	nodes[root].parent = NONE;
}

// Frees every grown node and keeps what hangs below them. They are a binary tree with the pieces as leaves, so the
// build needs exactly the nodes this frees.
void OrblitBoxTree3D::_take_pieces() {
	pieces.clear();
	int32_t stack[STACK_SIZE];
	int depth = 0;
	stack[depth++] = root;
	while (depth > 0) {
		const int32_t index = stack[--depth];
		const Node &node = nodes[index];
		if (node.is_leaf() || !node.grown) {
			pieces.push_back({ index, (node.box.lo + node.box.hi) * 0.5 });
			continue;
		}
		stack[depth++] = node.child[0];
		stack[depth++] = node.child[1];
		_free_node(index);
	}
}

int32_t OrblitBoxTree3D::_build(uint32_t p_begin, uint32_t p_end, int p_depth) {
	if (p_end - p_begin == 1) {
		return pieces[p_begin].node;
	}
	const uint32_t middle = p_depth < SPLIT_DEPTH ? _split(p_begin, p_end) : p_begin + (p_end - p_begin) / 2;
	const int32_t child_0 = _build(p_begin, middle, p_depth + 1);
	const int32_t child_1 = _build(middle, p_end, p_depth + 1);
	const int32_t parent = _alloc_node();
	nodes[parent].child[0] = child_0;
	nodes[parent].child[1] = child_1;
	nodes[child_0].parent = parent;
	nodes[child_1].parent = parent;
	_fit(parent);
	return parent;
}

// Puts the pieces whose center lies below the middle of the centers first, on the axis the centers spread along most.
// When every center falls on one side, it splits by count, so each half is smaller.
uint32_t OrblitBoxTree3D::_split(uint32_t p_begin, uint32_t p_end) {
	Box spread = { pieces[p_begin].center, pieces[p_begin].center };
	for (uint32_t i = p_begin + 1; i < p_end; i++) {
		spread.lo = spread.lo.min(pieces[i].center);
		spread.hi = spread.hi.max(pieces[i].center);
	}
	const int axis = (spread.hi - spread.lo).max_axis_index();
	const real_t pivot = (spread.lo[axis] + spread.hi[axis]) * 0.5;
	uint32_t low = p_begin;
	uint32_t high = p_end;
	while (low < high) {
		if (pieces[low].center[axis] < pivot) {
			low++;
		} else {
			SWAP(pieces[low], pieces[--high]);
		}
	}
	return low == p_begin || low == p_end ? p_begin + (p_end - p_begin) / 2 : low;
}

int32_t OrblitBoxTree3D::_alloc_node() {
	if (free_list == NONE) {
		nodes.push_back(Node());
		return int32_t(nodes.size() - 1);
	}
	const int32_t node = free_list;
	free_list = nodes[node].parent;
	nodes[node] = Node();
	return node;
}

void OrblitBoxTree3D::_free_node(int32_t p_node) {
	nodes[p_node].parent = free_list;
	free_list = p_node;
}

// Walks down while pushing the new box lower is cheaper than giving it a parent here, as box2d does.
int32_t OrblitBoxTree3D::_find_sibling(const Box &p_box) const {
	int32_t index = root;
	while (!nodes[index].is_leaf()) {
		const Node &node = nodes[index];
		const real_t combined = node.box.merged(p_box).half_area();
		const real_t cost_here = 2 * combined;
		// Going lower still grows every box on the way down by this much.
		const real_t inherited = 2 * (combined - node.box.half_area());
		const real_t cost_0 = _descend_cost(node.child[0], p_box) + inherited;
		const real_t cost_1 = _descend_cost(node.child[1], p_box) + inherited;
		if (cost_here < cost_0 && cost_here < cost_1) {
			break;
		}
		index = cost_0 < cost_1 ? node.child[0] : node.child[1];
	}
	return index;
}

real_t OrblitBoxTree3D::_descend_cost(int32_t p_child, const Box &p_box) const {
	const Node &child = nodes[p_child];
	const real_t grown = child.box.merged(p_box).half_area();
	return child.is_leaf() ? grown : grown - child.box.half_area();
}

void OrblitBoxTree3D::_replace_child(int32_t p_parent, int32_t p_old, int32_t p_new) {
	Node &parent = nodes[p_parent];
	parent.child[parent.child[0] == p_old ? 0 : 1] = p_new;
}

void OrblitBoxTree3D::_refit_upwards(int32_t p_node) {
	for (int32_t index = p_node; index != NONE; index = nodes[index].parent) {
		_fit(index);
		index = _balance(index);
	}
}

int32_t OrblitBoxTree3D::_balance(int32_t p_node) {
	const Node &node = nodes[p_node];
	if (node.height < 2) {
		return p_node;
	}
	const int32_t lean = nodes[node.child[1]].height - nodes[node.child[0]].height;
	if (lean > 1) {
		return _rotate_up(p_node, 1);
	}
	if (lean < -1) {
		return _rotate_up(p_node, 0);
	}
	return p_node;
}

// Lifts the child on p_side above p_node. The lifted child keeps its taller child and hands the shorter one down
// to p_node, in the place the lifted child left.
int32_t OrblitBoxTree3D::_rotate_up(int32_t p_node, int p_side) {
	const int32_t risen = nodes[p_node].child[p_side];
	const int32_t first = nodes[risen].child[0];
	const int32_t second = nodes[risen].child[1];
	const bool first_taller = nodes[first].height > nodes[second].height;
	const int32_t taller = first_taller ? first : second;
	const int32_t shorter = first_taller ? second : first;

	const int32_t above = nodes[p_node].parent;
	nodes[risen].parent = above;
	if (above == NONE) {
		root = risen;
	} else {
		_replace_child(above, p_node, risen);
	}
	nodes[risen].child[0] = p_node;
	nodes[risen].child[1] = taller;
	// p_node now sits below risen, and a grown node needs a grown parent.
	nodes[risen].grown = nodes[risen].grown || nodes[p_node].grown;
	nodes[p_node].parent = risen;
	nodes[p_node].child[p_side] = shorter;
	nodes[shorter].parent = p_node;
	_fit(p_node);
	_fit(risen);
	return risen;
}

void OrblitBoxTree3D::_fit(int32_t p_node) {
	Node &node = nodes[p_node];
	const Node &child_0 = nodes[node.child[0]];
	const Node &child_1 = nodes[node.child[1]];
	node.box = child_0.box.merged(child_1.box);
	node.height = 1 + MAX(child_0.height, child_1.height);
}

void OrblitBoxTree3D::_push_children(const Ray &p_ray, const Node &p_node, real_t p_limit, RayStack &r_stack) const {
	real_t entry_0;
	real_t entry_1;
	const bool hit_0 = p_ray.enters(nodes[p_node.child[0]].box, p_limit, entry_0);
	const bool hit_1 = p_ray.enters(nodes[p_node.child[1]].box, p_limit, entry_1);
	// The farther child goes on first, so the nearer one comes off first.
	if (hit_0 && hit_1 && entry_0 < entry_1) {
		r_stack.push(p_node.child[1], entry_1);
		r_stack.push(p_node.child[0], entry_0);
		return;
	}
	if (hit_0) {
		r_stack.push(p_node.child[0], entry_0);
	}
	if (hit_1) {
		r_stack.push(p_node.child[1], entry_1);
	}
}
