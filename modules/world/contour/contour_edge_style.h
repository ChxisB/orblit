/**************************************************************************/
/*  contour_edge_style.h                                                  */

#pragma once

#include "core/io/resource.h"
#include "core/variant/typed_array.h"
#include "scene/resources/texture.h"

// How one kind of edge looks. It holds the angle range of the edge, the
// textures that dress it, and where the strip sits. The body textures share
// one size. The first sets the thickness of the strip.
class ContourEdgeStyle : public Resource {
	ORBLIT_CLASS(ContourEdgeStyle, Resource);

	float from_degrees = -45.0f;
	float to_degrees = 45.0f;
	TypedArray<Texture2D> body_textures;
	Ref<Texture2D> outer_corner;
	Ref<Texture2D> inner_corner;
	Ref<Texture2D> cap_start;
	Ref<Texture2D> cap_end;
	float offset = 0.0f;
	float z_offset = 0.0f;

	// Writes a number that must be finite, and says so. Returns false and
	// leaves the value when it is not.
	void _write_finite(float &out_field, float in_value);

protected:
	static void register_members();

public:
	void set_from_degrees(float in_degrees);
	float get_from_degrees() const;
	void set_to_degrees(float in_degrees);
	float get_to_degrees() const;
	void set_body_textures(const TypedArray<Texture2D> &in_textures);
	TypedArray<Texture2D> get_body_textures() const;
	void set_outer_corner(const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_outer_corner() const;
	void set_inner_corner(const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_inner_corner() const;
	void set_cap_start(const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_cap_start() const;
	void set_cap_end(const Ref<Texture2D> &in_texture);
	Ref<Texture2D> get_cap_end() const;
	void set_offset(float in_offset_arg);
	float get_offset() const;
	void set_z_offset(float in_z_offset);
	float get_z_offset() const;
};
