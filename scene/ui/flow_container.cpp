/**************************************************************************/
/*  flow_container.cpp                                                    */

#include "flow_container.h"

#include "core/object/class_registry.h"
#include "scene/theme/theme_db.h"
#include "scene/ui/texture_rect.h"

struct FlowContainer::Item {
	Control *control = nullptr;
	// The desired size doubles as the least size, because a flow offers every
	// child the full length of the container.
	Size2i size;
	Size2i max_size;
	bool expands = false;
	float ratio = 0;
	// An active item still takes a share of the free room of its line.
	bool active = false;
	int stretch = 0;

	// How much an item may grow along the main axis. A negative maximum means no limit.
	int stretch_limit(int in_main_axis) const {
		return max_size[in_main_axis] >= 0 ? MAX(max_size[in_main_axis] - size[in_main_axis], 0) : INT_MAX;
	}
};

struct FlowContainer::Line {
	int child_count = 0;
	int thickness = 0;
	// Room left on the main axis. It is negative when one child is longer than the container.
	int free_room = 0;
	// Whether the line is packed to the edge. Only the last line can be loose.
	bool filled = false;
};

// Hands the free room of one line to the items that expand, in proportion to
// their stretch ratios. An item that would grow past its maximum is held at
// the maximum and the other items share what is left.
class FlowContainer::LineSplit final {
	Item *const items;
	const int count;
	const int main;
	int remaining;
	float ratio_total = 0;

	int share_of(const Item &in_item) const { return remaining * in_item.ratio / ratio_total; }
	Item *find_item_over_limit();
	void hold_at_limit(Item &in_item);

public:
	LineSplit(Item *in_items, const Line &in_line, int in_main_axis);

	void run();
	int used_stretch() const;
};

FlowContainer::LineSplit::LineSplit(Item *in_items, const Line &in_line, int in_main_axis) :
		items(in_items), count(in_line.child_count), main(in_main_axis), remaining(in_line.free_room) {
	for (int i = 0; i < count; i++) {
		items[i].stretch = 0;
		items[i].active = items[i].expands;
		if (items[i].expands) {
			ratio_total += items[i].ratio;
		}
	}
}

void FlowContainer::LineSplit::run() {
	while (ratio_total > 0) {
		Item *over = find_item_over_limit();
		if (!over) {
			for (int i = 0; i < count; i++) {
				if (items[i].active) {
					items[i].stretch = share_of(items[i]);
				}
			}
			return;
		}
		hold_at_limit(*over);
	}
}

int FlowContainer::LineSplit::used_stretch() const {
	int used = 0;
	for (int i = 0; i < count; i++) {
		used += items[i].stretch;
	}
	return used;
}

FlowContainer::Item *FlowContainer::LineSplit::find_item_over_limit() {
	for (int i = 0; i < count; i++) {
		if (items[i].active && share_of(items[i]) > items[i].stretch_limit(main)) {
			return &items[i];
		}
	}
	return nullptr;
}

void FlowContainer::LineSplit::hold_at_limit(Item &in_item) {
	const int limit = in_item.stretch_limit(main);
	in_item.stretch = limit;
	in_item.active = false;
	ratio_total -= in_item.ratio;
	remaining -= limit;
}

namespace flow_container_parts {

// The fraction of a line's free room that goes before the line.
float share_before_line(FlowContainer::AlignmentMode in_mode) {
	switch (in_mode) {
		case FlowContainer::ALIGNMENT_CENTER:
			return 0.5f;
		case FlowContainer::ALIGNMENT_END:
			return 1.0f;
		default:
			return 0.0f;
	}
}

float share_before_line(FlowContainer::LastWrapAlignmentMode in_mode) {
	switch (in_mode) {
		case FlowContainer::LAST_WRAP_ALIGNMENT_CENTER:
			return 0.5f;
		case FlowContainer::LAST_WRAP_ALIGNMENT_END:
			return 1.0f;
		default:
			return 0.0f;
	}
}

bool has_fit_expand_mode(const Control &in_child) {
	const TextureRect *texture_rect = Object::cast_to<TextureRect>(&in_child);
	if (!texture_rect) {
		return false;
	}
	const TextureRect::ExpandMode mode = texture_rect->get_expand_mode();
	return mode == TextureRect::EXPAND_FIT_WIDTH || mode == TextureRect::EXPAND_FIT_WIDTH_PROPORTIONAL ||
			mode == TextureRect::EXPAND_FIT_HEIGHT || mode == TextureRect::EXPAND_FIT_HEIGHT_PROPORTIONAL;
}

// Only the main axis may expand or maximize.
Vector<int> allowed_flags(bool in_is_main_axis) {
	Vector<int> flags;
	flags.append(Control::SIZE_FILL);
	if (in_is_main_axis) {
		flags.append(Control::SIZE_EXPAND);
		flags.append(Control::SIZE_MAXIMIZE);
	}
	flags.append(Control::SIZE_SHRINK_BEGIN);
	flags.append(Control::SIZE_SHRINK_CENTER);
	flags.append(Control::SIZE_SHRINK_END);
	return flags;
}

} //namespace flow_container_parts

LocalVector<FlowContainer::Item> FlowContainer::collect_items() const {
	LocalVector<Item> items;
	for (Control *child : get_sortable_children()) {
		Item item;
		item.control = child;
		item.size = child->get_bound_desired_size();
		item.max_size = child->get_combined_maximum_size();
		item.expands = (vertical ? child->get_v_size_flags() : child->get_h_size_flags()).has_flag(SIZE_EXPAND);
		item.ratio = child->get_stretch_ratio();
		items.push_back(item);
	}
	return items;
}

LocalVector<FlowContainer::Line> FlowContainer::wrap_lines(const LocalVector<Item> &in_items) const {
	const int main = main_axis();
	const int cross = cross_axis();
	const int main_length = int(get_size()[main]);

	LocalVector<Line> lines;
	Line line;
	int offset = 0;
	for (const Item &item : in_items) {
		if (line.child_count > 0) {
			offset += main_separation();
		}
		if (offset + item.size[main] > main_length) {
			// The line ends before the separator that was just added. A first
			// child that is longer than the container leaves an empty line.
			line.free_room = main_length - (offset - main_separation());
			line.filled = true;
			lines.push_back(line);
			line = Line();
			offset = 0;
		}
		line.thickness = MAX(line.thickness, item.size[cross]);
		offset += item.size[main];
		line.child_count++;
	}

	// The last line is always kept. It is loose unless its last child would
	// not fit again at its minimum size.
	line.free_room = main_length - offset;
	line.filled = !in_items.is_empty() && offset + in_items[in_items.size() - 1].control->get_bound_minimum_size()[main] > main_length;
	lines.push_back(line);
	return lines;
}

int FlowContainer::cross_extent(const LocalVector<Line> &in_lines) const {
	int extent = cross_separation() * (int(in_lines.size()) - 1);
	for (const Line &line : in_lines) {
		extent += line.thickness;
	}
	return extent;
}

int FlowContainer::alignment_offset(const Line &in_line, const Line *in_prior) const {
	using namespace flow_container_parts;

	// The last line, when it is loose, may be aligned on its own. Its room is
	// then split in two parts: the room the line above has, which is placed as
	// that line would, and the room beyond it, which follows the last wrap mode.
	const float prior_room = in_prior ? in_prior->free_room : 0.0f;
	const float first_share = share_before_line(alignment);
	const bool has_own_mode = in_prior && last_wrap_alignment != LAST_WRAP_ALIGNMENT_INHERIT;
	const float last_share = has_own_mode ? share_before_line(last_wrap_alignment) : first_share;
	return first_share * prior_room + last_share * (in_line.free_room - prior_room);
}

Size2i FlowContainer::measure_item(const Item &in_item, int in_thickness, bool in_has_many_lines) const {
	using namespace flow_container_parts;

	if (in_has_many_lines && has_fit_expand_mode(*in_item.control)) {
		// Resizing such a texture can move children between lines, which then
		// resizes the texture again without end. Keep its size as it is.
		PRINT_WARNING_ONCE("TextureRects with Fit Expand Modes are not supported inside FlowContainers with more than one line.");
		return in_item.control->get_size();
	}

	const int main = main_axis();
	const int cross = cross_axis();
	const BitField<SizeFlags> cross_flags = vertical ? in_item.control->get_h_size_flags() : in_item.control->get_v_size_flags();

	Size2i size = in_item.size;
	if (cross_flags.has_flag(SIZE_FILL | SIZE_SHRINK_CENTER | SIZE_SHRINK_END)) {
		size[cross] = in_thickness;
	}
	if (in_item.expands) {
		size[main] += in_item.stretch;
	}
	return size;
}

Rect2 FlowContainer::mirror_rect(const Point2i &in_offset, const Size2i &in_size) const {
	const bool rtl = is_layout_rtl();
	const bool flip_x = vertical ? rtl != reverse_fill : rtl;
	const bool flip_y = !vertical && reverse_fill;
	const Size2 box_size = get_size();

	Rect2 rect(in_offset, in_size);
	if (flip_y) {
		rect.position.y = box_size.y - rect.position.y - rect.size.height;
	}
	if (flip_x) {
		rect.position.x = box_size.x - rect.position.x - rect.size.width;
	}
	return rect;
}

void FlowContainer::place_lines(LocalVector<Item> &in_items, LocalVector<Line> &in_lines) {
	using namespace flow_container_parts;

	const int main = main_axis();
	const int cross = cross_axis();
	const int main_length = int(get_size()[main]);
	const bool has_many_lines = in_lines.size() > 1;

	Point2i offset;
	int first_item = 0;
	for (uint32_t index = 0; index < in_lines.size(); index++) {
		Line &line = in_lines[index];
		if (index > 0) {
			offset[cross] += in_lines[index - 1].thickness + cross_separation();
			offset[main] = 0;
		}
		if (line.child_count == 0) {
			continue;
		}

		Item *line_items = &in_items[first_item];
		LineSplit split(line_items, line, main);
		split.run();
		line.free_room = MAX(line.free_room - split.used_stretch(), 0);
		if (line.free_room > 0) {
			const Line *prior = index > 0 && !line.filled ? &in_lines[index - 1] : nullptr;
			offset[main] += alignment_offset(line, prior);
		}

		for (int i = 0; i < line.child_count; i++) {
			const Size2i size = measure_item(line_items[i], line.thickness, has_many_lines);
			Rect2 rect = mirror_rect(offset, size);
			// A single child longer than the container is cut to the room it has.
			rect.size[main] = MIN(rect.size[main], main_length - offset[main]);
			fit_child_in_rect(line_items[i].control, rect);
			offset[main] += size[main] + main_separation();
		}
		first_item += line.child_count;
	}
}

void FlowContainer::lay_out_children() {
	// A hidden container has no size to wrap against.
	if (!is_visible_in_stage()) {
		return;
	}

	LocalVector<Item> items = collect_items();
	LocalVector<Line> lines = wrap_lines(items);
	place_lines(items, lines);

	cached_size = cross_extent(lines);
	cached_line_count = lines.size();
	cached_line_max_child_count = lines[0].child_count;
}

Size2 FlowContainer::measure_children(Size2 (Control::*in_measure)() const) const {
	const int main = main_axis();

	Size2 minimum;
	for (Control *child : get_sortable_children(SortableVisibilityMode::VISIBLE)) {
		const Size2 measured = (child->*in_measure)();
		minimum[main] = MAX(minimum[main], get_claimed_extent(*child, measured, main));
	}
	minimum[cross_axis()] = cached_size;
	return minimum;
}

Size2 FlowContainer::get_minimum_size() const {
	return measure_children(&Control::get_bound_minimum_size);
}

Size2 FlowContainer::get_desired_size() const {
	return measure_children(&Control::get_bound_desired_size);
}

Vector<int> FlowContainer::get_allowed_size_flags_horizontal() const {
	return flow_container_parts::allowed_flags(!vertical);
}

Vector<int> FlowContainer::get_allowed_size_flags_vertical() const {
	return flow_container_parts::allowed_flags(vertical);
}

void FlowContainer::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_SORT_CHILDREN: {
			lay_out_children();
			update_minimum_size();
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

void FlowContainer::_validate_property(PropertyInfo &in_property) const {
	if (is_fixed && in_property.name == "vertical") {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

void FlowContainer::set_alignment(AlignmentMode in_alignment) {
	if (alignment == in_alignment) {
		return;
	}
	alignment = in_alignment;
	lay_out_children();
}

void FlowContainer::set_last_wrap_alignment(LastWrapAlignmentMode in_last_wrap_alignment) {
	if (last_wrap_alignment == in_last_wrap_alignment) {
		return;
	}
	last_wrap_alignment = in_last_wrap_alignment;
	lay_out_children();
}

void FlowContainer::set_vertical(bool in_vertical) {
	RETURN_IF_MSG(is_fixed, "Can't change orientation of " + get_class() + ".");
	vertical = in_vertical;
	update_minimum_size();
	lay_out_children();
}

void FlowContainer::set_reverse_fill(bool in_reverse_fill) {
	if (reverse_fill == in_reverse_fill) {
		return;
	}
	reverse_fill = in_reverse_fill;
	lay_out_children();
}

void FlowContainer::register_members() {
	// The order of these calls is the order of the methods in the API dump.
	ClassRegistry::bind_method(D_METHOD("get_line_count"), &FlowContainer::get_line_count);

	ClassRegistry::bind_method(D_METHOD("set_alignment", "alignment"), &FlowContainer::set_alignment);
	ClassRegistry::bind_method(D_METHOD("get_alignment"), &FlowContainer::get_alignment);
	ClassRegistry::bind_method(D_METHOD("set_last_wrap_alignment", "last_wrap_alignment"), &FlowContainer::set_last_wrap_alignment);
	ClassRegistry::bind_method(D_METHOD("get_last_wrap_alignment"), &FlowContainer::get_last_wrap_alignment);
	ClassRegistry::bind_method(D_METHOD("set_vertical", "vertical"), &FlowContainer::set_vertical);
	ClassRegistry::bind_method(D_METHOD("is_vertical"), &FlowContainer::is_vertical);
	ClassRegistry::bind_method(D_METHOD("set_reverse_fill", "reverse_fill"), &FlowContainer::set_reverse_fill);
	ClassRegistry::bind_method(D_METHOD("is_reverse_fill"), &FlowContainer::is_reverse_fill);

	BIND_ENUM_VALUE(ALIGNMENT_BEGIN);
	BIND_ENUM_VALUE(ALIGNMENT_CENTER);
	BIND_ENUM_VALUE(ALIGNMENT_END);
	BIND_ENUM_VALUE(LAST_WRAP_ALIGNMENT_INHERIT);
	BIND_ENUM_VALUE(LAST_WRAP_ALIGNMENT_BEGIN);
	BIND_ENUM_VALUE(LAST_WRAP_ALIGNMENT_CENTER);
	BIND_ENUM_VALUE(LAST_WRAP_ALIGNMENT_END);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "alignment", PROPERTY_HINT_ENUM, "Begin,Center,End"), "set_alignment", "get_alignment");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "last_wrap_alignment", PROPERTY_HINT_ENUM, "Inherit,Begin,Center,End"), "set_last_wrap_alignment", "get_last_wrap_alignment");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "vertical"), "set_vertical", "is_vertical");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "reverse_fill"), "set_reverse_fill", "is_reverse_fill");

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, FlowContainer, h_separation);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, FlowContainer, v_separation);
}
