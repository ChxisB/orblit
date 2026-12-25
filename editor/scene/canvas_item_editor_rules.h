/**************************************************************************/
/*  canvas_item_editor_rules.h                                            */

#pragma once

#include "scene/debugger/canvas_item_manipulator.h"
#include "scene/stage/canvas_item.h"

// Geometry and drag rules of the 2D editor that need no widgets.
namespace CanvasItemEditorRules {

// Spacing between ruler labels, in scene units, that stays readable at this zoom.
[[nodiscard]] real_t ruler_base_step(real_t in_zoom, real_t in_tick_scale);

// Where a text label sits relative to the point it describes.
[[nodiscard]] Vector2 label_offset_for_side(Side in_side, const Size2 &in_text_size);

// Every nth grid line is drawn stronger. A step of one or less turns that off.
[[nodiscard]] bool is_primary_grid_line(int in_cell, int in_primary_step);

// Where the infinite line through two view points crosses the view border, in the order
// left, top, right, bottom. A vertical or horizontal line gives its two ends.
[[nodiscard]] Vector<Point2> line_through_view(const Point2 &in_from, const Point2 &in_to, const Size2 &in_view_size);

// Corner of the anchor rectangle being dragged: 0 top left, 1 top right, 2 bottom right, 3 bottom left.
// Returns -1 when no anchor is dragged.
[[nodiscard]] int dragged_anchor_corner(CanvasItemManipulator::DragType in_drag);

// The box an anchor handle covers. All four corners use the same box above and left of the anchor
// point, and differ only in how the texture is mirrored. A right-to-left layout swaps the mirroring.
[[nodiscard]] Rect2 anchor_handle_rect(int in_corner, bool in_rtl, const Point2 &in_anchor, const Size2 &in_size);

// True while a drag changes the edge on this side of a control.
[[nodiscard]] bool drag_changes_side(CanvasItemManipulator::DragType in_drag, Side in_side);

// True while a drag moves or resizes the item, so its old outline is worth showing.
[[nodiscard]] bool drag_moves_or_resizes(CanvasItemManipulator::DragType in_drag);

// Same as above, plus rotation.
[[nodiscard]] bool drag_moves_resizes_or_rotates(CanvasItemManipulator::DragType in_drag);

// The two arcs that mark the angles of the measuring triangle. The first sits at the start point.
struct AngleArcs {
	real_t first_start = 0;
	real_t first_end = 0;
	real_t first_radius = 0;
	real_t second_start = 0;
	real_t second_end = 0;
	real_t second_radius = 0;
};

[[nodiscard]] AngleArcs angle_arcs(const Vector2 &in_end_to_begin, real_t in_horizontal_angle, real_t in_ruler_length);

// Kinds of resource a file drop can hold. A drop may mix them.
enum DropKind : int {
	DROP_SCENE = 1 << 0,
	DROP_TEXTURE = 1 << 1,
	DROP_AUDIO = 1 << 2,
	DROP_MESH = 1 << 3,
	DROP_SCRIPT = 1 << 4,
};

// Which heading the drop hint shows. The first kind in this order wins.
enum class DropHeading {
	MULTIPLE,
	SCENE,
	AUDIO,
	TEXTURE,
	MESH,
	SCRIPT,
	NONE,
};

[[nodiscard]] DropHeading drop_heading(int in_kinds, int in_file_count);

// Stores a sample in a ring buffer and returns the mean of the whole buffer.
[[nodiscard]] double push_and_average(double *io_history, int in_count, int &io_index, double in_sample);

// One axis of the scrollable canvas.
struct ScrollAxis {
	real_t area_start = 0;
	real_t area_size = 0;
	real_t view_size = 0;
	real_t view_offset = 0;
	real_t page = 0;
};

struct ScrollRange {
	bool needed = false;
	real_t min = 0;
	real_t max = 0;
	real_t page = 0;
};

// The bar is needed only when the canvas is larger than the zoomed view. The range always
// holds the current offset, so the handle never jumps when the view is outside the canvas.
[[nodiscard]] ScrollRange scroll_range(const ScrollAxis &in_axis, real_t in_zoom);

// Which animation tracks get a key after a drag ends.
struct KeyChannels {
	bool location = false;
	bool rotation = false;
	bool scale = false;

	[[nodiscard]] bool any() const { return location || rotation || scale; }
};

[[nodiscard]] KeyChannels key_channels_for_drag(CanvasItemManipulator::DragType in_drag);

// The keyable properties that differ from a saved edit state. A scale drag and a resize
// drag share a drag type on a control, so only the values can tell them apart.
[[nodiscard]] Vector<StringName> keyable_changes(CanvasItem *in_item, const Dictionary &in_before);

// The zoom that fits a rectangle into the view with a small margin.
[[nodiscard]] real_t zoom_to_frame(const Size2 &in_view_size, const Size2 &in_rect_size);

// At a whole zoom factor the view offset snaps to screen pixels, so thin lines stay sharp.
// Other zooms cannot line up all pixels, and snapping would only make the view jitter.
[[nodiscard]] Vector2 pixel_aligned_offset(const Vector2 &in_offset, real_t in_zoom);

// Lock and group marks of one selected canvas item.
struct ItemMarks {
	bool locked = false;
	bool grouped = false;
};

struct LockSummary {
	bool has_item = false;
	bool all_locked = false;
	bool all_grouped = false;
};

[[nodiscard]] LockSummary summarize_lock_state(const Vector<ItemMarks> &in_items);

} // namespace CanvasItemEditorRules
