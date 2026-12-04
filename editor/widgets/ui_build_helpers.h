/**************************************************************************/
/*  ui_build_helpers.h                                                    */

#pragma once

#include "core/object/callable_mp.h"
#include "scene/stage/entity.h"

#include <initializer_list>

// One row of a signal table. The row order is the connect order.
struct SignalLink {
	StringName signal;
	Callable target;
	uint32_t flags = 0;
};

inline void connect_signal_links(Object *in_source, std::initializer_list<SignalLink> in_links) {
	for (const SignalLink &link : in_links) {
		in_source->connect(link.signal, link.target, link.flags);
	}
}

template <typename T>
T *add_new_child(Entity *in_parent) {
	T *created = heap_new(T);
	in_parent->add_child(created);
	return created;
}
