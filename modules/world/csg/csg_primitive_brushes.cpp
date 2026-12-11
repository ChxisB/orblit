/**************************************************************************/
/*  csg_primitive_brushes.cpp                                             */

#include "csg_face_list.h"
#include "csg_shape.h"

#include "scene/resources/mesh.h"

// The triangles of one mesh surface. A triangle with three equal normals is flat.
static void _add_mesh_surface(CSGFaceList &io_faces, const Array &in_arrays) {
	const Vector<Vector3> vertices = in_arrays[Mesh::ARRAY_VERTEX];
	if (vertices.is_empty()) {
		return;
	}
	const Vector<Vector3> normals = in_arrays[Mesh::ARRAY_NORMAL];
	const Vector<Vector2> uvs = in_arrays[Mesh::ARRAY_TEX_UV];
	const Vector<int> indices = in_arrays[Mesh::ARRAY_INDEX];
	const bool is_indexed = !indices.is_empty();
	const int corner_count = is_indexed ? indices.size() : vertices.size();

	for (int first = 0; first + 2 < corner_count; first += 3) {
		Vector3 corners[3];
		Vector3 corner_normals[3];
		Vector2 corner_uvs[3];
		for (int k = 0; k < 3; k++) {
			const int index = is_indexed ? indices[first + k] : first + k;
			corners[k] = vertices[index];
			if (!normals.is_empty()) {
				corner_normals[k] = normals[index];
			}
			if (!uvs.is_empty()) {
				corner_uvs[k] = uvs[index];
			}
		}
		const bool is_flat = corner_normals[0].is_equal_approx(corner_normals[1]) && corner_normals[0].is_equal_approx(corner_normals[2]);
		io_faces.add(corners[0], corners[1], corners[2], corner_uvs, !is_flat);
	}
}

CSGBrush *CSGMesh3D::_build_brush() {
	if (mesh.is_null()) {
		return heap_new(CSGBrush);
	}

	CSGFaceList faces(get_flip_faces());
	const Ref<Material> own_material = get_material();
	for (int i = 0; i < mesh->get_surface_count(); i++) {
		if (mesh->surface_get_primitive_type(i) != Mesh::PRIMITIVE_TRIANGLES) {
			continue;
		}
		const Array arrays = mesh->surface_get_arrays(i);
		if (arrays.is_empty()) {
			_make_dirty();
			RETURN_VALUE_IF(arrays.is_empty(), heap_new(CSGBrush));
		}
		faces.set_material(own_material.is_valid() ? own_material : mesh->surface_get_material(i));
		_add_mesh_surface(faces, arrays);
	}
	return faces.create_brush();
}

// Where a ring of the sphere lies, from the top pole down.
struct SphereRing {
	double cos = 0;
	double sin = 0;
};

// Both poles are exact, not the rounded result of the cosine.
static SphereRing _sphere_ring(int in_ring, int in_rings) {
	if (in_ring == 0) {
		return { 0, 1 };
	}
	if (in_ring == in_rings) {
		return { 0, -1 };
	}
	const double latitude = -Math::PI / in_rings * in_ring + Math::TAU / 4;
	return { Math::cos(latitude), Math::sin(latitude) };
}

CSGBrush *CSGSphere3D::_build_brush() {
	CSGFaceList faces(get_flip_faces());
	faces.set_material(get_material());
	faces.reserve(rings * radial_segments * 2 - radial_segments * 2);

	// Rings go from the top down, the way the rows of an image do.
	const double longitude_step = Math::TAU / radial_segments;
	for (int i = 0; i < rings; i++) {
		const SphereRing top = _sphere_ring(i, rings);
		const SphereRing bottom = _sphere_ring(i + 1, rings);
		const double v0 = double(i) / rings;
		const double v1 = double(i + 1) / rings;

		for (int j = 0; j < radial_segments; j++) {
			// Sine goes to X and cosine to Z, so the UVs run counterclockwise seen from +X.
			const double longitude0 = longitude_step * j;
			const double longitude1 = j == radial_segments - 1 ? 0 : longitude_step * (j + 1);
			const double x0 = Math::sin(longitude0);
			const double z0 = Math::cos(longitude0);
			const double x1 = Math::sin(longitude1);
			const double z1 = Math::cos(longitude1);
			const double u0 = double(j) / radial_segments;
			const double u1 = double(j + 1) / radial_segments;

			const Vector3 corners[4] = {
				Vector3(x0 * top.cos, top.sin, z0 * top.cos) * radius,
				Vector3(x1 * top.cos, top.sin, z1 * top.cos) * radius,
				Vector3(x1 * bottom.cos, bottom.sin, z1 * bottom.cos) * radius,
				Vector3(x0 * bottom.cos, bottom.sin, z0 * bottom.cos) * radius,
			};
			const Vector2 uvs[4] = { Vector2(u0, v0), Vector2(u1, v0), Vector2(u1, v1), Vector2(u0, v1) };

			// The rings at the poles have one triangle per segment, not two.
			if (i > 0) {
				faces.add(corners[0], corners[1], corners[2], { uvs[0], uvs[1], uvs[2] }, smooth_faces);
			}
			if (i < rings - 1) {
				faces.add(corners[2], corners[3], corners[0], { uvs[2], uvs[3], uvs[0] }, smooth_faces);
			}
		}
	}
	return faces.create_brush();
}

CSGBrush *CSGBox3D::_build_brush() {
	CSGFaceList faces(get_flip_faces());
	faces.set_material(get_material());
	faces.reserve(12);

	const Vector3 half_size = size / 2;
	const Vector2 uvs[4] = { Vector2(0, 0), Vector2(0, 1), Vector2(1, 1), Vector2(1, 0) };
	// Three sides face along the positive axes and three along the negative ones.
	for (int side = 0; side < 6; side++) {
		const int axis = side % 3;
		const float sign = side < 3 ? 1 : -1;
		Vector3 corners[4];
		for (int corner = 0; corner < 4; corner++) {
			const float first = 1 - 2 * ((corner >> 1) & 1);
			const float second = first * (1 - 2 * (corner & 1));
			Vector3 point;
			point[axis] = sign;
			point[(axis + 1) % 3] = sign * first;
			point[(axis + 2) % 3] = sign * second;
			// The negative sides wind the other way round.
			corners[side < 3 ? corner : 3 - corner] = point * half_size;
		}
		faces.add_quad(corners, uvs, false);
	}
	return faces.create_brush();
}

CSGBrush *CSGCylinder3D::_build_brush() {
	CSGFaceList faces(get_flip_faces());
	faces.set_material(get_material());
	faces.reserve(sides * (cone ? 2 : 4));

	const Vector3 scale(radius, height * 0.5, radius);
	const float top_width = cone ? 0.0 : 1.0;
	for (int i = 0; i < sides; i++) {
		const float u0 = float(i) / sides;
		const float u1 = i == sides - 1 ? 0 : float(i + 1) / sides;
		const float angle0 = u0 * Math::TAU;
		const float angle1 = u1 * Math::TAU;
		const Vector3 rim0(Math::cos(angle0), 0, Math::sin(angle0));
		const Vector3 rim1(Math::cos(angle1), 0, Math::sin(angle1));

		const Vector3 wall[4] = {
			rim0 + Vector3(0, -1, 0),
			rim1 + Vector3(0, -1, 0),
			rim1 * top_width + Vector3(0, 1, 0),
			rim0 * top_width + Vector3(0, 1, 0),
		};
		const Vector3 corners[4] = { wall[0] * scale, wall[1] * scale, wall[2] * scale, wall[3] * scale };
		const Vector2 uvs[4] = { Vector2(u0, 0), Vector2(u1, 0), Vector2(u1, 1), Vector2(u0, 1) };
		if (cone) {
			faces.add(corners[0], corners[1], corners[2], { uvs[0], uvs[1], uvs[2] }, smooth_faces);
		} else {
			faces.add_quad(corners, uvs, smooth_faces);
		}

		// Both caps take their UVs from the bottom edge.
		const Vector2 cap_uvs[3] = {
			Vector2(wall[1].x, wall[1].y) * 0.5 + Vector2(0.5, 0.5),
			Vector2(wall[0].x, wall[0].y) * 0.5 + Vector2(0.5, 0.5),
			Vector2(0.5, 0.5),
		};
		faces.add(corners[1], corners[0], Vector3(0, -1, 0) * scale, cap_uvs, false);
		if (!cone) {
			faces.add(corners[3], corners[2], Vector3(0, 1, 0) * scale, cap_uvs, false);
		}
	}
	return faces.create_brush();
}

CSGBrush *CSGTorus3D::_build_brush() {
	float min_radius = inner_radius;
	float max_radius = outer_radius;
	if (min_radius == max_radius) {
		return heap_new(CSGBrush);
	}
	if (min_radius > max_radius) {
		SWAP(min_radius, max_radius);
	}
	const float tube_radius = (max_radius - min_radius) * 0.5;
	const Vector2 tube_center(min_radius + tube_radius, 0);

	CSGFaceList faces(get_flip_faces());
	faces.set_material(get_material());
	faces.reserve(ring_sides * sides * 2);
	for (int i = 0; i < sides; i++) {
		const float u0 = float(i) / sides;
		const float u1 = i == sides - 1 ? 0 : float(i + 1) / sides;
		const float angle0 = u0 * Math::TAU;
		const float angle1 = u1 * Math::TAU;
		const Vector3 around0(Math::cos(angle0), 0, Math::sin(angle0));
		const Vector3 around1(Math::cos(angle1), 0, Math::sin(angle1));

		for (int j = 0; j < ring_sides; j++) {
			const float v0 = float(j) / ring_sides;
			const float v1 = j == ring_sides - 1 ? 0 : float(j + 1) / ring_sides;
			const float turn0 = v0 * Math::TAU;
			const float turn1 = v1 * Math::TAU;
			// A point of the tube's cross section, as distance from the axis and height.
			const Vector2 tube0 = Vector2(Math::cos(turn0), Math::sin(turn0)) * tube_radius + tube_center;
			const Vector2 tube1 = Vector2(Math::cos(turn1), Math::sin(turn1)) * tube_radius + tube_center;

			const Vector3 corners[4] = {
				Vector3(around0.x * tube0.x, tube0.y, around0.z * tube0.x),
				Vector3(around0.x * tube1.x, tube1.y, around0.z * tube1.x),
				Vector3(around1.x * tube1.x, tube1.y, around1.z * tube1.x),
				Vector3(around1.x * tube0.x, tube0.y, around1.z * tube0.x),
			};
			const Vector2 uvs[4] = { Vector2(u0, v0), Vector2(u0, v1), Vector2(u1, v1), Vector2(u1, v0) };
			faces.add(corners[0], corners[2], corners[1], { uvs[0], uvs[2], uvs[1] }, smooth_faces);
			faces.add(corners[3], corners[2], corners[0], { uvs[3], uvs[2], uvs[0] }, smooth_faces);
		}
	}
	return faces.create_brush();
}
