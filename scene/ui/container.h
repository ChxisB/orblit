/**************************************************************************/
/*  container.h                                                           */

#pragma once

#include "core/containers/local_vector.h"
#include "scene/ui/control.h"

// The base of every node that decides where its children go. A subclass
// answers NOTIFICATION_SORT_CHILDREN by placing each child with
// fit_child_in_rect. The container queues a sort whenever a child changes
// in a way that affects the layout, and sorts once per frame at most.
class Container : public Control {
	ORBLIT_CLASS(Container, Control);

	// A control tells its container when it stops or starts being top level.
	friend class Control;

	bool pending_sort = false;
	bool accessibility_region = false;

	void sort_children_now();
	void on_child_layout_changed();
	void on_child_desired_size_changed();
	void connect_child_signals(Control &in_child);
	void disconnect_child_signals(Control &in_child);

protected:
	enum class SortableVisibilityMode {
		VISIBLE,
		VISIBLE_IN_TREE,
		IGNORE,
	};

	void queue_sort();
	Control *as_sortable_control(Entity *in_node_arg, SortableVisibilityMode in_visibility_mode = SortableVisibilityMode::VISIBLE_IN_TREE) const;

	// Every child a layout may place, in tree order.
	LocalVector<Control *> get_sortable_children(SortableVisibilityMode in_visibility_mode = SortableVisibilityMode::VISIBLE_IN_TREE) const;

	// The length a child claims along one axis (0 is x, 1 is y). A child that maximizes along the axis claims its custom maximum when it has one, and its measured length otherwise.
	static real_t get_claimed_extent(const Control &in_child, const Size2 &in_measured, int in_axis);

	virtual void add_child_notify(Entity *in_child) override;
	virtual void move_child_notify(Entity *in_child) override;
	virtual void remove_child_notify(Entity *in_child) override;

	// The size of the largest child on each axis, for containers that stack their children.
	Size2 _get_minimum_size() const;

	ORBLIT_VIRTUAL0RC(Vector<int>, _get_allowed_size_flags_horizontal)
	ORBLIT_VIRTUAL0RC(Vector<int>, _get_allowed_size_flags_vertical)

	void _notification(int in_what);
	static void register_members();

public:
	enum {
		NOTIFICATION_PRE_SORT_CHILDREN = 50,
		NOTIFICATION_SORT_CHILDREN = 51,
	};

	// Multiplication factor to be used by Containers when a child has the SIZE_MAXIMIZE flag. Effectively infinite to ensure it gets as much space as possible.
	constexpr static float MAXIMIZE_STRETCH_FACTOR = 1e10;

	// Sizes and aligns a child inside a rectangle of the container, following the size flags of the child.
	void fit_child_in_rect(RequiredParam<Control> in_child, const Rect2 &in_rect_arg);

	virtual Vector<int> get_allowed_size_flags_horizontal() const;
	virtual Vector<int> get_allowed_size_flags_vertical() const;

	PackedStringArray get_configuration_warnings() const override;

	void set_accessibility_region(bool in_region_arg);
	bool is_accessibility_region() const;

	Container();
};
