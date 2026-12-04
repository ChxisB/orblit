/**************************************************************************/
/*  locked_self_list.h                                                    */

#pragma once

#include "core/containers/self_list.h"
#include "core/os/rw_lock.h"

// An intrusive list that any thread can add to and one owner empties. Adding an
// element that is already in the list does nothing.
template <typename T>
class LockedSelfList {
	RWLock rwlock;
	typename SelfList<T>::List list;

public:
	void add(SelfList<T> *in_element) {
		if (in_element->in_list()) {
			return;
		}
		RWLockWrite write_lock(rwlock);
		list.add(in_element);
	}

	void remove(SelfList<T> *in_element) {
		if (!in_element->in_list()) {
			return;
		}
		RWLockWrite write_lock(rwlock);
		list.remove(in_element);
	}

	[[nodiscard]] bool is_empty() const {
		RWLockRead read_lock(rwlock);
		return !list.first();
	}

	template <typename F>
	void for_each(F &&in_visit) {
		RWLockWrite write_lock(rwlock);
		for (T &element : list) {
			in_visit(element);
		}
	}

	// Visits every element, then empties the list.
	template <typename F>
	void drain(F &&in_visit) {
		RWLockWrite write_lock(rwlock);
		for (T &element : list) {
			in_visit(element);
		}
		list.clear();
	}
};
