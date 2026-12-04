/**************************************************************************/
/*  rb_tree.h                                                             */

#pragma once

#include "core/error/error_macros.h"
#include "core/os/memory.h"
#include "core/typedefs.h"

// Not RB_RED and RB_BLACK, which BSD's <sys/tree.h> defines as macros.
enum RBColor {
	RBTREE_RED,
	RBTREE_BLACK,
};

// `_GlobalNil`, the shared nil node, starts with color 1.
static_assert(RBTREE_BLACK == 1);

template <typename Element, typename A>
class RBTree;

// The links of one tree node. An element class derives from this with itself as `Element`.
// The first four fields match `_GlobalNil`, which stands in for the nil node.
template <typename Element>
class RBTreeNode {
	template <typename E, typename A>
	friend class RBTree;

protected:
	int color = RBTREE_RED;
	Element *right = nullptr;
	Element *left = nullptr;
	Element *parent = nullptr;
	Element *_next = nullptr;
	Element *_prev = nullptr;

public:
	const Element *next() const {
		return _next;
	}
	Element *next() {
		return _next;
	}
	const Element *prev() const {
		return _prev;
	}
	Element *prev() {
		return _prev;
	}
};

/**
 * The red-black tree behind RBMap and RBSet. It links, unlinks and balances
 * nodes. The caller finds the place for a new node, because only the caller
 * knows what an element holds and how two of them compare.
 *
 * The real tree hangs off the left link of a sentinel root. Elements stay
 * linked in order through their next and prev links.
 *
 * Implementation based on:
 * https://web.archive.org/web/20120507164830/https://web.mit.edu/~emin/www/source_code/red_black_tree/index.html
 */
template <typename Element, typename A>
class RBTree {
public:
	Element *_root = nullptr;
	Element *_nil = reinterpret_cast<Element *>(&_GlobalNilClass::_nil);
	int size_cache = 0;

private:
	inline void _set_color(Element *in_node_arg, int in_color) {
		RETURN_IF(in_node_arg == _nil && in_color == RBTREE_RED);
		in_node_arg->color = in_color;
	}

	inline void _rotate_left(Element *in_node_arg) {
		Element *r = in_node_arg->right;
		in_node_arg->right = r->left;
		if (r->left != _nil) {
			r->left->parent = in_node_arg;
		}
		r->parent = in_node_arg->parent;
		if (in_node_arg == in_node_arg->parent->left) {
			in_node_arg->parent->left = r;
		} else {
			in_node_arg->parent->right = r;
		}

		r->left = in_node_arg;
		in_node_arg->parent = r;
	}

	inline void _rotate_right(Element *in_node_arg) {
		Element *l = in_node_arg->left;
		in_node_arg->left = l->right;
		if (l->right != _nil) {
			l->right->parent = in_node_arg;
		}
		l->parent = in_node_arg->parent;
		if (in_node_arg == in_node_arg->parent->right) {
			in_node_arg->parent->right = l;
		} else {
			in_node_arg->parent->left = l;
		}

		l->right = in_node_arg;
		in_node_arg->parent = l;
	}

	inline Element *_successor(Element *in_node_arg) const {
		Element *node = in_node_arg;

		if (node->right != _nil) {
			node = node->right;
			while (node->left != _nil) { /* returns the minimum of the right subtree of node */
				node = node->left;
			}
			return node;
		} else {
			while (node == node->parent->right) {
				node = node->parent;
			}

			if (node->parent == _root) {
				return nullptr; // No successor, as in_node_arg = last node
			}
			return node->parent;
		}
	}

	inline Element *_predecessor(Element *in_node_arg) const {
		Element *node = in_node_arg;

		if (node->left != _nil) {
			node = node->left;
			while (node->right != _nil) { /* returns the minimum of the left subtree of node */
				node = node->right;
			}
			return node;
		} else {
			while (node == node->parent->left) {
				node = node->parent;
			}

			if (node == _root) {
				return nullptr; // No predecessor, as in_node_arg = first node.
			}
			return node->parent;
		}
	}

	void _insert_rb_fix(Element *in_new_node) {
		Element *node = in_new_node;
		Element *nparent = node->parent;
		Element *ngrand_parent = nullptr;

		while (nparent->color == RBTREE_RED) {
			ngrand_parent = nparent->parent;

			if (nparent == ngrand_parent->left) {
				if (ngrand_parent->right->color == RBTREE_RED) {
					_set_color(nparent, RBTREE_BLACK);
					_set_color(ngrand_parent->right, RBTREE_BLACK);
					_set_color(ngrand_parent, RBTREE_RED);
					node = ngrand_parent;
					nparent = node->parent;
				} else {
					if (node == nparent->right) {
						_rotate_left(nparent);
						node = nparent;
						nparent = node->parent;
					}
					_set_color(nparent, RBTREE_BLACK);
					_set_color(ngrand_parent, RBTREE_RED);
					_rotate_right(ngrand_parent);
				}
			} else {
				if (ngrand_parent->left->color == RBTREE_RED) {
					_set_color(nparent, RBTREE_BLACK);
					_set_color(ngrand_parent->left, RBTREE_BLACK);
					_set_color(ngrand_parent, RBTREE_RED);
					node = ngrand_parent;
					nparent = node->parent;
				} else {
					if (node == nparent->left) {
						_rotate_right(nparent);
						node = nparent;
						nparent = node->parent;
					}
					_set_color(nparent, RBTREE_BLACK);
					_set_color(ngrand_parent, RBTREE_RED);
					_rotate_left(ngrand_parent);
				}
			}
		}

		_set_color(_root->left, RBTREE_BLACK);
	}

	void _erase_fix_rb(Element *in_node_arg) {
		Element *root = _root->left;
		Element *node = _nil;
		Element *sibling = in_node_arg;
		Element *parent = sibling->parent;

		while (node != root) { // If red node found, will exit at a break
			if (sibling->color == RBTREE_RED) {
				_set_color(sibling, RBTREE_BLACK);
				_set_color(parent, RBTREE_RED);
				if (sibling == parent->right) {
					sibling = sibling->left;
					_rotate_left(parent);
				} else {
					sibling = sibling->right;
					_rotate_right(parent);
				}
			}
			if ((sibling->left->color == RBTREE_BLACK) && (sibling->right->color == RBTREE_BLACK)) {
				_set_color(sibling, RBTREE_RED);
				if (parent->color == RBTREE_RED) {
					_set_color(parent, RBTREE_BLACK);
					break;
				} else { // loop: haven't found any red nodes yet
					node = parent;
					parent = node->parent;
					sibling = (node == parent->left) ? parent->right : parent->left;
				}
			} else {
				if (sibling == parent->right) {
					if (sibling->right->color == RBTREE_BLACK) {
						_set_color(sibling->left, RBTREE_BLACK);
						_set_color(sibling, RBTREE_RED);
						_rotate_right(sibling);
						sibling = sibling->parent;
					}
					_set_color(sibling, parent->color);
					_set_color(parent, RBTREE_BLACK);
					_set_color(sibling->right, RBTREE_BLACK);
					_rotate_left(parent);
					break;
				} else {
					if (sibling->left->color == RBTREE_BLACK) {
						_set_color(sibling->right, RBTREE_BLACK);
						_set_color(sibling, RBTREE_RED);
						_rotate_left(sibling);
						sibling = sibling->parent;
					}

					_set_color(sibling, parent->color);
					_set_color(parent, RBTREE_BLACK);
					_set_color(sibling->left, RBTREE_BLACK);
					_rotate_right(parent);
					break;
				}
			}
		}

		RETURN_IF(_nil->color != RBTREE_BLACK);
	}

	void _erase(Element *in_node_arg) {
		Element *rp = ((in_node_arg->left == _nil) || (in_node_arg->right == _nil)) ? in_node_arg : in_node_arg->_next;
		Element *node = (rp->left == _nil) ? rp->right : rp->left;

		Element *sibling = nullptr;
		if (rp == rp->parent->left) {
			rp->parent->left = node;
			sibling = rp->parent->right;
		} else {
			rp->parent->right = node;
			sibling = rp->parent->left;
		}

		if (node->color == RBTREE_RED) {
			node->parent = rp->parent;
			_set_color(node, RBTREE_BLACK);
		} else if (rp->color == RBTREE_BLACK && rp->parent != _root) {
			_erase_fix_rb(sibling);
		}

		if (rp != in_node_arg) {
			RETURN_IF(rp == _nil);

			rp->left = in_node_arg->left;
			rp->right = in_node_arg->right;
			rp->parent = in_node_arg->parent;
			rp->color = in_node_arg->color;
			if (in_node_arg->left != _nil) {
				in_node_arg->left->parent = rp;
			}
			if (in_node_arg->right != _nil) {
				in_node_arg->right->parent = rp;
			}

			if (in_node_arg == in_node_arg->parent->left) {
				in_node_arg->parent->left = rp;
			} else {
				in_node_arg->parent->right = rp;
			}
		}

		if (in_node_arg->_next) {
			in_node_arg->_next->_prev = in_node_arg->_prev;
		}
		if (in_node_arg->_prev) {
			in_node_arg->_prev->_next = in_node_arg->_next;
		}

		heap_delete_with_allocator<Element, A>(in_node_arg);
		size_cache--;
		RETURN_IF(_nil->color == RBTREE_RED);
	}

	void _calculate_depth(Element *in_element, int &in_max_d, int in_d) const {
		if (in_element == _nil) {
			return;
		}

		_calculate_depth(in_element->left, in_max_d, in_d + 1);
		_calculate_depth(in_element->right, in_max_d, in_d + 1);

		if (in_d > in_max_d) {
			in_max_d = in_d;
		}
	}

	void _cleanup_tree(Element *in_element) {
		if (in_element == _nil) {
			return;
		}

		_cleanup_tree(in_element->left);
		_cleanup_tree(in_element->right);
		heap_delete_with_allocator<Element, A>(in_element);
	}

public:
	// The caller builds the root, since an element may have no default constructor.
	void create_root(Element *in_root) {
		_root = in_root;
		_root->parent = _root->left = _root->right = _nil;
		_root->color = RBTREE_BLACK;
	}

	void free_root() {
		if (_root) {
			heap_delete_with_allocator<Element, A>(_root);
			_root = nullptr;
		}
	}

	// Links a new node under in_parent, then rebalances. The tree must have a root.
	void attach(Element *in_node_arg, Element *in_parent, bool in_as_left) {
		in_node_arg->parent = in_parent;
		in_node_arg->right = _nil;
		in_node_arg->left = _nil;

		if (in_as_left) {
			in_parent->left = in_node_arg;
		} else {
			in_parent->right = in_node_arg;
		}

		in_node_arg->_next = _successor(in_node_arg);
		in_node_arg->_prev = _predecessor(in_node_arg);
		if (in_node_arg->_next) {
			in_node_arg->_next->_prev = in_node_arg;
		}
		if (in_node_arg->_prev) {
			in_node_arg->_prev->_next = in_node_arg;
		}

		size_cache++;
		_insert_rb_fix(in_node_arg);
	}

	void erase(Element *in_element) {
		if (!_root || !in_element) {
			return;
		}

		_erase(in_element);
		if (size_cache == 0) {
			free_root();
		}
	}

	Element *front() const {
		if (!_root) {
			return nullptr;
		}

		Element *e = _root->left;
		if (e == _nil) {
			return nullptr;
		}

		while (e->left != _nil) {
			e = e->left;
		}

		return e;
	}

	Element *back() const {
		if (!_root) {
			return nullptr;
		}

		Element *e = _root->left;
		if (e == _nil) {
			return nullptr;
		}

		while (e->right != _nil) {
			e = e->right;
		}

		return e;
	}

	int calculate_depth() const {
		// used for debug mostly
		if (!_root) {
			return 0;
		}

		int max_d = 0;
		_calculate_depth(_root->left, max_d, 0);
		return max_d;
	}

	void clear() {
		if (!_root) {
			return;
		}

		_cleanup_tree(_root->left);
		_root->left = _nil;
		size_cache = 0;
		free_root();
	}

	void swap(RBTree &in_other) {
		SWAP(_root, in_other._root);
		SWAP(size_cache, in_other.size_cache);
	}

	~RBTree() {
		free_root();
	}
};
