/**************************************************************************/
/*  grid_container.cpp                                                    */

#include "grid_container.h"

#include "core/object/class_registry.h"
#include "scene/theme/theme_db.h"

namespace grid_container_parts {

// The measure of one child, rounded the way the layout reads it. The
// maximum is the child's own and is negative when it has none.
struct CellMeasure {
	Size2i min_size;
	Size2i desired_size;
	Size2i max_size;
};

// What one child asks of the track it sits in, along one axis.
struct CellExtent {
	int min_size = 0;
	int desired_size = 0;
	int max_size = 0;
	bool expands = false;
};

CellMeasure measure_cell(const Control &in_cell) {
	CellMeasure measure;
	measure.min_size = in_cell.get_bound_minimum_size().ceil();
	measure.desired_size = in_cell.get_bound_desired_size().ceil();
	measure.max_size = in_cell.get_combined_maximum_size().floor();
	return measure;
}

// A child with no maximum of its own may not outgrow the container's maximum,
// or the container itself when that has none.
CellExtent extent_along(const CellMeasure &in_measure, int in_axis, int in_fallback_cap, bool in_expands) {
	CellExtent extent;
	extent.min_size = in_measure.min_size[in_axis];
	extent.desired_size = in_measure.desired_size[in_axis];
	extent.max_size = in_measure.max_size[in_axis] >= 0 ? in_measure.max_size[in_axis] : in_fallback_cap;
	extent.expands = in_expands;
	return extent;
}

int count_rows(int in_cell_count, int in_columns) {
	return (in_cell_count - 1) / in_columns + 1;
}

} //namespace grid_container_parts

// Sizes the columns, or the rows, of a grid along one axis.
//
// Every track starts at the size of its largest child. Tracks then grow
// toward their desired size while room is left. What remains is shared by
// the tracks that expand. A track that cannot take an equal share, or that
// would pass its maximum, is settled at that size and leaves the sharing.
class GridContainer::TrackAxis final {
	struct Track {
		int min_size = 0;
		int desired_size = 0;
		int max_size = 0;
		// Empty tracks have no child. They have no maximum, a minimum of 0
		// and always expand, so they take a share of the room.
		bool measured = false;
		bool expands = false;
		bool settled = false;
		int settled_size = 0;
	};

	LocalVector<Track> tracks;
	// The tracks that hold a child are the first used_count ones.
	int used_count;
	int expanding_count = 0;
	// The room the expanding tracks share, after the others took theirs.
	real_t expander_room = 0;
	int expand_size = 0;
	// The first extra_pixel_end tracks that expand get one pixel more, because
	// the room does not always divide evenly.
	int extra_pixel_end = 0;

	void raise_maximums_to_minimums();
	void grow_toward_desired(real_t in_room_after_minimums);
	void settle(int in_index, int in_size);
	int find_widest_when_cramped() const;
	int find_track_over_maximum() const;
	void settle_below_minimum();
	void settle_at_maximum();
	void share_the_rest();

public:
	TrackAxis(int in_track_count, int in_used_count);

	void include(int in_index, const grid_container_parts::CellExtent &in_extent);

	// Sizes every track. The space is the length of the container along the
	// axis, and the separation sits between two tracks that hold children.
	void solve(real_t in_space, int in_separation);

	int get_size(int in_index) const;
	// How far the next track starts after this one starts, without the
	// separation.
	int get_advance(int in_index) const;
};

GridContainer::TrackAxis::TrackAxis(int in_track_count, int in_used_count) :
		used_count(in_used_count) {
	tracks.resize(in_track_count);
	for (int i = in_used_count; i < in_track_count; i++) {
		tracks[i].expands = true;
	}
	expanding_count = in_track_count - in_used_count;
}

void GridContainer::TrackAxis::include(int in_index, const grid_container_parts::CellExtent &in_extent) {
	Track &track = tracks[in_index];
	if (track.measured) {
		track.min_size = MAX(track.min_size, in_extent.min_size);
		track.desired_size = MAX(track.desired_size, in_extent.desired_size);
		track.max_size = MAX(track.max_size, in_extent.max_size);
	} else {
		track.measured = true;
		track.min_size = in_extent.min_size;
		track.desired_size = in_extent.desired_size;
		track.max_size = in_extent.max_size;
	}
	if (in_extent.expands && !track.expands) {
		track.expands = true;
		expanding_count++;
	}
}

void GridContainer::TrackAxis::raise_maximums_to_minimums() {
	for (int i = 0; i < used_count; i++) {
		Track &track = tracks[i];
		track.max_size = MAX(track.max_size, track.min_size);
	}
}

// The room after every minimum is paid goes to the tracks that want more than
// their minimum, in proportion to how much more they want. No track grows past
// its desired size.
void GridContainer::TrackAxis::grow_toward_desired(real_t in_room_after_minimums) {
	int total_wanted = 0;
	for (int i = 0; i < used_count; i++) {
		total_wanted += MAX(tracks[i].desired_size - tracks[i].min_size, 0);
	}
	if (in_room_after_minimums <= 0 || total_wanted <= 0) {
		return;
	}

	const real_t share = MIN(real_t(in_room_after_minimums) / real_t(total_wanted), real_t(1));
	for (int i = 0; i < used_count; i++) {
		Track &track = tracks[i];
		const int wanted = track.desired_size - track.min_size;
		if (wanted <= 0) {
			continue;
		}
		const int growth = int(std::floor(wanted * share));
		track.min_size += growth;
		if (!track.expands) {
			expander_room -= growth;
		}
	}
}

void GridContainer::TrackAxis::settle(int in_index, int in_size) {
	Track &track = tracks[in_index];
	track.expands = false;
	track.settled = true;
	track.settled_size = in_size;
	expanding_count--;
	expander_room -= in_size;
}

// Answers -1 when every expanding track fits an equal share of the room.
// Otherwise it answers the widest one, which is the first to give up its share.
int GridContainer::TrackAxis::find_widest_when_cramped() const {
	const real_t equal_share = expander_room / expanding_count;
	int widest = -1;
	bool cramped = false;
	for (int i = 0; i < int(tracks.size()); i++) {
		const Track &track = tracks[i];
		if (!track.expands) {
			continue;
		}
		if (widest < 0 || track.min_size > tracks[widest].min_size) {
			widest = i;
		}
		if (equal_share < track.min_size) {
			cramped = true;
		}
	}
	return cramped ? widest : -1;
}

void GridContainer::TrackAxis::settle_below_minimum() {
	while (expanding_count > 0) {
		const int widest = find_widest_when_cramped();
		if (widest < 0) {
			return;
		}
		settle(widest, tracks[widest].min_size);
	}
}

// Answers the first expanding track whose maximum is below an equal share, or -1.
int GridContainer::TrackAxis::find_track_over_maximum() const {
	const real_t equal_share = expander_room / expanding_count;
	for (int i = 0; i < int(tracks.size()); i++) {
		const Track &track = tracks[i];
		if (track.expands && track.measured && equal_share > track.max_size) {
			return i;
		}
	}
	return -1;
}

void GridContainer::TrackAxis::settle_at_maximum() {
	while (expanding_count > 0) {
		const int capped = find_track_over_maximum();
		if (capped < 0) {
			return;
		}
		settle(capped, tracks[capped].max_size);
	}
}

void GridContainer::TrackAxis::share_the_rest() {
	if (expanding_count == 0) {
		return;
	}
	expand_size = int(expander_room / expanding_count);
	int extra_pixels = int(expander_room - expanding_count * expand_size);

	// The pixels that do not divide go to the first tracks that hold a child. A
	// negative count is not stopped here, so every such expanding track grows by one.
	for (int i = 0; i < used_count && extra_pixels != 0; i++) {
		if (tracks[i].expands) {
			extra_pixel_end = i + 1;
			extra_pixels--;
		}
	}
}

void GridContainer::TrackAxis::solve(real_t in_space, int in_separation) {
	raise_maximums_to_minimums();

	// Two measures of the room: what is left after every minimum, and what is
	// left for the expanding tracks after the fixed ones took their minimum.
	real_t room_after_minimums = in_space;
	expander_room = in_space;
	for (int i = 0; i < used_count; i++) {
		if (!tracks[i].expands) {
			expander_room -= tracks[i].min_size;
		}
		room_after_minimums -= tracks[i].min_size;
	}
	const int separation_total = in_separation * MAX(used_count - 1, 0);
	expander_room -= separation_total;
	room_after_minimums -= separation_total;

	grow_toward_desired(room_after_minimums);
	settle_below_minimum();
	settle_at_maximum();
	share_the_rest();
}

int GridContainer::TrackAxis::get_size(int in_index) const {
	const Track &track = tracks[in_index];
	if (track.expands) {
		return expand_size + (in_index < extra_pixel_end ? 1 : 0);
	}
	return track.settled ? track.settled_size : track.min_size;
}

// A settled track advances by its minimum and not by its settled size. This is
// how the layout has always behaved, and scenes lean on it.
int GridContainer::TrackAxis::get_advance(int in_index) const {
	const Track &track = tracks[in_index];
	if (track.expands) {
		return expand_size + (in_index < extra_pixel_end ? 1 : 0);
	}
	return track.min_size;
}

void GridContainer::measure_cells(const LocalVector<Control *> &in_cells, TrackAxis &in_columns, TrackAxis &in_rows) const {
	using namespace grid_container_parts;

	const Size2i box_size = Size2i(get_size());
	const Size2i box_max = Size2i(get_combined_maximum_size());
	const Size2i fallback_cap(
			box_max.width >= 0 ? box_max.width : box_size.width,
			box_max.height >= 0 ? box_max.height : box_size.height);

	for (int index = 0; index < int(in_cells.size()); index++) {
		const Control &cell = *in_cells[index];
		const CellMeasure measure = measure_cell(cell);
		const bool expands_x = cell.get_h_size_flags().has_flag(SIZE_EXPAND);
		const bool expands_y = cell.get_v_size_flags().has_flag(SIZE_EXPAND);
		in_columns.include(index % columns, extent_along(measure, Vector2::AXIS_X, fallback_cap.width, expands_x));
		in_rows.include(index / columns, extent_along(measure, Vector2::AXIS_Y, fallback_cap.height, expands_y));
	}
}

void GridContainer::place_cells(const LocalVector<Control *> &in_cells, const TrackAxis &in_columns, const TrackAxis &in_rows) {
	const bool rtl = is_layout_rtl();
	const int box_width = int(get_size().width);
	int column_offset = 0;
	int row_offset = 0;

	for (int index = 0; index < int(in_cells.size()); index++) {
		const int row = index / columns;
		const int column = index % columns;

		if (column == 0) {
			column_offset = rtl ? box_width : 0;
			if (row > 0) {
				row_offset += in_rows.get_advance(row - 1) + theme_cache.v_separation;
			}
		}

		const int width = in_columns.get_size(column);
		const int height = in_rows.get_size(row);
		const int left = rtl ? column_offset - width : column_offset;
		fit_child_in_rect(in_cells[index], Rect2(Point2(left, row_offset), Size2(width, height)));
		column_offset += (rtl ? -1 : 1) * (width + theme_cache.h_separation);
	}
}

void GridContainer::lay_out_children() {
	using namespace grid_container_parts;

	const LocalVector<Control *> cells = get_sortable_children();
	if (cells.is_empty()) {
		return;
	}

	const int cell_count = int(cells.size());
	const int used_columns = MIN(cell_count, columns);
	const int used_rows = count_rows(cell_count, columns);

	// Columns past the last child still take a share of the width, so the
	// column axis has all of them.
	TrackAxis column_axis(columns, used_columns);
	TrackAxis row_axis(used_rows, used_rows);
	measure_cells(cells, column_axis, row_axis);
	column_axis.solve(get_size().width, theme_cache.h_separation);
	row_axis.solve(get_size().height, theme_cache.v_separation);
	place_cells(cells, column_axis, row_axis);
}

void GridContainer::_notification(int in_what) {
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

void GridContainer::set_columns(int in_columns) {
	RETURN_IF(in_columns < 1);

	if (columns == in_columns) {
		return;
	}

	columns = in_columns;
	queue_sort();
	update_minimum_size();
}

void GridContainer::register_members() {
	// The order of these calls is the order of the methods in the API dump.
	ClassRegistry::bind_method(D_METHOD("set_columns", "columns"), &GridContainer::set_columns);
	ClassRegistry::bind_method(D_METHOD("get_columns"), &GridContainer::get_columns);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "columns", PROPERTY_HINT_RANGE, "1,1024,1"), "set_columns", "get_columns");

	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, GridContainer, h_separation);
	BIND_THEME_ITEM(Theme::DATA_TYPE_CONSTANT, GridContainer, v_separation);
}

// A column is as wide as its widest child claims, and a row as tall as its
// tallest. A child that maximizes along an axis claims its custom maximum.
Size2 GridContainer::measure_children(Size2 (Control::*in_measure)() const) const {
	using namespace grid_container_parts;

	const LocalVector<Control *> cells = get_sortable_children(SortableVisibilityMode::VISIBLE);
	if (cells.is_empty()) {
		return Size2();
	}

	const int cell_count = int(cells.size());
	const int used_columns = MIN(cell_count, columns);
	const int used_rows = count_rows(cell_count, columns);
	LocalVector<int> column_widths;
	LocalVector<int> row_heights;
	column_widths.resize_initialized(used_columns);
	row_heights.resize_initialized(used_rows);

	for (int index = 0; index < cell_count; index++) {
		const Control &cell = *cells[index];
		const Size2 measured = (cell.*in_measure)();
		const real_t width = get_claimed_extent(cell, measured, Vector2::AXIS_X);
		const real_t height = get_claimed_extent(cell, measured, Vector2::AXIS_Y);
		const int column = index % columns;
		const int row = index / columns;

		// The first child of a track sets its size and the others can only raise it.
		column_widths[column] = row == 0 ? int(width) : int(MAX(column_widths[column], width));
		row_heights[row] = column == 0 ? int(height) : int(MAX(row_heights[row], height));
	}

	Size2 size;
	for (const int width : column_widths) {
		size.width += width;
	}
	for (const int height : row_heights) {
		size.height += height;
	}
	size.width += theme_cache.h_separation * (used_columns - 1);
	size.height += theme_cache.v_separation * (used_rows - 1);
	return size;
}

Size2 GridContainer::get_minimum_size() const {
	return measure_children(&Control::get_bound_minimum_size);
}

Size2 GridContainer::get_desired_size() const {
	return measure_children(&Control::get_bound_desired_size);
}
