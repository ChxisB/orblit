/**************************************************************************/
/*  list.h                                                                */

#pragma once

#include "core/containers/sort_list.h"
#include "core/error/error_macros.h"
#include "core/os/memory.h"

#include <initializer_list>

// A doubly linked list whose nodes never move, so an Element pointer stays
// valid until that element is erased.
//
// The List object is one pointer wide. Everything else sits in a Header that is
// allocated on the first insert. An erased node is parked in the Header and
// reused by the next insert. A queue that pushes and pops at a steady rate
// therefore stops calling the allocator.
template <typename T, typename A = DefaultAllocator>
class _WARN_UNUSED_ List {
	struct Header;

public:
	class Element {
		friend class List<T, A>;

		T value;
		Element *next_node = nullptr;
		Element *prev_node = nullptr;
		Header *owner = nullptr;

		Element(const T &in_value, Header *in_owner) :
				value(in_value), owner(in_owner) {}

	public:
		_FORCE_INLINE_ const Element *next() const { return next_node; }
		_FORCE_INLINE_ Element *next() { return next_node; }

		_FORCE_INLINE_ const Element *prev() const { return prev_node; }
		_FORCE_INLINE_ Element *prev() { return prev_node; }

		_FORCE_INLINE_ const T &operator*() const { return value; }
		_FORCE_INLINE_ const T *operator->() const { return &value; }
		_FORCE_INLINE_ T &operator*() { return value; }
		_FORCE_INLINE_ T *operator->() { return &value; }

		_FORCE_INLINE_ T &get() { return value; }
		_FORCE_INLINE_ const T &get() const { return value; }
		_FORCE_INLINE_ void set(const T &in_value) { value = in_value; }

		// Removes this element from its list and destroys it. Do not touch the
		// element afterwards.
		void erase() { owner->erase(this); }

		// Moves this element to the end of another list without copying the value.
		void transfer_to_back(List<T, A> *in_destination) {
			owner->unlink(this);
			Header *target = in_destination->header_for_insert();
			owner = target;
			target->link_between(this, target->last, nullptr);
		}
	};

	typedef T ValueType;

	struct ConstIterator {
		_FORCE_INLINE_ const T &operator*() const { return node->get(); }
		_FORCE_INLINE_ const T *operator->() const { return &node->get(); }
		_FORCE_INLINE_ ConstIterator &operator++() {
			node = node->next();
			return *this;
		}
		_FORCE_INLINE_ ConstIterator &operator--() {
			node = node->prev();
			return *this;
		}

		_FORCE_INLINE_ bool operator==(const ConstIterator &in_other) const { return node == in_other.node; }
		_FORCE_INLINE_ bool operator!=(const ConstIterator &in_other) const { return node != in_other.node; }

		_FORCE_INLINE_ ConstIterator(const Element *in_element) :
				node(in_element) {}
		_FORCE_INLINE_ ConstIterator() {}

	private:
		const Element *node = nullptr;
	};

	struct Iterator {
		_FORCE_INLINE_ T &operator*() const { return node->get(); }
		_FORCE_INLINE_ T *operator->() const { return &node->get(); }
		_FORCE_INLINE_ Iterator &operator++() {
			node = node->next();
			return *this;
		}
		_FORCE_INLINE_ Iterator &operator--() {
			node = node->prev();
			return *this;
		}

		_FORCE_INLINE_ bool operator==(const Iterator &in_other) const { return node == in_other.node; }
		_FORCE_INLINE_ bool operator!=(const Iterator &in_other) const { return node != in_other.node; }

		Iterator(Element *in_element) :
				node(in_element) {}
		Iterator() {}

		operator ConstIterator() const { return ConstIterator(node); }

	private:
		Element *node = nullptr;
	};

	_FORCE_INLINE_ Iterator begin() { return Iterator(front()); }
	_FORCE_INLINE_ Iterator end() { return Iterator(nullptr); }
	_FORCE_INLINE_ ConstIterator begin() const { return ConstIterator(front()); }
	_FORCE_INLINE_ ConstIterator end() const { return ConstIterator(nullptr); }

private:
	// Bookkeeping shared by every element of one list. Elements point back at it
	// so that Element::erase and transfer_to_back work without the List.
	struct Header {
		// Bounds the memory an emptied list keeps for reuse.
		static constexpr int MAX_SPARE_NODES = 8;

		// A parked node is raw memory. Its first bytes link it to the next one.
		struct SpareNode {
			SpareNode *next;
		};
		static_assert(sizeof(Element) >= sizeof(SpareNode), "A spare node must fit inside an Element.");

		Element *first = nullptr;
		Element *last = nullptr;
		int count = 0;
		SpareNode *spare_nodes = nullptr;
		int spare_count = 0;

		Element *new_node(const T &in_value) {
			void *memory = spare_nodes ? take_spare_node() : A::alloc(sizeof(Element));
			return heap_new_in_place(memory, Element(in_value, this));
		}

		// Puts a node, that is not linked yet, between two neighbors. Null means
		// the list boundary on that side.
		void link_between(Element *in_node, Element *in_prev, Element *in_next) {
			in_node->prev_node = in_prev;
			in_node->next_node = in_next;
			if (in_prev) {
				in_prev->next_node = in_node;
			} else {
				first = in_node;
			}
			if (in_next) {
				in_next->prev_node = in_node;
			} else {
				last = in_node;
			}
			count++;
		}

		void unlink(Element *in_node) {
			if (in_node->prev_node) {
				in_node->prev_node->next_node = in_node->next_node;
			} else {
				first = in_node->next_node;
			}
			if (in_node->next_node) {
				in_node->next_node->prev_node = in_node->prev_node;
			} else {
				last = in_node->prev_node;
			}
			count--;
		}

		// Returns false when the element belongs to another list.
		bool erase(Element *in_node) {
			RETURN_VALUE_IF_NULL(in_node, false);
			RETURN_VALUE_IF(in_node->owner != this, false);
			unlink(in_node);
			// The value dies now, so a Ref or a String in it is released at once.
			in_node->~Element();
			if (spare_count < MAX_SPARE_NODES) {
				park_spare_node(in_node);
			} else {
				A::free(in_node);
			}
			return true;
		}

		void free_spare_nodes() {
			while (spare_nodes) {
				A::free(take_spare_node());
			}
		}

	private:
		void park_spare_node(void *in_memory) {
			spare_nodes = ::new (in_memory) SpareNode{ spare_nodes };
			spare_count++;
		}

		void *take_spare_node() {
			SpareNode *node = spare_nodes;
			spare_nodes = node->next;
			spare_count--;
			return node;
		}
	};

	Header *_data = nullptr;

	Header *header_for_insert() {
		if (!_data) {
			_data = heap_new_in_place(A::alloc(sizeof(Header)), Header());
		}
		return _data;
	}

	// Inserts a copy of the value between two neighbors of this list.
	Element *insert_between(const T &in_value, Element *in_prev, Element *in_next) {
		Header *header = header_for_insert();
		Element *node = header->new_node(in_value);
		header->link_between(node, in_prev, in_next);
		return node;
	}

	// Walks from whichever end is nearer.
	const Element *element_at(int in_index) const {
		CRASH_IF_BAD_INDEX(in_index, size());
		if (in_index < size() / 2) {
			const Element *node = front();
			for (int steps = in_index; steps > 0; steps--) {
				node = node->next();
			}
			return node;
		}
		const Element *node = back();
		for (int steps = size() - 1 - in_index; steps > 0; steps--) {
			node = node->prev();
		}
		return node;
	}

	void release_header() {
		if (!_data) {
			return;
		}
		_data->free_spare_nodes();
		heap_delete_with_allocator<Header, A>(_data);
		_data = nullptr;
	}

public:
	_FORCE_INLINE_ const Element *front() const _LIFETIME_BOUND_ { return _data ? _data->first : nullptr; }
	_FORCE_INLINE_ Element *front() _LIFETIME_BOUND_ { return _data ? _data->first : nullptr; }

	_FORCE_INLINE_ const Element *back() const _LIFETIME_BOUND_ { return _data ? _data->last : nullptr; }
	_FORCE_INLINE_ Element *back() _LIFETIME_BOUND_ { return _data ? _data->last : nullptr; }

	Element *push_back(const T &in_value) _LIFETIME_BOUND_ {
		return insert_between(in_value, back(), nullptr);
	}

	Element *push_front(const T &in_value) _LIFETIME_BOUND_ {
		return insert_between(in_value, nullptr, front());
	}

	void pop_back() {
		if (Element *tail = back()) {
			erase(tail);
		}
	}

	void pop_front() {
		if (Element *head = front()) {
			erase(head);
		}
	}

	// A null position appends.
	Element *insert_after(Element *in_element, const T &in_value) _LIFETIME_BOUND_ {
		CRASH_IF(in_element && in_element->owner != _data);
		if (!in_element) {
			return push_back(in_value);
		}
		return insert_between(in_value, in_element, in_element->next_node);
	}

	// A null position appends.
	Element *insert_before(Element *in_element, const T &in_value) _LIFETIME_BOUND_ {
		CRASH_IF(in_element && in_element->owner != _data);
		if (!in_element) {
			return push_back(in_value);
		}
		return insert_between(in_value, in_element->prev_node, in_element);
	}

	// Finds the first element equal to the value. Returns null when there is none.
	template <typename V>
	const Element *find(const V &in_value) const _LIFETIME_BOUND_ {
		for (const Element *node = front(); node; node = node->next_node) {
			if (node->value == in_value) {
				return node;
			}
		}
		return nullptr;
	}

	template <typename V>
	Element *find(const V &in_value) _LIFETIME_BOUND_ {
		for (Element *node = front(); node; node = node->next_node) {
			if (node->value == in_value) {
				return node;
			}
		}
		return nullptr;
	}

	// Returns true when the element was in this list and is now gone. A null
	// element is the normal result of a failed find, so it is not an error.
	bool erase(Element *in_element) {
		return _data && in_element && _data->erase(in_element);
	}

	// Erases the first element equal to the value.
	bool erase(const T &in_value) {
		return erase(find(in_value));
	}

	_FORCE_INLINE_ bool is_empty() const { return size() == 0; }

	// Destroys every element in order and gives the list memory back.
	void clear() {
		while (Element *head = front()) {
			erase(head);
		}
		release_header();
	}

	_FORCE_INLINE_ int size() const { return _data ? _data->count : 0; }

	// Exchanges the positions of two elements of this list.
	void swap(Element *in_left, Element *in_right) {
		RETURN_IF(!in_left || !in_right);
		RETURN_IF(in_left->owner != _data || in_right->owner != _data);
		if (in_left == in_right) {
			return;
		}
		if (in_left->next_node == in_right) {
			move_before(in_right, in_left);
		} else if (in_right->next_node == in_left) {
			move_before(in_left, in_right);
		} else {
			Element *after_left = in_left->next_node;
			move_before(in_left, in_right->next_node);
			move_before(in_right, after_left);
		}
	}

	List &operator=(const List &in_other) {
		if (this != &in_other) {
			clear();
			for (const Element *node = in_other.front(); node; node = node->next_node) {
				push_back(node->value);
			}
		}
		return *this;
	}

	List &operator=(List &&in_other) {
		if (unlikely(this == &in_other)) {
			return *this;
		}
		clear();
		_data = in_other._data;
		in_other._data = nullptr;
		return *this;
	}

	// Random access takes time linear in the distance to the nearer end. Do not
	// use it to loop over the list.
	T &get(int in_index) _LIFETIME_BOUND_ {
		return const_cast<Element *>(element_at(in_index))->value;
	}

	const T &get(int in_index) const _LIFETIME_BOUND_ {
		return element_at(in_index)->value;
	}

	void move_to_back(Element *in_element) {
		RETURN_IF(in_element->owner != _data);
		if (in_element == _data->last) {
			return;
		}
		_data->unlink(in_element);
		_data->link_between(in_element, _data->last, nullptr);
	}

	void move_to_front(Element *in_element) {
		RETURN_IF(in_element->owner != _data);
		if (in_element == _data->first) {
			return;
		}
		_data->unlink(in_element);
		_data->link_between(in_element, nullptr, _data->first);
	}

	// Puts the element in front of the other one. A null position moves it to the back.
	void move_before(Element *in_element, Element *in_position) {
		RETURN_IF(in_element->owner != _data);
		if (in_element == in_position) {
			return;
		}
		_data->unlink(in_element);
		_data->link_between(in_element, in_position ? in_position->prev_node : _data->last, in_position);
	}

	// Swaps the values end to end. The nodes stay where they are.
	void reverse() {
		Element *low = front();
		Element *high = back();
		while (low && low != high && low->prev_node != high) {
			SWAP(low->value, high->value);
			low = low->next_node;
			high = high->prev_node;
		}
	}

	void sort() {
		sort_custom<Comparator<T>>();
	}

	template <typename C>
	void sort_custom() {
		if (size() < 2) {
			return;
		}
		SortList<Element, T, &Element::value, &Element::prev_node, &Element::next_node, C> sorter;
		sorter.sort(_data->first, _data->last);
	}

	explicit List(const List &in_other) {
		for (const Element *node = in_other.front(); node; node = node->next_node) {
			push_back(node->value);
		}
	}

	List(List &&in_other) :
			_data(in_other._data) {
		in_other._data = nullptr;
	}

	List() {}

	List(std::initializer_list<T> in_values) {
		for (const T &value : in_values) {
			push_back(value);
		}
	}

	~List() { clear(); }
};
