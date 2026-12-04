/**************************************************************************/
/*  sprite_frames_editor_sheet_rules.h                                    */

#pragma once

#include "core/containers/hash_map.h"
#include "core/containers/hash_set.h"
#include "core/containers/vector.h"
#include "core/io/image.h"
#include "core/math/color.h"
#include "core/math/rect2.h"
#include "core/math/vector2i.h"

// Rules of the sprite sheet dialog that need no widgets.
namespace SpriteSheetRules {

// The numbers are the item ids of the order drop-down, so they must keep their values.
enum class FrameOrder : int {
	AS_SELECTED = 0,
	ROW_LEFT_RIGHT_TOP_BOTTOM,
	ROW_LEFT_RIGHT_BOTTOM_TOP,
	ROW_RIGHT_LEFT_TOP_BOTTOM,
	ROW_RIGHT_LEFT_BOTTOM_TOP,
	COLUMN_TOP_BOTTOM_LEFT_RIGHT,
	COLUMN_TOP_BOTTOM_RIGHT_LEFT,
	COLUMN_BOTTOM_TOP_LEFT_RIGHT,
	COLUMN_BOTTOM_TOP_RIGHT_LEFT,
};

struct Grid {
	Size2i count;
	Size2i frame_size;
	Size2i offset;
	Size2i separation;

	// Takes a point in texture pixels. Gives -1 outside the grid and in the gaps between frames.
	[[nodiscard]] int cell_at(const Point2 &texture_point) const;
	[[nodiscard]] Rect2 region_of(int index) const;
};

// Position of a frame in the output when frames are sorted by `order`.
[[nodiscard]] int sort_key(FrameOrder order, int index, int selection_order, const Size2i &count);

// Frames picked in the dialog, remembered in the order they were picked.
class FrameSelection {
	HashMap<int, int> picked_order;
	HashSet<int> held;
	Vector<int> ranked;
	int issued = 0;
	int last = 0;
	bool ranked_stale = false;

	void flip(int index);

public:
	[[nodiscard]] bool is_empty() const { return picked_order.is_empty(); }
	[[nodiscard]] int size() const { return picked_order.size(); }
	[[nodiscard]] bool has(int index) const { return picked_order.has(index); }
	[[nodiscard]] int last_index() const { return last; }

	void remember(int index);
	void pick(int index);
	[[nodiscard]] bool pick_unheld(int index);
	void pick_range(int to, bool erase);
	void pick_all(int total);
	void release_hold();
	void invalidate_order() { ranked_stale = true; }
	void clear();
	void reset();

	// Indices of the picked frames in output order.
	[[nodiscard]] const Vector<int> &ordered(FrameOrder order, const Size2i &count);
};

// Limits and derived values that follow a change of the sheet settings.
[[nodiscard]] Size2i offset_limit(const Size2i &texture_size, const Size2i &extent);
[[nodiscard]] Size2i separation_limit_for_size(const Size2i &area, const Size2i &frame_size);
[[nodiscard]] Size2i separation_limit_for_count(const Size2i &area, const Size2i &count);
[[nodiscard]] Size2i count_for_size(const Size2i &area, const Size2i &frame_size, const Size2i &separation);
[[nodiscard]] Size2i size_for_count(const Size2i &area, const Size2i &count, const Size2i &separation);

[[nodiscard]] bool matches_background(const Color &background, const Color &pixel);
// Guesses the number of columns and rows from the bands of content in the image.
[[nodiscard]] Size2i estimate_frame_counts(const Ref<Image> &image);

// Zoom that fits a texture into an area, snapped so pixels stay crisp.
[[nodiscard]] float fit_zoom(const Size2 &area, const Size2 &texture_size);
// Zoom shown to the user, relative to the editor scale.
[[nodiscard]] double displayed_percent(float zoom, float editor_scale);

} // namespace SpriteSheetRules
