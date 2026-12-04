/**************************************************************************/
/*  mesh_collision_shapes.cpp                                             */

#include "editor/scene/spatial/mesh_collision_shapes.h"

#include "scene/resources/spatial/box_shape_spatial.h"
#include "scene/resources/spatial/capsule_shape_spatial.h"
#include "scene/resources/spatial/concave_polygon_shape_spatial.h"
#include "scene/resources/spatial/convex_polygon_shape_spatial.h"
#include "scene/resources/spatial/cylinder_shape_spatial.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/resources/spatial/sphere_shape_spatial.h"

// A zero sized shape cannot be picked or edited afterwards.
static constexpr double MIN_SHAPE_EXTENT = 0.001;

static Ref<BoxShape3D> make_box_shape(const Vector3 &in_size) {
	Ref<BoxShape3D> shape;
	shape.instantiate();
	shape->set_size(in_size.maxf(MIN_SHAPE_EXTENT));
	return shape;
}

// Height goes first: each setter may move the other value to keep the capsule valid.
static Ref<CapsuleShape3D> make_capsule_shape(float in_height, float in_radius) {
	Ref<CapsuleShape3D> shape;
	shape.instantiate();
	shape->set_height(in_height);
	shape->set_radius(in_radius);
	return shape;
}

static Ref<CylinderShape3D> make_cylinder_shape(float in_height, float in_radius) {
	Ref<CylinderShape3D> shape;
	shape.instantiate();
	shape->set_height(in_height);
	shape->set_radius(in_radius);
	return shape;
}

static Ref<SphereShape3D> make_sphere_shape(float in_radius) {
	Ref<SphereShape3D> shape;
	shape.instantiate();
	shape->set_radius(in_radius);
	return shape;
}

static Ref<Shape3D> make_built_in_shape(const Ref<Mesh> &in_mesh) {
	const Ref<BoxMesh> box = in_mesh;
	if (box.is_valid()) {
		return make_box_shape(box->get_size());
	}
	const Ref<CapsuleMesh> capsule = in_mesh;
	if (capsule.is_valid()) {
		return make_capsule_shape(capsule->get_height(), MAX(capsule->get_radius(), MIN_SHAPE_EXTENT));
	}
	const Ref<CylinderMesh> cylinder = in_mesh;
	if (cylinder.is_valid()) {
		const float radius = (cylinder->get_top_radius() + cylinder->get_bottom_radius()) / 2.0;
		return make_cylinder_shape(MAX(cylinder->get_height(), MIN_SHAPE_EXTENT), radius);
	}
	const Ref<SphereMesh> sphere = in_mesh;
	if (sphere.is_valid()) {
		return make_sphere_shape(MAX(sphere->get_radius(), MIN_SHAPE_EXTENT));
	}
	return Ref<Shape3D>();
}

// Whether the mesh is the primitive that the requested kind copies exactly.
static bool is_exact_primitive(const Ref<Mesh> &in_mesh, MeshShapeKind in_kind) {
	switch (in_kind) {
		case MeshShapeKind::BOUNDING_BOX:
			return Ref<BoxMesh>(in_mesh).is_valid();
		case MeshShapeKind::CAPSULE:
			return Ref<CapsuleMesh>(in_mesh).is_valid();
		case MeshShapeKind::CYLINDER:
			return Ref<CylinderMesh>(in_mesh).is_valid();
		case MeshShapeKind::SPHERE:
			return Ref<SphereMesh>(in_mesh).is_valid();
		default:
			return false;
	}
}

// Capsules and cylinders stand along Y, so X and Z need a quarter turn.
static MeshShapeFit fit_upright(const AABB &in_bounds, MeshShapeKind in_kind, MeshShapeAxis in_axis) {
	const int axis = in_axis == MeshShapeAxis::LONGEST ? in_bounds.get_longest_axis_index() : static_cast<int>(in_axis);
	const Vector3 size = in_bounds.get_size();
	const real_t across = size[axis == 0 ? 1 : 0];

	MeshShapeFit fit;
	fit.offset.origin = in_bounds.get_center();
	if (axis == Vector3::AXIS_X) {
		fit.offset.rotate_basis(Vector3(0, 0, 1), Math::PI / 2.0);
	} else if (axis == Vector3::AXIS_Z) {
		fit.offset.rotate_basis(Vector3(1, 0, 0), -Math::PI / 2.0);
	}

	if (in_kind == MeshShapeKind::CAPSULE) {
		fit.shapes.push_back(make_capsule_shape(size[axis], MAX(across / 2.0, MIN_SHAPE_EXTENT)));
	} else {
		fit.shapes.push_back(make_cylinder_shape(MAX(size[axis], MIN_SHAPE_EXTENT), across / 2.0));
	}
	return fit;
}

static MeshShapeFit fit_bounds(const AABB &in_bounds, MeshShapeKind in_kind, MeshShapeAxis in_axis) {
	if (in_kind == MeshShapeKind::CAPSULE || in_kind == MeshShapeKind::CYLINDER) {
		return fit_upright(in_bounds, in_kind, in_axis);
	}

	const Vector3 size = in_bounds.get_size();
	MeshShapeFit fit;
	fit.offset.origin = in_bounds.get_center();
	if (in_kind == MeshShapeKind::SPHERE) {
		fit.shapes.push_back(make_sphere_shape(MAX(size[size.max_axis_index()] / 2.0, MIN_SHAPE_EXTENT)));
	} else {
		fit.shapes.push_back(make_box_shape(size));
	}
	return fit;
}

static Vector<Ref<Shape3D>> decompose(const Ref<Mesh> &in_mesh) {
	Ref<MeshConvexDecompositionSettings> settings;
	settings.instantiate();
	settings->set_max_convex_hulls(32);
	settings->set_max_concavity(0.001);
	return in_mesh->convex_decompose(settings);
}

bool MeshCollisionShapes::has_built_in_shape(const Ref<Mesh> &in_mesh) {
	return is_exact_primitive(in_mesh, MeshShapeKind::BOUNDING_BOX) || is_exact_primitive(in_mesh, MeshShapeKind::CAPSULE) || is_exact_primitive(in_mesh, MeshShapeKind::CYLINDER) || is_exact_primitive(in_mesh, MeshShapeKind::SPHERE);
}

MeshShapeFit MeshCollisionShapes::fit(const Ref<Mesh> &in_mesh, MeshShapeKind in_kind, MeshShapeAxis in_axis) {
	MeshShapeFit result;
	switch (in_kind) {
		case MeshShapeKind::TRIMESH:
			result.shapes.push_back(in_mesh->create_trimesh_shape());
			break;
		case MeshShapeKind::SINGLE_CONVEX:
			result.shapes.push_back(in_mesh->create_convex_shape(true, false));
			break;
		case MeshShapeKind::SIMPLIFIED_CONVEX:
			result.shapes.push_back(in_mesh->create_convex_shape(true, true));
			break;
		case MeshShapeKind::MULTIPLE_CONVEX:
			result.shapes = decompose(in_mesh);
			break;
		case MeshShapeKind::PRIMITIVE:
			if (has_built_in_shape(in_mesh)) {
				result.shapes.push_back(make_built_in_shape(in_mesh));
			}
			break;
		default:
			if (!is_exact_primitive(in_mesh, in_kind)) {
				return fit_bounds(in_mesh->get_aabb(), in_kind, in_axis);
			}
			result.shapes.push_back(make_built_in_shape(in_mesh));
			break;
	}
	return result;
}
