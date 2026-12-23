/**************************************************************************/
/*  path_planar_handles.h                                                 */

#pragma once

#include "core/containers/local_vector.h"
#include "core/containers/rid.h"
#include "scene/resources/curve.h"

// Where the handles of a curve sit on screen.
struct Path2DHandles {
	// Pairs of ends, from a point to each control handle pulled out of it.
	Vector<Vector2> lines;
	LocalVector<Transform2D> controls;
	// Points with no handle pulled out, and points with one.
	LocalVector<Transform2D> sharp_points;
	LocalVector<Transform2D> smooth_points;

	// The sizes are those of the icons, in pixels.
	void lay_out(const Ref<Curve2D> &p_curve, const Transform2D &p_to_screen, const Size2 &p_point_size, const Size2 &p_control_size);
};

// Draws laid out handles. Each kind goes to the renderer as one batch, so a
// long path costs a few draw calls.
class Path2DHandlePainter final {
	RID line_mesh;
	RID quad;
	RID control_batch;
	RID sharp_batch;
	RID smooth_batch;

	void _paint_batch(RID p_canvas_item, RID p_batch, const LocalVector<Transform2D> &p_transforms, RID p_texture) const;

public:
	void paint(RID p_canvas_item, const Path2DHandles &p_handles, RID p_texture) const;

	Path2DHandlePainter();
	~Path2DHandlePainter();
	// The renderer objects have one owner.
	Path2DHandlePainter(const Path2DHandlePainter &) = delete;
	Path2DHandlePainter &operator=(const Path2DHandlePainter &) = delete;
};
