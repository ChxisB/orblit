/**************************************************************************/
/*  csg_face_list.h                                                       */

#pragma once

#include "csg.h"

#include "core/containers/local_vector.h"

// The triangles of a brush, in the order a shape adds them.
class CSGFaceList {
	LocalVector<Vector3> vertices;
	LocalVector<Vector2> uvs;
	LocalVector<bool> smooth;
	LocalVector<bool> inverted;
	LocalVector<Ref<Material>> materials;
	bool is_inverted = false;
	Ref<Material> material;

public:
	explicit CSGFaceList(bool in_is_inverted) :
			is_inverted(in_is_inverted) {}

	// The material of the faces added from here on.
	void set_material(const Ref<Material> &in_material) { material = in_material; }
	void reserve(int in_face_count);
	void add(const Vector3 &in_a, const Vector3 &in_b, const Vector3 &in_c, const Vector2 (&in_uvs)[3], bool in_is_smooth);
	// Two triangles, over the corners 0 1 2 and 2 3 0.
	void add_quad(const Vector3 (&in_corners)[4], const Vector2 (&in_uvs)[4], bool in_is_smooth);
	void drop_last(int in_face_count);
	[[nodiscard]] CSGBrush *create_brush() const;
};
