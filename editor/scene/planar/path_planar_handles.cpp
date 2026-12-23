/**************************************************************************/
/*  path_planar_handles.cpp                                               */

#include "path_planar_handles.h"

#include "scene/resources/mesh.h"
#include "systems/rendering/rendering_system.h"

void Path2DHandles::lay_out(const Ref<Curve2D> &p_curve, const Transform2D &p_to_screen, const Size2 &p_point_size, const Size2 &p_control_size) {
	lines.clear();
	controls.clear();
	sharp_points.clear();
	smooth_points.clear();

	Transform2D at_control = Transform2D().scaled(p_control_size * 0.5);
	Transform2D at_point = Transform2D().scaled(p_point_size * 0.5);
	const int count = p_curve->get_point_count();

	for (int i = 0; i < count; i++) {
		const Vector2 position = p_curve->get_point_position(i);
		const Vector2 point = p_to_screen.xform(position);
		bool smooth = false;
		const auto add_control = [&](const Vector2 &p_offset) {
			const Vector2 end = p_to_screen.xform(position + p_offset);
			if (point == end) {
				return;
			}
			smooth = true;
			lines.push_back(point);
			lines.push_back(end);
			at_control.set_origin(end);
			controls.push_back(at_control);
		};
		// The ends of the path have no segment on their outer side.
		if (i < count - 1) {
			add_control(p_curve->get_point_out(i));
		}
		if (i > 0) {
			add_control(p_curve->get_point_in(i));
		}
		at_point.set_origin(point);
		(smooth ? smooth_points : sharp_points).push_back(at_point);
	}
}

// A square from -1 to 1 that each batch instance scales to its icon.
static void path_planar_build_quad(RID p_mesh) {
	Array arrays;
	arrays.resize(RenderingSystemEnums::ARRAY_MAX);
	arrays[RenderingSystemEnums::ARRAY_VERTEX] = Vector<Vector2>{ Vector2(-1, -1), Vector2(1, -1), Vector2(1, 1), Vector2(-1, 1) };
	arrays[RenderingSystemEnums::ARRAY_TEX_UV] = Vector<Vector2>{ Vector2(0, 0), Vector2(1, 0), Vector2(1, 1), Vector2(0, 1) };
	arrays[RenderingSystemEnums::ARRAY_INDEX] = Vector<int>{ 0, 1, 3, 1, 2, 3 };
	RS::get_singleton()->mesh_add_surface_from_arrays(p_mesh, RenderingSystemEnums::PRIMITIVE_TRIANGLES, arrays, Array(), Dictionary(), RenderingSystemEnums::ARRAY_FLAG_USE_2D_VERTICES);
}

// The renderer reads a 2D instance as two rows of four floats. The third
// float of a row is unused.
static Vector<float> path_planar_instance_buffer(const LocalVector<Transform2D> &p_transforms) {
	Vector<float> buffer;
	buffer.resize(8 * p_transforms.size());
	float *out = buffer.ptrw();
	for (const Transform2D &transform : p_transforms) {
		for (int row = 0; row < 2; row++) {
			*out++ = transform[0][row];
			*out++ = transform[1][row];
			*out++ = 0;
			*out++ = transform[2][row];
		}
	}
	return buffer;
}

Path2DHandlePainter::Path2DHandlePainter() {
	RETURN_IF_NULL(RS::get_singleton());
	RenderingSystem *rs = RS::get_singleton();

	line_mesh = rs->mesh_create();
	quad = rs->mesh_create();
	path_planar_build_quad(quad);

	for (RID *batch : { &control_batch, &sharp_batch, &smooth_batch }) {
		*batch = rs->multimesh_create();
		rs->multimesh_set_mesh(*batch, quad);
	}
}

Path2DHandlePainter::~Path2DHandlePainter() {
	RETURN_IF_NULL(RS::get_singleton());
	for (const RID &rid : { line_mesh, control_batch, sharp_batch, smooth_batch, quad }) {
		RS::get_singleton()->free_rid(rid);
	}
}

void Path2DHandlePainter::_paint_batch(RID p_canvas_item, RID p_batch, const LocalVector<Transform2D> &p_transforms, RID p_texture) const {
	RenderingSystem *rs = RS::get_singleton();
	rs->multimesh_set_visible_instances(p_batch, 0);
	if (p_transforms.is_empty()) {
		return;
	}
	const int count = p_transforms.size();
	// Allocating again only on a change keeps the buffer through a drag.
	if (rs->multimesh_get_instance_count(p_batch) != count) {
		rs->multimesh_allocate_data(p_batch, count, RenderingSystemEnums::MULTIMESH_TRANSFORM_2D);
	}
	rs->multimesh_set_buffer(p_batch, path_planar_instance_buffer(p_transforms));
	rs->multimesh_set_visible_instances(p_batch, count);
	rs->canvas_item_add_multimesh(p_canvas_item, p_batch, p_texture);
}

void Path2DHandlePainter::paint(RID p_canvas_item, const Path2DHandles &p_handles, RID p_texture) const {
	RenderingSystem *rs = RS::get_singleton();
	rs->mesh_clear(line_mesh);
	if (!p_handles.lines.is_empty()) {
		Array arrays;
		arrays.resize(Mesh::ARRAY_MAX);
		arrays[Mesh::ARRAY_VERTEX] = p_handles.lines;
		rs->mesh_add_surface_from_arrays(line_mesh, RenderingSystemEnums::PRIMITIVE_LINES, arrays, Array(), Dictionary(), RenderingSystemEnums::ARRAY_FLAG_USE_2D_VERTICES);
		rs->canvas_item_add_mesh(p_canvas_item, line_mesh, Transform2D(), Color(0.5, 0.5, 0.5, 1.0));
	}
	_paint_batch(p_canvas_item, control_batch, p_handles.controls, p_texture);
	_paint_batch(p_canvas_item, sharp_batch, p_handles.sharp_points, p_texture);
	_paint_batch(p_canvas_item, smooth_batch, p_handles.smooth_points, p_texture);
}
