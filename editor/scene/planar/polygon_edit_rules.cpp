/**************************************************************************/
/*  polygon_edit_rules.cpp                                                */

#include "polygon_edit_rules.h"

#include "core/math/geometry_planar.h"
#include "core/variant/variant.h"

namespace PolygonEditRules {

Transform2D CanvasView::get_transform() const {
	Transform2D xform;
	xform.columns[2] = -offset * zoom;
	xform.scale_basis(Vector2(zoom, zoom));
	return xform;
}

Vector2 snap_point(Vector2 in_target, const SnapGrid &in_grid, const CanvasView &in_view) {
	if (!in_grid.enabled) {
		return in_target;
	}
	const real_t zoom = in_view.zoom;
	return Vector2(
			Math::snap_scalar((in_grid.offset.x - in_view.offset.x) * zoom, in_grid.step.x * zoom, in_target.x),
			Math::snap_scalar((in_grid.offset.y - in_view.offset.y) * zoom, in_grid.step.y * zoom, in_target.y));
}

int find_grab_point(const Vector<Vector2> &in_points, const Transform2D &in_xform, Vector2 in_position, real_t in_grab_radius, int in_lowest) {
	int closest = -1;
	real_t closest_dist = Math::INF;
	for (int i = in_points.size() - 1; i >= in_lowest && closest_dist >= HANDLE_RADIUS; i--) {
		const real_t dist = in_xform.xform(in_points[i]).distance_to(in_position);
		if (dist < in_grab_radius && dist < closest_dist) {
			closest = i;
			closest_dist = dist;
		}
	}
	return closest;
}

bool is_on_handle(Vector2 in_position, Vector2 in_point, real_t in_zoom) {
	return in_position.distance_to(in_point) < (HANDLE_RADIUS / in_zoom);
}

int find_hovered_point(const Vector<Vector2> &in_points, Vector2 in_position, real_t in_zoom) {
	int i = in_points.size() - 1;
	while (i >= 0 && !is_on_handle(in_position, in_points[i], in_zoom)) {
		i--;
	}
	return i;
}

void append_vertex(VertexData &io_data, Vector2 in_position) {
	io_data.polygon.push_back(in_position);
	if (!io_data.uv.is_empty()) {
		io_data.uv.push_back(in_position);
	}
	if (!io_data.colors.is_empty()) {
		io_data.colors.push_back(Color(1, 1, 1));
	}
}

void remove_vertex(VertexData &io_data, int in_index) {
	io_data.polygon.remove_at(in_index);
	if (!io_data.uv.is_empty()) {
		io_data.uv.remove_at(in_index);
	}
	if (!io_data.colors.is_empty()) {
		io_data.colors.remove_at(in_index);
	}
}

Array get_polygons_without_vertex(const Array &in_polygons, int in_removed) {
	Array polygons = in_polygons.duplicate();
	for (int i = polygons.size() - 1; i >= 0; --i) {
		Vector<int> indices = polygons[i];
		bool uses_removed = false;
		bool shifted = false;
		for (int j = 0; j < indices.size(); ++j) {
			if (indices[j] == in_removed) {
				uses_removed = true;
				break;
			}
			if (indices[j] > in_removed) {
				indices.set(j, indices[j] - 1);
				shifted = true;
			}
		}

		if (uses_removed) {
			polygons.remove_at(i);
		} else if (shifted) {
			polygons[i] = indices;
		}
	}
	return polygons;
}

int find_polygon_at(const Array &in_polygons, const Vector<Vector2> &in_points, const Transform2D &in_xform, Vector2 in_position) {
	for (int i = in_polygons.size() - 1; i >= 0; i--) {
		const Vector<int> indices = in_polygons[i];
		Vector<Vector2> outline;
		outline.resize(indices.size());
		for (int j = 0; j < outline.size(); j++) {
			if (indices[j] >= 0 && indices[j] < in_points.size()) {
				outline.write[j] = in_xform.xform(in_points[indices[j]]);
			}
		}
		if (Geometry2D::is_point_in_polygon(in_position, outline)) {
			return i;
		}
	}
	return -1;
}

Vector2 get_center(const Vector<Vector2> &in_points) {
	Vector2 sum;
	for (const Vector2 &point : in_points) {
		sum += point;
	}
	return sum / in_points.size();
}

// Running totals of the parts, in double so that many small parts do not drift.
struct AreaCenterSum {
	double x = 0.0;
	double y = 0.0;
	double area = 0.0;

	void add_convex_part(const Vector<Vector2> &in_part) {
		double twice_area = 0.0;
		double center_x = 0.0;
		double center_y = 0.0;
		for (int i = 0; i < in_part.size(); i++) {
			const Vector2 from = in_part[i];
			const Vector2 to = in_part[(i + 1) % in_part.size()];
			const real_t cross = from.x * to.y - to.x * from.y;
			twice_area += cross;
			center_x += (from.x + to.x) * cross;
			center_y += (from.y + to.y) * cross;
		}
		if (Math::is_zero_approx(twice_area)) {
			return;
		}
		const double part_area = Math::abs(twice_area) / 2.0;
		x += center_x / (twice_area * 3) * part_area;
		y += center_y / (twice_area * 3) * part_area;
		area += part_area;
	}
};

Vector2 get_area_center(const Vector<Vector<Vector2>> &in_polygons) {
	AreaCenterSum sum;
	for (const Vector<Vector2> &polygon : in_polygons) {
		for (const Vector<Vector2> &part : Geometry2D::decompose_polygon_in_convex(polygon)) {
			sum.add_convex_part(part);
		}
	}
	if (sum.area == 0.0) {
		return Vector2();
	}
	return Vector2(sum.x / sum.area, sum.y / sum.area);
}

Vector2 lock_to_axis(Vector2 in_position, Vector2 in_anchor) {
	if (Math::abs(in_position.x - in_anchor.x) > Math::abs(in_position.y - in_anchor.y)) {
		return Vector2(in_position.x, in_anchor.y);
	}
	return Vector2(in_anchor.x, in_position.y);
}

Vector<Vector2> move_points(const Vector<Vector2> &in_points, Vector2 in_delta) {
	Vector<Vector2> moved = in_points;
	for (int i = 0; i < moved.size(); i++) {
		moved.set(i, moved[i] + in_delta);
	}
	return moved;
}

Vector<Vector2> rotate_points(const Vector<Vector2> &in_points, Vector2 in_center, real_t in_angle) {
	Vector<Vector2> rotated = in_points;
	for (int i = 0; i < rotated.size(); i++) {
		rotated.set(i, in_center + (in_points[i] - in_center).rotated(in_angle));
	}
	return rotated;
}

Vector<Vector2> scale_points(const Vector<Vector2> &in_points, Vector2 in_center, real_t in_scale) {
	Vector<Vector2> scaled = in_points;
	for (int i = 0; i < scaled.size(); i++) {
		scaled.set(i, in_center + (in_points[i] - in_center) * in_scale);
	}
	return scaled;
}

real_t get_drag_angle(Vector2 in_from, Vector2 in_to, Vector2 in_center) {
	return (in_from - in_center).normalized().angle_to((in_to - in_center).normalized());
}

bool get_drag_scale(Vector2 in_from, Vector2 in_to, Vector2 in_center, real_t &out_scale) {
	const real_t from_dist = in_from.distance_to(in_center);
	if (from_dist < 2) {
		return false;
	}
	out_scale = in_to.distance_to(in_center) / from_dist;
	return true;
}

void paint_weights(Vector<float> &io_weights, const Vector<float> &in_start, const Vector<Vector2> &in_points, const Transform2D &in_xform, Vector2 in_brush, real_t in_radius, real_t in_amount) {
	float *weights = io_weights.ptrw();
	const float *start = in_start.ptr();
	const Vector2 *points = in_points.ptr();
	for (int i = 0; i < io_weights.size(); i++) {
		if (in_xform.xform(points[i]).distance_to(in_brush) < in_radius) {
			weights[i] = CLAMP(start[i] + in_amount, 0, 1);
		}
	}
}

Vector<float> get_synced_weights(const Array &in_previous, const EntityPath &in_path, int in_count) {
	Vector<float> weights;
	for (int i = 0; i + 1 < in_previous.size(); i += 2) {
		const EntityPath path = in_previous[i];
		const Vector<float> candidate = in_previous[i + 1];
		if (path == in_path && candidate.size() == in_count) {
			weights = candidate;
		}
	}
	if (weights.is_empty()) {
		weights.resize(in_count);
		weights.fill(0.0);
	}
	return weights;
}

ContentBounds get_content_bounds(Vector2 in_texture_size, const Vector<Vector2> &in_points) {
	ContentBounds bounds;
	bounds.max = in_texture_size;
	for (const Vector2 &point : in_points) {
		bounds.min = bounds.min.min(point);
		bounds.max = bounds.max.max(point);
	}
	return bounds;
}

real_t get_fit_zoom(Vector2 in_canvas_size, Vector2 in_texture_size, real_t in_margin) {
	const Vector2 factor = (in_canvas_size - Vector2(1, 1) * in_margin) / in_texture_size;
	return MIN(factor.x, factor.y);
}

} //namespace PolygonEditRules
