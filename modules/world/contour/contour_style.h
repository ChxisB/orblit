/**************************************************************************/
/*  contour_style.h                                                       */

#pragma once

#include "contour_edge_style.h"

// The look of a whole shape. It is a list of edge styles in order of
// priority, the angle at which a turn counts as a corner, and the texture
// that fills the inside of a closed shape. A shape that has a style on one
// side of its outline only lists the edges it wants.
class ContourStyle : public Resource {
	ORBLIT_CLASS(ContourStyle, Resource);

	TypedArray<ContourEdgeStyle> edges;
	float corner_degrees = 40.0f;
	Ref<Texture2D> fill_texture;

	void _connect_edges();
	void _disconnect_edges();

protected:
	static void register_members();

public:
	void set_edges(const TypedArray<ContourEdgeStyle> &in_edges);
	TypedArray<ContourEdgeStyle> get_edges() const;
	void set_corner_degrees(float in_degrees);
	float get_corner_degrees() const;
	void set_fill_texture(const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_fill_texture() const;

	// The edge styles that are not null, in order. The mesh reads the ranges
	// from these, so its range index is an index into this list.
	Vector<Ref<ContourEdgeStyle>> get_active_edges() const;
};
