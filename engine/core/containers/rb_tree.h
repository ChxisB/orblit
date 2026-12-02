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
	inline void _set_color(Element *p_node, int p_color) {
		ERR_FAIL_COND(p_node == _nil && p_color == RBTREE_RED);
		p_node->color = p_color;
	}

	inline void _rotate_left(Element *p_node) {
		Element *r = p_node->right;
		p_node->right = r->left;
		if (r->left != _nil) {
			r->left->parent = p_node;
		}
		r->parent = p_node->parent;
		if (p_node == p_node->parent->left) {
			p_node->parent->left = r;
		} else {
			p_node->parent->right = r;
		}

		r->left = p_node;
		p_node->parent = r;
	}

	inline void _rotate_right(Element *p_node) {
		Element *l = p_node->left;
		p_node->left = l->right;
		if (l->right != _nil) {
			l->right->parent = p_node;
		}
		l->parent = p_node->parent;
		if (p_node == p_node->parent->right) {
			p_node->parent->right = l;
		} else {
			p_node->parent->left = l;
		}

		l->right = p_node;
		p_node->parent = l;
	}

	inline Element *_successor(Element *p_node) const {
		Element *node = p_node;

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
				return nullptr; // No successor, as p_node = last node
			}
			return node->parent;
		}
	}

	inline Element *_predecessor(Element *p_node) const {
		Element *node = p_node;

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
				return nullptr; // No predecessor, as p_node = first node.
			}
			return node->parent;
		}
	}

	void _insert_rb_fix(Element *p_new_node) {
		Element *node = p_new_node;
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

	void _erase_fix_rb(Element *p_node) {
		Element *root = _root->left;
		Element *node = _nil;
		Element *sibling = p_node;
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

		ERR_FAIL_COND(_nil->color != RBTREE_BLACK);
	}

	void _erase(Element *p_node) {
		Element *rp = ((p_node->left == _nil) || (p_node->right == _nil)) ? p_node : p_node->_next;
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

		if (rp != p_node) {
			ERR_FAIL_COND(rp == _nil);

			rp->left = p_node->left;
			rp->right = p_node->right;
			rp->parent = p_node->parent;
			rp->color = p_node->color;
			if (p_node->left != _nil) {
				p_node->left->parent = rp;
			}
			if (p_node->right != _nil) {
				p_node->right->parent = rp;
			}

			if (p_node == p_node->parent->left) {
				p_node->parent->left = rp;
			} else {
				p_node->parent->right = rp;
			}
		}

		if (p_node->_next) {
			p_node->_next->_prev = p_node->_prev;
		}
		if (p_node->_prev) {
			p_node->_prev->_next = p_node->_next;
		}

		memdelete_allocator<Element, A>(p_node);
		size_cache--;
		ERR_FAIL_COND(_nil->color == RBTREE_RED);
	}

	void _calculate_depth(Element *p_element, int &p_max_d, int p_d) const {
		if (p_element == _nil) {
			return;
		}

		_calculate_depth(p_element->left, p_max_d, p_d + 1);
		_calculate_depth(p_element->right, p_max_d, p_d + 1);

		if (p_d > p_max_d) {
			p_max_d = p_d;
		}
	}

	void _cleanup_tree(Element *p_element) {
		if (p_element == _nil) {
			return;
		}

		_cleanup_tree(p_element->left);
		_cleanup_tree(p_element->right);
		memdelete_allocator<Element, A>(p_element);
	}

public:
	// The caller builds the root, since an element may have no default constructor.
	void create_root(Element *p_root) {
		_root = p_root;
		_root->parent = _root->left = _root->right = _nil;
		_root->color = RBTREE_BLACK;
	}

	void free_root() {
		if (_root) {
			memdelete_allocator<Element, A>(_root);
			_root = nullptr;
		}
	}

	// Links a new node under p_parent, then rebalances. The tree must have a root.
	void attach(Element *p_node, Element *p_parent, bool p_as_left) {
		p_node->parent = p_parent;
		p_node->right = _nil;
		p_node->left = _nil;

		if (p_as_left) {
			p_parent->left = p_node;
		} else {
			p_parent->right = p_node;
		}

		p_node->_next = _successor(p_node);
		p_node->_prev = _predecessor(p_node);
		if (p_node->_next) {
			p_node->_next->_prev = p_node;
		}
		if (p_node->_prev) {
			p_node->_prev->_next = p_node;
		}

		size_cache++;
		_insert_rb_fix(p_node);
	}

	void erase(Element *p_element) {
		if (!_root || !p_element) {
			return;
		}

		_erase(p_element);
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

	void swap(RBTree &p_other) {
		SWAP(_root, p_other._root);
		SWAP(size_cache, p_other.size_cache);
	}

	~RBTree() {
		free_root();
	}
};
