/**************************************************************************/
/*  sort_list.h                                                           */

#pragma once

#include "core/typedefs.h"

template <typename Element, typename T, T Element::*value, Element *Element::*prev, Element *Element::*next, typename Comparator = Comparator<T>>
class SortList {
public:
	Comparator compare;

	void sort(Element *&out_head, Element *&out_tail) {
		Element *sorted_until;
		if (_is_sorted(out_head, out_tail, sorted_until)) {
			return;
		}

		// In case we're sorting only part of a larger list.
		Element *head_prev = out_head->*prev;
		out_head->*prev = nullptr;
		Element *tail_next = out_tail->*next;
		out_tail->*next = nullptr;

		// Sort unsorted section and merge.
		Element *head2 = sorted_until->*next;
		_split(sorted_until, head2);
		_merge_sort(head2, out_tail);
		_merge(out_head, sorted_until, head2, out_tail, out_head, out_tail);

		// Reconnect to larger list if needed.
		if (head_prev) {
			_connect(head_prev, out_head);
		}
		if (tail_next) {
			_connect(out_tail, tail_next);
		}
	}

private:
	bool _is_sorted(Element *in_head, Element *in_tail, Element *&out_sorted_until) {
		out_sorted_until = in_head;
		while (out_sorted_until != in_tail) {
			if (compare(out_sorted_until->*next->*value, out_sorted_until->*value)) {
				return false;
			}

			out_sorted_until = out_sorted_until->*next;
		}

		return true;
	}

	void _merge_sort(Element *&out_head, Element *&out_tail) {
		if (out_head == out_tail) {
			return;
		}

		Element *tail1 = _get_mid(out_head);
		Element *head2 = tail1->*next;
		_split(tail1, head2);

		_merge_sort(out_head, tail1);
		_merge_sort(head2, out_tail);
		_merge(out_head, tail1, head2, out_tail, out_head, out_tail);
	}

	void _merge(
			Element *in_head1, Element *in_tail1,
			Element *in_head2, Element *in_tail2,
			Element *&out_head, Element *&out_tail) {
		if (compare(in_head2->*value, in_head1->*value)) {
			out_head = in_head2;
			in_head2 = in_head2->*next;
		} else {
			out_head = in_head1;
			in_head1 = in_head1->*next;
		}

		Element *curr = out_head;
		while (in_head1 && in_head2) {
			if (compare(in_head2->*value, in_head1->*value)) {
				_connect(curr, in_head2);
				in_head2 = in_head2->*next;
			} else {
				_connect(curr, in_head1);
				in_head1 = in_head1->*next;
			}
			curr = curr->*next;
		}

		if (in_head1) {
			_connect(curr, in_head1);
			out_tail = in_tail1;
		} else {
			_connect(curr, in_head2);
			out_tail = in_tail2;
		}
	}

	Element *_get_mid(Element *in_head) {
		Element *end = in_head;
		Element *mid = in_head;
		while (end->*next && end->*next->*next) {
			end = end->*next->*next;
			mid = mid->*next;
		}

		return mid;
	}

	_FORCE_INLINE_ void _connect(Element *in_a_arg, Element *in_b_arg) {
		in_a_arg->*next = in_b_arg;
		in_b_arg->*prev = in_a_arg;
	}

	_FORCE_INLINE_ void _split(Element *in_a_arg, Element *in_b_arg) {
		in_a_arg->*next = nullptr;
		in_b_arg->*prev = nullptr;
	}
};
