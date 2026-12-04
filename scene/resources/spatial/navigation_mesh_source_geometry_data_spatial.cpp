/**************************************************************************/
/*  navigation_mesh_source_geometry_data_spatial.cpp                           */

#include "navigation_mesh_source_geometry_data_spatial.h"

#include "core/config/engine.h"
#include "core/object/class_registry.h"

void NavigationMeshSourceGeometryData3D::set_vertices(const Vector<float> &in_vertices) {
	RWLockWrite write_lock(geometry_rwlock);
	vertices = in_vertices;
	bounds_dirty = true;
}

const Vector<float> &NavigationMeshSourceGeometryData3D::get_vertices() const {
	RWLockRead read_lock(geometry_rwlock);
	return vertices;
}

void NavigationMeshSourceGeometryData3D::set_indices(const Vector<int> &in_indices_arg) {
	RETURN_IF(vertices.size() < in_indices_arg.size());
	RWLockWrite write_lock(geometry_rwlock);
	indices = in_indices_arg;
	bounds_dirty = true;
}

const Vector<int> &NavigationMeshSourceGeometryData3D::get_indices() const {
	RWLockRead read_lock(geometry_rwlock);
	return indices;
}

void NavigationMeshSourceGeometryData3D::append_arrays(const Vector<float> &in_vertices, const Vector<int> &in_indices_arg) {
	RWLockWrite write_lock(geometry_rwlock);

	const int64_t number_of_vertices_before_merge = vertices.size();
	const int64_t number_of_indices_before_merge = indices.size();

	vertices.append_array(in_vertices);
	indices.append_array(in_indices_arg);

	for (int64_t i = number_of_indices_before_merge; i < indices.size(); i++) {
		indices.set(i, indices[i] + number_of_vertices_before_merge / 3);
	}
	bounds_dirty = true;
}

bool NavigationMeshSourceGeometryData3D::has_data() {
	RWLockRead read_lock(geometry_rwlock);
	return vertices.size() && indices.size();
}

void NavigationMeshSourceGeometryData3D::clear() {
	RWLockWrite write_lock(geometry_rwlock);
	vertices.clear();
	indices.clear();
	_projected_obstructions.clear();
	bounds_dirty = true;
}

void NavigationMeshSourceGeometryData3D::clear_projected_obstructions() {
	RWLockWrite write_lock(geometry_rwlock);
	_projected_obstructions.clear();
	bounds_dirty = true;
}

void NavigationMeshSourceGeometryData3D::_add_vertex(const Vector3 &in_vec3) {
	vertices.push_back(in_vec3.x);
	vertices.push_back(in_vec3.y);
	vertices.push_back(in_vec3.z);
}

void NavigationMeshSourceGeometryData3D::_add_mesh(const Ref<Mesh> &in_mesh, const Transform3D &in_xform) {
	int current_vertex_count;
	for (int i = 0; i < in_mesh->get_surface_count(); i++) {
		current_vertex_count = vertices.size() / 3;

		if (in_mesh->surface_get_primitive_type(i) != Mesh::PRIMITIVE_TRIANGLES) {
			continue;
		}

		int index_count = 0;
		if (in_mesh->surface_get_format(i) & Mesh::ARRAY_FORMAT_INDEX) {
			index_count = in_mesh->surface_get_array_index_len(i);
		} else {
			index_count = in_mesh->surface_get_array_len(i);
		}

		CONTINUE_IF((index_count == 0 || (index_count % 3) != 0));

		int face_count = index_count / 3;

		Array a = in_mesh->surface_get_arrays(i);
		CONTINUE_IF(a.is_empty() || (a.size() != Mesh::ARRAY_MAX));

		Vector<Vector3> mesh_vertices = a[Mesh::ARRAY_VERTEX];
		CONTINUE_IF(mesh_vertices.is_empty());
		const Vector3 *vr = mesh_vertices.ptr();

		if (in_mesh->surface_get_format(i) & Mesh::ARRAY_FORMAT_INDEX) {
			Vector<int> mesh_indices = a[Mesh::ARRAY_INDEX];
			CONTINUE_IF(mesh_indices.is_empty() || (mesh_indices.size() != index_count));
			const int *ir = mesh_indices.ptr();

			for (int j = 0; j < mesh_vertices.size(); j++) {
				_add_vertex(in_xform.xform(vr[j]));
			}

			for (int j = 0; j < face_count; j++) {
				// CCW
				indices.push_back(current_vertex_count + (ir[j * 3 + 0]));
				indices.push_back(current_vertex_count + (ir[j * 3 + 2]));
				indices.push_back(current_vertex_count + (ir[j * 3 + 1]));
			}
		} else {
			CONTINUE_IF(mesh_vertices.size() != index_count);
			face_count = mesh_vertices.size() / 3;
			for (int j = 0; j < face_count; j++) {
				_add_vertex(in_xform.xform(vr[j * 3 + 0]));
				_add_vertex(in_xform.xform(vr[j * 3 + 2]));
				_add_vertex(in_xform.xform(vr[j * 3 + 1]));

				indices.push_back(current_vertex_count + (j * 3 + 0));
				indices.push_back(current_vertex_count + (j * 3 + 1));
				indices.push_back(current_vertex_count + (j * 3 + 2));
			}
		}
	}
}

void NavigationMeshSourceGeometryData3D::_add_mesh_array(const Array &in_mesh_array, const Transform3D &in_xform) {
	RETURN_IF(in_mesh_array.size() != Mesh::ARRAY_MAX);

	Vector<Vector3> mesh_vertices = in_mesh_array[Mesh::ARRAY_VERTEX];
	RETURN_IF(mesh_vertices.is_empty());
	const Vector3 *vr = mesh_vertices.ptr();

	Vector<int> mesh_indices = in_mesh_array[Mesh::ARRAY_INDEX];
	RETURN_IF(mesh_indices.is_empty());
	const int *ir = mesh_indices.ptr();

	const int face_count = mesh_indices.size() / 3;
	const int current_vertex_count = vertices.size() / 3;

	for (int j = 0; j < mesh_vertices.size(); j++) {
		_add_vertex(in_xform.xform(vr[j]));
	}

	for (int j = 0; j < face_count; j++) {
		// CCW
		indices.push_back(current_vertex_count + (ir[j * 3 + 0]));
		indices.push_back(current_vertex_count + (ir[j * 3 + 2]));
		indices.push_back(current_vertex_count + (ir[j * 3 + 1]));
	}
}

void NavigationMeshSourceGeometryData3D::_add_faces(const PackedVector3Array &in_faces, const Transform3D &in_xform) {
	RETURN_IF(in_faces.is_empty());
	RETURN_IF(in_faces.size() % 3 != 0);
	int face_count = in_faces.size() / 3;
	int current_vertex_count = vertices.size() / 3;

	for (int j = 0; j < face_count; j++) {
		_add_vertex(in_xform.xform(in_faces[j * 3 + 0]));
		_add_vertex(in_xform.xform(in_faces[j * 3 + 1]));
		_add_vertex(in_xform.xform(in_faces[j * 3 + 2]));

		indices.push_back(current_vertex_count + (j * 3 + 0));
		indices.push_back(current_vertex_count + (j * 3 + 2));
		indices.push_back(current_vertex_count + (j * 3 + 1));
	}
}

void NavigationMeshSourceGeometryData3D::add_mesh(const Ref<Mesh> &in_mesh, const Transform3D &in_xform) {
	RETURN_IF(in_mesh.is_null());

#ifdef DEBUG_ENABLED
	if (!Engine::get_singleton()->is_editor_hint()) {
		PRINT_WARNING_ONCE("Source geometry parsing for navigation mesh baking had to parse RenderingSystem meshes at runtime.\n\
		This poses a significant performance issues as visual meshes store geometry data on the GPU and transferring this data back to the CPU blocks the rendering.\n\
		For runtime (re)baking navigation meshes use and parse collision shapes as source geometry or create geometry data procedurally in scripts.");
	}
#endif

	_add_mesh(in_mesh, root_node_transform * in_xform);
}

void NavigationMeshSourceGeometryData3D::add_mesh_array(const Array &in_mesh_array, const Transform3D &in_xform) {
	RETURN_IF(in_mesh_array.size() != Mesh::ARRAY_MAX);
	RWLockWrite write_lock(geometry_rwlock);
	_add_mesh_array(in_mesh_array, root_node_transform * in_xform);
	bounds_dirty = true;
}

void NavigationMeshSourceGeometryData3D::add_faces(const PackedVector3Array &in_faces, const Transform3D &in_xform) {
	RETURN_IF(in_faces.size() % 3 != 0);
	RWLockWrite write_lock(geometry_rwlock);
	_add_faces(in_faces, root_node_transform * in_xform);
	bounds_dirty = true;
}

void NavigationMeshSourceGeometryData3D::merge(const Ref<NavigationMeshSourceGeometryData3D> &in_other_geometry) {
	RETURN_IF(in_other_geometry.is_null());

	Vector<float> other_vertices;
	Vector<int> other_indices;
	Vector<ProjectedObstruction> other_projected_obstructions;

	in_other_geometry->get_data(other_vertices, other_indices, other_projected_obstructions);

	RWLockWrite write_lock(geometry_rwlock);
	const int64_t number_of_vertices_before_merge = vertices.size();
	const int64_t number_of_indices_before_merge = indices.size();

	vertices.append_array(other_vertices);
	indices.append_array(other_indices);

	for (int64_t i = number_of_indices_before_merge; i < indices.size(); i++) {
		indices.set(i, indices[i] + number_of_vertices_before_merge / 3);
	}

	_projected_obstructions.append_array(other_projected_obstructions);
	bounds_dirty = true;
}

void NavigationMeshSourceGeometryData3D::add_projected_obstruction(const Vector<Vector3> &in_vertices, float in_elevation, float in_height_arg, bool in_carve) {
	RETURN_IF(in_vertices.size() < 3);
	RETURN_IF(in_height_arg < 0.0);

	ProjectedObstruction projected_obstruction;
	projected_obstruction.vertices.resize(in_vertices.size() * 3);
	projected_obstruction.elevation = in_elevation;
	projected_obstruction.height = in_height_arg;
	projected_obstruction.carve = in_carve;

	float *obstruction_vertices_ptrw = projected_obstruction.vertices.ptrw();

	int vertex_index = 0;
	for (const Vector3 &vertex : in_vertices) {
		obstruction_vertices_ptrw[vertex_index++] = vertex.x;
		obstruction_vertices_ptrw[vertex_index++] = vertex.y;
		obstruction_vertices_ptrw[vertex_index++] = vertex.z;
	}

	RWLockWrite write_lock(geometry_rwlock);
	_projected_obstructions.push_back(projected_obstruction);
	bounds_dirty = true;
}

void NavigationMeshSourceGeometryData3D::set_projected_obstructions(const Array &in_array) {
	clear_projected_obstructions();

	for (int i = 0; i < in_array.size(); i++) {
		Dictionary data = in_array[i];
		RETURN_IF(!data.has("version"));

		uint32_t po_version = data["version"];

		if (po_version == 1) {
			RETURN_IF(!data.has("vertices"));
			RETURN_IF(!data.has("elevation"));
			RETURN_IF(!data.has("height"));
			RETURN_IF(!data.has("carve"));
		}

		ProjectedObstruction projected_obstruction;
		projected_obstruction.vertices = Vector<float>(data["vertices"]);
		projected_obstruction.elevation = data["elevation"];
		projected_obstruction.height = data["height"];
		projected_obstruction.carve = data["carve"];

		RWLockWrite write_lock(geometry_rwlock);
		_projected_obstructions.push_back(projected_obstruction);
		bounds_dirty = true;
	}
}

Vector<NavigationMeshSourceGeometryData3D::ProjectedObstruction> NavigationMeshSourceGeometryData3D::_get_projected_obstructions() const {
	RWLockRead read_lock(geometry_rwlock);
	return _projected_obstructions;
}

Array NavigationMeshSourceGeometryData3D::get_projected_obstructions() const {
	RWLockRead read_lock(geometry_rwlock);

	Array ret;
	ret.resize(_projected_obstructions.size());

	for (int i = 0; i < _projected_obstructions.size(); i++) {
		const ProjectedObstruction &projected_obstruction = _projected_obstructions[i];

		Dictionary data;
		data["version"] = (int)ProjectedObstruction::VERSION;
		data["vertices"] = projected_obstruction.vertices;
		data["elevation"] = projected_obstruction.elevation;
		data["height"] = projected_obstruction.height;
		data["carve"] = projected_obstruction.carve;

		ret[i] = data;
	}

	return ret;
}

bool NavigationMeshSourceGeometryData3D::_set(const StringName &in_name_arg, const Variant &in_value) {
	if (in_name_arg == "projected_obstructions") {
		set_projected_obstructions(in_value);
		return true;
	}
	return false;
}

bool NavigationMeshSourceGeometryData3D::_get(const StringName &in_name_arg, Variant &out_ret) const {
	if (in_name_arg == "projected_obstructions") {
		out_ret = get_projected_obstructions();
		return true;
	}
	return false;
}

void NavigationMeshSourceGeometryData3D::set_data(const Vector<float> &in_vertices, const Vector<int> &in_indices_arg, Vector<ProjectedObstruction> &in_projected_obstructions) {
	RWLockWrite write_lock(geometry_rwlock);
	vertices = in_vertices;
	indices = in_indices_arg;
	_projected_obstructions = in_projected_obstructions;
	bounds_dirty = true;
}

void NavigationMeshSourceGeometryData3D::get_data(Vector<float> &out_vertices, Vector<int> &out_indices, Vector<ProjectedObstruction> &out_projected_obstructions) {
	RWLockRead read_lock(geometry_rwlock);
	out_vertices = vertices;
	out_indices = indices;
	out_projected_obstructions = _projected_obstructions;
}

AABB NavigationMeshSourceGeometryData3D::get_bounds() {
	geometry_rwlock.read_lock();

	if (bounds_dirty) {
		geometry_rwlock.read_unlock();
		RWLockWrite write_lock(geometry_rwlock);

		bounds_dirty = false;
		bounds = AABB();
		bool first_vertex = true;

		for (int i = 0; i < vertices.size() / 3; i++) {
			const Vector3 vertex = Vector3(vertices[i * 3], vertices[i * 3 + 1], vertices[i * 3 + 2]);
			if (first_vertex) {
				first_vertex = false;
				bounds.position = vertex;
			} else {
				bounds.expand_to(vertex);
			}
		}
		for (const ProjectedObstruction &projected_obstruction : _projected_obstructions) {
			for (int i = 0; i < projected_obstruction.vertices.size() / 3; i++) {
				const Vector3 vertex = Vector3(projected_obstruction.vertices[i * 3], projected_obstruction.vertices[i * 3 + 1], projected_obstruction.vertices[i * 3 + 2]);
				if (first_vertex) {
					first_vertex = false;
					bounds.position = vertex;
				} else {
					bounds.expand_to(vertex);
				}
			}
		}
	} else {
		geometry_rwlock.read_unlock();
	}

	RWLockRead read_lock(geometry_rwlock);
	return bounds;
}

void NavigationMeshSourceGeometryData3D::register_members() {
	ClassRegistry::bind_method(D_METHOD("set_vertices", "vertices"), &NavigationMeshSourceGeometryData3D::set_vertices);
	ClassRegistry::bind_method(D_METHOD("get_vertices"), &NavigationMeshSourceGeometryData3D::get_vertices);

	ClassRegistry::bind_method(D_METHOD("set_indices", "indices"), &NavigationMeshSourceGeometryData3D::set_indices);
	ClassRegistry::bind_method(D_METHOD("get_indices"), &NavigationMeshSourceGeometryData3D::get_indices);

	ClassRegistry::bind_method(D_METHOD("append_arrays", "vertices", "indices"), &NavigationMeshSourceGeometryData3D::append_arrays);

	ClassRegistry::bind_method(D_METHOD("clear"), &NavigationMeshSourceGeometryData3D::clear);
	ClassRegistry::bind_method(D_METHOD("has_data"), &NavigationMeshSourceGeometryData3D::has_data);

	ClassRegistry::bind_method(D_METHOD("add_mesh", "mesh", "xform"), &NavigationMeshSourceGeometryData3D::add_mesh);
	ClassRegistry::bind_method(D_METHOD("add_mesh_array", "mesh_array", "xform"), &NavigationMeshSourceGeometryData3D::add_mesh_array);
	ClassRegistry::bind_method(D_METHOD("add_faces", "faces", "xform"), &NavigationMeshSourceGeometryData3D::add_faces);
	ClassRegistry::bind_method(D_METHOD("merge", "other_geometry"), &NavigationMeshSourceGeometryData3D::merge);

	ClassRegistry::bind_method(D_METHOD("add_projected_obstruction", "vertices", "elevation", "height", "carve"), &NavigationMeshSourceGeometryData3D::add_projected_obstruction);
	ClassRegistry::bind_method(D_METHOD("clear_projected_obstructions"), &NavigationMeshSourceGeometryData3D::clear_projected_obstructions);
	ClassRegistry::bind_method(D_METHOD("set_projected_obstructions", "projected_obstructions"), &NavigationMeshSourceGeometryData3D::set_projected_obstructions);
	ClassRegistry::bind_method(D_METHOD("get_projected_obstructions"), &NavigationMeshSourceGeometryData3D::get_projected_obstructions);

	ClassRegistry::bind_method(D_METHOD("get_bounds"), &NavigationMeshSourceGeometryData3D::get_bounds);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_VECTOR3_ARRAY, "vertices", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "set_vertices", "get_vertices");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_INT32_ARRAY, "indices", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "set_indices", "get_indices");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "projected_obstructions", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR | PROPERTY_USAGE_INTERNAL), "set_projected_obstructions", "get_projected_obstructions");
}
