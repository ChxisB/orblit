/**************************************************************************/
/*  shader_preview_viewport.h                                             */
/**************************************************************************/

#pragma once

#include "scene/stage/viewport.h"

class Camera3D;
class ColorRect;
class Mesh;
class MeshInstance3D;
class ShaderMaterial;

// A small world of its own that shows one material, for a picture of a shader.
class ShaderPreviewViewport final : public SubViewport {
	ORBLIT_CLASS(ShaderPreviewViewport, SubViewport);

	Camera3D *camera = nullptr;
	MeshInstance3D *model = nullptr;
	ColorRect *flat = nullptr;
	Ref<Mesh> ball;

protected:
	static void register_members() {}

public:
	// The mesh wears the material, or a ball does when there is no mesh.
	// A canvas item shader fills the picture instead.
	void show_material(const Ref<ShaderMaterial> &in_material, const Ref<Mesh> &in_mesh);

	ShaderPreviewViewport();
};
