/**************************************************************************/
/*  mesh_collision_shapes.h                                               */

#pragma once

#include "core/containers/vector.h"
#include "core/math/transform_spatial.h"
#include "scene/resources/mesh.h"
#include "scene/resources/spatial/shape_spatial.h"

// The values are the item ids of the type list in the dialog.
enum class MeshShapeKind {
	TRIMESH,
	SINGLE_CONVEX,
	SIMPLIFIED_CONVEX,
	MULTIPLE_CONVEX,
	BOUNDING_BOX,
	CAPSULE,
	CYLINDER,
	SPHERE,
	PRIMITIVE,
};

// X, Y and Z match Vector3::Axis.
enum class MeshShapeAxis {
	X,
	Y,
	Z,
	LONGEST,
};

struct MeshShapeFit {
	// Empty when the mesh gives no shape of that kind. A failed hull is a null entry.
	Vector<Ref<Shape3D>> shapes;
	// Places the shapes in the mesh's own space.
	Transform3D offset;
};

namespace MeshCollisionShapes {

// True for the box, capsule, cylinder and sphere meshes, which have an exact shape.
[[nodiscard]] bool has_built_in_shape(const Ref<Mesh> &in_mesh);

[[nodiscard]] MeshShapeFit fit(const Ref<Mesh> &in_mesh, MeshShapeKind in_kind, MeshShapeAxis in_axis);

} // namespace MeshCollisionShapes
