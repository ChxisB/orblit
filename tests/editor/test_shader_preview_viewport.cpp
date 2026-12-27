/**************************************************************************/
/*  test_shader_preview_viewport.cpp                                      */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_shader_preview_viewport)

#ifdef TOOLS_ENABLED

#include "editor/shader/shader_preview_viewport.h"
#include "scene/resources/material.h"
#include "scene/resources/spatial/primitive_meshes.h"
#include "scene/spatial/camera_spatial.h"
#include "scene/spatial/mesh_instance_spatial.h"
#include "scene/stage/stage.h"
#include "scene/stage/window.h"

namespace TestShaderPreviewViewport {

TEST_CASE("[Stage][Editor] A shader preview shows the whole of a large box, turned") {
	ShaderPreviewViewport *preview = heap_new(ShaderPreviewViewport);
	Stage::get_singleton()->get_root()->add_child(preview);

	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code("shader_type spatial;");
	Ref<ShaderMaterial> material;
	material.instantiate();
	material->set_shader(shader);
	Ref<BoxMesh> box;
	box.instantiate();
	box->set_size(Vector3(30, 30, 30));
	preview->show_material(material, box);

	const MeshInstance3D *model = Object::cast_to<MeshInstance3D>(preview->get_child(2));
	REQUIRE(model);
	CHECK(model->get_basis() != Basis());

	const Camera3D *camera = preview->get_camera_3d();
	REQUIRE(camera);
	const AABB bounds = box->get_aabb();
	for (int i = 0; i < 8; i++) {
		INFO(i);
		CHECK(camera->is_position_in_frustum(model->get_transform().xform(bounds.get_endpoint(i))));
	}

	heap_delete(preview);
}

} // namespace TestShaderPreviewViewport

#endif // TOOLS_ENABLED
