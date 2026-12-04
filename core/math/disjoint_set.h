/**************************************************************************/
/*  disjoint_set.h                                                        */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/vector.h"

/* This DisjointSet class uses Find with path compression and Union by rank */
template <typename T, typename H = HashMapHasherDefault, typename C = HashMapComparatorDefault<T>, typename AL = DefaultAllocator>
class DisjointSet {
	struct Element {
		T object;
		Element *parent = nullptr;
		int rank = 0;
	};

	typedef HashMap<T, Element *, H, C> MapT;

	MapT elements;

	Element *get_parent(Element *out_element_arg);

	_FORCE_INLINE_ Element *insert_or_get(T in_object);

public:
	~DisjointSet();

	_FORCE_INLINE_ void insert(T in_object) { (void)insert_or_get(in_object); }

	void create_union(T in_left_arg, T in_right_arg);

	void get_representatives(Vector<T> &out_out_roots);

	void get_members(Vector<T> &out_out_members, T in_representative);
};

/* FUNCTIONS */

template <typename T, typename H, typename C, typename AL>
DisjointSet<T, H, C, AL>::~DisjointSet() {
	for (KeyValue<T, Element *> &E : elements) {
		heap_delete_with_allocator<Element, AL>(E.value);
	}
}

template <typename T, typename H, typename C, typename AL>
typename DisjointSet<T, H, C, AL>::Element *DisjointSet<T, H, C, AL>::get_parent(Element *out_element_arg) {
	if (out_element_arg->parent != out_element_arg) {
		out_element_arg->parent = get_parent(out_element_arg->parent);
	}

	return out_element_arg->parent;
}

template <typename T, typename H, typename C, typename AL>
typename DisjointSet<T, H, C, AL>::Element *DisjointSet<T, H, C, AL>::insert_or_get(T in_object) {
	typename MapT::Iterator itr = elements.find(in_object);
	if (itr != nullptr) {
		return itr->value;
	}

	Element *new_element = heap_new_with_allocator(Element, AL);
	new_element->object = in_object;
	new_element->parent = new_element;
	elements.insert(in_object, new_element);

	return new_element;
}

template <typename T, typename H, typename C, typename AL>
void DisjointSet<T, H, C, AL>::create_union(T in_left_arg, T in_right_arg) {
	Element *x = insert_or_get(in_left_arg);
	Element *y = insert_or_get(in_right_arg);

	Element *x_root = get_parent(x);
	Element *y_root = get_parent(y);

	// Already in the same set
	if (x_root == y_root) {
		return;
	}

	// Not in the same set, merge
	if (x_root->rank < y_root->rank) {
		SWAP(x_root, y_root);
	}

	// Merge y_root into x_root
	y_root->parent = x_root;
	if (x_root->rank == y_root->rank) {
		++x_root->rank;
	}
}

template <typename T, typename H, typename C, typename AL>
void DisjointSet<T, H, C, AL>::get_representatives(Vector<T> &out_out_representatives) {
	for (KeyValue<T, Element *> &E : elements) {
		Element *element = E.value;
		if (element->parent == element) {
			out_out_representatives.push_back(element->object);
		}
	}
}

template <typename T, typename H, typename C, typename AL>
void DisjointSet<T, H, C, AL>::get_members(Vector<T> &out_out_members, T in_representative) {
	typename MapT::Iterator rep_itr = elements.find(in_representative);
	RETURN_IF_NULL(rep_itr);

	Element *rep_element = rep_itr->value;
	RETURN_IF(rep_element->parent != rep_element);

	for (KeyValue<T, Element *> &E : elements) {
		Element *parent = get_parent(E.value);
		if (parent == rep_element) {
			out_out_members.push_back(E.key);
		}
	}
}
