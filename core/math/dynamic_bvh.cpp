/**************************************************************************/
/*  dynamic_bvh.cpp                                                       */

#include "dynamic_bvh.h"

void DynamicBVH::_delete_node(Node *in_node_arg) {
	node_allocator.free(in_node_arg);
}

void DynamicBVH::_recurse_delete_node(Node *in_node_arg) {
	if (!in_node_arg->is_leaf()) {
		_recurse_delete_node(in_node_arg->children[0]);
		_recurse_delete_node(in_node_arg->children[1]);
	}
	if (in_node_arg == bvh_root) {
		bvh_root = nullptr;
	}
	_delete_node(in_node_arg);
}

DynamicBVH::Node *DynamicBVH::_create_node(Node *in_parent, void *in_data_arg) {
	Node *node = node_allocator.alloc();
	node->parent = in_parent;
	node->data = in_data_arg;
	return (node);
}

DynamicBVH::Node *DynamicBVH::_create_node_with_volume(Node *in_parent, const Volume &in_volume, void *in_data_arg) {
	Node *node = _create_node(in_parent, in_data_arg);
	node->volume = in_volume;
	return node;
}

void DynamicBVH::_insert_leaf(Node *in_root, Node *in_leaf) {
	if (!bvh_root) {
		bvh_root = in_leaf;
		in_leaf->parent = nullptr;
	} else {
		if (!in_root->is_leaf()) {
			do {
				in_root = in_root->children[in_leaf->volume.select_by_proximity(
						in_root->children[0]->volume,
						in_root->children[1]->volume,
						tiebreaker)];
			} while (!in_root->is_leaf());
		}
		Node *prev = in_root->parent;
		Node *node = _create_node_with_volume(prev, in_leaf->volume.merge(in_root->volume), nullptr);
		if (prev) {
			prev->children[in_root->get_index_in_parent()] = node;
			node->children[0] = in_root;
			in_root->parent = node;
			node->children[1] = in_leaf;
			in_leaf->parent = node;
			do {
				if (!prev->volume.contains(node->volume)) {
					prev->volume = prev->children[0]->volume.merge(prev->children[1]->volume);
				} else {
					break;
				}
				node = prev;
			} while (nullptr != (prev = node->parent));
		} else {
			node->children[0] = in_root;
			in_root->parent = node;
			node->children[1] = in_leaf;
			in_leaf->parent = node;
			bvh_root = node;
		}
	}
}

DynamicBVH::Node *DynamicBVH::_remove_leaf(Node *out_leaf) {
	if (out_leaf == bvh_root) {
		bvh_root = nullptr;
		return (nullptr);
	} else {
		Node *parent = out_leaf->parent;
		Node *prev = parent->parent;
		Node *sibling = parent->children[1 - out_leaf->get_index_in_parent()];
		if (prev) {
			prev->children[parent->get_index_in_parent()] = sibling;
			sibling->parent = prev;
			_delete_node(parent);
			while (prev) {
				const Volume pb = prev->volume;
				prev->volume = prev->children[0]->volume.merge(prev->children[1]->volume);
				if (pb.is_not_equal_to(prev->volume)) {
					prev = prev->parent;
				} else {
					break;
				}
			}
			return (prev ? prev : bvh_root);
		} else {
			bvh_root = sibling;
			sibling->parent = nullptr;
			_delete_node(parent);
			return (bvh_root);
		}
	}
}

void DynamicBVH::_fetch_leaves(Node *in_root, LocalVector<Node *> &out_leaves, int in_depth) {
	if (in_root->is_internal() && in_depth) {
		_fetch_leaves(in_root->children[0], out_leaves, in_depth - 1);
		_fetch_leaves(in_root->children[1], out_leaves, in_depth - 1);
		_delete_node(in_root);
	} else {
		out_leaves.push_back(in_root);
	}
}

// Partitions leaves such that leaves[0, n) are on the
// left of axis, and leaves[n, count) are on the right
// of axis. returns N.
int DynamicBVH::_split(Node **out_leaves, int in_count, const Vector3 &in_org, const Vector3 &in_axis) {
	int begin = 0;
	int end = in_count;
	for (;;) {
		while (begin != end && out_leaves[begin]->is_left_of_axis(in_org, in_axis)) {
			++begin;
		}

		if (begin == end) {
			break;
		}

		while (begin != end && !out_leaves[end - 1]->is_left_of_axis(in_org, in_axis)) {
			--end;
		}

		if (begin == end) {
			break;
		}

		// swap out of place nodes
		--end;
		Node *temp = out_leaves[begin];
		out_leaves[begin] = out_leaves[end];
		out_leaves[end] = temp;
		++begin;
	}

	return begin;
}

DynamicBVH::Volume DynamicBVH::_bounds(Node **out_leaves, int in_count) {
	Volume volume = out_leaves[0]->volume;
	for (int i = 1, ni = in_count; i < ni; ++i) {
		volume = volume.merge(out_leaves[i]->volume);
	}
	return (volume);
}

void DynamicBVH::_bottom_up(Node **out_leaves, int in_count) {
	while (in_count > 1) {
		real_t minsize = Math::INF;
		int minidx[2] = { -1, -1 };
		for (int i = 0; i < in_count; ++i) {
			for (int j = i + 1; j < in_count; ++j) {
				const real_t sz = out_leaves[i]->volume.merge(out_leaves[j]->volume).get_size();
				if (sz < minsize) {
					minsize = sz;
					minidx[0] = i;
					minidx[1] = j;
				}
			}
		}
		Node *n[] = { out_leaves[minidx[0]], out_leaves[minidx[1]] };
		Node *p = _create_node_with_volume(nullptr, n[0]->volume.merge(n[1]->volume), nullptr);
		p->children[0] = n[0];
		p->children[1] = n[1];
		n[0]->parent = p;
		n[1]->parent = p;
		out_leaves[minidx[0]] = p;
		out_leaves[minidx[1]] = out_leaves[in_count - 1];
		--in_count;
	}
}

DynamicBVH::Node *DynamicBVH::_top_down(Node **out_leaves, int in_count, int in_bu_threshold) {
	static const Vector3 axis[] = { Vector3(1, 0, 0), Vector3(0, 1, 0), Vector3(0, 0, 1) };

	RETURN_VALUE_IF(in_bu_threshold <= 1, nullptr);
	if (in_count > 1) {
		if (in_count > in_bu_threshold) {
			const Volume vol = _bounds(out_leaves, in_count);
			const Vector3 org = vol.get_center();
			int partition;
			int bestaxis = -1;
			int bestmidp = in_count;
			int splitcount[3][2] = { { 0, 0 }, { 0, 0 }, { 0, 0 } };
			int i;
			for (i = 0; i < in_count; ++i) {
				const Vector3 x = out_leaves[i]->volume.get_center() - org;
				for (int j = 0; j < 3; ++j) {
					++splitcount[j][x.dot(axis[j]) > 0 ? 1 : 0];
				}
			}
			for (i = 0; i < 3; ++i) {
				if ((splitcount[i][0] > 0) && (splitcount[i][1] > 0)) {
					const int midp = (int)Math::abs(real_t(splitcount[i][0] - splitcount[i][1]));
					if (midp < bestmidp) {
						bestaxis = i;
						bestmidp = midp;
					}
				}
			}
			if (bestaxis >= 0) {
				partition = _split(out_leaves, in_count, org, axis[bestaxis]);
				RETURN_VALUE_IF(partition == 0 || partition == in_count, nullptr);
			} else {
				partition = in_count / 2 + 1;
			}

			Node *node = _create_node_with_volume(nullptr, vol, nullptr);
			node->children[0] = _top_down(&out_leaves[0], partition, in_bu_threshold);
			node->children[1] = _top_down(&out_leaves[partition], in_count - partition, in_bu_threshold);
			node->children[0]->parent = node;
			node->children[1]->parent = node;
			return (node);
		} else {
			_bottom_up(out_leaves, in_count);
			return (out_leaves[0]);
		}
	}
	return (out_leaves[0]);
}

DynamicBVH::Node *DynamicBVH::_node_sort(Node *out_node, Node *&out_root) {
	Node *p = out_node->parent;
	RETURN_VALUE_IF(!out_node->is_internal(), nullptr);
	if (p > out_node) {
		const int i = out_node->get_index_in_parent();
		const int j = 1 - i;
		Node *s = p->children[j];
		Node *q = p->parent;
		RETURN_VALUE_IF(out_node != p->children[i], nullptr);
		if (q) {
			q->children[p->get_index_in_parent()] = out_node;
		} else {
			out_root = out_node;
		}
		s->parent = out_node;
		p->parent = out_node;
		out_node->parent = q;
		p->children[0] = out_node->children[0];
		p->children[1] = out_node->children[1];
		out_node->children[0]->parent = p;
		out_node->children[1]->parent = p;
		out_node->children[i] = p;
		out_node->children[j] = s;
		SWAP(p->volume, out_node->volume);
		return (p);
	}
	return (out_node);
}

void DynamicBVH::clear() {
	if (bvh_root) {
		_recurse_delete_node(bvh_root);
	}
	lkhd = -1;
	opath = 0;
}

void DynamicBVH::optimize_bottom_up() {
	if (bvh_root) {
		LocalVector<Node *> leaves;
		_fetch_leaves(bvh_root, leaves);
		_bottom_up(&leaves[0], leaves.size());
		bvh_root = leaves[0];
	}
}

void DynamicBVH::optimize_top_down(int in_bu_threshold) {
	if (bvh_root) {
		LocalVector<Node *> leaves;
		_fetch_leaves(bvh_root, leaves);
		bvh_root = _top_down(&leaves[0], leaves.size(), in_bu_threshold);
	}
}

void DynamicBVH::optimize_incremental(int in_passes) {
	if (in_passes < 0) {
		in_passes = total_leaves;
	}
	if (in_passes > 0) {
		do {
			if (!bvh_root) {
				break;
			}
			Node *node = bvh_root;
			unsigned bit = 0;
			while (node->is_internal()) {
				node = _node_sort(node, bvh_root)->children[(opath >> bit) & 1];
				bit = (bit + 1) & (sizeof(unsigned) * 8 - 1);
			}
			_update(node);
			++opath;
		} while (--in_passes);
	}
}

DynamicBVH::ID DynamicBVH::insert(const AABB &in_box_arg, void *in_userdata) {
	Volume volume;
	volume.min = in_box_arg.position;
	volume.max = in_box_arg.position + in_box_arg.size;

	Node *leaf = _create_node_with_volume(nullptr, volume, in_userdata);
	_insert_leaf(bvh_root, leaf);
	++total_leaves;

	ID id;
	id.node = leaf;

	return id;
}

void DynamicBVH::_update(Node *out_leaf, int in_lookahead) {
	Node *root = _remove_leaf(out_leaf);
	if (root) {
		if (in_lookahead >= 0) {
			for (int i = 0; (i < in_lookahead) && root->parent; ++i) {
				root = root->parent;
			}
		} else {
			root = bvh_root;
		}
	}
	_insert_leaf(root, out_leaf);
}

bool DynamicBVH::update(const ID &in_id_arg, const AABB &in_box_arg) {
	RETURN_VALUE_IF(!in_id_arg.is_valid(), false);
	Node *leaf = in_id_arg.node;

	Volume volume;
	volume.min = in_box_arg.position;
	volume.max = in_box_arg.position + in_box_arg.size;

	if (leaf->volume.min.is_equal_approx(volume.min) && leaf->volume.max.is_equal_approx(volume.max)) {
		// noop
		return false;
	}

	Node *base = _remove_leaf(leaf);
	if (base) {
		if (lkhd >= 0) {
			for (int i = 0; (i < lkhd) && base->parent; ++i) {
				base = base->parent;
			}
		} else {
			base = bvh_root;
		}
	}
	leaf->volume = volume;
	_insert_leaf(base, leaf);
	return true;
}

void DynamicBVH::remove(const ID &in_id_arg) {
	RETURN_IF(!in_id_arg.is_valid());
	Node *leaf = in_id_arg.node;
	_remove_leaf(leaf);
	_delete_node(leaf);
	--total_leaves;
}

void DynamicBVH::_extract_leaves(Node *in_node_arg, List<ID> *out_elements) {
	if (in_node_arg->is_internal()) {
		_extract_leaves(in_node_arg->children[0], out_elements);
		_extract_leaves(in_node_arg->children[1], out_elements);
	} else {
		ID id;
		id.node = in_node_arg;
		out_elements->push_back(id);
	}
}

void DynamicBVH::set_index(uint32_t in_index) {
	RETURN_IF(bvh_root != nullptr);
	index = in_index;
}

uint32_t DynamicBVH::get_index() const {
	return index;
}

void DynamicBVH::get_elements(List<ID> *out_elements) {
	if (bvh_root) {
		_extract_leaves(bvh_root, out_elements);
	}
}

int DynamicBVH::get_leaf_count() const {
	return total_leaves;
}
int DynamicBVH::get_max_depth() const {
	if (bvh_root) {
		int depth = 1;
		int max_depth = 0;
		bvh_root->get_max_depth(depth, max_depth);
		return max_depth;
	} else {
		return 0;
	}
}

DynamicBVH::~DynamicBVH() {
	clear();
}
