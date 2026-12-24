/**************************************************************************/
/*  polygon_edit_rules.h                                                  */

#pragma once

#include "core/containers/vector.h"
#include "core/math/color.h"
#include "core/math/transform_planar.h"
#include "core/string/entity_path.h"
#include "core/variant/array.h"

// The rules of the polygon editor that need no editor around them: snapping, hit tests,
// vertex insert and removal, the point transforms and the bone weight brush.
// Positions on the canvas are in pixels. Polygon positions are in polygon space.
namespace PolygonEditRules {

// How the canvas shows the polygon: the scrolled offset and the zoom.
struct CanvasView {
	Vector2 offset;
	real_t zoom = 1.0;

	// Polygon space to canvas pixels.
	[[nodiscard]] Transform2D get_transform() const;
};

struct SnapGrid {
	bool enabled = false;
	Vector2 offset;
	Vector2 step;
};

// Pixels around a point in which the pointer counts as being on it, before the zoom.
constexpr real_t HANDLE_RADIUS = 8;

// Snaps a canvas position to the grid. The grid scrolls and zooms with the canvas.
[[nodiscard]] Vector2 snap_point(Vector2 in_target, const SnapGrid &in_grid, const CanvasView &in_view);

// The point nearest to `in_position` that lies within `in_grab_radius`, or -1.
// Points are tried from the last one down to `in_lowest`. The search ends early at a point
// that is within HANDLE_RADIUS pixels, because no other point can be closer in practice.
[[nodiscard]] int find_grab_point(const Vector<Vector2> &in_points, const Transform2D &in_xform, Vector2 in_position, real_t in_grab_radius, int in_lowest = 0);

// True when `in_position` is on the handle of `in_point` at this zoom. Both are in polygon space.
[[nodiscard]] bool is_on_handle(Vector2 in_position, Vector2 in_point, real_t in_zoom);

// The last point whose handle holds `in_position`, or -1. The position is in polygon space.
[[nodiscard]] int find_hovered_point(const Vector<Vector2> &in_points, Vector2 in_position, real_t in_zoom);

// The polygons and the colors that belong to the vertices of one polygon editing session.
struct VertexData {
	Vector<Vector2> polygon;
	Vector<Vector2> uv;
	Vector<Color> colors;
};

// Adds a vertex at the end. The UV and the colors only grow when they are in use.
void append_vertex(VertexData &io_data, Vector2 in_position);

// Removes the vertex at `in_index`. The UV and the colors only shrink when they are in use.
void remove_vertex(VertexData &io_data, int in_index);

// The custom polygons after a vertex was removed: a polygon that used it is dropped,
// and the indices behind it move down by one. The input array is not changed.
[[nodiscard]] Array get_polygons_without_vertex(const Array &in_polygons, int in_removed);

// The index of the last custom polygon that holds the canvas position, or -1.
// Indices that point outside of the points count as the origin.
[[nodiscard]] int find_polygon_at(const Array &in_polygons, const Vector<Vector2> &in_points, const Transform2D &in_xform, Vector2 in_position);

[[nodiscard]] Vector2 get_center(const Vector<Vector2> &in_points);

// The center of the area that the polygons cover. Each convex part counts by its area,
// and without any area the origin comes back.
[[nodiscard]] Vector2 get_area_center(const Vector<Vector<Vector2>> &in_polygons);

// `in_position` on the horizontal or the vertical line through `in_anchor`, whichever is closer.
[[nodiscard]] Vector2 lock_to_axis(Vector2 in_position, Vector2 in_anchor);

[[nodiscard]] Vector<Vector2> move_points(const Vector<Vector2> &in_points, Vector2 in_delta);
[[nodiscard]] Vector<Vector2> rotate_points(const Vector<Vector2> &in_points, Vector2 in_center, real_t in_angle);
[[nodiscard]] Vector<Vector2> scale_points(const Vector<Vector2> &in_points, Vector2 in_center, real_t in_scale);

// The angle of a drag around a center, all in canvas pixels.
[[nodiscard]] real_t get_drag_angle(Vector2 in_from, Vector2 in_to, Vector2 in_center);

// The scale of a drag around a center, all in canvas pixels. A drag that starts within 2 pixels
// of the center has no scale, so false comes back.
[[nodiscard]] bool get_drag_scale(Vector2 in_from, Vector2 in_to, Vector2 in_center, real_t &out_scale);

// The weights of a bone after the brush touched the points under it.
// Points outside the radius keep the weight of `io_weights`, points inside get the weight of
// `in_start` plus `in_amount`, limited to 0 and 1. The three arrays must have the same size.
void paint_weights(Vector<float> &io_weights, const Vector<float> &in_start, const Vector<Vector2> &in_points, const Transform2D &in_xform, Vector2 in_brush, real_t in_radius, real_t in_amount);

// The weights a bone gets when the bones are synced. The last earlier entry for the same path
// with `in_count` weights wins. Without one the weights are all zero.
// `in_previous` holds a path and a weight array for each bone.
[[nodiscard]] Vector<float> get_synced_weights(const Array &in_previous, const EntityPath &in_path, int in_count);

struct ContentBounds {
	Vector2 min;
	Vector2 max;
};

// The area that the canvas can scroll over: the texture and the points, both from the origin.
[[nodiscard]] ContentBounds get_content_bounds(Vector2 in_texture_size, const Vector<Vector2> &in_points);

// The zoom at which a texture fills a canvas with a margin on every side.
[[nodiscard]] real_t get_fit_zoom(Vector2 in_canvas_size, Vector2 in_texture_size, real_t in_margin);

} //namespace PolygonEditRules
