/**************************************************************************/
/*  csg.h                                                                 */

#pragma once

#include "core/containers/vector.h"
#include "core/math/aabb.h"
#include "core/math/transform_spatial.h"
#include "core/math/vector2.h"
#include "core/math/vector3.h"
#include "core/object/ref_counted.h"
#include "scene/resources/material.h"

struct CSGBrush {
	struct Face {
		Vector3 vertices[3];
		Vector2 uvs[3];
		AABB aabb;
		bool smooth = false;
		bool invert = false;
		int material = 0;
	};

	Vector<Face> faces;
	Vector<Ref<Material>> materials;

	inline void _regen_face_aabbs() {
		for (int i = 0; i < faces.size(); i++) {
			faces.write[i].aabb = AABB();
			faces.write[i].aabb.position = faces[i].vertices[0];
			faces.write[i].aabb.expand_to(faces[i].vertices[1]);
			faces.write[i].aabb.expand_to(faces[i].vertices[2]);
		}
	}

	// Create a brush from faces.
	void build_from_faces(const Vector<Vector3> &in_vertices, const Vector<Vector2> &in_uvs, const Vector<bool> &in_smooth, const Vector<Ref<Material>> &in_materials, const Vector<bool> &in_invert_faces);
	void copy_from(const CSGBrush &in_brush, const Transform3D &in_xform);
};
