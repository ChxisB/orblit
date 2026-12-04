/**************************************************************************/
/*  container_rig.h                                                       */

#pragma once

#include "core/containers/local_vector.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"
#include "scene/ui/container.h"
#include "scene/ui/control.h"
#include "tests/test_macros.h"

namespace container_rig {

inline bool is_at(const Control *p_child, const Point2 &p_position) {
	return p_child->get_position().is_equal_approx(p_position);
}

inline bool has_size(const Control *p_child, const Size2 &p_size) {
	return p_child->get_size().is_equal_approx(p_size);
}

} // namespace container_rig

// Hangs a container under the stage root, gives it children and lets the
// stage lay them out. The rig frees the children first and the container
// last, which is the order the stage tolerates.
template <class T>
class ContainerRig {
	T *container = nullptr;
	LocalVector<Control *> children;

public:
	ContainerRig(T *p_container, const Size2 &p_size) :
			container(p_container) {
		Stage::get_singleton()->get_root()->add_child(container);
		container->set_size(p_size);
		settle();
	}

	// The rig owns raw nodes, so a copy would free them twice. Moving is
	// never needed, and the compiler declines it once copying is deleted.
	ContainerRig(const ContainerRig &) = delete;
	ContainerRig &operator=(const ContainerRig &) = delete;

	~ContainerRig() {
		for (uint32_t i = children.size(); i > 0; i--) {
			heap_delete(children[i - 1]);
		}
		heap_delete(container);
	}

	T *operator->() const { return container; }

	template <class C = Control>
	C *add(const Size2 &p_minimum_size = Size2()) {
		C *child = heap_new(C);
		child->set_custom_minimum_size(p_minimum_size);
		container->add_child(child);
		children.push_back(child);
		return child;
	}

	void settle() { Stage::get_singleton()->process(0); }

	// The first N added children must sit at the given positions, in order.
	template <size_t N>
	void check_positions(const Point2 (&p_expected)[N], const char *p_what) const {
		for (size_t i = 0; i < N; i++) {
			CAPTURE(i);
			CHECK_MESSAGE(container_rig::is_at(children[i], p_expected[i]), p_what);
		}
	}

	template <size_t N>
	void check_sizes(const Size2 (&p_expected)[N], const char *p_what) const {
		for (size_t i = 0; i < N; i++) {
			CAPTURE(i);
			CHECK_MESSAGE(container_rig::has_size(children[i], p_expected[i]), p_what);
		}
	}
};
