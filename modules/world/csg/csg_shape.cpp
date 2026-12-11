/**************************************************************************/
/*  csg_shape.cpp                                                         */

#include "csg_shape.h"

#include "core/config/engine.h"
#include "core/containers/local_vector.h"
#include "core/math/geometry_planar.h"
#include "core/object/callable_mp.h"
#include "core/object/class_registry.h"
#include "scene/resources/mesh_tools.h"
#include "scene/resources/navigation_mesh.h"
#include "scene/resources/spatial/navigation_mesh_source_geometry_data_spatial.h"
#include "scene/stage/stage.h"

#ifndef PHYSICS_SPATIAL_DISABLED
#include "systems/physics_spatial/physics_system_spatial.h"
#include "systems/rendering/rendering_system.h" // Only used for debug collision shapes.
#endif // PHYSICS_SPATIAL_DISABLED

#ifdef DEV_ENABLED
#include "core/io/json.h"
#endif // DEV_ENABLED

#ifndef NAVIGATION_SPATIAL_DISABLED
#include "systems/navigation_spatial/navigation_system_spatial.h"
#endif // NAVIGATION_SPATIAL_DISABLED

#include <manifold/manifold.h>

#include <cfloat> // FLT_EPSILON

#ifndef NAVIGATION_SPATIAL_DISABLED
Callable CSGShape3D::_navmesh_source_geometry_parsing_callback;
RID CSGShape3D::_navmesh_source_geometry_parser;

void CSGShape3D::navmesh_parse_init() {
	RETURN_IF_NULL(NavigationSystem3D::get_singleton());
	if (!_navmesh_source_geometry_parser.is_valid()) {
		_navmesh_source_geometry_parsing_callback = static_callable(&CSGShape3D::navmesh_parse_source_geometry);
		_navmesh_source_geometry_parser = NavigationSystem3D::get_singleton()->source_geometry_parser_create();
		NavigationSystem3D::get_singleton()->source_geometry_parser_set_callback(_navmesh_source_geometry_parser, _navmesh_source_geometry_parsing_callback);
	}
}

void CSGShape3D::navmesh_parse_source_geometry(const Ref<NavigationMesh> &in_navigation_mesh, Ref<NavigationMeshSourceGeometryData3D> in_source_geometry_data, Entity *in_node_arg) {
	CSGShape3D *csgshape3d = Object::cast_to<CSGShape3D>(in_node_arg);

	if (csgshape3d == nullptr) {
		return;
	}

	NavigationMesh::ParsedGeometryType parsed_geometry_type = in_navigation_mesh->get_parsed_geometry_type();

#ifndef PHYSICS_SPATIAL_DISABLED
	bool nav_collision = (parsed_geometry_type == NavigationMesh::PARSED_GEOMETRY_STATIC_COLLIDERS && csgshape3d->is_using_collision() && (csgshape3d->get_collision_layer() & in_navigation_mesh->get_collision_mask()));
#else
	bool nav_collision = false;
#endif // PHYSICS_SPATIAL_DISABLED
	if (parsed_geometry_type == NavigationMesh::PARSED_GEOMETRY_MESH_INSTANCES || nav_collision || parsed_geometry_type == NavigationMesh::PARSED_GEOMETRY_BOTH) {
		Array meshes = csgshape3d->get_meshes();
		if (!meshes.is_empty()) {
			Ref<Mesh> mesh = meshes[1];
			if (mesh.is_valid()) {
				in_source_geometry_data->add_mesh(mesh, csgshape3d->get_global_transform());
			}
		}
	}
}
#endif // NAVIGATION_SPATIAL_DISABLED

#ifndef PHYSICS_SPATIAL_DISABLED
void CSGShape3D::set_use_collision(bool in_enable) {
	if (use_collision == in_enable) {
		return;
	}

	use_collision = in_enable;

	if (!is_inside_stage() || !is_root_shape()) {
		return;
	}

	if (use_collision) {
		root_collision_shape.instantiate();
		root_collision_body = PhysicsSystem3D::get_singleton()->body_create();
		PhysicsSystem3D::get_singleton()->body_set_mode(root_collision_body, PS3DE::BODY_MODE_STATIC);
		PhysicsSystem3D::get_singleton()->body_set_state(root_collision_body, PS3DE::BODY_STATE_TRANSFORM, get_global_transform());
		PhysicsSystem3D::get_singleton()->body_add_shape(root_collision_body, root_collision_shape->get_rid());
		PhysicsSystem3D::get_singleton()->body_set_space(root_collision_body, get_world_3d()->get_space());
		PhysicsSystem3D::get_singleton()->body_attach_object_instance_id(root_collision_body, get_instance_id());
		set_collision_layer(collision_layer);
		set_collision_mask(collision_mask);
		set_collision_priority(collision_priority);
		_make_dirty(); //force update
	} else {
		PhysicsSystem3D::get_singleton()->free_rid(root_collision_body);
		root_collision_body = RID();
		root_collision_shape.unref();
	}
	notify_property_list_changed();
	update_gizmos();
}

bool CSGShape3D::is_using_collision() const {
	return use_collision;
}

void CSGShape3D::set_collision_layer(uint32_t in_layer) {
	collision_layer = in_layer;
	if (root_collision_body.is_valid()) {
		PhysicsSystem3D::get_singleton()->body_set_collision_layer(root_collision_body, in_layer);
	}
}

uint32_t CSGShape3D::get_collision_layer() const {
	return collision_layer;
}

void CSGShape3D::set_collision_mask(uint32_t in_mask_arg) {
	collision_mask = in_mask_arg;
	if (root_collision_body.is_valid()) {
		PhysicsSystem3D::get_singleton()->body_set_collision_mask(root_collision_body, in_mask_arg);
	}
}

uint32_t CSGShape3D::get_collision_mask() const {
	return collision_mask;
}

void CSGShape3D::set_collision_layer_value(int in_layer_number, bool in_value) {
	RETURN_IF_MSG(in_layer_number < 1, "Collision layer number must be between 1 and 32 inclusive.");
	RETURN_IF_MSG(in_layer_number > 32, "Collision layer number must be between 1 and 32 inclusive.");
	uint32_t layer = get_collision_layer();
	if (in_value) {
		layer |= 1 << (in_layer_number - 1);
	} else {
		layer &= ~(1 << (in_layer_number - 1));
	}
	set_collision_layer(layer);
}

bool CSGShape3D::get_collision_layer_value(int in_layer_number) const {
	RETURN_VALUE_IF_MSG(in_layer_number < 1, false, "Collision layer number must be between 1 and 32 inclusive.");
	RETURN_VALUE_IF_MSG(in_layer_number > 32, false, "Collision layer number must be between 1 and 32 inclusive.");
	return get_collision_layer() & (1 << (in_layer_number - 1));
}

void CSGShape3D::set_collision_mask_value(int in_layer_number, bool in_value) {
	RETURN_IF_MSG(in_layer_number < 1, "Collision layer number must be between 1 and 32 inclusive.");
	RETURN_IF_MSG(in_layer_number > 32, "Collision layer number must be between 1 and 32 inclusive.");
	uint32_t mask = get_collision_mask();
	if (in_value) {
		mask |= 1 << (in_layer_number - 1);
	} else {
		mask &= ~(1 << (in_layer_number - 1));
	}
	set_collision_mask(mask);
}

bool CSGShape3D::get_collision_mask_value(int in_layer_number) const {
	RETURN_VALUE_IF_MSG(in_layer_number < 1, false, "Collision layer number must be between 1 and 32 inclusive.");
	RETURN_VALUE_IF_MSG(in_layer_number > 32, false, "Collision layer number must be between 1 and 32 inclusive.");
	return get_collision_mask() & (1 << (in_layer_number - 1));
}

RID CSGShape3D::_get_root_collision_instance() const {
	if (root_collision_body.is_valid()) {
		return root_collision_body;
	} else if (parent_shape) {
		return parent_shape->_get_root_collision_instance();
	}

	return RID();
}

void CSGShape3D::set_collision_priority(real_t in_priority) {
	collision_priority = in_priority;
	if (root_collision_body.is_valid()) {
		PhysicsSystem3D::get_singleton()->body_set_collision_priority(root_collision_body, in_priority);
	}
}

real_t CSGShape3D::get_collision_priority() const {
	return collision_priority;
}
#endif // PHYSICS_SPATIAL_DISABLED

void CSGShape3D::set_autosmooth(bool in_smooth) {
	autosmooth = in_smooth;
	_make_dirty();
	notify_property_list_changed();
}

bool CSGShape3D::is_autosmooth() const {
	return autosmooth;
}

void CSGShape3D::set_smoothing_angle(const float in_angle) {
	smoothing_angle = in_angle;
	_make_dirty();
}

float CSGShape3D::get_smoothing_angle() const {
	return smoothing_angle;
}

bool CSGShape3D::is_root_shape() const {
	return !parent_shape;
}

void CSGShape3D::_make_dirty(bool in_parent_removing) {
#ifndef PHYSICS_SPATIAL_DISABLED
	if ((in_parent_removing || is_root_shape()) && !dirty) {
		member_callable(this, &CSGShape3D::update_shape).call_deferred(); // Must be deferred; otherwise, is_root_shape() will use the previous parent.
	}
#endif // PHYSICS_SPATIAL_DISABLED

	if (!is_root_shape()) {
		parent_shape->_make_dirty();
	}
#ifndef PHYSICS_SPATIAL_DISABLED
	else if (!dirty) {
		member_callable(this, &CSGShape3D::update_shape).call_deferred();
	}
#endif // PHYSICS_SPATIAL_DISABLED

	dirty = true;
}

enum ManifoldProperty {
	MANIFOLD_PROPERTY_POSITION_X = 0,
	MANIFOLD_PROPERTY_POSITION_Y,
	MANIFOLD_PROPERTY_POSITION_Z,
	MANIFOLD_PROPERTY_INVERT,
	MANIFOLD_PROPERTY_SMOOTH_GROUP,
	MANIFOLD_PROPERTY_UV_X_0,
	MANIFOLD_PROPERTY_UV_Y_0,
	MANIFOLD_PROPERTY_MAX
};

static void _unpack_manifold(
		const manifold::Manifold &in_manifold,
		const HashMap<int32_t, Ref<Material>> &in_mesh_materials,
		CSGBrush *out_mesh_merge) {
	manifold::MeshGL64 mesh = in_manifold.GetMeshGL64();

	constexpr int32_t order[3] = { 0, 2, 1 };

	for (size_t run_i = 0; run_i < mesh.runIndex.size() - 1; run_i++) {
		uint32_t original_id = -1;
		if (run_i < mesh.runOriginalID.size()) {
			original_id = mesh.runOriginalID[run_i];
		}

		Ref<Material> material;
		if (in_mesh_materials.has(original_id)) {
			material = in_mesh_materials[original_id];
		}
		// Find or reserve a material ID in the brush.
		int32_t material_id = out_mesh_merge->materials.find(material);
		if (material_id == -1) {
			material_id = out_mesh_merge->materials.size();
			out_mesh_merge->materials.push_back(material);
		}

		size_t begin = mesh.runIndex[run_i];
		size_t end = mesh.runIndex[run_i + 1];
		for (size_t vert_i = begin; vert_i < end; vert_i += 3) {
			CSGBrush::Face face;
			face.material = material_id;
			int32_t first_property_index = mesh.triVerts[vert_i + order[0]];
			face.smooth = mesh.vertProperties[first_property_index * mesh.numProp + MANIFOLD_PROPERTY_SMOOTH_GROUP] > 0.5f;
			face.invert = mesh.vertProperties[first_property_index * mesh.numProp + MANIFOLD_PROPERTY_INVERT] > 0.5f;

			for (int32_t tri_order_i = 0; tri_order_i < 3; tri_order_i++) {
				int32_t property_i = mesh.triVerts[vert_i + order[tri_order_i]];
				RETURN_IF_MSG(property_i * mesh.numProp >= mesh.vertProperties.size(), "Invalid index into vertex properties");
				face.vertices[tri_order_i] = Vector3(
						mesh.vertProperties[property_i * mesh.numProp + MANIFOLD_PROPERTY_POSITION_X],
						mesh.vertProperties[property_i * mesh.numProp + MANIFOLD_PROPERTY_POSITION_Y],
						mesh.vertProperties[property_i * mesh.numProp + MANIFOLD_PROPERTY_POSITION_Z]);
				face.uvs[tri_order_i] = Vector2(
						mesh.vertProperties[property_i * mesh.numProp + MANIFOLD_PROPERTY_UV_X_0],
						mesh.vertProperties[property_i * mesh.numProp + MANIFOLD_PROPERTY_UV_Y_0]);
			}
			out_mesh_merge->faces.push_back(face);
		}
	}

	out_mesh_merge->_regen_face_aabbs();
}

#ifdef DEV_ENABLED
static String _export_meshgl_as_json(const manifold::MeshGL64 &in_mesh) {
	Dictionary mesh_dict;
	mesh_dict["numProp"] = in_mesh.numProp;

	Array vert_properties;
	for (const double &val : in_mesh.vertProperties) {
		vert_properties.append(val);
	}
	mesh_dict["vertProperties"] = vert_properties;

	Array tri_verts;
	for (const uint64_t &val : in_mesh.triVerts) {
		tri_verts.append(val);
	}
	mesh_dict["triVerts"] = tri_verts;

	Array merge_from_vert;
	for (const uint64_t &val : in_mesh.mergeFromVert) {
		merge_from_vert.append(val);
	}
	mesh_dict["mergeFromVert"] = merge_from_vert;

	Array merge_to_vert;
	for (const uint64_t &val : in_mesh.mergeToVert) {
		merge_to_vert.append(val);
	}
	mesh_dict["mergeToVert"] = merge_to_vert;

	Array run_index;
	for (const uint64_t &val : in_mesh.runIndex) {
		run_index.append(val);
	}
	mesh_dict["runIndex"] = run_index;

	Array run_original_id;
	for (const uint32_t &val : in_mesh.runOriginalID) {
		run_original_id.append(val);
	}
	mesh_dict["runOriginalID"] = run_original_id;

	Array run_transform;
	for (const double &val : in_mesh.runTransform) {
		run_transform.append(val);
	}
	mesh_dict["runTransform"] = run_transform;

	Array face_id;
	for (const uint64_t &val : in_mesh.faceID) {
		face_id.append(val);
	}
	mesh_dict["faceID"] = face_id;

	Array halfedge_tangent;
	for (const double &val : in_mesh.halfedgeTangent) {
		halfedge_tangent.append(val);
	}
	mesh_dict["halfedgeTangent"] = halfedge_tangent;

	mesh_dict["tolerance"] = in_mesh.tolerance;

	String json_string = JSON::stringify(mesh_dict);
	return json_string;
}
#endif // DEV_ENABLED

static void _pack_manifold(
		const CSGBrush *const in_mesh_merge,
		manifold::Manifold &out_manifold,
		HashMap<int32_t, Ref<Material>> &in_mesh_materials,
		CSGShape3D *in_csg_shape) {
	RETURN_IF_NULL_MSG(in_mesh_merge, "p_mesh_merge is null");
	RETURN_IF_NULL_MSG(in_csg_shape, "p_shape is null");
	HashMap<uint32_t, Vector<CSGBrush::Face>> faces_by_material;
	for (int face_i = 0; face_i < in_mesh_merge->faces.size(); face_i++) {
		const CSGBrush::Face &face = in_mesh_merge->faces[face_i];
		faces_by_material[face.material].push_back(face);
	}

	manifold::MeshGL64 mesh;
	mesh.numProp = MANIFOLD_PROPERTY_MAX;
	mesh.runOriginalID.reserve(faces_by_material.size());
	mesh.runIndex.reserve(faces_by_material.size() + 1);
	mesh.vertProperties.reserve(in_mesh_merge->faces.size() * 3 * MANIFOLD_PROPERTY_MAX);

	// Make a run of triangles for each material.
	for (const KeyValue<uint32_t, Vector<CSGBrush::Face>> &E : faces_by_material) {
		const uint32_t material_id = E.key;
		const Vector<CSGBrush::Face> &faces = E.value;
		mesh.runIndex.push_back(mesh.triVerts.size());

		// Associate the material with an ID.
		uint32_t reserved_id = out_manifold.ReserveIDs(1);
		mesh.runOriginalID.push_back(reserved_id);
		Ref<Material> material;
		if (material_id < in_mesh_merge->materials.size()) {
			material = in_mesh_merge->materials[material_id];
		}

		in_mesh_materials.insert(reserved_id, material);
		for (const CSGBrush::Face &face : faces) {
			for (int32_t tri_order_i = 0; tri_order_i < 3; tri_order_i++) {
				constexpr int32_t order[3] = { 0, 2, 1 };
				int i = order[tri_order_i];

				mesh.triVerts.push_back(mesh.vertProperties.size() / MANIFOLD_PROPERTY_MAX);

				size_t begin = mesh.vertProperties.size();
				mesh.vertProperties.resize(mesh.vertProperties.size() + MANIFOLD_PROPERTY_MAX);
				// Add the vertex properties.
				// Use CSGBrush constants rather than push_back for clarity.
				double *vert = &mesh.vertProperties[begin];
				vert[MANIFOLD_PROPERTY_POSITION_X] = face.vertices[i].x;
				vert[MANIFOLD_PROPERTY_POSITION_Y] = face.vertices[i].y;
				vert[MANIFOLD_PROPERTY_POSITION_Z] = face.vertices[i].z;
				vert[MANIFOLD_PROPERTY_UV_X_0] = face.uvs[i].x;
				vert[MANIFOLD_PROPERTY_UV_Y_0] = face.uvs[i].y;
				vert[MANIFOLD_PROPERTY_SMOOTH_GROUP] = face.smooth ? 1.0f : 0.0f;
				vert[MANIFOLD_PROPERTY_INVERT] = face.invert ? 1.0f : 0.0f;
			}
		}
	}
	// runIndex needs an explicit end value.
	mesh.runIndex.push_back(mesh.triVerts.size());
	mesh.tolerance = 2 * FLT_EPSILON;
	RETURN_IF_MSG(mesh.vertProperties.size() % mesh.numProp != 0, "Invalid vertex properties size.");
	mesh.Merge();
#ifdef DEV_ENABLED
	print_verbose(_export_meshgl_as_json(mesh));
#endif // DEV_ENABLED
	out_manifold = manifold::Manifold(mesh);
}

struct ManifoldOperation {
	manifold::Manifold manifold;
	manifold::OpType operation;
	static manifold::OpType convert_csg_op(CSGShape3D::Operation op) {
		switch (op) {
			case CSGShape3D::OPERATION_SUBTRACTION:
				return manifold::OpType::Subtract;
			case CSGShape3D::OPERATION_INTERSECTION:
				return manifold::OpType::Intersect;
			default:
				return manifold::OpType::Add;
		}
	}
	ManifoldOperation() :
			operation(manifold::OpType::Add) {}
	ManifoldOperation(const manifold::Manifold &m, manifold::OpType op) :
			manifold(m), operation(op) {}
};

CSGBrush *CSGShape3D::_get_brush() {
	if (!dirty) {
		return brush;
	}
	heap_delete(brush);
	brush = nullptr;
	CSGBrush *n = _build_brush();
	HashMap<int32_t, Ref<Material>> mesh_materials;
	manifold::Manifold root_manifold;
	_pack_manifold(n, root_manifold, mesh_materials, this);
	manifold::OpType current_op = ManifoldOperation::convert_csg_op(get_operation());
	std::vector<manifold::Manifold> manifolds;
	manifolds.push_back(root_manifold);
	for (int i = 0; i < get_child_count(); i++) {
		CSGShape3D *child = Object::cast_to<CSGShape3D>(get_child(i));
		if (!child || !child->is_visible()) {
			continue;
		}
		CSGBrush *child_brush = child->_get_brush();
		if (!child_brush) {
			continue;
		}
		CSGBrush transformed_brush;
		transformed_brush.copy_from(*child_brush, child->get_transform());
		manifold::Manifold child_manifold;
		_pack_manifold(&transformed_brush, child_manifold, mesh_materials, child);
		manifold::OpType child_operation = ManifoldOperation::convert_csg_op(child->get_operation());
		if (child_operation != current_op) {
			manifold::Manifold result = manifold::Manifold::BatchBoolean(manifolds, current_op);
			manifolds.clear();
			manifolds.push_back(result);
			current_op = child_operation;
		}
		manifolds.push_back(child_manifold);
	}
	if (!manifolds.empty()) {
		manifold::Manifold manifold_result = manifold::Manifold::BatchBoolean(manifolds, current_op);
		heap_delete(n);
		n = heap_new(CSGBrush);
		_unpack_manifold(manifold_result, mesh_materials, n);
	}
	AABB aabb;
	if (n && !n->faces.is_empty()) {
		aabb.position = n->faces[0].vertices[0];
		for (const CSGBrush::Face &face : n->faces) {
			for (int i = 0; i < 3; ++i) {
				aabb.expand_to(face.vertices[i]);
			}
		}
	}
	node_aabb = aabb;
	brush = n;
	dirty = false;
	update_configuration_warnings();
	return brush;
}

static void _generate_tangents_unindexed(float *in_tangents_arg, size_t in_count, const Vector3 *in_positions, const Vector3 *in_normals, const Vector2 *in_uvs) {
	RETURN_IF(in_count % 3 != 0);

	if (in_count == 0) {
		return;
	}

	// We can't operate on input arrays directly because in double-precision builds, vectors use double components
	// So we convert the inputs to single precision floats before generating tangents.
	LocalVector<MeshTools::TangentVertex> tangent_vertices;
	tangent_vertices.resize(in_count);

	for (size_t i = 0; i < in_count; i++) {
		MeshTools::TangentVertex &tangent_vertex = tangent_vertices[i];

		tangent_vertex.position[0] = in_positions[i].x;
		tangent_vertex.position[1] = in_positions[i].y;
		tangent_vertex.position[2] = in_positions[i].z;
		tangent_vertex.normal[0] = in_normals[i].x;
		tangent_vertex.normal[1] = in_normals[i].y;
		tangent_vertex.normal[2] = in_normals[i].z;
		tangent_vertex.uv[0] = in_uvs[i].x;
		tangent_vertex.uv[1] = in_uvs[i].y;
	}

	MeshTools::generate_tangents(in_tangents_arg, tangent_vertices);
}

void CSGShape3D::update_shape() {
	if (!is_root_shape()) {
		return;
	}

	set_base(RID());
	root_mesh.unref(); //byebye root mesh

	CSGBrush *n = _get_brush();
	RETURN_IF_NULL_MSG(n, "Cannot get CSGBrush.");

	Vector<int> face_count;
	face_count.resize(n->materials.size() + 1);
	face_count.fill(0);

	Vector<ShapeUpdateSurface> surfaces;
	surfaces.resize(face_count.size());

	if (autosmooth) {
		_build_surfaces_smoothed(n, surfaces, face_count);
	} else {
		_build_surfaces_default(n, surfaces, face_count);
	}

	root_mesh.instantiate();
	//create surfaces

	for (int i = 0; i < surfaces.size(); i++) {
		// calculate tangents for this surface
		if (calculate_tangents) {
			ShapeUpdateSurface &surface = surfaces.write[i];

			_generate_tangents_unindexed(surface.tansw, surface.vertices.size(), surface.verticesw, surface.normalsw, surface.uvsw);
		}

		if (surfaces[i].last_added == 0) {
			continue;
		}

		// and convert to surface array
		Array array;
		array.resize(Mesh::ARRAY_MAX);

		array[Mesh::ARRAY_VERTEX] = surfaces[i].vertices;
		array[Mesh::ARRAY_NORMAL] = surfaces[i].normals;
		array[Mesh::ARRAY_TEX_UV] = surfaces[i].uvs;
		if (calculate_tangents) {
			array[Mesh::ARRAY_TANGENT] = surfaces[i].tans;
		}

		int idx = root_mesh->get_surface_count();
		root_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, array);
		root_mesh->surface_set_material(idx, surfaces[i].material);
	}

	set_base(root_mesh->get_rid());

	update_gizmos();

#ifndef PHYSICS_SPATIAL_DISABLED
	_update_collision_faces();
#endif // PHYSICS_SPATIAL_DISABLED
}

void CSGShape3D::_build_surfaces_smoothed(CSGBrush *in_brush, Vector<CSGShape3D::ShapeUpdateSurface> &out_surfaces, Vector<int> &out_face_count) {
	Vector<Vector3> smooth_faces;
	LocalVector<Vector3> smooth_vertex;
	smooth_faces.resize(in_brush->faces.size());
	smooth_vertex.resize(in_brush->faces.size() * 3);

	Vector3 *smooth_faces_ptrw = smooth_faces.ptrw();
	int *face_count_ptrw = out_face_count.ptrw();

	for (int i = 0; i < in_brush->faces.size(); i++) {
		int mat = in_brush->faces[i].material;
		CONTINUE_IF(mat < -1 || mat >= out_face_count.size());
		int idx = mat == -1 ? out_face_count.size() - 1 : mat;

		Plane p(in_brush->faces[i].vertices[0], in_brush->faces[i].vertices[1], in_brush->faces[i].vertices[2]);

		smooth_faces_ptrw[i] = p.normal;
		// Not sure if resize populates the LocalVector.
		smooth_vertex[i * 3 + 0] = Vector3(p.normal);
		smooth_vertex[i * 3 + 1] = Vector3(p.normal);
		smooth_vertex[i * 3 + 2] = Vector3(p.normal);
		// We could use a AHashMap Vector3, int to store the number of connections of each vertex position and end the loop earlier. But I'm not sure if the performance gains outweigh the cost.
		face_count_ptrw[idx]++;
	}

	const Vector3 *smooth_faces_ptr = smooth_faces.ptr();
	const int smooth_faces_size = smooth_faces.size();

	// We could add a `use_groups` property later to only apply autosmooth on smooth faces or respect smoothing groups in some way.
	if (smoothing_angle > 0.1) {
		float smooth_angle_rad = Math::cos(Math::deg_to_rad(smoothing_angle));
		for (int i = 0; i < smooth_faces_size; i++) {
			for (int k = 0; k < 3; k++) {
				int curr_vert = i * 3 + k;
				// Skip the other vertices of the face as they will never occupy the same position.
				Vector3 vert_a = in_brush->faces[i].vertices[k];
				for (int j = i + 1; j < smooth_faces_size; j++) {
					// Compare the angles of faces instead of vertices.
					if (smooth_faces_ptr[i].dot(smooth_faces_ptr[j]) > smooth_angle_rad) {
						for (int h = 0; h < 3; h++) {
							Vector3 vert_b = in_brush->faces[j].vertices[h];
							if (vert_a == vert_b) {
								int curr_j = j * 3 + h;
								smooth_vertex[curr_vert] += smooth_faces_ptr[j];
								smooth_vertex[curr_j] += smooth_faces_ptr[i];
								// Skip the other 2 vertices as only one vertex of each face can connect with one vertex of other face.
								break;
							}
						}
					}
				}
				smooth_vertex[curr_vert].normalize();
			}
		}
	}

	//create arrays
	for (int i = 0; i < out_surfaces.size(); i++) {
		out_surfaces.write[i].vertices.resize(out_face_count[i] * 3);
		out_surfaces.write[i].normals.resize(out_face_count[i] * 3);
		out_surfaces.write[i].uvs.resize(out_face_count[i] * 3);
		if (calculate_tangents) {
			out_surfaces.write[i].tans.resize(out_face_count[i] * 3 * 4);
		}
		out_surfaces.write[i].last_added = 0;

		if (i != out_surfaces.size() - 1) {
			out_surfaces.write[i].material = in_brush->materials[i];
		}

		out_surfaces.write[i].verticesw = out_surfaces.write[i].vertices.ptrw();
		out_surfaces.write[i].normalsw = out_surfaces.write[i].normals.ptrw();
		out_surfaces.write[i].uvsw = out_surfaces.write[i].uvs.ptrw();
		if (calculate_tangents) {
			out_surfaces.write[i].tansw = out_surfaces.write[i].tans.ptrw();
		}
	}

	//fill arrays
	{
		for (int i = 0; i < in_brush->faces.size(); i++) {
			int order[3] = { 0, 1, 2 };

			if (in_brush->faces[i].invert) {
				SWAP(order[1], order[2]);
			}

			int mat = in_brush->faces[i].material;
			CONTINUE_IF(mat < -1 || mat >= out_face_count.size());
			int idx = mat == -1 ? out_face_count.size() - 1 : mat;

			int last = out_surfaces[idx].last_added;

			int face_pos_i = i * 3;

			for (int j = 0; j < 3; j++) {
				Vector3 v = in_brush->faces[i].vertices[j];

				Vector3 normal = smooth_vertex[face_pos_i + j];

				if (in_brush->faces[i].invert) {
					normal = -normal;
				}

				int k = last + order[j];
				out_surfaces[idx].verticesw[k] = v;
				out_surfaces[idx].uvsw[k] = in_brush->faces[i].uvs[j];
				out_surfaces[idx].normalsw[k] = normal;

				if (calculate_tangents) {
					// zero out our tangents for now
					k *= 4;
					out_surfaces[idx].tansw[k++] = 0.0;
					out_surfaces[idx].tansw[k++] = 0.0;
					out_surfaces[idx].tansw[k++] = 0.0;
					out_surfaces[idx].tansw[k++] = 0.0;
				}
			}

			out_surfaces.write[idx].last_added += 3;
		}
	}
}

void CSGShape3D::_build_surfaces_default(CSGBrush *in_brush, Vector<CSGShape3D::ShapeUpdateSurface> &out_surfaces, Vector<int> &out_face_count) {
	AHashMap<Vector3, Vector3> vec_map;
	vec_map.reserve(in_brush->faces.size() * 3);

	for (int i = 0; i < in_brush->faces.size(); i++) {
		int mat = in_brush->faces[i].material;
		CONTINUE_IF(mat < -1 || mat >= out_face_count.size());
		int idx = mat == -1 ? out_face_count.size() - 1 : mat;

		if (in_brush->faces[i].smooth) {
			Plane p(in_brush->faces[i].vertices[0], in_brush->faces[i].vertices[1], in_brush->faces[i].vertices[2]);

			for (int j = 0; j < 3; j++) {
				Vector3 v = in_brush->faces[i].vertices[j];
				Vector3 *vec = vec_map.getptr(v);
				if (vec) {
					*vec += p.normal;
				} else {
					vec_map.insert(v, p.normal);
				}
			}
		}

		out_face_count.write[idx]++;
	}

	//create arrays
	for (int i = 0; i < out_surfaces.size(); i++) {
		out_surfaces.write[i].vertices.resize(out_face_count[i] * 3);
		out_surfaces.write[i].normals.resize(out_face_count[i] * 3);
		out_surfaces.write[i].uvs.resize(out_face_count[i] * 3);
		if (calculate_tangents) {
			out_surfaces.write[i].tans.resize(out_face_count[i] * 3 * 4);
		}
		out_surfaces.write[i].last_added = 0;

		if (i != out_surfaces.size() - 1) {
			out_surfaces.write[i].material = in_brush->materials[i];
		}

		out_surfaces.write[i].verticesw = out_surfaces.write[i].vertices.ptrw();
		out_surfaces.write[i].normalsw = out_surfaces.write[i].normals.ptrw();
		out_surfaces.write[i].uvsw = out_surfaces.write[i].uvs.ptrw();
		if (calculate_tangents) {
			out_surfaces.write[i].tansw = out_surfaces.write[i].tans.ptrw();
		}
	}

	//fill arrays
	{
		for (int i = 0; i < in_brush->faces.size(); i++) {
			int order[3] = { 0, 1, 2 };

			if (in_brush->faces[i].invert) {
				SWAP(order[1], order[2]);
			}

			int mat = in_brush->faces[i].material;
			CONTINUE_IF(mat < -1 || mat >= out_face_count.size());
			int idx = mat == -1 ? out_face_count.size() - 1 : mat;

			int last = out_surfaces[idx].last_added;

			Plane p(in_brush->faces[i].vertices[0], in_brush->faces[i].vertices[1], in_brush->faces[i].vertices[2]);

			for (int j = 0; j < 3; j++) {
				Vector3 v = in_brush->faces[i].vertices[j];

				Vector3 normal = p.normal;

				if (in_brush->faces[i].smooth) {
					Vector3 *ptr = vec_map.getptr(v);
					if (ptr) {
						normal = ptr->normalized();
					}
				}

				if (in_brush->faces[i].invert) {
					normal = -normal;
				}

				int k = last + order[j];
				out_surfaces[idx].verticesw[k] = v;
				out_surfaces[idx].uvsw[k] = in_brush->faces[i].uvs[j];
				out_surfaces[idx].normalsw[k] = normal;

				if (calculate_tangents) {
					// zero out our tangents for now
					k *= 4;
					out_surfaces[idx].tansw[k++] = 0.0;
					out_surfaces[idx].tansw[k++] = 0.0;
					out_surfaces[idx].tansw[k++] = 0.0;
					out_surfaces[idx].tansw[k++] = 0.0;
				}
			}

			out_surfaces.write[idx].last_added += 3;
		}
	}
}

void CSGShape3D::_physics_debug_changed() {
#if defined(DEBUG_ENABLED) && !defined(PHYSICS_SPATIAL_DISABLED)
	if (_is_debug_collision_shape_visible()) {
		_update_debug_collision_shape();
	} else {
		_clear_debug_collision_shape();
	}
#endif
}

Ref<ArrayMesh> CSGShape3D::bake_static_mesh() {
	Ref<ArrayMesh> baked_mesh;
	if (is_root_shape() && root_mesh.is_valid()) {
		baked_mesh = root_mesh;
	}
	return baked_mesh;
}

#ifndef PHYSICS_SPATIAL_DISABLED
Vector<Vector3> CSGShape3D::_get_brush_collision_faces() {
	Vector<Vector3> collision_faces;
	CSGBrush *n = _get_brush();
	RETURN_VALUE_IF_NULL_MSG(n, collision_faces, "Cannot get CSGBrush.");
	collision_faces.resize(n->faces.size() * 3);
	Vector3 *collision_faces_ptrw = collision_faces.ptrw();

	for (int i = 0; i < n->faces.size(); i++) {
		int order[3] = { 0, 1, 2 };

		if (n->faces[i].invert) {
			SWAP(order[1], order[2]);
		}

		collision_faces_ptrw[i * 3 + 0] = n->faces[i].vertices[order[0]];
		collision_faces_ptrw[i * 3 + 1] = n->faces[i].vertices[order[1]];
		collision_faces_ptrw[i * 3 + 2] = n->faces[i].vertices[order[2]];
	}

	return collision_faces;
}

void CSGShape3D::_update_collision_faces() {
	if (use_collision && is_root_shape() && root_collision_shape.is_valid()) {
		root_collision_shape->set_faces(_get_brush_collision_faces());

		if (_is_debug_collision_shape_visible()) {
			_update_debug_collision_shape();
		}
	}
}

Ref<ConcavePolygonShape3D> CSGShape3D::bake_collision_shape() {
	Ref<ConcavePolygonShape3D> baked_collision_shape;
	if (is_root_shape() && root_collision_shape.is_valid()) {
		baked_collision_shape.instantiate();
		baked_collision_shape->set_faces(root_collision_shape->get_faces());
	} else if (is_root_shape()) {
		baked_collision_shape.instantiate();
		baked_collision_shape->set_faces(_get_brush_collision_faces());
	}
	return baked_collision_shape;
}

bool CSGShape3D::_is_debug_collision_shape_visible() {
	return !Engine::get_singleton()->is_editor_hint() && is_inside_stage() && PhysicsSystem3D::get_singleton()->debug_is_enabled();
}

void CSGShape3D::_update_debug_collision_shape() {
	if (!use_collision || !is_root_shape() || root_collision_shape.is_null() || !_is_debug_collision_shape_visible()) {
		return;
	}

	RETURN_IF_NULL(RenderingSystem::get_singleton());

	if (root_collision_debug_instance.is_null()) {
		root_collision_debug_instance = RS::get_singleton()->instance_create();
	}

	Ref<Mesh> debug_mesh = root_collision_shape->get_debug_mesh();
	RS::get_singleton()->instance_set_scenario(root_collision_debug_instance, get_world_3d()->get_scenario());
	RS::get_singleton()->instance_set_base(root_collision_debug_instance, debug_mesh->get_rid());
	RS::get_singleton()->instance_set_transform(root_collision_debug_instance, get_global_transform());
}

void CSGShape3D::_clear_debug_collision_shape() {
	if (root_collision_debug_instance.is_valid()) {
		RS::get_singleton()->free_rid(root_collision_debug_instance);
		root_collision_debug_instance = RID();
	}
}

void CSGShape3D::_on_transform_changed() {
	if (root_collision_debug_instance.is_valid() && !debug_shape_old_transform.is_equal_approx(get_global_transform())) {
		debug_shape_old_transform = get_global_transform();
		RS::get_singleton()->instance_set_transform(root_collision_debug_instance, debug_shape_old_transform);
	}
}
#endif // PHYSICS_SPATIAL_DISABLED

AABB CSGShape3D::get_aabb() const {
	return node_aabb;
}

Vector<Vector3> CSGShape3D::get_brush_faces() {
	RETURN_VALUE_IF(!is_inside_stage(), Vector<Vector3>());
	CSGBrush *b = _get_brush();
	if (!b) {
		return Vector<Vector3>();
	}

	Vector<Vector3> faces;
	int fc = b->faces.size();
	faces.resize(fc * 3);
	{
		Vector3 *w = faces.ptrw();
		for (int i = 0; i < fc; i++) {
			w[i * 3 + 0] = b->faces[i].vertices[0];
			w[i * 3 + 1] = b->faces[i].vertices[1];
			w[i * 3 + 2] = b->faces[i].vertices[2];
		}
	}

	return faces;
}

void CSGShape3D::_notification(int in_what) {
	switch (in_what) {
		case NOTIFICATION_PARENTED: {
			Entity *parentn = get_parent();
			if (parentn) {
				parent_shape = Object::cast_to<CSGShape3D>(parentn);
				if (parent_shape) {
					set_base(RID());
					root_mesh.unref();
				}
			}
			if (!brush || parent_shape) {
				// Update this node if uninitialized, or both this node and its new parent if it gets added to another CSG shape
				_make_dirty();
			}
			last_visible = is_visible();
		} break;

		case NOTIFICATION_UNPARENTED: {
			if (!is_root_shape()) {
				// Update this node and its previous parent only if it's currently being removed from another CSG shape
				_make_dirty(true); // Must be forced since is_root_shape() uses the previous parent
			}
			parent_shape = nullptr;
		} break;

		case NOTIFICATION_CHILD_ORDER_CHANGED: {
			_make_dirty();
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			if (!is_root_shape() && last_visible != is_visible()) {
				// Update this node's parent only if its own visibility has changed, not the visibility of parent nodes
				parent_shape->_make_dirty();
			}
			last_visible = is_visible();
		} break;

		case NOTIFICATION_LOCAL_TRANSFORM_CHANGED: {
			if (!is_root_shape()) {
				// Update this node's parent only if its own transformation has changed, not the transformation of parent nodes
				parent_shape->_make_dirty();
			}
		} break;

#ifndef PHYSICS_SPATIAL_DISABLED
		case NOTIFICATION_ENTER_STAGE: {
			if (use_collision && is_root_shape()) {
				root_collision_shape.instantiate();
				root_collision_body = PhysicsSystem3D::get_singleton()->body_create();
				PhysicsSystem3D::get_singleton()->body_set_mode(root_collision_body, PS3DE::BODY_MODE_STATIC);
				PhysicsSystem3D::get_singleton()->body_set_state(root_collision_body, PS3DE::BODY_STATE_TRANSFORM, get_global_transform());
				PhysicsSystem3D::get_singleton()->body_add_shape(root_collision_body, root_collision_shape->get_rid());
				PhysicsSystem3D::get_singleton()->body_set_space(root_collision_body, get_world_3d()->get_space());
				PhysicsSystem3D::get_singleton()->body_attach_object_instance_id(root_collision_body, get_instance_id());
				set_collision_layer(collision_layer);
				set_collision_mask(collision_mask);
				set_collision_priority(collision_priority);
				debug_shape_old_transform = get_global_transform();
				_make_dirty();
			}
		} break;

		case NOTIFICATION_EXIT_STAGE: {
			if (use_collision && is_root_shape() && root_collision_body.is_valid()) {
				PhysicsSystem3D::get_singleton()->free_rid(root_collision_body);
				root_collision_body = RID();
				root_collision_shape.unref();
				_clear_debug_collision_shape();
			}
		} break;

		case NOTIFICATION_TRANSFORM_CHANGED: {
			if (use_collision && is_root_shape() && root_collision_body.is_valid()) {
				PhysicsSystem3D::get_singleton()->body_set_state(root_collision_body, PS3DE::BODY_STATE_TRANSFORM, get_global_transform());
			}
			_on_transform_changed();
		} break;
#endif // PHYSICS_SPATIAL_DISABLED
	}
}

void CSGShape3D::set_operation(Operation in_operation) {
	operation = in_operation;
	_make_dirty();
	update_gizmos();
}

CSGShape3D::Operation CSGShape3D::get_operation() const {
	return operation;
}

void CSGShape3D::set_calculate_tangents(bool in_calculate_tangents) {
	calculate_tangents = in_calculate_tangents;
	_make_dirty();
}

bool CSGShape3D::is_calculating_tangents() const {
	return calculate_tangents;
}

void CSGShape3D::_validate_property(PropertyInfo &in_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}

	if (in_property.name == "smoothing_angle") {
		if (!autosmooth || (is_inside_stage() && !is_root_shape())) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	}

	if (in_property.name == "autosmooth") {
		if (is_inside_stage() && !is_root_shape()) {
			in_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	}

	bool is_collision_prefixed = in_property.name.begins_with("collision_");
	if ((is_collision_prefixed || in_property.name.begins_with("use_collision")) && is_inside_stage() && !is_root_shape()) {
		//hide collision if not root
		in_property.usage = PROPERTY_USAGE_NO_EDITOR;
	} else if (is_collision_prefixed && !bool(get("use_collision"))) {
		in_property.usage = PROPERTY_USAGE_NO_EDITOR;
	}
}

Array CSGShape3D::get_meshes() const {
	if (root_mesh.is_valid()) {
		Array arr;
		arr.resize(2);
		arr[0] = Transform3D();
		arr[1] = root_mesh;
		return arr;
	}

	return Array();
}

PackedStringArray CSGShape3D::get_configuration_warnings() const {
	PackedStringArray warnings = Entity::get_configuration_warnings();
	const CSGShape3D *current_shape = this;
	while (current_shape) {
		if (!current_shape->brush || current_shape->brush->faces.is_empty()) {
			warnings.push_back(RTR("The CSGShape3D has an empty shape.\nCSGShape3D empty shapes typically occur because the mesh is not manifold.\nA manifold mesh forms a solid object without gaps, holes, or loose edges.\nEach edge must be a member of exactly two faces."));
			break;
		}
		current_shape = current_shape->parent_shape;
	}
	return warnings;
}

Ref<TriangleMesh> CSGShape3D::generate_triangle_mesh() const {
	if (root_mesh.is_valid()) {
		return root_mesh->generate_triangle_mesh();
	}
	return Ref<TriangleMesh>();
}

void CSGShape3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("is_root_shape"), &CSGShape3D::is_root_shape);

	ClassRegistry::bind_method(D_METHOD("set_operation", "operation"), &CSGShape3D::set_operation);
	ClassRegistry::bind_method(D_METHOD("get_operation"), &CSGShape3D::get_operation);

#ifndef PHYSICS_SPATIAL_DISABLED
	ClassRegistry::bind_method(D_METHOD("set_use_collision", "operation"), &CSGShape3D::set_use_collision);
	ClassRegistry::bind_method(D_METHOD("is_using_collision"), &CSGShape3D::is_using_collision);

	ClassRegistry::bind_method(D_METHOD("set_collision_layer", "layer"), &CSGShape3D::set_collision_layer);
	ClassRegistry::bind_method(D_METHOD("get_collision_layer"), &CSGShape3D::get_collision_layer);

	ClassRegistry::bind_method(D_METHOD("set_collision_mask", "mask"), &CSGShape3D::set_collision_mask);
	ClassRegistry::bind_method(D_METHOD("get_collision_mask"), &CSGShape3D::get_collision_mask);

	ClassRegistry::bind_method(D_METHOD("set_collision_mask_value", "layer_number", "value"), &CSGShape3D::set_collision_mask_value);
	ClassRegistry::bind_method(D_METHOD("get_collision_mask_value", "layer_number"), &CSGShape3D::get_collision_mask_value);

	ClassRegistry::bind_method(D_METHOD("_get_root_collision_instance"), &CSGShape3D::_get_root_collision_instance);

	ClassRegistry::bind_method(D_METHOD("set_collision_layer_value", "layer_number", "value"), &CSGShape3D::set_collision_layer_value);
	ClassRegistry::bind_method(D_METHOD("get_collision_layer_value", "layer_number"), &CSGShape3D::get_collision_layer_value);

	ClassRegistry::bind_method(D_METHOD("set_collision_priority", "priority"), &CSGShape3D::set_collision_priority);
	ClassRegistry::bind_method(D_METHOD("get_collision_priority"), &CSGShape3D::get_collision_priority);

	ClassRegistry::bind_method(D_METHOD("bake_collision_shape"), &CSGShape3D::bake_collision_shape);
#endif // PHYSICS_SPATIAL_DISABLED

	ClassRegistry::bind_method(D_METHOD("set_calculate_tangents", "enabled"), &CSGShape3D::set_calculate_tangents);
	ClassRegistry::bind_method(D_METHOD("is_calculating_tangents"), &CSGShape3D::is_calculating_tangents);

	ClassRegistry::bind_method(D_METHOD("get_meshes"), &CSGShape3D::get_meshes);

	ClassRegistry::bind_method(D_METHOD("bake_static_mesh"), &CSGShape3D::bake_static_mesh);

	ClassRegistry::bind_method(D_METHOD("set_autosmooth", "autosmooth"), &CSGShape3D::set_autosmooth);
	ClassRegistry::bind_method(D_METHOD("is_autosmooth"), &CSGShape3D::is_autosmooth);

	ClassRegistry::bind_method(D_METHOD("set_smoothing_angle", "smoothing_angle"), &CSGShape3D::set_smoothing_angle);
	ClassRegistry::bind_method(D_METHOD("get_smoothing_angle"), &CSGShape3D::get_smoothing_angle);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "autosmooth"), "set_autosmooth", "is_autosmooth");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "smoothing_angle", PROPERTY_HINT_RANGE, "0,180,0.1,degrees"), "set_smoothing_angle", "get_smoothing_angle");

	ADD_PROPERTY(PropertyInfo(Variant::INT, "operation", PROPERTY_HINT_ENUM, "Union,Intersection,Subtraction"), "set_operation", "get_operation");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "calculate_tangents"), "set_calculate_tangents", "is_calculating_tangents");

#ifndef PHYSICS_SPATIAL_DISABLED
	ADD_GROUP("Collision", "collision_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_collision"), "set_use_collision", "is_using_collision");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_layer", PROPERTY_HINT_LAYERS_3D_PHYSICS), "set_collision_layer", "get_collision_layer");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_mask", PROPERTY_HINT_LAYERS_3D_PHYSICS), "set_collision_mask", "get_collision_mask");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "collision_priority"), "set_collision_priority", "get_collision_priority");
#endif // PHYSICS_SPATIAL_DISABLED

	BIND_ENUM_VALUE(OPERATION_UNION);
	BIND_ENUM_VALUE(OPERATION_INTERSECTION);
	BIND_ENUM_VALUE(OPERATION_SUBTRACTION);
}

CSGShape3D::CSGShape3D() {
	set_notify_local_transform(true);

#if defined(DEBUG_ENABLED) && !defined(PHYSICS_SPATIAL_DISABLED)
	PhysicsSystem3D::get_singleton()->connect("_debug_changed", member_callable(this, &CSGShape3D::_physics_debug_changed));
#endif
}

CSGShape3D::~CSGShape3D() {
	if (brush) {
		heap_delete(brush);
		brush = nullptr;
	}
}

CSGBrush *CSGCombiner3D::_build_brush() {
	return heap_new(CSGBrush); //does not build anything
}

CSGCombiner3D::CSGCombiner3D() {
}

void CSGPrimitive3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_flip_faces", "flip_faces"), &CSGPrimitive3D::set_flip_faces);
	ClassRegistry::bind_method(D_METHOD("get_flip_faces"), &CSGPrimitive3D::get_flip_faces);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "flip_faces"), "set_flip_faces", "get_flip_faces");
}

void CSGPrimitive3D::set_flip_faces(bool in_invert) {
	if (flip_faces == in_invert) {
		return;
	}

	flip_faces = in_invert;

	_make_dirty();
}

bool CSGPrimitive3D::get_flip_faces() {
	return flip_faces;
}

CSGPrimitive3D::CSGPrimitive3D() {
	flip_faces = false;
}

void CSGMesh3D::_mesh_changed() {
	_make_dirty();

	member_callable((Entity3D *)this, &Entity3D::update_gizmos).call_deferred();
}

void CSGMesh3D::set_material(const Ref<Material> &in_material) {
	if (material == in_material) {
		return;
	}
	material = in_material;
	_make_dirty();
}

Ref<Material> CSGMesh3D::get_material() const {
	return material;
}

void CSGMesh3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_mesh", "mesh"), &CSGMesh3D::set_mesh);
	ClassRegistry::bind_method(D_METHOD("get_mesh"), &CSGMesh3D::get_mesh);

	ClassRegistry::bind_method(D_METHOD("set_material", "material"), &CSGMesh3D::set_material);
	ClassRegistry::bind_method(D_METHOD("get_material"), &CSGMesh3D::get_material);

	// Hide PrimitiveMeshes that are always non-manifold and therefore can't be used as CSG meshes.
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "mesh", PROPERTY_HINT_RESOURCE_TYPE, "Mesh,-PlaneMesh,-PointMesh,-QuadMesh,-RibbonTrailMesh"), "set_mesh", "get_mesh");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "material", PROPERTY_HINT_RESOURCE_TYPE, "BaseMaterial3D,ShaderMaterial"), "set_material", "get_material");
}

void CSGMesh3D::set_mesh(const Ref<Mesh> &in_mesh) {
	if (mesh == in_mesh) {
		return;
	}
	if (mesh.is_valid()) {
		mesh->disconnect_changed(member_callable(this, &CSGMesh3D::_mesh_changed));
	}
	mesh = in_mesh;

	if (mesh.is_valid()) {
		mesh->connect_changed(member_callable(this, &CSGMesh3D::_mesh_changed));
	}

	_mesh_changed();
}

Ref<Mesh> CSGMesh3D::get_mesh() {
	return mesh;
}

void CSGSphere3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_radius", "radius"), &CSGSphere3D::set_radius);
	ClassRegistry::bind_method(D_METHOD("get_radius"), &CSGSphere3D::get_radius);

	ClassRegistry::bind_method(D_METHOD("set_radial_segments", "radial_segments"), &CSGSphere3D::set_radial_segments);
	ClassRegistry::bind_method(D_METHOD("get_radial_segments"), &CSGSphere3D::get_radial_segments);
	ClassRegistry::bind_method(D_METHOD("set_rings", "rings"), &CSGSphere3D::set_rings);
	ClassRegistry::bind_method(D_METHOD("get_rings"), &CSGSphere3D::get_rings);

	ClassRegistry::bind_method(D_METHOD("set_smooth_faces", "smooth_faces"), &CSGSphere3D::set_smooth_faces);
	ClassRegistry::bind_method(D_METHOD("get_smooth_faces"), &CSGSphere3D::get_smooth_faces);

	ClassRegistry::bind_method(D_METHOD("set_material", "material"), &CSGSphere3D::set_material);
	ClassRegistry::bind_method(D_METHOD("get_material"), &CSGSphere3D::get_material);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "radius", PROPERTY_HINT_RANGE, "0.001,100.0,0.001,suffix:m"), "set_radius", "get_radius");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "radial_segments", PROPERTY_HINT_RANGE, "1,100,1"), "set_radial_segments", "get_radial_segments");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "rings", PROPERTY_HINT_RANGE, "1,100,1"), "set_rings", "get_rings");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "smooth_faces"), "set_smooth_faces", "get_smooth_faces");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "material", PROPERTY_HINT_RESOURCE_TYPE, "BaseMaterial3D,ShaderMaterial"), "set_material", "get_material");
}

void CSGSphere3D::set_radius(const float in_radius) {
	RETURN_IF(in_radius <= 0);
	radius = in_radius;
	_make_dirty();
	update_gizmos();
}

float CSGSphere3D::get_radius() const {
	return radius;
}

void CSGSphere3D::set_radial_segments(const int in_radial_segments) {
	radial_segments = in_radial_segments > 4 ? in_radial_segments : 4;
	_make_dirty();
	update_gizmos();
}

int CSGSphere3D::get_radial_segments() const {
	return radial_segments;
}

void CSGSphere3D::set_rings(const int in_rings) {
	rings = in_rings > 1 ? in_rings : 1;
	_make_dirty();
	update_gizmos();
}

int CSGSphere3D::get_rings() const {
	return rings;
}

void CSGSphere3D::set_smooth_faces(const bool in_smooth_faces) {
	smooth_faces = in_smooth_faces;
	_make_dirty();
}

bool CSGSphere3D::get_smooth_faces() const {
	return smooth_faces;
}

void CSGSphere3D::set_material(const Ref<Material> &in_material) {
	material = in_material;
	_make_dirty();
}

Ref<Material> CSGSphere3D::get_material() const {
	return material;
}

CSGSphere3D::CSGSphere3D() {
	// defaults
	radius = 0.5;
	radial_segments = 12;
	rings = 6;
	smooth_faces = true;
}

void CSGBox3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_size", "size"), &CSGBox3D::set_size);
	ClassRegistry::bind_method(D_METHOD("get_size"), &CSGBox3D::get_size);

	ClassRegistry::bind_method(D_METHOD("set_material", "material"), &CSGBox3D::set_material);
	ClassRegistry::bind_method(D_METHOD("get_material"), &CSGBox3D::get_material);

	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "size", PROPERTY_HINT_NONE, "suffix:m"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "material", PROPERTY_HINT_RESOURCE_TYPE, "BaseMaterial3D,ShaderMaterial"), "set_material", "get_material");
}

void CSGBox3D::set_size(const Vector3 &in_size_arg) {
	size = in_size_arg;
	_make_dirty();
	update_gizmos();
}

Vector3 CSGBox3D::get_size() const {
	return size;
}

void CSGBox3D::set_material(const Ref<Material> &in_material) {
	material = in_material;
	_make_dirty();
	update_gizmos();
}

Ref<Material> CSGBox3D::get_material() const {
	return material;
}

void CSGCylinder3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_radius", "radius"), &CSGCylinder3D::set_radius);
	ClassRegistry::bind_method(D_METHOD("get_radius"), &CSGCylinder3D::get_radius);

	ClassRegistry::bind_method(D_METHOD("set_height", "height"), &CSGCylinder3D::set_height);
	ClassRegistry::bind_method(D_METHOD("get_height"), &CSGCylinder3D::get_height);

	ClassRegistry::bind_method(D_METHOD("set_sides", "sides"), &CSGCylinder3D::set_sides);
	ClassRegistry::bind_method(D_METHOD("get_sides"), &CSGCylinder3D::get_sides);

	ClassRegistry::bind_method(D_METHOD("set_cone", "cone"), &CSGCylinder3D::set_cone);
	ClassRegistry::bind_method(D_METHOD("is_cone"), &CSGCylinder3D::is_cone);

	ClassRegistry::bind_method(D_METHOD("set_material", "material"), &CSGCylinder3D::set_material);
	ClassRegistry::bind_method(D_METHOD("get_material"), &CSGCylinder3D::get_material);

	ClassRegistry::bind_method(D_METHOD("set_smooth_faces", "smooth_faces"), &CSGCylinder3D::set_smooth_faces);
	ClassRegistry::bind_method(D_METHOD("get_smooth_faces"), &CSGCylinder3D::get_smooth_faces);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "radius", PROPERTY_HINT_RANGE, "0.001,1000.0,0.001,or_greater,exp,suffix:m"), "set_radius", "get_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "height", PROPERTY_HINT_RANGE, "0.001,1000.0,0.001,or_greater,exp,suffix:m"), "set_height", "get_height");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sides", PROPERTY_HINT_RANGE, "3,64,1"), "set_sides", "get_sides");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "cone"), "set_cone", "is_cone");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "smooth_faces"), "set_smooth_faces", "get_smooth_faces");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "material", PROPERTY_HINT_RESOURCE_TYPE, "BaseMaterial3D,ShaderMaterial"), "set_material", "get_material");
}

void CSGCylinder3D::set_radius(const float in_radius) {
	radius = in_radius;
	_make_dirty();
	update_gizmos();
}

float CSGCylinder3D::get_radius() const {
	return radius;
}

void CSGCylinder3D::set_height(const float in_height_arg) {
	height = in_height_arg;
	_make_dirty();
	update_gizmos();
}

float CSGCylinder3D::get_height() const {
	return height;
}

void CSGCylinder3D::set_sides(const int in_sides) {
	RETURN_IF(in_sides < 3);
	sides = in_sides;
	_make_dirty();
	update_gizmos();
}

int CSGCylinder3D::get_sides() const {
	return sides;
}

void CSGCylinder3D::set_cone(const bool in_cone) {
	cone = in_cone;
	_make_dirty();
	update_gizmos();
}

bool CSGCylinder3D::is_cone() const {
	return cone;
}

void CSGCylinder3D::set_smooth_faces(const bool in_smooth_faces) {
	smooth_faces = in_smooth_faces;
	_make_dirty();
}

bool CSGCylinder3D::get_smooth_faces() const {
	return smooth_faces;
}

void CSGCylinder3D::set_material(const Ref<Material> &in_material) {
	material = in_material;
	_make_dirty();
}

Ref<Material> CSGCylinder3D::get_material() const {
	return material;
}

CSGCylinder3D::CSGCylinder3D() {
	// defaults
	radius = 0.5;
	height = 2.0;
	sides = 8;
	cone = false;
	smooth_faces = true;
}

void CSGTorus3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_inner_radius", "radius"), &CSGTorus3D::set_inner_radius);
	ClassRegistry::bind_method(D_METHOD("get_inner_radius"), &CSGTorus3D::get_inner_radius);

	ClassRegistry::bind_method(D_METHOD("set_outer_radius", "radius"), &CSGTorus3D::set_outer_radius);
	ClassRegistry::bind_method(D_METHOD("get_outer_radius"), &CSGTorus3D::get_outer_radius);

	ClassRegistry::bind_method(D_METHOD("set_sides", "sides"), &CSGTorus3D::set_sides);
	ClassRegistry::bind_method(D_METHOD("get_sides"), &CSGTorus3D::get_sides);

	ClassRegistry::bind_method(D_METHOD("set_ring_sides", "sides"), &CSGTorus3D::set_ring_sides);
	ClassRegistry::bind_method(D_METHOD("get_ring_sides"), &CSGTorus3D::get_ring_sides);

	ClassRegistry::bind_method(D_METHOD("set_material", "material"), &CSGTorus3D::set_material);
	ClassRegistry::bind_method(D_METHOD("get_material"), &CSGTorus3D::get_material);

	ClassRegistry::bind_method(D_METHOD("set_smooth_faces", "smooth_faces"), &CSGTorus3D::set_smooth_faces);
	ClassRegistry::bind_method(D_METHOD("get_smooth_faces"), &CSGTorus3D::get_smooth_faces);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "inner_radius", PROPERTY_HINT_RANGE, "0.001,1000.0,0.001,or_greater,exp,suffix:m"), "set_inner_radius", "get_inner_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "outer_radius", PROPERTY_HINT_RANGE, "0.001,1000.0,0.001,or_greater,exp,suffix:m"), "set_outer_radius", "get_outer_radius");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sides", PROPERTY_HINT_RANGE, "3,64,1"), "set_sides", "get_sides");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "ring_sides", PROPERTY_HINT_RANGE, "3,64,1"), "set_ring_sides", "get_ring_sides");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "smooth_faces"), "set_smooth_faces", "get_smooth_faces");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "material", PROPERTY_HINT_RESOURCE_TYPE, "BaseMaterial3D,ShaderMaterial"), "set_material", "get_material");
}

void CSGTorus3D::set_inner_radius(const float in_inner_radius) {
	inner_radius = in_inner_radius;
	_make_dirty();
	update_gizmos();
}

float CSGTorus3D::get_inner_radius() const {
	return inner_radius;
}

void CSGTorus3D::set_outer_radius(const float in_outer_radius) {
	outer_radius = in_outer_radius;
	_make_dirty();
	update_gizmos();
}

float CSGTorus3D::get_outer_radius() const {
	return outer_radius;
}

void CSGTorus3D::set_sides(const int in_sides) {
	RETURN_IF(in_sides < 3);
	sides = in_sides;
	_make_dirty();
	update_gizmos();
}

int CSGTorus3D::get_sides() const {
	return sides;
}

void CSGTorus3D::set_ring_sides(const int in_ring_sides) {
	RETURN_IF(in_ring_sides < 3);
	ring_sides = in_ring_sides;
	_make_dirty();
	update_gizmos();
}

int CSGTorus3D::get_ring_sides() const {
	return ring_sides;
}

void CSGTorus3D::set_smooth_faces(const bool in_smooth_faces) {
	smooth_faces = in_smooth_faces;
	_make_dirty();
}

bool CSGTorus3D::get_smooth_faces() const {
	return smooth_faces;
}

void CSGTorus3D::set_material(const Ref<Material> &in_material) {
	material = in_material;
	_make_dirty();
}

Ref<Material> CSGTorus3D::get_material() const {
	return material;
}

CSGTorus3D::CSGTorus3D() {
	// defaults
	inner_radius = 0.5;
	outer_radius = 1.0;
	sides = 8;
	ring_sides = 6;
	smooth_faces = true;
}

void CSGPolygon3D::_notification(int in_what) {
	if (in_what == NOTIFICATION_EXIT_STAGE) {
		if (path) {
			path->disconnect(SCENE_NAME(stage_exited), member_callable(this, &CSGPolygon3D::_path_exited));
			path->disconnect("curve_changed", member_callable(this, &CSGPolygon3D::_path_changed));
			path = nullptr;
		}
	} else if (in_what == NOTIFICATION_ENTER_STAGE) {
#ifndef PHYSICS_SPATIAL_DISABLED
		const bool has_collision = is_using_collision();
#else
		const bool has_collision = false;
#endif // PHYSICS_SPATIAL_DISABLED
		if (mode == MODE_PATH && !has_collision) {
			// Force an update when the CSGPolygon3D re-enters the tree to make sure it still follows the Path3D's current state.
			// This is not needed when collision is enabled, as having collision
			// enabled will automatically trigger an update.
			_make_dirty();
		}
	}
}

void CSGPolygon3D::_validate_property(PropertyInfo &in_property) const {
	if (in_property.name.begins_with("spin") && mode != MODE_SPIN) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
	if (in_property.name.begins_with("path") && mode != MODE_PATH) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
	if (in_property.name == "depth" && mode != MODE_DEPTH) {
		in_property.usage = PROPERTY_USAGE_NONE;
	}
}

void CSGPolygon3D::_path_changed() {
	_make_dirty();
	update_gizmos();
}

void CSGPolygon3D::_path_exited() {
	path = nullptr;
}

void CSGPolygon3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_polygon", "polygon"), &CSGPolygon3D::set_polygon);
	ClassRegistry::bind_method(D_METHOD("get_polygon"), &CSGPolygon3D::get_polygon);

	ClassRegistry::bind_method(D_METHOD("set_mode", "mode"), &CSGPolygon3D::set_mode);
	ClassRegistry::bind_method(D_METHOD("get_mode"), &CSGPolygon3D::get_mode);

	ClassRegistry::bind_method(D_METHOD("set_depth", "depth"), &CSGPolygon3D::set_depth);
	ClassRegistry::bind_method(D_METHOD("get_depth"), &CSGPolygon3D::get_depth);

	ClassRegistry::bind_method(D_METHOD("set_spin_degrees", "degrees"), &CSGPolygon3D::set_spin_degrees);
	ClassRegistry::bind_method(D_METHOD("get_spin_degrees"), &CSGPolygon3D::get_spin_degrees);

	ClassRegistry::bind_method(D_METHOD("set_spin_sides", "spin_sides"), &CSGPolygon3D::set_spin_sides);
	ClassRegistry::bind_method(D_METHOD("get_spin_sides"), &CSGPolygon3D::get_spin_sides);

	ClassRegistry::bind_method(D_METHOD("set_path_node", "path"), &CSGPolygon3D::set_path_node);
	ClassRegistry::bind_method(D_METHOD("get_path_node"), &CSGPolygon3D::get_path_node);

	ClassRegistry::bind_method(D_METHOD("set_path_interval_type", "interval_type"), &CSGPolygon3D::set_path_interval_type);
	ClassRegistry::bind_method(D_METHOD("get_path_interval_type"), &CSGPolygon3D::get_path_interval_type);

	ClassRegistry::bind_method(D_METHOD("set_path_interval", "interval"), &CSGPolygon3D::set_path_interval);
	ClassRegistry::bind_method(D_METHOD("get_path_interval"), &CSGPolygon3D::get_path_interval);

	ClassRegistry::bind_method(D_METHOD("set_path_simplify_angle", "degrees"), &CSGPolygon3D::set_path_simplify_angle);
	ClassRegistry::bind_method(D_METHOD("get_path_simplify_angle"), &CSGPolygon3D::get_path_simplify_angle);

	ClassRegistry::bind_method(D_METHOD("set_path_rotation", "path_rotation"), &CSGPolygon3D::set_path_rotation);
	ClassRegistry::bind_method(D_METHOD("get_path_rotation"), &CSGPolygon3D::get_path_rotation);

	ClassRegistry::bind_method(D_METHOD("set_path_rotation_accurate", "enable"), &CSGPolygon3D::set_path_rotation_accurate);
	ClassRegistry::bind_method(D_METHOD("get_path_rotation_accurate"), &CSGPolygon3D::get_path_rotation_accurate);

	ClassRegistry::bind_method(D_METHOD("set_path_local", "enable"), &CSGPolygon3D::set_path_local);
	ClassRegistry::bind_method(D_METHOD("is_path_local"), &CSGPolygon3D::is_path_local);

	ClassRegistry::bind_method(D_METHOD("set_path_continuous_u", "enable"), &CSGPolygon3D::set_path_continuous_u);
	ClassRegistry::bind_method(D_METHOD("is_path_continuous_u"), &CSGPolygon3D::is_path_continuous_u);

	ClassRegistry::bind_method(D_METHOD("set_path_u_distance", "distance"), &CSGPolygon3D::set_path_u_distance);
	ClassRegistry::bind_method(D_METHOD("get_path_u_distance"), &CSGPolygon3D::get_path_u_distance);

	ClassRegistry::bind_method(D_METHOD("set_path_joined", "enable"), &CSGPolygon3D::set_path_joined);
	ClassRegistry::bind_method(D_METHOD("is_path_joined"), &CSGPolygon3D::is_path_joined);

	ClassRegistry::bind_method(D_METHOD("set_material", "material"), &CSGPolygon3D::set_material);
	ClassRegistry::bind_method(D_METHOD("get_material"), &CSGPolygon3D::get_material);

	ClassRegistry::bind_method(D_METHOD("set_smooth_faces", "smooth_faces"), &CSGPolygon3D::set_smooth_faces);
	ClassRegistry::bind_method(D_METHOD("get_smooth_faces"), &CSGPolygon3D::get_smooth_faces);

	ClassRegistry::bind_method(D_METHOD("_is_editable_3d_polygon"), &CSGPolygon3D::_is_editable_3d_polygon);
	ClassRegistry::bind_method(D_METHOD("_has_editable_3d_polygon_no_depth"), &CSGPolygon3D::_has_editable_3d_polygon_no_depth);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_VECTOR2_ARRAY, "polygon"), "set_polygon", "get_polygon");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "mode", PROPERTY_HINT_ENUM, "Depth,Spin,Path"), "set_mode", "get_mode");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "depth", PROPERTY_HINT_RANGE, "0.01,100.0,0.01,or_greater,exp,suffix:m"), "set_depth", "get_depth");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "spin_degrees", PROPERTY_HINT_RANGE, "1,360,0.1"), "set_spin_degrees", "get_spin_degrees");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "spin_sides", PROPERTY_HINT_RANGE, "3,64,1"), "set_spin_sides", "get_spin_sides");
	ADD_PROPERTY(PropertyInfo(Variant::ENTITY_PATH, "path_node", PROPERTY_HINT_ENTITY_PATH_VALID_TYPES, "Path3D"), "set_path_node", "get_path_node");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "path_interval_type", PROPERTY_HINT_ENUM, "Distance,Subdivide"), "set_path_interval_type", "get_path_interval_type");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "path_interval", PROPERTY_HINT_RANGE, "0.01,1.0,0.01,exp,or_greater"), "set_path_interval", "get_path_interval");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "path_simplify_angle", PROPERTY_HINT_RANGE, "0.0,180.0,0.1"), "set_path_simplify_angle", "get_path_simplify_angle");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "path_rotation", PROPERTY_HINT_ENUM, "Polygon,Path,PathFollow"), "set_path_rotation", "get_path_rotation");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "path_rotation_accurate"), "set_path_rotation_accurate", "get_path_rotation_accurate");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "path_local"), "set_path_local", "is_path_local");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "path_continuous_u"), "set_path_continuous_u", "is_path_continuous_u");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "path_u_distance", PROPERTY_HINT_RANGE, "0.0,10.0,0.01,or_greater,suffix:m"), "set_path_u_distance", "get_path_u_distance");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "path_joined"), "set_path_joined", "is_path_joined");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "smooth_faces"), "set_smooth_faces", "get_smooth_faces");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "material", PROPERTY_HINT_RESOURCE_TYPE, "BaseMaterial3D,ShaderMaterial"), "set_material", "get_material");

	BIND_ENUM_VALUE(MODE_DEPTH);
	BIND_ENUM_VALUE(MODE_SPIN);
	BIND_ENUM_VALUE(MODE_PATH);

	BIND_ENUM_VALUE(PATH_ROTATION_POLYGON);
	BIND_ENUM_VALUE(PATH_ROTATION_PATH);
	BIND_ENUM_VALUE(PATH_ROTATION_PATH_FOLLOW);

	BIND_ENUM_VALUE(PATH_INTERVAL_DISTANCE);
	BIND_ENUM_VALUE(PATH_INTERVAL_SUBDIVIDE);
}

void CSGPolygon3D::set_polygon(const Vector<Vector2> &in_polygon) {
	polygon = in_polygon;
	_make_dirty();
	update_gizmos();
}

Vector<Vector2> CSGPolygon3D::get_polygon() const {
	return polygon;
}

void CSGPolygon3D::set_mode(Mode in_mode) {
	mode = in_mode;
	_make_dirty();
	update_gizmos();
	notify_property_list_changed();
}

CSGPolygon3D::Mode CSGPolygon3D::get_mode() const {
	return mode;
}

void CSGPolygon3D::set_depth(const float in_depth) {
	RETURN_IF(in_depth < 0.001);
	depth = in_depth;
	_make_dirty();
	update_gizmos();
}

float CSGPolygon3D::get_depth() const {
	return depth;
}

void CSGPolygon3D::set_path_continuous_u(bool in_enable) {
	path_continuous_u = in_enable;
	_make_dirty();
}

bool CSGPolygon3D::is_path_continuous_u() const {
	return path_continuous_u;
}

void CSGPolygon3D::set_path_u_distance(real_t in_path_u_distance) {
	path_u_distance = in_path_u_distance;
	_make_dirty();
	update_gizmos();
}

real_t CSGPolygon3D::get_path_u_distance() const {
	return path_u_distance;
}

void CSGPolygon3D::set_spin_degrees(const float in_spin_degrees) {
	RETURN_IF(in_spin_degrees < 0.01 || in_spin_degrees > 360);
	spin_degrees = in_spin_degrees;
	_make_dirty();
	update_gizmos();
}

float CSGPolygon3D::get_spin_degrees() const {
	return spin_degrees;
}

void CSGPolygon3D::set_spin_sides(int in_spin_sides) {
	RETURN_IF(in_spin_sides < 3);
	spin_sides = in_spin_sides;
	_make_dirty();
	update_gizmos();
}

int CSGPolygon3D::get_spin_sides() const {
	return spin_sides;
}

void CSGPolygon3D::set_path_node(const EntityPath &in_path) {
	path_node = in_path;
	_make_dirty();
	update_gizmos();
}

EntityPath CSGPolygon3D::get_path_node() const {
	return path_node;
}

void CSGPolygon3D::set_path_interval_type(PathIntervalType in_interval_type) {
	path_interval_type = in_interval_type;
	_make_dirty();
	update_gizmos();
}

CSGPolygon3D::PathIntervalType CSGPolygon3D::get_path_interval_type() const {
	return path_interval_type;
}

void CSGPolygon3D::set_path_interval(float in_interval) {
	path_interval = in_interval;
	_make_dirty();
	update_gizmos();
}

float CSGPolygon3D::get_path_interval() const {
	return path_interval;
}

void CSGPolygon3D::set_path_simplify_angle(float in_angle) {
	path_simplify_angle = in_angle;
	_make_dirty();
	update_gizmos();
}

float CSGPolygon3D::get_path_simplify_angle() const {
	return path_simplify_angle;
}

void CSGPolygon3D::set_path_rotation(PathRotation in_rotation) {
	path_rotation = in_rotation;
	_make_dirty();
	update_gizmos();
}

CSGPolygon3D::PathRotation CSGPolygon3D::get_path_rotation() const {
	return path_rotation;
}

void CSGPolygon3D::set_path_rotation_accurate(bool in_enabled) {
	path_rotation_accurate = in_enabled;
	_make_dirty();
	update_gizmos();
}

bool CSGPolygon3D::get_path_rotation_accurate() const {
	return path_rotation_accurate;
}

void CSGPolygon3D::set_path_local(bool in_enable) {
	path_local = in_enable;
	_make_dirty();
	update_gizmos();
}

bool CSGPolygon3D::is_path_local() const {
	return path_local;
}

void CSGPolygon3D::set_path_joined(bool in_enable) {
	path_joined = in_enable;
	_make_dirty();
	update_gizmos();
}

bool CSGPolygon3D::is_path_joined() const {
	return path_joined;
}

void CSGPolygon3D::set_smooth_faces(const bool in_smooth_faces) {
	smooth_faces = in_smooth_faces;
	_make_dirty();
}

bool CSGPolygon3D::get_smooth_faces() const {
	return smooth_faces;
}

void CSGPolygon3D::set_material(const Ref<Material> &in_material) {
	material = in_material;
	_make_dirty();
}

Ref<Material> CSGPolygon3D::get_material() const {
	return material;
}

bool CSGPolygon3D::_is_editable_3d_polygon() const {
	return true;
}

bool CSGPolygon3D::_has_editable_3d_polygon_no_depth() const {
	return true;
}

CSGPolygon3D::CSGPolygon3D() {
	// defaults
	mode = MODE_DEPTH;
	polygon.push_back(Vector2(0, 0));
	polygon.push_back(Vector2(0, 1));
	polygon.push_back(Vector2(1, 1));
	polygon.push_back(Vector2(1, 0));
	depth = 1.0;
	spin_degrees = 360;
	spin_sides = 8;
	smooth_faces = false;
	path_interval_type = PATH_INTERVAL_DISTANCE;
	path_interval = 1.0;
	path_simplify_angle = 0.0;
	path_rotation = PATH_ROTATION_PATH_FOLLOW;
	path_rotation_accurate = false;
	path_local = false;
	path_continuous_u = true;
	path_u_distance = 1.0;
	path_joined = false;
	path = nullptr;
}
