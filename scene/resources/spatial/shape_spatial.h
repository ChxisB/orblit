/**************************************************************************/
/*  shape_spatial.h                                                            */

#pragma once

#include "core/io/resource.h"

class ArrayMesh;
class Material;

class Shape3D : public Resource {
	ORBLIT_CLASS(Shape3D, Resource);
	OBJ_SAVE_TYPE(Shape3D);
	RES_BASE_EXTENSION("shape");
	RID shape;
	real_t custom_bias = 0.0;
	real_t margin = 0.04;

	Ref<ArrayMesh> debug_mesh_cache;

	// Not wrapped in `#ifdef DEBUG_ENABLED` as it is used for rendering.
	Color debug_color = Color(0.0, 0.0, 0.0, 0.0);
	bool debug_fill = true;
#ifdef DEBUG_ENABLED
	bool debug_properties_edited = false;
#endif // DEBUG_ENABLED

protected:
	static void register_members();
	void _validate_property(PropertyInfo &in_property) const;

	_FORCE_INLINE_ RID get_shape() const { return shape; }
	Shape3D(RID in_shape);

	virtual void _update_shape();

public:
	virtual RID get_rid() const override { return shape; }

	Ref<ArrayMesh> get_debug_mesh();
	virtual Vector<Vector3> get_debug_mesh_lines() const = 0; // { return Vector<Vector3>(); }
	virtual Ref<ArrayMesh> get_debug_arraymesh_faces(const Color &in_modulate) const = 0;
	/// Returns the radius of a sphere that fully enclose this shape
	virtual real_t get_enclosing_radius() const = 0;

	void add_vertices_to_array(Vector<Vector3> &array, const Transform3D &in_xform);

	void set_custom_solver_bias(real_t in_bias);
	real_t get_custom_solver_bias() const;

	real_t get_margin() const;
	void set_margin(real_t in_margin);

	void set_debug_color(const Color &in_color);
	Color get_debug_color() const;

	void set_debug_fill(bool in_fill);
	bool get_debug_fill() const;

#ifdef DEBUG_ENABLED
	_FORCE_INLINE_ bool are_debug_properties_edited() const { return debug_properties_edited; }
#endif // DEBUG_ENABLED

	Shape3D();
	~Shape3D();
};
