/**************************************************************************/
/*  sprite_frames_editor_sheet_rules.cpp                                  */

#include "sprite_frames_editor_sheet_rules.h"

#include "core/containers/pair.h"
#include "core/math/math_funcs.h"

namespace SpriteSheetRules {

namespace {

// Each group of four orders runs plain, second direction reversed, first direction reversed, both reversed.
// Rows name the horizontal direction first. Columns name the vertical one first.
struct Walk {
	bool by_row;
	bool flip_x;
	bool flip_y;
};

Walk walk_of(FrameOrder order) {
	const int slot = (int(order) - 1) % 4;
	const bool by_row = order <= FrameOrder::ROW_RIGHT_LEFT_BOTTOM_TOP;
	const bool flip_first = slot >= 2;
	const bool flip_second = slot % 2 == 1;
	return { by_row, by_row ? flip_first : flip_second, by_row ? flip_second : flip_first };
}

// Squared distance below which two colors count as the same background. Found by trial.
constexpr float BACKGROUND_TOLERANCE = 0.04f;

int count_bands(const Ref<Image> &image, const Color &background, bool by_column) {
	const Size2i size = image->get_size();
	const int lines = by_column ? size.x : size.y;
	const int length = by_column ? size.y : size.x;

	int bands = 0;
	bool previous_blank = true;
	for (int line = 0; line < lines; line++) {
		bool blank = true;
		for (int step = 0; step < length && blank; step++) {
			const Color pixel = by_column ? image->get_pixel(line, step) : image->get_pixel(step, line);
			blank = matches_background(background, pixel);
		}
		if (previous_blank && !blank) {
			bands++;
		}
		previous_blank = blank;
	}
	return bands;
}

} // namespace

int Grid::cell_at(const Point2 &texture_point) const {
	const Size2i stride = frame_size + separation;
	// Rounding down keeps a point just before the offset outside the grid.
	const Point2i local = (texture_point - Vector2(offset)).floor();
	if (local.x < 0 || local.y < 0) {
		return -1;
	}
	if (local.x % stride.x >= frame_size.x || local.y % stride.y >= frame_size.y) {
		return -1;
	}

	const Point2i cell = local / stride;
	if (cell.x >= count.x || cell.y >= count.y) {
		return -1;
	}
	return count.x * cell.y + cell.x;
}

Rect2 Grid::region_of(int index) const {
	const Point2 cell(index % count.x, index / count.x);
	return Rect2(Vector2(offset) + cell * Vector2(frame_size + separation), frame_size);
}

int sort_key(FrameOrder order, int index, int selection_order, const Size2i &count) {
	if (order == FrameOrder::AS_SELECTED || order > FrameOrder::COLUMN_BOTTOM_TOP_RIGHT_LEFT) {
		return selection_order;
	}

	const Walk walk = walk_of(order);
	const int column = walk.flip_x ? count.x - 1 - index % count.x : index % count.x;
	const int row = walk.flip_y ? count.y - 1 - index / count.x : index / count.x;
	return walk.by_row ? count.x * row + column : row + count.y * column;
}

void FrameSelection::flip(int index) {
	if (picked_order.erase(index)) {
		if (picked_order.is_empty()) {
			issued = 0;
		}
	} else {
		picked_order.insert(index, issued++);
	}
	ranked_stale = true;
}

void FrameSelection::remember(int index) {
	last = index;
	ranked_stale = true;
}

void FrameSelection::pick(int index) {
	// A frame flips once per mouse hold. Without this a drag would flicker it on and off.
	held.insert(index);
	flip(index);
}

bool FrameSelection::pick_unheld(int index) {
	if (held.has(index)) {
		return false;
	}
	pick(index);
	return true;
}

void FrameSelection::pick_range(int to, bool erase) {
	const int span = Math::abs(to - last);
	const int direction = SIGN(to - last);
	for (int step = 0; step <= span; step++) {
		const int index = last + step * direction;
		held.insert(index);
		if (erase) {
			picked_order.erase(index);
		} else if (!picked_order.has(index)) {
			picked_order.insert(index, issued++);
		}
	}
	if (picked_order.is_empty()) {
		issued = 0;
	}
	ranked_stale = true;
}

void FrameSelection::pick_all(int total) {
	for (int index = 0; index < total; index++) {
		if (!picked_order.has(index)) {
			picked_order.insert(index, issued++);
			ranked_stale = true;
		}
	}
}

void FrameSelection::release_hold() {
	held.clear();
}

void FrameSelection::clear() {
	picked_order.clear();
	issued = 0;
	ranked_stale = true;
}

void FrameSelection::reset() {
	clear();
	last = -1;
}

const Vector<int> &FrameSelection::ordered(FrameOrder order, const Size2i &count) {
	if (!ranked_stale) {
		return ranked;
	}
	ranked_stale = false;
	ranked.clear();
	if (picked_order.is_empty()) {
		return ranked;
	}

	Vector<Pair<int, int>> keyed;
	for (const KeyValue<int, int> &entry : picked_order) {
		keyed.push_back(Pair<int, int>(sort_key(order, entry.key, entry.value, count), entry.key));
	}
	keyed.sort_custom<PairSort<int, int>>();
	for (const Pair<int, int> &item : keyed) {
		ranked.push_back(item.second);
	}
	return ranked;
}

Size2i offset_limit(const Size2i &texture_size, const Size2i &extent) {
	return texture_size - extent;
}

Size2i separation_limit_for_size(const Size2i &area, const Size2i &frame_size) {
	return area - frame_size * 2;
}

Size2i separation_limit_for_count(const Size2i &area, const Size2i &count) {
	const Size2i gaps = count - Size2i(1, 1);
	const int x = gaps.x == 0 ? area.x : (area.x - count.x) / gaps.x;
	const int y = gaps.y == 0 ? area.y : (area.y - count.y) / gaps.y;
	return Size2i(x, y);
}

Size2i count_for_size(const Size2i &area, const Size2i &frame_size, const Size2i &separation) {
	return (area + separation) / (frame_size + separation);
}

Size2i size_for_count(const Size2i &area, const Size2i &count, const Size2i &separation) {
	const Size2i gaps = count - Size2i(1, 1);
	return (area - separation * gaps) / count;
}

bool matches_background(const Color &background, const Color &pixel) {
	if ((background.a == 0 && pixel.a == 0) || background.is_equal_approx(pixel)) {
		return true;
	}

	const Color delta = background - pixel;
	return delta.r * delta.r + delta.g * delta.g + delta.b * delta.b + delta.a * delta.a < BACKGROUND_TOLERANCE;
}

Size2i estimate_frame_counts(const Ref<Image> &image) {
	const Color background = image->get_pixel(0, 0);
	const Size2i counts(count_bands(image, background, true), count_bands(image, background, false));
	if (counts == Size2i(0, 0) || counts == Size2i(1, 1)) {
		return Size2i(4, 4);
	}
	return counts;
}

float fit_zoom(const Size2 &area, const Size2 &texture_size) {
	const float margin_ratio = 0.1f;
	const float margin_cap = 64.0f;
	const Size2 margin = (margin_ratio * area).minf(margin_cap);
	const Vector2 ratio = (area - margin) / texture_size;
	const float fit = MIN(ratio.x, ratio.y);

	if (fit > 1.0f) {
		return Math::floor(fit);
	}
	if (Math::is_zero_approx(fit)) {
		return fit;
	}
	return 1.0f / Math::ceil(1.0f / fit);
}

double displayed_percent(float zoom, float editor_scale) {
	const float percent = (zoom / MAX(1.0f, editor_scale)) * 100;
	if (zoom >= 10) {
		return Math::round(percent);
	}
	return Math::snapped(percent, (zoom >= 0.1) ? 0.1 : 0.01);
}

} // namespace SpriteSheetRules
