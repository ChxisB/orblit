/**************************************************************************/
/*  gltf_document_instances.cpp                                           */

#include "gltf_document.h"

#include "scene/resources/spatial/importer_mesh.h"

#include "modules/modules_enabled.gen.h" // For csg, gridmap.

#ifdef MODULE_CSG_ENABLED
#include "modules/world/csg/csg_shape.h"
#endif
#ifdef MODULE_GRIDMAP_ENABLED
#include "modules/world/gridmap/grid_map.h"
#endif

void GLTFDocument::_add_gltf_child_node(Ref<GLTFState> in_state, const Ref<GLTFNode> &in_parent, const Ref<GLTFNode> &in_child) {
	in_parent->children.push_back(in_state->nodes.size());
	in_state->nodes.push_back(in_child);
}

GLTFMeshIndex GLTFDocument::_add_gltf_mesh(Ref<GLTFState> in_state, const Ref<ImporterMesh> &in_mesh, const String &in_original_name, const String &in_name) {
	Ref<GLTFMesh> gltf_mesh;
	gltf_mesh.instantiate();
	gltf_mesh->set_mesh(in_mesh);
	gltf_mesh->set_original_name(in_original_name);
	gltf_mesh->set_name(in_name);
	const GLTFMeshIndex index = in_state->meshes.size();
	in_state->meshes.push_back(gltf_mesh);
	return index;
}

#ifdef MODULE_CSG_ENABLED
// The shape's baked surfaces as an importer mesh. A material override wins over
// the surface's own material, and a surface with neither gets a default one.
static Ref<ImporterMesh> _build_gltf_csg_mesh(CSGShape3D *in_csg, const Ref<ArrayMesh> &in_baked) {
	Ref<ImporterMesh> mesh;
	mesh.instantiate();
	for (int32_t surface = 0; surface < in_baked->get_surface_count(); surface++) {
		Ref<Material> material = in_csg->get_material_override();
		if (material.is_null()) {
			material = in_baked->surface_get_material(surface);
		}
		String material_name;
		if (material.is_valid()) {
			material_name = material->get_name();
		} else {
			material.instantiate();
		}
		mesh->add_surface(in_baked->surface_get_primitive_type(surface), in_baked->surface_get_arrays(surface),
				in_baked->surface_get_blend_shape_arrays(surface), in_baked->surface_get_lods(surface),
				material, material_name, in_baked->surface_get_format(surface));
	}
	return mesh;
}
#endif // MODULE_CSG_ENABLED

void GLTFDocument::_convert_csg_shape_to_gltf(CSGShape3D *in_current, GLTFNodeIndex in_gltf_parent, Ref<GLTFNode> in_gltf_node, Ref<GLTFState> in_state_arg) {
#ifndef MODULE_CSG_ENABLED
	RETURN_AFTER_ERROR_MSG("csg module is disabled.");
#else
	// A CSG shape bakes its result on demand, so bring it up to date first.
	in_current->update_shape();
	const Array baked = in_current->get_meshes();
	if (baked.size() != 2) {
		return;
	}
	const Ref<ImporterMesh> mesh = _build_gltf_csg_mesh(in_current, baked[1]);
	const String unique_name = _gen_unique_name(in_state_arg, in_current->get_name());
	in_gltf_node->mesh = _add_gltf_mesh(in_state_arg, mesh, in_current->get_name(), unique_name);
	in_gltf_node->transform = in_current->get_transform();
	in_gltf_node->set_original_name(in_current->get_name());
	in_gltf_node->set_name(unique_name);
#endif // MODULE_CSG_ENABLED
}

#ifdef MODULE_GRIDMAP_ENABLED
// Where the item in one grid cell sits, relative to the grid map.
static Transform3D _gltf_grid_cell_transform(const GridMap *in_grid_map, const Vector3i &in_cell) {
	Transform3D transform;
	transform.basis = in_grid_map->get_basis_with_orthogonal_index(in_grid_map->get_cell_item_orientation(in_cell));
	const real_t scale = in_grid_map->get_cell_scale();
	transform.basis.scale(Vector3(scale, scale, scale));
	transform.set_origin(in_grid_map->map_to_local(in_cell));
	return transform;
}
#endif // MODULE_GRIDMAP_ENABLED

void GLTFDocument::_convert_grid_map_to_gltf(GridMap *in_grid_map, GLTFNodeIndex in_parent_node_index, GLTFNodeIndex in_root_node_index, Ref<GLTFNode> in_gltf_node, Ref<GLTFState> in_state_arg) {
#ifndef MODULE_GRIDMAP_ENABLED
	RETURN_AFTER_ERROR_MSG("gridmap module is disabled.");
#else
	const Ref<MeshLibrary> library = in_grid_map->get_mesh_library();
	// Cells outlive a removed library. They draw nothing, so there is nothing to export.
	if (library.is_null()) {
		return;
	}
	const Array cells = in_grid_map->get_used_cells();
	for (int32_t i = 0; i < cells.size(); i++) {
		const Vector3i cell = cells[i];
		const int item = in_grid_map->get_cell_item(cell);
		Ref<GLTFNode> node;
		node.instantiate();
		_add_gltf_child_node(in_state_arg, in_gltf_node, node);

		const Ref<ImporterMesh> mesh = ImporterMesh::from_mesh(library->get_item_mesh(item));
		const String item_name = library->get_item_name(item);
		const String unique_name = _gen_unique_name(in_state_arg, item_name);
		node->mesh = _add_gltf_mesh(in_state_arg, mesh, item_name, unique_name);
		node->transform = _gltf_grid_cell_transform(in_grid_map, cell) * in_grid_map->get_transform();
		node->set_original_name(item_name);
		node->set_name(unique_name);
	}
#endif // MODULE_GRIDMAP_ENABLED
}

// One instance of a multi mesh in the space of the node's parent. A 2D multi
// mesh lies flat, with its Y axis running along Z.
static Transform3D _gltf_instance_transform(const MultiMeshInstance3D *in_instance, const Ref<MultiMesh> &in_multi_mesh, int in_index) {
	if (in_multi_mesh->get_transform_format() == MultiMesh::TRANSFORM_3D) {
		return in_instance->get_transform() * in_multi_mesh->get_instance_transform(in_index);
	}
	const Transform2D flat = in_multi_mesh->get_instance_transform_2d(in_index);
	Transform3D transform;
	transform.origin = Vector3(flat.get_origin().x, 0, flat.get_origin().y);
	const Size2 scale = flat.get_scale();
	transform.basis.set_quaternion_scale(Quaternion(Vector3(0, 1, 0), flat.get_rotation()), Vector3(scale.x, 0, scale.y));
	return in_instance->get_transform() * transform;
}

void GLTFDocument::_convert_multi_mesh_instance_to_gltf(MultiMeshInstance3D *in_multi_mesh_instance, GLTFNodeIndex in_parent_node_index, GLTFNodeIndex in_root_node_index, Ref<GLTFNode> in_gltf_node, Ref<GLTFState> in_state_arg) {
	RETURN_IF_NULL(in_multi_mesh_instance);
	const Ref<MultiMesh> multi_mesh = in_multi_mesh_instance->get_multimesh();
	if (multi_mesh.is_null() || multi_mesh->get_mesh().is_null()) {
		return;
	}
	// Every instance is a node of its own, and they all share one mesh.
	const GLTFMeshIndex mesh = _add_gltf_mesh(in_state_arg, ImporterMesh::from_mesh(multi_mesh->get_mesh()), multi_mesh->get_name(), multi_mesh->get_name());
	for (int32_t i = 0; i < multi_mesh->get_instance_count(); i++) {
		Ref<GLTFNode> node;
		node.instantiate();
		node->mesh = mesh;
		node->transform = _gltf_instance_transform(in_multi_mesh_instance, multi_mesh, i);
		node->set_original_name(in_multi_mesh_instance->get_name());
		node->set_name(_gen_unique_name(in_state_arg, in_multi_mesh_instance->get_name()));
		_add_gltf_child_node(in_state_arg, in_gltf_node, node);
	}
}
