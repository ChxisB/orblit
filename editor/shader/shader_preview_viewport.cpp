/**************************************************************************/
/*  shader_preview_viewport.cpp                                           */
/**************************************************************************/

#include "shader_preview_viewport.h"

#include "scene/resources/material.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/light_spatial.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/ui/color_rect.h"

void ShaderPreviewViewport::show_material(const Ref<ShaderMaterial> &in_material, const Ref<Mesh> &in_mesh) {
	RETURN_IF(in_material.is_null() || in_material->get_shader().is_null());
	const Shader::Mode mode = in_material->get_shader()->get_mode();
	const bool is_flat = mode == Shader::MODE_CANVAS_ITEM;
	flat->set_visible(is_flat);
	flat->set_material(is_flat ? in_material : Ref<ShaderMaterial>());

	const Ref<Mesh> mesh = in_mesh.is_valid() ? in_mesh : ball;
	model->set_visible(mode == Shader::MODE_SPATIAL);
	model->set_mesh(mesh);
	model->set_material_override(mode == Shader::MODE_SPATIAL ? in_material : Ref<ShaderMaterial>());

	// The whole mesh fits whatever its size.
	const AABB box = mesh->get_aabb();
	const float size = MAX(box.get_longest_axis_size(), 0.001f);
	model->set_position(-box.get_center());
	camera->set_position(Vector3(0, 0, size * 1.9f));
	camera->set_perspective(40, size * 0.05f, size * 10);
}

ShaderPreviewViewport::ShaderPreviewViewport() {
	set_use_own_world_3d(true);
	set_transparent_background(true);

	camera = heap_new(Camera3D);
	add_child(camera);
	DirectionalLight3D *sun = heap_new(DirectionalLight3D);
	sun->set_rotation_degrees(Vector3(-40, -35, 0));
	add_child(sun);
	model = heap_new(MeshInstance3D);
	add_child(model);
	flat = heap_new(ColorRect);
	flat->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	flat->hide();
	add_child(flat);

	Ref<SphereMesh> sphere;
	sphere.instantiate();
	ball = sphere;
}
