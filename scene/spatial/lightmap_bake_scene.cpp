/**************************************************************************/
/*  lightmap_bake_scene.cpp                                               */

#include "lightmap_bake_scene.h"

#include "scene/spatial/lightmap_probe.h"
#include "scene/spatial/mesh_instance_spatial.h"

static Transform3D lightmap_relative_xform(const Entity3D &in_origin, const Entity3D &in_node) {
	return in_origin.get_global_transform().affine_inverse() * in_node.get_global_transform();
}

// Baking needs lightmap UVs and normals on every triangle surface.
static bool lightmap_has_bakeable_surfaces(const Mesh &in_mesh) {
	bool found = false;
	for (int i = 0; i < in_mesh.get_surface_count(); i++) {
		if (in_mesh.surface_get_primitive_type(i) != Mesh::PRIMITIVE_TRIANGLES) {
			continue;
		}
		const BitField<Mesh::ArrayFormat> format = in_mesh.surface_get_format(i);
		if (!format.has_flag(Mesh::ARRAY_FORMAT_TEX_UV2) || !format.has_flag(Mesh::ARRAY_FORMAT_NORMAL)) {
			return false;
		}
		found = true;
	}
	return found;
}

static void lightmap_add_instance(const Entity3D &in_origin, const MeshInstance3D &in_instance, Vector<LightmapBakeMesh> &r_meshes) {
	const Ref<Mesh> mesh = in_instance.get_mesh();
	if (mesh.is_null() || !lightmap_has_bakeable_surfaces(**mesh)) {
		return;
	}

	LightmapBakeMesh found;
	found.xform = lightmap_relative_xform(in_origin, in_instance);
	found.node_path = in_origin.get_path_to(&in_instance);
	found.subindex = -1;
	found.mesh = mesh;
	found.lightmap_scale = in_instance.get_lightmap_texel_scale();

	const Ref<Material> all_override = in_instance.get_material_override();
	for (int i = 0; i < mesh->get_surface_count(); i++) {
		found.overrides.push_back(all_override.is_valid() ? all_override : in_instance.get_surface_override_material(i));
	}
	r_meshes.push_back(found);
}

// Nodes that aren't mesh instances can still offer meshes, as an array of
// mesh and transform pairs.
static void lightmap_add_provided(const Entity3D &in_origin, Entity3D &in_node, Vector<LightmapBakeMesh> &r_meshes) {
	const Array pairs = in_node.call("get_bake_meshes");
	if (pairs.is_empty() || (pairs.size() & 1) != 0) {
		return;
	}

	const Transform3D node_xform = lightmap_relative_xform(in_origin, in_node);
	for (int i = 0; i < pairs.size(); i += 2) {
		const Ref<Mesh> mesh = pairs[i];
		if (mesh.is_null()) {
			continue;
		}
		const Transform3D mesh_xform = pairs[i + 1];
		LightmapBakeMesh found;
		found.xform = node_xform * mesh_xform;
		found.node_path = in_origin.get_path_to(&in_node);
		found.subindex = i / 2;
		found.lightmap_scale = 1.0;
		found.mesh = mesh;
		r_meshes.push_back(found);
	}
}

static void lightmap_add_meshes(const Entity3D &in_origin, Entity *in_node, Vector<LightmapBakeMesh> &r_meshes) {
	const MeshInstance3D *instance = Object::cast_to<MeshInstance3D>(in_node);
	if (instance) {
		if (instance->get_gi_mode() == GeometryInstance3D::GI_MODE_STATIC && instance->is_visible_in_stage()) {
			lightmap_add_instance(in_origin, *instance, r_meshes);
		}
		return;
	}
	Entity3D *spatial = Object::cast_to<Entity3D>(in_node);
	if (spatial) {
		lightmap_add_provided(in_origin, *spatial, r_meshes);
	}
}

void lightmap_scan_scene(const Entity3D &in_origin, Entity *in_root, LightmapBakeScene &r_scene) {
	lightmap_add_meshes(in_origin, in_root, r_scene.meshes);

	Light3D *light = Object::cast_to<Light3D>(in_root);
	if (light && light->get_bake_mode() != Light3D::BAKE_DISABLED) {
		r_scene.lights.push_back(LightmapBakeLight{ lightmap_relative_xform(in_origin, *light), light });
	}

	const LightmapProbe *probe = Object::cast_to<LightmapProbe>(in_root);
	if (probe) {
		r_scene.probes.push_back(lightmap_relative_xform(in_origin, *probe).origin);
	}

	for (int i = 0; i < in_root->get_child_count(); i++) {
		Entity *child = in_root->get_child(i);
		// Nodes without an owner are helpers that tools add at run time.
		if (child->get_owner()) {
			lightmap_scan_scene(in_origin, child, r_scene);
		}
	}
}
