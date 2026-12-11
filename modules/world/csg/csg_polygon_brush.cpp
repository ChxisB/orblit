/**************************************************************************/
/*  csg_polygon_brush.cpp                                                 */

#include "csg_face_list.h"
#include "csg_shape.h"

#include "core/math/geometry_planar.h"
#include "core/object/callable_mp.h"

namespace csg_polygon_detail {

// The shape to extrude, wound clockwise, with the triangles that fill it.
struct Outline {
	Vector<Point2> points;
	Vector<int> triangles;
	Rect2 bounds;
};

// False, with an error, when the polygon crosses itself.
bool try_make_outline(const Vector<Vector2> &in_polygon, Outline &out_outline) {
	if (in_polygon.size() < 3) {
		return false;
	}
	out_outline.points = in_polygon;
	if (Triangulate::get_area(out_outline.points) > 0) {
		out_outline.points.reverse();
	}
	out_outline.triangles = Geometry2D::triangulate_polygon(out_outline.points);
	RETURN_VALUE_IF_MSG(out_outline.triangles.size() < 3, false, "Failed to triangulate CSGPolygon. Make sure the polygon doesn't have any intersecting edges.");

	out_outline.bounds = Rect2(out_outline.points[0], Vector2());
	for (const Point2 &point : out_outline.points) {
		out_outline.bounds.expand_to(point);
	}
	return true;
}

// How far the shape is swept.
struct SweepSize {
	int extrusions = 0;
	// A closed loop has no flat end faces.
	bool has_ends = false;
	real_t curve_length = 1.0;
};

SweepSize measure_sweep(const CSGPolygon3D &in_shape, const Ref<Curve3D> &in_curve) {
	SweepSize size;
	switch (in_shape.get_mode()) {
		case CSGPolygon3D::MODE_DEPTH:
			size.extrusions = 1;
			size.has_ends = true;
			break;
		case CSGPolygon3D::MODE_SPIN:
			size.extrusions = in_shape.get_spin_sides();
			size.has_ends = in_shape.get_spin_degrees() < 360;
			break;
		case CSGPolygon3D::MODE_PATH:
			size.curve_length = in_curve->get_baked_length();
			if (in_shape.get_path_interval_type() == CSGPolygon3D::PATH_INTERVAL_DISTANCE) {
				size.extrusions = MAX(1, Math::ceil(size.curve_length / in_shape.get_path_interval())) + 1;
			} else {
				size.extrusions = Math::ceil(1.0 * in_curve->get_point_count() / in_shape.get_path_interval());
			}
			if (!in_shape.is_path_joined()) {
				size.has_ends = true;
				size.extrusions -= 1;
			}
			break;
	}
	return size;
}

// Where one extrusion along a path ends.
struct Placement {
	Transform3D frame;
	// The straight direction from its start to its end.
	Vector3 travel;
};

// Offsets along the curve: the place of a frame, and two that aim it.
struct PathStep {
	double at = 0;
	double behind = 0;
	double ahead = 0;
};

// Places the shape along a path.
struct PathSweep {
	Ref<Curve3D> curve;
	Transform3D base;
	CSGPolygon3D::PathRotation rotation = CSGPolygon3D::PATH_ROTATION_POLYGON;
	bool is_accurate = false;
	bool is_joined = false;
	int extrusions = 0;
	// Length of curve covered by one extrusion.
	double length = 0;

	[[nodiscard]] Transform3D frame(const Transform3D &in_sample, const PathStep &in_step) const {
		Vector3 direction(0, 0, -1);
		Vector3 up(0, 1, 0);
		if (rotation != CSGPolygon3D::PATH_ROTATION_POLYGON) {
			if (is_accurate) {
				direction = in_sample.basis.xform(Vector3(0, 0, -1));
			} else {
				direction = curve->sample_baked(in_step.ahead) - curve->sample_baked(in_step.behind);
			}
			if (rotation == CSGPolygon3D::PATH_ROTATION_PATH_FOLLOW) {
				up = curve->sample_baked_up_vector(in_step.at, true);
			}
		}
		return base.translated_local(in_sample.origin) * Transform3D().looking_at(direction, up);
	}

	[[nodiscard]] Transform3D start() const {
		const bool uses_curve_rotation = rotation != CSGPolygon3D::PATH_ROTATION_POLYGON && is_accurate;
		const Transform3D sample = uses_curve_rotation ? curve->sample_baked_with_rotation(0) : Transform3D(Basis(), curve->sample_baked(0));
		const double behind = is_joined ? curve->get_baked_length() : 0;
		return frame(sample, { 0, behind, length });
	}

	[[nodiscard]] Placement after(int in_index) const {
		const bool is_last = in_index == extrusions - 1;
		PathStep step;
		step.behind = in_index * length;
		step.at = is_joined && is_last ? 0 : (in_index + 1) * length;
		step.ahead = (in_index + 2) * length;
		if (is_last) {
			step.ahead = is_joined ? length : step.at;
		}
		const Transform3D sample = curve->sample_baked_with_rotation(step.at);
		return { frame(sample, step), (sample.origin - curve->sample_baked(step.behind)).normalized() };
	}
};

// A cap fills the outline, showing it on the lower half of the texture.
struct CapLayout {
	// The back cap winds the other way round and shows the right half, mirrored.
	int order[3];
	float u_start;
	float u_scale;
};

static const CapLayout FRONT_CAP = { { 2, 1, 0 }, 0.0, 0.5 };
static const CapLayout BACK_CAP = { { 0, 1, 2 }, 1.0, -0.5 };

void add_cap(CSGFaceList &io_faces, const Outline &in_outline, const Transform3D &in_frame, const CapLayout &in_layout) {
	for (int first = 0; first + 2 < in_outline.triangles.size(); first += 3) {
		Vector3 corners[3];
		Vector2 uvs[3];
		for (int k = 0; k < 3; k++) {
			const Point2 point = in_outline.points[in_outline.triangles[first + in_layout.order[k]]];
			const Point2 share = (point - in_outline.bounds.position) / in_outline.bounds.size;
			corners[k] = in_frame.xform(Vector3(point.x, point.y, 0));
			uvs[k] = Vector2(in_layout.u_start + in_layout.u_scale * share.x, 1 - share.y / 2);
		}
		io_faces.add(corners[0], corners[1], corners[2], uvs, false);
	}
}

// The wall between two placements of the outline, and its span across the texture.
struct Wall {
	Transform3D from;
	Transform3D to;
	double u0 = 0;
	double u1 = 0;
};

// The outline runs down the upper half of the texture.
void add_wall(CSGFaceList &io_faces, const Vector<Point2> &in_points, const Wall &in_wall, bool in_is_smooth) {
	const int side_count = in_points.size();
	const double v_step = 1.0 / side_count;
	for (int side = 0; side < side_count; side++) {
		const Vector3 start(in_points[side].x, in_points[side].y, 0);
		const Vector3 end(in_points[(side + 1) % side_count].x, in_points[(side + 1) % side_count].y, 0);
		const double v0 = (side * v_step) / 2;
		const double v1 = ((side + 1) * v_step) / 2;
		const Vector3 corners[4] = { in_wall.from.xform(start), in_wall.to.xform(start), in_wall.to.xform(end), in_wall.from.xform(end) };
		const Vector2 uvs[4] = { Vector2(in_wall.u0, v0), Vector2(in_wall.u1, v0), Vector2(in_wall.u1, v1), Vector2(in_wall.u0, v1) };
		io_faces.add_quad(corners, uvs, in_is_smooth);
	}
}

} // namespace csg_polygon_detail

void CSGPolygon3D::_unwatch_path() {
	if (!path) {
		return;
	}
	path->disconnect(SCENE_NAME(stage_exited), member_callable(this, &CSGPolygon3D::_path_exited));
	path->disconnect("curve_changed", member_callable(this, &CSGPolygon3D::_path_changed));
	path->set_update_callback(Callable());
	path = nullptr;
}

// Listens to the path node, and stops listening to the one before it.
void CSGPolygon3D::_watch_path() {
	Path3D *current_path = Object::cast_to<Path3D>(get_entity_or_null(path_node));
	if (path == current_path) {
		return;
	}
	_unwatch_path();
	path = current_path;
	if (path) {
		path->connect(SCENE_NAME(stage_exited), member_callable(this, &CSGPolygon3D::_path_exited));
		path->connect("curve_changed", member_callable(this, &CSGPolygon3D::_path_changed));
		path->set_update_callback(member_callable(this, &CSGPolygon3D::_path_changed));
	}
}

CSGBrush *CSGPolygon3D::_build_brush() {
	csg_polygon_detail::Outline outline;
	if (!csg_polygon_detail::try_make_outline(polygon, outline)) {
		return heap_new(CSGBrush);
	}

	Ref<Curve3D> curve;
	Transform3D path_base;
	if (mode == MODE_PATH) {
		_watch_path();
		curve = path ? path->get_curve() : Ref<Curve3D>();
		if (curve.is_null() || curve->get_point_count() < 2) {
			return heap_new(CSGBrush);
		}
		if (!path_local && path->is_inside_stage()) {
			path_base = path->get_global_transform();
		}
	}

	const csg_polygon_detail::SweepSize size = csg_polygon_detail::measure_sweep(*this, curve);
	const int wall_face_count = outline.points.size() * 2;
	CSGFaceList faces(flip_faces);
	faces.set_material(get_material());
	faces.reserve(size.extrusions * wall_face_count + (size.has_ends ? 2 * outline.triangles.size() / 3 : 0));

	double extrusion_length = 1.0 / size.extrusions;
	if (mode == MODE_PATH) {
		if (path_joined) {
			extrusion_length = 1.0 / (size.extrusions - 1);
		}
		extrusion_length *= size.curve_length;
	}
	const csg_polygon_detail::PathSweep sweep = { curve, path_base, path_rotation, path_rotation_accurate, path_joined, size.extrusions, extrusion_length };

	double u_step = 1.0 / size.extrusions;
	if (path_u_distance > 0.0) {
		u_step *= size.curve_length / path_u_distance;
	}
	const double spin_step = Math::deg_to_rad(spin_degrees / spin_sides);
	const real_t straight_dot = Math::cos(Math::deg_to_rad(path_simplify_angle));

	Transform3D current;
	if (mode == MODE_PATH) {
		current = sweep.start();
	}
	if (size.has_ends) {
		csg_polygon_detail::add_cap(faces, outline, current, csg_polygon_detail::FRONT_CAP);
	}

	Transform3D previous;
	Vector3 straight_direction;
	// Extrusions merged into the last wall because the path runs straight.
	int merged = 0;
	for (int i = 0; i < size.extrusions; i++) {
		const Transform3D before_previous = previous;
		previous = current;
		switch (mode) {
			case MODE_DEPTH:
				current.translate_local(Vector3(0, 0, -depth));
				break;
			case MODE_SPIN:
				if (!size.has_ends && i == size.extrusions - 1) {
					current = Transform3D();
				} else {
					current.rotate(Vector3(0, 1, 0), spin_step);
				}
				break;
			case MODE_PATH: {
				const csg_polygon_detail::Placement next = sweep.after(i);
				if (path_simplify_angle > 0.0 && i > 0 && straight_direction.dot(next.travel) > straight_dot) {
					merged++;
					previous = before_previous;
					faces.drop_last(wall_face_count);
				} else {
					merged = 0;
					straight_direction = next.travel;
				}
				current = next.frame;
			} break;
		}

		csg_polygon_detail::Wall wall = { previous, current, (i - merged) * u_step, (i + 1) * u_step };
		if (mode == MODE_PATH && !path_continuous_u) {
			wall.u0 = 0.0;
			wall.u1 = 1.0;
		}
		csg_polygon_detail::add_wall(faces, outline.points, wall, smooth_faces);
	}

	if (size.has_ends) {
		csg_polygon_detail::add_cap(faces, outline, current, csg_polygon_detail::BACK_CAP);
	}
	return faces.create_brush();
}
