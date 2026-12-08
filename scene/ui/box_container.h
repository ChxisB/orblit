/**************************************************************************/
/*  box_container.h                                                       */

#pragma once

#include "scene/ui/container.h"

// Places its children in one row, or in one column when vertical. Children
// that expand share the room left over by the others.
class BoxContainer : public Container {
	ORBLIT_CLASS(BoxContainer, Container);

public:
	enum AlignmentMode {
		ALIGNMENT_BEGIN,
		ALIGNMENT_CENTER,
		ALIGNMENT_END
	};

private:
	// One child along the main axis. Defined in the source file together with
	// AxisSplit, which shares the main axis length between the slots.
	struct AxisSlot;
	class AxisSplit;

	struct ThemeCache {
		int separation = 0;
	} theme_cache;

	bool vertical = false;
	AlignmentMode alignment = ALIGNMENT_BEGIN;
	bool reverse_sort = false;
	int gap = -1;

	int main_axis() const { return vertical ? Vector2::AXIS_Y : Vector2::AXIS_X; }
	int cross_axis() const { return vertical ? Vector2::AXIS_X : Vector2::AXIS_Y; }

	// The gap set on this node wins over the theme separation.
	int effective_gap() const;

	void lay_out_children();
	void limit_cross_size(Control &in_child, const Size2i &in_box_size);
	AxisSlot measure_slot(Control &in_child) const;
	int start_offset(int in_unused_room) const;
	void place_slots(LocalVector<AxisSlot> &in_slots, const Size2i &in_box_size, int in_first_offset);

	// The measure picks which size of a child counts, minimum or desired.
	Size2 measure_children(Size2 (Control::*in_measure)() const) const;

protected:
	// Fixed boxes (HBoxContainer, VBoxContainer) cannot change orientation.
	bool is_fixed = false;

	void _notification(int in_what);
	void _validate_property(PropertyInfo &in_property) const;
	static void register_members();

public:
	Control *add_spacer(bool in_begin = false);

	void set_alignment(AlignmentMode in_alignment);
	AlignmentMode get_alignment() const { return alignment; }

	void set_vertical(bool in_vertical);
	bool is_vertical() const { return vertical; }

	void set_reverse_sort(bool in_reverse_sort);
	bool is_reverse_sort() const { return reverse_sort; }

	void set_gap(int in_gap);
	int get_gap() const { return gap; }

	virtual Size2 get_minimum_size() const override;
	virtual Size2 get_desired_size() const override;

	virtual Vector<int> get_allowed_size_flags_horizontal() const override;
	virtual Vector<int> get_allowed_size_flags_vertical() const override;

	BoxContainer(bool in_vertical = false) :
			vertical(in_vertical) {}
};

class HBoxContainer : public BoxContainer {
	ORBLIT_CLASS(HBoxContainer, BoxContainer);

public:
	HBoxContainer() :
			BoxContainer(false) { is_fixed = true; }
};

class MarginContainer;
class VBoxContainer : public BoxContainer {
	ORBLIT_CLASS(VBoxContainer, BoxContainer);

public:
	MarginContainer *add_margin_child(const String &in_label, Control *in_control, bool in_expand = false);

	VBoxContainer() :
			BoxContainer(true) { is_fixed = true; }
};

DECLARE_VARIANT_ENUM(BoxContainer::AlignmentMode);
