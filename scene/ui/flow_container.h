/**************************************************************************/
/*  flow_container.h                                                      */

#pragma once

#include "scene/ui/container.h"

// Places its children in a row and starts a new row when the next child no
// longer fits. When vertical, the rows are columns.
class FlowContainer : public Container {
	ORBLIT_CLASS(FlowContainer, Container);

public:
	enum AlignmentMode {
		ALIGNMENT_BEGIN,
		ALIGNMENT_CENTER,
		ALIGNMENT_END
	};
	enum LastWrapAlignmentMode {
		LAST_WRAP_ALIGNMENT_INHERIT,
		LAST_WRAP_ALIGNMENT_BEGIN,
		LAST_WRAP_ALIGNMENT_CENTER,
		LAST_WRAP_ALIGNMENT_END
	};

private:
	// Defined in the source file. An Item is one child, a Line is one row of
	// items, and a LineSplit shares the free room of a line between the items.
	struct Item;
	struct Line;
	class LineSplit;

	struct ThemeCache {
		int h_separation = 0;
		int v_separation = 0;
	} theme_cache;

	// Results of the last layout. The minimum size on the cross axis is the
	// total thickness of the lines, which is only known after wrapping.
	int cached_size = 0;
	int cached_line_count = 0;
	int cached_line_max_child_count = 0;

	bool vertical = false;
	bool reverse_fill = false;
	AlignmentMode alignment = ALIGNMENT_BEGIN;
	LastWrapAlignmentMode last_wrap_alignment = LAST_WRAP_ALIGNMENT_INHERIT;

	int main_axis() const { return vertical ? Vector2::AXIS_Y : Vector2::AXIS_X; }
	int cross_axis() const { return vertical ? Vector2::AXIS_X : Vector2::AXIS_Y; }
	int main_separation() const { return vertical ? theme_cache.v_separation : theme_cache.h_separation; }
	int cross_separation() const { return vertical ? theme_cache.h_separation : theme_cache.v_separation; }

	void lay_out_children();
	LocalVector<Item> collect_items() const;
	LocalVector<Line> wrap_lines(const LocalVector<Item> &in_items) const;
	int cross_extent(const LocalVector<Line> &in_lines) const;
	void place_lines(LocalVector<Item> &in_items, LocalVector<Line> &in_lines);
	int alignment_offset(const Line &in_line, const Line *in_prior) const;
	Size2i measure_item(const Item &in_item, int in_thickness, bool in_has_many_lines) const;
	Rect2 mirror_rect(const Point2i &in_offset, const Size2i &in_size) const;

	// The measure picks which size of a child counts, minimum or desired.
	Size2 measure_children(Size2 (Control::*in_measure)() const) const;

protected:
	// Fixed flows (HFlowContainer, VFlowContainer) cannot change orientation.
	bool is_fixed = false;

	void _notification(int in_what);
	void _validate_property(PropertyInfo &in_property) const;
	static void register_members();

public:
	int get_line_count() const { return cached_line_count; }
	int get_line_max_child_count() const { return cached_line_max_child_count; }

	void set_alignment(AlignmentMode in_alignment);
	AlignmentMode get_alignment() const { return alignment; }

	void set_last_wrap_alignment(LastWrapAlignmentMode in_last_wrap_alignment);
	LastWrapAlignmentMode get_last_wrap_alignment() const { return last_wrap_alignment; }

	void set_vertical(bool in_vertical);
	bool is_vertical() const { return vertical; }

	void set_reverse_fill(bool in_reverse_fill);
	bool is_reverse_fill() const { return reverse_fill; }

	virtual Size2 get_minimum_size() const override;
	virtual Size2 get_desired_size() const override;

	virtual Vector<int> get_allowed_size_flags_horizontal() const override;
	virtual Vector<int> get_allowed_size_flags_vertical() const override;

	FlowContainer(bool in_vertical = false) :
			vertical(in_vertical) {}
};

class HFlowContainer : public FlowContainer {
	ORBLIT_CLASS(HFlowContainer, FlowContainer);

public:
	HFlowContainer() :
			FlowContainer(false) { is_fixed = true; }
};

class VFlowContainer : public FlowContainer {
	ORBLIT_CLASS(VFlowContainer, FlowContainer);

public:
	VFlowContainer() :
			FlowContainer(true) { is_fixed = true; }
};

DECLARE_VARIANT_ENUM(FlowContainer::AlignmentMode);
DECLARE_VARIANT_ENUM(FlowContainer::LastWrapAlignmentMode);
