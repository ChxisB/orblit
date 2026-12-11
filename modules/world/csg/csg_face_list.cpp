/**************************************************************************/
/*  csg_face_list.cpp                                                     */

#include "csg_face_list.h"

void CSGFaceList::reserve(int in_face_count) {
	if (in_face_count <= 0) {
		return;
	}
	vertices.reserve(in_face_count * 3);
	uvs.reserve(in_face_count * 3);
	smooth.reserve(in_face_count);
	inverted.reserve(in_face_count);
	materials.reserve(in_face_count);
}

void CSGFaceList::add(const Vector3 &in_a, const Vector3 &in_b, const Vector3 &in_c, const Vector2 (&in_uvs)[3], bool in_is_smooth) {
	vertices.push_back(in_a);
	vertices.push_back(in_b);
	vertices.push_back(in_c);
	for (const Vector2 &uv : in_uvs) {
		uvs.push_back(uv);
	}
	smooth.push_back(in_is_smooth);
	inverted.push_back(is_inverted);
	materials.push_back(material);
}

void CSGFaceList::add_quad(const Vector3 (&in_corners)[4], const Vector2 (&in_uvs)[4], bool in_is_smooth) {
	add(in_corners[0], in_corners[1], in_corners[2], { in_uvs[0], in_uvs[1], in_uvs[2] }, in_is_smooth);
	add(in_corners[2], in_corners[3], in_corners[0], { in_uvs[2], in_uvs[3], in_uvs[0] }, in_is_smooth);
}

void CSGFaceList::drop_last(int in_face_count) {
	const uint32_t kept = smooth.size() - MIN(uint32_t(in_face_count), smooth.size());
	vertices.resize(kept * 3);
	uvs.resize(kept * 3);
	smooth.resize(kept);
	inverted.resize(kept);
	materials.resize(kept);
}

CSGBrush *CSGFaceList::create_brush() const {
	CSGBrush *brush = heap_new(CSGBrush);
	brush->build_from_faces(Vector<Vector3>(vertices), Vector<Vector2>(uvs), Vector<bool>(smooth), Vector<Ref<Material>>(materials), Vector<bool>(inverted));
	return brush;
}
