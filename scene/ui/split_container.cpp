/**************************************************************************/
/*  split_container.cpp                                                   */

#include "scene/ui/split_container.h"

#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/stage/viewport.h"
#include "scene/theme/theme_db.h"

namespace SplitSizing {

// How much of the spare space a pane asks for. Zero means the pane keeps its own size.
real_t stretch_weight(const Control &in_pane, bool in_vertical) {
	const BitField<Control::SizeFlags> flags = in_vertical ? in_pane.get_v_size_flags() : in_pane.get_h_size_flags();
	if (!flags.has_flag(Control::SIZE_EXPAND) || in_pane.get_stretch_ratio() <= 0) {
		return 0;
	}
	real_t weight = in_pane.get_stretch_ratio();
	if (flags.has_flag(Control::SIZE_MAXIMIZE)) {
		weight *= Container::MAXIMIZE_STRETCH_FACTOR;
	}
	return weight;
}

struct PaneFit {
	real_t min_size = 0;
	real_t max_size = -1;
	real_t weight = 0;
	real_t size = 0;
	bool is_priority = false;

	bool at_max() const { return max_size >= 0 && size >= max_size; }
};

struct FitSet {
	LocalVector<PaneFit> panes;
	// The sizes wanted so far plus the separators between the panes.
	real_t used = 0;
	real_t weight_total = 0;
};

struct FitRequest {
	const LocalVector<Control *> *panes = nullptr;
	const PackedInt32Array *wanted_sizes = nullptr;
	bool vertical = false;
	int priority_pane = -1;
	int separation = 0;
};

FitSet gather(const FitRequest &in_request) {
	const PackedInt32Array &wanted = *in_request.wanted_sizes;
	const int axis = in_request.vertical ? 1 : 0;

	FitSet set;
	if (!wanted.is_empty()) {
		set.used = in_request.separation * (wanted.size() - 1);
	}
	for (int i = 0; i < (int)in_request.panes->size(); i++) {
		const Control *pane = (*in_request.panes)[i];
		PaneFit fit;
		fit.min_size = pane->get_bound_minimum_size()[axis];
		fit.max_size = pane->get_combined_maximum_size()[axis];
		fit.size = MAX(fit.min_size, wanted.is_empty() ? 0 : wanted[i]);
		fit.is_priority = i == in_request.priority_pane;
		// The priority pane is treated as not expanding, so it does not shrink along with the others.
		if (!fit.is_priority) {
			fit.weight = stretch_weight(*pane, in_request.vertical);
		}
		set.used += fit.size;
		set.weight_total += fit.weight;
		set.panes.push_back(fit);
	}
	return set;
}

// Hands spare space to the expanding panes in proportion to their weights, stopping each at its maximum.
void grow_weighted(LocalVector<PaneFit> &io_panes, real_t &io_spare) {
	while (io_spare > 0) {
		real_t growable = 0.0;
		for (const PaneFit &fit : io_panes) {
			if (fit.weight > 0 && !fit.at_max()) {
				growable += fit.weight;
			}
		}
		if (growable <= 0.0) {
			break;
		}

		const real_t per_weight = io_spare / growable;
		const real_t spare_before = io_spare;
		for (PaneFit &fit : io_panes) {
			if (fit.weight <= 0 || fit.at_max()) {
				continue;
			}
			const real_t previous = fit.size;
			const real_t target = previous + per_weight * fit.weight;
			fit.size = fit.max_size >= 0 ? MIN(target, fit.max_size) : target;
			io_spare -= fit.size - previous;
		}
		if (Math::is_zero_approx(io_spare) || Math::is_equal_approx(io_spare, spare_before)) {
			break;
		}
	}
}

// Takes missing space back from the expanding panes in proportion to their weights, down to their minimums.
void shrink_weighted(LocalVector<PaneFit> &io_panes, real_t &io_spare) {
	while (io_spare < 0) {
		real_t weight_sum = 0.0;
		real_t shrinkable = 0.0;
		for (const PaneFit &fit : io_panes) {
			if (fit.weight > 0 && fit.size > fit.min_size) {
				weight_sum += fit.weight;
				shrinkable += fit.size - fit.min_size;
			}
		}
		if (weight_sum == 0) {
			break;
		}

		const real_t per_weight = MIN(-io_spare, shrinkable) / weight_sum;
		if (Math::is_zero_approx(per_weight)) {
			break;
		}
		const real_t spare_before = io_spare;
		for (PaneFit &fit : io_panes) {
			if (fit.weight <= 0 || fit.size <= fit.min_size) {
				continue;
			}
			const real_t previous = fit.size;
			fit.size = CLAMP(previous - per_weight * fit.weight, fit.min_size, fit.size);
			io_spare += previous - fit.size;
		}
		if (Math::is_equal_approx(io_spare, spare_before)) {
			// The step was too small to change any size but too big for is_zero_approx to catch.
			break;
		}
	}
}

struct SizeRanking {
	real_t largest = 0;
	real_t runner_up = 0;
	int count_at_largest = 0;
};

SizeRanking rank_shrinkable(const LocalVector<PaneFit> &in_panes, bool in_skip_priority) {
	SizeRanking ranking;
	for (const PaneFit &fit : in_panes) {
		if (fit.size <= fit.min_size || (in_skip_priority && fit.is_priority)) {
			continue;
		}
		if (fit.size > ranking.largest) {
			ranking.runner_up = ranking.largest;
			ranking.largest = fit.size;
			ranking.count_at_largest = 1;
		} else if (fit.size == ranking.largest) {
			ranking.count_at_largest++;
		} else if (fit.size > ranking.runner_up) {
			ranking.runner_up = fit.size;
		}
	}
	return ranking;
}

// Shrinks the largest panes first, evening them out with the runner up, so the biggest pane gives up the most.
// The priority pane is the last to give space.
void shrink_widest(LocalVector<PaneFit> &io_panes, real_t &io_spare) {
	bool skip_priority = true;
	while (io_spare < 0) {
		const SizeRanking ranking = rank_shrinkable(io_panes, skip_priority);
		if (ranking.largest <= 0) {
			if (!skip_priority) {
				break;
			}
			skip_priority = false;
			continue;
		}

		const real_t target = MAX(ranking.runner_up, ranking.largest + io_spare / ranking.count_at_largest);
		const real_t spare_before = io_spare;
		for (PaneFit &fit : io_panes) {
			if (fit.size <= fit.min_size || (skip_priority && fit.is_priority) || fit.size != ranking.largest) {
				continue;
			}
			fit.size = CLAMP(target, fit.min_size, fit.size);
			io_spare += ranking.largest - fit.size;
		}
		if (Math::is_zero_approx(io_spare) || Math::is_equal_approx(io_spare, spare_before)) {
			break;
		}
	}
}

real_t total_extent(const LocalVector<PaneFit> &in_panes, int in_separation) {
	real_t total = in_separation * MAX((int)in_panes.size() - 1, 0);
	for (const PaneFit &fit : in_panes) {
		total += fit.size;
	}
	return total;
}

// One pane while the base positions are worked out from the stretch settings alone.
struct Slot {
	int min_size = 0;
	int max_size = -1;
	real_t weight = 0;
	int size = 0;
	bool expands = false;
	bool stretching = false;
};

struct Distribution {
	LocalVector<Slot> slots;
	real_t room = 0;
	real_t weight_total = 0;
	int expand_count = 0;

	// Fixes a slot at a size and takes it out of the share-out.
	void pin(Slot &io_slot, int in_size) {
		weight_total -= io_slot.weight;
		room -= in_size;
		io_slot.stretching = false;
		io_slot.size = in_size;
	}

	// Gives every stretching slot its share. Returns true when a slot hit its limit and was pinned, so the shares changed.
	bool run_pass() {
		// Rounding the shares down loses pixels. Carry the lost fraction to the next slot so the sizes add up.
		float carried = 0.0;
		for (Slot &slot : slots) {
			if (!slot.stretching) {
				continue;
			}
			const float share = slot.weight / weight_total * room;
			carried += share - (int)share;
			if (share < slot.min_size) {
				pin(slot, slot.min_size);
				return true;
			}
			if (slot.max_size >= 0 && share > slot.max_size) {
				pin(slot, slot.max_size);
				return true;
			}
			slot.size = (int)share;
			if (carried >= 1.0) {
				slot.size += 1;
				carried -= 1;
			}
		}
		return false;
	}

	void settle() {
		bool pinned = true;
		while (pinned && weight_total > 0.0 && room > 0.0) {
			pinned = run_pass();
		}
	}
};

// Splits the container's length between the panes by their stretch settings, before any split offset is applied.
// Panes that do not expand keep their minimum size and take that space out of what the others share.
Distribution share_out(const LocalVector<Control *> &in_panes, bool in_vertical, int in_extent, int in_separation) {
	const int axis = in_vertical ? 1 : 0;

	Distribution share;
	share.room = in_extent - in_separation * ((int)in_panes.size() - 1);
	for (const Control *pane : in_panes) {
		Slot slot;
		slot.min_size = (int)pane->get_bound_minimum_size()[axis];
		slot.max_size = (int)pane->get_combined_maximum_size()[axis];
		slot.size = slot.min_size;
		slot.weight = stretch_weight(*pane, in_vertical);
		if (slot.weight > 0) {
			slot.expands = true;
			slot.stretching = true;
			share.weight_total += slot.weight;
			share.expand_count++;
		} else {
			share.room -= slot.min_size;
		}
		share.slots.push_back(slot);
	}
	share.settle();
	return share;
}

} // namespace SplitSizing

namespace SplitGeometry {

// The total of the maximum sizes on one side of a divider, or unbounded if any pane there has no maximum.
struct SideTotals {
	int max_sum = 0;
	bool bounded = true;

	explicit SideTotals(int in_separators) :
			max_sum(in_separators) {}

	void add(int in_max_size) {
		if (!bounded) {
			return;
		}
		if (in_max_size >= 0) {
			max_sum += in_max_size;
		} else {
			bounded = false;
		}
	}
};

struct BarLayout {
	int position = 0;
	int separation = 0;
	int thickness = 0;
	Size2i size;
	int margin_begin = 0;
	int margin_end = 0;
	int drag_offset = 0;
	float shift = 0;
	bool rtl = false;
};

// Where a divider control sits and where its bar is drawn inside that control.
struct BarRects {
	Rect2 control;
	Rect2 drawn;
};

BarRects vertical_bar(const BarLayout &in_layout) {
	const Rect2 bar = Rect2(in_layout.rtl ? in_layout.margin_end : in_layout.margin_begin, in_layout.position, in_layout.size.width - in_layout.margin_begin - in_layout.margin_end, in_layout.separation);
	BarRects out;
	out.control = Rect2(bar.position.x, bar.position.y - in_layout.shift + in_layout.drag_offset, bar.size.x, in_layout.thickness);
	out.drawn = Rect2(Vector2(0.0, int(in_layout.shift) - in_layout.drag_offset), bar.size);
	return out;
}

BarRects horizontal_bar(const BarLayout &in_layout) {
	const int drag_shift = in_layout.drag_offset * (in_layout.rtl ? -1 : 1);
	const Rect2 bar = Rect2(in_layout.position, in_layout.margin_begin, in_layout.separation, in_layout.size.height - in_layout.margin_begin - in_layout.margin_end);
	BarRects out;
	out.control = Rect2(bar.position.x - in_layout.shift + drag_shift, bar.position.y, in_layout.thickness, bar.size.y);
	out.drawn = Rect2(Vector2(int(in_layout.shift) - drag_shift, 0.0), bar.size);
	return out;
}

} // namespace SplitGeometry

namespace NestedHandles {

// The handle in this child if it is live and belongs to the given container. A null filter accepts any container.
SplitContainerMultiDragger *matching(Entity *in_child, const SplitContainer *in_filter) {
	SplitContainerMultiDragger *handle = Object::cast_to<SplitContainerMultiDragger>(in_child);
	if (handle == nullptr || handle->is_queued_for_deletion()) {
		return nullptr;
	}
	if (in_filter != nullptr && handle->split_container != in_filter) {
		return nullptr;
	}
	return handle;
}

LocalVector<SplitContainer *> collect(const LocalVector<SplitContainerDragger *> &in_dividers) {
	LocalVector<SplitContainer *> nested;
	for (SplitContainerDragger *divider : in_dividers) {
		for (Entity *child : divider->iterate_children()) {
			SplitContainerMultiDragger *handle = matching(child, nullptr);
			if (handle != nullptr && !nested.has(handle->split_container)) {
				nested.push_back(handle->split_container);
			}
		}
	}
	return nested;
}

// True when every divider carries exactly the number of handles the nested container needs.
bool every_divider_has(const LocalVector<SplitContainerDragger *> &in_dividers, const SplitContainer *in_nested, int in_needed) {
	for (SplitContainerDragger *divider : in_dividers) {
		int found = 0;
		for (Entity *child : divider->iterate_children()) {
			if (matching(child, in_nested) != nullptr) {
				found++;
			}
		}
		if (found != in_needed) {
			return false;
		}
	}
	return true;
}

// Moves every handle to match the current layout.
void refresh(const LocalVector<SplitContainerDragger *> &in_dividers) {
	for (SplitContainerDragger *divider : in_dividers) {
		for (Entity *child : divider->iterate_children()) {
			SplitContainerMultiDragger *handle = Object::cast_to<SplitContainerMultiDragger>(child);
			if (handle != nullptr) {
				handle->update_position();
			}
		}
	}
}

} // namespace NestedHandles

namespace SplitAncestors {

// Visits every ancestor split container that accepts nested handles, with the direct child of that ancestor on the path from the start.
template <typename Visit>
void walk(Control *in_start, Visit in_visit) {
	Control *direct_child = in_start;
	Control *ancestor = in_start->get_parent_control();
	while (ancestor) {
		SplitContainer *split = Object::cast_to<SplitContainer>(ancestor);
		if (split && split->is_dragging_nested_intersections()) {
			in_visit(*split, direct_child);
		}
		if (ancestor->is_part_of_edited_scene() != in_start->is_part_of_edited_scene()) {
			break;
		}
		if (ancestor->is_set_as_top_level()) {
			break;
		}
		direct_child = ancestor;
		ancestor = ancestor->get_parent_control();
	}
}

} // namespace SplitAncestors

int SplitContainer::split_axis() const {
	return vertical ? 1 : 0;
}

int SplitContainer::cross_axis() const {
	return vertical ? 0 : 1;
}

bool SplitContainer::can_move_dividers() const {
	return !collapsed && panes.size() >= 2u && dragging_enabled;
}

Ref<Texture2D> SplitContainer::grabber_icon_for_axis() const {
	if (is_fixed) {
		return theme_cache.grabber_icon;
	}
	return vertical ? theme_cache.grabber_icon_v : theme_cache.grabber_icon_h;
}

Ref<Texture2D> SplitContainer::touch_icon_for_axis() const {
	if (is_fixed) {
		return theme_cache.touch_dragger_icon;
	}
	return vertical ? theme_cache.touch_dragger_icon_v : theme_cache.touch_dragger_icon_h;
}

// The gap between panes. It grows with the grabber icon so the icon always fits in the gap.
int SplitContainer::divider_thickness() const {
	if (dragger_visibility == DRAGGER_HIDDEN_COLLAPSED) {
		return 0;
	}
	if (touch_dragger_enabled) {
		return theme_cache.separation;
	}
	const Ref<Texture2D> grabber = grabber_icon_for_axis();
	return MAX(theme_cache.separation, vertical ? grabber->get_height() : grabber->get_width());
}

// The positions a divider may take: every pane keeps its minimum size and none grows past its maximum.
Point2i SplitContainer::allowed_range(int in_divider) const {
	RETURN_VALUE_IF_BAD_INDEX(in_divider, (int)divider_positions.size(), Point2i());
	const int axis = split_axis();
	const int sep = divider_thickness();
	const int extent = (int)get_size()[axis];
	const int dividers_after = (int)divider_positions.size() - in_divider;

	Point2i range = Point2i(sep * in_divider, extent - sep * dividers_after);
	SplitGeometry::SideTotals before(sep * in_divider);
	SplitGeometry::SideTotals after(sep * dividers_after);

	for (int i = 0; i < (int)panes.size(); i++) {
		const Control *pane = panes[i];
		RETURN_VALUE_IF_NULL(pane, Point2i());
		const int max_size = (int)pane->get_combined_maximum_size()[axis];
		const int min_size = (int)pane->get_bound_minimum_size()[axis];
		if (i <= in_divider) {
			range.x += min_size;
			before.add(max_size);
		} else {
			range.y -= min_size;
			after.add(max_size);
		}
	}

	if (before.bounded) {
		range.y = MIN(range.y, before.max_sum);
	}
	if (after.bounded) {
		range.x = MAX(range.x, extent - after.max_sum);
	}
	return range;
}

PackedInt32Array SplitContainer::pane_sizes() const {
	RETURN_VALUE_IF((int)base_positions.size() != split_offsets.size() || (int)panes.size() - 1 != split_offsets.size(), PackedInt32Array());
	PackedInt32Array sizes;
	sizes.resize_uninitialized((int)panes.size());

	const int sep = divider_thickness();
	int start = 0;
	for (int i = 0; i < (int)panes.size() - 1; i++) {
		const int end = base_positions[i] + split_offsets[i];
		sizes.write[i] = end - start;
		start = end + sep;
	}
	sizes.write[(int)panes.size() - 1] = (int)get_size()[split_axis()] - start;
	return sizes;
}

// Turns wanted pane sizes into split offsets. Empty sizes mean "no wish": panes get their minimum and share the rest by stretch.
// The priority pane keeps its wanted size for as long as the other panes can give way.
void SplitContainer::apply_pane_sizes(const PackedInt32Array &in_sizes, int in_priority_pane) {
	if (!in_sizes.is_empty()) {
		RETURN_IF((int)panes.size() != in_sizes.size());
	}
	const int sep = divider_thickness();
	const int axis = split_axis();
	const real_t extent = get_size()[axis];
	const Size2 combined_max = get_inner_combined_maximum_size();
	const bool propagating = is_propagating_maximum_size() && combined_max[axis] >= 0;

	SplitSizing::FitRequest request;
	request.panes = &panes;
	request.wanted_sizes = &in_sizes;
	request.vertical = vertical;
	request.priority_pane = in_priority_pane;
	request.separation = sep;
	SplitSizing::FitSet fits = SplitSizing::gather(request);

	const real_t room = (propagating && fits.weight_total > 0.0) ? combined_max[axis] : extent;
	real_t spare = room - fits.used;
	SplitSizing::grow_weighted(fits.panes, spare);
	SplitSizing::shrink_weighted(fits.panes, spare);
	SplitSizing::shrink_widest(fits.panes, spare);

	if (fits.weight_total > 0.0) {
		// The panes may not fit the container. Resize it, as a stretching pane asked for space.
		const real_t wanted = SplitSizing::total_extent(fits.panes, sep);
		if (wanted > extent || (propagating && wanted < extent)) {
			Size2 new_size = get_size();
			new_size[axis] = wanted;
			set_size(new_size);
			update_base_positions();
		}
	}

	RETURN_IF((int)base_positions.size() != (int)fits.panes.size() - 1);

	split_offsets.resize(MAX(1, (int)base_positions.size()));
	int pos = 0;
	for (int i = 0; i < (int)base_positions.size(); i++) {
		pos += (int)fits.panes[i].size;
		split_offsets.write[i] = pos - base_positions[i];
		pos += sep;
	}
}

// The sizes the user chose, or nothing while the offsets are not ready to be read as sizes.
PackedInt32Array SplitContainer::snapshot_sizes(unsigned in_min_panes) const {
	if (!ready_for_layout || offsets_pending || panes.size() < in_min_panes || split_offsets.size() != (int)base_positions.size()) {
		return PackedInt32Array();
	}
	return pane_sizes();
}

// Where each divider sits when all split offsets are zero.
// Panes that expand share the free space. A divider before every expanding pane sits at the start, and one after all of them sits at the end.
void SplitContainer::update_base_positions() {
	if (panes.size() <= 1u) {
		base_positions.clear();
		return;
	}
	base_positions.resize((int)panes.size() - 1);

	const int sep = divider_thickness();
	const int extent = (int)get_size()[split_axis()];
	const SplitSizing::Distribution share = SplitSizing::share_out(panes, vertical, extent, sep);

	int pos = 0;
	int expanding_seen = 0;
	for (int i = 0; i < (int)base_positions.size(); i++) {
		pos += share.slots[i].size;
		if (share.slots[i].expands) {
			expanding_seen++;
		}
		if (expanding_seen == 0) {
			base_positions[i] = 0;
		} else if (expanding_seen >= share.expand_count) {
			base_positions[i] = extent - sep;
		} else {
			base_positions[i] = pos;
		}
		pos += sep;
	}
}

// Works out where each divider is drawn. A clamp index marks the divider being dragged: it keeps its place and the others give way to it.
void SplitContainer::update_divider_positions(int in_clamp_index) {
	if (in_clamp_index != -1) {
		RETURN_IF_BAD_INDEX(in_clamp_index, (int)divider_positions.size());
	}

	const int sep = divider_thickness();
	const int extent = (int)get_size()[split_axis()];

	divider_positions.resize(base_positions.size());
	if (split_offsets.size() < (int)base_positions.size() || split_offsets.is_empty()) {
		split_offsets.resize_initialized(MAX(1, (int)base_positions.size()));
	}

	for (int i = 0; i < (int)divider_positions.size(); i++) {
		const Point2i range = allowed_range(i);
		const int wanted = collapsed ? base_positions[i] : base_positions[i] + split_offsets[i];
		divider_positions[i] = CLAMP(wanted, range.x, range.y);
	}

	if (!collapsed) {
		if (in_clamp_index == -1) {
			push_dividers_apart();
		} else {
			constrain_around(in_clamp_index);
		}
	}

	if (in_clamp_index != -1) {
		for (int i = 0; i < (int)divider_positions.size(); i++) {
			split_offsets.write[i] = divider_positions[i] - base_positions[i];
		}
	}

	if (!vertical && is_layout_rtl()) {
		for (int i = 0; i < (int)divider_positions.size(); i++) {
			divider_positions[i] = extent - divider_positions[i] - sep;
		}
	}
}

// Keeps each pane at its minimum size by moving a divider away from the one before it.
void SplitContainer::push_dividers_apart() {
	const int sep = divider_thickness();
	const int axis = split_axis();
	for (int i = 0; i < (int)divider_positions.size() - 1; i++) {
		const int next_min_size = (int)panes[i + 1]->get_bound_minimum_size()[axis];
		const int pushed_to = divider_positions[i] + sep + next_min_size;
		if (divider_positions[i + 1] < pushed_to) {
			divider_positions[i + 1] = pushed_to;
			const Point2i range = allowed_range(i);
			divider_positions[i] = CLAMP(divider_positions[i], range.x, range.y);
		}
	}
}

// Moves every divider next to the pinned one just far enough to respect the minimum and maximum size of the panes between them.
void SplitContainer::constrain_around(int in_pinned_divider) {
	const int sep = divider_thickness();
	const int axis = split_axis();

	for (int i = in_pinned_divider - 1; i >= 0; i--) {
		const int right = divider_positions[i + 1];
		const int min_size = (int)panes[i + 1]->get_bound_minimum_size()[axis];
		divider_positions[i] = MIN(divider_positions[i], right - sep - min_size);
		const int max_size = (int)panes[i + 1]->get_combined_maximum_size()[axis];
		if (max_size >= 0) {
			divider_positions[i] = MAX(divider_positions[i], right - sep - max_size);
		}
	}

	for (int i = in_pinned_divider + 1; i < (int)divider_positions.size(); i++) {
		const int left = divider_positions[i - 1];
		const int min_size = (int)panes[i]->get_bound_minimum_size()[axis];
		divider_positions[i] = MAX(divider_positions[i], left + sep + min_size);
		const int max_size = (int)panes[i]->get_combined_maximum_size()[axis];
		if (max_size >= 0) {
			divider_positions[i] = MIN(divider_positions[i], left + sep + max_size);
		}
	}
}

void SplitContainer::layout_children() {
	if (!is_visible_in_stage()) {
		return;
	}
	if (panes.size() < 2u) {
		if (panes.size() == 1u) {
			fit_child_in_rect(panes[0], Rect2(Point2(), get_size()));
		}
		for (SplitContainerDragger *divider : dividers) {
			divider->hide();
		}
		// Ancestors may have to drop the handles they hold for this container.
		update_in_ancestors();
		return;
	}
	for (SplitContainerDragger *divider : dividers) {
		divider->set_visible(!collapsed);
	}

	update_base_positions();
	update_divider_positions();
	place_panes();
	sync_dividers();
	RETURN_IF(dividers.size() != divider_positions.size());
	place_dividers();

	if (drag_nested_intersections) {
		update_in_ancestors();
		// The size may have changed, so move the handles too.
		NestedHandles::refresh(dividers);
	}
}

// Each pane fills the space between the dividers beside it. In a right-to-left layout the order runs backwards.
void SplitContainer::place_panes() {
	const int sep = divider_thickness();
	const int axis = split_axis();
	const Size2i new_size = get_size();
	const bool mirrored = !vertical && is_layout_rtl();

	for (int i = 0; i < (int)panes.size(); i++) {
		const bool has_next = i < (int)divider_positions.size();
		int start;
		int end;
		if (mirrored) {
			start = has_next ? divider_positions[i] + sep : 0;
			end = i == 0 ? new_size[axis] : divider_positions[i - 1];
		} else {
			start = i == 0 ? 0 : divider_positions[i - 1] + sep;
			end = has_next ? divider_positions[i] : new_size[axis];
		}
		const int size = end - start;

		if (vertical) {
			fit_child_in_rect(panes[i], Rect2(Point2(0, start), Size2(new_size.width, size)));
		} else {
			fit_child_in_rect(panes[i], Rect2(Point2(start, 0), Size2(size, new_size.height)));
		}
	}
}

// A divider control can be thicker than the gap between panes so it is easier to grab. The bar is drawn in the middle of it.
void SplitContainer::place_dividers() {
	SplitGeometry::BarLayout layout;
	layout.separation = divider_thickness();
	layout.thickness = MAX(layout.separation, theme_cache.minimum_grab_thickness);
	layout.shift = (layout.thickness - layout.separation) * 0.5;
	layout.size = get_size();
	layout.margin_begin = drag_area_margin_begin;
	layout.margin_end = drag_area_margin_end;
	layout.drag_offset = drag_area_offset;
	layout.rtl = is_layout_rtl();

	for (int i = 0; i < (int)divider_positions.size(); i++) {
		layout.position = divider_positions[i];
		const SplitGeometry::BarRects rects = vertical ? SplitGeometry::vertical_bar(layout) : SplitGeometry::horizontal_bar(layout);

		SplitContainerDragger *divider = dividers[i];
		divider->set_mouse_filter(dragging_enabled ? MOUSE_FILTER_STOP : MOUSE_FILTER_IGNORE);
		divider->set_rect(rects.control);
		divider->bar_rect = rects.drawn;
		divider->queue_redraw();
	}
	queue_redraw();
}

// Keeps one divider per gap between panes, and always at least one so the first divider exists before a second pane is added.
void SplitContainer::sync_dividers() {
	RETURN_IF_WRONG_THREAD;
	if (!is_visible_in_stage()) {
		return;
	}
	const int wanted = MAX((int)panes.size() - 1, 1);
	const int missing = wanted - (int)dividers.size();

	if (missing != 0) {
		const LocalVector<SplitContainer *> nested = NestedHandles::collect(dividers);
		release_nested(nullptr);
		// Nested containers may not sort again by themselves, so ask them once the dividers have changed.
		for (SplitContainer *container : nested) {
			member_callable(container, &SplitContainer::update_in_ancestors).call_deferred();
		}
	}

	for (int i = 0; i < missing; i++) {
		add_divider();
	}
	for (int i = 0; i < -missing; i++) {
		remove_last_divider();
	}
	for (int i = 0; i < (int)dividers.size(); i++) {
		dividers[i]->dragger_index = i;
	}
}

void SplitContainer::add_divider() {
	SplitContainerDragger *divider = heap_new(SplitContainerDragger);
	dividers.push_back(divider);
	add_child(divider, false, Entity::INTERNAL_MODE_BACK);
	if (touch_dragger_enabled) {
		divider->set_touch_dragger_enabled(true);
	}
}

void SplitContainer::remove_last_divider() {
	SplitContainerDragger *divider = dividers[dividers.size() - 1];
	divider->stop_dragging();
	dividers.remove_at(dividers.size() - 1);
	// replace_by removes every child, so the divider may be gone from the container already.
	if (divider->get_parent() == this) {
		remove_child(divider);
	}
	heap_delete(divider);
}

Size2 SplitContainer::minimum_size_for(bool in_use_desired_sizes) const {
	const int sep = divider_thickness();
	const int axis = split_axis();
	const int other_axis = cross_axis();

	Size2 minimum;
	for (const Control *pane : panes) {
		const Size2 min_size = in_use_desired_sizes ? pane->get_bound_desired_size() : pane->get_bound_minimum_size();
		const Size2 max_size = pane->get_custom_maximum_size();

		const BitField<Control::SizeFlags> axis_flags = vertical ? pane->get_v_size_flags() : pane->get_h_size_flags();
		const BitField<Control::SizeFlags> other_flags = vertical ? pane->get_h_size_flags() : pane->get_v_size_flags();

		// A maximized pane asks for its largest allowed size when it has one.
		const bool use_max_on_axis = axis_flags.has_flag(Control::SIZE_MAXIMIZE) && max_size[axis] >= 0;
		const bool use_max_on_other = other_flags.has_flag(Control::SIZE_MAXIMIZE) && max_size[other_axis] >= 0;
		const real_t axis_size = use_max_on_axis ? max_size[axis] : min_size[axis];
		const real_t other_size = use_max_on_other ? max_size[other_axis] : min_size[other_axis];

		minimum[axis] += axis_size;
		minimum[other_axis] = MAX(minimum[other_axis], other_size);
	}

	if (!panes.is_empty()) {
		minimum[axis] += sep * (panes.size() - 1u);
	}
	return minimum;
}

Size2 SplitContainer::get_minimum_size() const {
	return minimum_size_for(false);
}

Size2 SplitContainer::get_desired_size() const {
	return minimum_size_for(true);
}

void SplitContainer::_validate_property(PropertyInfo &in_property) const {
	if (is_fixed && in_property.name == "vertical") {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

void SplitContainer::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_TRANSLATION_CHANGED:
		case NOTIFICATION_LAYOUT_DIRECTION_CHANGED: {
			queue_sort();
		} break;
		case NOTIFICATION_POSTINITIALIZE: {
			ready_for_layout = true;
		} break;
		case NOTIFICATION_SORT_CHILDREN: {
			layout_children();
		} break;
		case NOTIFICATION_THEME_CHANGED: {
			update_minimum_size();
		} break;
		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (!is_visible_in_stage()) {
				update_in_ancestors();
			}
		} break;
		case NOTIFICATION_PREDELETE: {
			panes.clear();
			dividers.clear();
			if (drag_nested_intersections) {
				release_nested(nullptr);
			}
		} break;
	}
}

void SplitContainer::add_child_notify(Entity *in_child) {
	Container::add_child_notify(in_child);

	if (in_child->is_internal()) {
		return;
	}
	Control *child = as_sortable_control(in_child, SortableVisibilityMode::IGNORE);
	if (!child) {
		return;
	}

	child->connect(SCENE_NAME(visibility_changed), member_callable(this, &SplitContainer::on_child_visibility_changed).bind(child));
	if (child->is_visible_in_stage()) {
		track_pane(child);
	}
}

void SplitContainer::remove_child_notify(Entity *in_child) {
	Container::remove_child_notify(in_child);

	if (in_child->is_internal()) {
		return;
	}
	Control *child = as_sortable_control(in_child, SortableVisibilityMode::IGNORE);
	if (!child) {
		return;
	}

	child->disconnect(SCENE_NAME(visibility_changed), member_callable(this, &SplitContainer::on_child_visibility_changed));
	if (child->is_visible()) {
		untrack_pane(child);
	}
}

void SplitContainer::move_child_notify(Entity *in_child) {
	Container::move_child_notify(in_child);

	Control *moved = as_sortable_control(in_child, SortableVisibilityMode::IGNORE);
	const int previous_index = panes.find(moved);
	if (previous_index == -1) {
		return;
	}
	const int index = tracked_before(moved);
	if (index < 0) {
		return;
	}

	PackedInt32Array sizes = snapshot_sizes(3u);
	panes.remove_at(previous_index);
	panes.insert(index, moved);
	if (sizes.is_empty()) {
		return;
	}

	// The moved pane takes its size along, so the split offsets stay with the panes.
	const int moved_size = sizes[previous_index];
	sizes.remove_at(previous_index);
	sizes.insert(index, moved_size);
	apply_pane_sizes(sizes, index);
}

void SplitContainer::on_child_visibility_changed(Control *in_pane) {
	if (in_pane->is_visible()) {
		track_pane(in_pane);
	} else {
		untrack_pane(in_pane);
	}
}

// The number of tracked panes before this child in child order, or -1 if it is not a sortable child.
int SplitContainer::tracked_before(const Control *in_pane) const {
	int before = 0;
	for (int i = 0; i < get_child_count(false); i++) {
		Control *child = as_sortable_control(get_child(i, false), SortableVisibilityMode::IGNORE);
		if (!child) {
			continue;
		}
		if (child == in_pane) {
			return before;
		}
		if (panes.has(child)) {
			before++;
		}
	}
	return -1;
}

void SplitContainer::track_pane(Control *in_pane) {
	if (panes.has(in_pane)) {
		return;
	}
	const int index = tracked_before(in_pane);
	if (index < 0 || !in_pane->is_visible()) {
		return;
	}

	PackedInt32Array sizes;
	if (track_desired_sizes) {
		sizes = snapshot_sizes(2u);
	}

	panes.insert(index, in_pane);
	if (!ready_for_layout) {
		// The theme cache is not ready yet.
		return;
	}

	update_base_positions();
	queue_sort();
	if (panes.size() <= 2u) {
		// The first divider exists already.
		return;
	}

	// Deferred, because children may still be added or removed in the same step.
	member_callable(this, &SplitContainer::sync_dividers).call_deferred();

	if (offsets_pending && split_offsets.size() == (int)panes.size() - 1) {
		offsets_pending = false;
	}
	if (sizes.is_empty()) {
		return;
	}

	// The pane keeps the size it has now.
	sizes.insert(index, (int)in_pane->get_size()[split_axis()]);
	apply_pane_sizes(sizes, index);
}

void SplitContainer::untrack_pane(Control *in_pane) {
	const int index = panes.find(in_pane);
	if (index == -1) {
		return;
	}

	PackedInt32Array sizes = snapshot_sizes(3u);
	panes.remove_at(index);
	if (!ready_for_layout) {
		return;
	}
	// Only after the first removal do sizes drive the offsets. Adding panes while a scene is built then leaves the offsets alone.
	track_desired_sizes = true;

	update_base_positions();
	queue_sort();
	if (panes.size() <= 1u) {
		// The last divider stays.
		return;
	}

	// Deferred, because children may still be added or removed in the same step.
	member_callable(this, &SplitContainer::sync_dividers).call_deferred();

	if (offsets_pending && split_offsets.size() == (int)panes.size() - 2) {
		offsets_pending = false;
	}
	if (sizes.is_empty()) {
		return;
	}

	sizes.remove_at(index);
	apply_pane_sizes(sizes);
}

void SplitContainer::nudge_divider(int in_divider, int in_direction) {
	const real_t extent = get_size()[split_axis()];
	set_split_offset(get_split_offset(in_divider) + in_direction * extent * 0.1, in_divider);
	clamp_split_offset(in_divider);
}

void SplitContainer::begin_divider_drag(DragSession &io_session, int in_divider, const Vector2 &in_pointer) {
	// Clamp on the first divider so the offsets match what is drawn.
	update_divider_positions(0);
	io_session.active = true;
	emit_signal(CACHED_NAME("drag_started"));
	io_session.offset_origin = get_split_offset(in_divider);
	io_session.pointer_origin = (int)in_pointer[split_axis()];
}

// A mirrored drag moves the offset the opposite way. That is the case for a horizontal split in a right-to-left layout.
void SplitContainer::drag_divider(const DragSession &in_session, int in_divider, const Vector2 &in_pointer, bool in_mirrored) {
	const int travelled = (int)in_pointer[split_axis()] - in_session.pointer_origin;
	set_split_offset(in_mirrored ? in_session.offset_origin - travelled : in_session.offset_origin + travelled, in_divider);
	update_divider_positions(in_divider);
	queue_sort();
	emit_signal(CACHED_NAME("dragged"), get_split_offset(in_divider));
}

// Removes the handles this container holds for the nested container. A null container removes every handle.
void SplitContainer::release_nested(SplitContainer *in_nested) {
	for (SplitContainerDragger *divider : dividers) {
		for (int i = divider->get_child_count() - 1; i >= 0; i--) {
			SplitContainerMultiDragger *handle = NestedHandles::matching(divider->get_child(i), in_nested);
			if (handle == nullptr) {
				continue;
			}
			divider->stop_dragging();

			SplitContainer *nested = handle->split_container;
			const Callable on_exit = member_callable(this, &SplitContainer::release_nested).bind(nested);
			if (nested->is_connected(SCENE_NAME(stage_exiting), on_exit)) {
				nested->disconnect(SCENE_NAME(stage_exiting), on_exit);
			}
			handle->queue_destroy();
		}
	}
}

// A nested container takes part in crossing drags when it can be dragged itself and runs across its parent.
bool SplitContainer::can_cross_inside(const SplitContainer &in_outer) const {
	return dragging_enabled && drag_nested_intersections && !collapsed && is_visible_in_stage() && vertical != in_outer.vertical && panes.size() >= 2u;
}

// Where a nested container's dividers meet one of this container's dividers, dragging the crossing moves both.
// This adds the handles for that, or moves the existing ones if they are already right.
void SplitContainer::bind_nested(SplitContainer *in_nested, Control *in_direct_child) {
	RETURN_IF_WRONG_THREAD;
	if (!in_nested->can_cross_inside(*this)) {
		// If this changes later, the nested container asks for the update again.
		release_nested(in_nested);
		return;
	}
	// The unsigned subtraction wraps when there are no panes, which also asks for a sync.
	if (dividers.size() != panes.size() - 1) {
		sync_dividers();
	}

	const int child_index = panes.find(in_direct_child);
	if (child_index < 0) {
		return;
	}
	const LocalVector<SplitContainerDragger *> touching = dividers_touching(*in_nested, *in_direct_child, child_index);
	if (touching.is_empty()) {
		release_nested(in_nested);
		return;
	}

	if (NestedHandles::every_divider_has(touching, in_nested, (int)in_nested->panes.size() - 1)) {
		NestedHandles::refresh(dividers);
		return;
	}
	release_nested(in_nested);
	attach_handles(*in_nested, touching);
}

// The dividers beside the pane that holds the nested container, when the nested container reaches the pane's edge.
LocalVector<SplitContainerDragger *> SplitContainer::dividers_touching(const SplitContainer &in_nested, const Control &in_direct_child, int in_child_index) const {
	const int axis = split_axis();
	const float reach = theme_cache.minimum_grab_thickness;

	const Rect2 pane_rect = in_direct_child.get_global_rect();
	const Rect2 nested_rect = in_nested.get_global_rect();
	bool at_start = Math::abs(pane_rect.get_position()[axis] - nested_rect.get_position()[axis]) <= reach;
	bool at_end = Math::abs(pane_rect.get_end()[axis] - nested_rect.get_end()[axis]) <= reach;
	if (is_layout_rtl() && !is_vertical()) {
		SWAP(at_start, at_end);
	}

	LocalVector<SplitContainerDragger *> touching;
	if (at_start && in_child_index > 0) {
		touching.push_back(dividers[in_child_index - 1]);
	}
	if (at_end && in_child_index < (int)dividers.size()) {
		touching.push_back(dividers[in_child_index]);
	}
	return touching;
}

// Adds one handle per divider of the nested container to each touching divider.
void SplitContainer::attach_handles(SplitContainer &io_nested, const LocalVector<SplitContainerDragger *> &in_touching) {
	const int thickness = MAX(divider_thickness(), theme_cache.minimum_grab_thickness);

	// Drop the handles when the nested container leaves the stage.
	const Callable on_exit = member_callable(this, &SplitContainer::release_nested).bind(&io_nested);
	if (!io_nested.is_connected(SCENE_NAME(stage_exiting), on_exit)) {
		io_nested.connect(SCENE_NAME(stage_exiting), on_exit);
	}

	for (SplitContainerDragger *divider : in_touching) {
		for (int i = 0; i < (int)io_nested.dividers.size(); i++) {
			SplitContainerMultiDragger *handle = heap_new(SplitContainerMultiDragger);
			handle->dragger_index = i;
			handle->split_container = &io_nested;
			handle->set_size(Size2(thickness, thickness));
			divider->add_child(handle, false, INTERNAL_MODE_FRONT);
			// The handle can only be placed once the layout has settled.
			member_callable(handle, &SplitContainerMultiDragger::update_position).call_deferred();
		}
	}
}

void SplitContainer::update_in_ancestors() {
	if (!is_inside_stage() || !drag_nested_intersections) {
		return;
	}
	SplitAncestors::walk(this, [this](SplitContainer &io_ancestor, Control *in_direct_child) {
		io_ancestor.bind_nested(this, in_direct_child);
	});
}

void SplitContainer::remove_from_ancestors() {
	if (!is_inside_stage()) {
		return;
	}
	SplitAncestors::walk(this, [this](SplitContainer &io_ancestor, Control *) {
		io_ancestor.release_nested(this);
	});
}

// Binds every container nested under the control. The direct child is the pane that holds the nested container.
void SplitContainer::update_all_nested_descendents(Control *in_control, Control *in_first_child) {
	RETURN_IF_WRONG_THREAD;
	for (Entity *child_node : in_control->iterate_children<false>()) {
		Control *child = Object::cast_to<Control>(child_node);
		if (!child || child->is_set_as_top_level()) {
			break;
		}
		if (child->is_part_of_edited_scene() != is_part_of_edited_scene()) {
			break;
		}
		if (in_first_child == nullptr) {
			in_first_child = child;
		}

		SplitContainer *nested = Object::cast_to<SplitContainer>(child);
		if (nested) {
			bind_nested(nested, in_first_child);
		}
		update_all_nested_descendents(child, in_first_child);
	}
}

void SplitContainer::set_split_offset(int in_offset_arg, int in_index) {
	RETURN_IF_BAD_INDEX(in_index, split_offsets.size());
	if (split_offsets[in_index] == in_offset_arg) {
		return;
	}
	split_offsets.write[in_index] = in_offset_arg;
	queue_sort();
}

int SplitContainer::get_split_offset(int in_index) const {
	RETURN_VALUE_IF_BAD_INDEX(in_index, split_offsets.size(), 0);
	return split_offsets[in_index];
}

void SplitContainer::set_split_offsets(const PackedInt32Array &in_offsets) {
	if (split_offsets == in_offsets) {
		return;
	}
	split_offsets = in_offsets;
	offsets_pending = split_offsets.size() > 1 && (int)panes.size() - 1 != split_offsets.size();
	queue_sort();
}

PackedInt32Array SplitContainer::get_split_offsets() const {
	return split_offsets;
}

// Pulls the offsets back into range, giving the divider at the index priority over the others.
void SplitContainer::clamp_split_offset(int in_priority_index) {
	RETURN_IF_BAD_INDEX(in_priority_index, split_offsets.size());
	if (panes.size() < 2u) {
		return;
	}
	update_divider_positions(in_priority_index);
	queue_sort();
}

void SplitContainer::set_collapsed(bool in_collapsed) {
	if (collapsed == in_collapsed) {
		return;
	}
	collapsed = in_collapsed;
	queue_sort();
}

bool SplitContainer::is_collapsed() const {
	return collapsed;
}

void SplitContainer::set_dragger_visibility(DraggerVisibility in_visibility) {
	if (dragger_visibility == in_visibility) {
		return;
	}
	dragger_visibility = in_visibility;
	queue_sort();
}

SplitContainer::DraggerVisibility SplitContainer::get_dragger_visibility() const {
	return dragger_visibility;
}

void SplitContainer::set_vertical(bool in_vertical) {
	RETURN_IF_MSG(is_fixed, "Can't change orientation of " + get_class() + ".");
	if (vertical == in_vertical) {
		return;
	}
	vertical = in_vertical;
	for (SplitContainerDragger *divider : dividers) {
		divider->update_touch_dragger();
	}
	update_minimum_size();
	layout_children();
}

bool SplitContainer::is_vertical() const {
	return vertical;
}

void SplitContainer::set_dragging_enabled(bool in_enabled) {
	if (dragging_enabled == in_enabled) {
		return;
	}
	dragging_enabled = in_enabled;
	if (!dragging_enabled) {
		for (SplitContainerDragger *divider : dividers) {
			divider->stop_dragging();
		}
	}
	if (touch_dragger_enabled) {
		for (SplitContainerDragger *divider : dividers) {
			divider->update_touch_dragger();
		}
	}
	if (get_viewport()) {
		// The cursor over a divider depends on whether it can be dragged.
		get_viewport()->update_mouse_cursor_state();
	}
	layout_children();
}

bool SplitContainer::is_dragging_enabled() const {
	return dragging_enabled;
}

// A split container shares its length between its panes, so only the split axis may expand.
Vector<int> SplitContainer::get_allowed_size_flags_horizontal() const {
	Vector<int> flags;
	flags.append(SIZE_FILL);
	if (!vertical) {
		flags.append(SIZE_EXPAND);
	}
	flags.append(SIZE_SHRINK_BEGIN);
	flags.append(SIZE_SHRINK_CENTER);
	flags.append(SIZE_SHRINK_END);
	flags.append(SIZE_MAXIMIZE);
	return flags;
}

Vector<int> SplitContainer::get_allowed_size_flags_vertical() const {
	Vector<int> flags;
	flags.append(SIZE_FILL);
	if (vertical) {
		flags.append(SIZE_EXPAND);
	}
	flags.append(SIZE_SHRINK_BEGIN);
	flags.append(SIZE_SHRINK_CENTER);
	flags.append(SIZE_SHRINK_END);
	flags.append(SIZE_MAXIMIZE);
	return flags;
}

void SplitContainer::set_drag_area_margin_begin(int in_margin) {
	if (drag_area_margin_begin == in_margin) {
		return;
	}
	drag_area_margin_begin = in_margin;
	queue_sort();
}

int SplitContainer::get_drag_area_margin_begin() const {
	return drag_area_margin_begin;
}

void SplitContainer::set_drag_area_margin_end(int in_margin) {
	if (drag_area_margin_end == in_margin) {
		return;
	}
	drag_area_margin_end = in_margin;
	queue_sort();
}

int SplitContainer::get_drag_area_margin_end() const {
	return drag_area_margin_end;
}

void SplitContainer::set_drag_area_offset(int in_offset_arg) {
	if (drag_area_offset == in_offset_arg) {
		return;
	}
	drag_area_offset = in_offset_arg;
	queue_sort();
}

int SplitContainer::get_drag_area_offset() const {
	return drag_area_offset;
}

void SplitContainer::set_show_drag_area_enabled(bool in_enabled) {
	highlight_drag_area = in_enabled;
	for (SplitContainerDragger *divider : dividers) {
		divider->queue_redraw();
	}
}

bool SplitContainer::is_show_drag_area_enabled() const {
	return highlight_drag_area;
}

TypedArray<Control> SplitContainer::get_drag_area_controls() {
	TypedArray<Control> controls;
	controls.resize((int)dividers.size());
	for (int i = 0; i < (int)dividers.size(); i++) {
		controls[i] = dividers[i];
	}
	return controls;
}

void SplitContainer::set_touch_dragger_enabled(bool in_enabled) {
	if (touch_dragger_enabled == in_enabled) {
		return;
	}
	touch_dragger_enabled = in_enabled;
	for (SplitContainerDragger *divider : dividers) {
		divider->set_touch_dragger_enabled(in_enabled);
	}
}

bool SplitContainer::is_touch_dragger_enabled() const {
	return touch_dragger_enabled;
}

void SplitContainer::show_grabber_icon(int in_index) {
	if (grabber_shown_for == in_index) {
		return;
	}
	grabber_shown_for = in_index;
	for (SplitContainerDragger *divider : dividers) {
		divider->queue_redraw();
	}
}

void SplitContainer::set_drag_nested_intersections(bool in_enabled) {
	if (drag_nested_intersections == in_enabled) {
		return;
	}
	drag_nested_intersections = in_enabled;
	if (!is_inside_stage()) {
		return;
	}
	if (drag_nested_intersections) {
		update_in_ancestors();
		update_all_nested_descendents(this);
	} else {
		remove_from_ancestors();
		release_nested(nullptr);
	}
}

bool SplitContainer::is_dragging_nested_intersections() const {
	return drag_nested_intersections;
}

void SplitContainer::register_members() {
	// Split offsets.
	ClassRegistry::bind_method(D_METHOD("set_split_offsets", "offsets"), &SplitContainer::set_split_offsets);
	ClassRegistry::bind_method(D_METHOD("get_split_offsets"), &SplitContainer::get_split_offsets);
	ClassRegistry::bind_method(D_METHOD("clamp_split_offset", "priority_index"), &SplitContainer::clamp_split_offset, DEFVAL(0));

	// Layout.
	ClassRegistry::bind_method(D_METHOD("set_collapsed", "collapsed"), &SplitContainer::set_collapsed);
	ClassRegistry::bind_method(D_METHOD("is_collapsed"), &SplitContainer::is_collapsed);
	ClassRegistry::bind_method(D_METHOD("set_dragger_visibility", "mode"), &SplitContainer::set_dragger_visibility);
	ClassRegistry::bind_method(D_METHOD("get_dragger_visibility"), &SplitContainer::get_dragger_visibility);
	ClassRegistry::bind_method(D_METHOD("set_vertical", "vertical"), &SplitContainer::set_vertical);
	ClassRegistry::bind_method(D_METHOD("is_vertical"), &SplitContainer::is_vertical);

	// Dragging.
	ClassRegistry::bind_method(D_METHOD("set_dragging_enabled", "dragging_enabled"), &SplitContainer::set_dragging_enabled);
	ClassRegistry::bind_method(D_METHOD("is_dragging_enabled"), &SplitContainer::is_dragging_enabled);

	// The area around a divider that reacts to the pointer.
	ClassRegistry::bind_method(D_METHOD("set_drag_area_margin_begin", "margin"), &SplitContainer::set_drag_area_margin_begin);
	ClassRegistry::bind_method(D_METHOD("get_drag_area_margin_begin"), &SplitContainer::get_drag_area_margin_begin);
	ClassRegistry::bind_method(D_METHOD("set_drag_area_margin_end", "margin"), &SplitContainer::set_drag_area_margin_end);
	ClassRegistry::bind_method(D_METHOD("get_drag_area_margin_end"), &SplitContainer::get_drag_area_margin_end);
	ClassRegistry::bind_method(D_METHOD("set_drag_area_offset", "offset"), &SplitContainer::set_drag_area_offset);
	ClassRegistry::bind_method(D_METHOD("get_drag_area_offset"), &SplitContainer::get_drag_area_offset);
	ClassRegistry::bind_method(D_METHOD("set_drag_area_highlight_in_editor", "drag_area_highlight_in_editor"), &SplitContainer::set_show_drag_area_enabled);
	ClassRegistry::bind_method(D_METHOD("is_drag_area_highlight_in_editor_enabled"), &SplitContainer::is_show_drag_area_enabled);
	ClassRegistry::bind_method(D_METHOD("get_drag_area_controls"), &SplitContainer::get_drag_area_controls);

	// Touch and nested containers.
	ClassRegistry::bind_method(D_METHOD("set_touch_dragger_enabled", "enabled"), &SplitContainer::set_touch_dragger_enabled);
	ClassRegistry::bind_method(D_METHOD("is_touch_dragger_enabled"), &SplitContainer::is_touch_dragger_enabled);
	ClassRegistry::bind_method(D_METHOD("set_drag_nested_intersections", "enabled"), &SplitContainer::set_drag_nested_intersections);
	ClassRegistry::bind_method(D_METHOD("is_dragging_nested_intersections"), &SplitContainer::is_dragging_nested_intersections);

	ADD_SIGNAL(MethodInfo("dragged", PropertyInfo(Variant::INT, "offset")));
	ADD_SIGNAL(MethodInfo("drag_started"));
	ADD_SIGNAL(MethodInfo("drag_ended"));

	// Properties follow the order of the inspector.
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_INT32_ARRAY, "split_offsets", PROPERTY_HINT_NONE, "suffix:px"), "set_split_offsets", "get_split_offsets");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "collapsed"), "set_collapsed", "is_collapsed");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "dragging_enabled"), "set_dragging_enabled", "is_dragging_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "dragger_visibility", PROPERTY_HINT_ENUM, "Visible,Hidden,Hidden and Collapsed"), "set_dragger_visibility", "get_dragger_visibility");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "vertical"), "set_vertical", "is_vertical");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "touch_dragger_enabled"), "set_touch_dragger_enabled", "is_touch_dragger_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "drag_nested_intersections"), "set_drag_nested_intersections", "is_dragging_nested_intersections");

	ADD_GROUP("Drag Area", "drag_area_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "drag_area_margin_begin", PROPERTY_HINT_NONE, "suffix:px"), "set_drag_area_margin_begin", "get_drag_area_margin_begin");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "drag_area_margin_end", PROPERTY_HINT_NONE, "suffix:px"), "set_drag_area_margin_end", "get_drag_area_margin_end");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "drag_area_offset", PROPERTY_HINT_NONE, "suffix:px"), "set_drag_area_offset", "get_drag_area_offset");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "drag_area_highlight_in_editor"), "set_drag_area_highlight_in_editor", "is_drag_area_highlight_in_editor_enabled");

	BIND_ENUM_VALUE(DRAGGER_VISIBLE);
	BIND_ENUM_VALUE(DRAGGER_HIDDEN);
	BIND_ENUM_VALUE(DRAGGER_HIDDEN_COLLAPSED);

	// The touch dragger colors.
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, SplitContainer, touch_dragger_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, SplitContainer, touch_dragger_pressed_color);
	BIND_THEME_ITEM(Theme::DATA_TYPE_COLOR, SplitContainer, touch_dragger_hover_color);

	// Spacing.
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, SplitContainer, separation);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, SplitContainer, minimum_grab_thickness);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, SplitContainer, autohide);

	// The fixed icons are used by HSplitContainer and VSplitContainer, the others by a SplitContainer that can turn.
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, SplitContainer, touch_dragger_icon, "touch_dragger");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, SplitContainer, touch_dragger_icon_h, "h_touch_dragger");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, SplitContainer, touch_dragger_icon_v, "v_touch_dragger");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, SplitContainer, grabber_icon, "grabber");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, SplitContainer, grabber_icon_h, "h_grabber");
	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_ICON, SplitContainer, grabber_icon_v, "v_grabber");

	BIND_THEME_ITEM_CUSTOM(Theme::DATA_TYPE_STYLEBOX, SplitContainer, split_bar_background, "split_bar_background");
}

SplitContainer::SplitContainer(bool in_vertical) {
	vertical = in_vertical;
	split_offsets.push_back(0);
	add_divider();
}
