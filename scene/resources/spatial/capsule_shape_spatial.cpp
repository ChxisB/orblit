/**************************************************************************/
/*  capsule_shape_spatial.cpp                                                  */

#include "capsule_shape_spatial.h"

#include "core/object/class_registry.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "systems/physics_spatial/physics_system_spatial.h"

Vector<Vector3> CapsuleShape3D::get_debug_mesh_lines() const {
	float c_radius = get_radius();
	float c_height = get_height();

	Vector<Vector3> points;

	Vector3 d(0, c_height * 0.5f - c_radius, 0);
	for (int i = 0; i < 360; i++) {
		float ra = Math::deg_to_rad((float)i);
		float rb = Math::deg_to_rad((float)i + 1);
		Point2 a = Vector2(Math::sin(ra), Math::cos(ra)) * c_radius;
		Point2 b = Vector2(Math::sin(rb), Math::cos(rb)) * c_radius;

		points.push_back(Vector3(a.x, 0, a.y) + d);
		points.push_back(Vector3(b.x, 0, b.y) + d);

		points.push_back(Vector3(a.x, 0, a.y) - d);
		points.push_back(Vector3(b.x, 0, b.y) - d);

		if (i % 90 == 0) {
			points.push_back(Vector3(a.x, 0, a.y) + d);
			points.push_back(Vector3(a.x, 0, a.y) - d);
		}

		Vector3 dud = i < 180 ? d : -d;

		points.push_back(Vector3(0, a.x, a.y) + dud);
		points.push_back(Vector3(0, b.x, b.y) + dud);
		points.push_back(Vector3(a.y, a.x, 0) + dud);
		points.push_back(Vector3(b.y, b.x, 0) + dud);
	}

	return points;
}

Ref<ArrayMesh> CapsuleShape3D::get_debug_arraymesh_faces(const Color &in_modulate) const {
	Array capsule_array;
	capsule_array.resize(RenderingSystemEnums::ARRAY_MAX);
	CapsuleMesh::create_mesh_array(capsule_array, radius, height, 32, 8);

	Vector<Color> colors;
	const PackedVector3Array &verts = capsule_array[RenderingSystemEnums::ARRAY_VERTEX];
	const int32_t verts_size = verts.size();
	for (int i = 0; i < verts_size; i++) {
		colors.append(in_modulate);
	}

	Ref<ArrayMesh> capsule_mesh = heap_new(ArrayMesh);
	capsule_array[RenderingSystemEnums::ARRAY_COLOR] = colors;
	capsule_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, capsule_array);
	return capsule_mesh;
}

real_t CapsuleShape3D::get_enclosing_radius() const {
	return height * 0.5f;
}

void CapsuleShape3D::_update_shape() {
	Dictionary d;
	d["radius"] = radius;
	d["height"] = height;
	PhysicsSystem3D::get_singleton()->shape_set_data(get_shape(), d);
	Shape3D::_update_shape();
}

void CapsuleShape3D::set_radius(float in_radius) {
	RETURN_IF_MSG(in_radius < 0.0f, "CapsuleShape3D radius cannot be negative.");
	radius = in_radius;
	if (height < radius * 2.0f) {
		height = radius * 2.0f;
	}
	_update_shape();
	emit_changed();
}

float CapsuleShape3D::get_radius() const {
	return radius;
}

void CapsuleShape3D::set_height(float in_height_arg) {
	RETURN_IF_MSG(in_height_arg < 0.0f, "CapsuleShape3D height cannot be negative.");
	height = in_height_arg;
	if (radius > height * 0.5f) {
		radius = height * 0.5f;
	}
	_update_shape();
	emit_changed();
}

float CapsuleShape3D::get_height() const {
	return height;
}

void CapsuleShape3D::set_mid_height(real_t in_mid_height) {
	RETURN_IF_MSG(in_mid_height < 0.0f, "CapsuleShape3D mid-height cannot be negative.");
	height = in_mid_height + radius * 2.0f;
	_update_shape();
	emit_changed();
}

real_t CapsuleShape3D::get_mid_height() const {
	return height - radius * 2.0f;
}

void CapsuleShape3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_radius", "radius"), &CapsuleShape3D::set_radius);
	ClassRegistry::bind_method(D_METHOD("get_radius"), &CapsuleShape3D::get_radius);
	ClassRegistry::bind_method(D_METHOD("set_height", "height"), &CapsuleShape3D::set_height);
	ClassRegistry::bind_method(D_METHOD("get_height"), &CapsuleShape3D::get_height);
	ClassRegistry::bind_method(D_METHOD("set_mid_height", "mid_height"), &CapsuleShape3D::set_mid_height);
	ClassRegistry::bind_method(D_METHOD("get_mid_height"), &CapsuleShape3D::get_mid_height);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "radius", PROPERTY_HINT_RANGE, "0.001,100,0.001,or_greater,suffix:m"), "set_radius", "get_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "height", PROPERTY_HINT_RANGE, "0.001,100,0.001,or_greater,suffix:m"), "set_height", "get_height");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "mid_height", PROPERTY_HINT_RANGE, "0.001,100,0.001,or_greater,suffix:m", PROPERTY_USAGE_NONE), "set_mid_height", "get_mid_height");
	ADD_LINKED_PROPERTY("radius", "height");
	ADD_LINKED_PROPERTY("height", "radius");
}

CapsuleShape3D::CapsuleShape3D() :
		Shape3D(PhysicsSystem3D::get_singleton()->shape_create(PS3DE::SHAPE_CAPSULE)) {
	_update_shape();
}
