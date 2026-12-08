/**************************************************************************/
/*  box_container.cpp                                                     */

#include "box_container.h"

#include "core/object/class_registry.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/label.h"
#include "scene/ui/margin_container.h"

struct BoxContainer::AxisSlot {
	Control *control = nullptr;
	int min_size = 0;
	int desired_size = 0;
	int max_size = -1; // Negative means no limit.
	real_t stretch_ratio = 0;
	bool stretches = false;
	float share = 0; // Last offer from the pool, before it is cut to whole pixels.
	int size = 0;
};

// Splits the length of the main axis between the slots in three steps.
// Every slot starts at its minimum. Slots that want more than their minimum
// then grow towards their desired size. Slots that expand finally split the
// pool by stretch ratio, and a slot that cannot take its share is pinned to
// its limit so the others can take the difference.
class BoxContainer::AxisSplit final {
	LocalVector<AxisSlot> &slots;
	const int room;
	int free_room = 0;
	int sum_of_extra_desire = 0;
	// Everything the expanding slots may share: their minimums and the free room.
	int pool = 0;
	float ratio_sum = 0;

	void grow_toward_desired_sizes();
	void share_pool_by_ratio();
	void assign_shares();
	AxisSlot *find_slot_outside_limits();
	void pin_to_limit(AxisSlot &in_slot);

public:
	explicit AxisSplit(LocalVector<AxisSlot> &in_slots, int in_room);

	void run();
	int unused_room() const;
};

BoxContainer::AxisSplit::AxisSplit(LocalVector<AxisSlot> &in_slots, int in_room) :
		slots(in_slots), room(in_room) {
	int sum_of_minimums = 0;
	for (AxisSlot &slot : slots) {
		slot.size = slot.min_size;
		sum_of_minimums += slot.min_size;
		sum_of_extra_desire += slot.desired_size - slot.min_size;
		if (slot.stretches) {
			pool += slot.min_size;
			ratio_sum += slot.stretch_ratio;
		}
	}
	free_room = MAX(room - sum_of_minimums, 0);
	pool += free_room;
}

void BoxContainer::AxisSplit::run() {
	grow_toward_desired_sizes();
	share_pool_by_ratio();
}

int BoxContainer::AxisSplit::unused_room() const {
	int used = 0;
	for (const AxisSlot &slot : slots) {
		used += slot.size;
	}
	return MAX(room - used, 0);
}

void BoxContainer::AxisSplit::grow_toward_desired_sizes() {
	if (free_room <= 0 || sum_of_extra_desire <= 0) {
		return;
	}

	// Slots get the same fraction of what they ask for, so none is favored
	// when the free room cannot cover every wish.
	const real_t fraction = MIN(real_t(free_room) / real_t(sum_of_extra_desire), 1.0);
	for (AxisSlot &slot : slots) {
		if (slot.desired_size <= slot.min_size) {
			continue;
		}
		const int growth = Math::floor((slot.desired_size - slot.min_size) * fraction);
		if (slot.stretches) {
			// Raise the minimum so the later ratio split cannot shrink the slot again.
			slot.min_size += growth;
		} else {
			pool -= growth;
		}
		slot.size += growth;
	}
}

void BoxContainer::AxisSplit::share_pool_by_ratio() {
	while (ratio_sum > 0) {
		assign_shares();
		AxisSlot *outside = find_slot_outside_limits();
		if (!outside) {
			for (AxisSlot &slot : slots) {
				if (slot.stretches) {
					slot.size = slot.share;
				}
			}
			return;
		}
		pin_to_limit(*outside);
	}
}

void BoxContainer::AxisSplit::assign_shares() {
	// Whole pixels only. The fractions lost on the way are carried along and
	// paid out as one extra pixel each time they add up to a full pixel.
	float carried_fraction = 0;
	for (AxisSlot &slot : slots) {
		if (!slot.stretches) {
			continue;
		}
		float share = pool * slot.stretch_ratio / ratio_sum;
		carried_fraction += share - (int)share;
		if (carried_fraction >= 1) {
			share += 1;
			carried_fraction -= 1;
		}
		slot.share = share;
	}
}

BoxContainer::AxisSlot *BoxContainer::AxisSplit::find_slot_outside_limits() {
	for (AxisSlot &slot : slots) {
		if (!slot.stretches) {
			continue;
		}
		if (slot.share < slot.min_size || (slot.max_size >= 0 && slot.share > slot.max_size)) {
			return &slot;
		}
	}
	return nullptr;
}

void BoxContainer::AxisSplit::pin_to_limit(AxisSlot &in_slot) {
	// The share was either below the minimum or above the maximum.
	const int limit = in_slot.share < in_slot.min_size ? in_slot.min_size : in_slot.max_size;
	in_slot.stretches = false;
	in_slot.size = limit;
	ratio_sum -= in_slot.stretch_ratio;
	pool -= limit;
}

int BoxContainer::effective_gap() const {
	return gap >= 0 ? gap : theme_cache.separation;
}

void BoxContainer::limit_cross_size(Control &in_child, const Size2i &in_box_size) {
	// A child wider (or taller) than the box is cut back before it is measured,
	// because its own size would otherwise feed back into its minimum.
	Rect2 rect = in_child.get_rect();
	if (rect.size[cross_axis()] > in_box_size[cross_axis()]) {
		rect.size[cross_axis()] = in_box_size[cross_axis()];
		fit_child_in_rect(&in_child, rect);
	}
}

BoxContainer::AxisSlot BoxContainer::measure_slot(Control &in_child) const {
	const int main = main_axis();
	const Size2i min_size = in_child.get_bound_minimum_size().ceil();
	const Size2i desired_size = in_child.get_bound_desired_size().ceil();
	const Size2i max_size = in_child.get_combined_maximum_size().floor();
	const BitField<SizeFlags> flags = vertical ? in_child.get_v_size_flags() : in_child.get_h_size_flags();

	AxisSlot slot;
	slot.control = &in_child;
	slot.min_size = min_size[main];
	slot.desired_size = desired_size[main];
	slot.max_size = max_size[main];
	slot.stretches = flags.has_flag(SIZE_EXPAND);
	if (slot.stretches) {
		slot.stretch_ratio = in_child.get_stretch_ratio();
		if (flags.has_flag(SIZE_MAXIMIZE)) {
			// A maximizing child takes everything the other children leave.
			slot.stretch_ratio *= MAXIMIZE_STRETCH_FACTOR;
		}
	}
	return slot;
}

int BoxContainer::start_offset(int in_unused_room) const {
	// A row that reads right to left starts at its right edge, so begin and end swap.
	AlignmentMode effective = alignment;
	if (!vertical && is_layout_rtl() && alignment != ALIGNMENT_CENTER) {
		effective = alignment == ALIGNMENT_BEGIN ? ALIGNMENT_END : ALIGNMENT_BEGIN;
	}

	switch (effective) {
		case ALIGNMENT_CENTER:
			return in_unused_room / 2;
		case ALIGNMENT_END:
			return in_unused_room;
		default:
			return 0;
	}
}

void BoxContainer::place_slots(LocalVector<AxisSlot> &in_slots, const Size2i &in_box_size, int in_first_offset) {
	const int main = main_axis();
	const int cross = cross_axis();
	const int count = in_slots.size();
	const bool reversed = (is_layout_rtl() && !vertical) != reverse_sort;

	int offset = in_first_offset;
	for (int visit = 0; visit < count; visit++) {
		const AxisSlot &slot = in_slots[reversed ? count - 1 - visit : visit];
		if (visit > 0) {
			offset += effective_gap();
		}

		int end = offset + slot.size;
		if (slot.stretches && visit == count - 1) {
			// The last expanding child ends at the container edge, which hides
			// any pixel lost to rounding.
			end = in_box_size[main];
		}

		Point2 position;
		position[main] = offset;
		Size2 size;
		size[main] = end - offset;
		size[cross] = in_box_size[cross];
		fit_child_in_rect(slot.control, Rect2(position, size));

		offset = end;
	}
}

void BoxContainer::lay_out_children() {
	const Size2i box_size = get_size();
	const Size2i maximum_size = get_combined_maximum_size();
	const int main = main_axis();
	const bool is_capped = is_propagating_maximum_size() && maximum_size[main] >= 0;

	LocalVector<AxisSlot> slots;
	for (Control *child : get_sortable_children()) {
		limit_cross_size(*child, box_size);
		slots.push_back(measure_slot(*child));
	}
	if (slots.is_empty()) {
		return;
	}

	int length = is_capped ? MIN(box_size[main], maximum_size[main]) : box_size[main];
	length -= effective_gap() * (int(slots.size()) - 1);

	AxisSplit split(slots, length);
	split.run();
	place_slots(slots, box_size, start_offset(split.unused_room()));
}

Size2 BoxContainer::measure_children(Size2 (Control::*in_measure)() const) const {
	const int main = main_axis();
	const int cross = cross_axis();

	Size2 minimum;
	const LocalVector<Control *> children = get_sortable_children(SortableVisibilityMode::VISIBLE);
	for (Control *child : children) {
		const Size2 measured = (child->*in_measure)().ceil();
		minimum[main] += get_claimed_extent(*child, measured, main);
		minimum[cross] = MAX(minimum[cross], get_claimed_extent(*child, measured, cross));
	}

	if (!children.is_empty()) {
		minimum[main] += effective_gap() * (int(children.size()) - 1);
	}
	return minimum;
}

Size2 BoxContainer::get_minimum_size() const {
	return measure_children(&Control::get_bound_minimum_size);
}

Size2 BoxContainer::get_desired_size() const {
	return measure_children(&Control::get_bound_desired_size);
}

void BoxContainer::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_SORT_CHILDREN: {
			lay_out_children();
		} break;

		case NOTIFICATION_THEME_CHANGED: {
			update_minimum_size();
		} break;

		case NOTIFICATION_TRANSLATION_CHANGED:
		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED: {
			queue_sort();
		} break;
	}
}

void BoxContainer::_validate_property(PropertyInfo &in_property) const {
	if (is_fixed && in_property.name == "vertical") {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

void BoxContainer::set_alignment(AlignmentMode in_alignment) {
	if (alignment == in_alignment) {
		return;
	}
	alignment = in_alignment;
	lay_out_children();
}

void BoxContainer::set_vertical(bool in_vertical) {
	RETURN_IF_MSG(is_fixed, "Can't change orientation of " + get_class() + ".");
	vertical = in_vertical;
	update_minimum_size();
	lay_out_children();
}

void BoxContainer::set_reverse_sort(bool in_reverse_sort) {
	if (reverse_sort == in_reverse_sort) {
		return;
	}
	reverse_sort = in_reverse_sort;
	queue_sort();
}

void BoxContainer::set_gap(int in_gap) {
	in_gap = MAX(in_gap, -1);
	if (gap == in_gap) {
		return;
	}
	gap = in_gap;
	update_minimum_size();
	queue_sort();
}

Control *BoxContainer::add_spacer(bool in_begin) {
	Control *spacer = heap_new(Control);
	// A spacer is invisible, so mouse events must reach what lies behind it.
	spacer->set_mouse_filter(MOUSE_FILTER_PASS);

	if (vertical) {
		spacer->set_v_size_flags(SIZE_EXPAND_FILL);
	} else {
		spacer->set_h_size_flags(SIZE_EXPAND_FILL);
	}

	add_child(spacer);
	if (in_begin) {
		move_child(spacer, 0);
	}
	return spacer;
}

namespace box_container_flags {
// Only the main axis may expand.
Vector<int> allowed(bool in_may_expand) {
	Vector<int> flags;
	flags.append(Control::SIZE_FILL);
	if (in_may_expand) {
		flags.append(Control::SIZE_EXPAND);
	}
	flags.append(Control::SIZE_SHRINK_BEGIN);
	flags.append(Control::SIZE_SHRINK_CENTER);
	flags.append(Control::SIZE_SHRINK_END);
	flags.append(Control::SIZE_MAXIMIZE);
	return flags;
}
} //namespace box_container_flags

Vector<int> BoxContainer::get_allowed_size_flags_horizontal() const {
	return box_container_flags::allowed(!vertical);
}

Vector<int> BoxContainer::get_allowed_size_flags_vertical() const {
	return box_container_flags::allowed(vertical);
}

void BoxContainer::register_members() {
	// The order of these calls is the order of the methods in the API dump.
	ClassRegistry::bind_method(D_METHOD("add_spacer", "begin"), &BoxContainer::add_spacer);
	ClassRegistry::bind_method(D_METHOD("set_alignment", "alignment"), &BoxContainer::set_alignment);
	ClassRegistry::bind_method(D_METHOD("get_alignment"), &BoxContainer::get_alignment);
	ClassRegistry::bind_method(D_METHOD("set_vertical", "vertical"), &BoxContainer::set_vertical);
	ClassRegistry::bind_method(D_METHOD("is_vertical"), &BoxContainer::is_vertical);
	ClassRegistry::bind_method(D_METHOD("set_reverse_sort", "reverse_sort"), &BoxContainer::set_reverse_sort);
	ClassRegistry::bind_method(D_METHOD("is_reverse_sort"), &BoxContainer::is_reverse_sort);
	ClassRegistry::bind_method(D_METHOD("set_gap", "gap"), &BoxContainer::set_gap);
	ClassRegistry::bind_method(D_METHOD("get_gap"), &BoxContainer::get_gap);

	BIND_ENUM_VALUE(ALIGNMENT_BEGIN);
	BIND_ENUM_VALUE(ALIGNMENT_CENTER);
	BIND_ENUM_VALUE(ALIGNMENT_END);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "alignment", PROPERTY_HINT_ENUM, "Begin,Center,End"), "set_alignment", "get_alignment");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "vertical"), "set_vertical", "is_vertical");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "reverse_sort"), "set_reverse_sort", "is_reverse_sort");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "gap", PROPERTY_HINT_RANGE, "-1,256,1,or_greater,suffix:px"), "set_gap", "get_gap");

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, BoxContainer, separation);
}

MarginContainer *VBoxContainer::add_margin_child(const String &in_label, Control *in_control, bool in_expand) {
	Label *caption = heap_new(Label);
	caption->set_theme_type_variation("HeaderSmall");
	caption->set_text(in_label);
	add_child(caption);

	MarginContainer *margin = heap_new(MarginContainer);
	margin->add_child(in_control, true);
	add_child(margin);
	if (in_expand) {
		margin->set_v_size_flags(SIZE_EXPAND_FILL);
	}
	in_control->set_accessibility_name(in_label);
	return margin;
}
