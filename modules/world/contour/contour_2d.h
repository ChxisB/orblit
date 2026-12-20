/**************************************************************************/
/*  contour_2d.h                                                          */

#pragma once

#include "contour_mesh.h"

#include "scene/planar/entity_planar.h"

// A shape drawn from a list of points and a style. It builds the surfaces
// from both and draws them in depth order. A change to either redraws it. It
// can also write the outline of its points into a collision polygon.
class Contour2D : public Entity2D {
	ORBLIT_CLASS(Contour2D, Entity2D);

	Ref<ContourPoints> points;
	Ref<ContourStyle> style;
	EntityPath collision_path;
	bool collision_queued = false;

	void _points_changed();
	void _queue_collision_update();
	void _update_collision();

protected:
	void _notification(int in_what);
	static void register_members();

public:
	Contour2D();

	void set_points(const Ref<ContourPoints> &in_points_arg);
	Ref<ContourPoints> get_points() const;
	void set_style(const Ref<ContourStyle> &in_style);
	Ref<ContourStyle> get_style() const;
	void set_collision_path(const EntityPath &in_path);
	EntityPath get_collision_path() const;

	// The surfaces the shape draws, in draw order. Empty without points or a
	// style.
	Vector<ContourMesh::Surface> get_surfaces() const;
};
