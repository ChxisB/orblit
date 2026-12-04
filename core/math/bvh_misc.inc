int _handle_get_tree_id(BVHHandle in_handle_arg) const {
	if (USE_PAIRS) {
		return _extra[in_handle_arg.id()].tree_id;
	}
	return 0;
}

public:
void _handle_sort(BVHHandle &in_ha, BVHHandle &in_hb) const {
	if (in_ha.id() > in_hb.id()) {
		BVHHandle temp = in_hb;
		in_hb = in_ha;
		in_ha = temp;
	}
}

private:
void create_root_node(int in_tree_arg) {
	// if there is no root node, create one
	if (_root_node_id[in_tree_arg] == BVHCommon::INVALID) {
		uint32_t root_node_id;
		TNode *node = _nodes.request(root_node_id);
		node->clear();
		_root_node_id[in_tree_arg] = root_node_id;

		// make the root node a leaf
		uint32_t leaf_id;
		TLeaf *leaf = _leaves.request(leaf_id);
		leaf->clear();
		node->neg_leaf_id = -(int)leaf_id;
	}
}

bool node_is_leaf_full(TNode &out_tnode) const {
	const TLeaf &leaf = _node_get_leaf(out_tnode);
	return leaf.is_full();
}

public:
TLeaf &_node_get_leaf(TNode &out_tnode) {
	BVH_ASSERT(out_tnode.is_leaf());
	return _leaves[out_tnode.get_leaf_id()];
}

const TLeaf &_node_get_leaf(const TNode &in_tnode) const {
	BVH_ASSERT(in_tnode.is_leaf());
	return _leaves[in_tnode.get_leaf_id()];
}

private:
