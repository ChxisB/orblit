/**************************************************************************/
/*  lightmap_bake_scene.h                                                 */

#pragma once

#include "core/string/entity_path.h"
#include "scene/resources/mesh.h"
#include "scene/spatial/light_spatial.h"

class Entity3D;

// A mesh to bake, in the baking node's space.
struct LightmapBakeMesh {
	Transform3D xform;
	EntityPath node_path;
	// Index among the meshes a node provides, or -1 for a mesh instance.
	int32_t subindex = 0;
	Ref<Mesh> mesh;
	float lightmap_scale = 0.0;
	Vector<Ref<Material>> overrides;
};

struct LightmapBakeLight {
	Transform3D xform;
	Light3D *light = nullptr;
};

struct LightmapBakeScene {
	Vector<LightmapBakeMesh> meshes;
	Vector<LightmapBakeLight> lights;
	Vector<Vector3> probes;
};

// Collects what takes part in a bake, from in_root down.
void lightmap_scan_scene(const Entity3D &in_origin, Entity *in_root, LightmapBakeScene &r_scene);
