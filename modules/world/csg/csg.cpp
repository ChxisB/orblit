/**************************************************************************/
/*  csg.cpp                                                               */

#include "csg.h"

// CSGBrush

void CSGBrush::build_from_faces(const Vector<Vector3> &in_vertices, const Vector<Vector2> &in_uvs, const Vector<bool> &in_smooth, const Vector<Ref<Material>> &in_materials, const Vector<bool> &in_flip_faces) {
	faces.clear();

	int vc = in_vertices.size();

	RETURN_IF((vc % 3) != 0);

	const Vector3 *rv = in_vertices.ptr();
	int uvc = in_uvs.size();
	const Vector2 *ruv = in_uvs.ptr();
	int sc = in_smooth.size();
	const bool *rs = in_smooth.ptr();
	int mc = in_materials.size();
	const Ref<Material> *rm = in_materials.ptr();
	int ic = in_flip_faces.size();
	const bool *ri = in_flip_faces.ptr();

	HashMap<Ref<Material>, int> material_map;

	faces.resize(in_vertices.size() / 3);

	for (int i = 0; i < faces.size(); i++) {
		Face &f = faces.write[i];
		f.vertices[0] = rv[i * 3 + 0];
		f.vertices[1] = rv[i * 3 + 1];
		f.vertices[2] = rv[i * 3 + 2];

		if (uvc == vc) {
			f.uvs[0] = ruv[i * 3 + 0];
			f.uvs[1] = ruv[i * 3 + 1];
			f.uvs[2] = ruv[i * 3 + 2];
		}

		if (sc == vc / 3) {
			f.smooth = rs[i];
		} else {
			f.smooth = false;
		}

		if (ic == vc / 3) {
			f.invert = ri[i];
		} else {
			f.invert = false;
		}

		if (mc == vc / 3) {
			Ref<Material> mat = rm[i];
			if (mat.is_valid()) {
				HashMap<Ref<Material>, int>::ConstIterator E = material_map.find(mat);

				if (E) {
					f.material = E->value;
				} else {
					f.material = material_map.size();
					material_map[mat] = f.material;
				}

			} else {
				f.material = -1;
			}
		}
	}

	materials.resize(material_map.size());
	for (const KeyValue<Ref<Material>, int> &E : material_map) {
		materials.write[E.value] = E.key;
	}

	_regen_face_aabbs();
}

void CSGBrush::copy_from(const CSGBrush &in_brush, const Transform3D &in_xform) {
	faces = in_brush.faces;
	materials = in_brush.materials;

	for (int i = 0; i < faces.size(); i++) {
		for (int j = 0; j < 3; j++) {
			faces.write[i].vertices[j] = in_xform.xform(in_brush.faces[i].vertices[j]);
		}
	}

	_regen_face_aabbs();
}
