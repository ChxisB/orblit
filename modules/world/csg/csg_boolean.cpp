#include "csg_boolean.h"

#include "core/containers/local_vector.h"

#ifdef DEV_ENABLED
#include "core/io/json.h"
#endif // DEV_ENABLED

#include <cfloat> // FLT_EPSILON

// The layout of one manifold vertex. Manifold interpolates it across every cut.
enum CSGVertexProperty {
	CSG_PROPERTY_POSITION_X,
	CSG_PROPERTY_POSITION_Y,
	CSG_PROPERTY_POSITION_Z,
	CSG_PROPERTY_INVERT,
	CSG_PROPERTY_SMOOTH,
	CSG_PROPERTY_UV_X,
	CSG_PROPERTY_UV_Y,
	CSG_PROPERTY_COUNT,
};

// Manifold winds triangles counter clockwise, and brushes clockwise.
static constexpr int CSG_CORNERS[3] = { 0, 2, 1 };

static manifold::OpType _csg_op_type(CSGShape3D::Operation in_operation) {
	switch (in_operation) {
		case CSGShape3D::OPERATION_SUBTRACTION:
			return manifold::OpType::Subtract;
		case CSGShape3D::OPERATION_INTERSECTION:
			return manifold::OpType::Intersect;
		default:
			return manifold::OpType::Add;
	}
}

static void _csg_append_corner(const CSGBrush::Face &in_face, int in_corner, manifold::MeshGL64 &r_mesh) {
	double vertex[CSG_PROPERTY_COUNT] = {};
	vertex[CSG_PROPERTY_POSITION_X] = in_face.vertices[in_corner].x;
	vertex[CSG_PROPERTY_POSITION_Y] = in_face.vertices[in_corner].y;
	vertex[CSG_PROPERTY_POSITION_Z] = in_face.vertices[in_corner].z;
	vertex[CSG_PROPERTY_INVERT] = in_face.invert ? 1.0 : 0.0;
	vertex[CSG_PROPERTY_SMOOTH] = in_face.smooth ? 1.0 : 0.0;
	vertex[CSG_PROPERTY_UV_X] = in_face.uvs[in_corner].x;
	vertex[CSG_PROPERTY_UV_Y] = in_face.uvs[in_corner].y;

	r_mesh.triVerts.push_back(r_mesh.vertProperties.size() / CSG_PROPERTY_COUNT);
	r_mesh.vertProperties.insert(r_mesh.vertProperties.end(), vertex, vertex + CSG_PROPERTY_COUNT);
}

static CSGBrush::Face _csg_read_face(const manifold::MeshGL64 &in_mesh, size_t in_first, int in_material) {
	CSGBrush::Face face;
	face.material = in_material;
	for (int i = 0; i < 3; i++) {
		const size_t start = in_mesh.triVerts[in_first + CSG_CORNERS[i]] * in_mesh.numProp;
		RETURN_VALUE_IF_MSG(start >= in_mesh.vertProperties.size(), face, "Invalid index into vertex properties");
		const double *vertex = &in_mesh.vertProperties[start];
		face.vertices[i] = Vector3(vertex[CSG_PROPERTY_POSITION_X], vertex[CSG_PROPERTY_POSITION_Y], vertex[CSG_PROPERTY_POSITION_Z]);
		face.uvs[i] = Vector2(vertex[CSG_PROPERTY_UV_X], vertex[CSG_PROPERTY_UV_Y]);
		// All three corners carry the same flags.
		face.smooth = vertex[CSG_PROPERTY_SMOOTH] > 0.5;
		face.invert = vertex[CSG_PROPERTY_INVERT] > 0.5;
	}
	return face;
}

#ifdef DEV_ENABLED
template <typename T>
static Array _csg_array(const std::vector<T> &in_values) {
	Array array;
	for (const T &value : in_values) {
		array.append(value);
	}
	return array;
}

// For reproducing a failed boolean outside the engine.
static String _csg_mesh_as_json(const manifold::MeshGL64 &in_mesh) {
	Dictionary json;
	json["numProp"] = in_mesh.numProp;
	json["vertProperties"] = _csg_array(in_mesh.vertProperties);
	json["triVerts"] = _csg_array(in_mesh.triVerts);
	json["mergeFromVert"] = _csg_array(in_mesh.mergeFromVert);
	json["mergeToVert"] = _csg_array(in_mesh.mergeToVert);
	json["runIndex"] = _csg_array(in_mesh.runIndex);
	json["runOriginalID"] = _csg_array(in_mesh.runOriginalID);
	json["runTransform"] = _csg_array(in_mesh.runTransform);
	json["faceID"] = _csg_array(in_mesh.faceID);
	json["halfedgeTangent"] = _csg_array(in_mesh.halfedgeTangent);
	json["tolerance"] = in_mesh.tolerance;
	return JSON::stringify(json);
}
#endif // DEV_ENABLED

manifold::Manifold CSGBooleanChain::_to_manifold(const CSGBrush &in_brush) {
	// One run of triangles per material, so each is found again after the boolean.
	HashMap<int, LocalVector<const CSGBrush::Face *>> runs;
	for (const CSGBrush::Face &face : in_brush.faces) {
		runs[face.material].push_back(&face);
	}

	manifold::MeshGL64 mesh;
	mesh.numProp = CSG_PROPERTY_COUNT;
	mesh.vertProperties.reserve(in_brush.faces.size() * 3 * CSG_PROPERTY_COUNT);
	for (const KeyValue<int, LocalVector<const CSGBrush::Face *>> &run : runs) {
		mesh.runIndex.push_back(mesh.triVerts.size());
		const uint32_t id = manifold::Manifold::ReserveIDs(1);
		mesh.runOriginalID.push_back(id);
		const bool has_material = run.key >= 0 && run.key < in_brush.materials.size();
		materials.insert(id, has_material ? in_brush.materials[run.key] : Ref<Material>());
		for (const CSGBrush::Face *face : run.value) {
			for (int corner : CSG_CORNERS) {
				_csg_append_corner(*face, corner, mesh);
			}
		}
	}
	// The last run needs its end.
	mesh.runIndex.push_back(mesh.triVerts.size());
	mesh.tolerance = 2 * FLT_EPSILON;
	mesh.Merge();
#ifdef DEV_ENABLED
	print_verbose(_csg_mesh_as_json(mesh));
#endif // DEV_ENABLED
	return manifold::Manifold(mesh);
}

CSGBooleanChain::CSGBooleanChain(const CSGBrush &in_first, CSGShape3D::Operation in_operation) :
		operation(_csg_op_type(in_operation)) {
	batch.push_back(_to_manifold(in_first));
}

void CSGBooleanChain::add(const CSGBrush &in_brush, CSGShape3D::Operation in_operation) {
	const manifold::Manifold next = _to_manifold(in_brush);
	const manifold::OpType next_operation = _csg_op_type(in_operation);
	if (next_operation != operation) {
		// Manifold batches one operation at a time, so close the batch so far.
		batch = { manifold::Manifold::BatchBoolean(batch, operation) };
		operation = next_operation;
	}
	batch.push_back(next);
}

CSGBrush *CSGBooleanChain::build() const {
	const manifold::MeshGL64 mesh = manifold::Manifold::BatchBoolean(batch, operation).GetMeshGL64();
	CSGBrush *result = heap_new(CSGBrush);
	for (size_t run = 0; run + 1 < mesh.runIndex.size(); run++) {
		const int32_t id = run < mesh.runOriginalID.size() ? mesh.runOriginalID[run] : -1;
		const Ref<Material> material = materials.has(id) ? materials[id] : Ref<Material>();
		int index = result->materials.find(material);
		if (index == -1) {
			index = result->materials.size();
			result->materials.push_back(material);
		}
		for (size_t first = mesh.runIndex[run]; first < mesh.runIndex[run + 1]; first += 3) {
			result->faces.push_back(_csg_read_face(mesh, first, index));
		}
	}
	result->_regen_face_aabbs();
	return result;
}
