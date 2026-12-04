/**************************************************************************/
/*  rasterizer_dummy.cpp                                                  */

#include "rasterizer_dummy.h"

#include "systems/display/display_system.h"
#include "systems/rendering/dummy/environment/fog.h"
#include "systems/rendering/dummy/environment/gi.h"
#include "systems/rendering/dummy/rasterizer_canvas_dummy.h"
#include "systems/rendering/dummy/rasterizer_scene_dummy.h"
#include "systems/rendering/dummy/storage/light_storage.h"
#include "systems/rendering/dummy/storage/material_storage.h"
#include "systems/rendering/dummy/storage/mesh_storage.h"
#include "systems/rendering/dummy/storage/particles_storage.h"
#include "systems/rendering/dummy/storage/texture_storage.h"
#include "systems/rendering/dummy/storage/utilities.h"

void RasterizerDummy::end_frame(bool in_present) {
	if (in_present) {
		DisplaySystem::get_singleton()->swap_buffers();
	}
}

RendererCanvasRender *RasterizerDummy::get_canvas() {
	return canvas;
}
RendererSceneRender *RasterizerDummy::get_scene() {
	return scene;
}

RendererFog *RasterizerDummy::get_fog() {
	return fog;
}
RendererGI *RasterizerDummy::get_gi() {
	return gi;
}
RendererLightStorage *RasterizerDummy::get_light_storage() {
	return light_storage;
}
RendererMaterialStorage *RasterizerDummy::get_material_storage() {
	return material_storage;
}
RendererMeshStorage *RasterizerDummy::get_mesh_storage() {
	return mesh_storage;
}
RendererParticlesStorage *RasterizerDummy::get_particles_storage() {
	return particles_storage;
}
RendererTextureStorage *RasterizerDummy::get_texture_storage() {
	return texture_storage;
}
RendererUtilities *RasterizerDummy::get_utilities() {
	return utilities;
}

RasterizerDummy::RasterizerDummy() {
	canvas = heap_new(RasterizerCanvasDummy);
	scene = heap_new(RasterizerSceneDummy);

	fog = heap_new(RendererDummy::Fog);
	gi = heap_new(RendererDummy::GI);
	light_storage = heap_new(RendererDummy::LightStorage);
	material_storage = heap_new(RendererDummy::MaterialStorage);
	mesh_storage = heap_new(RendererDummy::MeshStorage);
	particles_storage = heap_new(RendererDummy::ParticlesStorage);
	texture_storage = heap_new(RendererDummy::TextureStorage);
	utilities = heap_new(RendererDummy::Utilities);
}

RasterizerDummy::~RasterizerDummy() {
	heap_delete(canvas);
	heap_delete(scene);

	heap_delete(fog);
	heap_delete(gi);
	heap_delete(light_storage);
	heap_delete(material_storage);
	heap_delete(mesh_storage);
	heap_delete(particles_storage);
	heap_delete(texture_storage);
	heap_delete(utilities);
}
